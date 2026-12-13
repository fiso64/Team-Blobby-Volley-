#!/usr/bin/env bash
# Builds the Android APK (arm64-v8a phones, x86_64 emulators) without Gradle.
#   CHANNEL=nightly|stable platforms/android/build-android.sh [BUILD_DIR]
# Needs: Android SDK with build-tools 35.0.0, platform android-34, NDK r26 (26.3.11579264),
#        a JDK (javac, jar, keytool), cmake, ninja, zip, Boost headers (libboost-dev).
# Environment:
#   ANDROID_HOME   SDK folder (default /opt/android-sdk)
#   KEYSTORE       keystore to sign with; KEYSTORE_PASS its password, KEY_ALIAS optional.
#                  Without KEYSTORE a local debug key is made in BUILD_DIR/debug.keystore.
#                  An installed app only accepts updates signed with the same key.
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd); ROOT=$(cd "$HERE/../.." && pwd)
B=${1:-$ROOT/build/android}; mkdir -p "$B"; B=$(cd "$B" && pwd)
CHANNEL=${CHANNEL:-nightly}
SDK=${ANDROID_HOME:-/opt/android-sdk}
NDK=${ANDROID_NDK:-$SDK/ndk/26.3.11579264}
BT=$SDK/build-tools/35.0.0
JAR=$SDK/platforms/android-34/android.jar
STRIP=$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-strip
. "$ROOT/platforms/version.sh"
"$ROOT/platforms/fetch-deps.sh"
SDL=$ROOT/platforms/deps/SDL2-2.32.10

for abi in arm64-v8a x86_64; do
  cmake -S "$HERE" -B "$B/$abi" -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_TOOLCHAIN_FILE="$NDK/build/cmake/android.toolchain.cmake" \
    -DANDROID_ABI=$abi -DANDROID_PLATFORM=android-21 -DCMAKE_POLICY_VERSION_MINIMUM=3.5
  cmake --build "$B/$abi" --target blobby SDL2
done

O=$B/apk; rm -rf "$O"; mkdir -p "$O/c" "$O/cls" "$O/dex" "$O/stage/lib/arm64-v8a" "$O/stage/lib/x86_64" "$O/java"
# nightly: separate app (own package name), installs next to the stable one
if [ "$CHANNEL" = nightly ]; then
  sed -e 's/package="eu.blobbyport"/package="eu.blobbyport.nightly"/' -e 's/android:label="Blobby Volley 2"/android:label="Blobby Nightly"/' \
      -e "s/android:versionCode=\"[0-9]*\"/android:versionCode=\"$BUILD\"/" \
      -e "s/android:versionName=\"[^\"]*\"/android:versionName=\"$NIGHTLY_VERSION-nightly.$BUILD\"/" "$HERE/AndroidManifest.xml" > "$O/AndroidManifest.xml"
  OUT=blobby-volley-2-nightly.apk
else
  sed -e "s/android:versionCode=\"[0-9]*\"/android:versionCode=\"$BUILD\"/" \
      -e "s/android:versionName=\"[^\"]*\"/android:versionName=\"$STABLE_VERSION\"/" "$HERE/AndroidManifest.xml" > "$O/AndroidManifest.xml"
  OUT=blobby-volley-2.apk
fi
# Java: SDL's activity classes plus BlobbyActivity
cp -r "$SDL/android-project/app/src/main/java/." "$O/java/"
cp -r "$HERE/java/." "$O/java/"
"$BT/aapt2" compile --dir "$HERE/res" -o "$O/c/res.zip"
"$BT/aapt2" link -o "$O/base.apk" -I "$JAR" --manifest "$O/AndroidManifest.xml" "$O/c/res.zip" --java "$O/gen" --min-sdk-version 21 --target-sdk-version 34
javac -nowarn --release 8 -cp "$JAR" -d "$O/cls" $(find "$O/java" "$O/gen" -name '*.java') 2>&1 | grep -v -e Picked -e '^Note:' || true
(cd "$O/cls" && jar cf ../classes.jar .)
"$BT/d8" --release --min-api 21 --lib "$JAR" --output "$O/dex" "$O/classes.jar"
for abi in arm64-v8a x86_64; do
  cp "$B/$abi/sdl2/libSDL2.so" "$B/$abi/blobby/libblobby.so" "$O/stage/lib/$abi/"
done
"$STRIP" --strip-unneeded "$O"/stage/lib/*/*.so
# game data at the APK root: PhysFS mounts the APK itself as the data archive
D=$ROOT/data
for d in gfx sounds scripts backgrounds rules; do cp -r "$D/$d" "$O/stage/"; done
cp "$D"/*.xml "$D"/*.lua "$D/Icon.bmp" "$O/stage/"
[ "$CHANNEL" = nightly ] && echo nightly > "$O/stage/channel.txt"
cp "$O/base.apk" "$O/u.apk"
(cd "$O/dex" && zip -q ../u.apk classes.dex)
(cd "$O/stage" && zip -qr ../u.apk .)
"$BT/zipalign" -f -p 4 "$O/u.apk" "$O/a.apk"
if [ -z "${KEYSTORE:-}" ]; then
  KEYSTORE=$B/debug.keystore; KEYSTORE_PASS=android; KEY_ALIAS=androiddebugkey
  [ -f "$KEYSTORE" ] || keytool -genkeypair -keystore "$KEYSTORE" -storepass android -keypass android \
    -alias androiddebugkey -keyalg RSA -keysize 2048 -validity 10000 -dname "CN=Android Debug" 2>&1 | grep -v Picked || true
  echo "signing with a local debug key ($KEYSTORE)"
fi
: "${KEYSTORE_PASS:?set KEYSTORE_PASS for $KEYSTORE}"
ALIAS_ARG=(); [ -n "${KEY_ALIAS:-}" ] && ALIAS_ARG=(--ks-key-alias "$KEY_ALIAS")
KSPASS=$KEYSTORE_PASS "$BT/apksigner" sign --ks "$KEYSTORE" --ks-pass env:KSPASS "${ALIAS_ARG[@]}" --out "$B/$OUT" "$O/a.apk"
"$BT/apksigner" verify "$B/$OUT" && echo "built $B/$OUT"
