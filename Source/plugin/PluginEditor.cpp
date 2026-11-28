#include "PluginEditor.h"
#include "../app/SovietTheme.h"
#include <cmath>

namespace tr {

namespace {

juce::Font monoFont (float size, bool bold = false)
{
    return juce::Font ("Menlo", size, bold ? juce::Font::bold : juce::Font::plain);
}

// Samme spolehjul som i DAW-en og i tapedeck-vst (TapeDeckView / PluginEditor)
void drawReel (juce::Graphics& g, float cx, float cy, float r, float angle)
{
    using namespace theme;
    g.setColour (bgDeep);
    g.fillEllipse (cx - r, cy - r, r * 2.0f, r * 2.0f);
    g.setColour (line);
    g.drawEllipse (cx - r, cy - r, r * 2.0f, r * 2.0f, 1.5f);
    g.setColour (textDim);
    for (int k = 0; k < 3; ++k)
    {
        const float a = angle + (float) k * 2.0f * (float) M_PI / 3.0f;
        g.drawLine (cx, cy, cx + std::cos (a) * (r - 2.5f), cy + std::sin (a) * (r - 2.5f), 1.5f);
    }
    g.setColour (amber);
    g.fillEllipse (cx - 2.0f, cy - 2.0f, 4.0f, 4.0f);
}

void drawLedMeter (juce::Graphics& g, juce::Rectangle<float> r, float db)
{
    using namespace theme;
    g.setColour (bgDeep);
    g.fillRect (r);
    g.setColour (line);
    g.drawRect (r, 1.0f);
    const double norm = juce::jlimit (0.0, 1.0, (db + 60.0) / 63.0);
    const int lit = (int) (norm * 10);
    for (int i = 0; i < 10; ++i)
    {
        const auto seg = r.reduced (1.5f).withY (r.getBottom() - 2.0f - (i + 1) * (r.getHeight() - 3.0f) / 10.0f)
                            .withHeight ((r.getHeight() - 3.0f) / 10.0f - 1.0f);
        g.setColour (i < lit ? (i >= 8 ? juce::Colour (0xffff3b30) : (i >= 6 ? amberHot : juce::Colour (0xff6fbf5a)))
                             : line);
        g.fillRect (seg);
    }
}

} // namespace

//==============================================================================
// Knob — rotary (L&F tegner metallknott) + monospace-etikett under.
//==============================================================================
class Knob : public juce::Component
{
public:
    Knob (juce::AudioProcessorValueTreeState& apvts, const juce::String& id, const juce::String& label)
        : slider (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox)
    {
        addAndMakeVisible (slider);
        auto* p = dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (id));
        attachment = std::make_unique<juce::SliderParameterAttachment> (*p, slider);
        if (label.isNotEmpty())
        {
            lbl.setText (label, juce::dontSendNotification);
            lbl.setJustificationType (juce::Justification::centred);
            lbl.setColour (juce::Label::textColourId, theme::text);
            lbl.setFont (monoFont (8.0f, true));
            addAndMakeVisible (lbl);
        }
        slider.setTooltip (id);
    }

    void resized() override
    {
        auto r = getLocalBounds();
        if (lbl.getText().isNotEmpty())
        {
            lbl.setBounds (r.removeFromBottom (10));
            slider.setBounds (r.reduced (1));
        }
        else
            slider.setBounds (r);
    }

    juce::Slider slider;

private:
    juce::Label lbl;
    std::unique_ptr<juce::SliderParameterAttachment> attachment;
};

