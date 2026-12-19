# Mobile feature recipes

These recipes follow [Pocket Notes](../examples/android_notes/README.md).
Use the [porting guide](MOBILE_PORTING.md) to build the app or connect a
native host. The [shared screen](../examples/android_notes/notes_screen.cpp),
[Android activity](../examples/android_notes/src/main/java/org/guikits/pocketnotes/NotesActivity.java)
and [iOS controller](../examples/android_notes/ios/ios_host.cpp) contain the
complete implementations.

See [audio and video by platform](MEDIA_CAPABILITIES.md) for the distinction
between app integrations, opt-in host adapters, previews and device tests.

| Feature | Android | iOS |
| --- | --- | --- |
| [Motion](#animate-a-mobile-screen) | Choreographer and VelocityTracker | CADisplayLink and pan velocity |
| [Canvas scrolling](#add-inertia-to-a-custom-canvas) | MotionEvent time and density | UITouch time and points |
| [Row actions and haptics](#reveal-actions-and-handle-a-long-press) | View timeout and haptic feedback | Long-press recognizer and feedback generators |
| [Bottom sheets](#present-a-bottom-sheet) | IME insets and editor actions | Keyboard layout guide and return keys |
| [Voice notes](../modules/mobile/voice/README.md) | TurboMedia, runtime permission and audio focus | TurboMedia, AVAudioSession and interruptions |
| [Call audio adapters](../modules/mobile/voice/STREAMING.md#call-audio) | AudioRecord, AudioTrack, AEC and communication devices | VoiceProcessingIO and preferred input |
| [Opt-in background music](../modules/mobile/voice/STREAMING.md#background-music) | MediaSession and playback foreground service | AVPlayer and the audio background mode |
| [Camera outputs and preview](../modules/mobile/video/README.md) | Camera2 JPEG and P010, SDR preview, HLG/PQ display and tone mapping | AVFoundation, Metal EDR and SDR adapters, untested |
| [Attachments](#import-and-share-an-attachment) | Photo picker, camera intent and FileProvider | PhotosUI, camera and document picker |
| [Toolbar and theme](#connect-a-toolbar-action) | JNI returns an action to the activity | Objective-C++ switches on the C++ action |
| [Markdown and IME](#preview-markdown-while-typing) | `EditText` sends UTF-8 bytes | `UITextView` publishes UTF-8 text |
| [Fonts](#combine-bundled-and-system-fonts) | APK assets and system font files | Bundle resources and Core Text font URLs |
| [Save](#choose-where-work-runs) | Private preferences | Atomic write to a protected file |
| [Local reminder](#schedule-a-local-reminder) | Persisted `JobScheduler` job | `UNUserNotificationCenter` request |
| [Power and privacy](#handle-power-and-privacy) | Power saver, pause and Recents protection | Low Power Mode, scene state and protected data |

Remote push, a common lock-state API and a general service router are
[design proposals](MOBILE_SYSTEM_EVENTS.md). Telemoji simulates messages
locally. Its [chat model](../examples/telemoji/chat.cpp) and
[view](../examples/telemoji/view.cpp) are useful for a second UI example.

## Animate a mobile screen

Use XML attributes for short feedback effects. The [Pocket Notes toolbar](../examples/android_notes/src/main/assets/notes.xml)
keeps actions in the Toad controller and motion in the view.

```xml
<button id="save" class="btn btn-primary" text="Save"
        data-motion-click="pulse" on:click="save_note"/>
<span id="status" bind:text="$status" data-motion-text="rise"/>
```

`data-motion-click` runs when the dispatcher delivers a click, including
keyboard activation. `data-motion-text` runs when `Element::set_text` replaces
one nonempty string with a different nonempty string. Both accept these values.

| Preset | Effect |
| --- | --- |
| `pulse` | Compress to 93% scale in 60 ms, then spring back over 300 ms |
| `rise` | Move up six logical pixels while fading in over 180 ms |
| `fade` | Fade in over 180 ms |

Use native styles for changes between two computed values. For example,
Pocket Notes transitions the background of the page and scroll viewport on
a theme switch.

```json
{"targets":[[{"id":"page"}]],"set":[["transition","background-color 180ms ease-out"]]}
```

For C++ interactions, include [motion.h](../include/gUIkits/motion.h). These
helpers submit typed animation tracks to the element's owning Box. A repeated
effect starts at the current sample of the same property. Each property has
one keyframe track per element, so avoid scheduling another effect on the
same property unless you intend to replace it.

```cpp
gUIkits::motion::pulse(*button);
gUIkits::motion::enter(*label, 6, 180);
gUIkits::motion::slide(*page, 28, 0, 200);
```

Call these on mounted elements after their first style pass. After committing
a layout change, pass the old position minus the new position to `slide`
when both coordinates use the same parent space. The element animates back to
its computed transform. Hit testing and painting sample that transform at the
same Box time. The layout bounds stay at the new position.

### Animate layout changes

Opt in on the element whose position changes, for example a right-aligned
label that moves when its text changes.

```xml
<span id="status" data-motion-layout="position"
      data-motion-text="rise" bind:text="$status"/>
```

`position` moves the element without stretching its contents. Use `bounds`
for a card or background that should also scale from its old size. Scaling
affects the entire subtree, including text and icons. Both modes use a
200 ms cubic ease-out by default. You can also configure the duration in C++.

```cpp
using Mode = gUIkits::Element::LayoutMotion;
card->set_layout_motion(Mode::Bounds, 240);
label->set_layout_motion(Mode::Position);
```

Set the mode before the first layout. The first visible, nonempty layout
establishes a baseline. After a change, the layout engine commits the new
bounds once. Painting and hit testing then apply a temporary transform in
parent coordinates. A second change starts at the current visible bounds.
An ancestor's movement is inherited, and scrolling alone does not start a
layout animation. Use `Mode::None` or remove the attribute to disable it.
Hidden or empty elements lose their baseline. Reduced motion commits the
new bounds immediately. `Box::needs_animation_frame()` covers the settling
period alongside CSS transitions and keyframes.

### Schedule the next frame

Use the display timestamp in seconds, independently of cadence measurements.
[FrameClock](../include/gUIkits/motion.h) returns milliseconds, starts with
zero, ignores repeated timestamps and caps a single step at 100 ms.

```cpp
// Keep one clock per active screen.
gUIkits::motion::FrameClock clock;

// In the owner thread's frame callback, after processing pending input:
gUIkits::motion::set_reduced_motion(box, reduced);
box.update_time(clock.tick(timestamp_seconds));
if (box.is_dirty()) {
  box.update();
  present();
}
const bool continuous = box.needs_animation_frame() || fling.running();
if (!continuous) clock.reset();
```

Advance any fling before the Box update. Ask the host for the next display
callback while continuous motion is active. Also honor pending input, widget
timers, caret blinks, async results and state changes during painting. Paused
keyframes and retained fill values alone do not request a frame. Stop the
clock when the surface is detached or the screen becomes inactive. Release
the display link when idle and request a new frame on input or worker wake.

[Pocket Notes](../examples/android_notes/notes_screen.cpp) accepts the Android
Choreographer timestamp converted from nanoseconds or the iOS display link
timestamp. Its `next_wake_ms()` returns zero during motion and a negative
value at rest. A touch stops the active fling. Pass the negative vertical
finger velocity in logical pixels per second on release. Android converts
VelocityTracker pixels with the screen density. iOS uses the pan velocity in
points. Inertia stops at a document boundary. A resize can change the limit.

[Telemoji](../examples/telemoji/app.cpp) slides its compact conversation
view and uses a damped spring for toast entry. It keeps the chat model's
notification deadlines independent of the visual clock. Both mobile hosts
sample the system motion preference on requested frames. Enabling reduced
motion clears active tracks for that Box and stops inertia in both examples.
Direct manipulation and the final state remain available.

### Add inertia to a custom canvas

[Telemoji](../examples/telemoji/view.cpp) captures the scroll region at
touch-down. A conversation stores distance from the bottom, so a downward
finger movement increases its offset. The chat list, emoji picker and
settings store distance from the top and use the opposite sign. A drag
that crosses a panel edge stays in its original region.

Use one `motion::DragVelocity` and one `motion::Fling` per active gesture.
Pass positions in logical pixels and elapsed input time in milliseconds.
Android subtracts `MotionEvent.getDownTime()` from `getEventTime()`. UIKit
subtracts the initial touch timestamp before converting seconds to
milliseconds. This keeps long device uptimes out of the float samples.

```cpp
// On touch-down, remember whether this touch interrupted a fling.
const bool braking = fling.running();
fling.stop();
velocity.reset(y, 0);

// For each drag update, apply the finger delta and record its velocity.
velocity.move(y, elapsed_ms);

// Only on a completed drag, when motion is enabled.
fling.start(velocity.release(elapsed_ms));

// Each display callback, for a viewport measured from the top.
fling.advance(delta_ms, [&](float dy) {
  offset = std::clamp(offset - dy, 0.0f, max_offset);
  return dy > 0 ? offset > 0 : offset < max_offset;
});
```

Return false at a boundary to stop scheduling frames. Invalidate the
canvas after applying a step, including the last one. Suppress tap
activation when `braking` or when the drag exceeded the touch threshold.
A release more than 60 ms after the last move has no momentum. On
cancellation, resize, back navigation or suspension, stop the fling and
clear the captured gesture. Reduced motion keeps direct dragging available.

### Reveal actions and handle a long press

[Telemoji](../examples/telemoji/view.cpp) remembers the chat index under the
initial touch. The model keeps chats in a stable array and sorts visible
indices for pinned rows. Use a stable item ID in a list whose model can
reorder or remove items during a gesture.

A chat row waits for eight logical pixels of motion. A horizontal drag
requires horizontal movement greater than 1.25 times vertical movement.
Once vertical scrolling wins, the same touch cannot open the row. Swiping
left reveals two 72-unit actions. Releasing past the halfway point opens
them. A separate tap commits the action. Back or an outside tap dismisses
the controls without opening the chat.

Use one [SwipeReveal](../include/gUIkits/motion.h) for the active row.

```cpp
gUIkits::motion::SwipeReveal reveal{144};

// When the drag wins, then on each move
reveal.begin();
reveal.drag(current_x - touch_down_x);

// On release or cancellation
const bool selection_feedback = reveal.release(cancelled);

// On the display callback
if (reveal.advance(delta_ms, reduced_motion)) invalidate();
if (reveal.settling()) request_frame();
```

`offset()` is the exposed width. Cancel restores the previous open state.
`release()` returns true once on a transition from closed to open.
`close()` starts a return to zero. Reduced motion completes the transition
on the next tick. A fully opened row can remain visible while idle.

Use the native hold timeout or recognizer and let the shared screen
validate the current press. Android posts a delayed callback using
`ViewConfiguration.getLongPressTimeout()`. UIKit uses a
`UILongPressGestureRecognizer` that waits for the edge-back recognizer
to fail. The shared view consumes the original release after a successful
hold. The hosts request long-press feedback only when the screen accepts
the hold, and selection feedback only when a swipe opens actions. No
continuous vibration or per-frame JNI polling is needed. Verify tactile
feedback with system haptics enabled on a physical device.

### Present a bottom sheet

Keep a [BottomSheet](../include/gUIkits/bottom_sheet.h) in the screen that
owns the form. Call `present()` on open and `dismiss()` on Back, a close
button or a tap outside. Request a frame after each change. The controller
stores progress between zero and one so the panel can adapt to the keyboard.

```cpp
#include <gUIkits/bottom_sheet.h>

gUIkits::motion::BottomSheet sheet;

void update_sheet(float delta_ms, bool reduced_motion) {
  if (sheet.advance(delta_ms, reduced_motion)) invalidate();
  if (sheet.needs_frame()) request_frame();
}
```

Here `invalidate()` and `request_frame()` are host callbacks. Draw the panel
at `viewport.bottom() - height * sheet.progress()`. Limit its height to the
usable viewport. Android and iOS already exclude the keyboard and safe areas
in Telemoji. Applying the inset again would leave a gap below the form.

* On a header press, call `begin_drag(y, height, time_ms)`. Use logical
  units for both coordinates and height. Keep buttons out of this region.
* Forward movement to `drag(y, time_ms)` and redraw on input. Call
  `release(time_ms)` on lift or `release(time_ms, true)` on cancellation.
  A short fast downward flick can dismiss the panel. Cancellation restores it.
* Keep the background controls inactive until `visible()` becomes false.
  Reduced motion finishes settling on the next tick. Dragging still follows
  the finger and an idle panel needs no animation frames.

[Telemoji](../examples/telemoji/view.cpp) replaces its attachment choices
with a poll form. On a short viewport the form keeps one editor visible at
a time. The [Android activity](../examples/telemoji/android/app/src/main/java/org/guikits/telemoji/TelemojiActivity.java)
and [iOS controller](../examples/telemoji/ios/ios_host.cpp) use the same
field order. **Next** moves focus, **Done** ends editing and **Send poll**
submits the form. See the [device test](../examples/telemoji/README.md#navigation-test)
for drag cancellation, keyboard actions and dismissal.

### Import and share an attachment

Use the [shared C++ API and host setup](../modules/mobile/ATTACHMENTS.md)
to add a photo picker, camera, document picker or share action. The
[Telemoji screen](../examples/telemoji/view.cpp) calls `Attachments::pick`
from its paperclip sheet and `Attachments::share` from an imported card.
Leaving the conversation cancels outstanding work. The result callback
keeps the chat's reply and draft rules in the example.

* [Android](../modules/mobile/android/attachments/src/main/java/org/guikits/mobile/Attachments.java)
  uses the photo picker on API 33 and later and an image-filtered document
  picker on earlier versions. Documents use `ACTION_OPEN_DOCUMENT`. The
  external camera gets a temporary grant for one output URI. The AndroidX
  FileProvider exposes only the attachment cache and grants read access to
  the selected share stream. The app requests no broad media permissions.
* [iOS](../modules/mobile/ios/ios_attachments.cpp) uses PhotosUI, a document
  picker with coordinated reads, and a camera picker after access is granted.
  Include `NSCameraUsageDescription` in the app's Info.plist. Copy PhotosUI
  data before its temporary URL expires. Present the system activity
  controller with a popover anchor on iPad.

File copies and 160-pixel square previews run on workers. Imports are
limited to 32 MiB each. The card shares the imported file, including any
metadata it contains. The demo keeps the ID-to-file map in memory and
checks for cache folders older than 24 hours when initializing the
attachment handler. The OS can evict the cache earlier. No conversation
or attachment is sent to a server. See the [device test](../examples/telemoji/README.md#navigation-test)
for isolated Android checks.

### Validate

Run `test_guikits_telemoji_smoke`, `test_pocket_notes_markdown`, `test_event_dispatcher`,
`test_typed_animation`, `test_typed_transition` and `test_render_semantics`
with the release preset. The [Android lifecycle test](RELEASE_CHECKS.md)
also checks that a theme change has an intermediate frame and settles, then
checks for motion after a swipe and a stationary preview after touch-down.
These pixel checks skip when Android animations are disabled.

## Navigate with interactive back

Use [NavigationStack](../include/gUIkits/navigation.h) for routes owned by
the UI thread. Keep editor state and scroll positions in the page model.
Each route can carry its own key or parameters. The root always stays in
the stack.

```cpp
enum class Page { List, Detail };
gUIkits::NavigationStack<Page> pages{Page::List};

void open_detail() {
  pages.push(Page::Detail);
  pages.animate_entry();  // optional, plays from progress 1 to 0
}

void frame(double delta_seconds, bool reduced) {
  const bool popped = pages.advance(delta_seconds, reduced);
  if (popped) focus_list();
  const float progress = reduced ? 0 : pages.progress();
  paint_pages(pages.current(), pages.previous(), progress);
  if (pages.needs_frame()) request_frame();
}
```

Here the app supplies `focus_list`, `paint_pages` and `request_frame`.
Call `begin_back()` when a gesture starts. If it succeeds, pass the
normalized drag distance to `update_back(progress)`. End the gesture with
`release_back(true)` to commit or `release_back(false)` to cancel. Request
a frame on each input event. A stationary finger needs no continuous
redraw. While settling, `advance` returns true once on a committed pop.
For an immediate return, call `pop()`. Route replacement, push and pop
clear a pending gesture. On suspension cancel any active drag with
`release_back(false)` and finish pending motion with `advance(0, true)`.

[Telemoji](../examples/telemoji/view.cpp) records the filtered list as a
command snapshot on the first visible transition frame. The list owns no
active inputs during preview. The conversation moves by the viewport
width times progress. `Element::set_presentation_offset(x, y)` adds the
same offset to each editor for painting and hit testing without changing
layout. Reset it to zero when the transition ends. The snapshots are
CPU command lists. Hosts without page textures discard them at rest.

On Android, Telemoji uses [GLES3 page textures](../modules/mobile/android_slide_layer.h)
for the conversation and list. The editor, title and shared avatar stay
live. A page supplies its recorded commands and normalized progress to
the host. On a cache miss, [AndroidPresentation](../modules/mobile/android_presentation.h)
replays the commands using its existing gCanvas context and fonts.
External presentation lets it close a snapshot pass without swapping.
Only the final frame reaches the window.

The host clears the live frame to transparent black. Call `request` while
recording and omit the normal page draw only if it succeeds. After frame
submission and before swapping, call `slide.finish_over(backdrop, retain)`.
When both opaque textures have matching dimensions, this saves GL state
once and clips the backdrop at the same integer pixel offset used by the
foreground shader. If either layer is unavailable, the host finishes
them independently. Content changes
invalidate the conversation snapshot. The list stays frozen for the gesture.
Toasts and keyboard focus indicators use ordinary painting.

Each opaque page budgets one RGBA8 texture of up to 4,194,304 pixels
(16 MiB, at most 32 MiB for the pair). The [multisample resolve](https://github.com/KhronosGroup/OpenGL-Refpages/blob/main/es3/glBlitFramebuffer.xml)
copies the entire framebuffer with matching source and destination coordinates.
After a reversal the shader can reveal any part of that page. By default
`finish()` releases an unused texture. Telemoji sets `retain` to keep
the textures and their CPU command lists for up to two seconds after
opening a conversation or cancelling Back. A single delayed wake handles
expiry even if the UI is idle. Unrelated redraws do not extend the
deadline. An unchanged gesture reuses both recordings. At rest the
conversation still draws normally to rebuild its interactive regions.

Keep content invalidation separate from animation ticks. Telemoji calls
`HostView::invalidate()` for edits, input and model changes. During a
gesture this refreshes the conversation and marks the list for replacement
on cancellation or interruption. Moving the pages only marks the canvas
dirty. When commands are recorded again the host checks their signature,
page role and pixel dimensions before reusing a texture. If external
resources change without affecting those commands, discard both the
recordings and textures with `AndroidHost::release_layers()`.

Telemoji releases both pages on return to the list, resize, pause or a
memory trim. Reduced motion bypasses retention. Call `shutdown` with the
original EGL context current before detaching. Larger surfaces and
unsupported allocations replay the recorded commands. Other platforms
retain their normal rendering path.

For custom drawing, use `Box::measure_text_width` when you only need
a run's advance. Pass the same family, size and weight used to draw it.
Check the boolean result before using the width. Short strings share
the layout cache, which clears on font registration or removal. Use
`Box::measure_text` for the full metrics. Telemoji also reuses gCanvas
SVG images for Android icons. A fixed 96-pixel source covers the
24-unit icons at 4x density, and the draw transform sets the final size.
The iOS example keeps the native shape path.

To move an avatar between pages, measure its source and destination in
the same viewport. Draw it once above both pages with
`gUIkits::SharedElement<Rect>{source, destination}.sample(progress)`.
The rectangle type has four float members `x, y, w, h`. Skip the shared
animation when the target row is clipped or filtered out.

On Android, [BackGesture](../modules/mobile/android/java/org/guikits/mobile/BackGesture.java)
registers a callback while the foreground screen owns Back. Telemoji
enables predictive back in its manifest, forwards progress on API 34+
and handles invocation on API 33. Older devices use `onBackPressed`.
On iOS, [TelemojiController](../examples/telemoji/ios/ios_host.cpp)
uses a left-edge pan and projects the release velocity to choose between
completion and cancellation. Popups and selected messages take priority.
The two-pane layout leaves the conversation visible when exiting selection.

### Check navigation

Run `slate test --preset release --filter test_guikits_telemoji_smoke`
and `slate test --preset release --filter test_event_dispatcher`.
The [Android instrumented test](../examples/telemoji/README.md#navigation-test)
compares presented pixels. On a gesture-enabled device also swipe from
the system edge, reverse direction, try the keyboard and verify that
Back at the list returns control to the system.

## Connect a toolbar action

Trace **Save** through these files when adding an action of your own.

1. In [notes.xml](../examples/android_notes/src/main/assets/notes.xml)
   the button names a handler on the existing `on` namespace.

   ```xml
   <button id="save" class="btn btn-primary" text="Save" on:click="save_note"/>
   ```

2. In [notes.toad](../examples/android_notes/src/main/assets/notes.toad)
   the interpreted handler increments a counter. Each press changes the
   binding even when the preceding press requested the same operation.

   ```text
   saves = 0;
   function save_note(event) {
     saves = saves + 1;
     return map {mutations: list(
       map {type: "set_binding_number", name: "saves", value: saves})};
   };
   export("save_note");
   ```

3. Declare the input with `.binding_input_number("saves", 0)` on the
   application builder. `Screen::tap` compares its value across event
   dispatch and returns `Screen::Action::Save`. Keep the [C++ enum](../examples/android_notes/notes_screen.h)
   and Java action numbers aligned when adding a case.
4. Both hosts publish pending edits before dispatching the tap. Handle
   the action on the native side. Return feedback through `Screen::status`
   and request a frame. The status span reads `bind:text="$status"`.
   For **Theme**, update the native editor too. It sits outside the Box.

## Preview Markdown while typing

Keep selection, composition and paste in the native editor. Mark the
source dirty on text changes. On the next requested frame, call
`Screen::edit` once with the latest complete source. Android uses
`getBytes(StandardCharsets.UTF_8)` and the [JNI bridge](../examples/android_notes/notes_host.cpp)
copies the byte array. UIKit uses `NSUTF8StringEncoding`.

For a custom preview, mount `<markdown id="preview"/>` and follow this
sequence with [MarkdownWidget](../include/gUIkits/widgets/markdown_widget.h)
and [LatestTask](../../shared/runtime/include/gUIkits/runtime/latest_task.h).

| When | Operation |
| --- | --- |
| Mount | Construct one `LatestTask<MarkdownWidget::Document>` on the owner thread with `compute_executor()` and a wake callback. |
| Edit | Capture the source string by value in `submit`. Run `MarkdownWidget::prepare` on that worker. Check the returned admission status. |
| Wake | Post a frame request through a weak view or controller reference. Keep Element and GPU access on the owner thread. |
| Draw | Call `take()` before checking the dirty flag. Check the result and its optional value, then call `widget->apply_prepared(*element, *result->value)` on the owning Element. Invalidate the Box. |
| Pause or close | Call `set_active(false)` while hidden, `set_active(true)` on return, and `close()` before disposing the UI. A wake already in flight may still arrive. |

Pocket Notes clears stale output for input at or above 1 MiB of UTF-8.
A shorter edit restores the preview. Save always reads the original
Markdown from the editor. Code fences display as code.

## Combine bundled and system fonts

The platform editor selects its own fonts. For gCanvas text, register
named faces on the renderer before mounting the screen. A family name
must match the style exactly. The examples below assume `renderer` is a
`gUIkits::graphics::Renderer&` created by the gCanvas adapter.

**Android** packages [the font directory](../examples/fonts/) through
[Gradle](../examples/android_notes/build.gradle.kts). Pass `getAssets()`
to JNI and obtain `AAssetManager *assets` with `AAssetManager_fromJava`.
The [Android helpers](../modules/mobile/android_fonts.h) copy the bundled
font into the context and try system paths in order.

```cpp
#include <android_fonts.h>

using namespace gUIkits::mobile;
register_asset_font(renderer, "note-font", assets, "studio-ui-sc.otf");
register_system_font(renderer, "cjk", {
    "/system/fonts/NotoSansCJK-Regular.ttc",
    "/product/fonts/NotoSansCJK-Regular.ttc",
    "/system/fonts/DroidSansFallback.ttf"
});
```

**iOS** copies the fonts and license in the [bundle builder](../modules/mobile/ios/build_app.py).
The [iOS helpers](../modules/mobile/ios/ios_fonts.h) resolve a resource
filename or a system PostScript name.

```objective-c++
#include <ios_fonts.h>

using namespace gUIkits::mobile;
register_asset_font(renderer, "note-font", @"studio-ui-sc.otf");
register_system_font(renderer, "cjk", CFSTR("PingFangSC-Regular"));
```

For a font already on disk, use `renderer.register_font(family, path)`.
For font bytes use [`gUIkits::graphics::gcanvas::register_font_data`](../../shared/graphics/include/graphics/gcanvas.h).
Register `note-code` from `studio-code-sc.otf` for code spans and blocks.
Keep the license with redistributed files.

Set the order in [notes.styles.json](../examples/android_notes/src/main/assets/notes.styles.json).
This excerpt shows only the font assignments. Keep the existing layout utilities.

```json
[
  {"targets":[[{"id":"preview"}]],"set":[["font-family","sans-serif, note-font, cjk"]]},
  {"targets":[[{"class":["md-code-block"]}],[{"class":["md-code"]}]],"set":[["font-family","monospace, note-code, cjk"]]}
]
```

The renderer checks faces in order for a missing glyph. Put a bundled
family first if it should also draw Latin text. Quote any family name that
contains a comma. The reserved fallback name `cjk` only helps when a
font has been registered under that name.

## Choose where work runs

| Work | Use | On completion |
| --- | --- | --- |
| Layout, gestures, UI mutations and presentation | Native UI thread | Present a submitted frame once |
| Replaceable parsing | `compute_executor()` with one `LatestTask` per preview | Consume only the current revision |
| Ordered local writes | `serial_io_executor().try_post(...)` | Report completion on the main thread if the editor revision still matches |
| Work that must survive process death | Native OS scheduler | Handle delivery without requiring a screen |

The [runtime](../../shared/runtime/README.md) has bounded queues. Check
`Admission::Accepted` and handle rejection immediately. A submitted write
can outlive the screen but still depends on the process. Never wait for
the pool in a frame callback.

Android's [NotesRuntime](../examples/android_notes/src/main/java/org/guikits/pocketnotes/NotesRuntime.java)
exposes the serial executor to Java. [android_runnable.h](../modules/mobile/android_runnable.h)
retains the Runnable and obtains a thread-local JNI environment. Capture
a snapshot of the source and a weak activity reference. On iOS the save
handler ends its UIKit background task on completion or expiration.
An expired lease does not establish that a write succeeded.

## Use native services

[Android device services](../modules/mobile/android/java/org/guikits/mobile/DeviceServices.java)
provide permission requests, system clipboard writes and selection or
long-press haptics. The Activity owns request codes and forwards permission
results. [iOS device services](../modules/mobile/ios/device_services.h)
wrap pasteboard writes, haptics and a finite UIKit background task.
Keep permission prompts tied to the user's action.

For foreground audio see the [TurboMedia integration guide](../modules/mobile/voice/README.md).
Recording requires explicit access. Neither the save lease nor a scheduled
notification job grants permission to keep recording in the background.

## Schedule a local reminder

**Remind in 1h** requests permission. A second tap replaces the pending
reminder. Scheduling and saving are independent. The notification omits
the note contents and opens the single-note app.

- Android uses [LocalReminder](../modules/mobile/android/java/org/guikits/mobile/LocalReminder.java)
  with a [background job](../modules/mobile/android/java/org/guikits/mobile/BackgroundJob.java)
  that dispatches through the app's bounded executor. Pocket Notes registers
  [ReminderService](../examples/android_notes/src/main/java/org/guikits/pocketnotes/ReminderService.java)
  with `BIND_JOB_SERVICE` in the [manifest](../examples/android_notes/src/main/AndroidManifest.xml).
  The manifest also declares notification and boot permissions. Job `1`
  uses a one-hour minimum latency and a 65-minute deadline. Delivery is
  approximate. The service can run without an Activity or graphics context.
- [iOS](../modules/mobile/ios/local_reminder.h) schedules the nonrepeating request `review` with a 3600-second
  trigger. The app delegate requests banner presentation in the foreground.

Use an in-app [NotificationWidget](../include/gUIkits/widgets/notification_widget.h)
for feedback inside a visible screen. Use the platform path above for
a reminder that should appear while the screen is gone.

## Frame scheduling and measurements

[DisplayFrames](../modules/mobile/android/java/org/guikits/mobile/DisplayFrames.java)
coalesces Android requests through `Choreographer`. During a burst it asks
for the fastest supported mode at the current resolution on API 30 and up.
Use `requestInteraction()` at the start of an animated gesture to apply
the hint on the first frame. Ordinary `request()` waits for a second
frame within 50 ms before treating the input as a burst.
The hint expires after 350 ms. Power saver limits work to 30 fps and severe
thermal status to 15 fps. The OS chooses the display mode.

The [iOS clock](../modules/mobile/ios/display_frames.h) requests the current
scene screen's maximum rate and caps the request at 15 fps under Low Power
Mode or serious thermal pressure. Both example plists opt into high refresh
on supported phones. Both examples keep the display link during motion.
Telemoji uses a timer for future wakeups. A negative wake delay means wait for input,
zero means draw on the next callback and positive values are milliseconds.

For Android, enable profiling before creating the first surface, scroll a
note, then leave the screen to log the summary on surface detach. Restore
the original log property afterwards.

```sh
previous=$(adb shell getprop log.tag.gUIkitsFrames)
adb shell setprop log.tag.gUIkitsFrames DEBUG
# Launch the example, interact, then close it.
adb logcat -d -s gUIkitsFrames:D
adb shell "setprop log.tag.gUIkitsFrames '$previous'"
```

With the same debug tag, Android hosts using external presentation also
[trace buffer swaps](../modules/mobile/android_swap_trace.h). Every 17th
swap is sampled, along with presentation calls taking at least half a
frame budget. The trace separates gCanvas presentation, the EGL swap
and approximate thread CPU time during the swap. When available,
[EGL frame timestamps](https://registry.khronos.org/EGL/extensions/ANDROID/EGL_ANDROID_get_frame_timestamps.txt)
add buffer queue, render completion, latch and display times. The host
reads these after five subsequent swaps or on detach, without waiting for
a result. A missing timestamp is zero, an invalid one is -1, and a pending
one is -2. Render completion is a point in time and does not measure GPU
execution duration.

On iOS launch with `-gUIkitsFrames YES` and deactivate the scene to log
the summary. Desktop hosts expose `frame_stats()` on the owner thread.
Set `continuous_interval_seconds` to zero for monitor-based pacing or to a
positive number to override it. Event-driven mode sleeps until an event.

[FrameTiming](../include/gUIkits/frame_timing.h) keeps up to 180 samples per
series. Percentiles are in milliseconds.

| Field | Interpretation |
| --- | --- |
| `workP95`, `workP99`, `overBudget` | Host work including submission and driver stalls before present. The count uses each frame's target period. |
| `presentP95` | Time spent in present, which can include synchronization waits. |
| `gpuSamples`, `gpuP95`, `gpuP99` | Completed GPU timings. Zero samples means unavailable. Android uses optional disjoint timer queries, Metal uses command buffer completion and Vulkan reuses frame fences. |
| `intervals`, `missed` | Adjacent scheduled callbacks and estimated missed periods. Idle time and delayed requests are excluded. Actual presentation needs a compositor trace. |

Compare the same content, resolution, power state and active refresh rate.
The target budgets at 60, 90 and 120 Hz are 16.67, 11.11 and 8.33 ms.
Present waits can overlap GPU execution. Do not add these percentiles.

## Handle power and privacy

Android checks power saver when publishing edits and spaces those updates
by at least 100 ms in that mode. On pause the activity stops scheduling
frames. It disables Recents screenshots on API 33 and newer and uses
`FLAG_SECURE` on earlier versions. These signals do not establish whether
a user is authenticated.

The iOS host requests 15 fps in Low Power Mode. It covers the UI when the
scene resigns active or protected data becomes unavailable. It checks
availability before reading the note and resumes drawing after activation.

## Device checks

Use a disposable note. Paste this sample and compare the editor and preview.

```markdown
# 中文笔记 Notes

**你好，世界！** 中文测试

系统字体 體漢語 龘

`代码示例`
```

- Check the heading, emphasis, inline code and rare character `龘`. If
  only the preview loses characters, check packaged fonts, system aliases
  and the computed family list. The native editor has a separate font path.
- Type quickly, switch themes and rotate. The last edit should win.
  Save, reopen after a cold launch and compare the original Markdown.
- Deny notifications and check for feedback. Then allow them, schedule a
  reminder and background the app. Use the [Android cold-delivery check](../examples/android_notes/README.md#verification)
  on a test emulator. Verify the old process exited before claiming a cold start.
- Toggle power saving, background and resume. Check the first frame for
  current content at the new size. On iOS also exercise protected-data loss
  and recovery on a device.
