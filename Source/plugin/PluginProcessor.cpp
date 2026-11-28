#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <algorithm>
#include <cmath>

using juce::jmax;
using juce::jmin;
using juce::jlimit;

namespace tr {

//==============================================================================
// Parameter-id-er per deck
//==============================================================================
static const char* kDeckFloatParams[] = {
    "in", "ratio", "cents", "loop", "fb", "damp", "bpoff", "bpq", "out", "pan", "age",
    "sat", "wow", "wowrate"
};
static const char* kDeckIntParams[] = { "on", "loopsync", "loopdiv", "snapsemi", "polinv" };

// noteverdier for loop-sync (samme rekkefølge som LoopDiv i kjernen)
static const juce::StringArray kLoopDivNames()
{
    return { "2/1", "1/1", "1/2", "1/4", "1/8", "1/16", "1/32",
             "1/4.", "1/8.", "1/16.", "1/4 t", "1/8 t", "1/16 t" };
}

float ResonatorDeckAudioProcessor::param (const juce::String& id) const noexcept
{
    if (auto* v = apvts->getRawParameterValue (id))
        return v->load (std::memory_order_relaxed);
    return 0.0f;
}

//==============================================================================
juce::AudioProcessorValueTreeState::ParameterLayout ResonatorDeckAudioProcessor::makeLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    auto addF = [&layout] (juce::String id, juce::String name,
                           float lo, float hi, float def, float step = 0.0f, float skew = 1.0f)
    {
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { id, 1 }, name, juce::NormalisableRange<float> (lo, hi, step, skew), def));
    };
    auto addB = [&layout] (juce::String id, juce::String name, bool def)
    {
        layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { id, 1 }, name, def));
    };
    auto addChoice = [&layout] (juce::String id, juce::String name, juce::StringArray choices, int def)
    {
        layout.add (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { id, 1 }, name, choices, def));
    };

    for (int i = 0; i < kMaxDecks; ++i)
    {
        const auto p = deckPrefix (i);
        addB (p + "on",       "Deck " + juce::String (i + 1) + " on", i < 4);
        addF (p + "in",       "Deck input gain", 0.0f, 2.0f, 1.0f, 0.01f);
        addF (p + "ratio",    "Pitch ratio (varispeed)", 0.25f, 4.0f, 1.0f, 0.005f, 0.4f);
        addF (p + "cents",    "Fine tune (cent)", -100.0f, 100.0f, 0.0f, 1.0f);
        addF (p + "loop",     "Loop length / delay (s)", 0.05f, 8.0f, 1.0f, 0.01f, 0.4f);
        addF (p + "fb",       "Feedback (resonance)", 0.0f, 0.98f, 0.5f, 0.005f);
        addF (p + "damp",     "Damping lowpass (Hz)", 200.0f, 18000.0f, 8000.0f, 10.0f, 0.35f);
        addF (p + "bpoff",    "Bandpass offset x partial (0=bypass)", 0.0f, 64.0f, 0.0f, 0.01f);
        addF (p + "bpq",      "Bandpass Q", 0.5f, 24.0f, 2.5f, 0.05f);
        addF (p + "out",      "Deck output", 0.0f, 1.25f, 0.8f, 0.01f);
        addF (p + "pan",      "Deck pan", -1.0f, 1.0f, 0.0f, 0.01f);
        addF (p + "age",      "Tape age (hiss+damping)", 0.0f, 1.0f, 0.3f, 0.01f);
        addF (p + "sat",      "Saturation (drive)", 0.0f, 1.0f, 0.15f, 0.01f);
        addF (p + "wow",      "Wow/flutter depth", 0.0f, 1.0f, 0.15f, 0.01f);
        addF (p + "wowrate",  "Wow/flutter rate (Hz)", 0.1f, 8.0f, 0.8f, 0.01f);
        addB (p + "loopsync", "Loop tempo sync", false);
        addChoice (p + "loopdiv", "Loop sync division", kLoopDivNames(), 2);
        addB (p + "snapsemi", "Pitch snap to semitones", false);
        addB (p + "polinv", "Polarity invert (phase)", false);
    }

    // globale
    addF ("mix",         "Wet/dry mix", 0.0f, 1.0f, 1.0f, 0.01f);
    addF ("ingain",      "Input gain (dB)", -60.0f, 12.0f, 0.0f, 0.5f);
    addF ("outgain",     "Output gain (dB)", -60.0f, 12.0f, 0.0f, 0.5f);
    addF ("masterdamp",  "Master feedback lowpass (Hz)", 500.0f, 18000.0f, 16000.0f, 10.0f, 0.35f);
    addF ("decks",       "Active decks", 1.0f, 8.0f, 4.0f, 1.0f);
    addChoice ("preset", "Preset", kPresetNames, 0);
    addF ("morph",       "A/B morph", 0.0f, 1.0f, 0.0f, 0.001f);

    return layout;
}

