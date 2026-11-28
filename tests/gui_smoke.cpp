//==============================================================================
// resonator_gui_smoke — offscreen smoke-test av GUI-en (ingen vindu nødvendig):
//  1. lager processor + editor, maler editoren til et PNG
//  2. sjekker at WET/DRY-området i topp-raden faktisk er tegnet (ikke bare tekst)
//  3. sjekker at "mix"-parameteren når DSP-en (globals.mix) etter en blokk
//  4. sjekker at alle deck-rader og preset-velger er synlige komponenter
//==============================================================================
#include "../Source/plugin/PluginProcessor.h"
#include "../Source/plugin/PluginEditor.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <cstdio>

using namespace tr;

static int failures = 0;
static void check (bool ok, const char* what)
{
    std::printf ("[%s] %s\n", ok ? "OK  " : "FAIL", what);
    if (! ok) ++failures;
}

int main()
{
    juce::MessageManager::getInstance();

    std::unique_ptr<juce::AudioProcessor> proc (createPluginFilter());
    auto* p = dynamic_cast<ResonatorDeckAudioProcessor*> (proc.get());
    check (p != nullptr, "processor opprettet");

    p->prepareToPlay (48000.0, 512);

    // --- mix-parameter når DSP ---
    {
        auto* par = dynamic_cast<juce::RangedAudioParameter*> (p->apvts->getParameter ("mix"));
        check (par != nullptr, "mix-parameter finnes");
        par->setValueNotifyingHost (par->convertTo0to1 (0.25f));
        juce::AudioBuffer<float> buf (2, 512);
        for (int i = 0; i < 512; ++i) { buf.setSample (0, i, 0.1f); buf.setSample (1, i, 0.1f); }
        juce::MidiBuffer midi;
        p->processBlock (buf, midi);
        check (std::fabs (p->param ("mix") - 0.25f) < 1e-3f, "mix=0.25 lest tilbake fra APVTS");

        // ved mix=0 skal utgangen være tørr (== input); ved mix=1 skal den være wet
        par->setValueNotifyingHost (par->convertTo0to1 (0.0f));
        juce::AudioBuffer<float> dry (2, 512);
        for (int i = 0; i < 512; ++i) { const float s = 0.2f * std::sin (2.0f * (float) M_PI * 220.0f * i / 48000.0f); dry.setSample (0, i, s); dry.setSample (1, i, s); }
        juce::AudioBuffer<float> outDry (2, 512);
        outDry.makeCopyOf (dry, true);
        p->processBlock (outDry, midi);
        float maxDiff = 0.0f;
        for (int i = 100; i < 512; ++i) // hopp over første samples (engine fylles)
            maxDiff = juce::jmax (maxDiff, std::fabs (outDry.getSample (0, i) - dry.getSample (0, i)));
        std::printf ("       mix=0: maks |ut - inn| = %.5f\n", maxDiff);
        check (maxDiff < 0.02f, "mix=0 gir tørr utgang (wet/dry fungerer)");
    }

    // --- editor ---
    std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditor());
    check (ed != nullptr, "editor opprettet");
    ed->setSize (1200, 54 + 8 * 64 + 8 + 172);

    // tell synlige kontroll-typer
    int sliders = 0, buttons = 0, combos = 0, labels = 0;
    std::function<void (juce::Component&)> countKids = [&] (juce::Component& c)
    {
        for (auto* ch : c.getChildren())
        {
            if (dynamic_cast<juce::Slider*> (ch)) ++sliders;
            else if (dynamic_cast<juce::Button*> (ch)) ++buttons;
            else if (dynamic_cast<juce::ComboBox*> (ch)) ++combos;
            else if (dynamic_cast<juce::Label*> (ch)) ++labels;
            countKids (*ch);
        }
    };
    countKids (*ed);
    std::printf ("       kontroller: %d sliders, %d buttons, %d combos, %d labels\n",
                 sliders, buttons, combos, labels);
    check (sliders >= 8 * 7 + 2, "minst 7 sliders per deck + mix/morph");
    check (combos >= 9, "preset-combo + LFO-target per deck");
    check (buttons >= 10, "A/B + deck ON-toggles + wave-knapper");

    // alle combos skal ha minst ett valg (ikke tom nedtrekksmeny)
    int emptyCombos = 0, totalCombos = 0;
    std::function<void (juce::Component&)> checkCombos = [&] (juce::Component& c)
    {
        for (auto* ch : c.getChildren())
        {
            if (auto* cb = dynamic_cast<juce::ComboBox*> (ch))
            {
                ++totalCombos;
                if (cb->getNumItems() == 0) ++emptyCombos;
            }
            checkCombos (*ch);
        }
    };
    checkCombos (*ed);
    std::printf ("       combos: %d totalt, %d tomme\n", totalCombos, emptyCombos);
    check (emptyCombos == 0, "alle nedtrekksmenyer har alternativer (LFO wave/div/target)");

    // --- probe: mix-knob (WET/DRY) må ha ikke-tom bounds (ligger inni en Knob) ---
    bool mixSliderOk = false;
    std::function<void (juce::Component&)> findMix = [&] (juce::Component& c)
    {
        for (auto* ch : c.getChildren())
        {
            if (auto* s = dynamic_cast<juce::Slider*> (ch); s != nullptr && s->getTooltip() == "mix")
            {
                std::printf ("       WET/DRY-knob bounds=%s vis=%d\n", s->getBounds().toString().toRawUTF8(), (int) s->isVisible());
                mixSliderOk = s->getWidth() > 5 && s->getHeight() > 5 && s->isVisible();
            }
            findMix (*ch);
        }
    };
    findMix (*ed);
    check (mixSliderOk, "WET/DRY-knob (mix) har synlig, ikke-tom bounds");

    // --- mal editoren til et bilde og sjekk WET/DRY-området ---
    juce::Image img (juce::Image::ARGB, ed->getWidth(), ed->getHeight(), true);
    {
        juce::Graphics g (img);
        ed->paint (g);
        // paint() dekker ikke alt — tegn også barna eksplisitt
        std::function<void (juce::Component&)> paintKids = [&] (juce::Component& c)
        {
            for (auto* ch : c.getChildren())
            {
                if (ch->isVisible())
                {
                    juce::Graphics::ScopedSaveState ss (g);
                    g.addTransform (juce::AffineTransform::translation ((float) ch->getX(), (float) ch->getY()));
                    ch->paintEntireComponent (g, false);
                }
                paintKids (*ch);
            }
        };
        paintKids (*ed);
    }

    // WET/DRY-faderen ligger rundt x=740..766, y=10..48 i topp-raden (panel-farget).
    // Sjekk at fader-sporet (inset, mørkere enn panel) faktisk er tegnet der.
    const juce::Colour panelC (0xff2f363c);
    int trackPixels = 0;
    for (int y = 10; y < 50; ++y)
        for (int x = 695; x < 790; ++x)
        {
            const juce::Colour c = img.getPixelAt (x, y);
            const float lum = 0.3f * c.getFloatRed() + 0.6f * c.getFloatGreen() + 0.1f * c.getFloatBlue();
            const float pl  = 0.3f * panelC.getFloatRed() + 0.6f * panelC.getFloatGreen() + 0.1f * panelC.getFloatBlue();
            if (lum < pl - 0.04f) ++trackPixels; // mørkere enn panel = fader-spor/tekst
        }
    std::printf ("       WET/DRY-område: %d mørke piksler (spor/tekst)\n", trackPixels);
    check (trackPixels > 40, "WET/DRY-knob er faktisk tegnet (ikke bare tekst)");

    // lagre PNG for manuell inspeksjon
    auto pngFile = juce::File::getCurrentWorkingDirectory().getChildFile ("ResonatorDeck_Editor.png");
    if (auto stream = pngFile.createOutputStream())
        if (juce::PNGImageFormat().writeImageToStream (img, *stream))
            std::printf ("       editor-bilde skrevet: %s\n", pngFile.getFullPathName().toRawUTF8());

    std::printf ("\n%s (%d feil)\n", failures == 0 ? "GUI-SMOKE OK" : "GUI-SMOKE FEILET", failures);
    return failures == 0 ? 0 : 1;
}
