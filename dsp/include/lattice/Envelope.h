#pragma once

namespace lattice {

// Analog-style envelope: optional Delay, then Attack (RC charge, concave), Decay, Sustain, Release.
// Times in seconds are clamped to [0.002, 10]; delay is clamped to [0, 10].
class Envelope {
public:
    enum class Stage { Idle, Delay, Attack, Decay, Sustain, Release };

    void setSampleRate(double sr);
    void setParams(float delayS, float attackS, float decayS, float sustain, float releaseS);
    void gateOn();   // from the current level, no reset to 0
    void gateOff();
    void reset();
    float process();
    Stage stage() const { return stage_; }
    float level() const { return level_; }

private:
    void updateCoefficients();

    double sr_ = 48000.0;
    float delayS_ = 0.0f, attackS_ = 0.002f, decayS_ = 0.3f, sustain_ = 1.0f, releaseS_ = 0.1f;
    float attackCoef_ = 0.0f, decayCoef_ = 0.0f, releaseCoef_ = 0.0f, sustainCoef_ = 0.0f;
    long delaySamples_ = 0, delayCounter_ = 0;
    Stage stage_ = Stage::Idle;
    float level_ = 0.0f;
};

} // namespace lattice
