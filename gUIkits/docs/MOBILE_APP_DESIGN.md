# One gUIkits screen in an Android or iOS app

For the current implementation, use the [porting guide](MOBILE_PORTING.md)
and [feature recipes](MOBILE_FEATURES.md).

**Design proposal.** Start with a reusable native host for one screen. A team
can put a shared editor inside an existing native navigation stack, or use
one host as the root of the entire app. Use the same implementation for both.
The proposed host and service names below are not shipping APIs.

The [mobile SDK design](MOBILE_SDK_DESIGN.md) specifies ownership, service
delivery and rollout. The [camera session design](CAMERA_SESSION_DESIGN.md)
applies these rules to an embedded native video layer and shared controls.

The [Pocket Notes pilot](../examples/android_notes/README.md) now has a
shared Markdown preview, platform text editors and local reminders.
The [Android presentation host](../modules/mobile/android_presentation.h)
and [iOS Metal adapter](../modules/mobile/ios/metal_surface.h) are shared
with Telemoji. The [shared task runtime](../../shared/runtime/README.md)
handles background parsing, owner-thread publication and ordered I/O.
Pocket Notes uses a persisted Android job and iOS system notifications.
The general service router remains proposed.

For [Pocket Notes](../examples/android_notes/README.md), a developer should
write the editor, validation and save behavior once. Android can put it under
a native toolbar and use its share sheet. iOS can present the same editor as
a sheet with a native Done button. Both shells can schedule a reminder and
open a note from a notification, even if the editor has never mounted.

## Where the code goes

```mermaid
flowchart TD
    A[Android Activity or Fragment] --> H[Native screen host]
    I[UIKit view controller] --> H
    H --> S[One C++ screen session per mounted view]
    S --> U[gUIkits application, Box and widgets]
    U --> R[gcanvas_renderer]
    R --> G[gCanvas context and native surface]
    N[OS callbacks, push and notification actions] --> P[Process runtime]
    P --> M[App model and persisted state]
    M --> S
    S --> C[Application services]
    C --> P
    P --> D[Native platform services]
```

| Concern | Shared app code | Android or iOS project |
| --- | --- | --- |
| Screen | C++ model, XML or widget factory, native styles, optional Toad controller | Choose where to mount it and which route owns back or dismissal |
| Data | Drafts, validation, sync and conflict policy, route IDs | Storage location, OS access, permission prompts and provider configuration |
| Interaction | Widget behavior, focus, edit transactions and semantic actions | Native touch, IME, accessibility, insets, system gestures and navigation |
| Presentation | One Element tree, computed style, layout, render commands | Native view, display clock, fonts and surface |
| System events | Account and app policy, reconciliation and pending actions | OS listeners, notification presentation, push registration and background deadlines |

Use the [system event contract](MOBILE_SYSTEM_EVENTS.md) for notifications,
push, power, lock and protected data. These events have an app lifetime.
A screen may be absent when they arrive. The companion proposal in the
gCanvas repository at `gcanvas/src/platform/README.md` covers the surface
contract and iOS SDK extraction.

### Example app layout

```text
notes/
  shared/
    note_store.cpp          Drafts, revisions and durable save results
    editor.cpp              Screen registration and actions
    editor.xml
    editor.styles.json
    editor.toad             Optional interpreted controller
    module.json             Shared C++ target and assets
  android/                  Gradle project, navigation, services and resources
  ios/                      Xcode project, navigation, services and resources
```

**Proposed application-facing API**, illustrated in pseudocode. The app
registers a factory once. Platforms pass stable values into a host and
receive typed outputs. Neither needs native pointers to widgets.

```cpp
app.screens.add("note.editor", make_note_editor);
app.services.add("notes.save", save_note);
app.services.add("notifications.schedule", platform_reminders);
app.routes.on_notification("open_note", open_authorized_note);
```

```kotlin
val editor = GuiKitsView(context, runtime)
editor.onCloseRequested = { navigator.popBackStack() }
editor.mount("note.editor", mapOf("noteId" to noteId))
```

```swift
let editor = GuiKitsViewController(runtime: runtime)
editor.onCloseRequested = { [weak self] in self?.dismiss(animated: true) }
editor.mount("note.editor", inputs: ["noteId": noteID])
```