//==============================================================================
// DeckRow — én horisontal teip-rad: spolehjul + bånd + LCD (pitch/loop/fb),
// små rotaries for hovedparametre, SYNC-toggle + loop-divisions-combo,
// LED-måler. Klikk i venstre felt velger decket for detaljvisning.
//==============================================================================
class ResonatorDeckEditor::DeckRow : public juce::Component,
                                     private juce::Slider::Listener
{
public:
    DeckRow (ResonatorDeckEditor& ed, ResonatorDeckAudioProcessor& p, int deckIndex)
        : editor (ed), proc (p), idx (deckIndex), pf (ResonatorDeckAudioProcessor::deckPrefix (deckIndex))
    {
        editor.addToggle (*this, pf + "on", "ON", theme::amber);
        pitchSlider = &editor.addRotary (*this, pf + "ratio", "PITCH"); // egen pitch-knob på raden
        pitchSlider->addListener (this);
        editor.addToggle (*this, pf + "snapsemi", "SNAP", theme::amberHot);
        editor.addToggle (*this, pf + "polinv", "POL", theme::brick);   // fasevending per deck
        editor.addRotary (*this, pf + "loop",   "LOOP");
        editor.addRotary (*this, pf + "fb",     "FB");
        editor.addRotary (*this, pf + "damp",   "DAMP");
        editor.addRotary (*this, pf + "bpq",    "BP-Q");
        editor.addRotary (*this, pf + "out",    "OUT");
        editor.addRotary (*this, pf + "pan",    "PAN");
        editor.addRotary (*this, pf + "sat",    "SAT");
        editor.addToggle (*this, pf + "loopsync", "SYNC", theme::amberHot);
        editor.addCombo  (*this, pf + "loopdiv");
    }

    // SNAP på + bruker drar PITCH -> lås til nærmeste halvtone (12/oktav)
    void sliderValueChanged (juce::Slider* s) override
    {
        if (s != pitchSlider || proc.paramBool (pf + "snapsemi") == false)
            return;
        if (! juce::ModifierKeys::getCurrentModifiers().isAnyMouseButtonDown())
            return; // ikke snap host-automatisering — bare bruker-drag
        auto* par = dynamic_cast<juce::RangedAudioParameter*> (proc.apvts->getParameter (pf + "ratio"));
        if (par == nullptr)
            return;
        const float r = par->convertFrom0to1 (par->getValue());
        const float snapped = snapRatioToSemitone (r);
        if (std::fabs (snapped - r) > 1e-4f)
            par->setValueNotifyingHost (par->convertTo0to1 (snapped));
    }

    void tick()
    {
        reelAngle += (float) proc.engine.decks[(size_t) idx].readSpeed() * 0.10f;
        repaint();
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.x < 190) // venstre felt = velg deck for detaljvisning
            editor.selectedDeck = idx;
    }

    void paint (juce::Graphics& g) override
    {
        using namespace theme;
        const auto r = getLocalBounds();
        const auto pf = ResonatorDeckAudioProcessor::deckPrefix (idx);
        const bool on = proc.paramBool (pf + "on");
        const bool selected = (editor.selectedDeck == idx);

        juce::ColourGradient grad (panel.brighter (0.08f), (float) r.getX(), (float) r.getY(),
                                    panel.darker (0.25f), (float) r.getX(), (float) r.getBottom(), false);
        g.setGradientFill (grad);
        g.fillRect (r);
        g.setColour (line);
        g.drawRect (r, 1);
        if (selected)
        {
            g.setColour (amber);
            g.drawRect (r.reduced (0.5f), 2);
        }
        theme::drawScrews (g, r, line);

        if (! on)
        {
            g.setColour (bgDeep.withAlpha (0.55f));
            g.fillRect (r);
        }

        // venstre felt: nummer + spolehjul + bånd + LCD
        const float cy = r.getY() + r.getHeight() * 0.5f;
        const float rl = r.getX() + 34.0f, rr = r.getX() + 96.0f;
        const float rad = juce::jlimit (11.0f, 17.0f, r.getHeight() * 0.26f);
        g.setColour (juce::Colour (0xff6b4f2a));
        g.drawLine (rl, cy + rad * 0.45f, rr, cy + rad * 0.45f, 2.0f);
        g.drawLine (rl, cy - rad * 0.45f, rr, cy - rad * 0.45f, 1.2f);
        drawReel (g, rl, cy, rad, reelAngle);
        drawReel (g, rr, cy, rad, -reelAngle * 1.13f);

        g.setFont (monoFont (10.0f, true));
        g.setColour (on ? amber : textDim);
        g.drawText ("D" + juce::String (idx + 1), r.getX() + 6, r.getY() + 4, 24, 12, juce::Justification::centredLeft);

        // LCD: pitchforhold + cent (kompakt — PITCH-knob og LOOP står på raden)
        auto lcd = juce::Rectangle<int> ((int) r.getX() + 112, (int) cy - 11, 148, 22);
        g.setColour (bgDeep);
        g.fillRect (lcd);
        const float fb = proc.param (pf + "fb");
        g.setColour (fb > 0.95f ? brick : line);
        g.drawRect (lcd.toFloat(), 1.5f);
        const double ratio = proc.param (pf + "ratio");
        const float cents = proc.param (pf + "cents");
        g.setFont (monoFont (10.5f, true));
        g.setColour (fb > 0.95f ? brick : amberHot);
        juce::String txt = juce::String (ratio, 3) + "x "
                         + (cents >= 0 ? "+" : "") + juce::String ((int) cents) + "c";
        g.drawText (txt, lcd, juce::Justification::centred);
        g.setFont (monoFont (7.0f));
        g.setColour (textDim);
        g.drawText ("FB " + juce::String (fb, 2) + (fb > 0.95f ? "  !self-osc" : ""),
                    lcd.getX(), lcd.getBottom() + 1, lcd.getWidth(), 8, juce::Justification::centredLeft);

        // LED-måler helt høyre
        drawLedMeter (g, juce::Rectangle<float> ((float) r.getRight() - 14.0f, (float) r.getY() + 6.0f, 9.0f,
                                                 (float) r.getHeight() - 12.0f),
                      proc.engine.decks[(size_t) idx].outPeakDb.load());
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (4);
        // samle kontrollene i opprettelsesrekkefølge
        std::vector<Knob*> knobs;
        juce::Button* onB = nullptr; juce::Button* snapB = nullptr; juce::Button* polB = nullptr; juce::Button* syncB = nullptr;
        juce::ComboBox* divC = nullptr;
        for (auto* c : getChildren())
        {
            if (auto* k = dynamic_cast<Knob*> (c)) knobs.push_back (k);
            else if (auto* b = dynamic_cast<juce::Button*> (c))
            {
                if (onB == nullptr) onB = b;
                else if (snapB == nullptr) snapB = b;
                else if (polB == nullptr) polB = b;
                else syncB = b;
            }
            else if (auto* cb = dynamic_cast<juce::ComboBox*> (c)) divC = cb;
        }
        if (onB != nullptr)
            onB->setBounds (r.getX() + 4, r.getY() + 18, 26, 16); // ON i venstre felt

        // rad: PITCH, SNAP, POL, LOOP, SYNC, DIV, FB, DAMP, BP-Q, OUT, PAN, SAT
        int x = r.getX() + 266;
        const int rightLim = r.getRight() - 18; // LED-måler helt høyre
        const int syncW = 44, divW = 84, snapW = 40, polW = 36, gap = 3;
        const int nKnobs = (int) knobs.size(); // 8
        const int extraW = snapW + polW + syncW + divW;
        const int kw = juce::jmax (30, (rightLim - x - extraW - (nKnobs + 4) * gap) / nKnobs);
        const int midY = r.getY() + r.getHeight() / 2 - 9;
        auto placeKnob = [&] (int i) { knobs[(size_t) i]->setBounds (x, r.getY(), kw, r.getHeight()); x += kw + gap; };
        auto placeSmall = [&] (juce::Component* c, int w) { c->setBounds (x, midY, w, 18); x += w + gap; };
        if (nKnobs >= 1) placeKnob (0);                             // PITCH
        if (snapB != nullptr) placeSmall (snapB, snapW);            // SNAP ved PITCH
        if (polB != nullptr)  placeSmall (polB, polW);              // POL (fasevending)
        if (nKnobs >= 2) placeKnob (1);                             // LOOP
        if (syncB != nullptr) placeSmall (syncB, syncW);            // SYNC rett etter LOOP
        if (divC != nullptr)  placeSmall (divC, divW);              // DIV
        for (int i = 2; i < nKnobs; ++i) placeKnob (i);             // FB, DAMP, BP-Q, OUT, PAN, SAT
    }

