#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include <atomic>
#include <cmath>
#include <vector>

namespace tr {

//==============================================================================
// Resonator Deck — teip-deck-arkitektur som resonatorbank / shimmer-reverb.
//
// Hver deck er en sirkulær buffer ("teiploop") med:
//  - SKRIVEHODE: skriver input + feedback kontinuerlig, alltid hastighet 1x.
//  - LESEHODE: fri hastighet (varispeed ratio 0.25..4x + cent) -> pitchskift.
//    Avstanden mellom hodene (i samples) er delaytiden; ved 1x holdes avstanden
//    på `loopSec` (looplengde/delaytid-parametret).
//  - FEEDBACKSLØYFE: lesehode -> lavpass (demping, skaleres av teipalder) ->
//    tanh-softclip (teipmetning) -> feedback-gain (clampet < 0.98) -> skrivehode.
//  - BÅNDPASS på utgangen, stemt mot deckens deltonefrekvens (ratio*sr/d), Q styrbar.
//  - Kryssfadesone ved hodene: når lese- og skrivehode møtes (d mod L -> 0 eller L)
//    fades lesingen over til "ferskt" signal (input+fb) slik at det aldri klikker.
//  - Kubisk Hermite-interpolering ved varispeed.
//  - Wow/flutter på lesehastighet, hiss og demping styrt av "alder".
//  - Looplengde kan synkroniseres til host-tempo (LoopDiv) — ellers fri (sekunder).
//  - Ingen egen LFO i pluginen (bruk DAW-ens modulatorer — f.eks. Bitwig LFO).
//
// Hele kjernen er headless (kun juce_audio_basics) slik at den kan enhetstestes
// og CPU-benches uten GUI — samme mønster som transformator_core_tests.
//==============================================================================

// Tempo-synkroniserte loop-divisjoner (i slag, 1/4-note = 1 slag)
enum class LoopDiv : int {
    W = 0, H, Q, E, S, T,            // 2/1, 1/1, 1/4, 1/8, 1/16, 1/32
    Qdot, Edot, Sdot,                // punkterte 1/4, 1/8, 1/16
    Qtri, Etri, Stri,                // trioler 1/4, 1/8, 1/16
    NumDivs
};
// Returnerer divisjon i slag (1/4-note = 1)
inline double loopDivBeats (LoopDiv d)
{
    static const double beats[] = { 8.0, 4.0, 1.0, 0.5, 0.25, 0.125, 1.5, 0.75, 0.375, 2.0 / 3.0, 1.0 / 3.0, 1.0 / 6.0 };
    return beats[(int) d < (int) LoopDiv::NumDivs ? (int) d : 2];
}

// Snap pitchforhold til nærmeste halvtone (12 per oktav) innen [0.25, 4]
// (GUI: SNAP-knapp ved PITCH — av = fritt mellom halvtoner)
inline float snapRatioToSemitone (float ratio)
{
    const float r = std::clamp (ratio, 0.25f, 4.0f);
    return std::pow (2.0f, std::round (12.0f * std::log2 (r)) / 12.0f);
}

// Alle per-deck-parametre (rå målverdier — engine glatter dem klikkfritt)
struct DeckParams
{
    float on = 1.0f;
    float inGain = 1.0f;     // per-deck inputgain 0..2 (driver feedback-sløyfen ulikt per deck)
    float ratio = 1.0f;      // varispeed 0.25..4
    float cents = 0.0f;      // finjustering -100..100
    float loopSec = 1.0f;    // looplengde/delaytid 0.05..8 s (avstand mellom hodene ved 1x)
    float fb = 0.5f;         // feedback-gain 0..0.98 (GUI advarer over ~0.95)
    float dampHz = 8000.0f;  // lavpass i feedback-sløyen
    float bpOff = 0.0f;      // båndpass-forskyvning fra deltonefrekvens (0 = bypass)
    float bpQ = 4.0f;        // båndpass-Q
    float outGain = 0.8f;    // utgangsvolum (vekt av deltonen)
    float pan = 0.0f;        // -1..1
    float pol = 1.0f;        // polaritet: 1 = normal, -1 = fasevendt (invertert)
    float age = 0.3f;        // teipalder 0..1 (hiss + demping samlet)
    float sat = 0.15f;       // ekstra metning/drive 0..1 (clean resonans -> distortion)
    float wow = 0.05f;       // wow/flutter-dybde 0..1 (lav default = mindre "bølger")
    float wowRate = 0.8f;    // wow/flutter-hastighet (Hz, skalerer 0.8 Hz-komponenten)
    bool  loopSync = false;  // looplengde synkronisert til tempo (loopDiv) — ellers fri loopSec
    int   loopDiv = 2;       // LoopDiv (når loopSync på)
};

struct GlobalParams
{
    float mix = 1.0f;          // dry/wet 0..1
    float inGainDb = 0.0f;     // inputgain
    float outGainDb = 0.0f;    // outputgain
    float masterDampHz = 16000.0f; // global lowpass i feedback (hindrer diskantopphoping)
    int   activeDecks = 4;     // 1..8
    double bpm = 120.0;        // fra host playhead (tempsynk)
};

//==============================================================================
// Én deck — tilstand + per-sample prosessering.
//==============================================================================
class ResonatorDeck
{
public:
    void prepare (double sampleRate, int maxLoopSamples);
    void reset();
    void beginBlock (int len);  // starter koeffisient-gliding for blokken
    float takePeakDb();          // les og nullstill blokkens peak (for måler)
    // Looplengde (buffer-størrelse) i samples — resizable med keep (som
    // TapeDeck::setLoopSecondsKeep): hodene skaleres, innhold bevares der det overlapper.
    void setLoopSamples (int newLen);
    int  loopSamples() const noexcept { return (int) loopLen; }

