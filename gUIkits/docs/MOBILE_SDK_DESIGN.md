# Mobile SDK design

**Proposal for review.** The first deliverable is one shared Camera Preview
screen that runs on Android and iOS. A second app must be able to take a
photo and attach it without copying any of the camera screen's platform
code. New API names below describe proposed C++17 contracts. For working
targets see [Mobile porting](MOBILE_PORTING.md) and
[Media capabilities](MEDIA_CAPABILITIES.md).

## Implementation status

P0.1 now has a [camera session](../modules/mobile/include/gUIkits/mobile/media_session.h),
[Android capability discovery and presentation](../modules/mobile/video/README.md#preview-lifetime-on-android)
and [asynchronous voice cancellation](../modules/mobile/voice/README.md#ownership-and-shutdown).
Camera Preview and [Telemoji Camera](../examples/telemoji/README.md#embedded-android-camera)
now share one Android screen, native provider and C++ mode policy.
[PhotoScreen](../modules/mobile/include/gUIkits/mobile/camera_screen.h) owns the JPEG
attachment transitions and controls for Android and the [opt-in iOS route](../examples/telemoji/README.md#embedded-ios-camera).
[PhotoLayout](../modules/mobile/include/gUIkits/mobile/photo_layout.h) computes the safe-area
layout and styles. Both hosts render the resulting model with native views.
The Android standalone app uses [PreviewLayout](../modules/mobile/include/gUIkits/mobile/preview_layout.h)
for its capture, HDR and RAW editing tools. Both layouts share the same C++ viewport calculations.
Default chat builds keep the system picker. P0.2 still needs an iOS standalone host,
an Xcode build and iPhone tests. The gCanvas extraction remains in P0.3.

## What an app author writes

| App decision | SDK responsibility | Native project responsibility |
| --- | --- | --- |
| Choose a screen, input and result | Mount the same C++ screen in a native route or a shared stack | Supply a view or controller and one navigation owner |
| Require JPEG, prefer HLG, allow SDR display | Negotiate one supported device configuration and report the actual display mode | Register platform adapters, permissions and purpose strings |
| Show, retake, attach or discard | Keep a valid still until release, hand off an owned attachment or report failure | Implement system pickers and storage access |
| Decide what survives navigation or logout | Version drafts, retire obsolete results, reconcile pending actions | Supply private storage, scheduler and notification entry points |
| Choose music, recording, communication or playback | Arbitrate resources and deliver changes in device, route or focus | Translate native callbacks and apply platform audio policy |

A screen owns user intent. A process can exist without a screen. A device
can outlive the initiating callback, and a photo can outlive its camera.
The SDK gives each a separate owner.

```mermaid
flowchart TD
  A["Shared app screen and model"] --> S["ScreenSession · UI owner"]
  S --> U["gUIkits application, Box, navigation"]
  S --> C["Typed service clients"]
  U --> R["Toad via registry, dispatcher and completion mailbox"]
  C --> D["Process-owned media and system services"]
  R --> D
  E["Activity, scene, OS wake"] --> H["Native host"]
  H --> S
  H --> D
  D --> T["TurboMedia or platform devices"]
  D --> W["Ordered storage and OS jobs"]
  T ==>|"bounded frames / PCM"| P["Presenter, encoder or audio output"]
  U --> G["gCanvas UI context"]
  P --> V["Optional video surface"]
  G --> N["Native composition"]
  V --> N
```

Thin arrows carry control or ownership. Media buffers follow the separate
data path. The [camera contract](CAMERA_SESSION_DESIGN.md) specifies how a
frame becomes a visible still, including cancellation and failure.

## Build on what exists

| Owner | Reuse now | Proposed addition |
| --- | --- | --- |
| App | [Notes model](../examples/android_notes/notes_screen.cpp), [Telemoji](../examples/telemoji/app.cpp) | Screen factory, domain store, action policy and user-visible fallbacks |
| gUIkits | [DesktopApplicationBuilder and DesktopApplication](../include/gUIkits/application/application.h), [NavigationStack](../modules/interaction/include/gUIkits/interaction/navigation.h) | A thin mobile session around the current application. Preserve its public ABI and desktop loop |
| gUIkits Mobile | [Device adapters](../modules/mobile/module.json), [media targets](../modules/mobile/media/README.md) | Typed clients, device leases, media sessions, platform registration, view bindings and capability snapshots |
| Shared runtime | [CFlow task ownership](../../shared/runtime/README.md) | Process-owned executor lifetime, cancellation and ordered writes. Use dedicated serial owners for devices |
| TurboMedia | [Selected components](../modules/mobile/voice/stage.py) | Raw device I/O, codec and transport implementations where supported. Keep Android Camera2 and Apple AVFoundation paths for unsupported profiles |
| gCanvas | Context, image, Android EGL host and Metal backend | Optional video presenter after the [extraction gates](#migration-and-release-gates). Keep device policy outside the renderer |

Retain the [screen host contract](MOBILE_APP_DESIGN.md) for viewport,
IME, accessibility and frame order. This document defines the service
and lifetime design shared by those hosts. The [event contract](MOBILE_SYSTEM_EVENTS.md)
governs delivery without a mounted screen.

### Scope and identity

| Lifetime | Owns | Ends when |
| --- | --- | --- |
| Process | Immutable provider catalog, device arbitration, app stores, executors and OS work registrations | Orderly shutdown drains admitted work. Recovery never assumes shutdown ran |
| Account | Data namespace, cache, pending domain operations | Logout invalidates the account generation, cancels work and removes private references |
| Scene | Foreground and privacy policy, navigation owner, permission presenter | Native scene disconnects. Another scene cannot inherit its device |
| Screen | Application generation, controller, clients, subscriptions, view bindings | Route removal or application replacement retires delivery |
| Media session | Device lease, stream revision, queues, deadlines, negotiated config | Close or interruption stops the producer and returns the lease after quiescence |
| Presentation | Target ID, surface revision, viewport and renderer | Detach revokes submission rights. Reattach uses a new revision |
| Asset | Immutable bytes or a private file reference with metadata | Last owning reference expires or a durable import commits |

Keep a process-local directory of opaque IDs and generations. Resolve each
ID on its owner before use. Native callbacks carry values, never widget
pointers. A surface revision guards drawing. A stream revision guards
device events. Neither changes the identity of an already captured asset.
Application tokens are unique within their owning application, so include
the screen identity when indexing shared endpoint work across scenes.

### Commands, events and data

1. Configure an immutable [service registry](../include/gUIkits/service_registry.h)
   per application from the provider catalog. Explicitly declare allowed and
   required capabilities. Missing required providers fail preflight. Optional
   features remain queryable. A registration never grants OS permission.
2. Implement each service as a typed domain operation with two entry paths.
   Native C++ callers use a typed client bound to the screen owner and
   checked against the same manifest. Toad
   callers use a thin adapter implementing `IApplicationServiceEndpoint`.
   Both invoke the same operation and policy. The adapter alone owns the
   existing [script request token](../include/gUIkits/application_service.h).
   Use a screen-scoped operation ID for C++ calls. Never consume both the
   raw and scripted completion of a single request.
3. Run [dispatcher](../include/gUIkits/application_service_dispatcher.h)
   work on the UI owner with bounded pumping. The endpoint copies accepted
   inputs. Rejection retains nothing and emits no endpoint completion.
   A failed submit follows existing dispatcher error handling. Every accepted
   operation records one terminal outcome. Cancellation requests a stop.
   The winning completion may already have committed an asset or store write.
4. Reserve a bounded result slot before accepting work. A worker fills it
   and signals the owner. The owner drains via the appropriate client or
   completion sink. Respect the existing one-attempt endpoint contract.
   Limit outstanding operations to available completion credits shared with
   other producers. If a post still fails, release unclaimed assets, record
   the boundary error and retire the affected scope through the host's error
   path. Never turn a failed post into a second domain operation. A retired
   screen may suppress UI delivery. Cleanup still runs.
5. Coalesce replaceable state such as playhead or route snapshots by
   session and revision. Preserve terminal results, interruption and device
   loss. Avoid polling an idle screen. Wakes carry no payload. Schedule
   a bounded drain on the owner even when presentation is suspended.
6. Pass small versioned values through the [mailbox](../include/gUIkits/application_completion.h).
   Its default payload bound is 64 KiB. A 1080p P010 frame is 6,220,800 bytes.
   Pass a scoped asset ID in a result. The receiver claims the asset from
   the store on delivery. Rejected, suppressed, expired or unclaimed
   results release their references. Keep samples, bitmaps, pointers and
   OS handles out of script payloads.

Example operation names follow the registry's capability and operation
split. These are proposed descriptors. Register only selected providers.

| Capability | Operations | Success means |
| --- | --- | --- |
| `camera` | `inspect`, `open`, `preview`, `capture`, `stop`, `close` | Open returns a session. Preview succeeds on first submitted frame. Capture returns an owned asset |
| `media` | `present`, `clear`, `retain`, `release` | A presentation result reports the actual transfer and fallback. Retain extends a scoped reference |
| `audio` | `play`, `record`, `finish`, `route`, `stop` | A start result identifies the actual route and format. Finish returns a clip or a failure |
| `documents` | `load`, `save`, `recover`, `discard` | Successful writes identify the committed revision |
| `notifications` | `status`, `request_permission`, `schedule`, `cancel` | The OS accepted the request. Delivery is a separate event |

### Who calls what

* At startup the native shell registers adapters once. Each scene creates
  a screen session with allowed services and a navigation owner. Create
  the dispatcher after building the application. Install the weak wakeup
  before admitting work. Keep application generation separate from scene ID.
* An app references typed clients through the screen scope. A script uses
  the same capability and operation pair. A proposed version 1 capture
  payload is `{"v":1,"lens":"back","format":"p010_hlg","max":[1920,1080]}`.
  The adapter validates the schema, positive bounded dimensions and enums
  before admission. Reject unknown versions. Never trust a caller-supplied
  account, owner, pointer or filesystem location.
* A successful capture payload might be
  `{"v":1,"asset":"a17","format":"p010_hlg","width":1920,"height":1080}`.
  Keep the request token in the existing envelope. Resolve the ID only
  within the originating scope. To cross a route, the app explicitly
  transfers ownership before dismissal. Error codes such as
  `camera.permission_denied` and `camera.first_frame_timeout` identify
  distinct recovery actions. Localize messages in the screen.
* The dispatcher already retains a synthesized submission failure when
  [its mailbox is full](../modules/controller/application_service_dispatcher.cpp).
  That path is distinct from an accepted endpoint's terminal post. Test
  both under backpressure and while the route closes.

## Scheduling and interruption

| Owner | Work and limits |
| --- | --- |
| Main thread | Native lifecycle, permission UI, screen mutation, layout and UI presentation. No device open, file decode or worker join |
| Serial media control | One writer per session. Order transitions, enforce leases and timeouts. Never serialize all apps behind one camera |
| Device callbacks | Validate metadata, copy or retain with a bounded lifetime and return. PCM uses the preallocated ring. No UI, synchronous I/O or GPU wait |
| Video owner | Own its graphics context or command queue. Take newest preview only. Track dropped frames, last input and last successful submit separately |
| Bounded compute and storage | Use LatestTask for replaceable previews. Preserve ordering per document for writes. Reject admission visibly when full |
| Native background entry | Persist work identity, run within the OS allowance, acknowledge once on completion or expiry. No UI or GPU dependency |

Use a monotonic clock for deadlines. Record queue depth, frame age, first
frame latency, drops, stop duration, fallback reason and stale callbacks.
Exclude private content and raw media. A timeout invalidates a result.
It does not prove that a device or surface has been released.

**Stop and close.** Revoke new work first. Ask each producer to stop,
detach the target, then retire its resources on the correct owner. Keep
the worker state and sink alive until callbacks quiesce. Poll scoped joins
with zero timeout where available. A retiring generation no longer owns
the visible UI. Keep draining its service bookkeeping until it can shut
down. A subsequent client sees `Busy` while an exclusive device is retiring.
Never release the lease early to make the next open appear successful.

On Android, surface destruction must end window access before returning.
The [camera design](CAMERA_SESSION_DESIGN.md#surface-and-device-lifetimes)
isolates this barrier from device close. Do not replace the existing wait
with a timeout that leaves a renderer using an invalid window.

## App state, navigation and services

**Navigation.** Give each route one owner. Native stacks own embedded
screens. A full-window shared app uses `NavigationStack`. Back first ends
composition or a transient panel, then resolves dirty state, then pops
or yields to the parent. A committed exit retires the route. Cancelling a
predictive gesture preserves the same generation. Restore stable route IDs
and validated inputs. Recreate capabilities and subscriptions on activation.

**Drafts.** Store a versioned record keyed by account and document ID with
base saved revision, edit revision and UTF-8 content. Persist edits off the
UI thread after a short debounce. Flush pending work opportunistically on
pause. Keep only ID, revision, selection and scroll in saved instance state.
A successful Save atomically promotes the captured revision and removes
only drafts at or below that revision. A later edit survives an older save.
On cold start restore the newest compatible draft, offer recovery for a
conflicting base, and preserve corrupt input for explicit recovery. A crash
can lose edits newer than the last committed draft. Expose that distinction
instead of reporting a queued write as saved.

**System services.** Typed clients expose permission status and prompts,
document picking, sharing, clipboard, haptics and reminders. Host adapters
declare per-operation support. Power, thermal state, networking, protected
data and audio routes are revisioned snapshots refreshed on resume.
Remote push and deep links produce account-scoped intents. Deduplicate,
authorize, resolve a foreground scene and acknowledge the domain effect.
A transport hint triggers reconciliation. It cannot by itself authorize a
route, open a camera or guarantee execution. Keep FCM, APNs, network sync
and long-running music services optional. Apply [cold-start and privacy
rules](MOBILE_SYSTEM_EVENTS.md) before revealing a restored screen.

## Media beyond the camera

The first release uses an exclusive lease per camera and per microphone.
A communication session requests compatible input and output together.
Acquire the pair atomically or roll back. Report `Busy` for a competing
scene. Audio focus and route changes stay with the platform adapter.
Do not silently replace an active call with a recording.

| Proposed client | Reuse | Required behavior before exposing it to apps |
| --- | --- | --- |
| Short voice notes | [Voice](../modules/mobile/voice/voice.cpp), Opus, [audio session](../modules/mobile/include/gUIkits/mobile/playback.h) | Move worker state out of the UI object. Separate send, discard, focus loss and async retirement. Return a durable clip ID only after import |
| File audio and duplex | [Platform adapters](../modules/mobile/voice/STREAMING.md) | Distinguish the existing PCM sink from a file player. Report route, focus and enabled effects. Preserve partial writes. Fail a required effect if unavailable |
| Video player | Existing video codecs and presenters | Own demux, tracks, buffering, clock, seek generations and end of stream. Use the audio output clock when present and a monotonic clock otherwise. Flush on seek and discard old decoder output |
| Video recorder | Negotiated camera, microphone and encoder | Probe simultaneous outputs. Translate timestamps to a common epoch, bound queues, report overflow, finalize a temporary container and commit atomically. Cancellation removes incomplete output |
| RTC | [Android publisher](../modules/mobile/include/gUIkits/mobile/rtc.h), duplex audio, optional video | Keep transport optional. Separate prepared, signaling, connected, receiving, reconnecting and ended. A call requires peer authentication, remote receive, pacing, jitter policy and participant state |

Only expose operations the selected provider implements. A raw codec has
no seek or container contract. A live preview can drop stale frames. A
recording needs an explicit discontinuity or failure policy. Local PCM
availability and a prepared publisher cannot establish a remote call.

## Migration and release gates

Keep the build graph additive. `guikits_mobile` is the proposed platform-neutral
session and policy target. It may depend on existing service interfaces and
runtime types. Native hosts provide concrete providers at the composition
root. Neither the shared application nor the camera policy should import
platform headers. Continue using the [component matrix](../modules/mobile/media/README.md).
No new default permissions or transitive dependency on codecs, RTC or GPU
for headless work. No Slate manifest changes are required by this proposal.

| Order | Change and owner | Evidence required to retire the old path |
| --- | --- | --- |
| P0.1 | gUIkits Mobile extracts lifecycle, status snapshots and async retirement. Adapt the existing [Voice cancel](../modules/mobile/voice/voice.cpp) and camera worker first | Delayed open and close, queue pressure and scope disposal leave UI responsive. No stale callbacks, hanging tokens or early device reuse |
| P0.2 | Move [Camera Preview](../examples/camera_preview/module.json) to one shared screen and the [camera contract](CAMERA_SESSION_DESIGN.md). Android first, then a device build on iOS | Pass the camera scenarios on Pixel and iPhone. Attach from Telemoji through the same provider with no second JNI or Objective-C++ camera implementation |
| P0.3 | gCanvas exports optional presentation primitives after the host contract stabilizes | Run one relocated SDK consumer and pixel comparisons per backend. Keep the gUIkits presenter until parity and rollback are proven |
| P1.1 | Migrate Pocket Notes and Telemoji to shared navigation, restore, system clients and accessibility | Recover a long draft after process death, preserve newer edits, test denied permissions, keyboard, Back, TalkBack and VoiceOver |
| P1.2 | Add audio clients, then player and recorder as separate optional providers | Route change and focus loss, playback seek, interrupted recording, playable finalized files, measured drift, memory and power under sustained load |
| P2 | Add remote notifications and RTC only with real providers and peers | Cold start, duplicate delivery, offline reconciliation, two independent peers sending and receiving, reconnect and interruption |
| Every step | Run [release checks](RELEASE_CHECKS.md), existing tests and new deterministic state traces | Android, iOS and Windows results named independently. Windows headless and UI tests prove policy reuse. Device support requires an actual Windows provider and device test |

Keep the working example selectable until its replacement passes its gate.
Record version, device, OS, requested and negotiated modes, duration and
errors with each device run. Mark missing evidence as unverified. The
[current support table](MEDIA_CAPABILITIES.md) remains the source of truth.