//==============================================================================
ResonatorDeckAudioProcessor::ResonatorDeckAudioProcessor()
    : juce::AudioProcessor (BusesProperties()
                            .withInput  ("In",  juce::AudioChannelSet::stereo(), true)
                            .withOutput ("Out", juce::AudioChannelSet::stereo(), true)),
      apvts (std::make_unique<juce::AudioProcessorValueTreeState> (*this, nullptr, "PARAMS", makeLayout()))
{
    // husk alle param-id-er for A/B-snapshots
    for (int i = 0; i < kMaxDecks; ++i)
    {
        const auto p = deckPrefix (i);
        for (auto* s : kDeckFloatParams) allParamIds.push_back (p + s);
        for (auto* s : kDeckIntParams)   allParamIds.push_back (p + s);
    }
    for (auto* s : { "mix", "ingain", "outgain", "masterdamp", "decks", "preset", "morph" })
        allParamIds.push_back (s);

    loadPreset (0);
}

ResonatorDeckAudioProcessor::~ResonatorDeckAudioProcessor() = default;

//==============================================================================
bool ResonatorDeckAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& in  = layouts.getMainInputChannelSet();
    const auto& out = layouts.getMainOutputChannelSet();
    if (out.isDisabled() || in != out)
        return false;
    return in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo();
}

void ResonatorDeckAudioProcessor::prepareToPlay (double sr, int maxBlock)
{
    engine.prepare (sr, maxBlock);
    engine.reset();
}

void ResonatorDeckAudioProcessor::releaseResources()
{
    engine.reset();
}

//==============================================================================
void ResonatorDeckAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;

    if (resetRequested.exchange (false))
        engine.reset(); // preset byttet: tøm loopene så ikke gammel resonans ringer videre

    midi.clear();

    // host-tempo for loop-synk
    double bpm = 120.0;
    if (auto* ph = getPlayHead())
    {
        juce::AudioPlayHead::CurrentPositionInfo cpi;
        if (ph->getCurrentPosition (cpi))
            bpm = cpi.bpm > 0.0 ? cpi.bpm : 120.0;
    }
    globals.bpm = bpm;

    applyParamsToEngine();

    const int n = buffer.getNumSamples();
    juce::AudioBuffer<float> inCopy (buffer.getNumChannels(), n);
    inCopy.makeCopyOf (buffer, true);

    engine.processBlock (inCopy, buffer, targets.data(), globals);
    masterPeakDb.store (engine.masterPeakDb.load());
}

