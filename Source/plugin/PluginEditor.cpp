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
// små rotaries for hovedparametre, LFO-mål, LED-måler. Klikk i venstre felt
// velger decket for detaljvisning.
//==============================================================================
class ResonatorDeckEditor::DeckRow : public juce::Component
{
public:
    DeckRow (ResonatorDeckEditor& ed, ResonatorDeckAudioProcessor& p, int deckIndex)
        : editor (ed), proc (p), idx (deckIndex)
    {
        const auto pf = ResonatorDeckAudioProcessor::deckPrefix (idx);

        editor.addToggle (*this, pf + "on", "ON", theme::amber);
        editor.addRotary (*this, pf + "loop",   "LOOP");
        editor.addRotary (*this, pf + "fb",     "FB");
        editor.addRotary (*this, pf + "damp",   "DAMP");
        editor.addRotary (*this, pf + "bpq",    "BP-Q");
        editor.addRotary (*this, pf + "out",    "OUT");
        editor.addRotary (*this, pf + "pan",    "PAN");
        editor.addRotary (*this, pf + "lforate", "LFO Hz");
        editor.addCombo  (*this, pf + "lfotarget");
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

        // LCD: pitchforhold + cent + loop + fb
        auto lcd = juce::Rectangle<int> ((int) r.getX() + 118, (int) cy - 11, 190, 22);
        g.setColour (bgDeep);
        g.fillRect (lcd);
        const float fb = proc.param (pf + "fb");
        g.setColour (fb > 0.95f ? brick : line);
        g.drawRect (lcd.toFloat(), 1.5f);
        const double ratio = proc.param (pf + "ratio");
        const float cents = proc.param (pf + "cents");
        const double loop = proc.param (pf + "loop");
        g.setFont (monoFont (10.5f, true));
        g.setColour (fb > 0.95f ? brick : amberHot);
        juce::String txt = juce::String (ratio, 3) + "x "
                         + (cents >= 0 ? "+" : "") + juce::String ((int) cents) + "c  "
                         + juce::String (loop, 2) + "s";
        g.drawText (txt, lcd, juce::Justification::centred);
        g.setFont (monoFont (7.0f));
        g.setColour (textDim);
        g.drawText ("FB " + juce::String (fb, 2) + (fb > 0.95f ? "  !selvsving" : ""),
                    lcd.getX(), lcd.getBottom() + 1, lcd.getWidth(), 8, juce::Justification::centredLeft);

        // LED-måler helt høyre
        drawLedMeter (g, juce::Rectangle<float> ((float) r.getRight() - 14.0f, (float) r.getY() + 6.0f, 9.0f,
                                                 (float) r.getHeight() - 12.0f),
                      proc.engine.decks[(size_t) idx].outPeakDb.load());
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (4);
        // ON-toggle i venstre felt
        for (auto& c : getChildren())
            if (auto* b = dynamic_cast<juce::Button*> (c))
                b->setBounds (r.getX() + 4, r.getY() + 18, 26, 16);

        auto knobZone = juce::Rectangle<int> (r.getX() + 316, r.getY(), r.getWidth() - 316 - 118, r.getHeight());
        int n = 0;
        const int kw = knobZone.getWidth() / 7;
        for (auto& c : getChildren())
            if (auto* k = dynamic_cast<Knob*> (c))
            {
                k->setBounds (knobZone.getX() + (n % 7) * kw, knobZone.getY(), kw, knobZone.getHeight());
                ++n;
            }
        // LFO-mål-combo før måleren
        for (auto& c : getChildren())
            if (auto* cb = dynamic_cast<juce::ComboBox*> (c))
                cb->setBounds (r.getRight() - 106, r.getY() + r.getHeight() / 2 - 9, 96, 18);
    }

private:
    ResonatorDeckEditor& editor;
    ResonatorDeckAudioProcessor& proc;
    int idx;
    float reelAngle = 0.0f;
};

//==============================================================================
// WaveButton — toggle-knapp som tegner en LFO-bølgeform (sine/trekant/exp/trinn).
//==============================================================================
class WaveButton : public juce::ToggleButton
{
public:
    explicit WaveButton (int waveIndex) : juce::ToggleButton (juce::String()), idx (waveIndex) {}