private:
    ResonatorDeckEditor& editor;
    ResonatorDeckAudioProcessor& proc;
    int idx;
    juce::String pf;
    juce::Slider* pitchSlider = nullptr;
    float reelAngle = 0.0f;
};

//==============================================================================
// DetailPanel — alle parametere for valgt deck (loop-sync ligger på raden).
// Bygges om hver gang brukeren velger et annet deck.
//==============================================================================
class ResonatorDeckEditor::DetailPanel : public juce::Component
{
public:
    DetailPanel (ResonatorDeckEditor&, ResonatorDeckAudioProcessor& p) : proc (p) {}
    int currentDeck() const { return idx; }

    void rebuild (int deck)
    {
        idx = deck;
        owned.clear(); sliders.clear(); buttons.clear(); combos.clear();
        while (getNumChildComponents() > 0)
            removeChildComponent (getChildComponent (0));
        const auto pf = ResonatorDeckAudioProcessor::deckPrefix (idx);

        auto knob = [&] (const char* suffix, const char* label)
        {
            // Knob-konstruktøren lager allerede SliderParameterAttachment —
            // en ekstra attachment på samme slider ga dobbel removeListener
            // ved rebuild (kræsj mens man dro pitch etter rad-bytt)
            auto k = std::make_unique<Knob> (*proc.apvts, pf + suffix, label);
            addAndMakeVisible (*k);
            owned.push_back (std::move (k));
        };
        auto combo = [&] (const char* suffix)
        {
            auto cb = std::make_unique<juce::ComboBox>();
            auto* par = dynamic_cast<juce::RangedAudioParameter*> (proc.apvts->getParameter (pf + suffix));
            if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (par))
                for (int i = 0; i < choice->choices.size(); ++i)
                    cb->addItem (choice->choices[(size_t) i], i + 1);
            combos.push_back (std::make_unique<juce::ComboBoxParameterAttachment> (*par, *cb));
            addAndMakeVisible (*cb);
            owned.push_back (std::move (cb));
        };
        auto toggle = [&] (const char* suffix, const char* text)
        {
            auto b = std::make_unique<juce::ToggleButton> (text);
            auto* par = dynamic_cast<juce::RangedAudioParameter*> (proc.apvts->getParameter (pf + suffix));
            buttons.push_back (std::make_unique<juce::ButtonParameterAttachment> (*par, *b));
            theme::styleToggle (*b, theme::amber);
            addAndMakeVisible (*b);
            owned.push_back (std::move (b));
        };

