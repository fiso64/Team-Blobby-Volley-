#!/usr/bin/env bash
# Cross-builds the Windows game (64-bit, one exe without DLLs) on Linux with MinGW-w64 and zips it.
#   CHANNEL=nightly|stable platforms/windows/build-windows.sh [BUILD_DIR]
# Needs: mingw-w64 (posix threads: x86_64-w64-mingw32-g++-posix), cmake, ninja, zip, libboost-dev
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd); ROOT=$(cd "$HERE/../.." && pwd)
B=${1:-$ROOT/build/windows}
CHANNEL=${CHANNEL:-nightly}
. "$ROOT/platforms/version.sh"
"$ROOT/platforms/fetch-deps.sh"

cmake -S "$ROOT/platforms/desktop" -B "$B" -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_TOOLCHAIN_FILE="$ROOT/platforms/desktop/mingw64.cmake" -DCMAKE_POLICY_VERSION_MINIMUM=3.5
cmake --build "$B" --target blobby

if [ "$CHANNEL" = nightly ]; then N="Blobby Volley 2 Nightly"; ZIP=blobby-volley-2-nightly-windows.zip; VER="$NIGHTLY_VERSION nightly $BUILD"
else N="Blobby Volley 2"; ZIP=blobby-volley-2-windows.zip; VER=$STABLE_VERSION; fi
P="$B/pkg/$N"; rm -rf "$B/pkg"; mkdir -p "$P"
cp "$B/blobby/blobby.exe" "$P/Blobby Volley 2.exe"
x86_64-w64-mingw32-strip "$P/Blobby Volley 2.exe"
cp -r "$ROOT/data" "$P/data"; rm -f "$P/data/CMakeLists.txt"
cp "$ROOT/platforms/desktop/inputconfig.xml" "$P/data/inputconfig.xml"   # keyboard instead of touch
[ "$CHANNEL" = nightly ] && echo nightly > "$P/data/channel.txt"
cat > "$P/README.txt" <<TXT
$N $VER for Windows 10/11, 64-bit

Start: double-click "Blobby Volley 2.exe" (keep the data folder next to it).
Windows may warn that the app is unrecognised (it is not code-signed):
click "More info", then "Run anyway".

Controls:  you (left): arrow keys    second player (right): A, D, W
Settings and replays: %APPDATA%\\org.dk\\blobby
Source: https://github.com/fumeia/Team-Blobby-Volley- (GPL-2.0-or-later, based on Blobby Volley 2 1.1)
TXT
sed -i 's/$/\r/' "$P/README.txt"
(cd "$B/pkg" && rm -f "../$ZIP" && zip -qr "../$ZIP" "$N")
echo "built $B/$ZIP"
