#!/bin/bash

set -euo pipefail
cd "$(dirname "$0")"
ROOT="$PWD"
if [[ $(uname -s) != Darwin || $(uname -m) != x86_64 || $(sysctl -n hw.optional.arm64 2>/dev/null || echo 0) == 1 ]]; then
  echo 'Kräver en Intel-Mac med macOS 11 eller senare.'; exit 1
fi
if [[ $(sw_vers -productVersion | cut -d. -f1) -lt 11 ]]; then echo "Minst macOS 11 krävs."; exit 1; fi
BASE="$HOME/Library/Caches/MaskinhallenFREEIntelTest"
mkdir -p "$BASE"
RUN="$(mktemp -d "$BASE/run.XXXXXXXX")"
for ext in vst3 component app; do
  codesign --verify --deep --strict "$ROOT/klart/GLAPP FREE TEST.$ext"
done
PLUG="$HOME/Library/Audio/Plug-Ins"
APPS="$HOME/Applications/Maskinhallen FREE TEST"
mkdir -p "$PLUG/VST3" "$PLUG/Components" "$APPS" "$RUN/tidigare"
for name in 'GLAPP FREE TEST'; do
  for ext in vst3 component app; do
    case "$ext" in
      vst3) dir="$PLUG/VST3";;
      component) dir="$PLUG/Components";;
      app) dir="$APPS";;
    esac
    file="$name.$ext"
    if [[ -e "$dir/$file" ]]; then mv "$dir/$file" "$RUN/tidigare/"; fi
    if ! ditto "$ROOT/klart/$file" "$dir/$file"; then
      if [[ -e "$dir/$file" ]]; then mv "$dir/$file" "$RUN/ofullstandig-$file"; fi
      if [[ -e "$RUN/tidigare/$file" ]]; then mv "$RUN/tidigare/$file" "$dir/$file"; fi
      exit 1
    fi
    echo "Installerad  $dir/$file"
  done
done
echo "KLART. Öppna apparna eller starta om din DAW och sök efter GLAPP FREE TEST."
echo "Verifierade kopior finns i $ROOT/klart. Tidigare testversioner finns i $RUN/tidigare."
open "$APPS"
