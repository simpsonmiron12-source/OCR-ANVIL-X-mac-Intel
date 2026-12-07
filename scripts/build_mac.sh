#!/usr/bin/env bash
# OCR ANVIL X native macOS release build. Called by local BUILD_MAC.sh and GitHub Actions.
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT"
ARCH="${1:-$(uname -m)}"
case "$ARCH" in arm64|x86_64) ;; *) echo "Expected architecture arm64 or x86_64, got $ARCH" >&2; exit 2;; esac
VERSION="0.17.7"
DEST="$ROOT/dist/macOS/v${VERSION}/$ARCH"
BUILD="$ROOT/build/macOS/$ARCH"
mkdir -p "$DEST/VST3" "$DEST/AU" "$DEST/Standalone" "$DEST/Installer"
CMAKE_EXTRA=()
if [[ -n "${JUCE_DIR:-}" ]]; then CMAKE_EXTRA+=("-DJUCE_DIR=${JUCE_DIR}"); fi
if command -v ninja >/dev/null 2>&1; then GENERATOR=Ninja; else GENERATOR="Unix Makefiles"; fi
cmake -S "$ROOT" -B "$BUILD" -G "$GENERATOR" -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_OSX_ARCHITECTURES="$ARCH" -DCMAKE_OSX_DEPLOYMENT_TARGET=11.0 \
  -DRUPTURE_BUILD_TESTS=ON "${CMAKE_EXTRA[@]}"
cmake --build "$BUILD" --config Release --parallel 3 \
  --target OcrRupture_VST3 OcrRupture_AU OcrRupture_Standalone \
    RuptureDspTests RuptureControlTests RuptureStabilityTests AnvilModuleTests AnvilMultibandTests AuditionBeatTests AnvilAudibleTests AnvilHitIQTests AnvilHitAdaptiveTests AnvilSubForgeTests AnvilImpactGuardTests AnvilTruePeakTests AnvilResonanceTests AnvilMonitorTests AnvilReactorVisualTests AnvilGritTests AnvilGritPitchLockTests AnvilGritReferenceTests AnvilParallelSizzleTests AnvilSizzleSourceTests
ctest --test-dir "$BUILD" --output-on-failure --build-config Release
ART="$BUILD/OcrRupture_artefacts/Release"
for entry in "VST3|OCR ANVIL X.vst3" "AU|OCR ANVIL X.component" "Standalone|OCR ANVIL X.app"; do
  folder="${entry%%|*}"; name="${entry#*|}"
  src="$ART/$folder/$name"
  if [[ ! -d "$src" ]]; then echo "Missing $folder bundle: $src" >&2; exit 3; fi
  rm -rf "$DEST/$folder/$name"
  ditto "$src" "$DEST/$folder/$name"
  echo "[OK] $folder $name"
done
# Copy to genuine macOS installation destinations inside a package root.
PKGROOT="$BUILD/pkgroot"
rm -rf "$PKGROOT"
mkdir -p "$PKGROOT/Library/Audio/Plug-Ins/VST3" \
         "$PKGROOT/Library/Audio/Plug-Ins/Components" \
         "$PKGROOT/Applications/OCR Audio"
ditto "$DEST/VST3/OCR ANVIL X.vst3" "$PKGROOT/Library/Audio/Plug-Ins/VST3/OCR ANVIL X.vst3"
ditto "$DEST/AU/OCR ANVIL X.component" "$PKGROOT/Library/Audio/Plug-Ins/Components/OCR ANVIL X.component"
ditto "$DEST/Standalone/OCR ANVIL X.app" "$PKGROOT/Applications/OCR Audio/OCR ANVIL X.app"
pkgbuild --root "$PKGROOT" --identifier com.ocrplugins.anvilx.installer \
  --version "$VERSION" --install-location / \
  "$DEST/Installer/OCR_ANVIL_X_${VERSION}_${ARCH}_UNSIGNED.pkg"
# Assert actual architecture so an x86_64/arm64 artifact is not mislabeled.
APPBIN="$DEST/Standalone/OCR ANVIL X.app/Contents/MacOS/OCR ANVIL X"
if [[ ! -f "$APPBIN" ]]; then echo "Standalone executable missing: $APPBIN" >&2; exit 4; fi
if ! lipo -info "$APPBIN" | grep -q "$ARCH"; then
  echo "Architecture check failed for $APPBIN (expected $ARCH)" >&2; exit 5
fi
printf 'product=OCR ANVIL X\nversion=%s\narchitecture=%s\nmacos_deployment_target=11.0\ninstaller=unsigned\n' "$VERSION" "$ARCH" > "$DEST/BUILD_INFO.txt"
echo "[SUCCESS] macOS $ARCH: $DEST"
echo 'NOTICE: pkg is unsigned/unnotarized. Apple Developer ID signing and notarization are required for frictionless distribution.'
