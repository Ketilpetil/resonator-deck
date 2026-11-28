//==============================================================================
// resonator_tests — headless tester for tr::ResonatorEngine (ingen GUI):
//   1. Enhetstester: pitchforhold (varispeed), stabilitet ved høy feedback,
//      klikkfrihet ved hodemøte (kryssfade), NaN-sjekk, preset-last.
//   2. CPU-benchmark: 8 aktive decker ved 96 kHz, 10 s audio, blokk 512.
//   3. Hørbar test: rendrer ResonatorDeck_AudibleTest.wav — impuls + A-moll
//      arpeggio gjennom alle 8 factory-presetter (5 s hver, 0.5 s pause mellom).
//
// Kjør: ./resonator_tests   (skriver WAV ved siden av binæren / i build-mappen)
//==============================================================================
#include "../Source/core/ResonatorDeck.h"
#include "../Source/core/Presets.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>

using namespace tr;

static int failures = 0;
static void check (bool ok, const juce::String& what)
{
    std::printf ("[%s] %s\n", ok ? "OK  " : "FAIL", what.toRawUTF8());
    if (! ok) ++failures;
}

// Render `seconds` av input-funksjonen gjennom engine med gitte parametre.
static void render (ResonatorEngine& eng, double sr, double seconds,
                    const DeckParams* targets, const GlobalParams& g,
                    juce::AudioBuffer<float>& out,
                    std::function<float (double t)> input)
{
    const int total = (int) (seconds * sr);
    out.setSize (2, total);
    out.clear();
    juce::AudioBuffer<float> in (2, 512);
    int pos = 0;
    while (pos < total)
    {
        const int n = juce::jmin (512, total - pos);
        in.setSize (2, n, false, false, true);
        for (int i = 0; i < n; ++i)
        {
            const float s = input ((pos + i) / sr);
            in.setSample (0, i, s);
            in.setSample (1, i, s);
        }
        juce::AudioBuffer<float> block (2, n);
        block.makeCopyOf (in, true);
        eng.processBlock (in, block, targets, g);
        out.copyFrom (0, pos, block, 0, 0, n);
        out.copyFrom (1, pos, block, 1, 0, n);
        pos += n;
    }
}

static double countZeroCrossings (const juce::AudioBuffer<float>& b, int ch, int start, int len)
{
    int zc = 0;
    float prev = b.getSample (ch, start);
    for (int i = start + 1; i < start + len; ++i)
    {
        const float s = b.getSample (ch, i);
        if ((prev < 0.0f && s >= 0.0f) || (prev >= 0.0f && s < 0.0f))
            ++zc;
        prev = s;
    }
    return zc;
}

static float maxAbs (const juce::AudioBuffer<float>& b, int start, int len)
{
    float m = 0.0f;
    for (int c = 0; c < b.getNumChannels(); ++c)
        for (int i = start; i < start + len; ++i)
            m = juce::jmax (m, std::fabs (b.getSample (c, i)));
    return m;
}

static bool hasNaN (const juce::AudioBuffer<float>& b)
{
    for (int c = 0; c < b.getNumChannels(); ++c)
        for (int i = 0; i < b.getNumSamples(); ++i)
            if (! std::isfinite (b.getSample (c, i)))
                return true;
    return false;
}

