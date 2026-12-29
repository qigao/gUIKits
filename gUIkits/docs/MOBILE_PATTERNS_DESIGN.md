# Mobile interaction design for Pocket UI

**Design and implementation status · 2026-12-27.** [Pocket UI](../examples/mobile_patterns/README.md#detail-views)
includes six detail views and a [trip quote](../examples/mobile_patterns/README.md#trip-quote) on Android and desktop. See the
[mobile recipes](MOBILE_FEATURES.md#clip-content-and-present-a-three-position-sheet)
for rounded clipping, three-position sheets and
[pan and zoom](MOBILE_FEATURES.md#keep-a-map-or-photo-under-the-pinch-centroid).
The remaining priorities describe design goals. An example alone does not
establish a public widget or service API.

The design goal is continuity. A traveler can open a card, explore its
details, interrupt the transition and return to the same place on the board.
Keep the light surfaces, distinct primary actions and restrained shadows of
the [travel reference](https://x.com/awe0_io/status/2135953856253284813/video/1).
Use depth to identify the active surface and motion to explain what moved.

## Implementation status

| Area | Available today | Remaining work |
| --- | --- | --- |
| Launch | [Pocket UI launch animation](../examples/mobile_patterns/README.md#launch-animation) matches the Android launch mark, flies the plane across the live board and supports skip and reduced motion. | Check the system-to-app handoff during a foreground cold launch. |
| Navigation | [Floating tabs](../examples/mobile_patterns/README.md#navigation-and-appearance) follow the four sections of the single-column board. Segmented tabs select the app appearance. | Check platform screen reader focus and announcements on a section change. |
| Appearance | The board and trip quote share one appearance sheet. The [mobile preset](MOBILE_FEATURES.md#mobile-appearance-and-tabs) supplies light and dark colors for native cards, detail views, navigation and dialogs. Android uses matching launch colors and adapts the system bars. | Check cold launch, system bar contrast and live system changes in the foreground Activity. |
| Hotel list | [Collapsing title and pull to refresh](MOBILE_FEATURES.md#collapse-a-title-and-pull-to-refresh), swipe to reveal favorites, and XML map and booking buttons. The photo transition uses the scrolled thumbnail. | The room rows use canvas drawing and the refresh plays a local loading preview. Verify native reading order and dynamic type. |
| Travel board | [Ten interactions](../examples/mobile_patterns/README.md#try-the-examples) plus six detail views. The [layout](../examples/mobile_patterns/gallery.cpp) reflows from five columns to one. The board composes flight selection, upload, date range, party controls, fare and OTP in [XML](../examples/mobile_patterns/ui/app.xml). [Board Toad](../examples/mobile_patterns/scripts/board.toad) computes the fare and validates the code. | Check native screen reader navigation and dynamic text scaling. |
| XML components | The [trip quote](MOBILE_FEATURES.md#compose-a-trip-quote-in-xml) uses built-in `carousel`, `bottom-sheet`, `number-flow`, `input-otp`, `sortable-list`, `command-palette`, `date-range`, `tooltip`, `toast`, `data-table` and `dropzone` widgets. Native Tailwind rules style the page. Toad handles destination changes, per-night pricing, optional airfares, the price breakdown, undoable itinerary changes and demo verification. | The board's [itinerary module](../examples/mobile_patterns/native/itinerary.cpp) keeps multi-line stops, drag handles and swipe actions together. Most cards and the six detail views retain native canvas drawing. Images, search aliases and flight rows are static. Attachments use local metadata only. Sortable rows are single-line labels and the sheet has three stops. |
| Map | [Offline Tokyo map](../examples/mobile_patterns/README.md#tokyo-route-map) with a separately drawn bus route and one-shot marker animation. [Hotel prices](../examples/mobile_patterns/README.md#hotel-map) use the same map and sheet controls. | Verify pinch and sheet interaction with physical multi-touch input. |
| Corners | [Render commands](../include/gUIkits/render_command.h) support circular and continuous corner clips on gCanvas. The phone wallpaper, carousel, map and hotel thumbnails share this path. | Validate other backends separately. |
| Detail controls | [XML buttons](MOBILE_FEATURES.md#add-icon-buttons-to-a-detail-view) handle close, zoom, paging, thumbnail selection, wallet actions, hotel refresh, map/list switching and booking. | Chart scrubbing, player controls, map pins and room rows still use canvas input. Verify platform announcements. |
| Motion | [SharedElement](../modules/motion/include/gUIkits/motion/layout.h) interpolates Pocket UI photos and [Telemoji avatars](../examples/telemoji/view.cpp). The photo overlay owns the selected image until the return completes. | The examples still own gesture recognition, image selection and interruption. Check native lifecycle changes with a physical gesture. |
| Sheets and feedback | [SnapSheet](../modules/interaction/include/gUIkits/interaction/snap_sheet.h) handles three stops and list handoff. The XML sheet and carousel expose [continuous progress and spring tuning](MOBILE_FEATURES.md#follow-a-widget-with-keyframes). The quote previews content during a drag and commits the stop on release. The Android host delivers selection feedback. | Exercise with an iOS host. |

The [visual effects examples](../examples/mobile_patterns/README.md#materials-colors-and-loading)
use [Android scene sampling](MOBILE_FEATURES.md#sample-the-scene-behind-floating-controls)
for map toolbars, the boarding pass menu and the photo viewer. The Android
host reads the masks from CSS or native style utilities. Desktop uses an
explicit map or pass source and opaque dark photo controls. The examples also demonstrate
[cover sampling and mesh gradients](MOBILE_FEATURES.md#use-cover-colors-and-bounded-effect-surfaces)
and a single gradient sweep over fixed hotel placeholders. The player is silent. Loading,
fares and reservations use local demo state.

## Mobile design system

Use the single-column board and the trip quote as the first two consumers.
Keep the existing wide board and default desktop tabs intact.
The [motion design](MOTION_DESIGN.md) separates Toad state changes,
style tracks and native sampling. The launch and appearance sheet use
[playback groups](MOBILE_FEATURES.md#coordinate-a-group-of-animations).
The hotel map still uses native interaction progress.

| Order | Scope | Acceptance check |
| --- | --- | --- |
| 1 | Opt-in mobile palette, spacing, type and radii | The board, details, quote and dialogs follow Android appearance. An explicit light or dark choice wins until the user selects System or the session ends. Changing appearance preserves the quote, attachments, focus and scroll. |
| 2 | Floating section navigation and segmented choices | The narrow board jumps to real sections and tracks manual scrolling. The bar clears the last card and yields to editors, focused panels and overlays. Keyboard input, reduced motion and touch use the same selection model. |
| 3 | Large titles, refresh and row actions | Try a collapsing header and pull to refresh in the hotel list. Separate refresh from overscroll and sheet collapse. Expose a button alternative to every gesture. |
| 4 | Shared transitions and reusable detail controls | Move detail actions into the element tree. Reuse transitions in a second application before publishing more widgets. |
| 5 | Platform validation | Exercise text scaling, screen readers, interrupted gestures, theme changes, safe areas and frame scheduling on Android and iOS. Record the host and renderer for each result. |

### Launch animation contract

* Match the Android launch mark and the first gUIkits frame in both
  appearances. Lift the plane badge, reveal the Pocket UI wordmark and
  fly the plane along a dotted arc as the board comes into view.
* Draw over the real board for less than a second. Do not add a timer
  before loading content. End on the board without an extra navigation
  entry. A tap or Back skips the animation and consumes that gesture.
* Skip motion when animations are disabled. Do not replay on resume,
  rotation, surface replacement or Activity state restoration.

### App appearance contract

* Offer the same System, Light and Dark choices from the board and the
  quote. Keep one session setting. A host change applies immediately in
  System mode, including when the quote has never been opened.
* Resolve the mobile style preset at the root. Use its colors in XML and
  native drawing. Distinguish foreground accents from filled actions.
  Preserve photos, pass headers, the player artwork and barcode polarity.
  Keep map labels and attribution legible in both modes.
* Preserve focus, scroll, open sheets, zoom, booking, search and form
  values when changing colors. Return focus to the button that opened
  the chooser. Check a system change while a detail covers the board.
* Keep the scrim mounted and disable the sheet during exit. The Done
  button and Back start the same close group. Toad hides the chooser
  on completion and the host restores focus to the original trigger.

### Detail interaction contract

* Use standard XML buttons for the toolbar, wallet actions, photo choices
  and map booking. Keep the glass and artwork out of hit testing. Give
  icon-only buttons accessible names and touch targets of at least 44 units.
* Enter and Space activate once. Back dismisses a wallet menu before its
  ticket. Return focus to the menu trigger and then to the original card.
  Preserve arrow keys and zoom shortcuts when a toolbar button has focus.
* Use the same centered photo crop for the grid, list, map sheet and
  opening frame. Match the current photo on return, including after a
  swipe. Keep the source layout alive through interruption and resizing.
  Pocket UI and Telemoji already share the bounds interpolator in
  [layout.h](../modules/motion/include/gUIkits/motion/layout.h).

### Hotel list interaction contract

* Keep the toolbar and booking action outside the list viewport. Collapse
  the large title as the list moves. Use the same bounds for drawing,
  hit testing and the return animation from the room viewer.
* A vertical pull may refresh only when the press started at the top.
  Scrolling back to the top, inertia, a wheel event or cancelling a drag
  cannot reload the list. Release past the threshold to replay the local
  loading example once. Keep the refresh button and preserve user choices.
* Lock each drag to one axis. Swiping a room left reveals its favorite
  action. Require a separate tap to commit it. Keep the heart available
  without swiping. Back closes an exposed action before it exits the list.
* Preserve list position across a map or photo visit. If the selected
  room changed, reveal the corresponding thumbnail before returning.
  Reduce motion by skipping inertia, settling and the loading sweep.

## First three experiences

Build one complete interaction at a time. Each should work with the existing
local data and have an explicit way to leave without a gesture.

| Order | Interaction | Acceptance check |
| --- | --- | --- |
| 1. Map and place sheet | Tap a route detail action. Expand the Tokyo map and show the selected stop in a bottom sheet. Offer compact, half-height and expanded positions. | A pin updates the sheet. Dragging the handle changes its height. At full height the list scrolls, then hands a downward drag back to the sheet at the top. The pin and attribution stay visible above the sheet. Back collapses the sheet before leaving the map. |
| 2. Wallet | Stack local boarding passes. Tap one to expand it, reveal the barcode and show its current flight, gate and seat. Offer a long-press preview and an explicit actions button. | Canceling a drag restores the stack. Closing restores order, focus and scroll position. Changing the seat updates the same pass. Demo barcodes remain clearly identified as samples. |
| 3. Photo viewer | Open a hotel or destination thumbnail in place. Pinch around the touch centroid, double-tap to zoom, swipe between photos and pull down to close. | A zoomed photo pans within bounds. At fit scale, horizontal motion pages and vertical motion dismisses. Cancel returns to the current image. Closing returns to its thumbnail, including after paging. |

Keep the current offline extent and illustrative bus times for the map
pilot. The clean base map and [route coordinates](../examples/mobile_patterns/tokyo_route.h)
share a 276 × 142 projection. Preserve [OpenStreetMap attribution](https://www.openstreetmap.org/copyright)
in both sizes. Live routing, location permissions, a network tile provider
and a Cesium globe are separate decisions.

## Reusable work and dependencies

Priorities apply to capabilities. A pilot can proceed as soon as its own
dependencies are ready. A new public widget should have a second use case
and a documented ownership and input contract.

| Priority | Proposed work | First consumers and proof |
| --- | --- | --- |
| P0 | Rounded clipping and continuous corners | Carousel, phone and pass. Test the same contour on an image, gradient and nested content over a contrasting, moving background. No corner squares, seams or clipped outer shadows. |
| P0 | Gesture recognition and cancellation | Map and photos. Track stable pointer IDs, choose one owner per gesture and suppress a tap after a drag. Cancel on capture loss, pause and surface replacement. |
| P0 | Shared-element transitions | Wallet and photos. Match a stable ID across layouts, interpolate visible bounds and clip, and keep text at its intended size. If the source disappears, finish at the destination without a stale overlay. |
| P1 | Multi-position sheets and a reusable map viewport | Map first, hotel details second. Reuse the existing spring and release velocity. Clamp zoom and pan, and recompute available height after inset or keyboard changes. |
| P1 | Swipe actions, long-press menus and haptic feedback | Itinerary and wallet. Swiping reveals actions, a separate tap commits them. Give feedback once per selection and honor system settings. |
| P1 | Backdrop materials | Floating toolbar and preview menu. Validate backdrop capture, clipping and text contrast over both bright and dark imagery. |
| P2 | Mesh gradients and skeleton loading | Player and hotel results. Keep loading geometry stable and stop decorative motion when hidden or reduced motion is enabled. |

### Later screens

* **Player.** Expand a mini player into a full view, retaining artwork,
  progress and playback state. Derive the background palette from the cover.
  Start with local demo state. Check [media capabilities](MEDIA_CAPABILITIES.md)
  before connecting playback, audio focus or system controls.
* **Fare chart.** Adapt the [live chart example](../examples/live_chart_demo.cpp)
  to local fares. Scrub to update the date, crosshair and price together.
  Preserve the selected date across range changes when it remains in view.
  Expose the same values to keyboard and accessibility users.
* **Hotel booking.** Combine the viewer, map and sheet with the existing
  calendar and price controls. Preserve favorites, dates and guest count
  when switching between the list and the map. Keep the booking action
  above the keyboard and safe area.

## Implementation boundaries

* **Screen and widgets.** Follow the [widget guide](WIDGET_DEVELOPMENT.md).
  The screen owns data and stable IDs. Keep selectable, focusable and
  themeable parts in the Element tree. Reserve canvas commands for graphics
  such as map imagery, paths and charts. Expose controls for zoom, close
  and row actions independently of pointer gestures.
* **Hosts.** Follow the [mobile host design](MOBILE_APP_DESIGN.md).
  The host translates native input, insets, system back and haptics.
  Shared C++ owns interaction state. Give system back precedence at the
  edge and route dismissal to one owner. Keep desktop mouse, keyboard
  and Escape paths. Pocket UI currently has Android and desktop hosts.
* **Style and rendering.** Keep the current XML and utility path working.
  Treat `rounded-continuous-3xl`, `shadow-soft` and `transition-spring`
  as candidate spellings only. Specify geometry, style impact and renderer
  support before exposing utilities. Follow the [native paint profile](TAILWIND_NATIVE_PAINT_PROFILE.md)
  and [backend design](TAILWIND_NATIVE_BACKENDS_DESIGN.md). Verify backdrop
  sampling separately from foreground blur. Offer an explicitly authored
  opaque style for limited targets and report unsupported effect requests.
* **Frames.** Use the [display clock](MOBILE_FEATURES.md#frame-scheduling-and-measurements).
  Allow direct manipulation with reduced motion, settle immediately on
  release and stop scheduling animation frames when idle. Keep timed
  updates such as boarding countdowns independent of animation. Pocket UI
  keeps the board laid out while an opaque detail covers it. Card painting
  resumes as soon as a transition or photo drag reveals the board.

## Verification for each pilot

- [x] Extend [test_mobile_patterns](../examples/mobile_patterns/test_gallery.cpp)
      with input, cancellation, interrupted motion and reduced-motion paths.
      Keep the 320, 390, 430, 760, 1050, 1280 and 1448 px layout cases.
- [x] Test launch motion, dismissal and reduced motion on desktop. Capture
      light and dark launch sequences on Pixel 8 Pro using offscreen gCanvas
      GLES at 672 × 1382 with 30 Hz timestamps. Check the native host with
      motion disabled, a skip press and the launch flag disabled. Verify the
      next tap opens the trip quote. These captures start at the native frame.
- [x] On the same offscreen Pixel surface, open the appearance chooser
      after each launch case. Use Done or Back to close it. Inspect the
      scrim during exit, check that controls are inert and verify that
      focus returns to the moon button. On desktop, exercise both entry
      points and check interrupted runs in
      [the Toad tests](../tests/application/test_toad_application.cpp).
- [x] Test both appearance entry points, system changes, overrides and
      focus restoration at the seven desktop widths. On Pixel 8 Pro, drive
      the native host with pointer events and night mode signals. Inspect
      15 offscreen gCanvas GLES frames at 1344 × 2764, including the quote,
      wallet, maps and stays. Verify that a booking survives a return to
      light mode. These frames exclude Android window decorations.
- [x] Check toolbar and wallet activation, keyboard focus, image ownership,
      centered crops and interrupted returns in the desktop interaction test.
      Check the wallet, photo strip, zoom, return frame and map booking
      on Pixel 8 Pro with gCanvas GLES and an offscreen 1344 × 2764 surface.
- [x] Cancel a native zoom press and interrupt a photo swipe on the same
      Pixel. Detach EGL and attach a new image reader. The restored photo
      matched the original RGBA frame byte for byte and the first zoom tap
      changed the scale from 1 to 1.6 once. This exercise used the native
      host directly and leaves Activity lifecycle testing open.
- [x] Exercise the [GLES backdrop](../modules/mobile/tests/android_backdrop_test.cpp)
      at 1×, 2× and 3× on Pixel 8 Pro. Check mask corners, moving scene pixels,
      sharp foreground, unchanged distant pixels and graphics state restoration.
- [ ] Check normal, pressed, expanded and dismissed states on desktop
      and an Android device. Inspect corner pixels over contrasting content,
      text scaling, system bars, keyboard insets, focus restoration and Back.
- [ ] Background and resume mid-gesture. Recreate the surface. Verify that
      the next tap works and no old transition, capture or duplicate action
      survives. Record device, renderer and frame timings alongside screenshots.
- [x] Update the [example guide](../examples/mobile_patterns/README.md)
      with working controls and limitations. Document reusable APIs in
      [mobile recipes](MOBILE_FEATURES.md) after implementation. Record iOS
      results separately when a host is available.

## Interaction references

| Design question | Reference |
| --- | --- |
| How should curved edges and translucent surfaces look? | [Figma Squircle](https://github.com/phamfoo/figma-squircle) and [Apple Materials](https://developer.apple.com/design/human-interface-guidelines/materials) |
| How should sheets snap and cards move between layouts? | [Gorhom Bottom Sheet](https://gorhom.dev/react-native-bottom-sheet/) and [Motion layout animations](https://motion.dev/docs/react-layout-animations) |
| How should a photo open, zoom and close? | [PhotoSwipe](https://photoswipe.com/) |
| How should a row reveal secondary actions? | [SwipeCellKit](https://github.com/SwipeCellKit/SwipeCellKit) and [Apple Context Menus](https://developer.apple.com/design/human-interface-guidelines/context-menus) |
| How should a chart respond to a moving finger? | [React Native Graph](https://github.com/margelo/react-native-graph) |

These references guide behavior and visual review. The proposed screens
use shared gUIkits C++ and native hosts without adding a JavaScript runtime.