//==============================================================================
void ResonatorDeckAudioProcessor::applyParamsToEngine()
{
    const float morph = jlimit (0.0f, 1.0f, param ("morph"));

    // A/B-snapshots leses på lydtråden — lås mot meldningstråden (store/last/setState)
    juce::SpinLock::ScopedLockType lock (snapshotLock);

    // hvis morph står stille i 0 eller 1, er aktiv snapshot = APVTS (knobs redigerer denne)
    if (morph <= 0.0f && snapshotAValid)      captureSnapshotLocked (snapA);
    else if (morph >= 1.0f && snapshotBValid) captureSnapshotLocked (snapB);

    auto eff = [&] (const juce::String& id) -> float
    {
        const float cur = param (id);
        if (morph <= 0.0f || morph >= 1.0f || !snapshotAValid || !snapshotBValid)
            return cur;
        float a = cur, b = cur;
        readSnapshot (snapA, id, a);
        readSnapshot (snapB, id, b);
        return a + (b - a) * morph;
    };

    for (int i = 0; i < kMaxDecks; ++i)
    {
        const auto p = deckPrefix (i);
        auto& t = targets[(size_t) i];
        t.on       = eff (p + "on");
        t.inGain   = eff (p + "in");
        t.ratio    = eff (p + "ratio");
        t.cents    = eff (p + "cents");
        // looplengde: fri (sekunder) eller tempsynkronisert (noteverdi * 60/bpm)
        t.loopSync = eff (p + "loopsync") > 0.5f;
        t.loopDiv  = (int) eff (p + "loopdiv");
        const float loopFree = eff (p + "loop");
        if (t.loopSync && globals.bpm > 0.0)
            t.loopSec = (float) jlimit (0.05, ResonatorEngine::kMaxLoopSec,
                loopDivBeats ((LoopDiv) t.loopDiv) * 60.0 / globals.bpm);
        else
            t.loopSec = loopFree;
        t.fb       = eff (p + "fb");
        t.dampHz   = eff (p + "damp");
        t.bpOff    = eff (p + "bpoff");
        t.bpQ      = eff (p + "bpq");
        t.outGain  = eff (p + "out");
        t.pan      = eff (p + "pan");
        t.pol      = eff (p + "polinv") > 0.5f ? -1.0f : 1.0f;
        t.age      = eff (p + "age");
        t.sat      = eff (p + "sat");
        t.wow      = eff (p + "wow");
        t.wowRate  = eff (p + "wowrate");
    }

    globals.mix = eff ("mix");
    globals.inGainDb = eff ("ingain");
    globals.outGainDb = eff ("outgain");
    globals.masterDampHz = eff ("masterdamp");
    globals.activeDecks = (int) eff ("decks");
}

//==============================================================================
void ResonatorDeckAudioProcessor::captureSnapshot (std::map<juce::String, float>& snap)
{
    juce::SpinLock::ScopedLockType lock (snapshotLock);
    captureSnapshotLocked (snap);
}

void ResonatorDeckAudioProcessor::captureSnapshotLocked (std::map<juce::String, float>& snap)
{
    snap.clear();
    for (const auto& id : allParamIds)
        snap[id] = param (id);
}

void ResonatorDeckAudioProcessor::readSnapshot (const std::map<juce::String, float>& snap,
                                                const juce::String& id, float& out) const
{
    if (auto it = snap.find (id); it != snap.end())
        out = it->second;
}

void ResonatorDeckAudioProcessor::storeSnapshot (bool toB)
{
    captureSnapshot (toB ? snapB : snapA);
    if (toB) snapshotBValid = true; else snapshotAValid = true;
}

void ResonatorDeckAudioProcessor::loadPreset (int index)
{
    index = jlimit (0, (int) kFactoryPresets.size() - 1, index);
    currentPreset = index;
    const auto& preset = kFactoryPresets[(size_t) index];

    auto* ap = apvts.get();
    for (int i = 0; i < kMaxDecks; ++i)
    {
        const auto p = deckPrefix (i);
        const auto& d = preset.decks[(size_t) i];
        auto setF = [&] (const char* suffix, float v)
        {
            if (auto* par = dynamic_cast<juce::RangedAudioParameter*> (ap->getParameter (p + suffix)))
                par->setValueNotifyingHost (par->convertTo0to1 (v));
        };
        setF ("on", d.on);
        setF ("in", d.inGain);
        setF ("ratio", d.ratio);
        setF ("cents", d.cents);
        setF ("loop", d.loopSec);
        setF ("fb", d.fb);
        setF ("damp", d.dampHz);
        setF ("bpoff", d.bpOff);
        setF ("bpq", d.bpQ);
        setF ("out", d.outGain);
        setF ("pan", d.pan);
        setF ("polinv", d.pol < 0.0f ? 1.0f : 0.0f);
        setF ("age", d.age);
        setF ("sat", d.sat);
        setF ("wow", d.wow);
        setF ("wowrate", d.wowRate);
        setF ("loopsync", d.loopSync ? 1.0f : 0.0f);
        setF ("loopdiv", (float) d.loopDiv);
    }
    if (auto* par = dynamic_cast<juce::RangedAudioParameter*> (ap->getParameter ("decks")))
        par->setValueNotifyingHost (par->convertTo0to1 ((float) preset.numActive));
    if (auto* par = dynamic_cast<juce::RangedAudioParameter*> (ap->getParameter ("preset")))
        par->setValueNotifyingHost (par->convertTo0to1 ((float) index));

    // oppdater aktiv snapshot slik at A/B-morph starter fra presetten
    const float morph = param ("morph");
    juce::SpinLock::ScopedLockType lock (snapshotLock);
    if (morph <= 0.5f) { captureSnapshotLocked (snapA); snapshotAValid = true; }
    else               { captureSnapshotLocked (snapB); snapshotBValid = true; }
    resetRequested.store (true);
}

