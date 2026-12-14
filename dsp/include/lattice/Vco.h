#pragma once
#include <cstdint>
#include <random>
#include "lattice/Oversampler.h"

namespace lattice {

struct VcoParams {        // all 0..1; levels are linear gains
    float saw = 1, square = 0, tri = 0, sub = 0;
    float subWave = 0;    // 0 = sine, 1 = clipped sine (buzzy)
    float ultra = 0;      // Ultrasaw amount
    float pw = 0;         // 0 = 50% duty, 1 = 5% duty
    float metal = 0;      // Metalizer (triangle wavefolder) amount
};

// VCO1/VCO2-style oscillator with mixable waveforms (manual §4.3.1-4.3.3).
// Runs at the voice's oversampled rate.
class Vco {
public:
    void setSampleRate(double sr);
    void setParams(const VcoParams& p) { p_ = p; }
    void setDrift(float cents, uint32_t seed);
    void reset(float phase = 0.0f);
    float process(float freqHz);

private:
    float nextDrift();

    double sr_ = 192000.0;
    VcoParams p_{};
    double phase_ = 0.0;
    bool subFlip_ = false;
    double foldPrev_ = 0.0;
    // The Metalizer fold runs at 4x the voice rate, decimated by two half-band stages.
    HalfbandFir foldDown16_{23}, foldDown8_{23};
    double ultraLfoB_ = 0.0, ultraLfoC_ = 0.0;
    // drift
    float driftCents_ = 0.0f;
    std::mt19937 rng_{1};
    float driftTarget_ = 0.0f, driftValue_ = 0.0f, driftCoef_ = 0.0f;
    long driftCounter_ = 0, driftPeriod_ = 1;
};

} // namespace lattice