    // Prosesser ett sample. `in` er mono input (allerede input-gainet).
    // Skriver stereo ut via equal-power pan. `g` = globale parametre.
    void processSample (float in, float& outL, float& outR,
                        const DeckParams& p, const GlobalParams& g);

    std::atomic<float> outPeakDb { -200.0f }; // for nivåmåler i GUI
    double readSpeed() const noexcept { return lastRatio; } // for GUI (spolehjul)
    double tapePhase() const noexcept;  // 0..1 — lesehodets posisjon i loopen (GUI)
    // diagnostikk (leses av tester)
    double dbgDMod = 0.0, dbgA = 0.0, dbgFb = 0.0, dbgRead = 0.0, dbgLoopRead = 0.0;
    double dbgRPos = 0.0, dbgWPos = 0.0, dbgFresh = 0.0, dbgFbScale = 0.0;
    const std::vector<float>& debugBuf() const { return buf; }

private:
    // glidende biquad (RBJ) — mål-koeffisienter settes per blokk, glides per sample
    struct SmoothBiquad
    {
        void setLowpass (double f, double sr, double q = 0.7071);
        void setBandpass (double f, double sr, double q);
        void beginBlock (int blockLen, double sr); // fanger nåværende som "fra"-koeff
        float process (float x);                    // glir mot mål innen blokken
        float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;       // nåværende
        float tb0 = 1, tb1 = 0, tb2 = 0, ta1 = 0, ta2 = 0;   // mål
        float pb0 = 1, pb1 = 0, pb2 = 0, pa1 = 0, pa2 = 0;   // forrige blokk
        float x1 = 0, x2 = 0, y1 = 0, y2 = 0;
        int glidePos = 0, glideLen = 1;
    };

    double sampleRate = 44100.0;
    std::vector<float> buf;      // sirkulær buffer; loopLen av buf brukes
    int maxLoop = 0;             // allokert størrelse (maks looplengde)
    double wPos = 0.0, rPos = 0.0; // skrive/lesepos (absolutt, wrapes mod L)
    double loopLen = 0.0;        // aktiv looplengde L i samples (<= maxLoop)
    double dTarget = 1.0;        // ønsket avstand mellom hodene ved 1x (L/2)
    double lastRatio = 1.0;
    double wowT = 0.0;
    float fbPrev = 0.0f;         // forrige sample sin feedback (1-sample sløyfe)
    float hissEnv = 0.0f;        // input/loop-nivå — styrer hiss-gate (ingen egenlyd i stillhet)
    float writeSm = 0.0f;        // én-pols båndbegrensning på skrivesløyfen (~10 kHz)
    double writeA = 0.3;         // koeffisient for writeSm (settes i prepare)
    float outSm1 = 0.0f, outSm2 = 0.0f; // to én-pols på utgangen (anti-alias/klikk)
    double outA = 0.4;           // koeffisient for outSm (settes i prepare)
    float peak = 0.0f;
    juce::Random rnd;
    SmoothBiquad fbLp;           // demping i feedback
    SmoothBiquad fbLpMaster;     // global master-demping i feedback
    SmoothBiquad outBp;          // båndpass på utgangen
};

//==============================================================================
// ResonatorEngine — opptil 8 decks + global prosessering. Kun juce_audio_basics.
//==============================================================================
class ResonatorEngine
{
public:
    static constexpr int kMaxDecks = 8;
    static constexpr double kMaxLoopSec = 8.0;

    void prepare (double sampleRate, int maxBlockSamples);
    void reset();

    // targets: kMaxDecks DeckParams (kun activeDecks brukes).
    void processBlock (const juce::AudioBuffer<float>& in,
                       juce::AudioBuffer<float>& out,
                       const DeckParams* targets,
                       const GlobalParams& g);

    std::array<ResonatorDeck, (size_t) kMaxDecks> decks;
    std::atomic<float> masterPeakDb { -200.0f };

private:
    double sampleRate = 44100.0;
    int blockLen = 0;
};

//==============================================================================
// Hjelpere (også brukt av tester)
//==============================================================================
// Kubisk Hermite-interpolering i sirkulær buffer.
// Resultatet clampes til min/max av de 4 punktene — hindrer overshoot ved
// diskontinuiteter (f.eks. bånd-skjøten), som ellers går inn i feedback og
// blir liggende som HF-sprake i loopen.
inline float hermiteRead (const std::vector<float>& b, double pos, int L) noexcept
{
    double p = std::fmod (pos, (double) L);
    if (p < 0.0) p += (double) L;
    const int i0 = (int) p;
    const double f = p - (double) i0;
    const int im = (i0 - 1 + L) % L, i1 = i0 % L, i2 = (i0 + 1) % L, i3 = (i0 + 2) % L;
    const float y0 = b[(size_t) im], y1 = b[(size_t) i1], y2 = b[(size_t) i2], y3 = b[(size_t) i3];
    const float c0 = y1;
    const float c1 = 0.5f * (y2 - y0);
    const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
    const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
    const float y = ((c3 * (float) f + c2) * (float) f + c1) * (float) f + c0;
    const float lo = std::min (std::min (y0, y1), std::min (y2, y3));
    const float hi = std::max (std::max (y0, y1), std::max (y2, y3));
    return std::min (std::max (y, lo), hi);
}

} // namespace tr
