#!/usr/bin/env bash
# Downloads the libraries for the Windows, macOS and Android builds (pinned by SHA-256)
# into platforms/deps. The Linux build uses the system libraries instead.
#   platforms/fetch-deps.sh
# Boost (headers only) is taken from the system: BOOST_INCLUDE=/path/that/contains/boost
# (default: /usr/include, or Homebrew's boost on macOS).
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
D=$HERE/deps
mkdir -p "$D/dl"
cd "$D"
sha() { if command -v sha256sum >/dev/null; then sha256sum "$@"; else shasum -a 256 "$@"; fi; }
get() { # url sha256 file
  [ -f "dl/$3" ] || curl -fsSL -o "dl/$3" "$1"
  echo "$2  dl/$3" | sha -c - >/dev/null || { echo "checksum mismatch: $3"; exit 1; }
}
get https://github.com/libsdl-org/SDL/releases/download/release-2.32.10/SDL2-2.32.10.tar.gz 5f5993c530f084535c65a6879e9b26ad441169b3e25d789d83287040a9ca5165 sdl.tar.gz
get https://deb.debian.org/debian/pool/main/libp/libphysfs/libphysfs_3.2.0.orig.tar.gz c0e718a1f5ba464570a383c12771879aeddb5dabcc3385acc5f14a4c26b93301 physfs.tar.gz
get https://deb.debian.org/debian/pool/main/l/lua5.3/lua5.3_5.3.6.orig.tar.gz fc5fd69bb8736323f026672b1b7235da613d7177e72558893a0bdcd320466d60 lua.tar.gz
get https://deb.debian.org/debian/pool/main/t/tinyxml2/tinyxml2_9.0.0+dfsg.orig.tar.xz 96510f47a5db537f70dff3e83dd71fd2180cbba4aa76c589a549467e7f34bc9b tinyxml2.tar.xz
[ -d SDL2-2.32.10 ] || tar -xzf dl/sdl.tar.gz
[ -d icculus-physfs-eb3383b ] || tar -xzf dl/physfs.tar.gz
if [ ! -d lua-5.3.6 ]; then tar -xzf dl/lua.tar.gz; mv lua-5.3.6?* lua-5.3.6 2>/dev/null || true; fi
if [ ! -d tinyxml2-9.0.0 ]; then
  tar -xJf dl/tinyxml2.tar.xz
  ls -d tinyxml2* | grep -qx tinyxml2-9.0.0 || mv "$(ls -d tinyxml2*/ | head -1)" tinyxml2-9.0.0
fi
# Boost headers: deps/boost_inc/boost -> system boost
if [ -z "${BOOST_INCLUDE:-}" ]; then
  if command -v brew >/dev/null && [ -d "$(brew --prefix boost 2>/dev/null)/include/boost" ]; then
    BOOST_INCLUDE=$(brew --prefix boost)/include
  else
    BOOST_INCLUDE=/usr/include
  fi
fi
[ -d "$BOOST_INCLUDE/boost" ] || { echo "Boost headers not found in $BOOST_INCLUDE (set BOOST_INCLUDE)"; exit 1; }
mkdir -p boost_inc && ln -sfn "$BOOST_INCLUDE/boost" boost_inc/boost
echo "dependencies ready in $D"