void ResonatorDeckAudioProcessor::setCurrentProgram (int index)
{
    loadPreset (index);
}

//==============================================================================
// Bruker-presets: hver preset er et ValueTree-barn med "name" + alle param-id-er.
juce::String ResonatorDeckAudioProcessor::getUserPresetName (int index) const
{
    return userPresets.getChild (index).getProperty ("name").toString();
}

void ResonatorDeckAudioProcessor::saveUserPreset (const juce::String& name)
{
    juce::ValueTree p ("P");
    p.setProperty ("name", name, nullptr);
    for (const auto& id : allParamIds)
        p.setProperty (id, param (id), nullptr);
    // behold maks 32 bruker-presets (fjern eldste)
    while (userPresets.getNumChildren() >= 32)
        userPresets.removeChild (0, nullptr);
    userPresets.addChild (p, -1, nullptr);
}

void ResonatorDeckAudioProcessor::loadUserPreset (int index)
{
    auto p = userPresets.getChild (index);
    if (! p.isValid())
        return;
    auto* ap = apvts.get();
    for (const auto& id : allParamIds)
        if (auto* par = dynamic_cast<juce::RangedAudioParameter*> (ap->getParameter (id)))
            if (p.hasProperty (id))
                par->setValueNotifyingHost (par->convertTo0to1 ((float) p.getProperty (id)));
    // oppdater aktiv snapshot slik at A/B-morph starter fra bruker-presetten
    const float morph = param ("morph");
    juce::SpinLock::ScopedLockType lock (snapshotLock);
    if (morph <= 0.5f) { captureSnapshotLocked (snapA); snapshotAValid = true; }
    else               { captureSnapshotLocked (snapB); snapshotBValid = true; }
    resetRequested.store (true);
}

const juce::String ResonatorDeckAudioProcessor::getProgramName (int index)
{
    if (index >= 0 && index < (int) kFactoryPresets.size())
        return kFactoryPresets[(size_t) index].name;
    return {};
}

//==============================================================================
juce::AudioProcessorEditor* ResonatorDeckAudioProcessor::createEditor()
{
    return new ResonatorDeckEditor (*this);
}

void ResonatorDeckAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    // lagre APVTS + A/B-snapshots + morph
    auto state = apvts->copyState();
    juce::ValueTree snap ("SNAPSHOTS");
    auto dump = [] (const std::map<juce::String, float>& m)
    {
        juce::ValueTree t ("S");
        for (const auto& [id, v] : m)
            t.setProperty (id, v, nullptr);
        return t;
    };
    snap.addChild (dump (snapA), 0, nullptr);
    snap.addChild (dump (snapB), 1, nullptr);
    snap.setProperty ("aValid", snapshotAValid, nullptr);
    snap.setProperty ("bValid", snapshotBValid, nullptr);
    state.appendChild (snap, nullptr);
    state.appendChild (userPresets, nullptr); // bruker-presets med navn følger med i state

    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void ResonatorDeckAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
    {
        auto state = juce::ValueTree::fromXml (*xml);
        auto snaps = state.getChildWithName ("SNAPSHOTS");
        if (snaps.isValid())
        {
            auto load = [] (const juce::ValueTree& t, std::map<juce::String, float>& m)
            {
                m.clear();
                for (int i = 0; i < t.getNumProperties(); ++i)
                    m[t.getPropertyName (i).toString()] = (float) t.getProperty (t.getPropertyName (i));
            };
            juce::SpinLock::ScopedLockType lock (snapshotLock);
            if (snaps.getNumChildren() > 0) load (snaps.getChild (0), snapA);
            if (snaps.getNumChildren() > 1) load (snaps.getChild (1), snapB);
            snapshotAValid = (bool) snaps.getProperty ("aValid", false);
            snapshotBValid = (bool) snaps.getProperty ("bValid", false);
            state.removeChild (snaps, nullptr);
        }
        if (auto ups = state.getChildWithName ("USERPRESETS"); ups.isValid())
        {
            userPresets = ups;
            state.removeChild (ups, nullptr);
        }
        apvts->replaceState (state);
    }
}

} // namespace tr

//==============================================================================
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new tr::ResonatorDeckAudioProcessor();
}
