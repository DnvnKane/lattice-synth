#pragma once
#include <vector>

namespace lattice {

// Linear-phase half-band FIR used for one 2x up- or down-sampling stage.
class HalfbandFir {
public:
    explicit HalfbandFir(int taps);
    void reset();
    void push(float x);
    float output() const;  // filter output for the current delay-line contents
    int groupDelay() const { return (static_cast<int>(h_.size()) - 1) / 2; }

private:
    std::vector<float> h_, buf_;
    int pos_ = 0;
};

// 4x oversampler: two cascaded 2x half-band stages each way.
class Oversampler4x {
public:
    Oversampler4x();
    void reset();
    int latencySamples() const;            // up + down round trip, at the BASE rate, rounded up
    int downsampleLatency() const;         // downsample() alone, at the BASE rate, rounded to nearest
    void upsample(float in, float out[4]); // base-rate sample -> 4 oversampled samples
    float downsample(const float in[4]);   // 4 oversampled samples -> 1 base-rate sample

private:
    HalfbandFir upLong_, upShort_, downShort_, downLong_; // long stage runs at 2x, short at 4x
};

} // namespace lattice
