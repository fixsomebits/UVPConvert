// SPDX-License-Identifier: GPL-3.0-or-later
// FixSomeBits UVPConvert - MP3 reading (minimp3) and writing (LAME)
// Copyright (c) 2026 Markus Debus
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace fsb {

struct Mp3Info {
    int sampleRate = 0;
    int channels = 0;
    int bitrateKbps = 0; // average
    int layer = 3;
};

// True if the data starts with an ID3v2 tag or a valid MPEG audio frame header
// followed by a second one.
bool LooksLikeMp3(const std::vector<uint8_t>& data);

// Decodes an MP3 file and mixes it down to mono (-1..1). Encoder delay and
// padding are removed when the file carries a LAME/Xing tag.
bool DecodeMp3(const std::vector<uint8_t>& data, std::vector<float>& mono, Mp3Info& info, std::string& error);

// Nearest sample rate that MP3 supports (8000 .. 48000 Hz).
int ValidMp3Rate(int rate);

// Encodes mono samples (-1..1) as constant bit rate MP3 with a LAME tag.
bool EncodeMp3(const std::vector<float>& mono, int rate, int kbps, std::vector<uint8_t>& out, size_t& clipped,
               std::string& error);

} // namespace fsb
