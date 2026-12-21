// SPDX-License-Identifier: GPL-3.0-or-later
// FixSomeBits UVPConvert - G.722 (64 kbit/s) encoder and decoder
// Copyright (c) 2026 Markus Debus
//
// Implementation of the sub-band ADPCM algorithm described in ITU-T
// Recommendation G.722, mode 1 (64 kbit/s: 6 bits lower band, 2 bits upper band).

#include "g722.h"

namespace fsb {
namespace {

// Quadrature mirror filter coefficients (symmetric half).
const int kQmf[12] = {3, -11, 12, 32, -210, 951, 3876, -805, 362, -156, 53, -11};

// Lower band: quantizer decision levels, output codes, inverse quantizers.
const int kQ6[32] = {0,    35,   72,   110,  150,  190,  233,  276,  323,  370,  422,
                     473,  530,  587,  650,  714,  786,  858,  940,  1023, 1121, 1219,
                     1339, 1458, 1612, 1765, 1980, 2195, 2557, 2919, 0,    0};
const int kIln[32] = {0,  63, 62, 31, 30, 29, 28, 27, 26, 25, 24, 23, 22, 21, 20, 19,
                      18, 17, 16, 15, 14, 13, 12, 11, 10, 9,  8,  7,  6,  5,  4,  0};
const int kIlp[32] = {0,  61, 60, 59, 58, 57, 56, 55, 54, 53, 52, 51, 50, 49, 48, 47,
                      46, 45, 44, 43, 42, 41, 40, 39, 38, 37, 36, 35, 34, 33, 32, 0};
const int kWl[8] = {-60, -30, 58, 172, 334, 538, 1198, 3042};
const int kRl42[16] = {0, 7, 6, 5, 4, 3, 2, 1, 7, 6, 5, 4, 3, 2, 1, 0};
const int kIlb[32] = {2048, 2093, 2139, 2186, 2233, 2282, 2332, 2383, 2435, 2489, 2543,
                      2599, 2656, 2714, 2774, 2834, 2896, 2960, 3025, 3091, 3158, 3228,
                      3298, 3371, 3444, 3520, 3597, 3676, 3756, 3838, 3922, 4008};
const int kQm4[16] = {0,     -20456, -12896, -8968, -6288, -4240, -2584, -1200,
                      20456, 12896,  8968,   6288,  4240,  2584,  1200,  0};
const int kQm6[64] = {
    -136,   -136,   -136,   -136,   -24808, -21904, -19008, -16704, -14984, -13512, -12280,
    -11192, -10232, -9360,  -8576,  -7856,  -7192,  -6576,  -6000,  -5456,  -4944,  -4464,
    -4008,  -3576,  -3168,  -2776,  -2400,  -2032,  -1688,  -1360,  -1040,  -728,   24808,
    21904,  19008,  16704,  14984,  13512,  12280,  11192,  10232,  9360,   8576,   7856,
    7192,   6576,   6000,   5456,   4944,   4464,   4008,   3576,   3168,   2776,   2400,
    2032,   1688,   1360,   1040,   728,    432,    136,    -432,   -136};

// Upper band.
const int kQm2[4] = {-7408, -1616, 7408, 1616};
const int kIhn[3] = {0, 1, 0};
const int kIhp[3] = {0, 3, 2};
const int kWh[3] = {0, -214, 798};
const int kRh2[4] = {2, 1, 2, 1};

inline int Sat16(int v) {
    if (v > 32767) return 32767;
    if (v < -32768) return -32768;
    return v;
}

inline int ScaleFromLog(int nb, int bias) {
    const int wd1 = (nb >> 6) & 31;
    const int wd2 = bias - (nb >> 11);
    const int wd3 = (wd2 < 0) ? (kIlb[wd1] << -wd2) : (kIlb[wd1] >> wd2);
    return wd3 << 2;
}

// Adaptive predictor update (reconstruction, pole and zero predictors).
void UpdatePredictor(G722Band& s, int d) {
    s.d[0] = d;
    s.r[0] = Sat16(s.s + d);
    s.p[0] = Sat16(s.sz + d);

    // Second pole coefficient.
    for (int i = 0; i < 3; ++i) s.sg[i] = s.p[i] >> 15;
    int wd1 = Sat16(s.a[1] * 4);
    int wd2 = (s.sg[0] == s.sg[1]) ? -wd1 : wd1;
    if (wd2 > 32767) wd2 = 32767;
    int wd3 = (s.sg[0] == s.sg[2]) ? 128 : -128;
    wd3 += wd2 >> 7;
    wd3 += (s.a[2] * 32512) >> 15;
    if (wd3 > 12288) wd3 = 12288;
    else if (wd3 < -12288) wd3 = -12288;
    s.ap[2] = wd3;

    // First pole coefficient.
    s.sg[0] = s.p[0] >> 15;
    s.sg[1] = s.p[1] >> 15;
    wd1 = (s.sg[0] == s.sg[1]) ? 192 : -192;
    wd2 = (s.a[1] * 32640) >> 15;
    s.ap[1] = Sat16(wd1 + wd2);
    wd3 = Sat16(15360 - s.ap[2]);
    if (s.ap[1] > wd3) s.ap[1] = wd3;
    else if (s.ap[1] < -wd3) s.ap[1] = -wd3;

    // Zero coefficients.
    wd1 = (d == 0) ? 0 : 128;
    s.sg[0] = d >> 15;
    for (int i = 1; i < 7; ++i) {
        s.sg[i] = s.d[i] >> 15;
        wd2 = (s.sg[i] == s.sg[0]) ? wd1 : -wd1;
        wd3 = (s.b[i] * 32640) >> 15;
        s.bp[i] = Sat16(wd2 + wd3);
    }

    // Delay lines.
    for (int i = 6; i > 0; --i) {
        s.d[i] = s.d[i - 1];
        s.b[i] = s.bp[i];
    }
    for (int i = 2; i > 0; --i) {
        s.r[i] = s.r[i - 1];
        s.p[i] = s.p[i - 1];
        s.a[i] = s.ap[i];
    }

    // Pole and zero section predictions.
    wd1 = Sat16(s.r[1] + s.r[1]);
    wd1 = (s.a[1] * wd1) >> 15;
    wd2 = Sat16(s.r[2] + s.r[2]);
    wd2 = (s.a[2] * wd2) >> 15;
    s.sp = Sat16(wd1 + wd2);

    s.sz = 0;
    for (int i = 6; i > 0; --i) {
        wd1 = Sat16(s.d[i] + s.d[i]);
        s.sz += (s.b[i] * wd1) >> 15;
    }
    s.sz = Sat16(s.sz);
    s.s = Sat16(s.sp + s.sz);
}

void UpdateLowScale(G722Band& s, int code4) {
    int nb = ((s.nb * 127) >> 7) + kWl[kRl42[code4]];
    if (nb < 0) nb = 0;
    else if (nb > 18432) nb = 18432;
    s.nb = nb;
    s.det = ScaleFromLog(nb, 8);
}

void UpdateHighScale(G722Band& s, int code2) {
    int nb = ((s.nb * 127) >> 7) + kWh[kRh2[code2]];
    if (nb < 0) nb = 0;
    else if (nb > 22528) nb = 22528;
    s.nb = nb;
    s.det = ScaleFromLog(nb, 10);
}

void InitBands(G722Band band[2], int x[24]) {
    band[0] = G722Band();
    band[1] = G722Band();
    band[0].det = 32;
    band[1].det = 8;
    for (int i = 0; i < 24; ++i) x[i] = 0;
}

} // namespace

void G722Encoder::Reset() { InitBands(band_, x_); }

void G722Encoder::Encode(const int16_t* pcm, size_t count, uint8_t* out) {
    for (size_t j = 0; j + 1 < count; j += 2) {
        // Transmit QMF: split into lower and upper band.
        for (int i = 0; i < 22; ++i) x_[i] = x_[i + 2];
        x_[22] = pcm[j];
        x_[23] = pcm[j + 1];
        int sumEven = 0, sumOdd = 0;
        for (int i = 0; i < 12; ++i) {
            sumOdd += x_[2 * i] * kQmf[i];
            sumEven += x_[2 * i + 1] * kQmf[11 - i];
        }
        const int xlow = (sumEven + sumOdd) >> 14;
        const int xhigh = (sumEven - sumOdd) >> 14;

        // Lower band: 6-bit adaptive quantizer.
        G722Band& lo = band_[0];
        const int el = Sat16(xlow - lo.s);
        const int wdl = (el >= 0) ? el : -(el + 1);
        int i;
        for (i = 1; i < 30; ++i) {
            if (wdl < ((kQ6[i] * lo.det) >> 12)) break;
        }
        const int ilow = (el < 0) ? kIln[i] : kIlp[i];
        const int ril = ilow >> 2;
        const int dlow = (lo.det * kQm4[ril]) >> 15;
        UpdateLowScale(lo, ril);
        UpdatePredictor(lo, dlow);

        // Upper band: 2-bit adaptive quantizer.
        G722Band& hi = band_[1];
        const int eh = Sat16(xhigh - hi.s);
        const int wdh = (eh >= 0) ? eh : -(eh + 1);
        const int mih = (wdh >= ((564 * hi.det) >> 12)) ? 2 : 1;
        const int ihigh = (eh < 0) ? kIhn[mih] : kIhp[mih];
        const int dhigh = (hi.det * kQm2[ihigh]) >> 15;
        UpdateHighScale(hi, ihigh);
        UpdatePredictor(hi, dhigh);

        *out++ = static_cast<uint8_t>((ihigh << 6) | ilow);
    }
}

void G722Decoder::Reset() { InitBands(band_, x_); }

void G722Decoder::Decode(const uint8_t* in, size_t count, int16_t* pcm) {
    for (size_t j = 0; j < count; ++j) {
        const int code = in[j];
        const int ilow = code & 0x3F;
        const int ihigh = (code >> 6) & 0x03;

        // Lower band.
        G722Band& lo = band_[0];
        int rlow = lo.s + ((lo.det * kQm6[ilow]) >> 15);
        if (rlow > 16383) rlow = 16383;
        else if (rlow < -16384) rlow = -16384;
        const int ril = ilow >> 2;
        const int dlow = (lo.det * kQm4[ril]) >> 15;
        UpdateLowScale(lo, ril);
        UpdatePredictor(lo, dlow);

        // Upper band.
        G722Band& hi = band_[1];
        const int dhigh = (hi.det * kQm2[ihigh]) >> 15;
        int rhigh = dhigh + hi.s;
        if (rhigh > 16383) rhigh = 16383;
        else if (rhigh < -16384) rhigh = -16384;
        UpdateHighScale(hi, ihigh);
        UpdatePredictor(hi, dhigh);

        // Receive QMF: combine both bands into two output samples.
        for (int i = 0; i < 22; ++i) x_[i] = x_[i + 2];
        x_[22] = rlow + rhigh;
        x_[23] = rlow - rhigh;
        int xout1 = 0, xout2 = 0;
        for (int i = 0; i < 12; ++i) {
            xout2 += x_[2 * i] * kQmf[i];
            xout1 += x_[2 * i + 1] * kQmf[11 - i];
        }
        *pcm++ = static_cast<int16_t>(Sat16(xout1 >> 11));
        *pcm++ = static_cast<int16_t>(Sat16(xout2 >> 11));
    }
}

} // namespace fsb
