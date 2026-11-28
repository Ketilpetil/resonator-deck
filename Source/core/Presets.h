#pragma once
#include "ResonatorDeck.h"
#include <array>
#include <juce_core/juce_core.h>

namespace tr {

//==============================================================================
// Preset — ett navn + tilstand for alle 8 decks + antall aktive decks.
// Hver preset foreslår også 1-2 LFO-mål (inne i DeckParams), resten står av.
//==============================================================================
struct Preset
{
    juce::String name;
    int numActive = 4;
    std::array<DeckParams, (size_t) ResonatorEngine::kMaxDecks> decks {};
};

// De åtte forhåndsinnlastede presetene (rekkefølge = GUI-velger).
extern const std::array<Preset, 12> kFactoryPresets;
extern const juce::StringArray kPresetNames;

// Hjelper for å bygge presets kompakt.
inline DeckParams makeDeck (float ratio, float cents, float loopSec, float fb,
                            float dampHz, float bpQ, float outGain, float pan,
                            float age = 0.3f, float wow = 0.05f, float sat = 0.15f)
{
    DeckParams d;
    d.ratio = ratio; d.cents = cents; d.loopSec = loopSec; d.fb = fb;
    d.dampHz = dampHz; d.bpQ = bpQ; d.outGain = outGain; d.pan = pan; d.age = age;
    d.wow = wow; d.sat = sat;
    return d;
}

} // namespace tr
