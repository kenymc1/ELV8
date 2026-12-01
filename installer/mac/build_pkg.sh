#!/usr/bin/env bash
# Builds ELV8-<version>-mac.pkg from a finished Release build.
# Usage: installer/mac/build_pkg.sh <build-dir> <version>
# Optional environment (leave unset for an unsigned test installer):
#   ELV8_APP_SIGN_ID        "Developer ID Application: <Name> (<TEAMID>)"
#   ELV8_INSTALLER_SIGN_ID  "Developer ID Installer: <Name> (<TEAMID>)"
#   ELV8_NOTARY_PROFILE     keychain profile made with `xcrun notarytool store-credentials`
set -euo pipefail

BUILD_DIR="${1:?build dir}"
VERSION="${2:?version}"
ART="$BUILD_DIR/ELV8_artefacts/Release"
OUT="$BUILD_DIR/installer"
STAGE="$OUT/stage"
ID="com.mceastlandaudio.elv8"

rm -rf "$OUT"; mkdir -p "$STAGE/vst3" "$STAGE/au" "$STAGE/app" "$OUT/pkgs"

cp -R "$ART/VST3/ELV8.vst3"       "$STAGE/vst3/"
cp -R "$ART/AU/ELV8.component"    "$STAGE/au/"
cp -R "$ART/Standalone/ELV8.app"  "$STAGE/app/"

if [[ -n "${ELV8_APP_SIGN_ID:-}" ]]; then
  for b in "$STAGE/vst3/ELV8.vst3" "$STAGE/au/ELV8.component" "$STAGE/app/ELV8.app"; do
    codesign --force --deep --timestamp --options runtime --sign "$ELV8_APP_SIGN_ID" "$b"
    codesign --verify --deep --strict "$b"
  done
else
  # No Developer ID: sign "ad hoc" so Apple Silicon Macs will load the plugin (macOS still asks the user to approve the installer once).
  for b in "$STAGE/vst3/ELV8.vst3" "$STAGE/au/ELV8.component" "$STAGE/app/ELV8.app"; do
    codesign --force --deep --sign - "$b"
  done
fi

pkgbuild --root "$STAGE/vst3" --identifier "$ID.vst3" --version "$VERSION" \
         --install-location "/Library/Audio/Plug-Ins/VST3" "$OUT/pkgs/ELV8-VST3.pkg"
pkgbuild --root "$STAGE/au" --identifier "$ID.au" --version "$VERSION" \
         --install-location "/Library/Audio/Plug-Ins/Components" "$OUT/pkgs/ELV8-AU.pkg"
pkgbuild --root "$STAGE/app" --identifier "$ID.app" --version "$VERSION" \
         --install-location "/Applications" "$OUT/pkgs/ELV8-App.pkg"

cat > "$OUT/distribution.xml" <<XML
<?xml version="1.0" encoding="utf-8"?>
<installer-gui-script minSpecVersion="2">
  <title>ELV8 ${VERSION}</title>
  <organization>com.mceastlandaudio</organization>
  <options customize="allow" require-scripts="false" hostArchitectures="arm64,x86_64"/>
  <os-version min="11.0"/>
  <choices-outline>
    <line choice="vst3"/>
    <line choice="au"/>
    <line choice="app"/>
  </choices-outline>
  <choice id="vst3" title="ELV8 VST3 (Ableton Live and most DAWs)"><pkg-ref id="$ID.vst3"/></choice>
  <choice id="au"   title="ELV8 Audio Unit (Logic, GarageBand)"><pkg-ref id="$ID.au"/></choice>
  <choice id="app"  title="ELV8 Standalone app"><pkg-ref id="$ID.app"/></choice>
  <pkg-ref id="$ID.vst3" version="$VERSION">ELV8-VST3.pkg</pkg-ref>
  <pkg-ref id="$ID.au"   version="$VERSION">ELV8-AU.pkg</pkg-ref>
  <pkg-ref id="$ID.app"  version="$VERSION">ELV8-App.pkg</pkg-ref>
</installer-gui-script>
XML

PKG="$OUT/ELV8-${VERSION}-mac.pkg"
SIGN_ARGS=()
[[ -n "${ELV8_INSTALLER_SIGN_ID:-}" ]] && SIGN_ARGS=(--sign "$ELV8_INSTALLER_SIGN_ID")
productbuild --distribution "$OUT/distribution.xml" --package-path "$OUT/pkgs" ${SIGN_ARGS[@]+"${SIGN_ARGS[@]}"} "$PKG"

if [[ -n "${ELV8_NOTARY_PROFILE:-}" && -n "${ELV8_INSTALLER_SIGN_ID:-}" ]]; then
  xcrun notarytool submit "$PKG" --keychain-profile "$ELV8_NOTARY_PROFILE" --wait
  xcrun stapler staple "$PKG"
fi

echo "Built $PKG"
