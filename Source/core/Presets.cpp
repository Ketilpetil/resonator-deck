#include "Presets.h"
#include <algorithm>

namespace tr {

// BP-offset som plasserer båndpasset ved targetHz gitt deckens grunntone
// (ved 1x er hodavstanden L/2, så grunntone = 2*ratio/loopSec Hz).
static float bpFor (float ratio, float loopSec, float targetHz)
{
    const float base = 2.0f * ratio / std::max (0.05f, loopSec);
    return std::clamp (targetHz / base, 0.25f, 64.0f);
}

// LFO-hjelpere for presettene (holder det til 1-2 modulasjonsmål per preset)
static DeckParams withLfo (DeckParams d, int target, float rate, bool sync, int div,
                           float depth, int wave, float phase = -1.0f)
{
    d.lfoTarget = target;
    d.lfoRate = rate;
    d.lfoSync = sync;
    d.lfoDiv = div;
    d.lfoDepth = depth;
    d.lfoWave = wave;
    d.lfoPhase = phase < 0.0f ? (float) ((target * 37 + 11) % 100) / 100.0f : phase; // "tilfeldig" startfase
    return d;
}

const std::array<Preset, 12> kFactoryPresets = { {
    // 1. Harmonic Bloom — harmonisk serie 1..5, bløt demping, moderat gain
    [] {
        Preset p; p.name = "Harmonic Bloom"; p.numActive = 5;
        const float ratios[5] = { 1.0f, 2.0f, 3.0f, 4.0f, 5.0f };
        for (int i = 0; i < 5; ++i)
        {
            auto d = makeDeck (ratios[i], 0.0f, 0.25f, 0.55f, 9000.0f, 4.0f, 0.5f, (i - 2) * 0.4f, 0.25f);
            p.decks[(size_t) i] = i == 0
                ? withLfo (d, (int) LfoTarget::Volume, 0.07f, false, 0, 0.15f, (int) LfoWave::Sine)
                : d;
        }
        return p;
    }(),
    // 2. Bell Plate — klokke/inharmonisk 1, 2.76, 5.40, 8.93, metallisk
    [] {
        Preset p; p.name = "Bell Plate"; p.numActive = 4;
        const float ratios[4] = { 1.0f, 2.76f, 5.40f, 8.93f };
        const float targets[4] = { 1800.0f, 3200.0f, 5000.0f, 7000.0f }; // metalliske partialer
        for (int i = 0; i < 4; ++i)
        {
            auto d = makeDeck (ratios[i], 0.0f, 0.15f, 0.70f, 4000.0f, 12.0f, 0.55f, (i - 1.5f) * 0.5f, 0.45f);
            d.bpOff = bpFor (ratios[i], 0.15f, targets[i]);
            p.decks[(size_t) i] = i == 1
                ? withLfo (d, (int) LfoTarget::Pitch, 0.07f, false, 0, 0.25f, (int) LfoWave::Sine)
                : d;
        }
        return p;
    }(),
    // 3. Piano Drift — stivhetsinharmonisitet 2.001, 3.004, 5.012 + grunntone, svak detune
    [] {
        Preset p; p.name = "Piano Drift"; p.numActive = 4;
        const float ratios[4] = { 1.0f, 2.001f, 3.004f, 5.012f };
        const float cents[4] = { 0.0f, 3.0f, -2.0f, 5.0f };
        for (int i = 0; i < 4; ++i)
            p.decks[(size_t) i] = makeDeck (ratios[i], cents[i], 0.40f, 0.50f, 6000.0f, 6.0f, 0.6f, (i - 1.5f) * 0.45f, 0.35f);
        return p;
    }(),
    // 4. Membrane — tromme/membran 1, 1.59, 2.14, 2.30, tung og lyrisk
    [] {
        Preset p; p.name = "Membrane"; p.numActive = 4;
        const float ratios[4] = { 1.0f, 1.59f, 2.14f, 2.30f };
        for (int i = 0; i < 4; ++i)
            p.decks[(size_t) i] = makeDeck (ratios[i], 0.0f, 0.80f, 0.65f, 2500.0f, 5.0f, 0.7f, (i - 1.5f) * 0.5f, 0.4f);
        return p;
    }(),
    // 5. Vowel — formant: pitchforhold inn i formantregioner, smal båndpass, bred Q-kontroll
    [] {
        Preset p; p.name = "Vowel"; p.numActive = 4;
        const float ratios[4] = { 1.0f, 2.9f, 4.2f, 6.1f };
        const float formants[4] = { 730.0f, 1090.0f, 2440.0f, 3300.0f }; // formantregioner ("ah")
        for (int i = 0; i < 4; ++i)
        {
            auto d = makeDeck (ratios[i], 0.0f, 0.30f, 0.60f, 3000.0f, 1.5f, 0.6f, (i - 1.5f) * 0.5f, 0.3f);
            d.bpOff = bpFor (ratios[i], 0.30f, formants[i]);
            p.decks[(size_t) i] = i == 2
                ? withLfo (d, (int) LfoTarget::Damping, 0.13f, false, 0, 0.35f, (int) LfoWave::Triangle)
                : d;
        }
        return p;
    }(),
    // 6. Golden Drift — gylne snitt ~1.618 og varianter, langsom detune, svevende
    [] {
        Preset p; p.name = "Golden Drift"; p.numActive = 4;
        const float ratios[4] = { 1.0f, 1.618f, 2.618f, 0.618f };
        for (int i = 0; i < 4; ++i)
        {
            auto d = makeDeck (ratios[i], 0.0f, 1.20f, 0.60f, 7000.0f, 5.0f, 0.55f, (i - 1.5f) * 0.5f, 0.3f);
            p.decks[(size_t) i] = withLfo (d, (int) LfoTarget::Pitch, 0.05f, false, 0, 0.4f, (int) LfoWave::Sine, (float) i / 4.0f);
        }
        return p;
    }(),
    // 7. Shimmer Octaves — to decker 1x, én 2x, én 0.5x, langsom volum-LFO, middels feedback
    [] {
        Preset p; p.name = "Shimmer Octaves"; p.numActive = 4;
        const float ratios[4] = { 1.0f, 1.0f, 2.0f, 0.5f };
        const float pans[4]   = { -0.6f, 0.6f, -0.3f, 0.3f };
        for (int i = 0; i < 4; ++i)
        {
            auto d = makeDeck (ratios[i], 0.0f, 1.50f, 0.60f, 10000.0f, 3.0f, 0.6f, pans[i], 0.2f);
            p.decks[(size_t) i] = i < 2
                ? withLfo (d, (int) LfoTarget::Volume, 0.05f, true, (int) LfoDiv::Q, 0.3f, (int) LfoWave::Sine, (float) i * 0.5f)
                : d;
        }
        return p;
    }(),
    // 8. Górecki Canon — kanon-sky: 1x/2x, looplengder 1..4 s, høy gain, detune ±5 cent,
    //    svært langsomme volum-LFO-er med tilfeldig fase
    [] {
        Preset p; p.name = juce::String::fromUTF8 ("G\xC3\xB3recki Canon"); // Górecki med riktig ó (UTF-8)
        p.numActive = 4;
        const float ratios[4] = { 1.0f, 1.0f, 2.0f, 2.0f };
        const float loops[4]  = { 1.0f, 2.0f, 3.0f, 4.0f };
        const float cents[4]  = { -5.0f, 5.0f, -5.0f, 5.0f };
        for (int i = 0; i < 4; ++i)
        {
            auto d = makeDeck (ratios[i], cents[i], loops[i], 0.85f, 3500.0f, 4.0f, 0.55f, (i - 1.5f) * 0.55f, 0.35f, 0.08f);
            p.decks[(size_t) i] = withLfo (d, (int) LfoTarget::Volume, 0.02f, true, (int) LfoDiv::Q, 0.4f, (int) LfoWave::Sine, -1.0f);
        }
        return p;
    }(),
    // 9. Plate Wash — konvensjonell reverb-aktig: nær 1x, lengre looper, moderat fb
    [] {
        Preset p; p.name = "Plate Wash"; p.numActive = 4;
        const float ratios[4] = { 1.0f, 1.004f, 0.996f, 2.0f };
        const float loops[4]  = { 0.70f, 0.90f, 1.20f, 1.60f };
        for (int i = 0; i < 4; ++i)
        {
            auto d = makeDeck (ratios[i], 0.0f, loops[i], 0.45f, 12000.0f, 3.0f, 0.5f, (i - 1.5f) * 0.6f, 0.2f, 0.03f, 0.1f);
            p.decks[(size_t) i] = i == 3
                ? withLfo (d, (int) LfoTarget::Volume, 0.06f, false, 0, 0.25f, (int) LfoWave::Sine)
                : d;
        }
        return p;
    }(),
    // 10. Hall Bloom — hall-aktig: lange looper, lav fb, bred demping
    [] {
        Preset p; p.name = "Hall Bloom"; p.numActive = 4;
        const float ratios[4] = { 1.0f, 1.002f, 0.998f, 1.5f };
        const float loops[4]  = { 2.0f, 2.5f, 3.0f, 3.5f };
        for (int i = 0; i < 4; ++i)
            p.decks[(size_t) i] = makeDeck (ratios[i], (i - 1.5f) * 2.0f, loops[i], 0.55f, 8000.0f, 3.0f, 0.55f, (i - 1.5f) * 0.6f, 0.25f, 0.04f, 0.2f);
        return p;
    }(),
    // 11. Spring Tape — fjær-aktig: korte looper, høy fb, mørk demping, mer wow
    [] {
        Preset p; p.name = "Spring Tape"; p.numActive = 4;
        const float loops[4] = { 0.06f, 0.08f, 0.11f, 0.14f };
        for (int i = 0; i < 4; ++i)
            p.decks[(size_t) i] = makeDeck (1.0f, (i - 1.5f) * 3.0f, loops[i], 0.70f, 3000.0f, 5.0f, 0.6f, (i - 1.5f) * 0.5f, 0.4f, 0.20f, 0.35f);
        return p;
    }(),
    // 12. Tape Cloud — myk teip-sky: 1x/2x, mellomlange looper, myk demping, lett metning
    [] {
        Preset p; p.name = "Tape Cloud"; p.numActive = 4;
        const float ratios[4] = { 1.0f, 1.0f, 2.0f, 0.5f };
        const float loops[4]  = { 0.8f, 1.3f, 1.8f, 2.4f };
        for (int i = 0; i < 4; ++i)
        {
            auto d = makeDeck (ratios[i], 0.0f, loops[i], 0.60f, 5000.0f, 4.0f, 0.55f, (i - 1.5f) * 0.55f, 0.45f, 0.08f, 0.45f);
            p.decks[(size_t) i] = i == 0
                ? withLfo (d, (int) LfoTarget::Volume, 0.04f, true, (int) LfoDiv::Q, 0.3f, (int) LfoWave::Sine)
                : d;
        }
        return p;
    }(),
} };

const juce::StringArray kPresetNames = [] {
    juce::StringArray names;
    for (const auto& p : kFactoryPresets)
        names.add (p.name);
    return names;
}();

} // namespace tr
