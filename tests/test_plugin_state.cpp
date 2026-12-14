#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>
#include <cmath>
#include <random>
#include <set>
#include <string>
#include "PluginProcessor.h"

namespace {
std::set<std::string> ids(juce::AudioProcessor& p) {
    std::set<std::string> out;
    for (auto* param : p.getParameters())
        if (auto* withId = dynamic_cast<juce::AudioProcessorParameterWithID*>(param))
            out.insert(withId->paramID.toStdString());
    return out;
}
} // namespace

TEST_CASE("plugin: parameter IDs are frozen") {
    juce::ScopedJuceInitialiser_GUI init;
    LatticeProcessor proc;
    const std::set<std::string> expected{
        "vco1_coarse", "vco1_fine", "vco1_saw", "vco1_square", "vco1_tri", "vco1_sub", "vco1_sub_wave",
        "vco1_ultra", "vco1_pw", "vco1_metal", "mix_vco1", "ladder_cutoff", "ladder_res", "ladder_drive",
        "ladder_env1_amt", "ladder_mode", "ladder_slope", "ladder_out", "env1_attack", "env1_decay",
        "env1_sustain", "env1_release", "env1_velo", "env2_attack", "env2_decay", "env2_sustain",
        "env2_release", "env2_velo", "legato", "bend_range", "master_volume"};
    REQUIRE(ids(proc) == expected);
}

TEST_CASE("plugin: state round trip") {
    juce::ScopedJuceInitialiser_GUI init;
    LatticeProcessor a;
    std::mt19937 rng(99);
    std::uniform_real_distribution<float> u(0.0f, 1.0f);
    for (auto* param : a.getParameters()) param->setValueNotifyingHost(u(rng));

    juce::MemoryBlock state;
    a.getStateInformation(state);
    LatticeProcessor b;
    b.setStateInformation(state.getData(), static_cast<int>(state.getSize()));

    auto pa = a.getParameters(), pb = b.getParameters();
    REQUIRE(pa.size() == pb.size());
    for (int i = 0; i < pa.size(); ++i) {
        INFO(dynamic_cast<juce::AudioProcessorParameterWithID*>(pa[i])->paramID);
        if (pa[i]->isDiscrete() || pa[i]->isBoolean()) // ints, choices, bools: compare the snapped value
            REQUIRE(pb[i]->getCurrentValueAsText() == pa[i]->getCurrentValueAsText());
        else
            REQUIRE(pb[i]->getValue() == Catch::Approx(pa[i]->getValue()).margin(1e-6));
    }
}

TEST_CASE("plugin: renders a note") {
    juce::ScopedJuceInitialiser_GUI init;
    LatticeProcessor proc;
    proc.setPlayConfigDetails(0, 2, 48000.0, 512);
    proc.prepareToPlay(48000.0, 512);
    juce::AudioBuffer<float> buffer(2, 512);
    double sumSq = 0.0;
    bool finite = true;
    for (int block = 0; block < 100; ++block) {
        juce::MidiBuffer midi;
        if (block == 0) midi.addEvent(juce::MidiMessage::noteOn(1, 69, 1.0f), 0);
        buffer.clear();
        proc.processBlock(buffer, midi);
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < 512; ++i) {
                float s = buffer.getSample(ch, i);
                finite = finite && std::isfinite(s);
                sumSq += static_cast<double>(s) * s;
            }
    }
    REQUIRE(finite);
    REQUIRE(sumSq > 1.0);
}

TEST_CASE("plugin: CC 123 silences a held note") {
    juce::ScopedJuceInitialiser_GUI init;
    LatticeProcessor proc;
    proc.setPlayConfigDetails(0, 2, 48000.0, 512);
    proc.prepareToPlay(48000.0, 512);
    juce::AudioBuffer<float> buffer(2, 512);
    for (int block = 0; block < 200; ++block) {
        juce::MidiBuffer midi;
        if (block == 0) midi.addEvent(juce::MidiMessage::noteOn(1, 60, 1.0f), 0);
        if (block == 20) midi.addEvent(juce::MidiMessage::allNotesOff(1), 0);
        buffer.clear();
        proc.processBlock(buffer, midi);
    }
    REQUIRE(buffer.getMagnitude(0, 0, 512) <= 0.0f);
}
