#include "lattice/Vco.h"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace lattice {
namespace {
constexpr double kTwoPi = 2.0 * std::numbers::pi;

inline double frac(double x) { return x - std::floor(x); }

// Band-limited step residual (2-sample polynomial).
inline double polyBlep(double t, double dt) {
    if (t < dt) {
        t /= dt;
        return t + t - t * t - 1.0;
    }
    if (t > 1.0 - dt) {
        t = (t - 1.0) / dt;
        return t * t + t + t + 1.0;
    }
    return 0.0;
}

// Band-limited ramp residual (integrated polyBlep).
inline double polyBlamp(double t, double dt) {
    if (t < dt) {
        t = t / dt - 1.0;
        return -1.0 / 3.0 * t * t * t;
    }
    if (t > 1.0 - dt) {
        t = (t - 1.0) / dt + 1.0;
        return 1.0 / 3.0 * t * t * t;
    }
    return 0.0;
}

inline double blepSaw(double phase, double dt) { return 2.0 * phase - 1.0 - polyBlep(phase, dt); }

// Reflective (triangle) wavefolder: identity on [-1, 1], folds beyond.
inline double fold(double x) {
    double u = frac((x + 1.0) * 0.25);
    return u < 0.5 ? 4.0 * u - 1.0 : 3.0 - 4.0 * u;
}
} // namespace

void Vco::setSampleRate(double sr) {
    sr_ = sr;
    driftPeriod_ = std::max(1L, std::lround(0.7 * sr));                     // new random target every 0.7 s
    driftCoef_ = static_cast<float>(std::exp(-kTwoPi * 0.8 / sr));          // ~0.8 Hz glide to the target
}

void Vco::setDrift(float cents, uint32_t seed) {
    driftCents_ = std::max(0.0f, cents);
    rng_.seed(seed);
    driftValue_ = driftTarget_ = 0.0f;
    driftCounter_ = 0;
}

void Vco::reset(float phase) {
    phase_ = frac(phase);
    subFlip_ = false;
    ultraLfoB_ = 0.0;
    ultraLfoC_ = 0.25;
}

float Vco::nextDrift() {
    if (driftCents_ <= 0.0f) return 0.0f;
    if (driftCounter_-- <= 0) {
        driftCounter_ = driftPeriod_;
        driftTarget_ = std::uniform_real_distribution<float>(-1.0f, 1.0f)(rng_);
    }
    driftValue_ = driftTarget_ + driftCoef_ * (driftValue_ - driftTarget_);
    return driftValue_ * driftCents_;
}

float Vco::process(float freqHz) {
    const double f = freqHz * std::exp2(nextDrift() / 1200.0);
    const double dt = std::clamp(f / sr_, 0.0, 0.45);
    const double ph = phase_;
    double out = 0.0;

    if (p_.saw > 0.0f) {
        double saw = blepSaw(ph, dt);
        if (p_.ultra > 0.0f) {
            // Ultrasaw: two copies whose phase offsets are swept by slow internal LFOs (0.63 / 1.07 Hz).
            const double depth = 0.15 * p_.ultra;
            const double offB = depth * std::sin(kTwoPi * ultraLfoB_);
            const double offC = depth * std::sin(kTwoPi * ultraLfoC_);
            saw += p_.ultra * 0.5 * (blepSaw(frac(ph + 1.0 + offB), dt) + blepSaw(frac(ph + 1.0 + offC), dt));
        }
        out += p_.saw * saw;
    }

    if (p_.square > 0.0f) {
        const double duty = 0.5 - 0.45 * std::clamp(p_.pw, 0.0f, 1.0f);
        double sq = ph < duty ? 1.0 : -1.0;
        sq += polyBlep(ph, dt) - polyBlep(frac(ph + 1.0 - duty), dt);
        out += p_.square * (sq - (2.0 * duty - 1.0)); // remove DC so narrow pulses don't thump
    }

    if (p_.tri > 0.0f) {
        // Peak +1 at phase 0, trough -1 at phase 0.5; slope 4/cycle, corners band-limited with polyBLAMP.
        double tri = 4.0 * std::fabs(ph - 0.5) - 1.0;
        tri += 4.0 * dt * (polyBlamp(ph, dt) - polyBlamp(frac(ph + 0.5), dt));
        if (p_.metal > 0.0f) tri = fold(tri * (1.0 + 7.0 * p_.metal));
        out += p_.tri * tri;
    }

    if (p_.sub > 0.0f) {
        const double subPh = 0.5 * (ph + (subFlip_ ? 1.0 : 0.0));
        const double s = std::sin(kTwoPi * subPh);
        const double w = std::clamp(p_.subWave, 0.0f, 1.0f);
        const double k = 1.0 + 9.0 * w;
        const double shaped = std::tanh(k * s) / std::tanh(k);
        out += p_.sub * ((1.0 - w) * s + w * shaped);
    }

    phase_ += dt;
    if (phase_ >= 1.0) {
        phase_ -= 1.0;
        subFlip_ = !subFlip_;
    }
    ultraLfoB_ = frac(ultraLfoB_ + 0.63 / sr_);
    ultraLfoC_ = frac(ultraLfoC_ + 1.07 / sr_);
    return static_cast<float>(out);
}
} // namespace lattice
