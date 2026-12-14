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

inline double blepSaw(double phase, double dt) { return 2.0 * phase - 1.0 - polyBlep(phase, dt); }

// Reflective (triangle) wavefolder: identity on [-1, 1], folds beyond.
inline double fold(double x) {
    double u = frac((x + 1.0) * 0.25);
    return u < 0.5 ? 4.0 * u - 1.0 : 3.0 - 4.0 * u;
}
// Antiderivative of fold(): periodic (fold averages to zero over a period), written in u = frac((x+1)/4).
inline double foldAntiderivative(double x) {
    double u = frac((x + 1.0) * 0.25);
    return u < 0.5 ? 8.0 * u * u - 4.0 * u : 12.0 * u - 8.0 * u * u - 4.0;
}

// First-order ADAA: the average of fold() over the segment from the previous input to this one.
// Suppresses the aliasing from the fold's sharp corners.
inline double foldAdaa(double x, double prev) {
    const double d = x - prev;
    if (std::fabs(d) < 1e-6) return fold(0.5 * (x + prev));
    return (foldAntiderivative(x) - foldAntiderivative(prev)) / d;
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
    foldPrev_ = 0.0;
    foldDown16_.reset();
    foldDown8_.reset();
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
        // Triangle (peak +1 at phase 0, trough -1 at phase 0.5) and Metalizer fold, computed at 4 exact
        // sub-steps per sample (16x the host rate) with ADAA on the fold, then decimated. The triangle
        // always takes this path (the fold is the identity at metal 0), so engaging the Metalizer never
        // shifts its timing.
        double sub4[4];
        double prev = foldPrev_;
        const double gain = 1.0 + 7.0 * p_.metal;
        for (int k = 0; k < 4; ++k) {
            // exact triangle at the sub-step phase (corner kinks are handled by the 16x rate + ADAA)
            const double q = frac(ph - 0.75 * dt + (k + 1) * 0.25 * dt);
            const double d = (4.0 * std::fabs(q - 0.5) - 1.0) * gain;
            sub4[k] = foldAdaa(d, prev);
            prev = d;
        }
        foldPrev_ = prev;
        foldDown16_.push(static_cast<float>(sub4[0]));
        foldDown16_.push(static_cast<float>(sub4[1]));
        foldDown8_.push(foldDown16_.output());
        foldDown16_.push(static_cast<float>(sub4[2]));
        foldDown16_.push(static_cast<float>(sub4[3]));
        foldDown8_.push(foldDown16_.output());
        out += p_.tri * foldDown8_.output();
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
