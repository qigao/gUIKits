# Camera session and presentation design

**P0.2 is in progress.** The [standalone sample](../modules/mobile/video/README.md#preview-lifetime-on-android)
and [opt-in Telemoji camera](../examples/telemoji/README.md#embedded-android-camera)
reuse one Android screen, JNI bridge and [C++ mode and size policy](../modules/mobile/include/gUIkits/mobile/camera_screen.h).
The C++ session tracks acquisition, input and submission deadlines, and
release. Android supplies single-output capability snapshots, a bounded
live HLG queue and a separate video owner. The Android activity still owns permission UI and coordination.
Both Telemoji hosts render the C++ `PhotoScreen` attachment controls with
[shared geometry and styles](../modules/mobile/include/gUIkits/mobile/photo_layout.h)
and import a reviewed JPEG into the private store. The [iOS route](../examples/telemoji/README.md#embedded-ios-camera)
uses AVFoundation and still needs an Xcode build and iPhone tests.
A presentation timeout stops the preview and requires a retry. Automatic
target recovery and the standalone iOS host remain open. The Android
standalone screen already uses [portable capture and RAW layout](../modules/mobile/include/gUIkits/mobile/preview_layout.h).

Walk through [four interactive scenarios in Chinese](camera_session_walkthrough.html)
in a local browser. The illustrative traces use no camera, network or
native service. They demonstrate expected behavior for review.

## App contract

A camera route requests a device configuration. A `CameraView` binds an
output slot to the route and reports the last frame actually submitted.
An owned `Photo` can be shown, attached or discarded after the device
has closed. The camera never chooses a destination or uploads a photo.

Proposed C++17 usage inside a screen controller, shown as pseudocode.
The screen holds the session, view binding, photo and request handles.
All completions run on the screen owner and are suppressed after unmount.

```cpp
void CameraScreen::take_hlg() {
    CaptureRequest request;
    request.lens = Lens::Back;
    request.format = StillFormat::P010Hlg;
    request.limit = {1920, 1080};
    request.display = DisplayPolicy::PreferHdr;

    capture = camera.capture(request, [this](Result<Photo> result) {
        if (!result) return show_capture_error(result.error());
        photo = result.take();
        present_photo();
    });
}

void CameraScreen::present_photo() {
    presentation = view.present(photo, display_policy, [this](Result<Presentation> result) {
        if (!result) return show_display_error(result.error());
        show_ready(result.value().actual_output);
    });
}
```

The controller calls `capture` from a user action. A standalone capture
can open and release the device internally. When a preview already exists,
the negotiation below determines how to take the still. The screen changes
`display_policy` and calls `present_photo` again to compare HDR and SDR.
It does not request camera access again. Clear cancels pending presentation,
unbinds the photo and drops the route's reference.

| Public operation | Result and completion point |
| --- | --- |
| `inspect` | Immutable capability snapshot and revision. No prompt or device activation |
| `open` | Session and actual configuration after host authorization and device configuration. Does not imply a visible frame |
| `preview` | Stream ID after first successful submit to the requested view. Later health changes are session events |
| `capture` | Owned `Photo` after validation and transfer from borrowed storage. A still requires no attached display |
| `present` | Asset ID, view ID, revision, actual output and fallback reason after a successful submit. A compositor or physical display measurement is separate |
| `stop` | Stream stopped, callbacks drained and no additional input accepted. Repeating stop on a stopped stream succeeds |
| `close` | Device lease released after teardown. Coalesce callers waiting for the same close. An already retained photo survives |
| `attach` | App-owned attachment ID after the app store has committed a private copy or accepted ownership. A share chooser has a different result |

## Choose a configuration

Keep [compiled_media()](../modules/mobile/include/gUIkits/mobile/media.h)
as a build-time snapshot. Add a runtime query to the host provider. Query
camera, renderer and codec independently. A camera-free decoder or chart
must still be able to present HDR. A device already authorized for capture
may have no HDR display.

| Snapshot field | Values the app needs |
| --- | --- |
| Origin and freshness | Provider, device ID scoped to this enumeration, camera and display revisions, permission state and availability |
| Lens and controls | Facing, sensor orientation, zoom range, torch, flash, focus and exposure modes. Unreported values stay unknown |
| Capture configuration | Opaque native mode, exact rational frame rate or range, dimensions, simultaneous output set, transfer, primaries, matrix, range and bit layout |
| Display configuration | Output layer, supported transfers, pixel formats, headroom, SDR mapping, rotation, mirroring and target revision |
| Encoder configuration | Codec, profile, depth, extent, rate and hardware support when reported. Validate simultaneous recording before advertising it |

[RAW stills](../modules/mobile/video/README.md#raw-stills) require their
own size budget and single-shot capability. Preserve the original DNG
and its orientation separately from any disposable SDR thumbnail. The
Android sample holds an immutable DNG until clear, pause or explicit
export. A selected original survives the document picker pause. The
linear thumbnail supports GPU HLG and SDR presentation with a CPU SDR
fallback. Exposure, warmth, highlight and shadow edits leave the DNG and
device state unchanged. A separate Android export request snapshots edits
and develops an owned Bayer mosaic in row batches to a rotated 16-bit sRGB
PNG. A future attachment consumer must choose its own retention policy.

Return complete combinations. A camera that lists JPEG, RAW, P010 and preview
sizes separately has not proved simultaneous support. Keep the native mode
identity through open. Refresh on permission, device, display, route, power
or relevant thermal changes. A stale choice requires revalidation before
activation. Validate again at actual session creation.

1. Resolve the compiled provider and app manifest. Return `NotBuilt`,
   `NoHost` or `NotAllowed` before touching hardware when applicable.
2. Inspect passive metadata. If access is required to enumerate, report
   `NeedsPermission`. Only a current foreground gesture can prompt through
   the owning scene. Denial ends this operation without automatic retry.
3. Filter by required output set, transfer, lens, dimensions and rate.
   Rank valid configurations by caller preference, then size and rate
   within budget, then stable ID. Return the chosen mode and deviations.
4. Reserve the camera exclusively. Report `Busy` when held or retiring.
   Do not steal it from another scene. Open exactly the negotiated mode.
   If a provider rejects a combination, refresh its evidence and surface
   `UnsupportedCombination`. Do not consume a lower fidelity mode silently.
5. Negotiate presentation separately. `RequireHdr` returns a display
   failure on incompatible hardware. `PreferHdr` permits SDR tone mapping
   and reports why. `ForceSdr` preserves the original sample for comparison.

| Requested action | Selected behavior |
| --- | --- |
| JPEG from an idle screen | Capture once, close, decode off UI, honor EXIF or already rotated pixels, fit inside the slot |
| HLG still on an SDR display | Keep 10-bit source. Under `PreferHdr` map only the display. Show the actual output in the UI |
| HLG capture on a JPEG-only device | Return unsupported and offer JPEG as an explicit new choice |
| Still during preview | Use simultaneous outputs only if verified. Otherwise expose a pause-and-reconfigure plan. Run it only if the caller permits interruption |
| Change format during recording | Refuse a disruptive reconfiguration. Preserve the active file and original device lease |
| PQ test chart with denied camera permission | Open only the presenter. No camera discovery, prompt or lease |
| Camera lost after successful capture | End the stream. Retain the delivered photo and keep its display and attachment actions usable |

## State and cancellation

Track three independent pieces of state. A single `is_running` flag cannot
represent a closed camera with a visible photo or an open device awaiting
its first frame.

```mermaid
stateDiagram-v2
    [*] --> Idle
    Idle --> Authorizing : explicit action
    Authorizing --> Opening : grant and lease
    Authorizing --> Idle : denied or cancelled
    Opening --> Ready : configured
    Ready --> Starting : preview
    Starting --> Streaming : first submit
    Ready --> Capturing : one shot
    Capturing --> Ready : owned sample
    Streaming --> Ready : stop and drain
    Opening --> Closing : lost or cancelled
    Ready --> Closing : close
    Capturing --> Closing : abort
    Starting --> Closing : timeout
    Streaming --> Closing : interrupted or stalled
    Closing --> Idle : callbacks drained and lease returned
```

The diagram describes one exclusive session. Combined capture adds a
separate one-shot request to `Streaming` only for a verified configuration.
An implicit one-shot closes after `Capturing → Ready`. Any failure after
lease acquisition goes through `Closing`. Permission denial before acquisition
requires no close. While closing, retain the reason and reject new starts.

* **Asset** progresses from empty to copying to owned. The router publishes
  only an immutable owned photo. Replace the previous photo only after the
  candidate has been validated. Bound the screen to one held photo and one
  in-flight capture. Reserve the copy budget before accepting the request.
* **View** progresses from detached to bound, submitting and presented or
  failed. Changing display policy increments the presentation revision.
  Clearing or retiring a binding invalidates its pending results. A late
  success cannot overwrite a newer failure or mark the wrong photo visible.

```mermaid
sequenceDiagram
    actor User
    participant UI as Shared screen
    participant Device as Camera owner
    participant Store as Asset store
    participant GPU as Video owner
    User->>UI: Take HLG still
    UI->>Device: Capture with request and stream identity
    Device->>Store: Validate and copy before callback returns
    Store-->>Device: Owned photo ID
    Device-->>UI: Capture succeeded
    Device->>Device: Retire one-shot camera
    UI->>GPU: Present photo and binding revision
    GPU-->>UI: Submitted HLG or mapped SDR
    User->>UI: Compare SDR
    UI->>GPU: Same photo and new binding revision
    GPU-->>UI: Submitted SDR
    User->>UI: Clear
    UI->>GPU: Revoke binding
    UI->>Store: Release photo
```

For example, a late callback carrying stream 12 and target 5 cannot draw
after reattaching as target 6. The view can still present photo 23 on target
6 by issuing a fresh presentation. A device timeout on stream 12 must
never close a replacement stream 13.

An accepted command has one terminal outcome. Serialize completion and
cancellation on the control owner. If cancellation wins before publication,
release any later frame without a second completion. If a committed result
wins, deliver once to the matching scope or release it on suppression.
Separate the capture request ID, session and stream revision, surface
revision, asset ID and presentation revision. The same photo may have
several presentations. A newer surface cannot legitimize an old callback.

## Surface and device lifetimes

**Layout.** The shared screen declares a video slot, fit, crop, mirror,
z-order and semantic actions. First support one rectangular opaque slot
beside gUIkits controls. Keep the native layer outside the UI canvas and
position it from the same viewport revision. Do not assume transparency
or stencil clipping across native surfaces. Defer arbitrary overlapping
widgets and transformed slots until the backend supports composition.
One hit-test owner and one accessibility node represent each control.

**Data.** Borrowed [CameraOutput](../modules/mobile/include/gUIkits/mobile/camera_output.h)
planes expire with their callback. Validate format, stride, final row,
extent and byte budget before copying. Preserve source clock, timestamp,
orientation, mirror intent and color metadata with an owned asset. Apply
rotation once. Never represent a P010 buffer as a JPEG or playable file.
If the app cannot import the original, ask it to select an explicit export
format. Retain original bytes only under the app's retention policy.

* For SDR reuse [VideoFrames](../modules/mobile/video/video_frames.cpp) and
  [VideoSurface](../modules/mobile/video/video_surface.cpp). The current
  fixed-size three-slot queue consumes about 23.7 MiB at 1080p RGBA8
  before GPU storage. Recreate on extent change, with an explicit memory
  budget for overlap.
* For HDR, copy into bounded P010 storage or take a documented platform
  retention lease. Keep at most one pending preview frame, one being
  presented and one being produced. Drop obsolete pending frames. Bound
  GPU submissions independently. A 1080p P010 slot costs about 5.9 MiB.
  Account for stills, decode buffers and GPU copies separately.
* Camera callbacks cannot wait for presentation. The current Android
  [ImageReader callback](../modules/mobile/video/android/org/guikits/mobile/CameraOutputs.java)
  and [example JNI](../examples/camera_preview/android_host.cpp) must be
  separated before running device control and video presentation on distinct
  owners. Keep raw samples out of the application completion queue.

**Detach protocol.** On the UI owner, mark the binding unavailable and
increment its revision before posting any cleanup. The submitter must
acquire a short window-use guard that checks the revision and closing flag
atomically. Revoke admission, discard queued presents and signal the video
owner to detach with priority over ordinary work. An in-flight submission
keeps its guard until its last window access. Acknowledge detach only
after all guards are returned and the EGL surface is unbound and destroyed.
Do not clear or swap a revoked window during teardown. Native privacy
covering happens on the UI owner before detach.

Android's destruction callback must observe that acknowledgement before
returning. Start quiescence proactively on pause. Only the video owner's
window work can delay the final barrier. Device teardown, file I/O, codec
drain, worker joins and UI callbacks must never be dependencies of it.
A slow driver can still delay the barrier. Measure it and report excessive
waits. Do not return early while use is possible. Replacing a layer on iOS
retires the old binding and retains submitted Metal resources until GPU
completion. A zero extent or unavailable drawable suspends presentation.

**Resumption.** Re-evaluate permissions, privacy, display capabilities and
viewport. Rebuild a lost context on its owner. Re-present a retained photo
only if policy permits. The sample's default policy clears private photos
on pause. Never restart a cancelled capture or start the microphone from
a stale permission callback. Reopening live preview requires a valid visible
owner and explicit resume policy.

### Detect a frozen stream

Use independent monotonic timestamps for last accepted input and last
successful presentation. Use an independent timer owner so a stalled
device queue cannot prevent expiry. Proposed starting values for the
interactive camera sample are configurable, never hardware guarantees.

| Trigger | Behavior |
| --- | --- |
| No valid input within 8 s of issuing the native open | End with `FirstFrameTimeout`, revoke the stream and begin close |
| No new valid input for the larger of 2 s and five negotiated frame intervals | End with `StreamStalled`, mark the old image stale, release and offer retry |
| New input continues but no submit for 2 s on a valid, visible target | Report `PresentationStalled`, retire only that binding and offer renderer recreation |
| Surface absent, intentionally paused, one-shot already delivered or display clock suspended | Disarm the affected watchdog. Never classify a held still as a frozen stream |
| Device disconnect, permission loss or user cancellation | Invalidate immediately. Do not wait for watchdog expiry |

Rearm on **every** accepted frame. Timer events include the stream or
binding revision and observed last-progress timestamp. Ignore superseded
timer events. Report a stage, reason, retry eligibility and actual output
to the UI. Keep the original platform error for diagnostics. No automatic
retry loop or implicit second permission prompt.

## Migration map

| Existing code | Destination and order |
| --- | --- |
| [PreviewActivity](../modules/mobile/video/android-screen/src/main/java/org/guikits/preview/PreviewActivity.java) | Mode, extent selection and JPEG attachment controls are shared. Move standalone screen state and presentation policy into a portable controller |
| [CameraOutputs](../modules/mobile/video/android/org/guikits/mobile/CameraOutputs.java) and [VideoCapture](../modules/mobile/video/video_capture.cpp) | Separate providers behind one camera session. Preserve exact native modes, permission gating, exclusive use and the current SDR and JPEG paths |
| [JNI bridge](../examples/camera_preview/android_host.cpp) | Move plane conversion, checked IDs and release callbacks into the Android provider. The activity supplies lifecycle, permission UI, screen metadata and native views |
| [Android HDR](../modules/mobile/video/android_hdr_surface.cpp) and [iOS HDR](../modules/mobile/ios/hdr_surface.cpp) | Bind each presenter to a video owner. Keep the shared shader and current sample as comparison fixtures until gCanvas exports a compatible layer |
| [iOS camera outputs](../modules/mobile/ios/camera_outputs.cpp) | The [attachment controller](../modules/mobile/ios/photo_controller.cpp) owns an AVFoundation rear JPEG session. Validate interruptions on device and extend enumeration beyond that route |
| [Android projects](../examples/android/build.gradle.kts) and [iOS app builder](../modules/mobile/ios/build_app.py) | Both hosts can opt in to the JPEG attachment screen. Add the standalone iOS demo and preserve camera-free apps and chart-only access |
| [Telemoji attachments](../modules/mobile/include/gUIkits/mobile/attachments.h) | System picker remains the default. Verify the opt-in iOS handoff against the Android JPEG test |

## Acceptance traces

Run policy tests on Windows with a fake clock and controlled service
completions. Then require Android and iOS device tests for native behavior.
Run the [existing matrix](../modules/mobile/media/README.md#run-the-android-matrix)
separately. It does not open a physical camera.

| Trace | Required assertion |
| --- | --- |
| Permission denied, then select a PQ chart | Zero device opens. Chart displays via PQ or mapped SDR |
| Permission granted after leaving the screen | No device activation and no retired UI callback |
| JPEG acquired, decoder fails | Capture succeeds once. Display fails explicitly. Original stays available for retry or discard |
| HLG acquired, switch SDR then HDR | One capture, one photo ID, three distinct binding results, no second open |
| Cancel after open but before a late image | One cancelled result, zero retained images, lease eventually free |
| Second scene opens during retirement | Busy until the first provider confirms release. No competing camera open |
| Camera stops after the first frame | Continuous watchdog fires once. Still mode remains valid with no new frames |
| Rendering stalls while frames continue | Display failure reported separately. Queues and resident memory remain bounded |
| Destroy during submit, slow camera close, recreate at a new extent | No access after detach acknowledgement. New viewport applied. Neither device close nor UI polling blocks detach |
| Mailbox full or app generation replaced | No orphaned asset or duplicate callback. A subsequent request can still complete |
| Import into chat, clear preview, reopen chat | Attachment ownership survives clearing the camera. No camera or RTC dependency in the default chat build beyond its selected components |
| Lock or pause during a private still | Immediate cover, correct asset release and no stale frame on resume |

The migration is complete when Camera Preview and Telemoji share one
controller and provider implementation per OS, the existing JPEG and
10-bit display checks pass, and neither app contains device buffer handling,
graphics API calls or a camera-specific teardown barrier in its screen code.