A [Compose AndroidView](https://developer.android.com/develop/ui/compose/migrate/interoperability-apis/views-in-compose)
or [SwiftUI UIViewControllerRepresentable](https://developer.apple.com/documentation/swiftui/uiviewcontrollerrepresentable)
can wrap those same hosts. Creation mounts once, updates change inputs by
revision and disposal releases the session. Recomposition must preserve the
cursor, scroll position and unsaved draft. A different note ID requests a
route change and runs the dirty-draft policy first.

Each route declares one navigation owner. For an embedded editor, the
native stack owns navigation. The editor can consume Back to end composition
or dismiss a transient panel. For unsaved changes it requests confirmation
and completes one pending dismissal. In full-window mode the shared router
can own screen history and yield unhandled Back to the native shell.
System pickers, maps and camera views can remain native routes. They return
typed results through the same services. Avoid translating every widget
into a second platform-specific view hierarchy.

## Reuse the running applications

| Current code | Extraction |
| --- | --- |
| [Pocket Notes host](../examples/android_notes/notes_host.cpp) | Keep XML, DaisyUI styles, bindings and the interpreted Toad factory in a shared editor module. Move EGL, JNI and focus plumbing into the Android adapter. |
| [Telemoji shared app](../examples/telemoji/app.cpp) | Adapt `builder`, `attach`, `advance` and `back`. Keep the chat model and preferences outside the renderer. Retire app-specific field IDs once the common editor bridge works. |
| [Android chat host](../examples/telemoji/android/android_host.cpp) and [iOS controller](../examples/telemoji/ios/ios_host.cpp) | Extract one frame driver and viewport conversion. Keep Android SurfaceView and UIKit CAMetalLayer ownership native. |
| [Desktop window host](../modules/desktop/gcanvas_window_host.cpp) | Reuse the ordering of service delivery, controller frame and Box updates. Keep its desktop window loop separate. |
| [Application API](../include/gUIkits/application/application.h) | Reuse `DesktopApplicationBuilder` and `DesktopApplication` underneath the mobile API. Both examples already use these types. Preserve their names and public ABI. |

### One screen can be developed without a phone

The screen factory receives validated input and the app's model. It produces
a builder, a mount hook and optional advance, back and unmount hooks. A
fresh builder is created for each remount. Configure the renderer, services,
capability manifest and completion wakeup before `build()`. Supply a null
renderer for headless controller tests. Use the desktop renderer for visual
iteration and device tests for native behavior.

Pocket Notes signals Save through Toad. The native host captures a source
revision and writes the original Markdown off the UI thread. It reports
the result only for the matching revision. A newly mounted editor reads
the saved source. The pilot has a single note and a generic reminder.
For multiple notes add an account-scoped note ID to each pending action.

## Ownership contract

* **Process runtime.** Own the service catalog, app model, event storage
  and account scopes. Allow headless startup without a window, font atlas
  or GPU. Native background entry points can record work without creating
  an application screen.
* **Screen session.** Own one application generation, dispatcher, editor,
  pending input, subscription leases and frame scheduler. The UI owner
  thread is the Android main thread or iOS main thread for the first
  implementation. Keep disk, network and expensive decoding off this path.
* **Presentation.** Own the native host, gCanvas context and graphics
  renderer in that order. The application borrows its renderer. A replacement
  GPU context requires rebuilding the renderer and the application from the
  model. Never keep a pointer into an old Box. Ordinary surface suspension
  can preserve all three objects when the backend supports it.

The native boundary uses a checked session ID plus a generation. UI callbacks
also carry a surface revision when position or presentation depends on the
surface. Reject stale callbacks before dereferencing the session. Copy input
and result values across JNI and Objective-C++ boundaries, translate failures
to typed errors and keep exceptions inside C++. An app-owned operation uses
its own durable identity. A screen generation is only for delivery to that UI.

## Lifecycle and frames

Track visibility, surface readiness and application generation separately.
An active screen with a zero-sized surface cannot draw. A visible surface
does not authorize a background scene to process input.

| Transition | Action |
| --- | --- |
| First active view with positive extent | Build presentation and mount a candidate. Publish only after fonts, application and bindings succeed. Otherwise unwind and show a native retry view. |
| Resize, rotation or keyboard inset | Apply a single viewport revision, cancel incompatible captures and invalidate. Reuse the model. |
| Inactive or hidden | Immediately cover sensitive UI. Stop scheduling frames, cancel touch and reset elapsed time. Continue app-level work only within OS limits. |
| Surface detached | Invalidate its revision before releasing the view. Stop submissions synchronously. Preserve the application if presentation remains valid. |
| Active again | Resample power, permissions and privacy. Restore or rebuild presentation, drain pending updates, then force a first frame with zero delta. |
| Context lost | Retire the old UI generation and dependent GPU resources. Rebuild from persistent state on a valid surface. Bound retries and expose failure to the host. |
| Route removed | Stop new input, expire subscriptions and invalidate the session ID. Request close, cancel scoped work, quiesce producers, shut down on the owner thread and destroy in reverse ownership order. |

Use Android Choreographer and iOS CADisplayLink as native clocks. Coalesce
wakeups so a session has at most one pending frame. Request a frame for
input, changed state, reload, viewport updates, active animations, timers
or service completions. The next timer can wake a sleeping host. A static
screen should not need a continuous display callback.

1. Apply the pending viewport and validated app snapshots. Dispatch queued
   input in order via `dispatch_event`. Preserve edit and pointer boundaries.
2. Drain a bounded number of `try_dispatch_service_completion()` results
   and call [ApplicationServiceDispatcher::pump](../include/gUIkits/application_service_dispatcher.h).
   Handle blocked queues, closure and failure explicitly. A wakeup carries
   no payload and may arrive on a worker. Signal the owner without calling UI
   code. Keep the wakeup context alive until producers quiesce.
3. Run the app advance hook and `application.frame(seconds)` once. Use a
   monotonic delta clamped to 100 ms. Call `box.update_time(seconds * 1000)`.
   Stop if the application closes or changes generation during a callback.
4. If dirty, call `box.update()`. The [renderer](../../shared/graphics/src/backends/gcanvas_renderer.cpp)
   already invokes `Context::draw_frame()` from `end_frame()`. Present the
   submitted frame once. Publish changed editor and accessibility state
   even when the frame did not require painting.
5. Recheck pending work before sleeping. Keep a bounded owner-thread drain
   available for service shutdown even when no surface can draw.

## Native integration

**Viewport.** Let the shell size the host to its usable content rectangle
by default. Android converts view-local pixels to density-independent units
once. UIKit supplies points. Pass measured framebuffer pixels separately
from the logical Box viewport and scale. If an app opts into edge-to-edge
drawing, pass unconsumed safe and keyboard insets explicitly. Never subtract
an inset already applied by the parent. Use the same transform for hit
testing, caret rectangles and accessibility bounds.

**Input.** Carry pointer ID, phase, device, time and coordinates. Keep a
primary pointer for existing mouse-based widgets. Introduce an explicit
cancel path to clear capture and pressed state without activating a widget.
Reserve multi-touch for controls that declare it. Let the native parent
negotiate system back gestures and nested scrolling.

**Text.** Use an Android [InputConnection](https://developer.android.com/reference/android/view/inputmethod/InputConnection)
and a UIKit editor implementing [UITextInput](https://developer.apple.com/documentation/uikit/uitextinput).
Give each edit a field identity, focus generation, text revision, selection
and marked range. Convert native UTF-16 ranges to validated UTF-8 byte
offsets at the boundary. Keep marked text separate from committed data and
use gUIkits composition events. Reject edits for retired focus and avoid
echoing native updates back into the IME. Test CJK conversion, emoji
sequences, selection replacement, paste and hardware keyboard submission.

**Accessibility.** Derive a semantic snapshot from the live Element tree
after layout. Export stable IDs, roles, labels, values, enabled state,
bounds and actions through Android virtual accessibility nodes and UIKit
accessibility elements. Route actions back through the application. Avoid
a duplicate accessible editor when using a native IME proxy. Test TalkBack,
VoiceOver, large text, reduced motion and focus order on actual devices.

## Delivery and migration

All target names in the first column are proposed. Keep app-specific
identifiers, icons, entitlements, signing and provider configuration in
the native project.

| Proposed deliverable | First implementation |
| --- | --- |
| `guikits_mobile` | C++17 session, event policy and frame driver in `gUIkits/modules/mobile`. Keep the process event path usable without linking a UI instance. |
| `guikits_android_host` | Android library with a View, lifecycle adapter and JNI bindings. Reuse Gradle and Slate per-ABI staging from [Pocket Notes](../examples/android_notes/README.md). Make FCM an optional dependency. |
| `guikits_ios_host` | UIKit controller, Objective-C++ boundary and optional SwiftUI wrapper. Start with the existing [Telemoji device workflow](../examples/telemoji/README.md). Package an XCFramework after the device and simulator slices each pass. |
| gCanvas mobile SDK | Keep Android EGL/GLES. Move the Metal surface adapter and Vulkan/MoltenVK packaging into gCanvas. Remove the [mobile module's backend source list](../modules/mobile/ios/module.json) after a clean consumer builds against exported packages. |
| App templates | A shared Notes module plus two small native projects. Support a full-window app and an embedded screen using the same factory. |

### Rollout gates

Use the [SDK migration order](MOBILE_SDK_DESIGN.md#migration-and-release-gates)
across repositories. These checks cover the common screen host.

1. **Extract on Android.** Start with the shared camera screen and its
   second consumer in Telemoji. Then move Pocket Notes and the remaining
   chat UI onto the common host. Verify saving during
   rotation, IME cancellation, Back and idle frame counts. Keep the old
   host available for comparison until both pass.
2. **Prove reuse on iOS.** Mount Camera Preview, Notes and Telemoji.
   Exercise a native sheet, keyboard resize, backgrounding and independent
   scene restoration. Build from a relocated SDK without a gCanvas checkout.
3. **Prove system delivery.** Start with local reminders and simulated
   callback traces. Then run the [system event scenarios](MOBILE_SYSTEM_EVENTS.md#acceptance-scenarios)
   with actual FCM and APNs delivery, denied permission and a locked device.
4. **Ship developer tooling.** Build the same feature from Android Studio
   and Xcode. Require a second feature to add no EGL, Vulkan, JNI dispatch
   or frame-loop code. Gate release on accessibility, physical device
   coverage and idle energy measurements.
