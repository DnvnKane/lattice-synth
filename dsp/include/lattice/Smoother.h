#pragma once
#include <cmath>

namespace lattice {

// One-pole parameter smoother.
class Smoother {
public:
    void setSampleRate(double sr, float timeS = 0.02f) {
        coef_ = static_cast<float>(std::exp(-1.0 / (static_cast<double>(timeS) * sr)));
    }
    void setTarget(float v) { target_ = v; }
    void snap(float v) { target_ = current_ = v; }
    float next() {
        current_ = target_ + coef_ * (current_ - target_);
        if (std::fabs(current_ - target_) < 1e-9f) current_ = target_;
        return current_;
    }
    float current() const { return current_; }

private:
    float coef_ = 0.0f, target_ = 0.0f, current_ = 0.0f;
};

} // namespace lattice
