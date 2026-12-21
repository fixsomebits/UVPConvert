// SPDX-License-Identifier: GPL-3.0-or-later
// FixSomeBits UVPConvert - G.722 (64 kbit/s) encoder and decoder
// Copyright (c) 2026 Markus Debus
#pragma once

#include <cstdint>
#include <cstddef>

namespace fsb {

// State of one sub-band ADPCM coder (lower or upper band).
struct G722Band {
    int s = 0;      // predicted signal
    int sp = 0;     // pole-section prediction
    int sz = 0;     // zero-section prediction
    int r[3] = {};  // reconstructed signal
    int a[3] = {};  // pole predictor coefficients
    int ap[3] = {};
    int p[3] = {};  // partially reconstructed signal
    int d[7] = {};  // quantized difference signal
    int b[7] = {};  // zero predictor coefficients
    int bp[7] = {};
    int sg[7] = {};
    int nb = 0;     // log scale factor
    int det = 0;    // scale factor
};

// G.722 coder in 64 kbit/s mode: 16 kHz, 16-bit samples in, one byte per two samples out.
class G722Encoder {
public:
    G722Encoder() { Reset(); }
    void Reset();
    // Encodes 'count' samples (must be even) into count/2 bytes.
    void Encode(const int16_t* pcm, size_t count, uint8_t* out);
private:
    G722Band band_[2];
    int x_[24] = {};
};

class G722Decoder {
public:
    G722Decoder() { Reset(); }
    void Reset();
    // Decodes 'count' bytes into count*2 samples.
    void Decode(const uint8_t* in, size_t count, int16_t* pcm);
private:
    G722Band band_[2];
    int x_[24] = {};
};

} // namespace fsb
