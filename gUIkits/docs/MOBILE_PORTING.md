# Port a gUIkits screen to Android and iOS

Start with [Pocket Notes](../examples/android_notes/README.md) for a native
editor beside a shared Markdown preview. Use [Telemoji](../examples/telemoji/README.md)
for a C++ chat interface with local demo data, emoji and preferences.
Both examples build for ARM64. The platform hosts are source examples.
The reusable pieces are the presentation adapters, font helpers, renderer
and task runtime.

For shared Mobile UI styles, link `gUIkits_presets`, include
`<gUIkits/presets/mobile_ui.h>` and load `gUIkits::mobile_ui_style_layer()`
before the screen's own rules.

| I want to… | Start here |
| --- | --- |
| Run a screen on a phone | [Build Pocket Notes](#build-pocket-notes) |
| Try touch gestures, forms, notifications and native Tailwind layouts | [Pocket UI for Android and desktop](../examples/mobile_patterns/README.md) |
| Review interactions for maps, passes and photos | [Mobile interaction design and status](MOBILE_PATTERNS_DESIGN.md) |
| Add my own screen to a native project | [Define the shared screen](#define-the-shared-screen), then [Android](#android-host) or [iOS](#ios-host) |
| Check audio, camera, video and call support by platform | [Media capabilities and test coverage](MEDIA_CAPABILITIES.md) |
| Add a photo picker, still camera, file import or sharing | [Attachment module](../modules/mobile/ATTACHMENTS.md) |
| Add actions, Markdown, fonts, background work or reminders | [Mobile feature recipes](MOBILE_FEATURES.md) |
| Review the proposed app SDK and camera migration | [SDK design](MOBILE_SDK_DESIGN.md) and [camera session design](CAMERA_SESSION_DESIGN.md) |
| Understand planned APIs for navigation, remote push or accessibility | [Host design](MOBILE_APP_DESIGN.md) and [system event proposal](MOBILE_SYSTEM_EVENTS.md) |

## Build Pocket Notes

Run commands in the gUIKits repository root. The app lives under
`gUIkits/examples/android_notes` on **both** platforms. Use a separate SDK
bundle and vcpkg install tree for each target. A bundle contains
`salts-base`, `cmeta`, `salts-utils`, `toad` and `gcanvas`.

### Android device

Install the [Android prerequisites](../examples/android_notes/README.md#android-build-and-install).
The commands below use the example SDK layout. Change the two paths to your
ARM64 exports and the directory containing `arm64-android`.

```powershell
$env:ANDROID_HOME = $env:ANDROID_HOME.Trim('"')
slate exec android-notes -- '-Pguikits.sdkBundle=build/guikits-android/sdk' '-Pguikits.vcpkgRoot=build/guikits-android/vcpkg_installed'
adb devices -l
```

Choose the serial reported for your phone. A successful launch shows
the toolbar, preview and native text editor.

```powershell
$serial = 'YOUR_DEVICE_SERIAL'
adb -s $serial install -r build/android-notes/pocket-notes-debug.apk
adb -s $serial shell am start -W -n org.flexui.pocketnotes/org.guikits.pocketnotes.NotesActivity
```

The checked-in [Gradle module](../examples/android_notes/build.gradle.kts)
uses `org.flexui.pocketnotes` as its application ID and
`org.guikits.pocketnotes` as its Java namespace. The first part of the
launch component is the installed ID. The second part is the activity
class. If you package a side-by-side build, use its ID in launch and job
commands. Each ID has separate storage. An incompatible update signature
requires the original signing key to update in place. Uninstalling can
delete saved notes.

In Android Studio open [the shared Gradle project](../examples/android/)
and select `pocket-notes`. The task `:pocket-notes:publishDebugApk` stages
`guikits_android_notes` through Slate and packages libraries under
`lib/arm64-v8a`. See the [Android build logic](../examples/android/build.gradle.kts)
for SDK path overrides and the [Slate tools](../../tools/slates/Android.json)
for the wrapper invocation.

### iPhone device

Use macOS, Xcode, the iPhoneOS SDK and [static iPhoneOS exports](../examples/telemoji/README.md#ios).
Both iOS backends need a matching gCanvas checkout.
Replace the three paths below.

```sh
slate exec notes-ios -- --sdk-bundle /path/to/iphoneos-sdk-exports --vcpkg-root /path/to/vcpkg_installed --gcanvas-source /path/to/gCanvas
```

The default iPhoneOS build uses Vulkan with MoltenVK. To build the
experimental native Metal path, append `--backend metal` to either
`slate exec notes-ios -- ...` or `slate exec telemoji-ios -- ...`.
This selects the `metal` feature on `ios-clang-arm64` and writes
`build/ios-notes-metal` or `build/ios-telemoji-metal` without restoring
MoltenVK. Re-export the iPhoneOS `gcanvas_core` and `gcanvas_svg` packages
from the same revision as `--gcanvas-source`. The new virtual GPU timer
requires matching headers and libraries. Use the Vulkan build for custom
material assets and Gaussian layers.

The [bundle builder](../modules/mobile/ios/build_app.py) stages
`guikits_ios_notes`, app resources, fonts and licenses under
`build/ios-notes/PocketNotes.app`. This is an unsigned device bundle.
Use your development signing identity and a provisioning profile matching
the [bundle identifier](../examples/android_notes/ios/Info.plist) before
installing. The example has no simulator target.

## Define the shared screen

Use `gUIkits_platform` in the native entry point. It selects a static desktop
host with a shared UI core, Android EGL with a static core, or the iOS
presentation backend with a static core. Within this source tree, a scripted
screen can depend on `gUIkits_app_toad` without pulling in a window. The
mobile Toad adapter links statically. The Toad interpreter is still external.
When migrating an existing iOS build, use an empty output directory so
previously staged dynamic libraries stay out of the new app bundle.

Slate fixes the library kind before applying variants. After changing the
core or Toad target in `gUIkits/module.json`, run
`python tools/slate/mobile_libraries.py` to regenerate the mobile targets.
CI checks that both sets of targets use the same sources.

1. Start from [the shared screen interface](../examples/android_notes/notes_screen.h)
   and [implementation](../examples/android_notes/notes_screen.cpp). Keep
   app state, UI bindings and actions in C++. Keep windows, input methods,
   storage locations and permissions in the native host.
2. In the [Slate module](../examples/android_notes/module.json), follow
   `guikits_notes_screen` for the static library. Link it to a headless
   desktop test and each platform entry point. The screen uses
   `gUIkits_app_toad`, `guikits_runtime` and the DaisyUI styles.
3. Build the Element tree once per screen. Pocket Notes passes the renderer
   to `DesktopApplicationBuilder` and selects the Toad interpreter. Its
   native host owns the event loop. Supply the same [XML, styles and
   controller](../examples/android_notes/src/main/assets/) on each platform.
4. Send owned input values to the screen and return actions to the host.
   Mark the Box dirty after a visible change and request a frame. A worker
   wake must schedule work on the owner thread even if the Box was clean.
   The pending result is consumed inside `Screen::draw()`.
5. Keep the context alive until the renderer and screen are released.
   For a new app in this workspace, register the module in
   [gUIkits/module.json](../module.json). The example packaging scripts
   enumerate their apps explicitly. Either add the new Gradle project and
   app mapping or package the libraries in your existing native project.
   The iOS bundle builder also has an explicit app list and resource rules.

## Android host

Follow [NotesActivity.java](../examples/android_notes/src/main/java/org/guikits/pocketnotes/NotesActivity.java),
[notes_host.cpp](../examples/android_notes/notes_host.cpp) and
[AndroidPresentation](../modules/mobile/android_presentation.h).
The JNI library gets `guikits_android_presentation` through `gUIkits_platform`. Java loads the Slate
target name without the `lib` prefix or `.so` extension.

| Callback | Work on the view thread |
| --- | --- |
| `onCreate` | Read assets, create the native host and retain its handle. Keep the Java class name and exported JNI entry points in sync. |
| `surfaceCreated` | Obtain the window and call `presentation.attach(window, density, profile)`. Register fonts and construct the screen on first attach. Resize its Box and request a frame. |
| `surfaceChanged` | Call `presentation.change` with the current window, density and pixel dimensions. Use view-local coordinates divided by density for taps and scroll distances. |
| `onResume` / `onPause` | Update active state independently of surface availability. Schedule callbacks only when active and attached. |
| `Choreographer` callback | Pass `hz` and the elapsed time between adjacent requested callbacks in seconds to `presentation.render(hz, elapsed, draw)`. Use zero after idle. The draw callback returns true for a submitted frame and the host presents it once. |
| `surfaceDestroyed` | Pause the screen and call `presentation.detach()` before returning. Keep the screen for a replacement surface. |
| `onDestroy` | Remove callbacks, detach any remaining surface, destroy the native host once and clear its handle. |

A surface replacement can reuse the EGL context. A lost context requires
recreating GPU resources and registering fonts again. Keep recoverable
content outside the surface. The gCanvas checkout documents this boundary
in `gcanvas/src/platform/README.md`.

## iOS host

Use the [Objective-C++ controller](../examples/android_notes/ios/ios_host.cpp)
and [Metal adapter](../modules/mobile/ios/metal_surface.h). The target
gets `guikits_ios_presentation` through `gUIkits_platform` and builds its host with Objective-C++ and ARC.

1. Let a UIKit view own the `CAMetalLayer` for the lifetime of the canvas.
   Pass it to `gUIkits::mobile::create_ios_context(layer, metrics)`.
   Both builds use the same view, renderer, input handling and frame clock.
2. Use view bounds in points for the Box. Round bounds multiplied by
   `contentScaleFactor` for the drawable and framebuffer sizes. Skip
   zero-sized views. Refresh both metrics when layout changes.
3. On the first active draw create the context and renderer, register
   fonts, then create the screen. Use `CADisplayLink` to service requested
   frames. Pass its timestamp and the system motion preference to
   `Screen::draw()`. Call `present_frame()` only when it returns true.
   Follow the [motion recipe](MOBILE_FEATURES.md#animate-a-mobile-screen)
   to keep the clock running until the final frame.
4. On scene deactivation or loss of protected data, cover the content,
   stop the display link and pause the screen. On activation check data
   availability before reading the note. Request a new frame before
   removing the cover. Disconnect observers when releasing the scene.

## Verify a port

```sh
slate test --preset native --filter test_pocket_notes_markdown
slate test --preset native --filter test_guikits_runtime
slate test --preset native --filter test_style_engine
slate test --preset native --filter test_gcanvas_renderer
```

The [headless test](../examples/android_notes/notes_screen_test.cpp)
mounts the shipped assets without a GPU. It checks application behavior.
On a device, run the [feature checks](MOBILE_FEATURES.md#device-checks)
to verify the native editor, real fonts, presentation and OS services.
