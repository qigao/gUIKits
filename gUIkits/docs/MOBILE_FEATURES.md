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
| [Collapsing title and refresh](#collapse-a-title-and-pull-to-refresh) | Hotel list with drag cancellation | Shared motion code, Pocket UI host pending |
| [Row actions and haptics](#reveal-actions-and-handle-a-long-press) | View timeout and haptic feedback | Long-press recognizer and feedback generators |
| [Bottom sheets](#present-a-bottom-sheet) | IME insets and editor actions | Keyboard layout guide and return keys |
| [Mobile appearance and tabs](#mobile-appearance-and-tabs) | Pocket UI reads system night mode | Shared styles, Pocket UI host pending |
| [Detail buttons](#add-icon-buttons-to-a-detail-view) | Pocket UI toolbar, wallet, photo strip and bookings | Shared button, Pocket UI host pending |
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

For a custom canvas, link [Motion](../modules/motion/README.md) to sample
time, geometry and springs without a UI tree. For an element, use the
[Core presentation adapter](../include/gUIkits/core/presentation.h).
Apply named keyframes through styles and let the element publish a
normalized input. Each property has one keyframe track per element.

```cpp
#include <gUIkits/core/presentation.h>

// Use this on a mounted gesture source. The group references it by ID.
page->set_motion_input(0.4f);
page->set_motion_input(std::nullopt); // Release the override.
```

For layout changes use `data-motion-layout`. Hit testing and painting
sample the transform at the same Box time. The layout bounds stay at
the new position.

### Coordinate a group of animations

Give a container an ID and bind `data-motion-run` to a string. Set a new
nonempty value to play or replay the named keyframes on the container
and its descendants. Nested groups are independent. An empty string
stops playback and returns to the base styles.

```xml
<div id="notice" bind:attr_data-motion-run="$notice_run"
     on:animation_end="finish_notice" on:animation_cancel="cancel_notice">
  <span id="notice-title" bind:text="$message"/>
</div>
```

```json
[
  {"keyframes":"rise","tracks":{"translateY":[[0,8],[1,0]],"opacity":[[0,0],[1,1]]}},
  {"targets":[[{"id":"notice-title"}]],"set":[["animation","rise 180ms ease-out both"]]}
]
```

The group reports the run token in `event.value` when all finite tracks
finish. Infinite tracks do not delay completion. Changing a running token
cancels the old run. Keep an exiting surface mounted until its completion
and check the token before hiding it. Omit the zero point to continue from
an interrupted keyframe value. Use a fresh token even when replaying the
same visual effect.

Call `DesktopApplication::frame` outside rendering on each scheduled
frame to deliver results to the controller. The host should honor
`Box::needs_animation_frame()` for the final delivery. A native host
without a controller can drain `Box::take_animation_events()` itself.
The [Pocket UI launch](../examples/mobile_patterns/ui/app.xml) drives a
custom drawing from a `motion-progress` track, sampled with
`motion::progress(element)`. This keeps the curve in
[the stylesheet](../examples/mobile_patterns/styles/trip.css).

### Control a playback group

Bind three optional string attributes on a `data-motion-run` root. Toad
can update them together with `set_binding_string` in a click handler.

| Attribute | Effect |
| --- | --- |
| `data-motion-state` | `paused` holds the group, including delayed tracks. `running` resumes it. Individual CSS pauses remain independent. |
| `data-motion-seek` | Milliseconds from the group start, including delays, from 0 through 3600000. Applied on a new run or a changed value. Empty or invalid values keep the current position. |
| `data-motion-rate` | A multiplier from 0.05 through 8. Invalid or missing values use 1. A speed change preserves the current frame. |

Seeking to the end while paused defers completion until the group resumes.
A completed finite group needs a new run token to replay. Any infinite
siblings remain controllable. See the [Toad test](../tests/application/test_toad_application.cpp)
for a button that pauses, scrubs and changes speed together.

### Schedule parallel and sequential steps

Inside a run or a source group, give each animated element a
`--motion-step` from 0 to 255. Equal numbers start together. The next
number starts at the last scheduled finite end of the preceding step,
including delays and iterations. Gaps between numbers add no time.
Missing or invalid values use zero. Like other custom properties, the
step is inherited. Set it on separate wrappers to schedule independent
effects. Infinite tracks do not block the sequence. To pause the entire
schedule use the group clock. Pausing one track keeps its scheduled slot.

[The guide](../examples/mobile_patterns/styles/trip.css) runs its cover
and article entrance together, then starts a second step with three
staggered stops. Seeking the group or moving a source backwards also
rewinds earlier steps. See [the timing example](MOTION_DESIGN.md#把并行和顺序动作放在同一条时间线上).

For native `translateX` and `translateY` keyframes, use numbers for
logical pixels or percentages such as `[[0,0],[1,"100%"]]` for movement
relative to the animated element's width or height. A percentage track
needs explicit endpoints at 0 and 1. Numeric zero is allowed, other
pixel values cannot be mixed with percentages on the same track.

### Follow a widget with keyframes

Give the target subtree a `data-motion-source` containing the source widget's
ID. A `bottom-sheet` exposes its height between the lowest and highest
stops. A `carousel` exposes its continuous position between the first and
last page. A single page reports zero. Custom widgets can implement the
read-only `Widget::motion_progress()` hook. The source can be the target
itself, as in the [trip sheet](../examples/mobile_patterns/ui/app.xml).

The normalized position maps to the combined length of the group's
scheduled steps, including delays and iteration counts. Each track keeps its timing and easing.
Use `linear both` for a direct mapping that holds both endpoints. Driven
groups ignore infinite tracks, produce no run events and request no frames
of their own. Missing sources and reduced motion use the base style.
Use separate roots for playback and gesture control. A `data-motion-run`
attribute on the same root takes precedence, even if empty.

Both widgets read optional CSS variables at release or when a new snap is
requested. Set `--spring-frequency` to an angular frequency in radians per
second (4–80, default 26) and `--spring-damping` to a damping ratio
(0.2–2, default 1). Supply unitless numbers. Invalid values fall back
individually. A sheet preserves release velocity and can be grabbed during
settling. Style its content with `data-nearest-index` to preview the nearest
stop while dragging. `data-index` and `on:change` describe the committed
selection. See [the trip motion rules](../examples/mobile_patterns/styles/trip.css).

### Drive a transition from a drag

On the source element call `set_motion_input(progress)` to publish a
normalized value without changing layout. The value takes precedence
over widget progress. Pass `std::nullopt` to restore the widget source.
Nonfinite input clears the override. Explicit scroll axes are unaffected.

[SwipeProgress](../modules/interaction/include/gUIkits/interaction/swipe_progress.h) accepts a coordinate,
the travel distance and a timestamp in milliseconds. Supply increasing
coordinates towards the destination. Track the pointer with `move`, then
call `release` with the cancellation flag and a spring configuration.
If the platform supplies the outcome, call `settle(commit, config)` to
honor that decision at any progress. For normalized input, begin at 0
with an extent of 1. When a gesture catches a returning page at progress
`p`, pass `progress * (1 - p)` to `move` to preserve the starting sample.
Publish `progress()` after each move and settling step. Schedule frames
only while `settling()`. A new press can take over a returning spring.
`advance` reports a completed commit once and holds 1 until `reset`.
Keep the outgoing route mounted until then. The
[reader example](../examples/mobile_patterns/gallery.cpp) sends the
result to Toad through an empty completion group. The input host owns
axis choice, capture and cancellation. [The scene](../examples/mobile_patterns/ui/app.xml)
owns the layers and [the styles](../examples/mobile_patterns/styles/trip.css)
control travel, dimming and spring parameters.

### Drive keyframes with native scrolling

Add `data-motion-axis="y"` or `"x"` beside `data-motion-source="article"` on the
animation group. The ID refers to a scroll container with `auto` or `scroll`
overflow on that axis. Omitting the axis keeps the widget behavior above.

On the group root, `--motion-start` and `--motion-end` default to zero and
100% of the maximum scroll offset. Each accepts a nonnegative length in
`px`, unitless zero or a percentage from 0% through 100%. For example,
`64px` and `144px` map 104 logical pixels to the midpoint. Swap the endpoints
to reverse the mapping. Samples clamp outside the interval. Percentages
follow changes to the content and viewport. Equal endpoints, invalid values,
a hidden or missing source, zero scroll range and reduced motion all restore
the base style.

[The travel guide](../examples/mobile_patterns/ui/app.xml) drives a photo,
a compact title and a reading indicator from the same scroll offset.
[Its rules](../examples/mobile_patterns/styles/trip.css) use short ranges
for the cover and title and the full range for the indicator. Sampling runs
after layout, including paint-only scrolling, and leaves `on_scroll` free.
[See the complete example](MOTION_DESIGN.md#用滚动距离驱动关键帧).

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

### Share an element between pages

Give the two nodes distinct stable IDs, the same nonempty `data-motion-key`
and a `data-motion-layout` mode. Hide one and show the other in the same
binding update. Keep both mounted in the same Box. The target inherits the
previously displayed top-left position and, in `bounds` mode, its size.
The new node paints and receives input. It keeps its own stacking order
and ancestor clips. Place it in a container that covers the whole path.

Set `--layout-duration` (0–60 seconds, written as `ms` or `s`) and
`--layout-easing` (for example `linear`, `ease-out-cubic` or `ease-in-out`)
on the destination. Both settings also apply to same-node layout changes.
Zero duration commits immediately. A layout change does not extend the
lifetime of a named keyframe group.

The handoff supports axis-aligned rectangles, scrolling and positive
ancestor scales. Ambiguous owners, missing IDs, a gap between pages,
a retired source and reduced motion skip the transfer. No outgoing
bitmap or view tree is retained. See [the trip photo viewer](../examples/mobile_patterns/ui/app.xml)
and [the example with timing and bindings](MOTION_DESIGN.md#在两个页面之间交接元素).

### Schedule the next frame

Use the display timestamp in seconds, independently of cadence measurements.
[FrameClock](../modules/motion/include/gUIkits/motion/frame_clock.h) returns milliseconds, starts with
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

### Collapse a title and pull to refresh

Use [RefreshScroll](../modules/interaction/include/gUIkits/interaction/refresh_scroll.h) for a vertical
canvas viewport. The screen owns the items, gesture axis and loading
state. Pass logical pixels and a monotonic clock in milliseconds. Keep
the toolbar and footer out of the viewport height.

```cpp
gUIkits::interaction::RefreshScroll list;
list.resize(content_height, viewport_height, 62);

// On press, then on vertical drag.
list.begin(press_y, press_ms);
list.move(pointer_y, move_ms);

// On release or interruption.
if (list.release(release_ms, cancelled) && !loading)
  reload();

// On a display frame.
if (list.advance(delta_ms, reduced_motion))
  invalidate_list();
```

Translate the rows by `list.pull() - list.offset()`. Interpolate the
title position and font size using `list.collapse()`, which goes from
zero to one. Even short content has enough travel to collapse the title.
Use `list.progress()` for the pull indicator and `list.armed()` for the
release prompt. The 48 px resisted threshold takes 96 px of finger travel.
Crossing the threshold gives feedback. Releasing beyond it requests a
refresh once. Moving back below it or cancelling prevents a request.

A pull must start at offset zero. A fling or wheel scroll to the top
cannot trigger a refresh. Use `jump()` for programmatic changes and after
an interruption that must stop motion immediately. Reduced motion skips
inertia and the return spring while keeping direct manipulation.

The [hotel example](../examples/mobile_patterns/extras.cpp) uses one
scroll model and one `SwipeReveal`. A drag locks to an axis after eight
logical pixels. Horizontal motion on a row must exceed 1.25 times the
vertical motion. Cancel the list drag when the row wins. Only a separate
tap changes a favorite. The same room bounds position the image, test
the tap and anchor the return from the photo viewer.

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

Use one [SwipeReveal](../modules/interaction/include/gUIkits/interaction/swipe_reveal.h) for the active row.

```cpp
gUIkits::interaction::SwipeReveal reveal{144};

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

Keep a [BottomSheet](../modules/interaction/include/gUIkits/interaction/bottom_sheet.h) in the screen that
owns the form. Call `present()` on open and `dismiss()` on Back, a close
button or a tap outside. Request a frame after each change. The controller
stores progress between zero and one so the panel can adapt to the keyboard.

```cpp
#include <gUIkits/interaction/bottom_sheet.h>

gUIkits::interaction::BottomSheet sheet;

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

### Mobile appearance and tabs

Link `gUIkits_presets`, include `<gUIkits/presets/mobile_ui.h>` and load the optional preset before the
screen's native Tailwind rules.

```cpp
builder.style_layer(gUIkits::mobile_ui_style_layer()).style_layer(screen_styles);
```

Scope the [palette](../modules/presets/src/mobile_ui.cpp) to a
`mobile-ui` container. Apply `data-theme="dark"` for dark surfaces and
`data-theme="light"` for light ones. The default is light. A host that
tracks system appearance sets `Box::media_environment().prefers_dark_scheme`
on a copy of the environment and passes it to `set_media_environment`.
Resolve any explicit user choice before applying the attribute. See
[the Android adapter](../examples/mobile_patterns/android_host.cpp) and
[the gallery](../examples/mobile_patterns/gallery.cpp).

For an app-wide choice, set `mobile-ui` and `data-theme` once on the
common ancestor of the page, navigation and dialogs. Let children inherit
the variables. A nested `mobile-ui` starts a new palette scope. In
[Pocket UI](../examples/mobile_patterns/ui/app.xml), the board and trip
quote open the same sheet. Toad stores the choice in `$appearance`.
`Gallery::sync_appearance` resolves it against the host preference and
invalidates the canvas when the result changes. `Gallery::palette` reads
the root's computed colors and refreshes its cache when the variable
signature changes. This keeps custom drawing and XML controls in sync
without rebuilding the page.

Use `var(--mobile-surface)` for sheets, `var(--mobile-well)` for inset
controls and `var(--mobile-ink)` and `var(--mobile-muted)` for text.
Pair `--mobile-primary` with `--mobile-on-primary` and `--mobile-tint`
with `--mobile-accent`. The preset also defines type sizes, a gutter,
control height and corner radii. The scope can sit alongside another
theme in the same document.

```xml
<div class="mobile-ui" data-theme="dark">
  <tabs id="mode" class="mobile-segments" variant="segmented" tabindex="0"
        aria-label="Appearance" bind:selected="$appearance" on:change="set_appearance">
    <tab id="system" title="System"/>
    <tab id="light" title="Light"/>
    <tab id="dark" title="Dark"/>
  </tabs>
</div>
```

The [mobile styles](../modules/presets/src/mobile_ui.cpp) supply
the track and indicator colors. Set the width, height and text alignment
in screen styles. Pocket UI uses 48 px for segments and 64 px for the
floating bar. Both variants divide the available width evenly. Allow at
least 44 px per option. Use a short title and optionally supply an
`icon-path` on a tab, using a 24 × 24 stroke path above its label.

* A press and release on the same enabled option changes the selection.
  Left, Right, Home and End skip disabled options. The change event
  carries the tab ID. Reduced motion places the indicator immediately.
* Use `variant="floating"` with class `mobile-nav` for section navigation.
  Selecting the current option again emits `submit`. This lets a long
  section scroll back to its start. Reflect manual scrolling with
  `set_active_index` without sending a second change event. Keep the bar
  outside the scroll viewport and account for the host's safe area.
* Omitting `variant` keeps the standard underline tabs. Both mobile
  variants share the existing page association and selection bindings.

### Add icon buttons to a detail view

Use the standard [button](../include/gUIkits/components/button_widget.h) with a
24 × 24 SVG stroke path. Omit the text to center the icon and give the
button an accessible name. With text, the icon sits at the left edge of
the padded content and reserves eight units between the icon and label.

```xml
<button id="zoom-in" tabindex="0"
        aria-label="放大" icon-path="M4 12 H20 M12 4 V20"/>
<button id="next-pass" tabindex="0"
        icon-path="M3 12 H21 M14 5 L21 12 L14 19">下一位旅客</button>
```

Apply the dimensions in the screen's native Tailwind styles.

```json
[
  {"targets":[[{"id":"zoom-in"}]],"apply":"w-[44px] h-[44px] rounded-[22px]"},
  {"targets":[[{"id":"zoom-in"},{"via":"parent","attrs":[["part","icon"]]}]],"set":[["width","20px"],["height","20px"],["color","#2563eb"]]},
  {"targets":[[{"id":"next-pass"}]],"apply":"box-border w-[184px] h-[46px] pl-[12px] text-left"}
]
```

* Set `width` and `height` on the `icon` part to change the default 24 px drawing size.
  Set `color` on the button for both the label and stroke, or on the icon alone.
  A loading spinner replaces the
  icon and text while busy. For renderers without path drawing, use text
  labels. In C++, call `ButtonWidget::set_icon_path` to replace or clear a path.
* Bind one click action. A matching press and release, Enter and Space
  use the same action. Dragging off the button and releasing cancels it.
  Keep keyboard shortcuts separate from activation.
* Place the controls after the artwork in the element tree. Pocket UI
  uses `pointer-events-none` on its glass layers. The photo buttons
  expose `aria-pressed`, and the wallet trigger exposes `aria-expanded`.
  [XML](../examples/mobile_patterns/ui/app.xml) and [board styles](../examples/mobile_patterns/styles/board.css) define the
  buttons. The [controller](../examples/mobile_patterns/details.cpp)
  computes their bounds, updates selection and restores focus.

### Compose a trip quote in XML

The default widget registry includes [mobile widgets](../include/gUIkits/components/mobile_widgets.h)
and [pickers](../include/gUIkits/components/picker_widgets.h) as well as
[toast](../include/gUIkits/components/toast_widget.h),
[tooltip](../include/gUIkits/components/tooltip_widget.h),
[data-table](../include/gUIkits/components/data_table_widget.h) and
[dropzone](../include/gUIkits/components/dropzone_widget.h). Pocket UI uses them in
[app.xml](../examples/mobile_patterns/ui/app.xml), with native Tailwind
[style rules](../examples/mobile_patterns/styles/trip.css) and a
[Toad controller](../examples/mobile_patterns/scripts/trip.toad). The Android and
desktop builds embed these assets with the same Slate task.

```xml
<carousel id="photos" aspect="1.63636" tabindex="0" on:change="select_trip">
  <image src="peaks.jpg"/>
  <image src="dunes.jpg"/>
</carousel>
<bottom-sheet id="sheet" snap-points="34%,52%,83%" index="1" tabindex="0">
  <number-flow id="price" duration="285" tabindex="-1" bind:text="$total"/>
</bottom-sheet>
```

Declare `xmlns:on="urn:guikits:event"` and `xmlns:bind="urn:guikits:bind"`
on the document root. Give the carousel and price a size and anchor the
sheet inside a full-height parent. The top 36 logical pixels of the sheet
accept drags. Buttons and other interactive children in that strip receive
their own taps. Keep the center of the handle clear. These native style
rules give the controls their initial sizes.

```json
[
  {"targets":[[{"id":"photos"}]],"apply":"absolute top-[0px] left-[0px] w-full h-[67%]"},
  {"targets":[[{"id":"sheet"}]],"apply":"absolute left-[0px] bottom-[0px] w-full bg-[#ffffff] overflow-hidden rounded-[30px]"},
  {"targets":[[{"id":"price"}]],"apply":"absolute left-[24px] top-[48px] w-[160px] h-[44px] text-[27px] font-semibold"}
]
```

| Widget | Input and interaction |
| --- | --- |
| `carousel` | Supply one or more static `image` children. They share a positive width-to-height ratio, default 1.6. Tap either half, swipe one page, or use Left, Right, Home or End. Paging stops at the ends. Use `bind:value` with a string index to synchronize selection with a search result. Programmatic selection does not emit another change. Set `top` in logical pixels on the `indicators` part to move the dots. Give the part zero height to supply your own page indicator. |
| `bottom-sheet` | Use three increasing viewport percentages, default `25%,50%,90%`. The middle stop is initially selected. Drag or tap the handle, or use Up, Down, Home or End. Ordinary child controls keep their input. Leave height on auto. The sheet resolves its current height before measuring children. Style the `handle` part separately. The app controls dismissal, scrolling and focus. |
| `number-flow` | Bind a formatted string with `bind:text`. Use Toad's `to_str` for numeric input. Changed ASCII digits roll over the specified duration in milliseconds, default 260. Commas and decimal points stay fixed. Keep currency symbols in a separate label. Other text changes immediately. |
| `input-otp` | `length` accepts 1–12 slots, default 6. Bind a string through `bind:value` to keep leading zeros. A full code paste replaces the current value. Input and paste retain ASCII digits only. `on:change` carries the filtered value. Enter emits `on:submit`. |
| `sortable-list` | Bind newline-separated, nonempty labels with `bind:text`. Drag a row or use Up, Down, Home and End to select it. Hold Alt with a navigation key to move it. Escape or focus loss cancels a drag. `on:change` returns the full reordered string in `event.value`. Rows divide the available height equally. |
| `command-palette` | Provide static `command` children with a unique nonempty `value`, a label (attribute or text), optional `keywords` and a `hint`. Add `src` and a positive width-to-height `aspect` (default 1) to show a cropped thumbnail and stack the hint below the label. `bind:value` holds the query. Up and Down select a result. Enter or a tap emits its ID in `on:submit`. |
| `date-range` | Set inclusive `min-date` and `max-date` in YYYY-MM-DD format. `max-nights` defaults to zero for no extra limit. The second valid date emits `on:change` with the ISO interval, start, end and night count. |
| `toast` | Bind a string with `bind:value` to show a message. An empty string closes it. An optional `action` label enables `on:submit`. Swipe, use the close button or press Escape to dismiss it. |
| `tooltip` | Set `anchor` to a trigger ID and supply the message with `bind:text`. Choose `top`, `bottom`, `left` or `right` for `side`. The tooltip flips and shifts within its parent and the viewport. |
| `data-table` | Supply `column` definitions, followed by `row` elements with unique string values and one `cell` per column. Tap a header to sort or reverse the order. `bind:value` tracks the selected row ID across sorts. |
| `dropzone` | The host supplies a single file name and byte count. Configure `accept` with comma-separated extensions and `max-bytes` with a positive integer. Only accepted metadata changes the selection. |

The carousel and sheet accept a zero-based `index` and send a string index in
`event.value` on a committed change. Set the viewport, call
`Box::update_time` before rendering, and use `Box::needs_animation_frame()`
to schedule further frames while settling. The widgets honor the host's
reduced-motion setting. [Widget tests](../tests/components/test_widget_contracts.cpp)
cover gestures, resizing and animation. [The gallery test](../examples/mobile_patterns/test_gallery.cpp)
exercises the XML bindings through application events.

Use the same destination IDs for the search results and carousel indices.
The search matches substrings of labels and aliases, ignoring ASCII case.
Include pinyin aliases explicitly. The demo supplies its own search terms.

```xml
<command-palette id="find" tabindex="0" bind:value="$trip_query" on:submit="select_trip"
                 placeholder="搜索目的地" empty="没有匹配的行程">
  <command value="0" label="雪山漫游" keywords="xueshan snow 徒步" hint="5 晚"/>
  <command value="1" label="沙漠观星" keywords="shamo desert 露营" hint="3 晚"/>
</command-palette>
<date-range id="dates" tabindex="0" min-date="2027-01-01" max-date="2028-12-31"
            max-nights="14" locale="zh-CN" on:change="set_dates"/>
```

To preselect a stay, supply both `start-date` and `end-date` in ISO format
or call `DateRangeWidget::set_interval(start, end)`. The end must follow the
start. The range must meet the date and night limits. Preselection moves the
cursor to the start without firing `on:change`. While the user picks a new
end, the last committed interval remains available.

A stay from January 31 to February 3 sends `2027-01-31/2027-02-03` in
`event.value`, the two ISO dates in `event.item_id` and `event.series_id`,
and `3` in `event.item_value`. Choosing an earlier day starts a new range.
Focus loss discards a pending start and restores the committed selection.
Use the arrows to move a day or week, Page Up and Page Down to change
months, Home and End for month boundaries, and Enter or Space to pick.
Weeks start on Monday. Supported locales are `en` (default), `zh` and `zh-CN`.
Style the `endpoint` part with `background-color` and `color`. The `range`
part supplies the band color. For search, the `field` part sets the input
surface, `highlight` sets the active row and accent color, and `hint` sets
secondary text. See the [trip styles](../examples/mobile_patterns/styles/trip.css)
and the [migration table](APP_MIGRATION.md#表格与移动选择器).

#### Compare fares and attach a local document

The flight picker uses the header and row drawing code from `TableWidget`.
Use `data-table` to add relative column widths, a fixed header, a scrollable
body, row selection and sorting to a static XML model.

```xml
<data-table id="flights" tabindex="0" value-column="fare"
            bind:value="$flight" on:change="pick_flight">
  <column field="flight" title="航班" width="55"/>
  <column field="fare" title="单价" width="45" sort="number" prefix="¥"/>
  <row value="LK 207"><cell>LK 207</cell><cell>1680</cell></row>
  <row value="NV 318"><cell>NV 318</cell><cell>1240</cell></row>
</data-table>
<dropzone id="proof" tabindex="0" label="添加出行凭证" locale="zh-CN"
          accept=".jpg,.jpeg,.png" max-bytes="10000000" on:change="proof_changed"/>
```

Use unique column fields and row IDs. Text sorts lexically. A numeric
column requires finite numbers and adds its optional prefix only when
drawing. Equal keys keep source order in either direction. Sorting preserves
the selected ID and emits no change. The first tap on a column sorts in
ascending order by default. Set `descending-first="true"` to start with
the largest value. By default a second tap on a selected row clears it.
Set `allow-deselect="false"` to retain that selection. Use
Left and Right to focus a header, Up and Down to move between rows,
Home to return to the header, End for the last row and Enter or Space to
activate. A drag scrolls the rows without selecting one.

With `value-column="fare"`, selecting NV 318 sends `NV 318` in
`event.value`, `fare` in `event.series_id` and `1240` in `event.item_value`.
Clearing sends an empty ID with no item. The [Toad example](../examples/mobile_patterns/scripts/trip.toad)
multiplies the selected fare by party size. Changing the destination
clears the fare and retains the attachment for the current session.

The host owns the file picker. Use `DropzoneWidget::set_browse_callback`
or handle `on:submit` to request one file. For a synchronous picker inside a
dispatched event, call `offer(name, bytes)`. For an asynchronous result or
an external drop, dispatch a targeted event on the UI thread after
resolving the current element. The [Android host](../examples/mobile_patterns/android_host.cpp)
uses this path.

```cpp
auto event = gUIkits::Event::file_drop(*proof, display_name, byte_count);
auto result = application.dispatch_event(event);
```

Set `set_drag_over(true)` while a drag is over the control and clear it on
exit. A valid file sends its base name in `event.value` and its size in
`event.item_value`. A canceled picker needs no event. Rejected replacements
keep the previous file and set `data-state="error"` with `data-error` equal
to `name`, `type` or `size`. A tap on the remove button, Backspace or Delete
clears the selection. Supported locales are `en`, `zh` and `zh-CN`.

The demo accepts a positive reported size up to 10,000,000 bytes and
matches extensions without regard to ASCII case. These are metadata checks.
The widget never reads the file, retains a URI or transfers data. An
application that needs file contents must handle that separately.

#### Give feedback on the current action

Use feedback where the user made the change. In Pocket UI, **费用明细**
opens a calculation beside its button and **撤销** restores the order
that preceded the latest drag. Undo leaves the quote and reservation intact.

```xml
<button id="cost" aria-describedby="breakdown" on:click="toggle_price">费用明细</button>
<tooltip id="breakdown" anchor="cost" side="top" bind:text="$breakdown"
         bind:attr_data-open="$price_open" focusable="false"/>
<toast id="undo" type="success" duration="5400" action="撤销" tabindex="0"
       bind:value="$order_feedback" bind:attr_data-key="$order_revision"
       on:submit="undo_order"/>
```

Place the tooltip after its trigger in an overlay parent large enough for
the bubble. Set a fixed width and height, absolute positioning and
`pointer-events: none`. By default an anchor shows its hint on focus or
after the hover delay. For explicit control, bind the string `"true"` or
`"false"` to `data-open`. Set the hover delay in milliseconds with the XML
`delay` attribute (default 500). Use `gap` for anchor spacing and the host's
`background-color` and `color` for the surface and text. Set `width` or `height`
to `0px` on `[part=arrow]` to hide the pointer. The resolved side is available
in `data-side`. A missing or fully clipped anchor has no visible hint.

Closed toast hosts are inert. Keep them mounted to let the CSS opacity
transition finish, or set `display: none` on `[data-state="closed"]` to reclaim
space immediately. Use `type` values `default`, `info`, `success`, `warning` or
`error`. The duration is in milliseconds, with zero for persistent messages.
Change `data-key` to restart the deadline for repeated text. Holding the
toast, hovering with a mouse or focusing it by keyboard pauses the timer.
The optional action uses `color` on `[part=action]` and emits the
message in `event.value` on tap, Enter or Space. Dismissal clears the bound
value. See the [example styles](../examples/mobile_patterns/styles/trip.css)
for the overlay and closed-state rules.

The OTP field uses one native editor. In Pocket UI the Android host
[replaces the complete input value](../examples/mobile_patterns/android_host.cpp)
through application events. Set `gap` on the host and style the `cell`,
`focus`, `selection` and `caret` parts. Verification belongs
to the application. The local demo compares with a fixed example code.

```xml
<input-otp id="code" length="6" bind:value="$code" on:change="edit_code" on:submit="confirm_trip"/>
<sortable-list id="steps" tabindex="0" bind:text="$plan" on:change="reorder_trip"/>
```

Set the backgrounds of `row` and `active` and the color of `ordinal`.
See the [mobile control example](APP_MIGRATION.md#移动控件弹窗与加载动画).
This list supports single-line labels. For a nested widget, a change also
reaches ancestor handlers. In the sheet handler, compare `event.target.id`
with `event.current_target.id` before reading a sheet index. The sample
[controller](../examples/mobile_patterns/scripts/trip.toad) also saves the updated
order in `reorder_trip` so that recalculating a quote preserves the plan.

### Clip content and present a three-position sheet

[Pocket UI](../examples/mobile_patterns/README.md#detail-views) uses
[RenderCommandList](../include/gUIkits/render_command.h) to clip the image,
gradient and any other content drawn before the matching restore. Paint
the exterior shadow first. Pass `true` for continuous corners, or omit the
last argument for a circular arc.

```cpp
commands.save();
commands.clip_rounded_rect(0, 0, 304, 184, 20, true);
commands.draw_image(path, 0, 0, 304, 184);
commands.restore();
```

Check `box.renderer_capabilities().rounded_clip` when choosing a template.
gCanvas intersects a sampled convex contour with the current clip. The
renderer limits intersections to 64 vertices. A positive radius on an
unsupported backend fails validation before replay. A zero radius uses
rectangular clipping. Rebuild C++ clients and graphics adapters together
after updating the renderer interface.

For a persistent place sheet, keep one [interaction::SnapSheet](../modules/interaction/include/gUIkits/interaction/snap_sheet.h)
per mounted screen. Call `resize(compact, middle, expanded, contentHeight)`
in logical units after insets change. The sheet starts at the middle stop.
Call `begin(y, ms, onHandle)`, `move(y, ms)`, then `end(ms, cancelled)`.
Drag the handle to reposition the sheet. A drag in the content can continue
past the expanded stop and scroll the list. Draw its top at
`viewportHeight - sheet.height()` and subtract `sheet.scroll()` from the
list origin inside a clip. Use `snap(0)` through `snap(2)` for buttons and
keyboard navigation. Repaint while `advance(deltaMs, reducedMotion)` returns
true, including the final step. See the [detail controller](../examples/mobile_patterns/details.cpp).

### Keep a map or photo under the pinch centroid

Store a [interaction::PanZoom](../modules/interaction/include/gUIkits/interaction/pan_zoom.h) with the view.
Use logical units relative to the visible viewport. For a map, compute a
cover layout on each sheet or viewport resize. For a photo, supply the
fitted image dimensions directly. The caller chooses a gesture owner and
passes the previous centroid and its movement to `magnify`.

```cpp
using gUIkits::interaction::PanZoom;
PanZoom camera; // Keep this between input events.
auto layout = PanZoom::Layout::cover(width, mapHeight, imageWidth, imageHeight);
camera.clamp(layout);
camera.magnify(layout, 3.f, previousX, previousY, scaleFactor, deltaX, deltaY);
auto image = camera.bounds(layout);
out.draw_image(asset, image.x, image.y, image.w, image.h);
float pinX = image.project_x(u); // u and v are normalized image coordinates.
float pinY = image.project_y(v);
```

For a drag, add the displacement to the pan offsets captured on press and
call `clamp(layout)`. Use `reveal(layout, u, v, safeBounds)` after selecting
a marker to keep it clear of controls as far as the image edges allow.
Use the same projected coordinates for drawing and hit testing. See the
[map and photo gestures](../examples/mobile_patterns/details.cpp) and
[hotel map](../examples/mobile_patterns/extras.cpp).

### Use cover colors and bounded effect surfaces

[MeshGradient](../include/gUIkits/mesh_gradient.h) interpolates a 3 × 3 grid
of colors. The middle control point can move within the central 60% of
each axis. Reuse a pixel buffer and one named image with stable dimensions.
Sample the cover once on the renderer owner thread before drawing a frame.

```cpp
gUIkits::MeshGradient mesh;
gUIkits::MeshGradient::Pixels pixels;
mesh.colors = host.image_palette(coverPath);
mesh.center_x = .42f;
mesh.rasterize(pixels);
host.update_rgba_image("player-background", mesh.width, mesh.height,
                       pixels.data(), pixels.size());
```

Draw `player-background` with `RenderCommandList::draw_image`. The
[desktop host](../include/gUIkits/gcanvas_window_host.h) and
[Android example](../examples/mobile_patterns/android_host.cpp) use the
[same gCanvas adapter](../../shared/graphics/include/graphics/gcanvas.h).
The adapter reads retained RGBA source pixels, using at most 32 × 32
samples per cell and weighting color by alpha. No GPU readback is involved.
The [player](../examples/mobile_patterns/extras.cpp) adjusts saturation,
mixes in authored accent colors and darkens the lower rows for white
controls. Recompute only while visible and changing. Keep media timing
independent from decorative motion.

For a list of placeholders, share one compound path across the sweep.
Separate gradient paints can exhaust the backend's per-frame path texture
budget even if their stops match. Keep placeholder geometry aligned with
the final rows and block selection until results arrive.

### Sample the scene behind floating controls

The [Pocket UI host](../examples/mobile_patterns/android_host.cpp) installs
[AndroidStyleBackdrop](../modules/mobile/android_style_backdrop.h) on a
GLES3 window. Both `backdrop-filter: blur(12px)` and its WebKit alias sample
earlier paint in the same frame. The control's own background, border,
icons and labels render on top of the filtered pixels. Give the background
some transparency to make the underlying scene visible.

In [board CSS](../examples/mobile_patterns/styles/board.css), use one
of the following utilities in `@apply`. The named utilities also work as
classes in the built-in utility catalog. The separate typed `native-paint`
profile is unchanged.

| Utility | Blur extent in logical pixels |
| --- | --- |
| `backdrop-blur-none` | Disabled |
| `backdrop-blur-xs` | 4 |
| `backdrop-blur-sm` | 8 |
| `backdrop-blur-md` | 12 |
| `backdrop-blur-lg` | 16 |
| `backdrop-blur-[11px]` | Custom pixel length in a native recipe |

```json
[
  {
    "targets": [[{"class": ["map-glass"]}]],
    "apply": "rounded-[22px] backdrop-blur-[11px] bg-[#f9fbff9c]",
    "set": [["box-shadow", "0 4px 13px rgba(21,35,57,0.16)"]]
  }
]
```

1. Create a `mobile::AndroidStyleBackdrop` with the window's
   `AndroidPresentation`. Pass `true` as the fourth argument of
   `presentation.attach` to enable external presentation.
2. Call `box.set_backdrop_compositor(&backdrop)` once. The box borrows
   the compositor. Keep it alive for the box lifetime or detach it with
   `nullptr`. Call `box.update()` as usual inside `presentation.render`.
3. Call `backdrop.shutdown()` before suspending or replacing the surface.
   The next eligible frame rebuilds the resources. Closing the last glass
   control releases the scene texture.

The [renderer](../src/render/render_manager.cpp) collects a single scene for one
or two consecutive, non-overlapping controls. Use an opaque clear color,
a uniform corner radius, a blur up to 16 logical pixels and at most one
outer shadow. Translation and scrolling are supported when the full mask
fits inside its ancestor clips. Rotated, scaled, partially clipped or
translucent groups, isolated layers and retained renderers use the ordinary
paint path. That path applies the compatibility blur to the element's own
background when the backend supports blur. It does not sample prior paint.
Keep a legible background on the control for this case.

The [GLES compositor](../modules/mobile/android_backdrop.h) keeps the scene
on the GPU. Its RGBA8 base level holds up to 4,194,304 pixels (16 MiB).
Four smaller mip levels add about 5.3 MiB at the limit. They smooth thin
lines before a 5 × 5 blur inside each mask. There is one display swap.
Custom canvas hosts can also supply a [BackdropPlan](../include/gUIkits/backdrop.h)
directly and paint their own transparent foreground.

On desktop and over-budget Android screens, Pocket UI uses
[explicit map and pass sources](../examples/mobile_patterns/drawing.h)
and opaque photo controls. Without blur or rounded clipping, the map
and pass controls also use opaque surfaces.

The [device pixel test](../modules/mobile/tests/android_backdrop_test.cpp)
runs on a private EGL surface. Build it with the Android NDK and run the
arm64 executable on the target device. It checks the two masks at three
pixel densities, changes the underlying scene, removes one mask and checks
that the remaining control stays sharp. It also checks for visible banding
over single-pixel stripes. From the repository root with an NDK compiler
and ADB on your path, run the following on an arm64 test device.

```sh
clang++ --target=aarch64-linux-android28 -O2 -static-libstdc++ -std=c++17 -IgUIkits/include gUIkits/modules/mobile/tests/android_backdrop_test.cpp -lGLESv3 -lEGL -llog -o backdrop-test
adb push backdrop-test /data/local/tmp/guikits-backdrop-test
adb shell 'chmod 755 /data/local/tmp/guikits-backdrop-test && /data/local/tmp/guikits-backdrop-test'
adb shell rm -f /data/local/tmp/guikits-backdrop-test
```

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
with the `native` preset. The [Android lifecycle test](RELEASE_CHECKS.md)
also checks that a theme change has an intermediate frame and settles, then
checks for motion after a swipe and a stationary preview after touch-down.
These pixel checks skip when Android animations are disabled.

## Navigate with interactive back

Use [NavigationStack](../modules/interaction/include/gUIkits/interaction/navigation.h) for routes owned by
the UI thread. Keep editor state and scroll positions in the page model.
Each route can carry its own key or parameters. The root always stays in
the stack.

```cpp
enum class Page { List, Detail };
gUIkits::interaction::NavigationStack<Page> pages{Page::List};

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
`gUIkits::motion::SharedElement<Rect>{source, destination}.sample(progress)`.
The rectangle type has four float members `x, y, w, h`. Skip the shared
animation when the target row is clipped or filtered out.

[Pocket UI](../examples/mobile_patterns/art.cpp) uses the same bounds
interpolation for destination and hotel photos. Recompute the source
rectangle from the current selection and scroll offset. Paint a single
image above the two views, using the same centered cover crop for the
thumbnail and the moving frame. Return painting to the originating
view when the transition settles, including after an interruption.

On Android, [BackGesture](../modules/mobile/android/java/org/guikits/mobile/BackGesture.java)
registers a callback while the foreground screen owns Back. Telemoji and
[Pocket UI](../examples/mobile_patterns/README.md) opt in through their
manifests. API 34+ supplies progress and API 33 supplies invocation.
Older devices use `onBackPressed`. Implement `onBackStarted(progress, fromRight)`,
`onBackProgressed(progress)`, `onBackCancelled()` and `onBackInvoked()`.
Cancel the current preview before disabling the callback.
[Non-edge input](https://developer.android.com/reference/android/window/BackEvent#EDGE_NONE)
can invoke Back without starting an interactive preview.
On iOS, [TelemojiController](../examples/telemoji/ios/ios_host.cpp)
uses a left-edge pan and projects the release velocity to choose between
completion and cancellation. Popups and selected messages take priority.
The two-pane layout leaves the conversation visible when exiting selection.

### Check navigation

Run `slate test --preset native --filter test_guikits_telemoji_smoke`
and `slate test --preset native --filter test_event_dispatcher`.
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
sequence with [MarkdownWidget](../include/gUIkits/components/markdown_widget.h)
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

Set the order in [notes.css](../examples/android_notes/src/main/assets/notes.css).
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

Use an in-app [NotificationWidget](../include/gUIkits/components/notification_widget.h)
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
Desktop `Adaptive` mode keeps Motion advancing while active and skips
presentation on clean ticks. See [desktop scheduling](GUIKITS_DESKTOP_DESIGN.md#桌面帧调度).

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
