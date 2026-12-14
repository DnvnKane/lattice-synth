#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "lattice/Engine.h"

namespace lattice {

// Parameter IDs are frozen once released: add new ones, never rename.
namespace ids {
inline constexpr const char* vco1Coarse = "vco1_coarse";
inline constexpr const char* vco1Fine = "vco1_fine";
inline constexpr const char* vco1Saw = "vco1_saw";
inline constexpr const char* vco1Square = "vco1_square";
inline constexpr const char* vco1Tri = "vco1_tri";
inline constexpr const char* vco1Sub = "vco1_sub";
inline constexpr const char* vco1SubWave = "vco1_sub_wave";
inline constexpr const char* vco1Ultra = "vco1_ultra";
inline constexpr const char* vco1Pw = "vco1_pw";
inline constexpr const char* vco1Metal = "vco1_metal";
inline constexpr const char* mixVco1 = "mix_vco1";
inline constexpr const char* ladderCutoff = "ladder_cutoff";
inline constexpr const char* ladderRes = "ladder_res";
inline constexpr const char* ladderDrive = "ladder_drive";
inline constexpr const char* ladderEnv1Amt = "ladder_env1_amt";
inline constexpr const char* ladderMode = "ladder_mode";
inline constexpr const char* ladderSlope = "ladder_slope";
inline constexpr const char* ladderOut = "ladder_out";
inline constexpr const char* env1Attack = "env1_attack";
inline constexpr const char* env1Decay = "env1_decay";
inline constexpr const char* env1Sustain = "env1_sustain";
inline constexpr const char* env1Release = "env1_release";
inline constexpr const char* env1Velo = "env1_velo";
inline constexpr const char* env2Attack = "env2_attack";
inline constexpr const char* env2Decay = "env2_decay";
inline constexpr const char* env2Sustain = "env2_sustain";
inline constexpr const char* env2Release = "env2_release";
inline constexpr const char* env2Velo = "env2_velo";
inline constexpr const char* legato = "legato";
inline constexpr const char* bendRange = "bend_range";
inline constexpr const char* masterVolume = "master_volume";
} // namespace ids

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

// Reads the current parameter values. Holds cached raw-value pointers for real-time use.
class ParamReader {
public:
    explicit ParamReader(juce::AudioProcessorValueTreeState& apvts);
    ~ParamReader();
    EngineParams read() const;

private:
    struct Raw;
    std::unique_ptr<Raw> raw_;
};

EngineParams readParams(const juce::AudioProcessorValueTreeState& apvts);

} // namespace lattice
