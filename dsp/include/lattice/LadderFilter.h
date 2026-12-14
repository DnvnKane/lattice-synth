#pragma once

namespace lattice {

enum class LadderMode { LP, BP, HP };

// Zero-delay-feedback 4-pole transistor ladder (VCF2, manual §4.12): LP/BP/HP, 12 or 24 dB/oct,
// drive, and passband gain compensation so resonance does not thin the sound.
class LadderFilter {
public:
    void setSampleRate(double sr);
    void setMode(LadderMode m, bool slope24) { mode_ = m; slope24_ = slope24; }
    void setCutoff(float hz);    // clamped to [10, min(24000, 0.45*sr)]
    void setResonance(float r);  // 0..1; self-oscillates near the top
    void setDrive(float d);      // 0..1: input gain 1..10, output scaled by 1/sqrt(gain)
    void reset();
    float process(float x);

private:
    double sr_ = 192000.0;
    LadderMode mode_ = LadderMode::LP;
    bool slope24_ = true;
    double G_ = 0.0, g_ = 0.0, k_ = 0.0;
    double driveGain_ = 1.0, outGain_ = 1.0;
    double s_[4] = {0, 0, 0, 0};
    double dcFlip_ = 1e-20;
};

} // namespace lattice
