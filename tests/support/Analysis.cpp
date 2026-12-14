#include "support/Analysis.h"
#include <algorithm>
#include <cmath>
#include <complex>
#include <numbers>

namespace lattice::test {
namespace {
constexpr double PI = std::numbers::pi;

// 4-term Blackman-Harris: -92 dB sidelobes, so -60 dB aliasing measurements are meaningful.
std::vector<double> window(size_t n) {
    std::vector<double> w(n);
    const double a0 = 0.35875, a1 = 0.48829, a2 = 0.14128, a3 = 0.01168;
    for (size_t i = 0; i < n; ++i) {
        double t = 2.0 * PI * static_cast<double>(i) / static_cast<double>(n - 1);
        w[i] = a0 - a1 * std::cos(t) + a2 * std::cos(2 * t) - a3 * std::cos(3 * t);
    }
    return w;
}

void fft(std::vector<std::complex<double>>& a) {
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i) {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(a[i], a[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1) {
        double ang = -2.0 * PI / static_cast<double>(len);
        std::complex<double> wl(std::cos(ang), std::sin(ang));
        for (size_t i = 0; i < n; i += len) {
            std::complex<double> w(1.0);
            for (size_t k = 0; k < len / 2; ++k) {
                auto u = a[i + k], v = a[i + k + len / 2] * w;
                a[i + k] = u + v;
                a[i + k + len / 2] = u - v;
                w *= wl;
            }
        }
    }
}
} // namespace

std::vector<float> sine(double freq, double sr, int n, float amp) {
    std::vector<float> x(static_cast<size_t>(n));
    for (int i = 0; i < n; ++i)
        x[static_cast<size_t>(i)] = amp * static_cast<float>(std::sin(2.0 * PI * freq * i / sr));
    return x;
}

double magnitudeAt(const std::vector<float>& x, double freq, double sr) {
    const auto w = window(x.size());
    double sumW = 0.0, re = 0.0, im = 0.0;
    for (size_t i = 0; i < x.size(); ++i) {
        double ph = 2.0 * PI * freq * static_cast<double>(i) / sr;
        re += x[i] * w[i] * std::cos(ph);
        im -= x[i] * w[i] * std::sin(ph);
        sumW += w[i];
    }
    return 2.0 * std::sqrt(re * re + im * im) / sumW;
}

std::vector<double> spectrum(const std::vector<float>& x, size_t& fftSize) {
    size_t n = 1;
    while (n < x.size()) n <<= 1;
    fftSize = n;
    const auto w = window(x.size());
    double sumW = 0.0;
    std::vector<std::complex<double>> a(n);
    for (size_t i = 0; i < x.size(); ++i) {
        a[i] = x[i] * w[i];
        sumW += w[i];
    }
    fft(a);
    std::vector<double> mag(n / 2 + 1);
    for (size_t k = 0; k <= n / 2; ++k) mag[k] = 2.0 * std::abs(a[k]) / sumW;
    return mag;
}

double peakFrequency(const std::vector<float>& x, double sr) {
    size_t n = 0;
    auto mag = spectrum(x, n);
    size_t best = 1;
    for (size_t k = 1; k < mag.size() - 1; ++k)
        if (mag[k] > mag[best]) best = k;
    double binHz = sr / static_cast<double>(n);
    if (best == 0 || best + 1 >= mag.size()) return best * binHz;
    double a = std::log(mag[best - 1] + 1e-300), b = std::log(mag[best] + 1e-300),
           c = std::log(mag[best + 1] + 1e-300);
    double p = 0.5 * (a - c) / (a - 2 * b + c);
    return (static_cast<double>(best) + p) * binHz;
}

double rms(const std::vector<float>& x, size_t from, size_t to) {
    to = std::min(to, x.size());
    if (from >= to) return 0.0;
    double s = 0.0;
    for (size_t i = from; i < to; ++i) s += static_cast<double>(x[i]) * x[i];
    return std::sqrt(s / static_cast<double>(to - from));
}

double toDb(double linear) { return 20.0 * std::log10(std::max(linear, 1e-30)); }

double largestNonHarmonicDb(const std::vector<float>& x, double f0, double sr, double maxFreq) {
    size_t n = 0;
    auto mag = spectrum(x, n);
    const double binHz = sr / static_cast<double>(n);
    // Exclusion half-width: 5 "signal bins" (the window main lobe is +-4 signal bins).
    const double excludeHz = 5.0 * sr / static_cast<double>(x.size());
    double fundamental = 0.0;
    for (size_t k = 0; k < mag.size(); ++k)
        if (std::fabs(k * binHz - f0) <= excludeHz) fundamental = std::max(fundamental, mag[k]);
    double worst = 0.0;
    for (size_t k = 2; k + 1 < mag.size(); ++k) {
        double f = k * binHz;
        if (f > maxFreq) break;
        if (f < excludeHz) continue; // DC
        if (!(mag[k] >= mag[k - 1] && mag[k] >= mag[k + 1])) continue;
        double h = std::round(f / f0);
        if (h >= 1.0 && std::fabs(f - h * f0) <= excludeHz) continue;
        worst = std::max(worst, mag[k]);
    }
    return toDb(worst / fundamental);
}
} // namespace lattice::test