        knob ("ratio", "PITCH x"); knob ("cents", "CENT"); knob ("bpoff", "BP x");
        knob ("wow", "WOW");      knob ("wowrate", "WOW Hz"); knob ("age", "AGE");
        combo ("loopdiv"); toggle ("loopsync", "LOOP SYNC");

        // etikett for combo
        addAndMakeVisible (divL);  divL.setText ("LOOP DIV", juce::dontSendNotification);
        divL.setFont (monoFont (8.0f, true));
        divL.setColour (juce::Label::textColourId, theme::textDim);
        divL.setJustificationType (juce::Justification::centred);
        resized();
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        using namespace theme;
        const auto r = getLocalBounds();
        g.setFont (monoFont (9.0f, true));
        g.setColour (amber);
        g.drawText ("DECK " + juce::String (idx + 1) + " — DETAIL (all params)",
                    10, 6, 400, 12, juce::Justification::centredLeft);
        g.setFont (monoFont (8.0f));
        g.setColour (textDim);
        g.drawText ("LOOP, FB, DAMP, BP-Q, OUT, PAN, SAT sit on the deck row — LOOP SYNC/DIV here too. Modulate with your DAW's LFOs.",
                    10, 20, r.getWidth() - 20, 10, juce::Justification::centredLeft);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (6);
        r.removeFromTop (30); // tittel
        int n = 0;
        const int kw = 86;
        for (auto& c : owned)
        {
            if (dynamic_cast<Knob*> (c.get()))
            {
                c->setBounds (r.getX() + (n % 9) * kw, r.getY() + (n / 9) * 62, kw - 4, 58);
                ++n;
            }
        }
        // loop-div combo + sync-toggle nederst til høyre
        int x = r.getRight() - 240;
        for (auto& c : owned)
        {
            if (auto* cb = dynamic_cast<juce::ComboBox*> (c.get()))
            {
                cb->setBounds (x, r.getY() + 32, 104, 18);
                divL.setBounds (x, r.getY() + 20, 104, 10);
                x += 110;
            }
            else if (dynamic_cast<juce::Button*> (c.get()))
            {
                c->setBounds (x, r.getY() + 32, 96, 18);
                x += 102;
            }
        }
    }

