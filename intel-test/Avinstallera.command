#!/bin/bash
set -euo pipefail
[[ "$(uname -s)" == Darwin ]] || exit 1
stash="$(mktemp -d "$HOME/Maskinhallen-FREE-avinstallerad.XXXXXXXX")"
for name in 'GLAPP FREE TEST'; do
  for file in "$HOME/Library/Audio/Plug-Ins/VST3/$name.vst3" "$HOME/Library/Audio/Plug-Ins/Components/$name.component" "$HOME/Applications/Maskinhallen FREE TEST/$name.app"; do
    if [[ -e "$file" ]]; then mv "$file" "$stash/"; fi
  done
done
echo "Testversionerna har flyttats till $stash. Starta om din DAW."
open "$stash"
