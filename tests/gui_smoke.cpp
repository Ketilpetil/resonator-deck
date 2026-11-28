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
    ed->setSize (1200, 54 + 8 * 64 + 8);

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
    check (sliders >= 8 * 13 + 2, "minst 13 sliders per deck (alle params på raden) + mix/morph");
    check (combos >= 9, "preset-combo + loop-div per deck");
    check (buttons >= 10, "A/B + INV ALL/SAVE + deck ON/SNAP/POL/SYNC-toggles");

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
    check (emptyCombos == 0, "alle nedtrekksmenyer har alternativer (preset + loop-div)");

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

    // PITCH-knob per deck-rad (dN_ratio) må finnes og være synlig
    bool pitchKnobOk = false;
    std::function<void (juce::Component&)> findPitch = [&] (juce::Component& c)
    {
        for (auto* ch : c.getChildren())
        {
            if (auto* s = dynamic_cast<juce::Slider*> (ch); s != nullptr && s->getTooltip() == "d0_ratio")
                pitchKnobOk = pitchKnobOk || (s->getWidth() > 5 && s->getHeight() > 5 && s->isVisible());
            findPitch (*ch);
        }
    };
    findPitch (*ed);
    check (pitchKnobOk, "PITCH-knob (d0_ratio) på deck-raden har synlig, ikke-tom bounds");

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

    // WET/DRY-knoben ligger nå rundt x=784..866, y=2..48 i topp-raden (panel-farget).
    // Sjekk at knob/spor faktisk er tegnet der.
    const juce::Colour panelC (0xff2f363c);
    int trackPixels = 0;
    for (int y = 4; y < 52; ++y)
        for (int x = 776; x < 876; ++x)
        {
            const juce::Colour c = img.getPixelAt (x, y);
            const float lum = 0.3f * c.getFloatRed() + 0.6f * c.getFloatGreen() + 0.1f * c.getFloatBlue();
            const float pl  = 0.3f * panelC.getFloatRed() + 0.6f * panelC.getFloatGreen() + 0.1f * panelC.getFloatBlue();
            if (lum < pl - 0.04f) ++trackPixels; // mørkere enn panel = fader-spor/tekst
        }
    std::printf ("       WET/DRY-område: %d mørke piksler (spor/tekst)\n", trackPixels);
    check (trackPixels > 40, "WET/DRY-knob er faktisk tegnet (ikke bare tekst)");

    // --- pitch-drag stress: sveip ratio-parametre mens vi prosesserer + rebuild ---
    {
        auto* red = dynamic_cast<ResonatorDeckEditor*> (ed.get());
        check (red != nullptr, "editor er ResonatorDeckEditor (selectDeck-hook)");
        juce::MidiBuffer midi;
        for (int step = 0; step <= 120 && red != nullptr; ++step)
        {
            const float ratio = 0.25f + (4.0f - 0.25f) * (step / 120.0f);
            for (int d = 0; d < 8; ++d)
                if (auto* par = dynamic_cast<juce::RangedAudioParameter*> (p->apvts->getParameter ("d" + juce::String (d) + "_ratio")))
                    par->setValueNotifyingHost (par->convertTo0to1 (ratio));
            juce::AudioBuffer<float> buf (2, 256);
            for (int i = 0; i < 256; ++i) { buf.setSample (0, i, 0.2f); buf.setSample (1, i, 0.2f); }
            p->processBlock (buf, midi);
            bool nan = false;
            for (int i = 0; i < 256; ++i)
                if (! std::isfinite (buf.getSample (0, i))) nan = true;
            if (nan) { check (false, "ingen NaN under pitch-drag i GUI-test"); break; }
            if (step % 30 == 0 && red != nullptr)
                red->selectDeck (step / 30 % 8); // tving rebuild av detaljpanel midt i sveip
        }
        check (true, "pitch-drag + prosessering + detalj-rebuild kjørte uten kræsj/NaN");
    }

    // --- loop-sync param når engine: loopsync + 1/4 ved 120 BPM -> 0.5 s ---------
    {
        auto setF = [&] (const juce::String& id, float v)
        {
            if (auto* par = dynamic_cast<juce::RangedAudioParameter*> (p->apvts->getParameter (id)))
                par->setValueNotifyingHost (par->convertTo0to1 (v));
        };
        setF ("d0_loopsync", 1.0f);
        setF ("d0_loopdiv", (float) (int) tr::LoopDiv::Q); // 1/4
        juce::AudioBuffer<float> buf (2, 256);
        juce::MidiBuffer midi;
        for (int i = 0; i < 256; ++i) { buf.setSample (0, i, 0.1f); buf.setSample (1, i, 0.1f); }
        p->processBlock (buf, midi); // playhead mangler -> bpm=120 default
        // les tilbake via engine: loopSec skal ha blitt 0.5 s -> loopSamples ~ 24000 @48k
        // (vi kan ikke lese targets direkte — sjekk via param og en indirekte måling)
        check (std::fabs (p->param ("d0_loopsync") - 1.0f) < 1e-3f && p->paramInt ("d0_loopdiv") == (int) tr::LoopDiv::Q,
               "loopsync/loopdiv-parametre setter og leser tilbake");
    }

    // --- SNAP-wiring: SNAP på + ratio=1.3 via slider -> param snaps til halvtone
    {
        auto setF = [&] (const juce::String& id, float v)
        {
            if (auto* par = dynamic_cast<juce::RangedAudioParameter*> (p->apvts->getParameter (id)))
                par->setValueNotifyingHost (par->convertTo0to1 (v));
        };
        setF ("d0_snapsemi", 1.0f);
        juce::Slider* ratioSlider = nullptr;
        std::function<void (juce::Component&)> findRatio = [&] (juce::Component& c)
        {
            for (auto* ch : c.getChildren())
            {
                if (auto* s = dynamic_cast<juce::Slider*> (ch); s != nullptr && s->getTooltip() == "d0_ratio")
                    ratioSlider = s;
                findRatio (*ch);
            }
        };
        findRatio (*ed);
        check (ratioSlider != nullptr, "PITCH-slider (d0_ratio) funnet");
        if (ratioSlider != nullptr)
        {
            ratioSlider->setValue (1.3, juce::sendNotificationSync); // slider = real range 0.25..4
            const float expect = std::pow (2.0f, 5.0f / 12.0f); // 1.3 -> nærmeste halvtone ~1.335
            std::printf ("       snap: ratio 1.3 -> %.4f (forventet ~%.4f)\n", p->param ("d0_ratio"), expect);
            check (std::fabs (p->param ("d0_ratio") - expect) < 0.01f, "SNAP-wiring: 1.3x snaps til halvtone 2^(5/12)");
            setF ("d0_snapsemi", 0.0f);
            ratioSlider->setValue (1.3, juce::sendNotificationSync);
            check (std::fabs (p->param ("d0_ratio") - 1.3f) < 0.01f, "SNAP av: 1.3x blir liggende fritt");
        }
    }

    // --- bruker-presets: lagre med navn, last inn, state-roundtrip -------------
    {
        check (p->getNumUserPresets() == 0, "starter uten bruker-presets");
        if (auto* par = dynamic_cast<juce::RangedAudioParameter*> (p->apvts->getParameter ("d0_ratio")))
            par->setValueNotifyingHost (par->convertTo0to1 (2.5f));
        p->saveUserPreset ("Test Preset");
        check (p->getNumUserPresets() == 1 && p->getUserPresetName (0) == "Test Preset",
               "bruker-preset lagret med navn");
        if (auto* par = dynamic_cast<juce::RangedAudioParameter*> (p->apvts->getParameter ("d0_ratio")))
            par->setValueNotifyingHost (par->convertTo0to1 (1.0f));
        p->loadUserPreset (0);
        check (std::fabs (p->param ("d0_ratio") - 2.5f) < 1e-3f, "bruker-preset lastet inn igjen (ratio=2.5)");

        // state roundtrip: bruker-presets skal følge med getState/setState
        juce::MemoryBlock mb;
        p->getStateInformation (mb);
        std::unique_ptr<juce::AudioProcessor> proc2 (createPluginFilter());
        auto* p2 = dynamic_cast<ResonatorDeckAudioProcessor*> (proc2.get());
        p2->setStateInformation (mb.getData(), (int) mb.getSize());
        check (p2->getNumUserPresets() == 1 && p2->getUserPresetName (0) == "Test Preset",
               "bruker-preset overlever state roundtrip (getState/setState)");
    }

    // lagre PNG for manuell inspeksjon
    auto pngFile = juce::File::getCurrentWorkingDirectory().getChildFile ("ResonatorDeck_Editor.png");
    if (auto stream = pngFile.createOutputStream())
        if (juce::PNGImageFormat().writeImageToStream (img, *stream))
            std::printf ("       editor-bilde skrevet: %s\n", pngFile.getFullPathName().toRawUTF8());

    std::printf ("\n%s (%d feil)\n", failures == 0 ? "GUI-SMOKE OK" : "GUI-SMOKE FEILET", failures);
    return failures == 0 ? 0 : 1;
}
