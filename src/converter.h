// SPDX-License-Identifier: GPL-3.0-or-later
// FixSomeBits UVPConvert - conversion logic shared by the command line and the GUI
// Copyright (c) 2026 Markus Debus
#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include "dsp.h"
#include "mp3.h"
#include "uvp.h"
#include "wav.h"

namespace fsb {

enum class Format { Uvp, Wav, Mp3 };

// Target format; Auto = uvp sources become MP3, everything else becomes uvp.
enum class Target { Auto, Uvp, Wav, Mp3 };

const char* FormatExtension(Format f); // ".uvp", ".wav", ".mp3"

struct ConvertSettings {
    ProcessOptions proc;
    Target target = Target::Auto;
    int outRate = 0;                   // WAV/MP3 sample rate, 0 = like the source
    int mp3Kbps = 64;                  // MP3 bit rate
    NoiseFill fill = NoiseFill::Noise; // uvp sources: how pauses are decoded
    UvpEncodeOptions enc;              // uvp target
};

// An input file, loaded and decoded.
struct SourceAudio {
    Format format = Format::Wav;
    bool isUvp = false;
    std::vector<float> samples;     // mono at 'rate' (uvp: pauses as soft noise)
    std::vector<UvpPacket> packets; // uvp only
    int rate = 0;
    UvpStats uvp;
    WavInfo wav;
    Mp3Info mp3;
    double Seconds() const { return rate ? double(samples.size()) / rate : 0.0; }
};

bool LoadSource(const std::filesystem::path& file, SourceAudio& src, std::string& error);

// The format a source is converted to with the given target setting.
Format ResolveTarget(const SourceAudio& src, Target t);

// The converted result. 'samples' is what the output will sound like: for uvp
// and MP3 targets the encoded file decoded again.
struct Rendered {
    Format format = Format::Wav;
    std::vector<float> samples;
    int rate = 0;
    std::vector<uint8_t> fileData; // uvp and MP3 targets
    UvpStats uvp;                  // uvp target
    int mp3Kbps = 0;               // MP3 target
    size_t clipped = 0;
};

bool Render(const SourceAudio& src, const ConvertSettings& s, Rendered& out, std::string& error);

bool WriteRendered(const Rendered& r, const std::filesystem::path& out, std::string& error);

// Default output path in 'dir' (empty = folder of the source) for the target format:
//   uvp source:   uvp.0.000 -> uvp.0.000.wav / uvp.0.000.mp3 (uvp target: same name)
//   other source: greeting.wav -> greeting.uvp / greeting.mp3
// 'name' replaces the generated file name if not empty.
// If the result would be the source file itself, "-converted" is added to the name.
std::filesystem::path DefaultOutputPath(const std::filesystem::path& in, const std::filesystem::path& dir,
                                        const SourceAudio& src, Format target,
                                        const std::filesystem::path& name = {});

// Do both paths mean the same file?
bool SamePath(const std::filesystem::path& a, const std::filesystem::path& b);

// Builds a 16-bit PCM WAV file image in memory (for playback).
std::vector<uint8_t> MakeWavImage(const std::vector<float>& mono, int rate);

} // namespace fsb
