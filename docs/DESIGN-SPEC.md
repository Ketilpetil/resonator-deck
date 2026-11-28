# DESIGN-SPEC — Resonator Deck (teip-deck-arkitektur)

> Designspesifikasjonen for pluginen, lagret som referanse for videre arbeid.
> Arbeidstittel: **Resonator Deck**. Sibling av `tapedeck-vst` (teip-estetikk,
> komponenter) og Transformator-DAW-en (layout, typografi, hierarki).

## Konsept

Input-signalet samples kontinuerlig. Hver «deck» er en sirkulær buffer (teiploop)
med et skrivehode og et lesehode med hver sin hastighet. Forholdet mellom lese-
og skrivehastighet gir tonehøydeforskyvning (varispeed), avstanden mellom hodene
gir delaytid. Hver deck har egen feedbacksløyfe og ringer dermed som en resonator.
Flere decker med ulike pitchforhold og gain utgjør en resonatorbank /
shimmer-stabel; kanoniske tidsforskyvninger utgjør en svemmende, Górecki-aktig
teip-sky.

## Arkitektur

- Antall decker: **4 standard, konfigurerbart til 8**. Alle parametere per deck.
- Per deck, sirkulær buffer med:
  - Skrivehode (input, kontinuerlig)
  - Lesehode med fri hastighet (varispeed, pitchforhold 0,25x–4x, finjustering i cent)
  - Looplengde / delaytid per deck, 50 ms – 8 s
  - Feedbacksløyfe: lesehode → lavpassfilter (demping) → teipmetning (tanh/soft-clip)
    → gain → tilbake til skrivehode
  - Båndpassfilter stemt mot deckens deltonefrekvens, styrbar Q
  - Utgangsgain (vekt av deltonen) og stereopanning
  - Kryssfadesone ved hodene (lese/skrivehode møtes aldri med klikk)
- Interpolering: kubisk Hermite ved varispeed (unngår aliasing).
- Latency-håndtering: sikker avstand mellom hodene regnes ut fra relativ hastighet;
  lesehodet jager aldri skrivehodet brått.
- Teip-karakter per deck: wow/flutter (langsom sinus på lesehastighet, styrbar
  dybde/hastighet), hiss, metningsgrad, «alder»-parameter (demping + hiss samlet).

## Parametere per deck

Pitchforhold (varispeed) + finjustering (cent) · looplengde (delaytid) ·
feedbackgain (0 til under 1, advarsel om selvsving over ca 0,95) ·
dempingsfilter (lavpass i feedback) · båndpassfilter (frekvens-offset og Q) ·
utgangsvolum · pan · teipalder (hiss/demping) · wow/flutter (dybde, hastighet) ·
LFO: mål (volum, varispeed, looplengde, feedbackgain, demping, pan), hastighet
(Hz og tempsynk 1/4–1/32 inkl. punkterte og trioler), dybde, form (sinus,
trekant, exponential, tilfeldig trinnvis), fase, tilfeldig startfase ved notestart.

## Globalt

Mix (dry/wet) · input-/outputgain · master demping i feedback (global lowpass mot
diskantopphoping i pitch-op-decker) · antall aktive decker · preset-system med
A/B og morphing.

## Presetter (pitchforholdstabel, gain og demping per deck + 1–2 LFO-mål)

| # | Navn | Pitchforhold | Karakter | LFO-forslag |
|---|------|--------------|----------|-------------|
| 1 | Harmonic Bloom | 1, 2, 3, 4, 5 | bløt demping, moderat gain — klassisk reinstemt resonans | volum, 0,1 Hz |
| 2 | Bell Plate | 1, 2,76, 5,40, 8,93 | metallisk, klokkeaktig shimmer, høy Q | pitch, svakt |
| 3 | Piano Drift | 1, 2,001, 3,004, 5,012 | stivhetsinharmonisitet, svak detune — subtil uro | — |
| 4 | Membrane | 1, 1,59, 2,14, 2,30 | tung, lyrisk resonans (tromme/membran) | — |
| 5 | Vowel | formantregioner (1, 2,9, 4,2, 6,1) | smal båndpass, bred Q-kontroll — reverb som «vokal» | demping |
| 6 | Golden Drift | 1, 1,618, 2,618, 0,618 | gylne snitt, langsom detune, svevende | pitch, svært langsom |
| 7 | Shimmer Octaves | 1, 1, 2, 0,5 | klassisk shimmer, middels feedback | volum, langsom, tilfeldig fase |
| 8 | Górecki Canon | 1, 1, 2, 2 med looplengder 1–4 s | kanon-sky, høy gain (0,85), moderat demping, detune ±5 cent, svært langsomme volum-LFO-er, tilfeldig fase | volum, 0,02 Hz, sync 1/4 |

## Tekniske krav

- Samme rammeverk som `tapedeck-vst` (JUCE 8, CMake, VST3/AU/Standalone);
  gjenbruk teip-DSP (metning, wow/flutter, hiss).
- CPU-sjekk: 8 aktive decker ved 96 kHz (se `resonator_tests` — bench i testen).
- All modulasjon klikkfri (smoothing på alle parametere).
- Ingen hard selvsving: clamp feedback (< 0,98), myk begrensning i sløyfen.
- GUI: mørk, varm palett («Soviet wave»: bg `#14171b`, panel `#2f363c`,
  khaki-tekst `#dcd8c8`, rav-aksent `#d9962e`, Menlo monospace). Hovedvisning:
  deckene som horisontale teip-bånd/rader med pitchforhold, gain, looplengde og
  LFO-mål synlig + nivåmåler per deck. Preset-velger øverst (8 presetter).
  Detaljvisning per deck ved klikk (alle parametere + LFO-seksjon).

## Verifisering

`resonator_tests` kjører: pitchforhold (220 Hz → ~440 Hz ved 2x), stabilitet ved
fb=0,97, klikkfrihet ved hodemøte (maks sample-hopp), NaN-sjekk, CPU-bench
8 decker @ 96 kHz, og rendrer hørbar test-WAV gjennom alle 8 presetter.
