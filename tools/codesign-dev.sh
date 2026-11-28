#!/bin/sh
# Signer plugin-byggene med utvecklarsertifikatet (samme som TapeDeck-vst).
# Kjøres ETTER cmake --build og FØR cp til ~/Library/Audio/Plug-Ins.
# Viktig: fjern mål-bundlen først (rm -rf) — cp -R inn i en eksisterende
# bundle kan legge igjen gammel _CodeSignature og ugyldig signatur,
# som får macOS til å SIGKILL-e plugin-host ved lasting.
set -e
IDENTITY="${CODESIGN_IDENTITY:-Transformator Dev Signing}"
REL="$(dirname "$0")/../build/ResonatorDeck_artefacts/Release"

codesign --force --sign "$IDENTITY" --deep "$REL/VST3/Resonator Deck.vst3"
codesign --force --sign "$IDENTITY" --deep "$REL/AU/Resonator Deck.component"
codesign --verify --deep --strict "$REL/VST3/Resonator Deck.vst3"

rm -rf "$HOME/Library/Audio/Plug-Ins/VST3/Resonator Deck.vst3"
rm -rf "$HOME/Library/Audio/Plug-Ins/Components/Resonator Deck.component"
cp -R "$REL/VST3/Resonator Deck.vst3" "$HOME/Library/Audio/Plug-Ins/VST3/"
cp -R "$REL/AU/Resonator Deck.component" "$HOME/Library/Audio/Plug-Ins/Components/"
echo "Signert og installert. Husk rescan i Bitwig (Settings -> Plug-ins)."
