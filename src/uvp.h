// SPDX-License-Identifier: GPL-3.0-or-later
// FixSomeBits UVPConvert - answering machine file format (uvp)
// Copyright (c) 2026 Markus Debus
//
// A uvp file has no header. It is a sequence of packets, each starting with a
// type byte:
//   0x01..0xFA  audio packet; the byte is the payload length
//   0xFB        comfort noise packet (silence); one byte follows with the noise
//               level in -dBov (0 = full scale); it stands for one frame
// Two variants exist:
//   G.722  80-byte packets, 64 kbit/s, 16 kHz, 10 ms per packet (current format)
//   Speex  narrowband frames (e.g. 38 bytes in mode 5), 8 kHz, 20 ms per packet
//          (older format, read only)
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace fsb {

constexpr int kUvpSampleRate = 16000;
constexpr int kUvpFrameSamples = 160;  // 10 ms
constexpr int kUvpFrameBytes = 80;     // G.722 64 kbit/s
constexpr uint8_t kUvpComfortNoise = 0xFB;

enum class UvpCodec { G722, Speex };

// Sample rate and samples per packet of a variant.
int UvpCodecRate(UvpCodec c);
int UvpFrameSamplesOf(UvpCodec c);
const char* UvpCodecName(UvpCodec c);

struct UvpPacket {
    bool comfortNoise = false;
    uint8_t noiseLevel = 0;       // -dBov, comfort noise only
    std::vector<uint8_t> payload; // G.722, audio only
};

struct UvpStats {
    UvpCodec codec = UvpCodec::G722;
    size_t audioPackets = 0;
    size_t noisePackets = 0;
    size_t trailingBytes = 0;     // bytes after the last complete packet
    double seconds = 0.0;
};

// Parses a uvp file. Returns false if the data does not look like a uvp file.
bool ParseUvp(const std::vector<uint8_t>& data, std::vector<UvpPacket>& packets, UvpStats& stats,
              std::string& error);

enum class NoiseFill { Noise, Silence };

// Decodes packets to float samples at UvpCodecRate(codec).
std::vector<float> DecodeUvp(const std::vector<UvpPacket>& packets, UvpCodec codec, NoiseFill fill);

struct UvpEncodeOptions {
    bool dtx = false;             // encode quiet frames as comfort noise packets
    double dtxThresholdDb = -50.0;
};

// Encodes 16 kHz float samples into uvp file data (always the current G.722 variant).
std::vector<uint8_t> EncodeUvp(const std::vector<float>& samples16k, const UvpEncodeOptions& opt,
                               UvpStats& stats, size_t& clipped);

} // namespace fsb
