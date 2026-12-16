#!/bin/bash
set -euo pipefail
product="GLAPP FREE TEST"
target=Glapp
tree="$PWD/build"
RUN="$PWD/$product"
mkdir -p "$RUN/klart"
cp intel-test/*.command "$RUN/"
# En separat testidentitet endast i byggjobbets arbetskopia.
sed -i '' 's/PRODUCT_NAME "GLAPP"/PRODUCT_NAME "GLAPP FREE TEST"/;s/PLUGIN_CODE Glap/PLUGIN_CODE GfKg/;s/com.phunkshunz.glapp"/com.phunkshunz.glapp.freetest"/' CMakeLists.txt
grep -Fq "$product" CMakeLists.txt
cmake -S . -B "$tree" -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES=x86_64 -DCMAKE_OSX_DEPLOYMENT_TARGET=11.0
cmake --build "$tree" --parallel 3 --target "${target}_VST3" "${target}_AU" "${target}_Standalone"
  for pair in VST3:vst3 AU:component Standalone:app; do
    fmt="${pair%:*}"; ext="${pair#*:}"
    src="$tree/${target}_artefacts/Release/$fmt/$product.$ext"
    dest="$RUN/klart/$product.$ext"
    ditto "$src" "$dest"
    exe="$(/usr/libexec/PlistBuddy -c 'Print :CFBundleExecutable' "$dest/Contents/Info.plist")"
    [[ "$(lipo -archs "$dest/Contents/MacOS/$exe")" == x86_64 ]] || { echo "Fel arkitektur för $dest"; exit 1; }
    codesign --force --deep --sign - "$dest"
    codesign --verify --deep --strict "$dest"
  done
ditto -c -k --keepParent "$RUN" Intel.zip
