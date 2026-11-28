#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "../core/ResonatorDeck.h"
#include "../core/Presets.h"
#include <array>
#include <map>

namespace tr {

//==============================================================================
// ResonatorDeckAudioProcessor — VST3/AU effektplugin: 4 (maks 8) teip-decks som
// kontinuerlig sampler input og spiller av på valgfrie tonehøyder med
// feedback per deck = shimmer-reverb + resonatorbank i samme enhet.
//
//  - Alle parametre er host-automaterbare (APVTS).
//  - Preset-system: 12 factory-presetter, A/B-snapshots og morph (0..1) mellom dem.
//  - Looplengde per deck: fri (sekunder) eller tempsynkronisert (noteverdier).
//  - Ingen egen LFO — bruk DAW-ens modulatorer.
//  - DSP ligger i tr::ResonatorEngine (samme stil som tr::TapeDeck i tapedeck-vst).
//==============================================================================
class ResonatorDeckAudioProcessor : public juce::AudioProcessor
{
public:
    static constexpr int kMaxDecks = ResonatorEngine::kMaxDecks;

    ResonatorDeckAudioProcessor();
    ~ResonatorDeckAudioProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Resonator Deck"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return ResonatorEngine::kMaxLoopSec; }

    int getNumPrograms() override { return (int) kFactoryPresets.size(); }
    int getCurrentProgram() override { return currentPreset; }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // --- parameter-id-er ---
    static juce::String deckPrefix (int deck) { return "d" + juce::String (deck) + "_"; }
    float param (const juce::String& id) const noexcept;
    bool paramBool (const juce::String& id) const noexcept { return param (id) > 0.5f; }
    int   paramInt (const juce::String& id) const noexcept { return (int) std::lround (param (id)); }

    // --- presets / A-B / morph ---
    void loadPreset (int index);          // laster factory-preset inn i APVTS + aktiv snapshot
    void storeSnapshot (bool toB);         // A/B
    bool snapshotAValid = false, snapshotBValid = false;
    int currentPreset = 0;

    // --- bruker-presets (lagres i plugin-state, egne navn) ---
    int getNumUserPresets() const { return userPresets.getNumChildren(); }
    juce::String getUserPresetName (int index) const;
    void saveUserPreset (const juce::String& name);   // lagrer nåværende APVTS-state
    void loadUserPreset (int index);                  // laster inn i APVTS + aktiv snapshot
    juce::ValueTree userPresets { "USERPRESETS" };

    std::unique_ptr<juce::AudioProcessorValueTreeState> apvts;
    ResonatorEngine engine;

    std::atomic<float> masterPeakDb { -200.0f };
    std::atomic<bool> resetRequested { false }; // nullstill loopene ved preset-bytte (ingen gammel ringing)

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout makeLayout();
    void applyParamsToEngine();            // per blokk: APVTS (+morph) -> engine targets
    void captureSnapshot (std::map<juce::String, float>& snap); // låser selv
    void captureSnapshotLocked (std::map<juce::String, float>& snap); // kaller må holde låsen
    void readSnapshot (const std::map<juce::String, float>& snap, const juce::String& id, float& out) const;

    std::array<DeckParams, (size_t) kMaxDecks> targets {};
    GlobalParams globals {};
    juce::SpinLock snapshotLock;           // beskytter snapA/snapB mot lydtråden
    std::map<juce::String, float> snapA, snapB;
    std::vector<juce::String> allParamIds;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ResonatorDeckAudioProcessor)
};

} // namespace tr
