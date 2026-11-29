#!/usr/bin/env bash
# Build the real native lifecycle application with the Android SDK/NDK only.
# No AGP, Gradle, Maven resolution, generated consumer or retry path.
set -euo pipefail

project="$PWD/shared/gcanvas/tests/android/app/src/main"
build="$PWD/build/android-lifecycle"
sdk="$ANDROID_SDK_ROOT"
tools="$sdk/build-tools/36.0.0"
platform="$sdk/platforms/android-35/android.jar"
cmake="$sdk/cmake/3.22.1/bin/cmake"
ndk="$sdk/ndk/28.2.13676358"
mkdir -p "$build/classes" "$build/apk/lib/x86_64" "$build/apk"

"$cmake" -S "$project/cpp" -B "$build/native" -G Ninja \
  "-DCMAKE_TOOLCHAIN_FILE=$ndk/build/cmake/android.toolchain.cmake" \
  "-DCMAKE_MAKE_PROGRAM=$sdk/cmake/3.22.1/bin/ninja" \
  -DANDROID_ABI=x86_64 -DANDROID_PLATFORM=android-26 -DANDROID_STL=c++_static \
  -DCMAKE_BUILD_TYPE=Debug \
  "-DCMAKE_LIBRARY_OUTPUT_DIRECTORY=$build/apk/lib/x86_64"
"$cmake" --build "$build/native" --target gcanvas_android_lifecycle_test --parallel 2

# javac needs the Java SE lambda bootstrap declarations. Android's
# android.jar supplies platform APIs on the classpath; D8 lowers bytecode
# against the Android API level and desugars the Activity's lambdas.
javac --release 8 -classpath "$platform" \
  -d "$build/classes" \
  "$project/java/com/qigao/gcanvas/lifecycle/MainActivity.java"
jar --create --file "$build/activity.jar" -C "$build/classes" .
"$tools/d8" --min-api 26 --lib "$platform" \
  --output "$build/apk" "$build/activity.jar"

"$tools/aapt2" link -I "$platform" --manifest "$project/AndroidManifest.xml" \
  -o "$build/unsigned.apk"
(
  cd "$build/apk"
  zip -q -0 "$build/unsigned.apk" classes.dex \
    lib/x86_64/libgcanvas_android_lifecycle_test.so lib/x86_64/libsalts.so
)
"$tools/zipalign" -P 16 -f 4 "$build/unsigned.apk" "$build/aligned.apk"
keytool -genkeypair -noprompt -keystore "$build/debug.p12" \
  -storetype PKCS12 -storepass android -keypass android -alias androiddebugkey \
  -keyalg RSA -keysize 2048 -validity 365 \
  -dname "CN=gCanvas lifecycle test,O=Stun,C=US"
"$tools/apksigner" sign --ks "$build/debug.p12" --ks-key-alias androiddebugkey \
  --ks-pass pass:android --key-pass pass:android \
  --out "$build/lifecycle.apk" "$build/aligned.apk"
