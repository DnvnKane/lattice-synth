#include "lattice/LadderFilter.h"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace lattice {

void LadderFilter::setSampleRate(double sr) { sr_ = sr; }

void LadderFilter::setCutoff(float hz) {
    const double fc = std::clamp(static_cast<double>(hz), 10.0, std::min(24000.0, 0.45 * sr_));
    g_ = std::tan(std::numbers::pi * fc / sr_);
    G_ = g_ / (1.0 + g_);
}

void LadderFilter::setResonance(float r) { k_ = 4.0 * 1.1 * std::clamp(static_cast<double>(r), 0.0, 1.0); }

void LadderFilter::setDrive(float d) {
    driveGain_ = 1.0 + 9.0 * std::clamp(static_cast<double>(d), 0.0, 1.0);
    outGain_ = 1.0 / std::sqrt(driveGain_);
}

void LadderFilter::reset() {
    for (double& s : s_) s = 0.0;
}

float LadderFilter::process(float xIn) {
    // Linear zero-delay-feedback solve of the 4 TPT one-pole stages, with the
    // ladder's input transistor pair modelled as tanh on the summed input.
    const double G = G_;
    const double invOnePlusG = 1.0 / (1.0 + g_);
    const double S = G * G * G * s_[0] * invOnePlusG + G * G * s_[1] * invOnePlusG +
                     G * s_[2] * invOnePlusG + s_[3] * invOnePlusG;
    dcFlip_ = -dcFlip_; // tiny alternating offset keeps the feedback path out of denormals
    // (1+k) restores the low-pass passband that resonance feedback pulls down (manual §4.12).
    // HP and BP passbands are not reduced by the feedback, so they get no compensation.
    const double comp = mode_ == LadderMode::LP ? 1.0 + k_ : 1.0;
    const double x = xIn * driveGain_ * comp;
    const double u = (x - k_ * S) / (1.0 + k_ * G * G * G * G) + dcFlip_;
    const double y0 = std::tanh(u);

    double y[5];
    y[0] = y0;
    double in = y0;
    for (int i = 0; i < 4; ++i) {
        const double v = G * (in - s_[i]);
        const double out = v + s_[i];
        s_[i] = out + v;
        y[i + 1] = out;
        in = out;
    }

    double out = 0.0;
    switch (mode_) {
    case LadderMode::LP: out = slope24_ ? y[4] : y[2]; break;
    case LadderMode::HP:
        out = slope24_ ? y[0] - 4.0 * y[1] + 6.0 * y[2] - 4.0 * y[3] + y[4] : y[0] - 2.0 * y[1] + y[2];
        break;
    case LadderMode::BP: out = slope24_ ? 4.0 * y[2] - 8.0 * y[3] + 4.0 * y[4] : 2.0 * y[1] - 2.0 * y[2]; break;
    }
    return static_cast<float>(out * outGain_);
}

} // namespace lattice