//==============================================================================
int main()
{
    juce::AudioBuffer<float> buf;

    // --- 1a. Pitchforhold: 220 Hz sinus inn, ratio 2 -> ~440 Hz ut -----------
    {
        ResonatorEngine eng;
        eng.prepare (48000.0, 512);
        DeckParams t[ResonatorEngine::kMaxDecks] {};
        t[0].on = 1.0f; t[0].ratio = 2.0f; t[0].loopSec = 0.5f; t[0].fb = 0.0f;
        t[0].outGain = 1.0f; t[0].bpOff = 0.0f; // bypass båndpass for ren pitch-måling
        t[0].age = 0.0f; t[0].wow = 0.0f;        // ingen hiss/flutter i målingen
        GlobalParams g; g.mix = 1.0f; g.activeDecks = 1;
        render (eng, 48000.0, 3.0, t, g, buf, [] (double tt) { return (float) std::sin (2.0 * M_PI * 220.0 * tt) * 0.5f; });
        // loop = 0.5 s -> ved ratio 2 sveiper lesehodet hele loopen hver 0.5 s.
        // analyser andre sveip (etter at loopen er fylt): samples 26000..47000
        const double zcOut = countZeroCrossings (buf, 0, 26000, 21000) / (21000.0 / 48000.0) / 2.0;
        std::printf ("       pitch: in 220 Hz, ut målt ~%.1f Hz\n", zcOut);
        check (std::fabs (zcOut - 440.0) < 40.0, "varispeed ratio 2 gir ~2x frekvens (440 Hz)");
        check (! hasNaN (buf), "ingen NaN ved ratio 2");
    }

    // --- 1b. Stabilitet ved høy feedback (0.97) + impuls ---------------------
    {
        ResonatorEngine eng;
        eng.prepare (48000.0, 512);
        DeckParams t[ResonatorEngine::kMaxDecks] {};
        t[0].on = 1.0f; t[0].ratio = 1.0f; t[0].loopSec = 0.1f; t[0].fb = 0.97f;
        t[0].outGain = 1.0f; t[0].dampHz = 12000.0f;
        GlobalParams g; g.mix = 1.0f; g.activeDecks = 1; g.masterDampHz = 18000.0f;
        render (eng, 48000.0, 5.0, t, g, buf, [] (double tt) { return tt < 0.01 ? 0.9f : 0.0f; });
        const float m = maxAbs (buf, 48000, 192000);
        std::printf ("       max |ut| ved fb=0.97: %.3f\n", m);
        check (! hasNaN (buf), "ingen NaN ved fb=0.97");
        check (m < 2.0f, "myk begrensning holder signalet bounded ved fb=0.97");
    }

    // --- 1c. Klikkfrihet ved hodemøte: ratio 4, kort loop, mål største sample-til-sample-hopp
    {
        ResonatorEngine eng;
        eng.prepare (96000.0, 512);
        DeckParams t[ResonatorEngine::kMaxDecks] {};
        for (int i = 0; i < 8; ++i)
        {
            t[i].on = 1.0f; t[i].ratio = 4.0f; t[i].loopSec = 0.05f; t[i].fb = 0.8f;
            t[i].outGain = 0.7f; t[i].dampHz = 8000.0f;
        }
        GlobalParams g; g.mix = 1.0f; g.activeDecks = 8;
        render (eng, 96000.0, 2.0, t, g, buf, [] (double tt) { return (float) std::sin (2.0 * M_PI * 330.0 * tt) * 0.4f; });
        float maxJump = 0.0f; int maxAt = 0;
        for (int c = 0; c < 2; ++c)
            for (int i = 1; i < buf.getNumSamples(); ++i)
            {
                const float j = std::fabs (buf.getSample (c, i) - buf.getSample (c, i - 1));
                if (j > maxJump) { maxJump = j; maxAt = i; }
            }
        std::printf ("       max sample-til-sample-hopp ved ratio 4x8 decks: %.3f (ved sample %d)\n", maxJump, maxAt);
        check (maxJump < 0.9f, "kryssfadesone gir klikkfri hodemøte (max hopp < 0.9)");
        check (! hasNaN (buf), "ingen NaN ved 8 decker ratio 4");
    }

    // --- 1d. Presetter laster og er konsistente --------------------------------
    {
        check ((int) kFactoryPresets.size() == 20, "20 factory-presetter definert (18 + 2 fasevendings-presets)");
        bool allNamed = true;
        for (const auto& p : kFactoryPresets)
            allNamed = allNamed && p.name.isNotEmpty() && p.numActive >= 1 && p.numActive <= 8;
        check (allNamed, "alle presetter har navn og gyldig antall aktive decks");
        // Górecki: looplengder 1..4 s
        const auto& gcanon = kFactoryPresets[7]; // Górecki
        check (std::fabs (gcanon.decks[0].loopSec - 1.0f) < 1e-3 && std::fabs (gcanon.decks[3].loopSec - 4.0f) < 1e-3,
               "G\u00F3recki Canon har looplengder 1..4 s");
        {
            const auto nm = kFactoryPresets[7].name.toStdString();
            std::printf ("       preset[7] name bytes:");
            for (unsigned char c : nm) std::printf (" %02x", c);
            std::printf ("\n");
            check (kFactoryPresets[7].name == juce::String::fromUTF8 ("G" "\xC3\xB3" "recki Canon"), "Gorecki-navn med riktig o-acute (UTF-8)");
        }
        // fasevendings-presets: Anti-Phase Wash (idx 18) og Comb Garden (idx 19) har pol=-1
        check (kFactoryPresets[18].decks[1].pol == -1.0f && kFactoryPresets[18].decks[3].pol == -1.0f
            && kFactoryPresets[18].decks[0].pol == 1.0f,
               "Anti-Phase Wash: deck 2 og 4 fasevendt (pol=-1), 1 og 3 ikke");
        check (kFactoryPresets[19].decks[1].pol == -1.0f && kFactoryPresets[19].decks[3].pol == -1.0f,
               "Comb Garden: annethvert deck fasevendt");
    }

    // --- 1e. Spektral sjekk: preset skal gi hørbar energi over 100 Hz ----------
    {
        const double sr = 48000.0;
        ResonatorEngine eng;
        eng.prepare (sr, 512);
        const auto& preset = kFactoryPresets[0]; // Harmonic Bloom
        DeckParams t[ResonatorEngine::kMaxDecks];
        for (int i = 0; i < ResonatorEngine::kMaxDecks; ++i)
            t[i] = preset.decks[(size_t) i];
        GlobalParams g; g.mix = 1.0f; g.activeDecks = preset.numActive; g.bpm = 120.0;
        render (eng, sr, 3.0, t, g, buf, [] (double tt) { return (float) std::sin (2.0 * M_PI * 220.0 * tt) * 0.5f; });
        // enkel 1-pols høypass ved 100 Hz, mål energiforhold over/under
        double eTot = 0.0, eHi = 0.0;
        float lp = 0.0f;
        const float a = (float) std::exp (-2.0 * M_PI * 100.0 / sr);
        for (int i = 48000; i < buf.getNumSamples(); ++i) // hopp over oppstart
        {
            const float x = buf.getSample (0, i);
            lp = a * lp + (1.0f - a) * x;
            const float hp = x - lp;
            eTot += (double) x * x;
            eHi += (double) hp * hp;
        }
        const double frac = eTot > 0.0 ? eHi / eTot : 0.0;
        std::printf ("       spektrum: %.0f %% av energien over 100 Hz (Harmonic Bloom, 220 Hz inn)\n", frac * 100.0);
        check (frac > 0.5, "preset gir mest hørbar energi over 100 Hz (ikke bare sub/sprake)");
        check (! hasNaN (buf), "ingen NaN i spektral test");
    }

    // --- 1f. "Bølger": uten wow skal amplituden være flat; wow modulerer PITCH ---
    // (LFO er fjernet fra pluginen — wow/flutter er eneste interne modulator,
    //  og den skal gi målbar pitch-variasjon, ikke amplitudesølger)
    {
        auto renderAndMeasure = [&] (float wow, double& ampMod, double& pitchMod)
        {
            const double sr = 48000.0;
            ResonatorEngine eng;
            eng.prepare (sr, 512);
            DeckParams t[ResonatorEngine::kMaxDecks] {};
            t[0].on = 1.0f; t[0].ratio = 1.0f; t[0].loopSec = 0.5f; t[0].fb = 0.6f;
            t[0].outGain = 0.8f; t[0].bpOff = 0.0f; t[0].age = 0.0f;
            t[0].wow = wow;
            GlobalParams g; g.mix = 1.0f; g.activeDecks = 1;
            render (eng, sr, 4.0, t, g, buf, [] (double tt) { return (float) std::sin (2.0 * M_PI * 220.0 * tt) * 0.5f; });
            // RMS per 100 ms-vindu etter 2 s — mål (max-min)/mean
            double mn = 1e9, mx = 0.0, sum = 0.0; int cnt = 0;
            double zmn = 1e9, zmx = 0.0, zsum = 0.0;
            for (int w = 20; w < 40; ++w)
            {
                double e = 0.0; int zc = 0; float prev = buf.getSample (0, w * 4800);
                for (int i = w * 4800; i < (w + 1) * 4800; ++i)
                {
                    const float x = buf.getSample (0, i);
                    e += (double) x * x;
                    if ((prev < 0.0f && x >= 0.0f) || (prev >= 0.0f && x < 0.0f)) ++zc;
                    prev = x;
                }
                const double rms = std::sqrt (e / 4800.0);
                mn = juce::jmin (mn, rms); mx = juce::jmax (mx, rms); sum += rms; ++cnt;
                const double zr = zc / 0.1; // nullkryssninger per sekund
                zmn = juce::jmin (zmn, zr); zmx = juce::jmax (zmx, zr); zsum += zr;
            }
            const double mean = sum / cnt, zmean = zsum / cnt;
            ampMod = mean > 0.0 ? (mx - mn) / mean : 0.0;
            pitchMod = zmean > 0.0 ? (zmx - zmn) / zmean : 0.0;
        };
        double aFlat = 0, pFlat = 0, aWow = 0, pWow = 0;
        renderAndMeasure (0.0f, aFlat, pFlat);
        renderAndMeasure (1.0f, aWow, pWow);
        std::printf ("       flat: ampMod=%.3f pitchMod=%.3f | wow=1: ampMod=%.3f pitchMod=%.3f\n",
                     aFlat, pFlat, aWow, pWow);
        check (aFlat < 0.25, "uten wow er amplituden flat (ingen bølger)");
        check (pWow > pFlat + 0.005, "wow gir målbar pitch-modulasjon (varispeed-wobble)");
        check (aWow < 0.25, "wow gir ikke amplitudesølger (bølgene kom fra servo/LFO, nå fikset)");
    }

    // --- 1g. Pitch-drag stress: sveip ratio 0.25->4->0.25 mens vi prosesserer ---
    // (reproduserer "kræsj ved pitch-drag": servo-feilen ved dMod nær L/2 ga
    //  et hopp på hundrevis av samples når ratio passerte ~1x)
    {
        const double sr = 96000.0;
        ResonatorEngine eng;
        eng.prepare (sr, 512);
        DeckParams t[ResonatorEngine::kMaxDecks] {};
        for (int i = 0; i < 8; ++i)
        {
            t[i].on = 1.0f; t[i].ratio = 1.0f; t[i].loopSec = 0.05f + 1.0f * i;
            t[i].fb = 0.85f; t[i].outGain = 0.7f; t[i].dampHz = 6000.0f;
        }
        GlobalParams g; g.mix = 1.0f; g.activeDecks = 8;
        juce::AudioBuffer<float> in (2, 512), out (2, 512);
        float maxJump = 0.0f; float maxOut = 0.0f; bool nan = false;
        for (int step = 0; step <= 240; ++step)
        {
            float ratio = 0.25f + (4.0f - 0.25f) * (step <= 120 ? step / 120.0f : (240 - step) / 120.0f);
            for (int i = 0; i < 8; ++i) t[i].ratio = ratio;
            for (int b = 0; b < 6; ++b)
            {
                for (int i = 0; i < 512; ++i)
                {
                    const float s = (float) std::sin (2.0 * M_PI * 220.0 * (step * 6 * 512 + b * 512 + i) / sr) * 0.5f;
                    in.setSample (0, i, s); in.setSample (1, i, s);
                }
                eng.processBlock (in, out, t, g);
                for (int i = 0; i < 512; ++i)
                {
                    for (int c = 0; c < 2; ++c)
                    {
                        const float v = out.getSample (c, i);
                        if (! std::isfinite (v)) nan = true;
                        maxOut = juce::jmax (maxOut, std::fabs (v));
                        if (i > 0)
                            maxJump = juce::jmax (maxJump, std::fabs (v - out.getSample (c, i - 1)));
                    }
                }
            }
        }
        std::printf ("       pitch-sveip 0.25->4->0.25 @8 decks: max hopp=%.3f  max|ut|=%.3f  nan=%d\n",
                     maxJump, maxOut, (int) nan);
        check (! nan, "ingen NaN under pitch-sveip");
        check (maxOut < 2.0f, "utgang bounded under pitch-sveip (ingen kræsj-spike)");
        check (maxJump < 0.9f, "ingen sample-til-sample-kræsj under pitch-sveip (servo err-wrap OK)");
    }

    // --- 1h. Loop-sync divisjoner (noteverdier i slag) -------------------------
    {
        check (std::fabs (loopDivBeats (LoopDiv::Q) - 1.0) < 1e-9
            && std::fabs (loopDivBeats (LoopDiv::W) - 8.0) < 1e-9
            && std::fabs (loopDivBeats (LoopDiv::Qdot) - 1.5) < 1e-9
            && std::fabs (loopDivBeats (LoopDiv::Qtri) - 2.0 / 3.0) < 1e-9
            && std::fabs (loopDivBeats (LoopDiv::T) - 0.125) < 1e-9,
               "loopDivBeats: 1/4=1, 2/1=8, 1/4.=1.5, 1/4t=2/3, 1/32=0.125 slag");
        // ved 120 BPM: 1/4 -> 0.5 s, 1/1 -> 2 s, 2/1 -> 4 s (Górecki-rekken)
        check (std::fabs (loopDivBeats (LoopDiv::Q) * 60.0 / 120.0 - 0.5) < 1e-9
            && std::fabs (loopDivBeats (LoopDiv::W) * 60.0 / 120.0 - 4.0) < 1e-9,
               "ved 120 BPM: 1/4=0.5 s og 2/1=4 s looplengde");
        const auto& gcanon = kFactoryPresets[7];
        check (gcanon.decks[0].loopSync && gcanon.decks[3].loopSync
            && gcanon.decks[0].loopDiv == (int) LoopDiv::Q && gcanon.decks[3].loopDiv == (int) LoopDiv::W,
               "Górecki Canon bruker tempsynkroniserte looper (1/2, 1/1, 1/1., 2/1)");
    }

    // --- 1i. Pitch-snap til halvtoner (SNAP-knapp i GUI) ------------------------
    {
        check (std::fabs (snapRatioToSemitone (1.0f) - 1.0f) < 1e-6f
            && std::fabs (snapRatioToSemitone (2.0f) - 2.0f) < 1e-6f
            && std::fabs (snapRatioToSemitone (0.5f) - 0.5f) < 1e-6f
            && std::fabs (snapRatioToSemitone (0.25f) - 0.25f) < 1e-6f
            && std::fabs (snapRatioToSemitone (4.0f) - 4.0f) < 1e-6f,
               "snap: eksakte oktaver/halvtoner ved 1, 2, 0.5, 0.25, 4");
        check (std::fabs (snapRatioToSemitone (1.059463f) - 1.059463f) < 1e-4f,
               "snap: halvtone 2^(1/12) blir liggende");
        const float s13 = snapRatioToSemitone (1.3f); // nærmeste: 2^(5/12)=1.33484
        check (std::fabs (s13 - std::pow (2.0f, 5.0f / 12.0f)) < 1e-4f,
               "snap: 1.3x -> nærmeste halvtone 2^(5/12) (~1.335)");
        check (std::fabs (snapRatioToSemitone (4.5f) - 4.0f) < 1e-4f
            && std::fabs (snapRatioToSemitone (0.24f) - 0.25f) < 1e-4f,
               "snap: clampes til [0.25, 4] (ikke utenfor range)");
    }

    // --- 1j. Fasevending (pol=-1) skal gi eksakt invertert signal --------------
    {
        const double sr = 48000.0;
        auto renderPol = [&] (float pol) -> juce::AudioBuffer<float>
        {
            ResonatorEngine eng;
            eng.prepare (sr, 512);
            DeckParams t[ResonatorEngine::kMaxDecks] {};
            t[0].on = 1.0f; t[0].ratio = 1.5f; t[0].loopSec = 0.3f; t[0].fb = 0.6f;
            t[0].outGain = 0.9f; t[0].bpOff = 0.0f; t[0].age = 0.0f; t[0].wow = 0.0f;
            t[0].pol = pol;
            GlobalParams g; g.mix = 1.0f; g.activeDecks = 1;
            juce::AudioBuffer<float> o;
            render (eng, sr, 2.0, t, g, o, [] (double tt) { return (float) std::sin (2.0 * M_PI * 330.0 * tt) * 0.5f; });
            return o;
        };
        auto a = renderPol (1.0f);
        auto b = renderPol (-1.0f);
        double maxSum = 0.0;
        for (int i = 48000; i < a.getNumSamples(); ++i) // etter oppvarming
            maxSum = juce::jmax (maxSum, (double) std::fabs (a.getSample (0, i) + b.getSample (0, i)));
        std::printf ("       fasevending: max |normal + invertert| = %.2e\n", maxSum);
        check (maxSum < 1e-4, "pol=-1 gir eksakt fasevendt utgang (a + (-a) ≈ 0)");
    }

    // --- 1k. Ingen egenlyd i stillhet: null input + høy age/fb -> nesten stille --
    {
        const double sr = 48000.0;
        ResonatorEngine eng;
        eng.prepare (sr, 512);
        DeckParams t[ResonatorEngine::kMaxDecks] {};
        t[0].on = 1.0f; t[0].ratio = 1.0f; t[0].loopSec = 2.0f; t[0].fb = 0.85f; // "versting": høy fb
        t[0].outGain = 1.0f; t[0].age = 0.8f; t[0].wow = 0.1f; t[0].dampHz = 3000.0f;
        GlobalParams g; g.mix = 1.0f; g.activeDecks = 1;
        render (eng, sr, 4.0, t, g, buf, [] (double) { return 0.0f; }); // helt stille input
        double e = 0.0;
        for (int i = 3 * 48000; i < 4 * 48000; ++i) // siste sekundet
            e += (double) buf.getSample (0, i) * buf.getSample (0, i);
        const double rms = std::sqrt (e / 48000.0);
        std::printf ("       stillhet: RMS siste sekund med null input, age=0.8 fb=0.85: %.6f (%.1f dB)\n",
                     rms, rms > 0 ? 20.0 * std::log10 (rms) : -200.0);
        check (rms < 0.002, "ingen hørbar egenlyd uten input (hiss gated, loop ikke selv-sådd)");
        check (! hasNaN (buf), "ingen NaN i stillhetstest");
    }

    // --- 1l. Tail skal dø ut: Harmonic Bloom, 0.5 s input -> stillhet -----------
    // (regresjon: tanh uten normalisering ga sløyfegain > 1 -> evig ringing)
    {
        const double sr = 48000.0;
        ResonatorEngine eng;
        eng.prepare (sr, 512);
        const auto& preset = kFactoryPresets[0]; // Harmonic Bloom
        DeckParams t[ResonatorEngine::kMaxDecks];
        for (int i = 0; i < ResonatorEngine::kMaxDecks; ++i)
            t[i] = preset.decks[(size_t) i];
        GlobalParams g; g.mix = 1.0f; g.activeDecks = preset.numActive; g.bpm = 120.0;
        render (eng, sr, 6.0, t, g, buf, [] (double tt) { return tt < 0.5 ? (float) std::sin (2.0 * M_PI * 220.0 * tt) * 0.5f : 0.0f; });
        double e = 0.0;
        for (int i = 5 * 48000; i < 6 * 48000; ++i) // siste sekundet, lenge etter input
            e += (double) buf.getSample (0, i) * buf.getSample (0, i);
        const double rms = std::sqrt (e / 48000.0);
        const double db = rms > 1e-9 ? 20.0 * std::log10 (rms) : -200.0;
        std::printf ("       tail: RMS i sekund 5-6 etter input-stopp (Harmonic Bloom): %.1f dB\n", db);
        check (db < -50.0, "tail dør ut etter input stopper (ikke selv-svingning)");
        check (! hasNaN (buf), "ingen NaN i tail-test");
    }

    // --- 2. CPU-benchmark: 8 decker @ 96 kHz ----------------------------------
    {
        const double sr = 96000.0;
        ResonatorEngine eng;
        eng.prepare (sr, 512);
        DeckParams t[ResonatorEngine::kMaxDecks];
        for (int i = 0; i < 8; ++i)
        {
            t[i].on = 1.0f;
            t[i].ratio = 1.0f + 0.3f * i;      // 1.0 .. 3.1
            t[i].loopSec = 0.05f + 1.0f * i;    // spredte looplengder
            t[i].fb = 0.6f + 0.04f * i;
            t[i].wow = 0.3f;
            t[i].age = 0.5f;
        }
        GlobalParams g; g.mix = 1.0f; g.activeDecks = 8; g.bpm = 120.0;

        juce::AudioBuffer<float> in (2, 512), out (2, 512);
        // warmup
        for (int k = 0; k < 20; ++k)
        {
            for (int i = 0; i < 512; ++i) { in.setSample (0, i, 0.3f); in.setSample (1, i, 0.3f); }
            eng.processBlock (in, out, t, g);
        }
        const int blocks = (int) (10.0 * sr / 512); // 10 s
        const auto t0 = std::chrono::high_resolution_clock::now();
        for (int k = 0; k < blocks; ++k)
        {
            for (int i = 0; i < 512; ++i)
            {
                const float s = (float) std::sin (2.0 * M_PI * 220.0 * (k * 512 + i) / sr) * 0.4f;
                in.setSample (0, i, s); in.setSample (1, i, s);
            }
            eng.processBlock (in, out, t, g);
        }
        const auto t1 = std::chrono::high_resolution_clock::now();
        const double ms = std::chrono::duration<double, std::milli> (t1 - t0).count();
        const double audioSec = 10.0;
        const double cpuPct = ms / 1000.0 / audioSec * 100.0;
        std::printf ("       CPU-bench: 8 decker @ 96 kHz, 10 s audio på %.1f ms -> %.2f %% av realtime\n", ms, cpuPct);
        check (cpuPct < 50.0, "CPU < 50 % ved 8 decker @ 96 kHz");
        check (! hasNaN (out), "ingen NaN etter bench");
    }

    // --- 3. Hørbar test: rendrer WAV med alle 8 presetter ---------------------
    {
        const double sr = 48000.0;
        ResonatorEngine eng;
        eng.prepare (sr, 512);

        const double segSec = 5.0, gapSec = 0.5;
        const int total = (int) ((segSec + gapSec) * sr * kFactoryPresets.size());
        juce::AudioBuffer<float> out (2, total);
        out.clear();

        // input: impuls + A-moll arpeggio (A3 C4 E4 A4) som myke sinustoner
        auto input = [&] (double tt) -> float
        {
            static const double freqs[4] = { 220.0, 261.63, 329.63, 440.0 };
            if (tt < 0.02) return 0.9f; // impuls ved start av hver preset-segment
            const double local = std::fmod (tt, segSec);
            const int note = (int) (local / 0.5) % 4;
            const double ph = local * freqs[note];
            return (float) (std::sin (2.0 * M_PI * ph) * 0.35 * std::exp (-local * 0.4));
        };

        int pos = 0;
        for (size_t pi = 0; pi < kFactoryPresets.size(); ++pi)
        {
            const auto& preset = kFactoryPresets[pi];
            DeckParams t[ResonatorEngine::kMaxDecks];
            for (int i = 0; i < ResonatorEngine::kMaxDecks; ++i)
                t[i] = preset.decks[(size_t) i];
            GlobalParams g; g.mix = 1.0f; g.activeDecks = preset.numActive; g.bpm = 100.0;

            const int segN = (int) (segSec * sr);
            juce::AudioBuffer<float> seg (2, segN);
            int p2 = 0;
            while (p2 < segN)
            {
                const int n = juce::jmin (512, segN - p2);
                juce::AudioBuffer<float> in (2, n), block (2, n);
                for (int i = 0; i < n; ++i)
                {
                    const float s = input ((p2 + i) / sr);
                    in.setSample (0, i, s); in.setSample (1, i, s);
                }
                eng.processBlock (in, block, t, g);
                seg.copyFrom (0, p2, block, 0, 0, n);
                seg.copyFrom (1, p2, block, 1, 0, n);
                p2 += n;
            }
            out.copyFrom (0, pos, seg, 0, 0, segN);
            out.copyFrom (1, pos, seg, 1, 0, segN);
            std::printf ("       rendret preset %zu/%zu: %s\n", pi + 1, kFactoryPresets.size(), preset.name.toRawUTF8());
            pos += (int) ((segSec + gapSec) * sr);
            eng.reset();
        }

        // skriv 16-bit WAV
        juce::WavAudioFormat wav;
        auto file = juce::File::getCurrentWorkingDirectory().getChildFile ("ResonatorDeck_AudibleTest.wav");
        auto opts = juce::AudioFormatWriterOptions()
                        .withSampleRate (sr)
                        .withChannelLayout (juce::AudioChannelSet::stereo())
                        .withBitsPerSample (16);
        std::unique_ptr<juce::OutputStream> stream = file.createOutputStream();
        if (auto writer = wav.createWriterFor (stream, opts))
        {
            writer->writeFromAudioSampleBuffer (out, 0, out.getNumSamples());
            std::printf ("       hørbar test skrevet: %s (%d samples @ %.0f Hz)\n",
                         file.getFullPathName().toRawUTF8(), out.getNumSamples(), sr);
            check (file.existsAsFile() && file.getSize() > 10000, "audibel test-WAV skrevet");
        }
        else
        {
            check (false, "kunne ikke skrive WAV");
        }
        check (! hasNaN (out), "ingen NaN i hørbar test");
    }

    std::printf ("\n%s (%d feil)\n", failures == 0 ? "ALLE TESTER OK" : "TESTER FEILET", failures);
    return failures == 0 ? 0 : 1;
}
