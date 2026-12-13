#!/usr/bin/env bash
# Builds "Blobby Volley 2.app" and "Blobby Nightly.app" (universal: Apple Silicon + Intel) and zips them.
#   platforms/macos/build-mac.sh [BUILD_DIR]
# Needs: Xcode command line tools, cmake, ninja, boost (Homebrew: brew install cmake ninja boost)
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd); ROOT=$(cd "$HERE/../.." && pwd)
W=${1:-$ROOT/build/macos}; mkdir -p "$W"
"$ROOT/platforms/fetch-deps.sh"
cmake -S "$ROOT/platforms/desktop" -B "$W/build" -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64" -DCMAKE_OSX_DEPLOYMENT_TARGET=11.0 \
  -DCMAKE_POLICY_VERSION_MINIMUM=3.5
cmake --build "$W/build" --target blobby
# one build, two apps: stable and nightly (nightly = data/channel.txt, own name and bundle id)
. "$ROOT/platforms/version.sh"; STABLE=$STABLE_VERSION; NIGHTLY=$NIGHTLY_VERSION
IS="$W/icon.iconset"; rm -rf "$IS"; mkdir -p "$IS"
for s in 16 32 128 256 512; do
  sips -z $s $s "$ROOT/platforms/android/res/drawable/icon.png" --out "$IS/icon_${s}x${s}.png" >/dev/null
  sips -z $((s*2)) $((s*2)) "$ROOT/platforms/android/res/drawable/icon.png" --out "$IS/icon_${s}x${s}@2x.png" >/dev/null
done
iconutil -c icns "$IS" -o "$W/icon.icns"

package() {  # channel name bundle-id version out-dir zip
  local CH=$1 NAME=$2 ID=$3 VER=$4 OUT=$5 ZIP=$6
  local APP="$OUT/$NAME.app"; rm -rf "$OUT"; mkdir -p "$APP/Contents/MacOS" "$APP/Contents/Resources"
  cp "$W/build/blobby/blobby" "$APP/Contents/MacOS/blobby"; strip -x "$APP/Contents/MacOS/blobby"
  cp -R "$ROOT/data" "$APP/Contents/Resources/data"; rm -f "$APP/Contents/Resources/data/CMakeLists.txt"
  cp "$ROOT/platforms/desktop/inputconfig.xml" "$APP/Contents/Resources/data/inputconfig.xml"   # keyboard instead of touch
  [ "$CH" = nightly ] && echo nightly > "$APP/Contents/Resources/data/channel.txt"
  cp "$W/icon.icns" "$APP/Contents/Resources/icon.icns"
  cat > "$APP/Contents/Info.plist" <<PL
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
  <key>CFBundleName</key><string>$NAME</string>
  <key>CFBundleDisplayName</key><string>$NAME</string>
  <key>CFBundleIdentifier</key><string>$ID</string>
  <key>CFBundleVersion</key><string>$BUILD</string>
  <key>CFBundleShortVersionString</key><string>$VER</string>
  <key>CFBundleExecutable</key><string>blobby</string>
  <key>CFBundleIconFile</key><string>icon</string>
  <key>CFBundlePackageType</key><string>APPL</string>
  <key>LSMinimumSystemVersion</key><string>11.0</string>
  <key>NSHighResolutionCapable</key><true/>
</dict></plist>
PL
  codesign --force --deep -s - "$APP"   # ad-hoc signature, required to run on Apple Silicon
  cat > "$OUT/README.txt" <<TXT
$NAME $VER for macOS 11+, Apple Silicon and Intel

Install: drag "$NAME.app" to Applications.
First start: the app is not notarised, so macOS blocks a double-click. Right-click (or Ctrl-click)
the app, choose Open, then Open again. If macOS says it is damaged, run in Terminal:
  xattr -dr com.apple.quarantine "/Applications/$NAME.app"

Updates: when a new build is out, the main menu shows UPDATE. It downloads and installs it and
restarts the game (the app has to be in a folder you can write to, e.g. Applications).

Controls:  you (left): arrow keys    second player (right): A, D, W
Online:    "Online game" opens the server browser (official servers, LAN, direct connect).
           On every server your own blob moves instantly (client-side prediction).

Settings and replays: ~/Library/Application Support/blobby
Source: https://github.com/fumeia/Team-Blobby-Volley- (GPL-2.0-or-later, based on Blobby Volley 2 1.1)
TXT
  (cd "$OUT" && ditto -c -k . "$ZIP")
  echo "built $ZIP"
}
package stable "Blobby Volley 2" eu.blobbyport.desktop "$STABLE" "$W/out" "$W/blobby-volley-2-mac.zip"
package nightly "Blobby Nightly" eu.blobbyport.nightly "$NIGHTLY nightly $BUILD" "$W/out-nightly" "$W/blobby-volley-2-nightly-mac.zip"
lipo -info "$W/out/Blobby Volley 2.app/Contents/MacOS/blobby"
