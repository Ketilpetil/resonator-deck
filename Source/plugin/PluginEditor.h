#pragma once
#include "PluginProcessor.h"
#include "PluginLookAndFeel.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <array>
#include <vector>

namespace tr {

//==============================================================================
// ResonatorDeckEditor — GUI i "Soviet wave"-stil (samme palett/typografi som
// tapedeck-vst og Transformator): mørk varm bakgrunn, én teip-rad per deck med
// ALLE parametere på raden (spolehjul + LCD + knobs + LED-måler), preset-velger
// øverst med A/B + morph + INV ALL + SAVE (bruker-presets). Looplengde per rad:
// fri eller tempsynkronisert (SYNC + noteverdi). Ingen LFO i pluginen.
//==============================================================================
class ResonatorDeckEditor : public juce::AudioProcessorEditor,
                            private juce::Timer,
                            private juce::ComboBox::Listener
{
public:
    explicit ResonatorDeckEditor (ResonatorDeckAudioProcessor&);
    ~ResonatorDeckEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void timerCallback() override;
    void comboBoxChanged (juce::ComboBox*) override;

    juce::Slider& addRotary (juce::Component& parent, const juce::String& id, const juce::String& label);
    juce::Button& addToggle (juce::Component& parent, const juce::String& id, const juce::String& text, juce::Colour onCol);
    juce::ComboBox& addCombo (juce::Component& parent, const juce::String& id);
    juce::Slider& addFader (juce::Component& parent, const juce::String& id);

    // velg deck (amber ramme på raden; også brukt av gui_smoke-testen)
    void selectDeck (int d) { selectedDeck = d; repaint(); }

    ResonatorDeckAudioProcessor& proc;

private:
    class DeckRow;
    static constexpr int kMaxDecks = ResonatorDeckAudioProcessor::kMaxDecks;

    std::unique_ptr<PluginLookAndFeel> laf;
    std::array<std::unique_ptr<DeckRow>, (size_t) ResonatorDeckAudioProcessor::kMaxDecks> rows;
    int selectedDeck = 0;

    // topp-rad
    juce::ComboBox presetCombo;
    juce::TextButton btnA { "A" }, btnB { "B" };
    juce::TextButton btnInvAll { "INV ALL" };  // fasevender alle decks
    juce::TextButton btnSave { "SAVE" };       // lagre bruker-preset med navn
    juce::Slider morphS { juce::Slider::LinearHorizontal, juce::Slider::NoTextBox };
    juce::Label morphL { {}, "MORPH" };
    void rebuildPresetCombo();                 // factory + bruker-presets i comboen
    // (tittel tegnes i paint — ikke eget label, unngår dobbel-tegning)

    // global-seksjon (WET/DRY er en rotary-knob sammen med IN/OUT/DAMP/DECKS)
    juce::Label  globalHead { {}, "MASTER" };

    friend class DeckRow;

    std::vector<std::unique_ptr<juce::Component>> owned;
    std::vector<std::unique_ptr<juce::SliderParameterAttachment>> sliderAttachments;
    std::vector<std::unique_ptr<juce::ButtonParameterAttachment>> buttonAttachments;
    std::vector<std::unique_ptr<juce::ComboBoxParameterAttachment>> comboAttachments;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ResonatorDeckEditor)
};

} // namespace tr
