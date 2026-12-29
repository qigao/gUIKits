# Mobile system events

For working code, see [local reminders](MOBILE_FEATURES.md#schedule-a-local-reminder)
and [power and privacy](MOBILE_FEATURES.md#handle-power-and-privacy).

**Proposed contract** for the [gUIkits mobile host](MOBILE_APP_DESIGN.md).
[Pocket Notes](../examples/android_notes/README.md) implements a single
local reminder, low-power preview scheduling and scene privacy in its native
adapters. The provider-neutral router and remote push below remain proposed.

A chat message arrives while the phone is locked. The OS may display a
notification without running the app. If the user taps it, Telemoji should
open the right conversation once, after the user can see it. A missing push
must not leave the unread count permanently wrong. None of these operations
requires a running render loop.

## Three paths with different lifetimes

| Path | Examples | Owner and delivery |
| --- | --- | --- |
| Current state | Power saver, battery, protected data, permission, active scene | Native adapter samples on start and resume. The process stores a revisioned snapshot, with a separate record for each scene. Subscribers receive current values immediately and may skip intermediate values. |
| Incoming event | Push hint, notification response, deep link, memory warning | Native entry point validates and copies the event. The app handles work that has no UI dependency. Retain actionable user intent until a suitable scene can consume it. |
| App request | Ask for notification permission, schedule a reminder, cancel it, open settings | A mounted controller uses the existing application service dispatcher and completion mailbox. App-owned background work has a separate lifetime. |

The OS adapter owns permission prompts, registration tokens, notification
channels or categories, OS callbacks and deadlines. Shared C++ owns app policy,
deduplication and domain state. gCanvas only receives presentation decisions.
A [NotificationWidget](../include/gUIkits/components/notification_widget.h)
draws an in-app banner. It has no delivery role while the process is absent.

### State contract

| Field and scope | Values | What it controls |
| --- | --- | --- |
| `scene.activity` | detached, inactive, active, background | Input eligibility, animation clock and scene selection |
| `scene.surface` | absent, ready, lost | Whether GPU work is possible. A surface can outlive foreground activity. |
| `device.interactive` | yes, no, unknown | Suppress optional drawing when known non-interactive. Do not infer authentication. |
| `device.lock` | locked, unlocked, unknown, unsupported | Optional observation for the current Android user. iOS reports unsupported. |
| `data.protection` | available, unavailable, unknown, unsupported | Whether the relevant protected store can be used. The store must still handle access failures. |
| `power.saver`, `power.charging` | yes, no, unknown, unsupported | Reduce decorative animation, defer optional prefetch. Keep input, save and accessibility responsive. |
| `power.battery` | fraction in [0, 1] or unknown | Opt-in for apps with a concrete use. No polling loop. |
| `notifications.authorization` | unknown, not requested, provisional, allowed, denied, restricted | Whether to offer a prompt or settings link. Report only distinctions the OS provides. Keep per-channel settings separate. |
| `push.registration` | disabled, pending, registered, failed | Provider readiness, independent of alert authorization. Never publish the raw token to scripts. |

Unknown means a value may become available. Unsupported means that the
adapter cannot provide this observation. A snapshot also carries supported
features. Consumers must not interpret either case as a positive assertion.
Prefer an explicit policy like `canShowPrivateContent` over branching on OS
names in every widget.

### Subscribing from a screen

In this proposed C++ API, the screen owns its subscriptions. The process
owns the notification router. A power change never creates a screen.

```cpp
// During app startup, even on a cold notification launch
app.routes.on_notification("open_note", open_authorized_note);

// During mount, after bindings are ready
screen.keep(runtime.observe_power(screen.owner(), [](Screen& view, Power state) {
    view.set_decorative_motion(!view.reduced_motion() && state.saver == Observation::no);
}));
```

Register and capture the initial revision atomically. Deliver the initial
snapshot and later revisions on the screen owner thread. While suspended,
keep the newest revision for resume. Discard stale revisions and pending
callbacks for retired generations. Releasing the last subscription stops
optional sensors. Keep the user's reduced-motion preference in force even
when power saver is off.

Apply privacy restrictions immediately in the native lifecycle callback.
Block private reads on loss of access before publishing a snapshot. A quick
lock and unlock may collapse into one sampled value, but it must still
invalidate earlier authorization decisions and pending private frames.
Carry a privacy revision with these operations and check it again before
displaying their results.

### Platform mapping

| Concern | Android | iOS |
| --- | --- | --- |
| Activity and display | Observe the owning activity or fragment and surface callbacks separately. Re-query [PowerManager](https://developer.android.com/reference/android/os/PowerManager) after dynamically registered [screen broadcasts](https://developer.android.com/reference/android/content/Intent#ACTION_SCREEN_OFF). They signal interactivity changes. | Use each [UIWindowScene](https://developer.apple.com/documentation/uikit/uiscene) and the attached view's visibility. Leave device interactivity unknown when it cannot be observed. |
| Lock and data | Query [KeyguardManager.isDeviceLocked](https://developer.android.com/reference/android/app/KeyguardManager#isDeviceLocked()) for the current user. Keyguard visibility, screen off and access to a particular store are different questions. | Re-query [isProtectedDataAvailable](https://developer.apple.com/documentation/uikit/uiapplication/isprotecteddataavailable) on protected-data changes and activation. It can be true when protection is disabled. Do not synthesize a device-unlocked event. |
| Energy | Observe `ACTION_POWER_SAVE_MODE_CHANGED` and read `isPowerSaveMode`. For opted-in battery state read [battery status](https://developer.android.com/training/monitoring-device-state/battery-monitoring) and charging changes. | Observe [power state changes](https://developer.apple.com/documentation/xcode/responding-to-power-notifications) and read `ProcessInfo.isLowPowerModeEnabled`. Enable [battery monitoring](https://developer.apple.com/documentation/uikit/uidevice/isbatterymonitoringenabled) only while needed. |
| Local notifications | Map logical topics to [channels](https://developer.android.com/develop/ui/compose/notifications/channels) on API 26+. Handle [notification permission](https://developer.android.com/develop/ui/compose/notifications/notification-permission) on API 33+ for ordinary alerts. Use native scheduling for delayed work. | Request [authorization](https://developer.apple.com/documentation/usernotifications/asking-permission-to-use-notifications) in context. Use native notification requests, categories and actions. |
| Remote push | Plug in FCM or an app-provided transport. Handle [message callbacks and launch intents](https://firebase.google.com/docs/cloud-messaging/android/receive-messages). Background notification payloads may go straight to the system tray. | Register with [APNs](https://developer.apple.com/documentation/usernotifications/registering-your-app-with-apns). Install the [notification delegate](https://developer.apple.com/documentation/usernotifications/handling-notifications-and-notification-related-actions) early. Handle foreground presentation, responses and cold scene connection. |
| Background work | Persist a sync hint and use suitable OS-scheduled work for work that outlives the callback. | Treat [background pushes](https://developer.apple.com/documentation/usernotifications/pushing-background-updates-to-your-app) as opportunistic. They may be delayed, coalesced or dropped. Finish within the OS allowance. |

Register native listeners at their actual scope. A process observer must not
retain an Activity or view controller. Unregister scene observers before
destroying their owner. Re-sample on activation even if no callback arrived.

## Notification API and cold starts

The proposed service operations are `notifications.status`,
`notifications.request_permission`, `notifications.schedule`,
`notifications.cancel`, `notifications.open_settings` and `push.set_enabled`.
The app declares each allowed operation in its capability manifest.
Request permission in response to a user gesture in an active scene. Return a structured result such as accepted,
denied, unsupported, invalid request or temporarily unavailable. Scheduling
success confirms OS acceptance only. It cannot promise display at a precise
time. Identify a reminder by account and stable reminder ID so that edits
replace it and deletion cancels it.

Use the native app's push registration path for token creation, rotation
and provider errors. Associate registrations with the current user on the
app's server, retry failed updates and revoke the old association on logout.
APNs credentials and FCM sender credentials belong on the server. The base
UI library and local reminders work without a push provider.

### Native entry points

| Entry | Android | iOS | Shared behavior |
| --- | --- | --- | --- |
| Alert opened | Activity launch intent or `onNewIntent` | Scene connection options or notification delegate response | Decode an interaction and enqueue once across all entry points. |
| Custom action | App-owned action receiver or Activity | Notification delegate response with the action identifier | Dispatch an allowed command or route after account checks. |
| Data update | Provider message callback | Remote notification background callback | Mark the account for sync. Never navigate on receipt. |
| Foreground alert | Provider callback while visible | Notification delegate foreground presentation callback | Use the visible route and cached policy to choose one presentation. |

Expose normalized snapshots and allowed actions to XML bindings and Toad
through the same model as C++ screens. Keep raw native payloads, provider
handles and background completion callbacks in the adapter.

### Example of an accepted user action

This is the internal record after native decoding. Resolve the notification
against an existing local account binding. Never assign an old tap to
whichever account happens to be active at launch. If the binding cannot
be verified, keep private content hidden and offer the normal sign-in or
inbox flow. Payload values are untrusted hints.

```json
{
  "schema": 1,
  "kind": "notification.action",
  "action": "open_conversation",
  "account_scope": "account-7",
  "notification_id": "message-92",
  "interaction_id": "open-message-92",
  "target_id": "conversation-41",
  "expires_at": "2027-01-01T12:00:00Z"
}
```

```mermaid
sequenceDiagram
    actor User
    participant OS as Native OS
    participant App as App runtime
    participant Store as Local storage
    participant Scene as Eligible screen host
    OS-->>User: Display alert, possibly with no app process
    User->>OS: Tap Open
    OS->>App: Launch or resume with notification response
    App->>Store: Validate and enqueue action once if storage is available
    App-->>OS: Finish native callback within its deadline
    Note over App,Scene: Activity, account and privacy checks can delay routing
    Scene->>App: Active and ready for this account
    App->>Store: Claim action for one scene
    App->>Scene: Open conversation 41 or focus it if already open
    Scene-->>App: Route accepted
    App->>Store: Mark interaction consumed
```

1. **Decode at the native boundary.** Accept only registered actions and
   bounded identifiers. Ignore arbitrary script names, XML, URIs and
   navigation instructions. Revalidate account membership and resource
   access against the model before execution. For a missing target, offer the inbox
   in the authorized account. Ignore expired or unknown actions.
2. **Separate receipt from intent.** A push hint sets a pending sync flag
   per account. A tap, reply or mark-read is a separate action. Deduplicate
   redelivery of an interaction across launch and resume callbacks without
   suppressing a later distinct user action. Map a logical action to a
   stable interaction key at notification creation when possible. Retain
   user actions with expiry and a bounded deduplication history. On queue
   overflow preserve existing actions, report the drop and reconcile the
   inbox. Do not persist message bodies or reply text in the routing queue.
3. **Respect storage availability.** While protected storage is inaccessible,
   keep only a bounded in-memory hint if permitted. If the process dies
   before persistence, that hint can be lost. Reconcile from the server on
   foreground entry. Do not claim recovery of an unrecorded tap. Avoid
   rendering message previews while the app's privacy policy is unresolved.
4. **Finish the OS callback independently.** The adapter owns each required
   completion handler and invokes it once on success, rejection, expiry or
   failure. The foreground presentation decision uses cached policy within
   the callback. Never wait for a scene, a GPU frame or a network round trip
   to decide whether to show an alert. Background fetch uses its own bounded
   completion and cancellation path.
5. **Select one owner.** Prefer the scene explicitly targeted by the OS,
   then the last active matching account. If none is eligible, defer.
   An atomic claim expires on scene retirement. A crash between routing
   and acknowledgement can replay the action, so opening a route must be
   idempotent. Mark-read can run without a visible scene. A reply needs
   authorization and an idempotency key at the service before sending.
   Never transfer pending actions to a different signed-in account.

When the conversation is already visible, update it and suppress a duplicate
banner when the app controls presentation. Elsewhere in the foreground,
choose either an in-app banner or OS presentation. Use the OS path in the
background. Alert denial still allows the app to refresh its own unread
state. Do not re-post an alert the OS has already displayed.

## Lock, power and memory policy

* Before a sensitive scene becomes inactive, cover it with a native privacy
  view, cancel active gestures and end editing according to the field's
  composition policy. Apply the cover before waiting for the next GPU frame.
  The notification preview policy is separate from the app switcher cover.
* When protected data becomes unavailable, close affected resources and
  stop private reads. On return, resample, verify the current account,
  perform app authentication if required and refresh the model. Reveal the
  view only after a safe frame has been presented. An inactive scene alone
  proves neither lock nor logout.
* On power saver, reduce nonessential animation and speculative loading.
  Under thermal pressure or a memory warning, discard reconstructible
  caches first. Release GPU resources only on their owning thread between
  frames. A charging transition alone never forces an expensive refresh.
* Persist user changes incrementally. No correctness depends on receiving
  a shutdown, battery-depleted, screen-off or final background callback.
  Boot-time execution, always-on rendering and background services require
  separate app-specific platform decisions.

## Acceptance scenarios

Run deterministic tests with a controlled clock and recorded native inputs.
Then exercise real provider delivery on provisioned devices.

| Stimulus | Required observation |
| --- | --- |
| Launch from an alert with no prior receipt callback, then receive the same response again | One pending action and one visible conversation |
| A silent update never arrives | Foreground reconciliation refreshes unread state |
| A notification arrives while its conversation is visible | One model update and no duplicate banner |
| Deny permission, disable a channel or rotate a token | Accurate status, no repeated prompt, updated registration when allowed |
| Lock during composition, then unlock after a different account signs in | No stale text commit, navigation or private preview |
| Two scenes claim one action, then the winner disconnects before acknowledgement | One live claim, safe retry and no repeated domain side effect |
| Start background work with no surface, then expire the deadline | Native completion once, zero UI or GPU calls |
| Toggle saver, charging and display state while suspended | Correct snapshot after resume, zero catch-up frames |
| Cancel a reminder, deliver an expired action or receive an unknown schema | No stale navigation or unrequested work |