    void paintButton (juce::Graphics& g, bool highlighted, bool down) override
    {
        using namespace theme;
        auto r = getLocalBounds().toFloat().reduced (2.0f);
        const bool on = getToggleState();
        g.setColour (down ? bgDeep : (on ? panelAlt.brighter (0.25f) : panelAlt));
        g.fillRoundedRectangle (r, 3.0f);
        g.setColour (on ? amberHot : line);
        g.drawRoundedRectangle (r, 3.0f, on ? 2.0f : 1.0f);
        if (highlighted && ! on)
        {
            g.setColour (amber.withAlpha (0.5f));
            g.drawRoundedRectangle (r, 3.0f, 1.5f);
        }
        // bølgeform
        juce::Path p;
        const float w = r.getWidth() - 6.0f, h = r.getHeight() - 6.0f;
        const float x0 = r.getX() + 3.0f, y0 = r.getY() + 3.0f;
        auto pt = [&] (float fx, float fy) { return juce::Point<float> (x0 + fx * w, y0 + (1.0f - fy) * h); };
        const int N = 24;
        for (int i = 0; i <= N; ++i)
        {
            const float x = (float) i / N;
            float y = 0.5f;
            switch (idx)
            {
                case 0: y = 0.5f - 0.45f * std::sin (juce::MathConstants<float>::twoPi * x); break; // sinus
                case 1: y = x < 0.5f ? 0.05f + 0.9f * (x * 2.0f) : 0.95f - 0.9f * ((x - 0.5f) * 2.0f); break; // trekant
                case 2: y = std::exp (-5.0f * x); break;                                                // exp
                default: { // tilfeldig trinnvis — deterministisk per knapp
                    const int seg = (int) (x * 4.0f);
                    static const float r[4] = { 0.2f, 0.75f, 0.4f, 0.9f };
                    y = r[seg & 3];
                    break;
                }
            }
            if (i == 0) p.startNewSubPath (pt (x, y));
            else        p.lineTo (pt (x, y));
        }
        g.setColour (on ? amberHot : theme::text);
        g.strokePath (p, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

private:
    int idx;
};

//==============================================================================
// WaveSelector — rad med 4 WaveButtons (grafisk valg av LFO-bølgeform).
//==============================================================================
class WaveSelector : public juce::Component, private juce::Timer
{
public:
    explicit WaveSelector (juce::RangedAudioParameter& p) : param (p)
    {
        for (int i = 0; i < 4; ++i)
        {
            auto b = std::make_unique<WaveButton> (i);
            b->setClickingTogglesState (true);
            const int idx = i;
            b->onClick = [this, idx] { param.setValueNotifyingHost (param.convertTo0to1 ((float) idx)); syncFromParam(); };
            addAndMakeVisible (*b);
            buttons.push_back (std::move (b));
        }
        startTimerHz (10); // synk mot host-automatisering
        syncFromParam();
    }

    void resized() override
    {
        auto r = getLocalBounds();
        const int bw = r.getWidth() / 4;
        for (int i = 0; i < 4; ++i)
            buttons[(size_t) i]->setBounds (r.getX() + i * bw, r.getY(), bw - 2, r.getHeight());
    }

private:
    void syncFromParam()
    {
        const int cur = juce::jlimit (0, 3, (int) std::lround (param.getValue() * 3.0f));
        for (int i = 0; i < 4; ++i)
            buttons[(size_t) i]->setToggleState (i == cur, juce::dontSendNotification);
    }
    void timerCallback() override { syncFromParam(); }

    juce::RangedAudioParameter& param;
    std::vector<std::unique_ptr<WaveButton>> buttons;
};

//==============================================================================
// DetailPanel — alle parametere + LFO-seksjonen for valgt deck.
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
            auto k = std::make_unique<Knob> (*proc.apvts, pf + suffix, label);
            auto* par = dynamic_cast<juce::RangedAudioParameter*> (proc.apvts->getParameter (pf + suffix));
            sliders.push_back (std::make_unique<juce::SliderParameterAttachment> (*par, k->slider));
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
        knob ("lfodepth", "LFO D"); knob ("lforate", "LFO Hz"); knob ("lfophase", "LFO PH");
        combo ("lfodiv"); toggle ("lfosync", "SYNC");
        // grafisk bølgeform-velger i stedet for nedtrekksmeny
        auto* par = dynamic_cast<juce::RangedAudioParameter*> (proc.apvts->getParameter (pf + "lfowave"));
        waveSel = std::make_unique<WaveSelector> (*par);
        addAndMakeVisible (*waveSel);
        owned.push_back (std::move (waveSel));

        // etiketter for comboer
        addAndMakeVisible (waveL); waveL.setText ("LFO WAVE", juce::dontSendNotification);
        addAndMakeVisible (divL);  divL.setText ("DIV", juce::dontSendNotification);
        for (auto* l : { &waveL, &divL })
        {
            l->setFont (monoFont (8.0f, true));
            l->setColour (juce::Label::textColourId, theme::textDim);
            l->setJustificationType (juce::Justification::centred);
        }
        resized();
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        using namespace theme;
        const auto r = getLocalBounds();
        g.setFont (monoFont (9.0f, true));
        g.setColour (amber);
        g.drawText ("DECK " + juce::String (idx + 1) + " — DETALJ (alle parametere + LFO)",
                    10, 6, 400, 12, juce::Justification::centredLeft);
        g.setFont (monoFont (8.0f));
        g.setColour (textDim);
        g.drawText ("LFO-mål (target) ligger på decket-raden — her: bølgeform, divisjon, dybde, fase, synk",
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
        // combo (div) + sync + wave-velger nederst til høyre
        int x = r.getRight() - 340;
        if (waveSel != nullptr)
        {
            waveSel->setBounds (x, r.getY() + 32, 136, 22);
            waveL.setBounds (x, r.getY() + 20, 136, 10);
            x += 146;
        }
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
                c->setBounds (x, r.getY() + 32, 60, 18);
                x += 66;
            }
        }
    }

