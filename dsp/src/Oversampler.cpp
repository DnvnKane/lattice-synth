#include "lattice/Oversampler.h"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace lattice {
namespace {
// Zeroth-order modified Bessel function, for the Kaiser window.
double besselI0(double x) {
    double sum = 1.0, term = 1.0;
    for (int k = 1; k < 50; ++k) {
        term *= (x / (2.0 * k)) * (x / (2.0 * k));
        sum += term;
    }
    return sum;
}

// Kaiser-windowed half-band low-pass (cutoff fs/4), beta 9 (~90 dB stopband).
std::vector<float> designHalfband(int taps) {
    constexpr double beta = 9.0;
    std::vector<float> h(static_cast<size_t>(taps));
    const int mid = (taps - 1) / 2;
    double sum = 0.0;
    for (int i = 0; i < taps; ++i) {
        const int n = i - mid;
        const double sinc = n == 0 ? 0.5 : std::sin(std::numbers::pi * n / 2.0) / (std::numbers::pi * n);
        const double r = static_cast<double>(n) / mid;
        const double w = besselI0(beta * std::sqrt(1.0 - r * r)) / besselI0(beta);
        h[static_cast<size_t>(i)] = static_cast<float>(sinc * w);
        sum += sinc * w;
    }
    for (float& c : h) c = static_cast<float>(c / sum); // unity DC gain
    return h;
}

// Stage tap counts (4m+3 so the half-band zeros fall on even offsets).
// Long stage runs at 2x: passband to 18 kHz, stopband from ~28 kHz at a 48 kHz base rate.
constexpr int kLongTaps = 63;
// Short stage runs at 4x: its transition band is wide because the long stage already removed 24-48 kHz.
constexpr int kShortTaps = 23;
} // namespace

HalfbandFir::HalfbandFir(int taps) : h_(designHalfband(taps)), buf_(static_cast<size_t>(taps), 0.0f) {}

void HalfbandFir::reset() {
    std::fill(buf_.begin(), buf_.end(), 0.0f);
    pos_ = 0;
}

void HalfbandFir::push(float x) {
    pos_ = pos_ == 0 ? static_cast<int>(buf_.size()) - 1 : pos_ - 1;
    buf_[static_cast<size_t>(pos_)] = x;
}

float HalfbandFir::output() const {
    const size_t n = buf_.size();
    double acc = 0.0;
    size_t idx = static_cast<size_t>(pos_);
    for (size_t i = 0; i < n; ++i) {
        acc += static_cast<double>(h_[i]) * buf_[idx];
        if (++idx == n) idx = 0;
    }
    return static_cast<float>(acc);
}

Oversampler4x::Oversampler4x()
    : upLong_(kLongTaps), upShort_(kShortTaps), downShort_(kShortTaps), downLong_(kLongTaps) {}

void Oversampler4x::reset() {
    upLong_.reset();
    upShort_.reset();
    downShort_.reset();
    downLong_.reset();
}

int Oversampler4x::latencySamples() const {
    // Each stage delays by its group delay at its own rate; up and down chains are mirror images.
    const double base = 2.0 * (upLong_.groupDelay() / 2.0 + upShort_.groupDelay() / 4.0);
    return static_cast<int>(std::ceil(base));
}

int Oversampler4x::downsampleLatency() const {
    return static_cast<int>(std::lround(downShort_.groupDelay() / 4.0 + downLong_.groupDelay() / 2.0));
}

void Oversampler4x::upsample(float in, float out[4]) {
    float mid[2];
    upLong_.push(2.0f * in);
    mid[0] = upLong_.output();
    upLong_.push(0.0f);
    mid[1] = upLong_.output();
    for (int i = 0; i < 2; ++i) {
        upShort_.push(2.0f * mid[i]);
        out[2 * i] = upShort_.output();
        upShort_.push(0.0f);
        out[2 * i + 1] = upShort_.output();
    }
}

float Oversampler4x::downsample(const float in[4]) {
    float mid[2];
    for (int i = 0; i < 2; ++i) {
        downShort_.push(in[2 * i]);
        downShort_.push(in[2 * i + 1]);
        mid[i] = downShort_.output();
    }
    downLong_.push(mid[0]);
    downLong_.push(mid[1]);
    return downLong_.output();
}

} // namespace lattice
