# Telemoji mobile builds

See the [mobile porting guide](../../docs/MOBILE_PORTING.md) for the shared
presentation adapters and [feature recipes](../../docs/MOBILE_FEATURES.md)
for native input, font fallback and background work in Pocket Notes.

Telemoji’s `android` and `ios` Slate submodules share the chat model, responsive gUIkits view, settings, and bundled demo conversations. Messages and replies are simulated locally.

The call screen is a preview. [Audio and video capabilities](../../docs/MEDIA_CAPABILITIES.md)
depend on the target and host. Desktop builds and mobile builds without
the audio SDK report unavailable when the microphone is tapped.

Tap the paperclip in a conversation to open the
[bottom sheet](../../docs/MOBILE_FEATURES.md#present-a-bottom-sheet).
By default, **Photo**, **Camera** and **File** open system UI. Selecting a file or
confirming a shot adds it to the local chat. Tap the resulting card to
open the system share sheet and choose a destination. Each import is
limited to 32 MiB. The demo keeps private cache copies and does not
upload them. See [attachment handling](../../docs/MOBILE_FEATURES.md#import-and-share-an-attachment)
for permissions, cancellation and cache lifetime. The [attachment module](../../modules/mobile/ATTACHMENTS.md)
contains the C++ API and native integration steps for other applications.

**Create Poll** opens a form
with two to four options. Enter a question and at least two nonblank choices,
then tap **Send poll**. The keyboard's **Done** key only ends editing.
Drag the header down, tap outside or use Back to dismiss the sheet. Unsent
text and poll drafts stay in memory for each conversation during the session.

With [TurboMedia voice support](../../modules/mobile/voice/README.md) enabled,
tap the microphone in an empty composer and allow microphone access. Tap
the square to post the recording locally or the cross to discard it. At
30 seconds recording stops and waits for confirmation. Tap a recorded
voice note to play or stop it. Audio stays in memory during this session.

Swipe left on a chat to reveal **Pin** or **Unpin** and **Read** or
**Unread**. Tap a button to apply it. Long-press the chat for the same
options in a menu, or hold a message bubble for its message tools.
Opening the menu or revealing the buttons requests a short system haptic.
Tap outside the actions to dismiss them. Pin and unread changes apply
to the current demo session. [Gesture implementation](../../docs/MOBILE_FEATURES.md#reveal-actions-and-handle-a-long-press)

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

For the native library alone, configure the SDK environment described in the Pocket Notes instructions and run `slate build --preset android-ndk-arm64 --target guikits_android_telemoji`.

### Embedded Android camera

The optional **Telemoji Camera** build has a separate package
(`org.flexui.telemoji.camera`) and output directory. It includes the
[shared camera screen](../../modules/mobile/video/README.md#use-the-camera-as-an-attachment-screen)
and a camera permission declaration. The ordinary Telemoji APK includes
neither and keeps its system camera intent.

From the repository root with the Android [media SDK prerequisites](../../modules/mobile/media/README.md),
stage camera support and optionally add `--component audio` for voice.
Use native libraries built with the same arm64 toolchain as the app.
The combined package takes its C++ runtime from the camera NDK stage and
checks other duplicate runtimes for binary identity.

```powershell
python -B gUIkits/modules/mobile/voice/stage.py --platform android --source $TurboMedia --lib $ArchiveDir --vcpkg $AndroidTriplet --component camera --component audio --out build/telemoji-media
$env:GUIKITS_TURBOMEDIA_ROOT = (Resolve-Path build/telemoji-media).Path
& .\gUIkits\examples\android\gradlew.bat -p gUIkits/examples/android '-Ptelemoji.embeddedCamera=true' :telemoji:publishDebugApk :telemoji:assembleDebugAndroidTest :telemoji:publishReleaseBundle
adb -s $Serial install -r build/android-telemoji-camera/telemoji-debug.apk
adb -s $Serial shell am start -n org.flexui.telemoji.camera/org.guikits.telemoji.TelemojiActivity
```

In a conversation open the paperclip and choose **Camera**. Tap **Preview**
to frame a shot, then **Take photo**. **Retake** replaces the pending JPEG.
**Use photo** adds the original JPEG to the local conversation. **Clear**
discards the preview and **Cancel** returns without a message. The camera
and review use separate sessions. The embedded screen has no RAW, HDR,
file export or automatic sharing controls.

The [device test](android/app/src/cameraTest/java/org/guikits/preview/AttachmentCameraTest.java)
launches from Telemoji with a separate result code. It tests a synthetic JPEG,
retake, stale callbacks, cancellation, write retry, duplicate confirmation,
byte identity and thumbnail generation. The test also measures native views
at four simulated viewport sizes with asymmetric insets and 100% and 160%
fonts. It checks button colors and touch targets without changing device settings.
It does not create a chat message, access a camera or launch another app.

```powershell
adb -s $Serial install -r -t build/android-telemoji-camera/gradle/app/outputs/apk/androidTest/debug/telemoji-debug-androidTest.apk
adb -s $Serial shell am instrument -w org.flexui.telemoji.camera.test/org.guikits.preview.AttachmentCameraTest
```

### Navigation test

Use a phone with a compact viewport. The test requests portrait orientation
for its Activity and rejects size changes during screenshot comparisons.
The separate `.soak` build
runs the real Activity and calls its back handler directly. PixelCopy
samples the list, conversation, quarter drag, half drag, cancellation and
completed return. It compares the half drag against a fresh draw, allowing
one 8-bit step per channel in at most 0.1% of pixels for rasterization
rounding. The test skips the intermediate movement assertion when system
animations are disabled. Use a device without a pre-existing
`org.flexui.telemoji.soak` install.

```powershell
& ./gUIkits/examples/android/gradlew.bat -p gUIkits/examples/android :telemoji:assembleSoak `
  '-Pguikits.sdkBundle=build/guikits-android/sdk' '-Pguikits.vcpkgRoot=build/guikits-android/vcpkg_installed'
adb install build/android-telemoji/gradle/app/outputs/apk/soak/telemoji-soak.apk
adb shell am instrument -w -e sheets true -e attachments true -e actions true -e scroll true org.flexui.telemoji.soak/org.guikits.telemoji.NavigationTest
adb uninstall org.flexui.telemoji.soak
```

With the [voice SDK](../../modules/mobile/voice/README.md) enabled, add
`-e voiceDenied true` to check microphone denial. The test refuses to run
if the soak package declares microphone access. It checks for visible
feedback followed by an unchanged chat. Expect `voiceDenied=PASS`.

Add `-e music true` to exercise the isolated playback service with two
seconds of generated silence. It starts, pauses, resumes, moves the task
to the background and checks completion and service destruction. This runs
last. Expect `music=PASS`. Neither the debug nor release app declares this
service. The permission check above also expects `callDenied=PASS`.

The optional `-e sheets true` check compares the attachment panel before
and after a cancelled drag, enters a poll through the input connection,
then compares Back and swipe dismissal. Expect `sheets=PASS`. With the
software keyboard enabled, `pollHeightPx` should be smaller than
`fullHeightPx`. The `sheet-keyboard.png` capture contains only the app's
resized rendering surface. Hardware keyboards can leave the height unchanged.

The optional `-e attachments true` check intercepts picker, camera and
share intents using the soak variant's activity monitor. It supplies
synthetic content through a test provider and the camera output URI.
Expect `attachments=PASS` after cancellation, thumbnail rendering and
byte-for-byte checks of the three read-only share streams. The test never
takes a photo or sends data to another app. To check system UI manually,
use a test file, dismiss the share sheet and try cancelling each picker.

The optional `-e actions true` check holds the first chat, verifies
that lifting leaves its menu open, compares swipe cancellation with Back,
and selects the unread action. Expect `rowActions=PASS`. PixelCopy verifies
the resulting frames. Check the physical haptic separately.

The optional `-e scroll true` check runs after the return to the chat list.
It sets the test surface height to 320 dp so the sample chats overflow,
then compares identical swipes ending in cancellation and release.
Expect `scroll=PASS` and `navigation=PASS`. Cancellation must leave the
list stationary. With motion enabled, release must move it farther and
settle. With motion disabled the two final positions must match.
See [canvas scrolling](../../docs/MOBILE_FEATURES.md#add-inertia-to-a-custom-canvas)
for shared Android and iOS behavior.

For a sustained drag, run this command after installing the soak APK and
before uninstalling it. It launches the test, polls the app's SurfaceFlinger
layer and writes the raw timestamps, test output and `drag.json` to a new
directory. It requires Python 3.9 or later and a device that exposes
`dumpsys SurfaceFlinger --latency`. Use a fast USB connection because
the presentation history is a rolling window. If consecutive nonempty
histories lose overlap during the sustained drag, the script keeps the raw data and
writes `capture-failure.json` instead of reporting an unreliable frame rate.
Rerun with a new output directory after other host workloads finish.
When history expires during idle time, the script reports null for
affected response probes and any median that depends on them.

```powershell
python gUIkits/examples/telemoji/android/measure_navigation.py --serial SERIAL --frames 720 --out build/navigation-720
```

`windowFps` covers the entire input interval. `fps` covers only the time
between the first and last observed presentations in that interval.
Frame gaps and response times are in milliseconds. The response estimate
uses the next observed presentation and cannot identify the displayed
content. For a manual run add `-e dragFrames 720` after `instrument -w`.
To measure repeated returns, add `--warm-trials 12` to the Python
command. The test starts each half drag on the main thread, holds it
for 160 ms and waits 500 ms after cancellation before the next trial.
It compares the last half drag with the original preview. The resulting
`warmResponsesMs` and `warmMedianMs` use the first observed presentation
after each callback. These callbacks start outside the sustained drag's
frame loop. Compare runs with the same trial count and input method.
With profiling enabled, `gesture` log entries report whether the list
and conversation needed new CPU recordings on the first moving frame.

The test sends 720 progress updates through Choreographer. Use SurfaceFlinger
presentation timestamps between `dragStartNs` and `dragEndNs` to measure
the app layer. The input count alone does not measure the display rate.
`dragInputNs` marks the first update inside the frame callback. Compare
the next presentation with this value to estimate response time. This
excludes physical input and system gesture recognition.

The test simulates a memory trim before the reference draw. With
`dragFrames` enabled it also cancels, waits for idle eviction, reports
`expiredInputNs` and compares a fresh preview with the original. Enable
the `gUIkitsFrames` DEBUG log tag before launch to trace the native frame,
page passes, submission and swap in monotonic nanoseconds. These are host
timestamps. GPU execution can continue after submission. Look for
`slide copies=`, `backdrop copies=`, `hits=` and `expired at=` in
`adb logcat -s gUIkitsFrames:D` to check reuse and release. On a cache
miss the `snapshot` entry breaks down the host time in nanoseconds.
`prepare` includes signature checks and allocation, `paint` covers
command replay and submission, and `resolve` includes the blit and
restoration of GL state.

With [profiling enabled](../../docs/MOBILE_FEATURES.md#frame-scheduling-and-measurements),
the script reads the test process's swap logs and writes `swaps.csv` when
samples are available. `begin_ns` and `canvas_ns` bracket gCanvas
presentation. `enter_ns` and `exit_ns` bracket the EGL swap. `cpu_ns`
estimates CPU consumed by the calling thread during this interval.
`present_match` indicates that the EGL display time also appeared in the
SurfaceFlinger history. Only periodic samples contribute to `swapMedianMs`.
`sampledSwapMaxMs` includes extra slow calls. For periodic samples with
confirmed layer timestamps, `swapToPresentMedianMs` and
`swapToPresentP95Ms` measure the interval from EGL swap entry to actual
presentation. This includes time spent waiting after the call returns.
Check these alongside FPS to catch an extra buffered frame. The interval
excludes input handling and rendering before swap entry.
`renderToLatchMedianMs` isolates the wait between rendering completion
and latching for samples with ordered EGL timestamps. A missing log or
unsupported timestamp does not invalidate the independent presentation
history.

The soak test also saves one row per injected update in `callbacks.csv`.
`vsync_ns` is Choreographer's frame time and `input_ns` is sampled just
before the back update. On Android 13 and later the
[preferred timeline](https://developer.android.com/reference/android/view/Choreographer.FrameTimeline)
supplies a vsync ID, deadline and expected presentation time. Older devices
write zeros for those fields. The callback's target describes input
scheduling. It does not identify the buffer that displayed that update.
`longVsyncIntervals`, `longTargetIntervals` and `longPresentIntervals` count
intervals above 1.5 times each series' median. Missing targets give a
null count. These counts can differ when the display changes refresh rate.

To compare with system composition, install the Python `perfetto` package
(tested with 0.60.0) and add `--frame-timeline` to the command above.
The device must expose [FrameTimeline](https://perfetto.dev/docs/data-sources/frametimeline)
and `trigger_perfetto`. The Python package may download Trace Processor on
first use. The script streams a device-wide FrameTimeline trace to a
temporary directory, stops its own session and removes the trace after
analysis. Only matching display records are exported in `timeline.csv`.
Run with a single active display.

Times in the CSV use monotonic nanoseconds. A match requires a unique
display frame end within 0.5 ms in both directions. Unmatched rows keep
their presentation timestamp and leave display fields blank. The script
reports the match count and fails on unstable clock offsets or no matches.
For a long gap, compare consecutive `display_expected_ns` values and
`intervening_display_frames` to see whether the trace records another
display frame between layer presentations. `displayOnTime` and
`displayJankCount` describe the matched display frames only. They cannot
establish application deadlines or diagnose a SurfaceView stall alone.

Expect `navigation=PASS`. Use `adb -s SERIAL` when several transports
are connected. The screenshots stay in the test package's private files
directory until uninstall. See [interactive back](../../docs/MOBILE_FEATURES.md#navigate-with-interactive-back)
for the shared navigation API and physical gesture checks.

## iOS

### Embedded iOS camera

The ordinary build opens the system camera. Add `--embedded-camera` to
the Telemoji command below to present the [shared JPEG controls](../../modules/mobile/include/gUIkits/mobile/camera_screen.h)
with an [AVFoundation preview](../../modules/mobile/ios/photo_controller.cpp).
The option sets `GUIKitsEmbeddedCamera` in the bundle, adds `.camera`
to the bundle ID and changes the display name to **Telemoji Camera**.
With Metal the default output is `build/ios-telemoji-metal-camera/Telemoji.app`.
Select the matching provisioning profile when signing.

```sh
python3 -B gUIkits/modules/mobile/ios/check_camera.py
slate exec telemoji-ios -- --backend metal --embedded-camera --sdk-bundle /path/to/iphoneos-sdk-exports --vcpkg-root /path/to/vcpkg_installed --gcanvas-source /path/to/gCanvas
```

Run the compile check on macOS with Xcode and its Metal tools.
`check_camera.py --bundles-only` checks the plist variants on any host.
The iPhone build and device behavior still need verification. Test
permission denial, backgrounding during authorization, rotation,
**Preview** → **Take photo** → **Retake**, cancellation and a single
**Use photo** import. Verify that the camera stops in review and in
the background, and that both the original and thumbnail display with
the correct orientation. This route supports rear SDR preview and JPEG only.

### Building the iOS app

Use an Apple Silicon Mac with Xcode and the iPhoneOS SDK, Slate, Python 3, a vcpkg tree containing `arm64-ios`, and ABI-matched **static iPhoneOS** SDK exports for Salts Base, CMeta, Salts Utils, Toad, and gCanvas. The vcpkg tree needs `vulkan-headers` and `vulkan-memory-allocator`. The gCanvas SDK must export `gcanvas_core` and `gcanvas_svg`. Supply the matching gCanvas checkout so the iOS target can compile its Vulkan backend.

UIKit presents through a `CAMetalLayer`. MoltenVK translates gCanvas’s Vulkan rendering to Metal. The Slate app workflow downloads and checksums the pinned MoltenVK 1.4.2 iPhoneOS archive on first use. You can also set `TELEMOJI_MOLTENVK_ROOT` to a directory containing the arm64 iPhoneOS `libMoltenVK.a` and its `LICENSE`. Flex numeric expressions use the interpreter on iOS. [MoltenVK iOS integration](https://github.com/KhronosGroup/MoltenVK/blob/v1.4.2/Docs/MoltenVK_Runtime_UserGuide.md)

```sh
slate exec telemoji-ios -- --sdk-bundle /path/to/iphoneos-sdk-exports --vcpkg-root /path/to/vcpkg_installed --gcanvas-source /path/to/gCanvas
```

The workflow builds the `guikits_ios_telemoji` executable and writes `build/ios-telemoji/Telemoji.app`. The bundle is unsigned. Device installation requires an Apple development signing identity and provisioning profile for the app’s bundle identifier.

For the executable alone, set `IPHONEOS_SDK_ROOT` to the result of `xcrun --sdk iphoneos --show-sdk-path`, set `GUIKITS_IOS_VCPKG_ROOT`, `TELEMOJI_GCANVAS_SOURCE_ROOT`, and `TELEMOJI_MOLTENVK_ROOT`, and point the SDK environment variables at the iPhoneOS exports. Then run `slate exec with-options -- build --preset ios-clang-arm64 --features moltenvk --target guikits_ios_telemoji`.
