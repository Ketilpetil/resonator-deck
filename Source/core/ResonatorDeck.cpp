#include "ResonatorDeck.h"
#include <algorithm>

using juce::jmax;
using juce::jmin;
using juce::jlimit;

namespace tr {

//==============================================================================
// SmoothBiquad — RBJ-koeffisienter. setLowpass/setBandpass setter MÅL; beginBlock
// fanger nåværende som utgangspunkt; process() glir lineært mot mål over
// maks 5 ms (anti-zipper), samme idé som ThreeBandEQ i tapedeck-vst.
//==============================================================================
static void rbjLowpass (double f, double sr, float& b0, float& b1, float& b2, float& a1, float& a2, double q = 0.7071)
{
    const double w0 = 2.0 * M_PI * jmin (f, sr * 0.49) / sr;
    const double cw = std::cos (w0), sw = std::sin (w0);
    const double alpha = sw / (2.0 * q);
    const double a0 = 1.0 + alpha;
    b0 = (float) ((1.0 - cw) / 2.0 / a0); b1 = (float) ((1.0 - cw) / a0); b2 = b0;
    a1 = (float) (-2.0 * cw / a0);         a2 = (float) ((1.0 - alpha) / a0);
}

static void rbjBandpass (double f, double sr, double q, float& b0, float& b1, float& b2, float& a1, float& a2)
{
    const double w0 = 2.0 * M_PI * jmin (f, sr * 0.49) / sr;
    const double cw = std::cos (w0), sw = std::sin (w0);
    const double alpha = sw / (2.0 * jmax (0.1, q));
    const double a0 = 1.0 + alpha;
    b0 = (float) (alpha / a0); b1 = 0.0f; b2 = (float) (-alpha / a0);   // constant 0 dB peak
    a1 = (float) (-2.0 * cw / a0); a2 = (float) ((1.0 - alpha) / a0);
}

void ResonatorDeck::SmoothBiquad::setLowpass (double f, double sr, double q)
{
    rbjLowpass (f, sr, tb0, tb1, tb2, ta1, ta2, q);
}

void ResonatorDeck::SmoothBiquad::setBandpass (double f, double sr, double q)
{
    rbjBandpass (f, sr, q, tb0, tb1, tb2, ta1, ta2);
}

void ResonatorDeck::SmoothBiquad::beginBlock (int len, double sr)
{
    pb0 = b0; pb1 = b1; pb2 = b2; pa1 = a1; pa2 = a2;
    glidePos = 0;
    glideLen = jmax (1, jmin (len, (int) (0.005 * sr)));
}

float ResonatorDeck::SmoothBiquad::process (float x)
{
    float f = 1.0f;
    if (glidePos < glideLen)
    {
        f = (float) (glidePos + 1) / (float) glideLen;
        ++glidePos;
    }
    const float cb0 = pb0 + (tb0 - pb0) * f, cb1 = pb1 + (tb1 - pb1) * f, cb2 = pb2 + (tb2 - pb2) * f;
    const float ca1 = pa1 + (ta1 - pa1) * f, ca2 = pa2 + (ta2 - pa2) * f;
    const float y = cb0 * x + cb1 * x1 + cb2 * x2 - ca1 * y1 - ca2 * y2;
    x2 = x1; x1 = x; y2 = y1; y1 = y;
    b0 = cb0; b1 = cb1; b2 = cb2; a1 = ca1; a2 = ca2;
    return y;
}

//==============================================================================
void ResonatorDeck::prepare (double sr, int maxLoopSamples)
{
    sampleRate = sr;
    maxLoop = jmax (64, maxLoopSamples);
    buf.assign ((size_t) maxLoop + 4, 0.0f);
    loopLen = (double) jmin (maxLoop, (int) (1.0 * sr)); // default 1 s loop
    writeA = 1.0 - std::exp (-2.0 * M_PI * 10000.0 / sr);  // tape-bandbredde ~10 kHz på skriving
    outA   = 1.0 - std::exp (-2.0 * M_PI * 0.09);         // utgang: 9 % av sr (~8.6 kHz @ 96k)
    reset();
}

void ResonatorDeck::setLoopSamples (int newLen)
{
    newLen = jlimit (64, maxLoop, newLen);
    if ((int) loopLen == newLen)
        return;
    // behold innhold der det overlapper, skaler hodeposisjoner (som setLoopSecondsKeep)
    std::vector<float> nl ((size_t) newLen + 4, 0.0f);
    const int n = jmin (newLen, (int) loopLen);
    if (n > 0)
        std::copy_n (buf.begin(), (size_t) n, nl.begin());
    buf = std::move (nl);
    const double scale = loopLen > 0.0 ? (double) newLen / loopLen : 1.0;
    loopLen = (double) newLen;
    wPos = std::fmod (wPos * scale, loopLen);
    rPos = std::fmod (rPos * scale, loopLen);
    if (wPos < 0.0) wPos += loopLen;
    if (rPos < 0.0) rPos += loopLen;
}

void ResonatorDeck::reset()
{
    std::fill (buf.begin(), buf.end(), 0.0f);
    wPos = 0.0;
    dTarget = loopLen * 0.5;
    rPos = std::fmod (wPos - dTarget, loopLen);
    if (rPos < 0.0) rPos += loopLen;
    wowT = 0.0; lfoPhase = 0.0; lfoRand = 0.0f; fbPrev = 0.0f; lastRatio = 1.0;
    writeSm = 0.0f; outSm1 = 0.0f; outSm2 = 0.0f;
    fbLp = {}; fbLpMaster = {}; outBp = {};
    peak = 0.0f;
}

void ResonatorDeck::randomizeLfoPhases()
{
    lfoPhase = rnd.nextDouble();
    lfoRand = (float) rnd.nextDouble();
}

void ResonatorDeck::beginBlock (int len)
{
    fbLp.beginBlock (len, sampleRate);
    fbLpMaster.beginBlock (len, sampleRate);
    outBp.beginBlock (len, sampleRate);
}

float ResonatorDeck::takePeakDb()
{
    const float p = peak;
    peak = 0.0f;
    const float db = p > 0.0f ? 20.0f * std::log10 (p) : -200.0f;
    outPeakDb.store (db);
    return db;
}

double ResonatorDeck::tapePhase() const noexcept
{
    if (loopLen <= 0.0) return 0.0;
    double p = std::fmod (rPos, loopLen);
    if (p < 0.0) p += loopLen;
    return p / loopLen;
}

// LFO-bølgeform, fase 0..1 -> 0..1
static inline float lfoWaveValue (LfoWave w, double ph, float randHeld)
{
    switch (w)
    {
        case LfoWave::Triangle:  return (float) (ph < 0.5 ? ph * 4.0 : 4.0 - ph * 4.0);
        case LfoWave::Exp:       { float v = (float) std::exp (-6.0 * ph); return v; }
        case LfoWave::RandomStep: return randHeld;
        case LfoWave::Sine:
        default:                 return (float) (0.5 - 0.5 * std::cos (2.0 * M_PI * ph));
    }
}

//==============================================================================
void ResonatorDeck::processSample (float in, float& outL, float& outR,
                                   const DeckParams& p, const GlobalParams& g)
{
    if (buf.empty())
        return;
    const int L = (int) loopLen;
    const double sr = sampleRate;

    // --- LFO ---
    double lfoRate = p.lfoRate;
    if (p.lfoSync && g.bpm > 0.0)
        lfoRate = g.bpm / 60.0 / lfoDivBeats ((LfoDiv) p.lfoDiv);
    lfoRate = jlimit (0.001, 40.0, lfoRate);
    lfoPhase += lfoRate / sr;
    if (lfoPhase >= 1.0)
    {
        lfoPhase -= std::floor (lfoPhase);
        lfoRand = (float) rnd.nextDouble(); // nytt tilfeldig trinn ved syklus-skift
    }
    const float lfoV = p.lfoDepth > 0.0f
        ? lfoWaveValue ((LfoWave) p.lfoWave, lfoPhase, lfoRand) * p.lfoDepth
        : 0.0f;
    const float lfoBipolar = (lfoV - 0.5f * p.lfoDepth) * 2.0f; // -depth..+depth

    // --- effektiv ratio: varispeed + cent + LFO(pitch) + wow/flutter ---
    float cents = p.cents;
    if (p.lfoTarget == (int) LfoTarget::Pitch)
        cents += lfoBipolar * 50.0f; // ±50 cent ved full dybde
    double ratio = (double) p.ratio * std::pow (2.0, (double) cents / 1200.0);
    // wow (langsom sinus) + flutter (rask sinus) på lesehastighet — samme form som TapeDeck
    wowT += 1.0 / sr;
    const double fl = (double) p.wow * (1.0 + 0.5 * p.age);
    const double wRate = jmax (0.05, (double) p.wowRate);
    const double mod = 1.0 + fl * (0.03 * std::sin (2.0 * M_PI * wRate * wowT)
                                   + 0.008 * std::sin (2.0 * M_PI * 30.0 * wowT));
    ratio *= mod;
    ratio = jlimit (0.25, 4.0, ratio);
    lastRatio = ratio;

    // --- avstand mellom hodene ---
    double d = wPos - rPos;                    // kan være hva som helst; bruk mod L
    double dMod = std::fmod (d, loopLen);
    if (dMod < 0.0) dMod += loopLen;
    // sikker avstand ut fra relativ hastighet: lesehodet skal aldri jage skrivehodet brått
    const double xf = jmin (0.008 * sr, loopLen * 0.3);            // kryssfadesone ~8 ms (mykere hodemøte)
    const double minD = jmin (xf + std::abs (ratio - 1.0) * 0.010 * sr, loopLen * 0.4); // +10 ms per ratio-enhet
    // ved ~1x holdes hodene på halve loopen (delaytid = looplengde/2); LFO kan modulere
    dTarget = jlimit (minD, loopLen - minD, loopLen * 0.5);
    if (p.lfoTarget == (int) LfoTarget::Loop)
        dTarget = jlimit (minD, loopLen - minD, dTarget * (1.0 + (double) lfoBipolar * 0.5));

    // --- skriving: input + feedback (softclip = teipmetning + runaway-beskyttelse) ---
    const float fbGain = jlimit (0.0f, 0.98f, p.fb
        + (p.lfoTarget == (int) LfoTarget::Feedback ? lfoBipolar * 0.4f : 0.0f));
    // sikkerhetsavstand brukes aktivt: når hodene nærmer seg (dMod -> 0), fades
    // feedback ut — ellers ringer sløyfen på Nyquist ved kort loop + høy ratio
    const float fbScale = (float) jlimit (0.0, 1.0, (dMod - xf) / jmax (1.0, minD - xf));
    const float age = jlimit (0.0f, 1.0f, p.age);
    // demping i feedback: LP ved dampHz skalert av alder + global master-demping
    const double dampHz = jlimit (40.0, sr * 0.49,
        (double) p.dampHz * (1.0 - 0.75 * age)
        * (p.lfoTarget == (int) LfoTarget::Damping ? (1.0 + (double) lfoBipolar * 0.8) : 1.0));
    // Q=0.5 i feedback-LP: ingen egenringing (Q=0.707 ringer på cutoff og skriver
    // HF inn i loopen via feedback — hørbart som sprake ved høy ratio/kort loop)
    fbLp.setLowpass (dampHz, sr, 0.5);
    fbLpMaster.setLowpass (jlimit (40.0, sr * 0.49, (double) g.masterDampHz), sr, 0.5);
    const float fbFiltered = fbLpMaster.process (fbLp.process (fbPrev));
    const float sat = jlimit (0.0f, 1.0f, p.sat);
    const float satDrive = 1.0f + age * 2.5f + sat * 4.0f;   // alder + SAT-knob gir metning
    const float fb = fbGain * fbScale * std::tanh (fbFiltered * satDrive);
    dbgFb = fb;
    const float fresh = in + fb;                             // det som skrives akkurat nå
    // myk begrensning i sløyfen + båndbegrensning på skriving (hindrer at
    // tanh-klipping legger HF i loopen, som leses tilbake som klikk/sprake)
    const float clipped = std::tanh (fresh * (1.0f + age * 1.0f + sat * 6.0f));
    writeSm += (float) writeA * (clipped - writeSm);
    const int wi = ((int) std::fmod (wPos, loopLen) + L) % L;
    buf[(size_t) wi] = writeSm;

    // --- lesing ---
    // Skrivesløyfen er glattet (writeSm) og Hermite er clampet, så loopen er
    // kontinuerlig også over skjøten — lesingen trenger ingen fade til "fresh"
    // (en slik fade ga en hørbar puls ved hver loop-wrap = "bølger").
    // fbScale under tar seg av hodemøtet (hindrer Nyquist-ring ved kort d).
    const float loopRead = hermiteRead (buf, rPos, L);
    const float read = loopRead;
    fbPrev = read;
    dbgDMod = dMod; dbgA = 1.0; dbgRead = read; dbgLoopRead = loopRead; dbgFresh = fresh; dbgFbScale = fbScale;
    dbgRPos = rPos; dbgWPos = wPos;

    // --- båndpass på utgangen, stemt mot deltonefrekvensen ratio*sr/d ---
    // (bpOff = 0 -> bypass, nyttig for rene delay/resonator-lyder og tester)
    float y;
    if (p.bpOff <= 0.001f)
        y = read; // båndpass bypass (bpOff = 0)
    else
    {
        // båndpass stemt mot deltonefrekvensen (ratio*sr/d) x offset; ved 1x er
        // d = L/2, så grunntone = 2*ratio/loopSec — offset løfter til hørbar partial
        const double f0 = jlimit (40.0, sr * 0.45,
            ratio * sr / jmax (dMod, xf) * (double) p.bpOff);
        outBp.setBandpass (f0, sr, (double) jlimit (0.5f, 24.0f, p.bpQ));
        y = outBp.process (read);
    }

    // --- hiss (teipstøy) proporsjonal med alder (subtil — ikke i feedback) ---
    if (age > 0.0f)
        y += (float) (rnd.nextDouble() * 2.0 - 1.0) * age * 0.006f;

    // --- utgang: to én-pols båndbegrensning (anti-klikk/anti-alias ved varispeed) ---
    outSm1 += (float) outA * (y - outSm1);
    outSm2 += (float) outA * (outSm1 - outSm2);
    y = outSm2;

    // --- utgangsgain (+ LFO-volum), equal-power pan ---
    float og = jlimit (0.0f, 1.25f, p.outGain);
    if (p.lfoTarget == (int) LfoTarget::Volume)
        og *= jmax (0.0f, 1.0f - p.lfoDepth + lfoV);
    float pan = jlimit (-1.0f, 1.0f, p.pan
        + (p.lfoTarget == (int) LfoTarget::Pan ? lfoBipolar : 0.0f));
    const float ang = (float) ((pan + 1.0) * M_PI / 4.0);
    const float gl = std::cos (ang) * og, gr = std::sin (ang) * og;
    outL += y * gl;
    outR += y * gr;

    peak = jmax (peak, std::fabs (y));

    // --- hode-avansering ---
    // ved ~1x: hold avstanden på dTarget (delaytid); ellers fri varispeed-sveip.
    // Bruk SIGNERT avstand (mod L, sentrert rundt 0) — rå wPos-rPos hopper med én
    // loop hver gang et hode wrapper, som ga et pitch-hikk per loop ("bølger").
    double adv = ratio;
    if (std::abs (ratio - 1.0) < 0.02)
    {
        double dSigned = dMod;
        if (dSigned > loopLen * 0.5) dSigned -= loopLen;
        adv += (dTarget - dSigned) / (0.03 * sr); // myk glid, ~30 ms
    }
    wPos = std::fmod (wPos + 1.0, loopLen);
    rPos = std::fmod (rPos + adv, loopLen);
}

//==============================================================================
void ResonatorEngine::prepare (double sr, int maxBlockSamples)
{
    sampleRate = sr;
    blockLen = jmax (1, maxBlockSamples);
    const int maxLoop = (int) (kMaxLoopSec * sr) + 8;
    for (auto& d : decks)
        d.prepare (sr, maxLoop);
}

void ResonatorEngine::reset()
{
    for (auto& d : decks)
        d.reset();
}

void ResonatorEngine::noteOn()
{
    for (auto& d : decks)
        d.randomizeLfoPhases();
}

void ResonatorEngine::processBlock (const juce::AudioBuffer<float>& in,
                                    juce::AudioBuffer<float>& out,
                                    const DeckParams* targets,
                                    const GlobalParams& g,
                                    bool noteOnFlag)
{
    if (noteOnFlag)
        noteOn();

    const int n = jmin (out.getNumSamples(), in.getNumSamples());
    const int nch = jmax (1, jmin (2, in.getNumChannels()));
    const int active = jlimit (1, kMaxDecks, g.activeDecks);
    const float inG = juce::Decibels::decibelsToGain (g.inGainDb);
    const float outG = juce::Decibels::decibelsToGain (g.outGainDb);
    const float dry = 1.0f - jlimit (0.0f, 1.0f, g.mix);
    const float wet = jlimit (0.0f, 1.0f, g.mix);

    // per blokk: looplengde (buffer-størrelse) følger parametret, start gliding
    for (int d = 0; d < kMaxDecks; ++d)
    {
        const int wantL = (int) (kMaxLoopSec > 0.0 ? juce::jlimit (0.05, kMaxLoopSec, (double) targets[d].loopSec) * sampleRate : 1.0);
        decks[(size_t) d].setLoopSamples (jmax (64, wantL));
        decks[(size_t) d].beginBlock (n);
    }

    float masterPeak = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        float inMono = 0.0f;
        for (int c = 0; c < nch; ++c)
            inMono += in.getSample (c, i);
        inMono *= 0.5f * inG;

        float wetL = 0.0f, wetR = 0.0f;
        int used = 0;
        for (int d = 0; d < active; ++d)
        {
            if (targets[d].on < 0.5f)
                continue;
            float l = 0.0f, r = 0.0f;
            decks[(size_t) d].processSample (inMono, l, r, targets[d], g);
            wetL += l;
            wetR += r;
            ++used;
        }
        // skaler wet-summen slik at mange aktive decker ikke klipper master-tanh
        // (hard klipping av summen = hørbar sprake)
        if (used > 1)
        {
            const float s = 1.0f / std::sqrt ((float) used);
            wetL *= s;
            wetR *= s;
        }

        // myk master-begrensning (hindrer hard selvsving)
        wetL = std::tanh (wetL * 1.2f);
        wetR = std::tanh (wetR * 1.2f);

        for (int c = 0; c < out.getNumChannels(); ++c)
        {
            const float dryS = c < nch ? in.getSample (c, i) : 0.0f;
            const float w = c == 0 ? wetL : wetR;
            const float s = (dryS * dry + w * wet) * outG;
            out.setSample (c, i, s);
            masterPeak = jmax (masterPeak, std::fabs (s));
        }
    }

    masterPeakDb.store (masterPeak > 0.0f ? 20.0f * std::log10 (masterPeak) : -200.0f);
    for (int d = 0; d < kMaxDecks; ++d)
        decks[(size_t) d].takePeakDb();
}

} // namespace tr
