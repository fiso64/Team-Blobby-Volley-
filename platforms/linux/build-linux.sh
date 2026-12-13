#!/usr/bin/env bash
# Builds the game and blobby-server for Linux (x86_64) with the system libraries and packages the
# game as a tarball that carries SDL2, PhysFS, Lua and TinyXML2 in lib/, and the team server as
# blobby-server-teams.tar.gz.
#   CHANNEL=nightly|stable platforms/linux/build-linux.sh [BUILD_DIR]
# Needs: g++, cmake, ninja, libsdl2-dev libphysfs-dev liblua5.3-dev libtinyxml2-dev libboost-dev
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd); ROOT=$(cd "$HERE/../.." && pwd)
B=${1:-$ROOT/build/linux}
CHANNEL=${CHANNEL:-nightly}
. "$ROOT/platforms/version.sh"

cmake -S "$HERE" -B "$B" -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_DISABLE_FIND_PACKAGE_OpenGL=ON -DCMAKE_BUILD_WITH_INSTALL_RPATH=ON \
  '-DCMAKE_INSTALL_RPATH=$ORIGIN/lib' -UCMAKE_EXE_LINKER_FLAGS -UCMAKE_SKIP_BUILD_RPATH
cmake --build "$B" --target blobby blobby-server team-test
# the game must find the libraries in its own lib/ folder (a raw -rpath flag lost $ORIGIN to the shell)
readelf -d "$B/blobby/blobby" | grep -q 'R.*PATH.*\$ORIGIN/lib' || { echo "RUNPATH is not \$ORIGIN/lib"; exit 1; }

if [ "$CHANNEL" = nightly ]; then N=blobby-volley-2-nightly; NAME="Blobby Nightly"; VER="$NIGHTLY_VERSION nightly $BUILD"
else N=blobby-volley-2; NAME="Blobby Volley 2"; VER=$STABLE_VERSION; fi
P=$B/pkg/$N; rm -rf "$B/pkg"; mkdir -p "$P/lib"
cp "$B/blobby/blobby" "$P/blobby-volley-2"; strip "$P/blobby-volley-2"
cp -r "$ROOT/data" "$P/data"; rm -f "$P/data/CMakeLists.txt"
cp "$ROOT/platforms/desktop/inputconfig.xml" "$P/data/inputconfig.xml"   # keyboard instead of touch
[ "$CHANNEL" = nightly ] && echo nightly > "$P/data/channel.txt"
cp "$ROOT/linux/blobby.png" "$P/icon.png"
for l in libSDL2-2.0.so.0 libphysfs.so.1 liblua5.3.so.0 libtinyxml2.so.10; do
  f=$(ldd "$P/blobby-volley-2" | awk -v l="$l" '$1 == l {print $3}')
  [ -n "$f" ] && cp -L "$f" "$P/lib/$l"
done
cat > "$P/install.sh" <<'SH'
#!/bin/sh
# Adds the game to the app menu (no root needed). Run again after moving this folder.
cd "$(dirname "$0")" && DIR="$(pwd)"
mkdir -p "$HOME/.local/share/applications"
SH
cat >> "$P/install.sh" <<SH
cat > "\$HOME/.local/share/applications/$N.desktop" <<DESK
[Desktop Entry]
Type=Application
Name=$NAME
Comment=Volleyball with blobs
Exec="\$DIR/blobby-volley-2"
Path=\$DIR
Icon=\$DIR/icon.png
Categories=Game;
DESK
echo "Added to the app menu. Start it from there, or run: \$DIR/blobby-volley-2"
SH
chmod +x "$P/install.sh"
cat > "$P/README.txt" <<TXT
$NAME $VER for Linux, 64-bit

Start:      ./blobby-volley-2        (from this folder, or anywhere)
App menu:   ./install.sh             (adds an entry with icon; no root needed)

Controls:   you (left): arrow keys    second player (right): A, D, W
Settings and replays are saved in ~/.local/share/blobby
Source: https://github.com/fumeia/Team-Blobby-Volley- (GPL-2.0-or-later, based on Blobby Volley 2 1.1)
TXT
tar -czf "$B/$N-linux.tar.gz" -C "$B/pkg" "$N"
# team server package, the layout tools/blobby-setup.sh teams-install expects
mkdir -p "$B/pkg/blobby-teams" && cp "$B/blobby/blobby-server" "$B/pkg/blobby-teams/" && strip "$B/pkg/blobby-teams/blobby-server"
tar -czf "$B/blobby-server-teams.tar.gz" -C "$B/pkg" blobby-teams
echo "built $B/$N-linux.tar.gz and $B/blobby-server-teams.tar.gz"
