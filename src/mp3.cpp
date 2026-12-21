// SPDX-License-Identifier: GPL-3.0-or-later
// FixSomeBits UVPConvert - MP3 reading (minimp3) and writing (LAME)
// Copyright (c) 2026 Markus Debus

#include "mp3.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>

#include "wav.h"

#define MINIMP3_IMPLEMENTATION
#define MINIMP3_FLOAT_OUTPUT
#include "minimp3_ex.h"

#include <lame.h>

namespace fsb {
namespace {

// Returns the frame length in bytes for a valid MPEG audio header, otherwise 0.
int FrameLength(const uint8_t* h) {
    if (h[0] != 0xFF || (h[1] & 0xE0) != 0xE0) return 0;
    const int version = (h[1] >> 3) & 3; // 0 = 2.5, 2 = 2, 3 = 1
    const int layer = (h[1] >> 1) & 3;   // 1 = III, 2 = II, 3 = I
    const int brIdx = (h[2] >> 4) & 15;
    const int srIdx = (h[2] >> 2) & 3;
    const int pad = (h[2] >> 1) & 1;
    if (version == 1 || layer == 0 || brIdx == 0 || brIdx == 15 || srIdx == 3) return 0;
    static const int kRates[3] = {44100, 48000, 32000};
    int rate = kRates[srIdx];
    if (version == 2) rate /= 2;
    else if (version == 0) rate /= 4;
    static const int kBr[2][3][15] = {
        // MPEG-1: layer I, II, III
        {{0, 32, 64, 96, 128, 160, 192, 224, 256, 288, 320, 352, 384, 416, 448},
         {0, 32, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 384},
         {0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320}},
        // MPEG-2 / 2.5: layer I, II, III
        {{0, 32, 48, 56, 64, 80, 96, 112, 128, 144, 160, 176, 192, 224, 256},
         {0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160},
         {0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160}}};
    const int lyr = 3 - layer; // 0 = I, 1 = II, 2 = III
    const int kbps = kBr[version == 3 ? 0 : 1][lyr][brIdx];
    if (lyr == 0) return (12 * kbps * 1000 / rate + pad) * 4;
    if (lyr == 2 && version != 3) return 72 * kbps * 1000 / rate + pad;
    return 144 * kbps * 1000 / rate + pad;
}

} // namespace

bool LooksLikeMp3(const std::vector<uint8_t>& d) {
    size_t pos = 0;
    if (d.size() >= 10 && std::memcmp(d.data(), "ID3", 3) == 0 && d[3] < 5 && !(d[6] & 0x80) && !(d[7] & 0x80) &&
        !(d[8] & 0x80) && !(d[9] & 0x80)) {
        // ID3v2 tag: skip it and expect a frame right behind it.
        const size_t size = (size_t(d[6]) << 21) | (size_t(d[7]) << 14) | (size_t(d[8]) << 7) | size_t(d[9]);
        pos = 10 + size + ((d[5] & 0x10) ? 10 : 0);
        // Some files pad the tag; allow a few zero bytes before the first frame.
        while (pos < d.size() && pos < 10 + size + 4096 && d[pos] == 0) ++pos;
        if (pos + 4 > d.size()) return true; // tag only, decoder will report "no audio"
    }
    if (pos + 4 > d.size()) return false;
    const int len = FrameLength(&d[pos]);
    if (len <= 0) return false;
    if (pos + size_t(len) + 4 > d.size()) return pos > 0 || d.size() == size_t(len); // single frame file
    return FrameLength(&d[pos + size_t(len)]) > 0;
}

bool DecodeMp3(const std::vector<uint8_t>& data, std::vector<float>& mono, Mp3Info& info, std::string& error) {
    mp3dec_t dec;
    mp3dec_file_info_t fi;
    std::memset(&fi, 0, sizeof(fi));
    if (mp3dec_load_buf(&dec, data.data(), data.size(), &fi, nullptr, nullptr) != 0 || !fi.buffer || fi.samples == 0 ||
        fi.channels < 1 || fi.hz <= 0) {
        std::free(fi.buffer);
        error = "no MP3 audio data found";
        return false;
    }
    info.sampleRate = fi.hz;
    info.channels = fi.channels;
    info.bitrateKbps = fi.avg_bitrate_kbps;
    info.layer = fi.layer;
    const size_t frames = fi.samples / size_t(fi.channels);
    mono.assign(frames, 0.0f);
    for (size_t f = 0; f < frames; ++f) {
        float sum = 0;
        for (int c = 0; c < fi.channels; ++c) sum += fi.buffer[f * size_t(fi.channels) + size_t(c)];
        mono[f] = sum / float(fi.channels);
    }
    std::free(fi.buffer);
    return true;
}

int ValidMp3Rate(int rate) {
    static const int kRates[] = {8000, 11025, 12000, 16000, 22050, 24000, 32000, 44100, 48000};
    for (int r : kRates)
        if (rate <= r) return r;
    return 48000;
}

bool EncodeMp3(const std::vector<float>& mono, int rate, int kbps, std::vector<uint8_t>& out, size_t& clipped,
               std::string& error) {
    out.clear();
    lame_t gf = lame_init();
    if (!gf) {
        error = "MP3 encoder could not be initialized";
        return false;
    }
    lame_set_in_samplerate(gf, rate);
    lame_set_out_samplerate(gf, rate);
    lame_set_num_channels(gf, 1);
    lame_set_mode(gf, MONO);
    lame_set_VBR(gf, vbr_off);
    lame_set_brate(gf, kbps);
    lame_set_quality(gf, 2);
    lame_set_bWriteVbrTag(gf, 1); // LAME tag: lets players remove encoder delay and padding
    if (lame_init_params(gf) < 0) {
        lame_close(gf);
        error = "MP3 encoder does not accept these settings (sample rate / bit rate)";
        return false;
    }
    std::vector<int16_t> pcm = ToInt16(mono, clipped);
    const size_t chunk = 8192;
    std::vector<uint8_t> buf(chunk * 5 / 4 + 7200);
    for (size_t i = 0; i < pcm.size(); i += chunk) {
        const int n = int(std::min(chunk, pcm.size() - i));
        std::vector<int16_t> part(pcm.begin() + std::ptrdiff_t(i), pcm.begin() + std::ptrdiff_t(i) + n);
        const int w = lame_encode_buffer(gf, part.data(), part.data(), n, buf.data(), int(buf.size()));
        if (w < 0) {
            lame_close(gf);
            error = "MP3 encoding failed";
            return false;
        }
        out.insert(out.end(), buf.begin(), buf.begin() + w);
    }
    const int w = lame_encode_flush(gf, buf.data(), int(buf.size()));
    if (w > 0) out.insert(out.end(), buf.begin(), buf.begin() + w);

    // The first frame of the stream is a placeholder for the LAME tag.
    std::vector<uint8_t> tag(4096);
    const size_t tagSize = lame_get_lametag_frame(gf, tag.data(), tag.size());
    if (tagSize > 0 && tagSize <= out.size()) std::memcpy(out.data(), tag.data(), tagSize);
    lame_close(gf);
    return true;
}

} // namespace fsb
