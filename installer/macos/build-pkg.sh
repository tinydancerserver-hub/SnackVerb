#!/bin/bash
# Builds an (unsigned) macOS installer package with the AU, VST3 and app.
#   installer/macos/build-pkg.sh <artefacts dir> <version>
set -euo pipefail
ARTEFACTS="$1"
VERSION="$2"
HERE="$(cd "$(dirname "$0")" && pwd)"
WORK="$(mktemp -d)"
OUT="$HERE/Output"
mkdir -p "$OUT"
mkdir -p "$WORK/resources"
cp "$HERE/../../LICENSE" "$WORK/resources/LICENSE.txt"

stage() { # name, source, install location
    mkdir -p "$WORK/$1/root"
    cp -R "$2" "$WORK/$1/root/"
    pkgbuild --root "$WORK/$1/root" --identifier "com.thesnackpack.snackverb.$1" --version "$VERSION" \
        --install-location "$3" "$WORK/$1.pkg"
}
stage au "$ARTEFACTS/AU/SnackVerb.component" "/Library/Audio/Plug-Ins/Components"
stage vst3 "$ARTEFACTS/VST3/SnackVerb.vst3" "/Library/Audio/Plug-Ins/VST3"
stage app "$ARTEFACTS/Standalone/SnackVerb.app" "/Applications"

cat > "$WORK/distribution.xml" <<XML
<?xml version="1.0" encoding="utf-8"?>
<installer-gui-script minSpecVersion="2">
    <title>SnackVerb $VERSION</title>
    <license file="LICENSE.txt"/>
    <options customize="allow" require-scripts="false" hostArchitectures="arm64,x86_64"/>
    <choices-outline>
        <line choice="au"/><line choice="vst3"/><line choice="app"/>
    </choices-outline>
    <choice id="au" title="Audio Unit (Logic, GarageBand, Ableton Live)"><pkg-ref id="com.thesnackpack.snackverb.au"/></choice>
    <choice id="vst3" title="VST3 plug-in"><pkg-ref id="com.thesnackpack.snackverb.vst3"/></choice>
    <choice id="app" title="Standalone app"><pkg-ref id="com.thesnackpack.snackverb.app"/></choice>
    <pkg-ref id="com.thesnackpack.snackverb.au">au.pkg</pkg-ref>
    <pkg-ref id="com.thesnackpack.snackverb.vst3">vst3.pkg</pkg-ref>
    <pkg-ref id="com.thesnackpack.snackverb.app">app.pkg</pkg-ref>
</installer-gui-script>
XML

productbuild --distribution "$WORK/distribution.xml" --package-path "$WORK" --resources "$WORK/resources" "$OUT/SnackVerb-$VERSION-macOS.pkg"
rm -rf "$WORK"
echo "Wrote $OUT/SnackVerb-$VERSION-macOS.pkg"
