#include "lattice/Envelope.h"
#include <algorithm>
#include <cmath>

namespace lattice {
namespace {
constexpr float kAttackTarget = 1.5f;    // RC charges towards 1.5 and is stopped at 1.0 (concave attack)
constexpr float kIdleThreshold = 1e-5f;  // below this, release snaps to 0 (no denormals)
float clampTime(float t) { return std::clamp(t, 0.002f, 10.0f); }
} // namespace

void Envelope::setSampleRate(double sr) {
    sr_ = sr;
    updateCoefficients();
}

void Envelope::setParams(float delayS, float attackS, float decayS, float sustain, float releaseS) {
    delayS_ = std::clamp(delayS, 0.0f, 10.0f);
    attackS_ = clampTime(attackS);
    decayS_ = clampTime(decayS);
    sustain_ = std::clamp(sustain, 0.0f, 1.0f);
    releaseS_ = clampTime(releaseS);
    updateCoefficients();
}

void Envelope::updateCoefficients() {
    // Attack: 1.5 * (1 - c^n) = 1  =>  c^n = 1/3 after attack time.
    attackCoef_ = static_cast<float>(std::exp(std::log(1.0 / 3.0) / (attackS_ * sr_)));
    // Decay/release: within 1% (x0.01) of target after the stage time.
    decayCoef_ = static_cast<float>(std::exp(-std::log(100.0) / (decayS_ * sr_)));
    releaseCoef_ = static_cast<float>(std::exp(-std::log(100.0) / (releaseS_ * sr_)));
    sustainCoef_ = static_cast<float>(std::exp(-1.0 / (0.005 * sr_))); // sustain-knob changes glide over ~5 ms
    delaySamples_ = std::lround(delayS_ * sr_);
}

void Envelope::gateOn() {
    delayCounter_ = 0;
    stage_ = delaySamples_ > 0 ? Stage::Delay : Stage::Attack;
}

void Envelope::gateOff() {
    if (stage_ != Stage::Idle) stage_ = Stage::Release;
}

void Envelope::reset() {
    stage_ = Stage::Idle;
    level_ = 0.0f;
    delayCounter_ = 0;
}

float Envelope::process() {
    switch (stage_) {
    case Stage::Idle:
        break;
    case Stage::Delay:
        if (++delayCounter_ >= delaySamples_) stage_ = Stage::Attack;
        break;
    case Stage::Attack:
        level_ = kAttackTarget + attackCoef_ * (level_ - kAttackTarget);
        if (level_ >= 1.0f) {
            level_ = 1.0f;
            stage_ = Stage::Decay;
        }
        break;
    case Stage::Decay:
        level_ = sustain_ + decayCoef_ * (level_ - sustain_);
        if (std::fabs(level_ - sustain_) < kIdleThreshold) {
            level_ = sustain_;
            stage_ = Stage::Sustain;
        }
        break;
    case Stage::Sustain:
        level_ = sustain_ + sustainCoef_ * (level_ - sustain_); // follows sustain changes without a step
        break;
    case Stage::Release:
        level_ *= releaseCoef_;
        if (level_ < kIdleThreshold) {
            level_ = 0.0f;
            stage_ = Stage::Idle;
        }
        break;
    }
    return level_;
}
} // namespace lattice