private:
    ResonatorDeckAudioProcessor& proc;
    int idx = 0;
    std::unique_ptr<WaveSelector> waveSel;
    juce::Label waveL { {}, "LFO WAVE" }, divL { {}, "DIV" };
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
    for (int i = 0; i < (int) kFactoryPresets.size(); ++i)
        presetCombo.addItem (kFactoryPresets[(size_t) i].name, i + 1);
    presetCombo.setSelectedId (proc.currentPreset + 1, juce::dontSendNotification);
    presetCombo.addListener (this);
    presetCombo.setTooltip ("Preset - pitchforholdstabel, gain og demping per deck");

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

    // WET/DRY-fader: bruk medlemmet direkte (ikke addFader — det ville laget en
    // egen heap-slider som resized() ikke kjenner til)
    addAndMakeVisible (mixS);
    if (auto* par = dynamic_cast<juce::RangedAudioParameter*> (proc.apvts->getParameter ("mix")))
        sliderAttachments.push_back (std::make_unique<juce::SliderParameterAttachment> (*par, mixS));
    mixS.setTooltip ("mix");
    addAndMakeVisible (mixL);
    mixL.setFont (monoFont (8.0f, true));
    mixL.setColour (juce::Label::textColourId, theme::text);
    mixL.setJustificationType (juce::Justification::centred);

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

void ResonatorDeckEditor::comboBoxChanged (juce::ComboBox* cb)
{
    if (cb == &presetCombo)
        proc.loadPreset (cb->getSelectedId() - 1);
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
    morphS.setBounds (top.getX() + 494, top.getY() + 12, 130, 14);
    morphL.setBounds (top.getX() + 494, top.getY() + 28, 130, 10);

    // globale kontroller høyre side
    globalHead.setBounds (top.getRight() - 470, top.getY() + 4, 200, 10);
    int gx = top.getRight() - 460;
    mixS.setBounds (gx, top.getY() + 10, 26, 38);
    mixL.setBounds (gx - 2, top.getY() + 48 - 9, 30, 8);
    gx += 38;
    const int gw = 84;
    for (auto& c : getChildren())
    {
        if (auto* k = dynamic_cast<Knob*> (c))
        {
            const auto id = k->slider.getTooltip();
            if (id == "ingain" || id == "outgain" || id == "masterdamp" || id == "decks")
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
    if (detailPanel->currentDeck() != selectedDeck)
        rebuildDetail();
    for (auto& row : rows)
        row->tick();
    repaint();
}

} // namespace tr
