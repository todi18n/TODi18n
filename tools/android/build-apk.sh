#!/bin/sh
# Builds todi18n.apk for armeabi-v7a on the laptop (nothing is compiled on the device): NDK for libmain.so + libSDL3.so, the
# SDK's javac/d8/aapt2/zipalign/apksigner for the APK. docs/ANDROID-PORT.md.
#   tools/android/build-apk.sh [BUILD_DIR]      (default ~/build/todi18n-android)
# Environment: ANDROID_SDK (~/Android/Sdk), NDK_VERSION (28.2.13676358), BUILD_TOOLS (36.0.0), PLATFORM (android-34)
set -eu
SRC=$(cd "$(dirname "$0")/../.." && pwd)
SDK=${ANDROID_SDK:-$HOME/Android/Sdk}
NDK=$SDK/ndk/${NDK_VERSION:-28.2.13676358}
BT=$SDK/build-tools/${BUILD_TOOLS:-36.0.0}
JAR=$SDK/platforms/${PLATFORM:-android-34}/android.jar
B=${1:-$HOME/build/todi18n-android}
ABI=armeabi-v7a
mkdir -p "$B"

cmake -S "$SRC" -B "$B/native" -G "Unix Makefiles" -DCMAKE_TOOLCHAIN_FILE="$NDK/build/cmake/android.toolchain.cmake" \
  -DANDROID_ABI=$ABI -DANDROID_PLATFORM=android-24 -DANDROID_ARM_NEON=ON -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_FLAGS="-ffp-contract=off"
cmake --build "$B/native" --target tod -j"$(nproc)"

SDLJAVA=$(find "$B/native/_deps/sdl3-src/android-project/app/src/main/java" -name SDLActivity.java -exec dirname {} \;)/..
rm -rf "$B/classes" "$B/apk" && mkdir -p "$B/classes" "$B/apk/lib/$ABI"
javac --release 8 -Xlint:-options -cp "$JAR" -d "$B/classes" $(find "$SDLJAVA/.." "$SRC/android/java" -name '*.java')
"$BT/d8" --release --min-api 24 --lib "$JAR" --output "$B/apk" $(find "$B/classes" -name '*.class')

STRIP=$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-strip
"$STRIP" -o "$B/apk/lib/$ABI/libmain.so" "$B/native/src/port/libmain.so"
"$STRIP" -o "$B/apk/lib/$ABI/libSDL3.so" "$(find "$B/native" -name libSDL3.so | head -1)"

"$BT/aapt2" compile --dir "$SRC/android/res" -o "$B/res.zip"   # banner and icons (tools/android/make-icons.sh)
# lang/ and scenes/ ride along as assets (TodActivity unpacks them into the external files dir). Tracked files only, without the
# developer-only icons-src and the READMEs. game/ is never bundled: it is the user's pristine install.
rm -rf "$B/assets" && mkdir -p "$B/assets"
(cd "$SRC" && git ls-files lang scenes | grep -v -e '^lang/icons-src/' -e '\.md$' | while IFS= read -r f; do mkdir -p "$B/assets/$(dirname "$f")"; cp "$f" "$B/assets/$f"; done)
"$BT/aapt2" link -o "$B/unsigned.apk" --manifest "$SRC/android/AndroidManifest.xml" -I "$JAR" -R "$B/res.zip" -A "$B/assets" --min-sdk-version 24 --target-sdk-version 29
(cd "$B/apk" && jar uf "$B/unsigned.apk" classes.dex lib)   # the JDK jar updates a zip in place (no zip tool needed)
"$BT/zipalign" -f -p 4 "$B/unsigned.apk" "$B/aligned.apk"
KS=${KEYSTORE:-$HOME/.android/todi18n-debug.keystore}   # a debug key kept outside the build dir: an update must be signed like the installed APK. Sideloaded, never published
mkdir -p "$(dirname "$KS")"
[ -f "$KS" ] || keytool -genkeypair -keystore "$KS" -storepass android -keypass android -alias debug -keyalg RSA -keysize 2048 -validity 10000 -dname "CN=todi18n debug"
"$BT/apksigner" sign --ks "$KS" --ks-pass pass:android --key-pass pass:android --out "$B/todi18n.apk" "$B/aligned.apk"
ls -l "$B/todi18n.apk"
