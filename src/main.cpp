// SPDX-License-Identifier: GPL-3.0-or-later
// FixSomeBits UVPConvert - command line mode: converts answering machine files (uvp) to WAV and back
// Copyright (c) 2026 Markus Debus

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

#include "app.h"
#include "converter.h"
#include "version.h"

namespace fs = std::filesystem;
using namespace fsb;

namespace {

struct Options {
    std::vector<fs::path> inputs;
    fs::path output;
    fs::path outDir;
    bool overwrite = false;
    bool info = false;
    bool quiet = false;
    int outRate = 0; // 0 = like the source
    int mp3Kbps = 64;
    Target target = Target::Auto;
    bool targetGiven = false;
    NoiseFill fill = NoiseFill::Noise;
    UvpEncodeOptions enc;
    ProcessOptions proc;
};

std::string U8(const fs::path& p) {
    const auto s = p.u8string();
    return std::string(s.begin(), s.end());
}

void PrintUsage() {
    std::printf(
        FSB_PRODUCT_NAME " " FSB_VERSION_STRING " - " FSB_COPYRIGHT "\n"
        "Converts answering machine announcements (uvp files) to WAV or MP3 and back.\n"
        "\n"
        "Usage: UVPConvert [options] <file> [<file> ...]\n"
        "Started without arguments (or with --gui [<file> ...]), the graphical user\n"
        "interface opens.\n"
        "\n"
        "Input formats (detected from the content): uvp (G.722 or older Speex), WAV, MP3.\n"
        "Without --to: uvp files become MP3, WAV and MP3 files become uvp; with -o the\n"
        "target follows the file extension (.wav, .mp3, .uvp or uvp.<n>.<nnn>).\n"
        "\n"
        "General:\n"
        "  -o, --output <file>    Output file (only with a single input file)\n"
        "  -d, --outdir <dir>     Output folder (default: next to the input file)\n"
        "  -t, --to <format>      Target format: auto, uvp, wav or mp3\n"
        "  -y, --overwrite        Overwrite existing output files\n"
        "  -i, --info             Only show information about the input files\n"
        "  -q, --quiet            Only print errors and warnings\n"
        "  --gui [<file> ...]     Open the graphical user interface (with these files)\n"
        "  --cli                  Force command line mode (e.g. in scripts)\n"
        "  -h, --help             Show this help\n"
        "  -V, --version          Show the version\n"
        "\n"
        "WAV and MP3 output:\n"
        "  --rate <Hz>            Sample rate (default: like the source)\n"
        "  --bitrate <kbit/s>     MP3 bit rate, 8..320 (default 64, mono)\n"
        "\n"
        "uvp input:\n"
        "  --silence              Decode pauses as digital silence instead of soft noise\n"
        "\n"
        "uvp output (always G.722, 16 kHz):\n"
        "  --dtx[=<dBFS>]         Store quiet parts as compact pause packets\n"
        "                         (threshold default -50 dBFS)\n"
        "\n"
        "Sound (all directions, applied in this order):\n"
        "  --preset <name>        voice: highpass 100 Hz, compress, normalize -1 dBFS\n"
        "                         clean: highpass 80 Hz, lowpass 3800 Hz, gate,\n"
        "                                normalize -1 dBFS\n"
        "  --trim[=<dBFS>]        Cut silence at start and end (default -45 dBFS)\n"
        "  --highpass <Hz>        Remove rumble below <Hz> (24 dB/octave)\n"
        "  --lowpass <Hz>         Remove hiss above <Hz> (24 dB/octave)\n"
        "  --bass <dB>[@<Hz>]     Low shelf, default at 200 Hz\n"
        "  --treble <dB>[@<Hz>]   High shelf, default at 3000 Hz\n"
        "  --eq <Hz>:<dB>[:<Q>]   Peaking equalizer band, can be repeated (Q default 1)\n"
        "  --gate[=<dBFS>]        Noise gate: lower background noise in pauses\n"
        "                         (threshold default -50 dBFS)\n"
        "  --compress[=<dBFS>[:<ratio>]]\n"
        "                         Even out loud and soft parts (default -24 dBFS, 3:1)\n"
        "  --gain <dB>            Change the volume\n"
        "  --normalize[=<dBFS>]   Raise the peak to <dBFS> (default -1)\n"
        "  --fade <ms>            Fade in and out\n"
        "  --fade-in <ms>, --fade-out <ms>\n"
        "\n"
        "Examples:\n"
        "  UVPConvert uvp.0.000                     (-> uvp.0.000.mp3)\n"
        "  UVPConvert --preset voice --rate 44100 uvp.0.000\n"
        "  UVPConvert --trim --normalize -o uvp.0.000 greeting.mp3\n"
        "  UVPConvert --to wav uvp.0.000\n"
        "\n"
        "Copy a converted uvp file as uvp.<AB number>.000 into the voicebox folder of\n"
        "the router storage and restart the router afterwards.\n");
}

bool ParseDouble(const std::string& s, double& v) {
    if (s.empty()) return false;
    char* end = nullptr;
    v = std::strtod(s.c_str(), &end);
    return end && *end == '\0' && std::isfinite(v);
}

// Splits "a:b:c" (or "a@b") into parts.
std::vector<std::string> Split(const std::string& s, char sep) {
    std::vector<std::string> parts;
    size_t start = 0;
    for (;;) {
        const size_t p = s.find(sep, start);
        parts.push_back(s.substr(start, p == std::string::npos ? std::string::npos : p - start));
        if (p == std::string::npos) break;
        start = p + 1;
    }
    return parts;
}

int ParseArgs(const std::vector<std::string>& args, const std::vector<fs::path>& paths, Options& o) {
    bool presetVoice = false, presetClean = false;
    ProcessOptions& p = o.proc;
    for (size_t i = 0; i < args.size(); ++i) {
        std::string a = args[i];
        std::string val;
        bool hasVal = false;
        if (a.rfind("--", 0) == 0) {
            const size_t eq = a.find('=');
            if (eq != std::string::npos) {
                val = a.substr(eq + 1);
                a = a.substr(0, eq);
                hasVal = true;
            }
        }
        auto need = [&](std::string& out) -> bool {
            if (hasVal) { out = val; return true; }
            if (i + 1 < args.size()) { out = args[++i]; return true; }
            std::fprintf(stderr, "Error: option %s needs a value\n", a.c_str());
            return false;
        };
        auto needNum = [&](double& out) -> bool {
            std::string s;
            if (!need(s)) return false;
            if (!ParseDouble(s, out)) {
                std::fprintf(stderr, "Error: invalid number for %s: %s\n", a.c_str(), s.c_str());
                return false;
            }
            return true;
        };
        // Optional value: "--opt=<n>" or "--opt <n>" when the next argument is a number.
        auto optNum = [&](double& out) -> bool {
            if (!hasVal) {
                double tmp;
                if (i + 1 < args.size() && ParseDouble(args[i + 1], tmp)) {
                    out = tmp;
                    ++i;
                }
                return true;
            }
            if (!ParseDouble(val, out)) {
                std::fprintf(stderr, "Error: invalid number for %s: %s\n", a.c_str(), val.c_str());
                return false;
            }
            return true;
        };
        auto levelWithFreq = [&](double& db, double& hz) -> bool {
            std::string s;
            if (!need(s)) return false;
            const std::vector<std::string> parts = Split(s, '@');
            if (parts.size() > 2 || !ParseDouble(parts[0], db) ||
                (parts.size() == 2 && (!ParseDouble(parts[1], hz) || hz <= 0))) {
                std::fprintf(stderr, "Error: invalid value for %s: %s\n", a.c_str(), s.c_str());
                return false;
            }
            return true;
        };

        if (a == "-h" || a == "--help" || a == "/?") { PrintUsage(); return 0; }
        if (a == "-V" || a == "--version") { std::printf(FSB_PRODUCT_NAME " " FSB_VERSION_STRING "\n"); return 0; }
        if (a == "-o" || a == "--output") {
            std::string s;
            if (!need(s)) return 2;
            o.output = hasVal ? fs::u8path(s) : paths[i];
        } else if (a == "-d" || a == "--outdir") {
            std::string s;
            if (!need(s)) return 2;
            o.outDir = hasVal ? fs::u8path(s) : paths[i];
        } else if (a == "-y" || a == "--overwrite") o.overwrite = true;
        else if (a == "-i" || a == "--info") o.info = true;
        else if (a == "-q" || a == "--quiet") o.quiet = true;
        else if (a == "--cli") { /* only selects command line mode */ }
        else if (a == "--rate") {
            double r;
            if (!needNum(r)) return 2;
            if (r < 8000 || r > 192000) { std::fprintf(stderr, "Error: --rate must be 8000..192000\n"); return 2; }
            o.outRate = static_cast<int>(r);
        } else if (a == "-t" || a == "--to") {
            std::string s;
            if (!need(s)) return 2;
            for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
            if (s == "auto") o.target = Target::Auto;
            else if (s == "uvp") o.target = Target::Uvp;
            else if (s == "wav") o.target = Target::Wav;
            else if (s == "mp3") o.target = Target::Mp3;
            else { std::fprintf(stderr, "Error: unknown target format '%s' (auto, uvp, wav, mp3)\n", s.c_str()); return 2; }
            o.targetGiven = true;
        } else if (a == "--bitrate") {
            double k;
            if (!needNum(k)) return 2;
            if (k < 8 || k > 320) { std::fprintf(stderr, "Error: --bitrate must be 8..320\n"); return 2; }
            o.mp3Kbps = static_cast<int>(k);
        } else if (a == "--silence") o.fill = NoiseFill::Silence;
        else if (a == "--dtx") { o.enc.dtx = true; if (!optNum(o.enc.dtxThresholdDb)) return 2; }
        else if (a == "--preset") {
            std::string s;
            if (!need(s)) return 2;
            if (s == "voice") presetVoice = true;
            else if (s == "clean") presetClean = true;
            else { std::fprintf(stderr, "Error: unknown preset '%s' (voice, clean)\n", s.c_str()); return 2; }
        } else if (a == "--trim") { p.trim = true; if (!optNum(p.trimThresholdDb)) return 2; }
        else if (a == "--highpass") { if (!needNum(p.highpassHz)) return 2; }
        else if (a == "--lowpass") { if (!needNum(p.lowpassHz)) return 2; }
        else if (a == "--bass") { if (!levelWithFreq(p.bassDb, p.bassHz)) return 2; }
        else if (a == "--treble") { if (!levelWithFreq(p.trebleDb, p.trebleHz)) return 2; }
        else if (a == "--eq") {
            std::string s;
            if (!need(s)) return 2;
            const std::vector<std::string> parts = Split(s, ':');
            EqBand b;
            if (parts.size() < 2 || parts.size() > 3 || !ParseDouble(parts[0], b.freq) ||
                !ParseDouble(parts[1], b.gainDb) || (parts.size() == 3 && !ParseDouble(parts[2], b.q)) ||
                b.freq <= 0 || b.q <= 0) {
                std::fprintf(stderr, "Error: invalid --eq value '%s' (expected <Hz>:<dB>[:<Q>])\n", s.c_str());
                return 2;
            }
            p.eq.push_back(b);
        } else if (a == "--gate") { p.gate = true; if (!optNum(p.gateThresholdDb)) return 2; }
        else if (a == "--compress") {
            p.compress = true;
            if (!hasVal && i + 1 < args.size()) {
                double tmp;
                const std::vector<std::string> next = Split(args[i + 1], ':');
                if (next.size() <= 2 && ParseDouble(next[0], tmp)) {
                    val = args[++i];
                    hasVal = true;
                }
            }
            if (hasVal) {
                const std::vector<std::string> parts = Split(val, ':');
                if (parts.size() > 2 || !ParseDouble(parts[0], p.compThresholdDb) ||
                    (parts.size() == 2 && (!ParseDouble(parts[1], p.compRatio) || p.compRatio < 1))) {
                    std::fprintf(stderr, "Error: invalid --compress value '%s'\n", val.c_str());
                    return 2;
                }
            }
        } else if (a == "--gain") { if (!needNum(p.gainDb)) return 2; }
        else if (a == "--normalize") { p.normalize = true; if (!optNum(p.normalizeDb)) return 2; }
        else if (a == "--fade") { double ms; if (!needNum(ms)) return 2; p.fadeInMs = p.fadeOutMs = ms; }
        else if (a == "--fade-in") { if (!needNum(p.fadeInMs)) return 2; }
        else if (a == "--fade-out") { if (!needNum(p.fadeOutMs)) return 2; }
        else if (a.size() > 1 && a[0] == '-') {
            std::fprintf(stderr, "Error: unknown option %s (see --help)\n", args[i].c_str());
            return 2;
        } else {
            o.inputs.push_back(paths[i]);
        }
    }

    if (p.fadeInMs < 0 || p.fadeOutMs < 0) {
        std::fprintf(stderr, "Error: fade times must not be negative\n");
        return 2;
    }

    // Presets only fill in what was not set explicitly.
    if (presetVoice) {
        if (p.highpassHz <= 0) p.highpassHz = 100;
        p.compress = true;
        p.normalize = true;
    }
    if (presetClean) {
        if (p.highpassHz <= 0) p.highpassHz = 80;
        if (p.lowpassHz <= 0) p.lowpassHz = 3800;
        p.gate = true;
        p.normalize = true;
    }

    if (o.inputs.empty()) {
        PrintUsage();
        return 2;
    }
    if (!o.output.empty() && o.inputs.size() > 1) {
        std::fprintf(stderr, "Error: --output can only be used with a single input file (use --outdir)\n");
        return 2;
    }
    // Without --to, the extension of --output decides the target format.
    if (!o.targetGiven && !o.output.empty()) {
        std::string ext = o.output.extension().u8string().c_str();
        for (char& c : ext) c = char(std::tolower(static_cast<unsigned char>(c)));
        const std::string name = o.output.filename().u8string().c_str();
        if (ext == ".wav") o.target = Target::Wav;
        else if (ext == ".mp3") o.target = Target::Mp3;
        else if (ext == ".uvp" || name.rfind("uvp.", 0) == 0) o.target = Target::Uvp;
    }
    return -1; // continue
}

fs::path MakeOutputPath(const Options& o, const fs::path& in, const SourceAudio& src, Format target) {
    if (!o.output.empty()) return o.output;
    return DefaultOutputPath(in, o.outDir, src, target);
}

std::string Describe(const SourceAudio& src) {
    char b[200];
    switch (src.format) {
    case Format::Uvp:
        std::snprintf(b, sizeof b, "uvp (%s), %.2f s, %zu audio + %zu pause packets", UvpCodecName(src.uvp.codec),
                      src.uvp.seconds, src.uvp.audioPackets, src.uvp.noisePackets);
        break;
    case Format::Mp3:
        std::snprintf(b, sizeof b, "MP3, %d Hz, %d kbit/s, %d channel(s), %.2f s", src.mp3.sampleRate,
                      src.mp3.bitrateKbps, src.mp3.channels, src.Seconds());
        break;
    default:
        std::snprintf(b, sizeof b, "WAV, %d Hz, %d bit%s, %d channel(s), %.2f s", src.wav.sampleRate,
                      src.wav.bitsPerSample, src.wav.isFloat ? " float" : "", src.wav.channels, src.Seconds());
    }
    return b;
}

void PrintLevels(const char* label, const std::vector<float>& s) {
    std::printf("  %-14s peak %6.1f dBFS, RMS %6.1f dBFS\n", label, PeakDb(s), RmsDb(s));
}

// written: results of this run so far
bool ConvertFile(const Options& o, const fs::path& in, std::vector<fs::path>& written) {
    std::string err;
    SourceAudio src;
    if (!LoadSource(in, src, err)) {
        std::fprintf(stderr, "Error: %s: %s\n", U8(in).c_str(), err.c_str());
        return false;
    }

    if (o.info) {
        std::printf("%s\n  Type:          %s\n", U8(in).c_str(), Describe(src).c_str());
        if (src.isUvp && src.uvp.trailingBytes)
            std::printf("  Note:          %zu incomplete bytes at the end\n", src.uvp.trailingBytes);
        PrintLevels("Level:", src.samples);
        return true;
    }

    if (src.isUvp && src.uvp.trailingBytes)
        std::fprintf(stderr, "Warning: %s: %zu incomplete bytes at the end ignored\n", U8(in).c_str(), src.uvp.trailingBytes);
    const Format target = ResolveTarget(src, o.target);
    const fs::path out = MakeOutputPath(o, in, src, target);
    // Even --overwrite must not replace another input file or a result of the same run.
    auto isOut = [&](const fs::path& p) { return SamePath(p, out); };
    if (std::any_of(written.begin(), written.end(), isOut) ||
        (!SamePath(in, out) && std::any_of(o.inputs.begin(), o.inputs.end(), isOut))) {
        std::fprintf(stderr, "Error: %s: the output %s is another file of this run (use --outdir or separate calls)\n",
                     U8(in).c_str(), U8(out).c_str());
        return false;
    }
    std::error_code ec;
    if (!o.overwrite && fs::exists(out, ec)) {
        std::fprintf(stderr, "Error: %s already exists (use --overwrite)\n", U8(out).c_str());
        return false;
    }
    if (!o.quiet) {
        std::printf("%s -> %s\n", U8(in).c_str(), U8(out).c_str());
        std::printf("  Input:         %s\n", Describe(src).c_str());
        PrintLevels("Before:", src.samples);
    }

    ConvertSettings cs;
    cs.proc = o.proc;
    cs.target = o.target;
    cs.outRate = o.outRate;
    cs.mp3Kbps = o.mp3Kbps;
    cs.fill = o.fill;
    cs.enc = o.enc;
    Rendered r;
    if (!Render(src, cs, r, err) || !WriteRendered(r, out, err)) {
        std::fprintf(stderr, "Error: %s: %s\n", U8(in).c_str(), err.c_str());
        return false;
    }
    written.push_back(out);
    if (!o.quiet) {
        if (o.proc.Any()) std::printf("  Processing:    %s\n", o.proc.Describe().c_str());
        PrintLevels("After:", r.samples);
        if (r.format == Format::Wav)
            std::printf("  Output:        WAV, %d Hz, 16 bit, mono, %.2f s\n", r.rate, double(r.samples.size()) / r.rate);
        else if (r.format == Format::Mp3)
            std::printf("  Output:        MP3, %d Hz, %d kbit/s, mono, %.2f s\n", r.rate, r.mp3Kbps,
                        double(r.samples.size()) / r.rate);
        else
            std::printf("  Output:        uvp (G.722, 16 kHz), %.2f s, %zu audio + %zu pause packets\n", r.uvp.seconds,
                        r.uvp.audioPackets, r.uvp.noisePackets);
    }
    if (r.clipped) std::fprintf(stderr, "Warning: %zu samples clipped - lower --gain or use --normalize\n", r.clipped);
    if (r.format == Format::Uvp && r.uvp.seconds > 60.0)
        std::fprintf(stderr, "Warning: %.1f s is longer than the usual maximum of 60 s for announcements\n", r.uvp.seconds);
    return true;
}

int Run(const std::vector<std::string>& args, const std::vector<fs::path>& paths) {
    Options o;
    const int rc = ParseArgs(args, paths, o);
    if (rc >= 0) return rc;
    if (!o.outDir.empty()) {
        std::error_code ec;
        fs::create_directories(o.outDir, ec);
    }
    bool ok = true;
    std::vector<fs::path> written;
    for (const fs::path& in : o.inputs) ok = ConvertFile(o, in, written) && ok;
    return ok ? 0 : 1;
}

} // namespace

#ifdef _WIN32
int fsb::RunCli(int argc, wchar_t** argv) {
    const UINT oldCp = GetConsoleOutputCP();
    SetConsoleOutputCP(CP_UTF8);
    std::vector<std::string> args;
    std::vector<fs::path> paths;
    for (int i = 1; i < argc; ++i) {
        const int n = WideCharToMultiByte(CP_UTF8, 0, argv[i], -1, nullptr, 0, nullptr, nullptr);
        std::string s(n > 0 ? n - 1 : 0, '\0');
        if (n > 1) WideCharToMultiByte(CP_UTF8, 0, argv[i], -1, &s[0], n, nullptr, nullptr);
        args.push_back(s);
        paths.emplace_back(argv[i]);
    }
    const int rc = Run(args, paths);
    std::fflush(stdout);
    std::fflush(stderr);
    if (oldCp) SetConsoleOutputCP(oldCp);
    return rc;
}
#else
int main(int argc, char** argv) {
    std::vector<std::string> args;
    std::vector<fs::path> paths;
    for (int i = 1; i < argc; ++i) {
        args.emplace_back(argv[i]);
        paths.emplace_back(argv[i]);
    }
    return Run(args, paths);
}
#endif
