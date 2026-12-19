# Pocket Notes for Android and iOS

Follow the [mobile porting guide](../../docs/MOBILE_PORTING.md) to reuse the
screen in a native host. The [feature recipes](../../docs/MOBILE_FEATURES.md)
trace each action through the shared screen and both platform adapters.

Write Markdown in the lower pane and scroll the rendered note above it.
The [shared screen](notes_screen.cpp) mounts the same XML, DaisyUI styles
and interpreted Toad controller on both platforms. It uses the built-in
[MarkdownWidget](../../include/gUIkits/widgets/markdown_widget.h) and the
SaltsBase parser. There is no WebView, Lucid dependency or network fetch.
Code fences stay as code. The desktop chart and image extensions are excluded.

* **Save** stores one note locally as Markdown. Android keeps the existing
  private preferences key. iOS writes a protected `note.md` file. A later
  edit stays dirty when an earlier write completes. Save before leaving
  the app to keep changes across process termination.
* **Remind in 1h** requests notification permission and schedules a local
  reminder. Another request replaces the pending reminder. Delivery time
  depends on the OS. Android uses a persisted JobScheduler job with one
  stable ID. The system can start the JobService after process death or
  reboot. iOS uses a local notification request. Both open the single-note
  app and omit note content. Scheduling does not save.
* **Theme** changes both panes for the current session.

Android uses a native EditText and iOS uses UITextView for multiline input,
selection, paste and composition. Each host coalesces edits before preview
layout, limits updates in low-power mode and stops drawing while inactive.
The preview rejects sources of 1 MiB or larger. Android includes drafts up
to 65,536 UTF-16 units in saved activity state.

## Threading and background execution

The [shared runtime](../../../shared/runtime/README.md) runs Markdown parsing
and RichDoc validation on a bounded CFlow pool. Only the latest revision
can publish. The UI thread projects the immutable document into Elements
and submits GPU commands. A Java main-thread handler or the main dispatch
queue requests a frame on completion. Neither polls the worker.

Local writes share a process-wide serial executor with a bounded queue.
A late write can finish after navigation without keeping the screen alive.
The Android JobService can run on a cold start without mounting a screen.
It uses the serial executor and reports the result to JobScheduler on the
main thread. On iOS a UIKit background task covers an in-flight save until
completion or expiration. The OS may still interrupt writes. There is no
permanent background thread keeping a suspended application alive.

## Preview fonts

The Markdown preview uses the platform sans-serif or monospace face first.
For missing characters it tries the bundled Studio UI SC or Studio Code SC
subset, then the system CJK face (Noto Sans CJK on the Pixel, PingFang SC
on iOS). Both apps package the [font files and OFL notice](../fonts).
The native editor uses its platform text controls.

To add a family, register its asset or file with a distinct name before
creating the screen. List the names in priority order in the
[preview styles](src/main/assets/notes.styles.json). The gCanvas renderer
uses the same order for measurement and drawing. Android reads packaged
assets through AssetManager. iOS resolves their paths in the main bundle.
System fonts remain on the device.

## Android build and install

Use an Android SDK with platform 36, Build Tools 36.0.0, NDK 28.2.13676358, JDK 17 or newer, and Slate. The native build uses ABI-matched arm64 SDK exports for Salts Base, CMeta, Salts Utils, Toad, and gCanvas. The gCanvas SDK needs its GLES, Android EGL, and SVG packages. Point the build at the corresponding `arm64-android` vcpkg install tree.

```powershell
$env:ANDROID_HOME = $env:ANDROID_HOME.Trim('"')
slate exec android-notes -- '-Pguikits.sdkBundle=build/guikits-android/sdk' '-Pguikits.vcpkgRoot=build/guikits-android/vcpkg_installed'
adb install -r build/android-notes/pocket-notes-debug.apk
adb shell am start -n org.flexui.pocketnotes/org.guikits.pocketnotes.NotesActivity
```

The `guikits.sdkBundle` path contains `salts-base`, `cmeta`, `salts-utils`, `toad`, and `gcanvas`. The equivalent SDK environment variables are `SALTS_BASE_ROOT`, `CMETA_ROOT`, `SALTS_UTILS_ROOT`, `TOAD_ROOT`, and `GCANVAS_SDK_ROOT`. Set `GUIKITS_ANDROID_VCPKG_ROOT` to select the vcpkg tree through the environment.

Open `gUIkits/examples/android` in Android Studio and select the `pocket-notes` module. The shared Gradle Wrapper task `:pocket-notes:publishDebugApk` runs the same build as the Slate command. Gradle stages the native libraries through `slate install` for `guikits_android_notes`, then packages the Java app and assets. The build reuses `build/android-notes/debug.keystore` when it exists.

Use a gCanvas SDK built with the Android EGL fallback for devices without
4x MSAA. In the gCanvas checkout, set `ANDROID_NDK_TOOLCHAIN_DIR` and
`GCANVAS_VCPKG_INSTALLED_DIR` for arm64, then run
`slate install --preset android-sdk --components dev --prefix out/notes-android-sdk`.
When passing `guikits.sdkBundle`, place that export under its `gcanvas` directory.

## iOS device build

Use the [Telemoji iPhoneOS prerequisites](../telemoji/README.md#ios) on macOS.
Run from the gUIKits repository root.

```sh
slate exec notes-ios -- --sdk-bundle /path/to/iphoneos-sdk-exports --vcpkg-root /path/to/vcpkg_installed --gcanvas-source /path/to/gCanvas
```

The [bundle builder](../../modules/mobile/ios/build_app.py) stages the same
assets as Android into `build/ios-notes/PocketNotes.app`. Sign the device
bundle with an appropriate provisioning profile before installation.

## Verification

Run `slate test --preset release --filter test_guikits_runtime` and
`slate test --preset release --filter markdown` on the desktop.
The headless test loads the shipped assets and exercises Markdown projection,
toolbar actions, theme, replacement, limits and clearing. On a device,
type a heading, list, quote and code block. Save, change theme, rotate,
scroll, background and reopen. Verify the saved source after a cold launch.
Check permission denial and tap a delivered reminder with the app closed.

To exercise Android cold delivery on a test emulator, tap **Remind in 1h**,
allow notifications and press Home. Use the following shell commands to
remove the cached process and force the pending job without waiting an hour.

```sh
adb shell am kill org.flexui.pocketnotes
adb shell cmd jobscheduler run -f org.flexui.pocketnotes 1
```

Check that the notification appears without an Activity. Tapping it should
restore the saved Markdown. A force-stop explicitly cancels scheduled work.