private:
    ResonatorDeckAudioProcessor& proc;
    int idx = 0;
    juce::Label divL { {}, "LOOP DIV" };
    std::vector<std::unique_ptr<juce::Component>> owned;
    std::vector<std::unique_ptr<juce::SliderParameterAttachment>> sliders;
    std::vector<std::unique_ptr<juce::ButtonParameterAttachment>> buttons;
    std::vector<std::unique_ptr<juce::ComboBoxParameterAttachment>> combos;
};

//==============================================================================
ResonatorDeckEditor::ResonatorDeckEditor (ResonatorDeckAudioProcessor& p)
    : juce::AudioProcessorEditor (&p), proc (p)
{
    laf = std::make_unique<PluginLookAndFeel>();
    setLookAndFeel (laf.get());

    addAndMakeVisible (presetCombo);
    rebuildPresetCombo();
    presetCombo.addListener (this);
    presetCombo.setTooltip ("Preset - factory + your saved presets");

    // fasevender alle decks (individuell POL per rad)
    addAndMakeVisible (btnInvAll);
    theme::styleToggle (btnInvAll, theme::brick);
    btnInvAll.setTooltip ("Flip polarity (phase invert) on ALL decks");
    btnInvAll.onClick = [this]
    {
        for (int d = 0; d < kMaxDecks; ++d)
            if (auto* par = dynamic_cast<juce::RangedAudioParameter*> (
                    proc.apvts->getParameter (ResonatorDeckAudioProcessor::deckPrefix (d) + "polinv")))
                par->setValueNotifyingHost (par->convertTo0to1 (par->getValue() > 0.5f ? 0.0f : 1.0f));
    };

    // lagre nåværende tilstand som bruker-preset med eget navn
    addAndMakeVisible (btnSave);
    theme::styleToggle (btnSave, theme::amber);
    btnSave.setTooltip ("Save current state as a user preset (custom name)");
    btnSave.onClick = [this]
    {
        auto* w = new juce::AlertWindow ("Save user preset", "Preset name:", juce::MessageBoxIconType::NoIcon);
        w->addTextEditor ("name", "My Preset");
        w->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
        w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        w->enterModalState (true, juce::ModalCallbackFunction::create ([this, w] (int result)
        {
            if (result == 1)
            {
                const auto name = w->getTextEditorContents ("name").trim();
                if (name.isNotEmpty())
                {
                    proc.saveUserPreset (name);
                    rebuildPresetCombo();
                    presetCombo.setSelectedId (1000 + proc.getNumUserPresets() - 1, juce::sendNotification);
                }
            }
        }), true); // deleteWhenDismissed
    };

    addAndMakeVisible (btnA);
    btnA.setTooltip ("Lagre nåværende tilstand som A");
    btnA.onClick = [this] { proc.storeSnapshot (false);
                            if (auto* par = dynamic_cast<juce::RangedAudioParameter*> (proc.apvts->getParameter ("morph")))
                                par->setValueNotifyingHost (0.0f); };
    theme::styleToggle (btnA, theme::amber);
    addAndMakeVisible (btnB);
    btnB.setTooltip ("Lagre nåværende tilstand som B");
    btnB.onClick = [this] { proc.storeSnapshot (true);
                            if (auto* par = dynamic_cast<juce::RangedAudioParameter*> (proc.apvts->getParameter ("morph")))
                                par->setValueNotifyingHost (1.0f); };
    theme::styleToggle (btnB, theme::amber);

    addAndMakeVisible (morphS);
    {
        auto* par = dynamic_cast<juce::RangedAudioParameter*> (proc.apvts->getParameter ("morph"));
        sliderAttachments.push_back (std::make_unique<juce::SliderParameterAttachment> (*par, morphS));
    }
    addAndMakeVisible (morphL);
    morphL.setFont (monoFont (8.0f, true));
    morphL.setColour (juce::Label::textColourId, theme::textDim);
    morphL.setJustificationType (juce::Justification::centred);

    // globale kontroller i topp-raden
    addAndMakeVisible (globalHead);
    globalHead.setFont (monoFont (8.0f, true));
    globalHead.setColour (juce::Label::textColourId, theme::textDim);

    // globale kontroller i topp-raden (inkl. WET/DRY som stor rotary-knob)
    addRotary (*this, "mix",        "WET/DRY");
    addRotary (*this, "ingain",     "IN dB");
    addRotary (*this, "outgain",    "OUT dB");
    addRotary (*this, "masterdamp", "M-DAMP");
    addRotary (*this, "decks",      "DECKS");

    // deck-rader
    for (int i = 0; i < kMaxDecks; ++i)
    {
        rows[(size_t) i] = std::make_unique<DeckRow> (*this, proc, i);
        addAndMakeVisible (*rows[(size_t) i]);
    }

    // detaljpanel
    detailPanel = std::make_unique<DetailPanel> (*this, proc);
    addAndMakeVisible (*detailPanel);
    rebuildDetail();

    setSize (1200, 54 + kMaxDecks * 64 + 8 + 172);
    startTimerHz (30);
}

