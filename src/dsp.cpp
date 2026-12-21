// SPDX-License-Identifier: GPL-3.0-or-later
// FixSomeBits UVPConvert - audio processing (resampling, filters, dynamics)
// Copyright (c) 2026 Markus Debus

#include "dsp.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace fsb {
namespace {

const double kPi = 3.14159265358979323846;

double DbToLin(double db) { return std::pow(10.0, db / 20.0); }
double LinToDb(double lin) { return lin > 1e-10 ? 20.0 * std::log10(lin) : -200.0; }

// Second-order IIR section (coefficients per the RBJ audio EQ cookbook).
struct Biquad {
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;

    static Biquad Make(double b0, double b1, double b2, double a0, double a1, double a2) {
        Biquad q;
        q.b0 = b0 / a0;
        q.b1 = b1 / a0;
        q.b2 = b2 / a0;
        q.a1 = a1 / a0;
        q.a2 = a2 / a0;
        return q;
    }
    static Biquad HighPass(double fs, double f, double Q) {
        const double w = 2 * kPi * f / fs, c = std::cos(w), al = std::sin(w) / (2 * Q);
        return Make((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al);
    }
    static Biquad LowPass(double fs, double f, double Q) {
        const double w = 2 * kPi * f / fs, c = std::cos(w), al = std::sin(w) / (2 * Q);
        return Make((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + al, -2 * c, 1 - al);
    }
    static Biquad Peak(double fs, double f, double db, double Q) {
        const double A = std::pow(10.0, db / 40.0), w = 2 * kPi * f / fs, c = std::cos(w),
                     al = std::sin(w) / (2 * Q);
        return Make(1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A);
    }
    static Biquad Shelf(double fs, double f, double db, bool high) {
        const double A = std::pow(10.0, db / 40.0), w = 2 * kPi * f / fs, c = std::cos(w),
                     al = std::sin(w) / 2 * std::sqrt(2.0), sa = 2 * std::sqrt(A) * al;
        if (high)
            return Make(A * ((A + 1) + (A - 1) * c + sa), -2 * A * ((A - 1) + (A + 1) * c),
                        A * ((A + 1) + (A - 1) * c - sa), (A + 1) - (A - 1) * c + sa,
                        2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - sa);
        return Make(A * ((A + 1) - (A - 1) * c + sa), 2 * A * ((A - 1) - (A + 1) * c),
                    A * ((A + 1) - (A - 1) * c - sa), (A + 1) + (A - 1) * c + sa,
                    -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - sa);
    }
    void Apply(std::vector<float>& s) const {
        double z1 = 0, z2 = 0;
        for (float& x : s) {
            const double in = x;
            const double out = b0 * in + z1;
            z1 = b1 * in - a1 * out + z2;
            z2 = b2 * in - a2 * out;
            x = static_cast<float>(out);
        }
    }
};

// 4th-order Butterworth = two biquads with these Q values.
const double kButter4Q[2] = {0.54119610, 1.30656296};

double Sinc(double x) { return std::fabs(x) < 1e-12 ? 1.0 : std::sin(kPi * x) / (kPi * x); }

double BesselI0(double x) {
    double sum = 1.0, term = 1.0;
    for (int k = 1; k < 50; ++k) {
        term *= (x / (2.0 * k)) * (x / (2.0 * k));
        sum += term;
        if (term < sum * 1e-12) break;
    }
    return sum;
}

// Frame-wise RMS envelope (10 ms) used by trim.
std::vector<double> BlockRms(const std::vector<float>& s, size_t block) {
    std::vector<double> r;
    for (size_t i = 0; i < s.size(); i += block) {
        const size_t e = std::min(s.size(), i + block);
        double acc = 0;
        for (size_t k = i; k < e; ++k) acc += double(s[k]) * s[k];
        r.push_back(std::sqrt(acc / double(e - i)));
    }
    return r;
}

void Trim(std::vector<float>& s, int fs, double thresholdDb) {
    const size_t block = static_cast<size_t>(fs / 100);
    const std::vector<double> r = BlockRms(s, block);
    const double thr = DbToLin(thresholdDb);
    size_t first = r.size(), last = 0;
    for (size_t i = 0; i < r.size(); ++i) {
        if (r[i] > thr) {
            if (first == r.size()) first = i;
            last = i;
        }
    }
    if (first == r.size()) {
        s.clear();
        return;
    }
    const size_t margin = static_cast<size_t>(fs / 20); // keep 50 ms before and after
    size_t begin = first * block, end = std::min(s.size(), (last + 1) * block);
    begin = begin > margin ? begin - margin : 0;
    end = std::min(s.size(), end + margin);
    s = std::vector<float>(s.begin() + static_cast<std::ptrdiff_t>(begin),
                           s.begin() + static_cast<std::ptrdiff_t>(end));
}

// Smoothed level detector shared by gate and compressor (in dB).
std::vector<double> LevelDb(const std::vector<float>& s, int fs, double attackMs, double releaseMs) {
    const double ca = std::exp(-1.0 / (fs * attackMs / 1000.0));
    const double cr = std::exp(-1.0 / (fs * releaseMs / 1000.0));
    std::vector<double> lv(s.size());
    double env = 0;
    for (size_t i = 0; i < s.size(); ++i) {
        const double x = double(s[i]) * s[i];
        const double c = x > env ? ca : cr;
        env = c * env + (1 - c) * x;
        lv[i] = 10.0 * std::log10(env + 1e-20);
    }
    return lv;
}

void Gate(std::vector<float>& s, int fs, double thresholdDb) {
    const std::vector<double> lv = LevelDb(s, fs, 2.0, 60.0);
    const double floorGain = DbToLin(-40.0);
    const size_t hold = static_cast<size_t>(fs * 0.08);
    const double ca = std::exp(-1.0 / (fs * 0.002)), cr = std::exp(-1.0 / (fs * 0.08));
    double g = floorGain;
    size_t openUntil = 0;
    for (size_t i = 0; i < s.size(); ++i) {
        if (lv[i] > thresholdDb) openUntil = i + hold;
        const double target = (i < openUntil) ? 1.0 : floorGain;
        const double c = target > g ? ca : cr;
        g = c * g + (1 - c) * target;
        s[i] = static_cast<float>(s[i] * g);
    }
}

void Compress(std::vector<float>& s, int fs, double thresholdDb, double ratio) {
    const std::vector<double> lv = LevelDb(s, fs, 5.0, 150.0);
    const double knee = 6.0;
    for (size_t i = 0; i < s.size(); ++i) {
        const double over = lv[i] - thresholdDb;
        double reduce = 0.0;
        if (over >= knee / 2) {
            reduce = over * (1.0 - 1.0 / ratio);
        } else if (over > -knee / 2) {
            const double t = over + knee / 2;
            reduce = (1.0 - 1.0 / ratio) * t * t / (2 * knee);
        }
        s[i] = static_cast<float>(s[i] * DbToLin(-reduce));
    }
}

void Fade(std::vector<float>& s, int fs, double inMs, double outMs) {
    const size_t nIn = std::min(s.size(), static_cast<size_t>(fs * inMs / 1000.0));
    const size_t nOut = std::min(s.size(), static_cast<size_t>(fs * outMs / 1000.0));
    for (size_t i = 0; i < nIn; ++i) s[i] *= static_cast<float>(double(i) / nIn);
    for (size_t i = 0; i < nOut; ++i) s[s.size() - 1 - i] *= static_cast<float>(double(i) / nOut);
}

void ApplyGain(std::vector<float>& s, double db) {
    const float g = static_cast<float>(DbToLin(db));
    for (float& x : s) x *= g;
}

} // namespace

bool ProcessOptions::Any() const {
    return trim || highpassHz > 0 || lowpassHz > 0 || bassDb != 0 || trebleDb != 0 || !eq.empty() ||
           gate || compress || gainDb != 0 || normalize || fadeInMs > 0 || fadeOutMs > 0;
}

std::string ProcessOptions::Describe() const {
    std::string r;
    char buf[160];
    auto add = [&](const char* t) {
        if (!r.empty()) r += ", ";
        r += t;
    };
    if (trim) { std::snprintf(buf, sizeof buf, "trim %.0f dBFS", trimThresholdDb); add(buf); }
    if (highpassHz > 0) { std::snprintf(buf, sizeof buf, "highpass %.0f Hz", highpassHz); add(buf); }
    if (lowpassHz > 0) { std::snprintf(buf, sizeof buf, "lowpass %.0f Hz", lowpassHz); add(buf); }
    if (bassDb != 0) { std::snprintf(buf, sizeof buf, "bass %+.1f dB @ %.0f Hz", bassDb, bassHz); add(buf); }
    if (trebleDb != 0) { std::snprintf(buf, sizeof buf, "treble %+.1f dB @ %.0f Hz", trebleDb, trebleHz); add(buf); }
    for (const EqBand& b : eq) {
        std::snprintf(buf, sizeof buf, "eq %+.1f dB @ %.0f Hz (Q %.2f)", b.gainDb, b.freq, b.q);
        add(buf);
    }
    if (gate) { std::snprintf(buf, sizeof buf, "gate %.0f dBFS", gateThresholdDb); add(buf); }
    if (compress) { std::snprintf(buf, sizeof buf, "compress %.0f dBFS %.1f:1", compThresholdDb, compRatio); add(buf); }
    if (gainDb != 0) { std::snprintf(buf, sizeof buf, "gain %+.1f dB", gainDb); add(buf); }
    if (normalize) { std::snprintf(buf, sizeof buf, "normalize %.1f dBFS", normalizeDb); add(buf); }
    if (fadeInMs > 0) { std::snprintf(buf, sizeof buf, "fade-in %.0f ms", fadeInMs); add(buf); }
    if (fadeOutMs > 0) { std::snprintf(buf, sizeof buf, "fade-out %.0f ms", fadeOutMs); add(buf); }
    return r;
}

std::vector<float> Resample(const std::vector<float>& in, int inRate, int outRate) {
    if (inRate == outRate || in.empty()) return in;
    const double ratio = double(outRate) / inRate;
    const double cutoff = 0.97 * std::min(1.0, ratio); // relative to the input Nyquist frequency
    const int zeroCrossings = 24;
    const double halfWidth = zeroCrossings / cutoff; // in input samples
    const double beta = 8.6;
    const double i0beta = BesselI0(beta);

    // Tabulated kernel (Kaiser-windowed sinc), linearly interpolated.
    const int perSample = 512;
    const size_t tableLen = static_cast<size_t>(std::ceil(halfWidth * perSample)) + 2;
    std::vector<double> table(tableLen);
    for (size_t i = 0; i < tableLen; ++i) {
        const double x = double(i) / perSample;
        const double r = x / halfWidth;
        const double w = r < 1.0 ? BesselI0(beta * std::sqrt(1.0 - r * r)) / i0beta : 0.0;
        table[i] = cutoff * Sinc(cutoff * x) * w;
    }
    auto kernel = [&](double x) {
        const double p = std::fabs(x) * perSample;
        const size_t i = static_cast<size_t>(p);
        if (i + 1 >= tableLen) return 0.0;
        const double f = p - double(i);
        return table[i] + (table[i + 1] - table[i]) * f;
    };

    const size_t outLen = static_cast<size_t>(std::floor(double(in.size()) * ratio));
    std::vector<float> out(outLen);
    const long long n = static_cast<long long>(in.size());
    for (size_t j = 0; j < outLen; ++j) {
        const double t = double(j) / ratio;
        const long long k0 = static_cast<long long>(std::ceil(t - halfWidth));
        const long long k1 = static_cast<long long>(std::floor(t + halfWidth));
        double acc = 0.0;
        for (long long k = std::max(0LL, k0); k <= std::min(n - 1, k1); ++k)
            acc += in[static_cast<size_t>(k)] * kernel(double(k) - t);
        out[j] = static_cast<float>(acc);
    }
    return out;
}

void Process(std::vector<float>& s, int fs, const ProcessOptions& o) {
    if (s.empty()) return;
    if (o.trim) Trim(s, fs, o.trimThresholdDb);
    const double nyq = fs / 2.0;
    if (o.highpassHz > 0 && o.highpassHz < nyq * 0.95)
        for (double q : kButter4Q) Biquad::HighPass(fs, o.highpassHz, q).Apply(s);
    if (o.lowpassHz > 0 && o.lowpassHz < nyq * 0.95)
        for (double q : kButter4Q) Biquad::LowPass(fs, o.lowpassHz, q).Apply(s);
    if (o.bassDb != 0) Biquad::Shelf(fs, std::min(o.bassHz, nyq * 0.9), o.bassDb, false).Apply(s);
    if (o.trebleDb != 0) Biquad::Shelf(fs, std::min(o.trebleHz, nyq * 0.9), o.trebleDb, true).Apply(s);
    for (const EqBand& b : o.eq)
        if (b.freq > 0 && b.freq < nyq * 0.95) Biquad::Peak(fs, b.freq, b.gainDb, b.q).Apply(s);
    if (o.gate) Gate(s, fs, o.gateThresholdDb);
    if (o.compress) Compress(s, fs, o.compThresholdDb, o.compRatio);
    if (o.gainDb != 0) ApplyGain(s, o.gainDb);
    if (o.normalize) {
        const double peak = PeakDb(s);
        if (peak > -150) ApplyGain(s, o.normalizeDb - peak);
    }
    if (o.fadeInMs > 0 || o.fadeOutMs > 0) Fade(s, fs, o.fadeInMs, o.fadeOutMs);
}

double PeakDb(const std::vector<float>& s) {
    double p = 0;
    for (float x : s) p = std::max(p, double(std::fabs(x)));
    return LinToDb(p);
}

double RmsDb(const std::vector<float>& s) {
    if (s.empty()) return -200.0;
    double acc = 0;
    for (float x : s) acc += double(x) * x;
    return LinToDb(std::sqrt(acc / s.size()));
}

} // namespace fsb
