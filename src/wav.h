// SPDX-License-Identifier: GPL-3.0-or-later
// FixSomeBits UVPConvert - WAV file reading and writing
// Copyright (c) 2026 Markus Debus
#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace fsb {

struct WavInfo {
    int sampleRate = 0;
    int channels = 0;
    int bitsPerSample = 0;
    bool isFloat = false;
    size_t frames = 0;
};

// Reads PCM (8/16/24/32 bit) or IEEE float (32/64 bit) WAV files and mixes all
// channels down to mono. Samples are returned in the range -1.0 .. 1.0.
bool ReadWav(const std::filesystem::path& file, std::vector<float>& mono, WavInfo& info,
             std::string& error);

// Writes a 16-bit PCM mono WAV file. Returns the number of clipped samples via 'clipped'.
bool WriteWav16(const std::filesystem::path& file, const std::vector<float>& mono, int sampleRate,
                size_t& clipped, std::string& error);

// Converts float samples (-1..1) to 16-bit integers with rounding and clipping.
std::vector<int16_t> ToInt16(const std::vector<float>& samples, size_t& clipped);

// Returns true if the buffer starts like a RIFF/WAVE file.
bool LooksLikeWav(const std::vector<uint8_t>& data);

bool ReadFileBytes(const std::filesystem::path& file, std::vector<uint8_t>& data, std::string& error);
// The first n bytes and the size of a file, to find out what it is without reading all of it.
bool ReadFileHead(const std::filesystem::path& file, size_t n, std::vector<uint8_t>& head, uint64_t& size);
bool WriteFileBytes(const std::filesystem::path& file, const std::vector<uint8_t>& data,
                    std::string& error);

} // namespace fsb