void ResonatorDeckEditor::rebuildDetail()
{
    detailPanel->rebuild (selectedDeck);
    resized();
}

ResonatorDeckEditor::~ResonatorDeckEditor()
{
    stopTimer();
    presetCombo.removeListener (this);
    setLookAndFeel (nullptr);
}

//==============================================================================
juce::Slider& ResonatorDeckEditor::addRotary (juce::Component& parent, const juce::String& id, const juce::String& label)
{
    auto k = std::make_unique<Knob> (*proc.apvts, id, label);
    auto& ref = *k;
    parent.addAndMakeVisible (ref);
    owned.push_back (std::move (k));
    return ref.slider;
}

juce::Button& ResonatorDeckEditor::addToggle (juce::Component& parent, const juce::String& id,
                                              const juce::String& text, juce::Colour onCol)
{
    auto b = std::make_unique<juce::ToggleButton> (text);
    auto* p = dynamic_cast<juce::RangedAudioParameter*> (proc.apvts->getParameter (id));
    buttonAttachments.push_back (std::make_unique<juce::ButtonParameterAttachment> (*p, *b));
    theme::styleToggle (*b, onCol);
    auto& ref = *b;
    parent.addAndMakeVisible (ref);
    owned.push_back (std::move (b));
    return ref;
}

juce::ComboBox& ResonatorDeckEditor::addCombo (juce::Component& parent, const juce::String& id)
{
    auto cb = std::make_unique<juce::ComboBox>();
    auto* p = dynamic_cast<juce::RangedAudioParameter*> (proc.apvts->getParameter (id));
    if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (p))
        for (int i = 0; i < choice->choices.size(); ++i)
            cb->addItem (choice->choices[(size_t) i], i + 1);
    comboAttachments.push_back (std::make_unique<juce::ComboBoxParameterAttachment> (*p, *cb));
    auto& ref = *cb;
    parent.addAndMakeVisible (ref);
    owned.push_back (std::move (cb));
    return ref;
}

juce::Slider& ResonatorDeckEditor::addFader (juce::Component& parent, const juce::String& id)
{
    auto s = std::make_unique<juce::Slider> (juce::Slider::LinearVertical, juce::Slider::NoTextBox);
    auto* p = dynamic_cast<juce::RangedAudioParameter*> (proc.apvts->getParameter (id));
    sliderAttachments.push_back (std::make_unique<juce::SliderParameterAttachment> (*p, *s));
    auto& ref = *s;
    parent.addAndMakeVisible (ref);
    owned.push_back (std::move (s));
    return ref;
}

void ResonatorDeckEditor::rebuildPresetCombo()
{
    const int prevSel = presetCombo.getSelectedId();
    presetCombo.clear();
    for (int i = 0; i < (int) kFactoryPresets.size(); ++i)
        presetCombo.addItem (kFactoryPresets[(size_t) i].name, i + 1);
    const int nUser = proc.getNumUserPresets();
    if (nUser > 0)
    {
        presetCombo.addSeparator();
        for (int i = 0; i < nUser; ++i)
            presetCombo.addItem ("* " + proc.getUserPresetName (i), 1000 + i + 1);
    }
    presetCombo.setSelectedId (prevSel > 0 ? prevSel : proc.currentPreset + 1, juce::dontSendNotification);
}

