#include "Parameters.h"

namespace lattice {
namespace {
using juce::AudioParameterBool;
using juce::AudioParameterChoice;
using juce::AudioParameterFloat;
using juce::AudioParameterInt;
using juce::NormalisableRange;
using juce::ParameterID;

constexpr int kVersion = 1;

NormalisableRange<float> skewed(float lo, float hi, float centre) {
    NormalisableRange<float> r(lo, hi);
    r.setSkewForCentre(centre);
    return r;
}

void addFloat(juce::AudioProcessorValueTreeState::ParameterLayout& l, const char* id, const char* name,
              NormalisableRange<float> range, float def, const char* label = "") {
    l.add(std::make_unique<AudioParameterFloat>(ParameterID{id, kVersion}, name, range, def,
                                                juce::AudioParameterFloatAttributes().withLabel(label)));
}

void addUnit(juce::AudioProcessorValueTreeState::ParameterLayout& l, const char* id, const char* name, float def) {
    addFloat(l, id, name, NormalisableRange<float>(0.0f, 1.0f), def);
}

void addEnvelope(juce::AudioProcessorValueTreeState::ParameterLayout& l, const char* a, const char* d, const char* s,
                 const char* r, const char* v, const char* prefix, const char* veloName) {
    const auto time = skewed(0.002f, 10.0f, 0.3f);
    const juce::String p(prefix);
    addFloat(l, a, (p + " Attack").toRawUTF8(), time, 0.002f, "s");
    addFloat(l, d, (p + " Decay").toRawUTF8(), time, 0.3f, "s");
    addUnit(l, s, (p + " Sustain").toRawUTF8(), 1.0f);
    addFloat(l, r, (p + " Release").toRawUTF8(), time, 0.1f, "s");
    addUnit(l, v, (p + " " + veloName).toRawUTF8(), 0.0f);
}
} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout() {
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    l.add(std::make_unique<AudioParameterInt>(ParameterID{ids::vco1Coarse, kVersion}, "VCO1 Coarse", -24, 24, 0,
                                              juce::AudioParameterIntAttributes().withLabel("st")));
    addFloat(l, ids::vco1Fine, "VCO1 Fine", NormalisableRange<float>(-1.0f, 1.0f), 0.0f, "st");
    addUnit(l, ids::vco1Saw, "VCO1 Saw", 1.0f);
    addUnit(l, ids::vco1Square, "VCO1 Square", 0.0f);
    addUnit(l, ids::vco1Tri, "VCO1 Triangle", 0.0f);
    addUnit(l, ids::vco1Sub, "VCO1 Sub", 0.0f);
    addUnit(l, ids::vco1SubWave, "VCO1 Sub Wave", 0.0f);
    addUnit(l, ids::vco1Ultra, "VCO1 Ultrasaw", 0.0f);
    addUnit(l, ids::vco1Pw, "VCO1 Pulse Width", 0.0f);
    addUnit(l, ids::vco1Metal, "VCO1 Metalizer", 0.0f);
    addUnit(l, ids::mixVco1, "Mixer VCO1", 1.0f);
    addFloat(l, ids::ladderCutoff, "Ladder Cutoff", skewed(20.0f, 20000.0f, 1000.0f), 20000.0f, "Hz");
    addUnit(l, ids::ladderRes, "Ladder Resonance", 0.0f);
    addUnit(l, ids::ladderDrive, "Ladder Drive", 0.0f);
    addFloat(l, ids::ladderEnv1Amt, "Ladder Env 1 Amt", NormalisableRange<float>(-1.0f, 1.0f), 0.0f);
    l.add(std::make_unique<AudioParameterChoice>(ParameterID{ids::ladderMode, kVersion}, "Ladder Mode",
                                                 juce::StringArray{"LP", "BP", "HP"}, 0));
    l.add(std::make_unique<AudioParameterChoice>(ParameterID{ids::ladderSlope, kVersion}, "Ladder Slope",
                                                 juce::StringArray{"12 dB", "24 dB"}, 1));
    addUnit(l, ids::ladderOut, "Ladder Out", 1.0f);
    addEnvelope(l, ids::env1Attack, ids::env1Decay, ids::env1Sustain, ids::env1Release, ids::env1Velo, "Env 1",
                "Velo/VCF");
    addEnvelope(l, ids::env2Attack, ids::env2Decay, ids::env2Sustain, ids::env2Release, ids::env2Velo, "Env 2",
                "Velo/VCA");
    l.add(std::make_unique<AudioParameterBool>(ParameterID{ids::legato, kVersion}, "Legato", false));
    addFloat(l, ids::bendRange, "Bend Range", NormalisableRange<float>(0.0f, 12.0f), 2.0f, "st");
    addUnit(l, ids::masterVolume, "Master Volume", 0.7f);
    return l;
}

struct ParamReader::Raw {
    std::atomic<float>*coarse, *fine, *saw, *square, *tri, *sub, *subWave, *ultra, *pw, *metal, *mix, *cutoff, *res,
        *drive, *envAmt, *mode, *slope, *out, *e1a, *e1d, *e1s, *e1r, *e1v, *e2a, *e2d, *e2s, *e2r, *e2v, *legato,
        *bend, *master;
};

ParamReader::ParamReader(juce::AudioProcessorValueTreeState& apvts) : raw_(std::make_unique<Raw>()) {
    auto get = [&](const char* id) {
        auto* p = apvts.getRawParameterValue(id);
        jassert(p != nullptr);
        return p;
    };
    *raw_ = Raw{get(ids::vco1Coarse),   get(ids::vco1Fine),   get(ids::vco1Saw),       get(ids::vco1Square),
                get(ids::vco1Tri),      get(ids::vco1Sub),    get(ids::vco1SubWave),   get(ids::vco1Ultra),
                get(ids::vco1Pw),       get(ids::vco1Metal),  get(ids::mixVco1),       get(ids::ladderCutoff),
                get(ids::ladderRes),    get(ids::ladderDrive), get(ids::ladderEnv1Amt), get(ids::ladderMode),
                get(ids::ladderSlope),  get(ids::ladderOut),  get(ids::env1Attack),    get(ids::env1Decay),
                get(ids::env1Sustain),  get(ids::env1Release), get(ids::env1Velo),     get(ids::env2Attack),
                get(ids::env2Decay),    get(ids::env2Sustain), get(ids::env2Release),  get(ids::env2Velo),
                get(ids::legato),       get(ids::bendRange),  get(ids::masterVolume)};
}

ParamReader::~ParamReader() = default;

EngineParams ParamReader::read() const {
    const Raw& r = *raw_;
    EngineParams p;
    p.vco1Coarse = juce::roundToInt(r.coarse->load());
    p.vco1Fine = r.fine->load();
    p.vco1 = {r.saw->load(), r.square->load(), r.tri->load(), r.sub->load(),
              r.subWave->load(), r.ultra->load(), r.pw->load(), r.metal->load()};
    p.mixVco1 = r.mix->load();
    p.ladderCutoffHz = r.cutoff->load();
    p.ladderRes = r.res->load();
    p.ladderDrive = r.drive->load();
    p.ladderEnv1Amt = r.envAmt->load();
    p.ladderMode = static_cast<LadderMode>(juce::jlimit(0, 2, juce::roundToInt(r.mode->load())));
    p.ladderSlope24 = juce::roundToInt(r.slope->load()) == 1;
    p.ladderOut = r.out->load();
    p.env1A = r.e1a->load(); p.env1D = r.e1d->load(); p.env1S = r.e1s->load(); p.env1R = r.e1r->load(); p.env1Velo = r.e1v->load();
    p.env2A = r.e2a->load(); p.env2D = r.e2d->load(); p.env2S = r.e2s->load(); p.env2R = r.e2r->load(); p.env2Velo = r.e2v->load();
    p.legato = r.legato->load() >= 0.5f;
    p.bendRangeSemis = r.bend->load();
    p.masterVolume = r.master->load();
    return p;
}

EngineParams readParams(const juce::AudioProcessorValueTreeState& apvts) {
    return ParamReader(const_cast<juce::AudioProcessorValueTreeState&>(apvts)).read();
}

} // namespace lattice
