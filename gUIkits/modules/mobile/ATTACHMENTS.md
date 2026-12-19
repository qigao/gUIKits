# Mobile attachments

Use one [Attachments](include/gUIkits/mobile/attachments.h) session per native host.
The C++17 header has no renderer or application dependencies. In this repository,
depend on `guikits_mobile_attachments` from shared code. Add the platform target
below to the native host. Use the UI thread for every session call and keep the
session alive until the adapter is closed.

## Request a file and share it

```cpp
#include <gUIkits/mobile/attachments.h>

struct ImportScreen {
  using Request = gUIkits::mobile::AttachmentRequest;
  using Result = gUIkits::mobile::AttachmentResult;

  gUIkits::mobile::Attachments files;
  int file_id = 0;
  std::string path, error;

  bool choose(Request::Kind source) {
    return files.pick(source, [this](const Request &request, const Result &result) {
      error = result.error;
      if (!error.empty() || result.name.empty()) return false;
      path = result.path;
      file_id = request.file_id;
      return true;
    });
  }

  bool share() {
    return files.share(file_id, [this](const Request &, const Result &result) {
      error = result.error;
      return error.empty();
    });
  }
};
```

Call `choose(Request::Photo)`, `choose(Request::Camera)` or
`choose(Request::Document)` from a UI action. A true return means a request
is queued. Dispatch it through the native adapter after handling that action.
If a callback queues more work, dispatch again after the callback returns.
A session accepts one operation at a time. Call `files.cancel()` before a
captured screen goes away. This invalidates the callback and discards any
late import. It does not force a system picker to close.

* An empty import name with no error indicates cancellation. Return false
  to discard an imported copy. On success, `result.path` names the private
  copy, `result.preview` is a PNG thumbnail path for images, and
  `result.bytes` gives the file size. Copy result values out of the callback.
* Use `request.file_id` for future shares in this session. Each share gets a
  fresh operation ID. A successful share result means the system chooser
  was presented. The user selects a recipient and may still cancel.
* Imports are limited to 32 MiB. A worker copies files and generates 160 × 160
  previews. The adapter checks for cache folders older than 24 hours at
  initialization. Cache files can be evicted earlier. For long-term use,
  copy the file to application storage and handle a missing cache entry.

## Android

The [Android library](android/attachments/build.gradle.kts) supplies the Java
adapter, its scoped FileProvider and the XML paths. Add the project to Gradle
settings and depend on it only in applications that use attachments.

```kotlin
// settings.gradle.kts, relative to the examples/android project
include(":guikits-attachments")
project(":guikits-attachments").projectDir = file("../../modules/mobile/android/attachments")
```

```kotlin
// Application build.gradle.kts
dependencies {
    implementation(project(":guikits-attachments"))
}
```

The example root declares the Android library plugin. A custom application
build type can use `matchingFallbacks += "debug"` or the release equivalent.
When consuming the raw AAR instead of a Gradle project, also declare
`androidx.core:core:1.15.0`. The JNI adapter is built separately.

1. Link `guikits_android_attachments` into your loaded JNI library. Outside
   Slate, compile [android_attachments.cpp](android_attachments.cpp) with
   the NDK or link the packaged arm64 archive. Add both the module root
   and its `include` directory to the header search path. For example, run
   this from the extracted package with the NDK toolchain on PATH and
   your JNI getter in `bridge.cpp`.

   ```sh
   clang++ --target=aarch64-linux-android26 -std=c++17 -shared -fPIC -I. -Iinclude \
     -Wl,--no-undefined -Wl,-z,max-page-size=16384 bridge.cpp \
     prebuilt/android/arm64-v8a/libguikits_android_attachments.a -o libexample.so
   ```
2. Include `<android_attachments.h>` and return
   `gUIkits::mobile::android_attachment_session(screen.files)` from your
   host's JNI getter. The returned handle borrows the C++ object.
3. Create `new org.guikits.mobile.Attachments(activity, handle, requestCode, redraw)`
   on the main thread. Choose a free 16-bit activity request code. Keep this
   adapter through surface recreation. The `Runnable` requests a frame.
4. Call `adapter.dispatch()` after an action. Forward results through
   `adapter.onActivityResult(requestCode, resultCode, data)` and delegate
   unhandled codes to the superclass. Call `adapter.close()` before releasing
   the native session.

The provider authority is `${applicationId}.guikits.attachments`. Camera
capture grants access to one output URI. Sharing grants read access to the
selected file. The library requests no broad storage permissions.

## iOS

Link `guikits_ios_attachments` from an Objective-C++ target with ARC.
Outside Slate, compile [ios_attachments.cpp](ios/ios_attachments.cpp) as
Objective-C++17 with ARC. Add `include` and `ios` to the header search
path and link UIKit, PhotosUI, UniformTypeIdentifiers,
ImageIO and AVFoundation. The example targets iOS 15 or later. Add a
user-facing `NSCameraUsageDescription` to Info.plist when offering the camera.

Include `<ios_attachments.h>` and retain one `GUIKitsAttachments` per
controller. Initialize it with `initWithHost:completion:`. Capture the
controller weakly. Return NO when the session has been destroyed. Otherwise
call `files.finish(result)`, request a redraw and return its acceptance value.
After each UI action, dispatch outstanding work on the main thread.

```objc
const auto request = files.take_request();
if (request.id) [adapter start:request];
```

## Verify a port

Run `slate test --preset release --filter test_guikits_mobile_attachments`.
The [standalone test](tests/attachments_test.cpp) simulates both sides of
the interface. It covers invalid requests, stale results, cancellation,
errors, repeated sharing and submitting new work from a completion.
On device verify that cancellation preserves the screen, cache eviction
reports an error, and sharing opens the chooser for the original file.
