#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

namespace lattice::test {
std::vector<float> sine(double freq, double sr, int n, float amp = 1.0f);
// Goertzel at freq on a Blackman-Harris-windowed copy, normalised so a full-scale sine reads 1.0
double magnitudeAt(const std::vector<float>& x, double freq, double sr);
// FFT magnitude peak with parabolic interpolation
double peakFrequency(const std::vector<float>& x, double sr);
double rms(const std::vector<float>& x, size_t from = 0, size_t to = SIZE_MAX);
double toDb(double linear);
// Largest spectral peak not within +-2 bins of any k*f0 (k>=1), up to maxFreq, in dB re the f0 magnitude
double largestNonHarmonicDb(const std::vector<float>& x, double f0, double sr, double maxFreq);
// Magnitude spectrum (Blackman-Harris window, zero-padded to pow2), amplitude-normalised; bin width = sr / (2*(size-1))
std::vector<double> spectrum(const std::vector<float>& x, size_t& fftSize);
} // namespace lattice::test
