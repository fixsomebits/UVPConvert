// SPDX-License-Identifier: GPL-3.0-or-later
// FixSomeBits UVPConvert - answering machine file format (uvp)
// Copyright (c) 2026 Markus Debus

#include "uvp.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <random>

#include "g722.h"
#include "wav.h"

#include <speex/speex.h>

namespace fsb {

int UvpCodecRate(UvpCodec c) { return c == UvpCodec::Speex ? 8000 : kUvpSampleRate; }
int UvpFrameSamplesOf(UvpCodec c) { return c == UvpCodec::Speex ? 160 : kUvpFrameSamples; }
const char* UvpCodecName(UvpCodec c) { return c == UvpCodec::Speex ? "Speex, 8 kHz, older format" : "G.722, 16 kHz"; }

namespace {

// Size in bytes of a Speex narrowband frame by mode (1..8); 0 = not a valid speech mode.
int SpeexNbFrameBytes(int mode) {
    static const int kBits[9] = {0, 43, 119, 160, 220, 300, 364, 492, 79};
    return (mode >= 1 && mode <= 8) ? (kBits[mode] + 7) / 8 : 0;
}

} // namespace

bool ParseUvp(const std::vector<uint8_t>& d, std::vector<UvpPacket>& packets, UvpStats& stats,
              std::string& error) {
    packets.clear();
    stats = UvpStats();
    size_t pos = 0;
    while (pos < d.size()) {
        const uint8_t type = d[pos];
        if (type == kUvpComfortNoise) {
            if (pos + 2 > d.size()) break;
            UvpPacket p;
            p.comfortNoise = true;
            p.noiseLevel = d[pos + 1];
            packets.push_back(std::move(p));
            ++stats.noisePackets;
            pos += 2;
        } else if (type >= 1 && type < kUvpComfortNoise) {
            if (pos + 1 + type > d.size()) break;
            UvpPacket p;
            p.payload.assign(d.begin() + static_cast<std::ptrdiff_t>(pos + 1),
                             d.begin() + static_cast<std::ptrdiff_t>(pos + 1 + type));
            packets.push_back(std::move(p));
            ++stats.audioPackets;
            pos += 1 + type;
        } else {
            char buf[96];
            std::snprintf(buf, sizeof buf, "unknown packet type 0x%02X at offset %zu", type, pos);
            error = buf;
            return false;
        }
    }
    stats.trailingBytes = d.size() - pos;
    if (stats.audioPackets == 0) {
        error = "no audio packets found";
        return false;
    }

    // Which variant? All audio packets of a file have the same layout.
    bool g722 = true, speex = true;
    for (const UvpPacket& p : packets) {
        if (p.comfortNoise) continue;
        if (p.payload.size() != size_t(kUvpFrameBytes)) g722 = false;
        const int mode = (p.payload[0] >> 3) & 0x0F;
        if ((p.payload[0] & 0x80) || SpeexNbFrameBytes(mode) != int(p.payload.size())) speex = false;
    }
    if (g722) stats.codec = UvpCodec::G722;
    else if (speex) stats.codec = UvpCodec::Speex;
    else {
        error = "unknown uvp variant (audio packets are neither G.722 nor Speex)";
        return false;
    }
    const double frame = double(UvpFrameSamplesOf(stats.codec)) / UvpCodecRate(stats.codec);
    stats.seconds = frame * double(stats.audioPackets + stats.noisePackets);
    return true;
}

std::vector<float> DecodeUvp(const std::vector<UvpPacket>& packets, UvpCodec codec, NoiseFill fill) {
    // The decoder state runs on across comfort noise gaps (no reset between talk spurts).
    std::mt19937 rng(12345);
    std::normal_distribution<float> gauss(0.0f, 1.0f);
    std::vector<float> out;
    const int frameSamples = UvpFrameSamplesOf(codec);
    auto addNoise = [&](uint8_t level) {
        const float rms = (fill == NoiseFill::Noise) ? std::pow(10.0f, -level / 20.0f) : 0.0f;
        for (int i = 0; i < frameSamples; ++i) out.push_back(rms * gauss(rng));
    };

    if (codec == UvpCodec::Speex) {
        void* st = speex_decoder_init(speex_lib_get_mode(SPEEX_MODEID_NB));
        int enh = 1;
        speex_decoder_ctl(st, SPEEX_SET_ENH, &enh);
        SpeexBits bits;
        speex_bits_init(&bits);
        spx_int16_t pcm[160];
        for (const UvpPacket& p : packets) {
            if (p.comfortNoise) {
                addNoise(p.noiseLevel);
                continue;
            }
            speex_bits_read_from(&bits, reinterpret_cast<const char*>(p.payload.data()), int(p.payload.size()));
            if (speex_decode_int(st, &bits, pcm) != 0) std::fill(pcm, pcm + 160, spx_int16_t(0));
            for (int i = 0; i < 160; ++i) out.push_back(pcm[i] / 32768.0f);
        }
        speex_bits_destroy(&bits);
        speex_decoder_destroy(st);
        return out;
    }

    G722Decoder dec;
    std::vector<int16_t> pcm;
    for (const UvpPacket& p : packets) {
        if (p.comfortNoise) {
            addNoise(p.noiseLevel);
        } else {
            pcm.resize(p.payload.size() * 2);
            dec.Decode(p.payload.data(), p.payload.size(), pcm.data());
            for (int16_t v : pcm) out.push_back(v / 32768.0f);
        }
    }
    return out;
}

std::vector<uint8_t> EncodeUvp(const std::vector<float>& samples16k, const UvpEncodeOptions& opt,
                               UvpStats& stats, size_t& clipped) {
    stats = UvpStats();
    std::vector<int16_t> pcm = ToInt16(samples16k, clipped);
    const size_t frames = (pcm.size() + kUvpFrameSamples - 1) / kUvpFrameSamples;
    pcm.resize(frames * kUvpFrameSamples, 0); // pad the last frame with silence

    // Voice activity per frame (only used with DTX): speech plus 50 ms hangover,
    // and only runs of at least 3 quiet frames become comfort noise.
    std::vector<bool> quiet(frames, false);
    std::vector<int> level(frames, 127);
    if (opt.dtx) {
        const double thr = std::pow(10.0, opt.dtxThresholdDb / 20.0);
        int hang = 0;
        for (size_t f = 0; f < frames; ++f) {
            double acc = 0;
            for (int i = 0; i < kUvpFrameSamples; ++i) {
                const double v = pcm[f * kUvpFrameSamples + i] / 32768.0;
                acc += v * v;
            }
            const double rms = std::sqrt(acc / kUvpFrameSamples);
            level[f] = rms > 1e-7 ? std::clamp(static_cast<int>(std::lround(-20.0 * std::log10(rms))), 0, 127) : 127;
            if (rms >= thr) hang = 5;
            else if (hang > 0) --hang;
            quiet[f] = (rms < thr) && hang == 0;
        }
        for (size_t f = 0; f < frames;) {
            if (!quiet[f]) { ++f; continue; }
            size_t e = f;
            while (e < frames && quiet[e]) ++e;
            if (e - f < 3) std::fill(quiet.begin() + static_cast<std::ptrdiff_t>(f), quiet.begin() + static_cast<std::ptrdiff_t>(e), false);
            f = e;
        }
        // A file needs at least one audio packet: they show which variant it is.
        if (frames && std::find(quiet.begin(), quiet.end(), false) == quiet.end()) quiet[0] = false;
    }

    // Quiet frames are not passed through the encoder, so encoder and decoder
    // state stay in step across the gaps.
    G722Encoder enc;
    std::vector<uint8_t> out;
    out.reserve(frames * (kUvpFrameBytes + 1));
    uint8_t buf[kUvpFrameBytes];
    for (size_t f = 0; f < frames; ++f) {
        if (quiet[f]) {
            out.push_back(kUvpComfortNoise);
            out.push_back(static_cast<uint8_t>(level[f]));
            ++stats.noisePackets;
        } else {
            enc.Encode(&pcm[f * kUvpFrameSamples], kUvpFrameSamples, buf);
            out.push_back(static_cast<uint8_t>(kUvpFrameBytes));
            out.insert(out.end(), buf, buf + kUvpFrameBytes);
            ++stats.audioPackets;
        }
    }
    stats.seconds = double(frames * kUvpFrameSamples) / kUvpSampleRate;
    return out;
}

} // namespace fsb
