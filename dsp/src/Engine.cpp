#include "lattice/Engine.h"
#include <algorithm>
#include <cmath>

namespace lattice {

void Engine::prepare(double hostSampleRate, int /*maxBlockSize*/) {
    sr_ = hostSampleRate;
    osSr_ = 4.0 * hostSampleRate;
    vco1_.setSampleRate(osSr_);
    vco1_.setDrift(2.0f, 1);
    vco1_.reset();
    ladder_.setSampleRate(osSr_);
    ladder_.reset();
    env1_.setSampleRate(osSr_);
    env2_.setSampleRate(osSr_);
    env1_.reset();
    env2_.reset();
    os_.reset();
    for (Smoother* s : {&sMix_, &sLogCutoff_, &sRes_, &sDrive_, &sEnvAmt_, &sLadderOut_, &sMaster_, &sSaw_, &sSquare_,
                        &sTri_, &sSub_, &sSubWave_, &sUltra_, &sPw_, &sMetal_, &sPitchOffset_, &sEnv1Velo_,
                        &sEnv2Velo_, &sBendRange_})
        s->setSampleRate(osSr_, 0.02f);
    numHeld_ = 0;
    bend_ = 0.0f;
    haveParams_ = false;
}

void Engine::setParams(const EngineParams& p) {
    p_ = p;
    const float logCutoff = std::log2(std::clamp(p.ladderCutoffHz, 20.0f, 20000.0f));
    const float pitchOffset = static_cast<float>(std::clamp(p.vco1Coarse, -24, 24)) + std::clamp(p.vco1Fine, -1.0f, 1.0f);
    const std::pair<Smoother*, float> targets[] = {
        {&sMix_, p.mixVco1},         {&sLogCutoff_, logCutoff},   {&sRes_, p.ladderRes},
        {&sDrive_, p.ladderDrive},   {&sEnvAmt_, p.ladderEnv1Amt}, {&sLadderOut_, p.ladderOut},
        {&sMaster_, p.masterVolume}, {&sSaw_, p.vco1.saw},        {&sSquare_, p.vco1.square},
        {&sTri_, p.vco1.tri},        {&sSub_, p.vco1.sub},        {&sSubWave_, p.vco1.subWave},
        {&sUltra_, p.vco1.ultra},    {&sPw_, p.vco1.pw},          {&sMetal_, p.vco1.metal},
        {&sPitchOffset_, pitchOffset}, {&sEnv1Velo_, p.env1Velo}, {&sEnv2Velo_, p.env2Velo},
        {&sBendRange_, p.bendRangeSemis}};
    for (auto [s, v] : targets) {
        if (haveParams_) s->setTarget(v);
        else s->snap(v);
    }
    haveParams_ = true;
    ladder_.setMode(p.ladderMode, p.ladderSlope24);
    env1_.setParams(0.0f, p.env1A, p.env1D, p.env1S, p.env1R);
    env2_.setParams(0.0f, p.env2A, p.env2D, p.env2S, p.env2R);
}

void Engine::trigger() {
    env1_.gateOn();
    env2_.gateOn();
}

void Engine::noteOn(int note, float velocity) {
    note = std::clamp(note, 0, 127);
    const bool wasEmpty = numHeld_ == 0;
    // remove an existing entry for this note, then push it as the most recent
    auto end = std::remove(held_.begin(), held_.begin() + numHeld_, note);
    numHeld_ = static_cast<int>(end - held_.begin());
    if (numHeld_ == static_cast<int>(held_.size())) { // full: drop the oldest
        std::move(held_.begin() + 1, held_.end(), held_.begin());
        --numHeld_;
    }
    held_[static_cast<size_t>(numHeld_++)] = note;
    currentNote_ = note;
    velocity_ = std::clamp(velocity, 0.0f, 1.0f);
    if (wasEmpty || !p_.legato) trigger();
}

void Engine::noteOff(int note) {
    auto end = std::remove(held_.begin(), held_.begin() + numHeld_, note);
    const int remaining = static_cast<int>(end - held_.begin());
    if (remaining == numHeld_) return; // not held
    numHeld_ = remaining;
    if (numHeld_ == 0) {
        env1_.gateOff();
        env2_.gateOff();
    } else if (note == currentNote_) {
        currentNote_ = held_[static_cast<size_t>(numHeld_ - 1)];
        if (!p_.legato) trigger();
    }
}

void Engine::handle(const MidiEvent& e) {
    switch (e.type) {
    case MidiEvent::Type::NoteOn: noteOn(e.note, e.value); break;
    case MidiEvent::Type::NoteOff: noteOff(e.note); break;
    case MidiEvent::Type::PitchBend: bend_ = std::clamp(e.value, -1.0f, 1.0f); break;
    case MidiEvent::Type::AllNotesOff:
        numHeld_ = 0;
        env1_.gateOff();
        env2_.gateOff();
        break;
    }
}

float Engine::renderOversampled() {
    const float mix = sMix_.next(), logCutoff = sLogCutoff_.next(), res = sRes_.next(), drive = sDrive_.next();
    const float envAmt = sEnvAmt_.next(), ladderOut = sLadderOut_.next(), pitchOffset = sPitchOffset_.next();
    const float env1Velo = sEnv1Velo_.next(), env2Velo = sEnv2Velo_.next(), bendRange = sBendRange_.next();
    VcoParams vp{sSaw_.next(), sSquare_.next(), sTri_.next(), sSub_.next(),
                 sSubWave_.next(), sUltra_.next(), sPw_.next(), sMetal_.next()};

    const float e1 = env1_.process();
    const float e2 = env2_.process();
    if (env2_.stage() == Envelope::Stage::Idle) return 0.0f; // VCA closed: skip the voice

    const float velo1 = 1.0f - env1Velo * (1.0f - velocity_);
    const float velo2 = 1.0f - env2Velo * (1.0f - velocity_);
    const float semis = static_cast<float>(currentNote_ - 69) + pitchOffset + bend_ * bendRange;
    vco1_.setParams(vp);
    const float x = vco1_.process(440.0f * std::exp2(semis / 12.0f)) * mix;

    ladder_.setCutoff(std::exp2(logCutoff + 8.0f * envAmt * e1 * velo1));
    ladder_.setResonance(res);
    ladder_.setDrive(drive);
    return ladder_.process(x) * ladderOut * e2 * velo2;
}

void Engine::process(const MidiEvent* events, int numEvents, float* outL, float* outR, int numSamples) {
    int next = 0;
    float block[4];
    for (int i = 0; i < numSamples; ++i) {
        while (next < numEvents && events[next].sampleOffset <= i) handle(events[next++]);
        for (float& s : block) s = renderOversampled();
        const float master = sMaster_.current();
        const float y = os_.downsample(block) * master;
        outL[i] = y;
        outR[i] = y;
        for (int k = 0; k < 4; ++k) sMaster_.next(); // master smoother runs at the 4x rate like the others
    }
    while (next < numEvents) handle(events[next++]); // events past the end apply at the block end
}

} // namespace lattice
