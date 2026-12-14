#include "PluginProcessor.h"

namespace {
constexpr int kStateVersion = 1;
}

LatticeProcessor::LatticeProcessor()
    : AudioProcessor(BusesProperties()
                         // Reserved for the external input (milestone 2); off by default so routing stays stable.
                         .withInput("Input", juce::AudioChannelSet::stereo(), false)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts_(*this, nullptr, "LatticeState", lattice::createParameterLayout()),
      params_(apvts_) {
    events_.reserve(1024);
}

bool LatticeProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const {
    if (layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo()) return false;
    const auto in = layouts.getMainInputChannelSet();
    return in.isDisabled() || in == juce::AudioChannelSet::stereo();
}

void LatticeProcessor::prepareToPlay(double sampleRate, int samplesPerBlock) {
    engine_.prepare(sampleRate, samplesPerBlock);
    setLatencySamples(engine_.latencySamples());
}

void LatticeProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) {
    juce::ScopedNoDenormals noDenormals;
    using lattice::MidiEvent;
    const int n = buffer.getNumSamples();

    events_.clear();
    for (const auto meta : midi) {
        const auto m = meta.getMessage();
        const int at = juce::jlimit(0, juce::jmax(0, n - 1), meta.samplePosition);
        if (m.isNoteOn()) // velocity-0 note-ons are reported as note-offs by JUCE
            events_.push_back({at, MidiEvent::Type::NoteOn, m.getNoteNumber(), m.getFloatVelocity()});
        else if (m.isNoteOff())
            events_.push_back({at, MidiEvent::Type::NoteOff, m.getNoteNumber(), 0.0f});
        else if (m.isPitchWheel())
            events_.push_back({at, MidiEvent::Type::PitchBend, 0, (m.getPitchWheelValue() - 8192) / 8192.0f});
        else if (m.isAllNotesOff() || m.isAllSoundOff())
            events_.push_back({at, MidiEvent::Type::AllNotesOff, 0, 0.0f});
    }

    engine_.setParams(params_.read());
    float* left = buffer.getWritePointer(0);
    float* right = buffer.getNumChannels() > 1 ? buffer.getWritePointer(1) : left;
    engine_.process(events_.data(), static_cast<int>(events_.size()), left, right, n);
    for (int ch = 2; ch < buffer.getNumChannels(); ++ch) buffer.clear(ch, 0, n);
}

juce::AudioProcessorEditor* LatticeProcessor::createEditor() { return new juce::GenericAudioProcessorEditor(*this); }

void LatticeProcessor::getStateInformation(juce::MemoryBlock& destData) {
    auto tree = apvts_.copyState();
    tree.setProperty("stateVersion", kStateVersion, nullptr);
    if (auto xml = tree.createXml()) copyXmlToBinary(*xml, destData);
}

void LatticeProcessor::setStateInformation(const void* data, int sizeInBytes) {
    if (auto xml = getXmlFromBinary(data, sizeInBytes))
        if (xml->hasTagName(apvts_.state.getType())) apvts_.replaceState(juce::ValueTree::fromXml(*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new LatticeProcessor(); }
