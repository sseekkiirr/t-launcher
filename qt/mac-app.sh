#!/bin/bash
set -eu
# Run from repository root with Qt tools on PATH and a normal (TL_CHECK=OFF) build.
build="${1:-build}"
version=$(sed -n 's/^TL_RELEASE:STRING=//p' "$build/CMakeCache.txt")
[[ "$version" =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]]
grep -q '^TL_CHECK:BOOL=OFF$' "$build/CMakeCache.txt"
root="${TL_STAGE_ROOT:-$PWD/release}"
mkdir -p "$root"
stage="$(mktemp -d "$root/qt-package-XXXXXX")"
bundle="$stage/t-launcher.app"
contents="$bundle/Contents"
mkdir -p "$contents/MacOS" "$contents/Resources"
cp "$build/terminal" "$contents/MacOS/t-launcher-qt"
cp "$build/tl-files" "$contents/MacOS/"
cp "$build"/LICENSE-{leveldb,snappy} "$contents/Resources/"
cp qt/LICENSE-material qt/LICENSE-lucide "$contents/Resources/"
cp "${VTERM_SOURCE:-$build/_deps/vterm-src}/LICENSE" "$contents/Resources/LICENSE-libvterm"
cp packaging/rocket.icns "$contents/Resources/"
cat > "$contents/Info.plist" <<PLIST
<?xml version="1.0" encoding="UTF-8"?>
<plist version="1.0"><dict>
<key>CFBundleName</key><string>t-launcher</string>
<key>CFBundleDisplayName</key><string>t-launcher</string>
<key>CFBundleExecutable</key><string>t-launcher-qt</string>
<key>CFBundleIdentifier</key><string>local.t-launcher.qt</string>
<key>CFBundlePackageType</key><string>APPL</string>
<key>CFBundleIconFile</key><string>rocket.icns</string>
<key>CFBundleShortVersionString</key><string>$version</string>
<key>CFBundleVersion</key><string>$version</string>
<key>NSHighResolutionCapable</key><true/>
</dict></plist>
PLIST
macdeployqt "$bundle" -executable="$contents/MacOS/tl-files" -always-overwrite -no-strip
codesign --force --deep --sign - "$bundle"
codesign --verify --deep --strict "$bundle"
"$contents/MacOS/t-launcher-qt" --ui-check
if [[ -z "${TL_STAGE_ROOT:-}" && "$version" == 0.0.0 ]]; then
    touch "$stage/.verified"
    python3 qt/prune-mac-builds.py
fi
echo "$bundle"
