// SPDX-License-Identifier: GPL-3.0-or-later
// FixSomeBits UVPConvert - WAV file reading and writing
// Copyright (c) 2026 Markus Debus

#include "wav.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>

namespace fsb {
namespace {

uint16_t Le16(const uint8_t* p) { return static_cast<uint16_t>(p[0] | (p[1] << 8)); }
uint32_t Le32(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
}
void Put16(std::vector<uint8_t>& v, uint16_t x) {
    v.push_back(static_cast<uint8_t>(x));
    v.push_back(static_cast<uint8_t>(x >> 8));
}
void Put32(std::vector<uint8_t>& v, uint32_t x) {
    for (int i = 0; i < 4; ++i) v.push_back(static_cast<uint8_t>(x >> (8 * i)));
}

} // namespace

bool ReadFileBytes(const std::filesystem::path& file, std::vector<uint8_t>& data, std::string& error) {
    std::ifstream in(file, std::ios::binary);
    if (!in) {
        error = "cannot open file";
        return false;
    }
    in.seekg(0, std::ios::end);
    const std::streamoff size = in.tellg();
    in.seekg(0, std::ios::beg);
    if (size < 0) {
        error = "cannot determine file size";
        return false;
    }
    data.resize(static_cast<size_t>(size));
    if (size > 0 && !in.read(reinterpret_cast<char*>(data.data()), size)) {
        error = "read error";
        return false;
    }
    return true;
}

bool ReadFileHead(const std::filesystem::path& file, size_t n, std::vector<uint8_t>& head, uint64_t& size) {
    std::ifstream in(file, std::ios::binary | std::ios::ate);
    const std::streamoff end = in ? std::streamoff(in.tellg()) : -1;
    if (end < 0) return false;
    size = static_cast<uint64_t>(end);
    head.resize(static_cast<size_t>(std::min<uint64_t>(n, size)));
    in.seekg(0, std::ios::beg);
    return head.empty() || bool(in.read(reinterpret_cast<char*>(head.data()), std::streamsize(head.size())));
}

bool WriteFileBytes(const std::filesystem::path& file, const std::vector<uint8_t>& data,
                    std::string& error) {
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    if (!out) {
        error = "cannot create file";
        return false;
    }
    out.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
    out.close(); // the last part is only written here
    if (!out) {
        error = "write error";
        return false;
    }
    return true;
}

bool LooksLikeWav(const std::vector<uint8_t>& d) {
    return d.size() >= 12 && std::memcmp(d.data(), "RIFF", 4) == 0 &&
           std::memcmp(d.data() + 8, "WAVE", 4) == 0;
}

bool ReadWav(const std::filesystem::path& file, std::vector<float>& mono, WavInfo& info,
             std::string& error) {
    std::vector<uint8_t> d;
    if (!ReadFileBytes(file, d, error)) return false;
    if (!LooksLikeWav(d)) {
        error = "not a RIFF/WAVE file";
        return false;
    }

    int format = 0;
    bool haveFmt = false;
    const uint8_t* pcm = nullptr;
    size_t pcmSize = 0;
    size_t pos = 12;
    while (pos + 8 <= d.size()) {
        const uint8_t* ck = d.data() + pos;
        uint32_t ckSize = Le32(ck + 4);
        const size_t body = pos + 8;
        size_t avail = d.size() - body;
        if (std::memcmp(ck, "fmt ", 4) == 0 && ckSize >= 16 && avail >= 16) {
            format = Le16(d.data() + body);
            info.channels = Le16(d.data() + body + 2);
            info.sampleRate = static_cast<int>(Le32(d.data() + body + 4));
            info.bitsPerSample = Le16(d.data() + body + 14);
            if (format == 0xFFFE && ckSize >= 26 && avail >= 26) {
                format = Le16(d.data() + body + 24); // sub-format GUID starts with the format tag
            }
            haveFmt = true;
        } else if (std::memcmp(ck, "data", 4) == 0) {
            if (ckSize > avail) ckSize = static_cast<uint32_t>(avail); // tolerate truncated files
            pcm = d.data() + body;
            pcmSize = ckSize;
        }
        pos = body + ckSize + (ckSize & 1);
    }
    if (!haveFmt) {
        error = "missing fmt chunk";
        return false;
    }
    if (!pcm) {
        error = "missing data chunk";
        return false;
    }
    if (info.channels < 1 || info.sampleRate < 1000 || info.sampleRate > 384000) {
        error = "unsupported channel count or sample rate";
        return false;
    }
    const int bits = info.bitsPerSample;
    if (format == 1 && (bits == 8 || bits == 16 || bits == 24 || bits == 32)) {
        info.isFloat = false;
    } else if (format == 3 && (bits == 32 || bits == 64)) {
        info.isFloat = true;
    } else {
        error = "unsupported WAV encoding (use PCM 8/16/24/32 bit or float 32/64 bit)";
        return false;
    }

    const size_t bytesPerSample = static_cast<size_t>(bits / 8);
    const size_t frameSize = bytesPerSample * static_cast<size_t>(info.channels);
    info.frames = pcmSize / frameSize;
    mono.assign(info.frames, 0.0f);
    for (size_t f = 0; f < info.frames; ++f) {
        double sum = 0.0;
        for (int c = 0; c < info.channels; ++c) {
            const uint8_t* p = pcm + f * frameSize + static_cast<size_t>(c) * bytesPerSample;
            double v = 0.0;
            if (!info.isFloat) {
                switch (bits) {
                case 8: v = (static_cast<int>(p[0]) - 128) / 128.0; break;
                case 16: v = static_cast<int16_t>(Le16(p)) / 32768.0; break;
                case 24: {
                    int32_t x = static_cast<int32_t>(p[0] | (p[1] << 8) | (p[2] << 16));
                    if (x & 0x800000) x |= ~0xFFFFFF;
                    v = x / 8388608.0;
                    break;
                }
                case 32: v = static_cast<int32_t>(Le32(p)) / 2147483648.0; break;
                }
            } else if (bits == 32) {
                float x;
                uint32_t u = Le32(p);
                std::memcpy(&x, &u, 4);
                v = x;
            } else {
                uint64_t u = static_cast<uint64_t>(Le32(p)) | (static_cast<uint64_t>(Le32(p + 4)) << 32);
                double x;
                std::memcpy(&x, &u, 8);
                v = x;
            }
            if (!std::isfinite(v)) v = 0.0;
            sum += v;
        }
        mono[f] = static_cast<float>(sum / info.channels);
    }
    return true;
}

std::vector<int16_t> ToInt16(const std::vector<float>& samples, size_t& clipped) {
    clipped = 0;
    std::vector<int16_t> out(samples.size());
    for (size_t i = 0; i < samples.size(); ++i) {
        double v = std::round(samples[i] * 32768.0); // not lround: long has only 32 bits on Windows
        if (v > 32767) {
            v = 32767;
            ++clipped;
        } else if (v < -32768) {
            v = -32768;
            ++clipped;
        }
        out[i] = static_cast<int16_t>(v);
    }
    return out;
}

bool WriteWav16(const std::filesystem::path& file, const std::vector<float>& mono, int sampleRate,
                size_t& clipped, std::string& error) {
    const std::vector<int16_t> s = ToInt16(mono, clipped);
    const uint32_t dataSize = static_cast<uint32_t>(s.size() * 2);
    std::vector<uint8_t> out;
    out.reserve(44 + dataSize);
    out.insert(out.end(), {'R', 'I', 'F', 'F'});
    Put32(out, 36 + dataSize);
    out.insert(out.end(), {'W', 'A', 'V', 'E', 'f', 'm', 't', ' '});
    Put32(out, 16);
    Put16(out, 1);                                   // PCM
    Put16(out, 1);                                   // mono
    Put32(out, static_cast<uint32_t>(sampleRate));
    Put32(out, static_cast<uint32_t>(sampleRate) * 2);
    Put16(out, 2);
    Put16(out, 16);
    out.insert(out.end(), {'d', 'a', 't', 'a'});
    Put32(out, dataSize);
    for (int16_t v : s) Put16(out, static_cast<uint16_t>(v));
    return WriteFileBytes(file, out, error);
}

} // namespace fsb
