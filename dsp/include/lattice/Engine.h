#pragma once
#include <array>
#include "lattice/Envelope.h"
#include "lattice/LadderFilter.h"
#include "lattice/Oversampler.h"
#include "lattice/Smoother.h"
#include "lattice/Vco.h"

namespace lattice {

struct EngineParams {
    // VCO1
    int vco1Coarse = 0;         // semitones, -24..24
    float vco1Fine = 0.0f;      // semitones, -1..1
    VcoParams vco1{};
    float mixVco1 = 1.0f;       // 0..1
    // Ladder (VCF2)
    float ladderCutoffHz = 20000.0f; // 20..20000
    float ladderRes = 0.0f, ladderDrive = 0.0f;
    float ladderEnv1Amt = 0.0f; // -1..1 -> +-8 octaves of cutoff shift at full envelope
    LadderMode ladderMode = LadderMode::LP;
    bool ladderSlope24 = true;
    float ladderOut = 1.0f;     // 0..1
    // Envelopes: seconds, sustain 0..1, velocity amounts 0..1
    float env1A = 0.002f, env1D = 0.3f, env1S = 1.0f, env1R = 0.1f, env1Velo = 0.0f;
    float env2A = 0.002f, env2D = 0.3f, env2S = 1.0f, env2R = 0.1f, env2Velo = 0.0f;
    // Play
    bool legato = false;
    float bendRangeSemis = 2.0f; // 0..12
    float masterVolume = 0.7f;   // 0..1 linear
};

struct MidiEvent {
    enum class Type { NoteOn, NoteOff, PitchBend, AllNotesOff };
    int sampleOffset;  // within the block
    Type type;
    int note = 0;      // NoteOn / NoteOff
    float value = 0.0f; // NoteOn: velocity 0..1; PitchBend: -1..1
};

// Mono voice: VCO1 -> Ladder -> VCA, ENV1 on cutoff, ENV2 on VCA, running at 4x and decimated.
class Engine {
public:
    void prepare(double hostSampleRate, int maxBlockSize);
    void setParams(const EngineParams& p); // once per block, before process(); smoothed internally
    // events sorted by sampleOffset; any numSamples >= 0
    void process(const MidiEvent* events, int numEvents, float* outL, float* outR, int numSamples);
    int latencySamples() const { return os_.downsampleLatency(); } // the voice is generated at 4x: decimation only

private:
    void handle(const MidiEvent& e);
    void noteOn(int note, float velocity);
    void noteOff(int note);
    void trigger();
    float renderOversampled(); // one sample at 4x

    double sr_ = 48000.0, osSr_ = 192000.0;
    EngineParams p_{};
    bool haveParams_ = false;

    Vco vco1_;
    LadderFilter ladder_;
    Envelope env1_, env2_;
    Oversampler4x os_;
    Smoother sMix_, sLogCutoff_, sRes_, sDrive_, sEnvAmt_, sLadderOut_, sMaster_;
    Smoother sSaw_, sSquare_, sTri_, sSub_, sSubWave_, sUltra_, sPw_, sMetal_, sPitchOffset_;
    Smoother sEnv1Velo_, sEnv2Velo_, sBendRange_;

    std::array<int, 16> held_{};
    int numHeld_ = 0;
    int currentNote_ = 60;
    float velocity_ = 1.0f;
    float bend_ = 0.0f;
};

} // namespace lattice