void ResonatorDeckEditor::comboBoxChanged (juce::ComboBox* cb)
{
    if (cb == &presetCombo)
    {
        const int id = cb->getSelectedId();
        if (id >= 1000)
            proc.loadUserPreset (id - 1000 - 1);
        else if (id > 0)
            proc.loadPreset (id - 1);
    }
}

//==============================================================================
void ResonatorDeckEditor::paint (juce::Graphics& g)
{
    using namespace theme;
    auto r = getLocalBounds();
    g.setColour (bgDeep);
    g.fillRect (r);

    // topp-rad
    auto top = r.removeFromTop (54);
    g.setColour (panel);
    g.fillRect (top);
    g.setColour (line);
    g.drawLine ((float) top.getX(), (float) top.getBottom() - 1.0f, (float) top.getRight(), (float) top.getBottom() - 1.0f, 1.0f);
    g.drawText ("RESONATOR DECK", top.getX() + 10, top.getY() + 6, 200, 16, juce::Justification::centredLeft);
    g.setFont (monoFont (8.0f));
    g.setColour (textDim);
    g.drawText ("shimmer + resonatorbank", top.getX() + 10, top.getY() + 26, 200, 10, juce::Justification::centredLeft);

    // master-måler i topp-raden
    auto mr = juce::Rectangle<float> ((float) top.getRight() - 24.0f, (float) top.getY() + 8.0f, 12.0f, 38.0f);
    drawLedMeter (g, mr, proc.masterPeakDb.load());
    g.setFont (monoFont (7.0f));
    g.setColour (textDim);
    g.drawText ("OUT", top.getRight() - 26, top.getBottom() - 10, 30, 8, juce::Justification::centredRight);

    // detaljpanel-bakgrunn
    {
        auto dr = juce::Rectangle<int> (8, 54 + kMaxDecks * 64 + 4, getWidth() - 16, 164);
        g.setColour (panel);
        g.fillRect (dr);
        g.setColour (line);
        g.drawRect (dr, 2);
        theme::drawScrews (g, dr, line);
    }
}

void ResonatorDeckEditor::resized()
{
    auto r = getLocalBounds();
    auto top = r.removeFromTop (54);

    presetCombo.setBounds (top.getX() + 216, top.getY() + 8, 190, 22);
    btnA.setBounds (top.getX() + 414, top.getY() + 8, 34, 22);
    btnB.setBounds (top.getX() + 452, top.getY() + 8, 34, 22);
    morphS.setBounds (top.getX() + 494, top.getY() + 12, 110, 14);
    morphL.setBounds (top.getX() + 494, top.getY() + 28, 110, 10);
    btnInvAll.setBounds (top.getX() + 612, top.getY() + 8, 62, 22);
    btnSave.setBounds (top.getX() + 680, top.getY() + 8, 56, 22);

    // globale kontroller høyre side (5 rotaries: WET/DRY, IN, OUT, M-DAMP, DECKS)
    globalHead.setBounds (top.getRight() - 424, top.getY() + 4, 200, 10);
    int gx = top.getRight() - 416;
    const int gw = 82;
    for (auto& c : getChildren())
    {
        if (auto* k = dynamic_cast<Knob*> (c))
        {
            const auto id = k->slider.getTooltip();
            if (id == "mix" || id == "ingain" || id == "outgain" || id == "masterdamp" || id == "decks")
            {
                k->setBounds (gx, top.getY() + 2, gw, 46);
                gx += gw + 2;
            }
        }
    }

    // deck-rader
    for (int i = 0; i < kMaxDecks; ++i)
        rows[(size_t) i]->setBounds (r.getX() + 8, r.getY() + 2 + i * 64, r.getWidth() - 16, 60);

    // detaljpanel nederst
    detailPanel->setBounds (r.getX() + 8, r.getY() + 8 + kMaxDecks * 64, r.getWidth() - 16, 164);
}

void ResonatorDeckEditor::timerCallback()
{
    // ikke bygg om detaljpanelet mens brukeren drar i en kontroll — det kan
    // ødelegge slideren midt i en drag (kræsj ved pitch-drag etter rad-bytt)
    if (detailPanel->currentDeck() != selectedDeck
        && ! juce::ModifierKeys::getCurrentModifiers().isAnyMouseButtonDown())
        rebuildDetail();
    for (auto& row : rows)
        row->tick();
    repaint();
}

} // namespace tr
