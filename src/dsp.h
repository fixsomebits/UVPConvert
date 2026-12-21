// SPDX-License-Identifier: GPL-3.0-or-later
// FixSomeBits UVPConvert - audio processing (resampling, filters, dynamics)
// Copyright (c) 2026 Markus Debus
#pragma once

#include <string>
#include <vector>

namespace fsb {

struct EqBand {
    double freq = 1000.0;
    double gainDb = 0.0;
    double q = 1.0;
};

// All sound options. NaN / 0 / false means "not used".
struct ProcessOptions {
    bool trim = false;
    double trimThresholdDb = -45.0;
    double highpassHz = 0.0;
    double lowpassHz = 0.0;
    double bassDb = 0.0;
    double bassHz = 200.0;
    double trebleDb = 0.0;
    double trebleHz = 3000.0;
    std::vector<EqBand> eq;
    bool gate = false;
    double gateThresholdDb = -50.0;
    bool compress = false;
    double compThresholdDb = -24.0;
    double compRatio = 3.0;
    double gainDb = 0.0;
    bool normalize = false;
    double normalizeDb = -1.0;
    double fadeInMs = 0.0;
    double fadeOutMs = 0.0;

    bool Any() const;
    std::string Describe() const;
};

// High-quality windowed-sinc sample rate conversion.
std::vector<float> Resample(const std::vector<float>& in, int inRate, int outRate);

// Applies all configured processing steps in a fixed, sensible order.
void Process(std::vector<float>& s, int sampleRate, const ProcessOptions& opt);

double PeakDb(const std::vector<float>& s);
double RmsDb(const std::vector<float>& s);

} // namespace fsb
