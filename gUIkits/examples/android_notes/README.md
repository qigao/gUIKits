# gUIkits Pocket Notes for Android

Pocket Notes renders `notes.xml` and `notes.styles.json` with gUIkits and DaisyUI. The bundled `notes.toad` controller handles the theme switch and Save action. Android supplies the surface, touch scrolling, system keyboard, and local storage. Rotating the activity or recreating its surface keeps the gUIkits application instance alive.

## Build and install

Use an Android SDK with platform 36, Build Tools 36.0.0, NDK 28.2.13676358, JDK 17 or newer, and Slate. The native build uses ABI-matched arm64 SDK exports for Salts Base, CMeta, Salts Utils, Toad, and gCanvas. The gCanvas SDK needs its GLES, Android EGL, and SVG packages. Point the build at the corresponding `arm64-android` vcpkg install tree.

```powershell
$env:ANDROID_HOME = $env:ANDROID_HOME.Trim('"')
slate exec android-notes -- '-Pguikits.sdkBundle=build/guikits-android/sdk' '-Pguikits.vcpkgRoot=build/guikits-android/vcpkg_installed'
adb install -r build/android-notes/pocket-notes-debug.apk
adb shell am start -n org.flexui.pocketnotes/org.guikits.pocketnotes.NotesActivity
```

The `guikits.sdkBundle` path contains `salts-base`, `cmeta`, `salts-utils`, `toad`, and `gcanvas`. The equivalent SDK environment variables are `SALTS_BASE_ROOT`, `CMETA_ROOT`, `SALTS_UTILS_ROOT`, `TOAD_ROOT`, and `GCANVAS_SDK_ROOT`. Set `GUIKITS_ANDROID_VCPKG_ROOT` to select the vcpkg tree through the environment.

Open `gUIkits/examples/android` in Android Studio and select the `pocket-notes` module. The shared Gradle Wrapper task `:pocket-notes:publishDebugApk` runs the same build as the Slate command. Gradle stages the native libraries through `slate install` for `guikits_android_notes`, then packages the Java app and assets. The build reuses `build/android-notes/debug.keystore` when it exists.
