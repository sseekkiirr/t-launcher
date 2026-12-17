#!/bin/bash
set -eu
# Run from repository root with Qt tools on PATH and a normal (TL_CHECK=OFF) build.
build="${1:-build}"
mkdir -p release
stage="$(mktemp -d "$PWD/release/qt-package-XXXXXX")"
bundle="$stage/t-launcher Qt.app"
contents="$bundle/Contents"
mkdir -p "$contents/MacOS" "$contents/Resources"
cp "$build/terminal" "$contents/MacOS/t-launcher-qt"
cp qt/LICENSE-lucide "$contents/Resources/"
cp "${VTERM_SOURCE:-$build/_deps/vterm-src}/LICENSE" "$contents/Resources/LICENSE-libvterm"
if [[ -f release/t-launcher.app/Contents/Resources/rocket.icns ]]; then
  cp release/t-launcher.app/Contents/Resources/rocket.icns "$contents/Resources/"
fi
cat > "$contents/Info.plist" <<'PLIST'
<?xml version="1.0" encoding="UTF-8"?>
<plist version="1.0"><dict>
<key>CFBundleName</key><string>t-launcher Qt</string>
<key>CFBundleExecutable</key><string>t-launcher-qt</string>
<key>CFBundleIdentifier</key><string>local.t-launcher.qt</string>
<key>CFBundlePackageType</key><string>APPL</string>
<key>CFBundleIconFile</key><string>rocket.icns</string>
<key>CFBundleVersion</key><string>1</string>
<key>NSHighResolutionCapable</key><true/>
</dict></plist>
PLIST
macdeployqt "$bundle" -always-overwrite -no-strip
codesign --force --deep --sign - "$bundle"
codesign --verify --deep --strict "$bundle"
"$contents/MacOS/t-launcher-qt" --ui-check
echo "$bundle"
