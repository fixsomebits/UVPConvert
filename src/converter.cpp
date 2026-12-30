// SPDX-License-Identifier: GPL-3.0-or-later
// FixSomeBits UVPConvert - conversion logic shared by the command line and the GUI
// Copyright (c) 2026 Markus Debus

#include "converter.h"

#include <new>

namespace fsb {

const char* FormatExtension(Format f) {
    switch (f) {
    case Format::Uvp: return ".uvp";
    case Format::Mp3: return ".mp3";
    default: return ".wav";
    }
}

namespace {
bool LoadSourceImpl(const std::filesystem::path& file, SourceAudio& src, std::string& error) {
    src = SourceAudio();
    std::vector<uint8_t> data;
    // Videos, disk images etc. (e.g. with "Add folder"): do not read gigabytes just to reject them.
    uint64_t size = 0;
    if (ReadFileHead(file, 65536, data, size) && size > (64ull << 20)) {
        if (!LooksLikeWav(data) && !LooksLikeMp3(data)) {
            error = "not a WAV, MP3 or uvp file";
            return false;
        }
        if (size > (1ull << 30)) {
            error = "file too large (maximum 1 GB)";
            return false;
        }
    }
    if (!ReadFileBytes(file, data, error)) return false;
    if (LooksLikeWav(data)) {
        data.clear();
        if (!ReadWav(file, src.samples, src.wav, error)) return false;
        if (src.samples.empty()) {
            error = "no audio data";
            return false;
        }
        src.format = Format::Wav;
        src.rate = src.wav.sampleRate;
        return true;
    }
    if (LooksLikeMp3(data)) {
        if (!DecodeMp3(data, src.samples, src.mp3, error)) return false;
        src.format = Format::Mp3;
        src.rate = src.mp3.sampleRate;
        return true;
    }
    std::string why;
    if (!ParseUvp(data, src.packets, src.uvp, why)) {
        error = "not a WAV, MP3 or uvp file (" + why + ")";
        return false;
    }
    src.format = Format::Uvp;
    src.isUvp = true;
    src.samples = DecodeUvp(src.packets, src.uvp.codec, NoiseFill::Noise);
    src.rate = UvpCodecRate(src.uvp.codec);
    return true;
}
} // namespace

bool LoadSource(const std::filesystem::path& file, SourceAudio& src, std::string& error) {
    try {
        return LoadSourceImpl(file, src, error);
    } catch (const std::bad_alloc&) {
        src = SourceAudio();
        error = "not enough memory";
        return false;
    }
}

Format ResolveTarget(const SourceAudio& src, Target t) {
    switch (t) {
    case Target::Uvp: return Format::Uvp;
    case Target::Wav: return Format::Wav;
    case Target::Mp3: return Format::Mp3;
    default: return src.isUvp ? Format::Mp3 : Format::Uvp;
    }
}

namespace {
bool RenderImpl(const SourceAudio& src, const ConvertSettings& s, Rendered& out, std::string& error) {
    out = Rendered();
    out.format = ResolveTarget(src, s.target);

    // Source samples; for uvp sources the pause handling can be chosen.
    const std::vector<float>& base =
        (src.isUvp && s.fill != NoiseFill::Noise) ? DecodeUvp(src.packets, src.uvp.codec, s.fill) : src.samples;

    if (out.format == Format::Uvp) {
        std::vector<float> a = (src.rate == kUvpSampleRate) ? base : Resample(base, src.rate, kUvpSampleRate);
        Process(a, kUvpSampleRate, s.proc);
        if (a.empty()) {
            error = "nothing left after processing (check trim)";
            return false;
        }
        out.fileData = EncodeUvp(a, s.enc, out.uvp, out.clipped);
        // Decode again so that the preview sounds exactly like the router will play it.
        std::vector<UvpPacket> packets;
        UvpStats st;
        std::string why;
        if (!ParseUvp(out.fileData, packets, st, why)) {
            error = "internal error: " + why;
            return false;
        }
        out.samples = DecodeUvp(packets, st.codec, NoiseFill::Noise);
        out.rate = UvpCodecRate(st.codec);
        return true;
    }

    int rate = s.outRate > 0 ? s.outRate : src.rate;
    if (out.format == Format::Mp3) rate = ValidMp3Rate(rate);
    out.samples = (rate == src.rate) ? base : Resample(base, src.rate, rate);
    out.rate = rate;
    Process(out.samples, rate, s.proc);
    if (out.samples.empty()) {
        error = "nothing left after processing (check trim)";
        return false;
    }
    if (out.format == Format::Wav) {
        ToInt16(out.samples, out.clipped);
        return true;
    }

    // MP3: encode, then decode again for an honest preview.
    out.mp3Kbps = s.mp3Kbps;
    if (!EncodeMp3(out.samples, rate, s.mp3Kbps, out.fileData, out.clipped, error)) return false;
    Mp3Info mi;
    std::vector<float> decoded;
    std::string why;
    if (DecodeMp3(out.fileData, decoded, mi, why)) {
        out.samples = std::move(decoded);
        out.rate = mi.sampleRate;
        out.mp3Kbps = mi.bitrateKbps;
    }
    return true;
}
} // namespace

bool Render(const SourceAudio& src, const ConvertSettings& s, Rendered& out, std::string& error) {
    try {
        return RenderImpl(src, s, out, error);
    } catch (const std::bad_alloc&) {
        out = Rendered();
        error = "not enough memory";
        return false;
    }
}

bool WriteRendered(const Rendered& r, const std::filesystem::path& out, std::string& error) {
    if (r.format == Format::Wav) {
        size_t clipped = 0;
        return WriteWav16(out, r.samples, r.rate, clipped, error);
    }
    return WriteFileBytes(out, r.fileData, error);
}

std::filesystem::path DefaultOutputPath(const std::filesystem::path& in, const std::filesystem::path& dir,
                                        const SourceAudio& src, Format target, const std::filesystem::path& fixedName) {
    namespace fs = std::filesystem;
    fs::path name = fixedName;
    if (name.empty()) {
        name = in.filename();
        if (src.isUvp) {
            if (target != Format::Uvp) name += FormatExtension(target); // uvp.0.000 -> uvp.0.000.wav
        } else {
            name.replace_extension(FormatExtension(target)); // greeting.wav -> greeting.uvp
        }
    }
    const fs::path folder = dir.empty() ? in.parent_path() : dir;
    fs::path out = folder / name;

    // Never overwrite the source file itself.
    std::error_code ec;
    const bool same = fs::exists(out, ec) ? fs::equivalent(out, in, ec)
                                          : fs::weakly_canonical(out, ec) == fs::weakly_canonical(in, ec);
    if (same) {
        fs::path n = name;
        if (n.has_extension() && !src.isUvp) {
            fs::path ext = n.extension();
            n = n.stem();
            n += "-converted";
            n += ext;
        } else {
            n += "-converted";
        }
        out = folder / n;
    }
    return out;
}

bool SamePath(const std::filesystem::path& a, const std::filesystem::path& b) {
    namespace fs = std::filesystem;
    std::error_code ec;
    if (fs::exists(a, ec) && fs::exists(b, ec)) return fs::equivalent(a, b, ec);
    return fs::weakly_canonical(a, ec) == fs::weakly_canonical(b, ec);
}

std::vector<uint8_t> MakeWavImage(const std::vector<float>& mono, int rate) {
    size_t clipped = 0;
    const std::vector<int16_t> s = ToInt16(mono, clipped);
    const uint32_t dataSize = static_cast<uint32_t>(s.size() * 2);
    std::vector<uint8_t> v;
    v.reserve(44 + dataSize);
    auto put16 = [&](uint32_t x) { v.push_back(uint8_t(x)); v.push_back(uint8_t(x >> 8)); };
    auto put32 = [&](uint32_t x) { for (int i = 0; i < 4; ++i) v.push_back(uint8_t(x >> (8 * i))); };
    for (char c : {'R', 'I', 'F', 'F'}) v.push_back(uint8_t(c));
    put32(36 + dataSize);
    for (char c : {'W', 'A', 'V', 'E', 'f', 'm', 't', ' '}) v.push_back(uint8_t(c));
    put32(16);
    put16(1);
    put16(1);
    put32(uint32_t(rate));
    put32(uint32_t(rate) * 2);
    put16(2);
    put16(16);
    for (char c : {'d', 'a', 't', 'a'}) v.push_back(uint8_t(c));
    put32(dataSize);
    for (int16_t x : s) put16(uint16_t(x));
    return v;
}

} // namespace fsb
