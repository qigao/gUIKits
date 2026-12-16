# Telemoji mobile builds

Telemoji’s `android` and `ios` Slate submodules share the chat model, responsive gUIkits view, settings, and bundled demo conversations. Messages and replies are simulated locally.

Open **Settings** from the gear in the Chats header. The panel saves theme, large emoji, and demo reply preferences to the local app data directory. Emoji status changes from the profile button are saved there as well.

Both package builds use Python’s `fonttools` and `Pillow` to prepare the [Noto color bitmap font](https://github.com/googlefonts/noto-emoji/tree/99701e07d3d1fe1bdbcdb14964547f0fd592966f/2D/fonts) for gCanvas. Install them with `python -m pip install fonttools Pillow`.

## Android

Use JDK 17 or newer, Android SDK platform 36, Build Tools 36.0.0, NDK 28.2.13676358, and the arm64 Slate SDK exports and vcpkg tree described in the [Pocket Notes build instructions](../android_notes/README.md). The checked-in Gradle Wrapper pins Gradle 9.5.0 and uses Android Gradle Plugin 9.3.3.

```powershell
$env:ANDROID_HOME = $env:ANDROID_HOME.Trim('"')
slate exec telemoji-android -- '-Pguikits.sdkBundle=build/guikits-android/sdk' '-Pguikits.vcpkgRoot=build/guikits-android/vcpkg_installed'
adb install -r build/android-telemoji/telemoji-debug.apk
adb shell am start -n org.flexui.telemoji/org.guikits.telemoji.TelemojiActivity
```

Gradle compiles Java and Kotlin in `android/app/src/main/`, prepares assets, and packages the app. For each variant, its JNI staging task calls `slate install` for `guikits_android_telemoji` and registers the resulting `arm64-v8a` libraries with the Android Gradle Plugin. Add C++ translation units and dependencies in `android/module.json` or in the shared Telemoji Slate module.

Android renders with gCanvas GLES 3 over EGL. The APK declares GLES 3 as a device requirement.

Open `gUIkits/examples/android` in Android Studio and select the `telemoji` module, or run the shared Gradle Wrapper directly. From the repo root, use an unquoted Android SDK path in `ANDROID_HOME` and run:

```powershell
$env:ANDROID_HOME = $env:ANDROID_HOME.Trim('"')
& .\gUIkits\examples\android\gradlew.bat -p gUIkits/examples/android :telemoji:publishDebugApk `
  '-Pguikits.sdkBundle=build/guikits-android/sdk' '-Pguikits.vcpkgRoot=build/guikits-android/vcpkg_installed'
```

On macOS or Linux, use `sh gUIkits/examples/android/gradlew` with the same arguments. Gradle property paths are relative to the repo root. Both commands write `build/android-telemoji/telemoji-debug.apk` and reuse `build/android-telemoji/debug.keystore` when it exists. Use `:telemoji:bundleRelease` for a release AAB and configure release signing separately.

For the native library alone, configure the SDK environment described in the Pocket Notes instructions and run `slate build --preset telemoji-android --target guikits_android_telemoji`.

## iOS

Use an Apple Silicon Mac with Xcode and the iPhoneOS SDK, Slate, Python 3, a vcpkg tree containing `arm64-ios`, and ABI-matched **static iPhoneOS** SDK exports for Salts Base, CMeta, Salts Utils, Toad, and gCanvas. The vcpkg tree needs `vulkan-headers` and `vulkan-memory-allocator`. The gCanvas SDK must export `gcanvas_core` and `gcanvas_svg`. Supply the matching gCanvas checkout so the iOS target can compile its Vulkan backend.

UIKit presents through a `CAMetalLayer`. MoltenVK translates gCanvas’s Vulkan rendering to Metal. The Slate app workflow downloads and checksums the pinned MoltenVK 1.4.2 iPhoneOS archive on first use. You can also set `TELEMOJI_MOLTENVK_ROOT` to a directory containing the arm64 iPhoneOS `libMoltenVK.a` and its `LICENSE`. Flex numeric expressions use the interpreter on iOS. [MoltenVK iOS integration](https://github.com/KhronosGroup/MoltenVK/blob/v1.4.2/Docs/MoltenVK_Runtime_UserGuide.md)

```sh
slate exec telemoji-ios -- --sdk-bundle /path/to/iphoneos-sdk-exports --vcpkg-root /path/to/vcpkg_installed --gcanvas-source /path/to/gCanvas
```

The workflow builds the `guikits_ios_telemoji` executable and writes `build/ios-telemoji/Telemoji.app`. The bundle is unsigned. Device installation requires an Apple development signing identity and provisioning profile for the app’s bundle identifier.

For the executable alone, set `IPHONEOS_SDK_ROOT` to the result of `xcrun --sdk iphoneos --show-sdk-path`, set `GUIKITS_IOS_VCPKG_ROOT`, `TELEMOJI_GCANVAS_SOURCE_ROOT`, and `TELEMOJI_MOLTENVK_ROOT`, and point the SDK environment variables at the iPhoneOS exports. Then run `slate build --preset telemoji-ios --target guikits_ios_telemoji`.
