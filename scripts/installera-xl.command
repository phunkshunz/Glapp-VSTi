#!/bin/bash
# Installerar GLAPP XL. Kör från Terminal:  bash installera-xl.command
# GLAPP XL ligger bredvid vanliga GLAPP, den rör inte den.
set -e
cd "$(dirname "$0")"

VST3="$HOME/Library/Audio/Plug-Ins/VST3"
AU="$HOME/Library/Audio/Plug-Ins/Components"
mkdir -p "$VST3" "$AU"

rm -rf "$VST3/GLAPP XL.vst3" "$AU/GLAPP XL.component"
cp -R "GLAPP XL.vst3" "$VST3/"
cp -R "GLAPP XL.component" "$AU/"

# Pluginet är osignerat, så macOS spärrar det. Detta tar bort spärren.
xattr -dr com.apple.quarantine "$VST3/GLAPP XL.vst3" "$AU/GLAPP XL.component" "GLAPP XL.app" 2>/dev/null || true

echo ""
echo "Klart! GLAPP XL ligger nu i:"
echo "  $VST3"
echo "Stäng Bitwig helt och starta igen. GLAPP XL finns bland instrumenten."
