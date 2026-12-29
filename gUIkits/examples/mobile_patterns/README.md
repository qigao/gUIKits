# Pocket UI

This native gUIkits example brings the ten interactions in the [travel design reference](https://x.com/awe0_io/status/2135953856253284813/video/1) together on one board. The desktop starts with five columns. Smaller windows reflow the cards into three, two or one column. The phone layout starts with destination search, dates and the itinerary.

The examples share local state. Lock a price to show a boarding activity in the phone mockup, then confirm a seat to see the notification stack. All bookings, messages, sign-in and upload progress are simulated. Data resets on exit.

The [mobile interaction design](../../docs/MOBILE_PATTERNS_DESIGN.md)
tracks the implementation, dependencies and remaining work.

## Desktop preview

From the repository root, use the [desktop build setup](../../../README.md#build-with-slate) and Slate 0.1.28 or newer.

```sh
slate run --preset native --target guikits_mobile_patterns
slate test --preset native --target test_mobile_patterns
```

Launch the built executable with `--mobile` for a 390 × 780 preview. Right-click a card or press F while it has focus to enlarge it. Right-click again or press Escape to return. Ctrl+K opens destination search.

The headless test exercises layout and interaction at widths of 320, 390, 430, 760, 1050, 1280 and 1448 pixels. It also checks the trip stepper and price tooltip at 320 × 568 and 760 × 384, plus search at 320 × 340 and 760 × 218. The system keyboard and file chooser need platform testing.

## Android

Follow the [Android prerequisites](../android_notes/README.md#android-build-and-install). Open [the shared Gradle project](../android/) and select `mobile-patterns`, or run the following from the repository root. Adjust the SDK and vcpkg paths to match your Android exports.

```powershell
$env:ANDROID_HOME = $env:ANDROID_HOME.Trim('"')
.\gUIkits\examples\android\gradlew.bat -p gUIkits/examples/android :mobile-patterns:publishDebugApk '-Pguikits.sdkBundle=build/guikits-android/sdk' '-Pguikits.vcpkgRoot=build/guikits-android/vcpkg_installed'
```

The debug APK is written to `build/android-patterns/mobile-patterns-debug.apk`. Its application ID is `org.guikits.patterns`. The Android host uses a SurfaceView, system keyboard and document picker. It needs no network service.

## Screen off, background and recreation

The [shared lifecycle](../../modules/mobile/lifecycle.h) tracks scene activity
and the drawable separately. Android stops display callbacks and cancels
gestures on pause even when the SurfaceView survives. On the first frame back,
Motion receives zero elapsed time. The board advances its countdown and pending
deadlines once using Android elapsed realtime, which includes deep sleep.
The simulated music player stays paused for the time away.

A normal surface detach keeps the renderer and its image cache. On a background
memory trim the host disconnects the Box, drops the suspended EGL context and
recreates fonts and graphics resources on the next attach. The live widget tree
and controller stay in memory. The iOS Notes and Telemoji hosts use the same
scene lifecycle for display scheduling.

When Android recreates a saved task, Pocket UI restores the board offset,
carousel, appearance, flight selection and sort, seat, countdown, detail page,
expanded boarding pass and photo camera. The saved view excludes form text,
verification codes, documents, transient dialogs and pending transactions.
Removing the task starts a fresh session.

Run the [lifecycle checks](tests/run_lifecycle.py) on an unlocked Android
device with this APK installed. Set ANDROID_HOME and, for multiple devices,
ANDROID_SERIAL. The default test backgrounds the app and simulates memory
pressure. Add --recreate to end the background test process and reopen its
task. Add --screen-off 5 to turn off the display for five seconds, wake it
and wait for manual unlock.

```sh
python gUIkits/examples/mobile_patterns/tests/run_lifecycle.py --recreate
```

## Launch animation

Open Pocket UI in a fresh Activity or desktop window. The plane lifts
above the wordmark, leaves a dotted trail and reveals the board. Tap or
use Back to skip. The animation runs once for 900 ms. Returning from
another app or recreating the drawing surface does not restart it.
With reduced motion enabled, gUIkits goes straight to the board.

On Android 12 and later the [system launch icon](src/main/res/drawable/pocket_launch.xml)
uses the same plane, disc and background as the first native frame.
The [launch layers](ui/app.xml) share a `data-motion-run` token. Edit
[the keyframes](styles/motion.css) and [timing rules](styles/trip.css) to
change the title, rings, lift, flight timing and fade. [Toad](scripts/app.toad)
handles a skip press and removes the overlay on `animation_end`.
[Gallery::paint_splash](native/widgets.cpp)
reads `motion::progress` to draw the plane and trail. The host handles
Back and consumes the skip gesture through release. See the
[playback group recipe](../../docs/MOBILE_FEATURES.md#coordinate-a-group-of-animations).

## Navigation and appearance

On a single-column board at least 440 logical pixels tall, tap **探索**,
**航班**, **当地** or **工具** to jump to that part of the board. The
selection follows scrolling. Tap the selected section again to return to
its start. The floating bar stays clear of the last card and hides while
editing or viewing a detail. On a keyboard use Left, Right, Home and End.

Tap the moon beside **自由行** on the first photo, or tap **外观** inside
**自由行**. Both open the same sheet. **跟随系统** follows Android night
mode or the desktop host's color preference (light by default). **浅色**
and **深色** override it for this session. Tap **完成** or use Back to
return to the button that opened the sheet.

The board, navigation, details, quote and dialogs change together.
Switching colors keeps your selection, scroll position and booking.
Photos and player artwork retain their colors. Barcodes stay black on white.

See [mobile appearance and tabs](../../docs/MOBILE_FEATURES.md#mobile-appearance-and-tabs)
to reuse the style preset and the two variants of `tabs`.

## Trip quote

Tap **自由行** on the landscape at the top of the phone layout. Swipe
between three destinations, change the party size from one to six and
watch the total update. Drag the grip up to see the itinerary or down for
a compact summary. Drag a row to move it. On a keyboard, use Up and Down
to select a row and Alt with Up or Down to move it. Changing the party
size preserves the order. Choosing another destination loads a fresh plan.
After a move, tap **撤销** in the notification to restore the previous
order. A horizontal swipe dismisses the notification and keeps the edit.
To use a keyboard, Tab to the notification and press Enter to undo or
Escape to dismiss it.

Tap the expand icon next to the moon to open the full-height destination
viewer. Swipe to a different photo and tap **查看行程**. The quote uses the
new destination and keeps the sheet at its previous stop. Tap the close
icon or press Back mid-transition to reverse. The [cover and viewer](ui/app.xml)
share a layout key. The [motion rules](styles/trip.css) tune the photo,
the pricing panel and the caption independently.

In the viewer, tap **旅行手册**. Scroll up and back down to see the cover
move, the compact title appear and the reading bar track the whole guide.
On Android, a flick coasts until the next touch or scroll boundary.
On desktop, try the wheel, Home, End or Page Down with the article focused.
Swipe right from the left third of the article, below the toolbar.
Try a short drag, catch the returning page, then drag past halfway and
release. The guide keeps its scroll offset when a drag is cancelled.
Back returns to the selected photo. Reopening starts at the top.

On Android 14 and later, with gesture navigation enabled, start at either
screen edge. The guide moves away from that edge to reveal the selected
photo. Reverse the gesture to cancel. The system decides whether to return,
even on a short flick. Buttons, Android 13 callbacks and older Back keys
use the usual one-step exit. At the board root the system owns Back.
The [Android adapter](../../modules/mobile/android/java/org/guikits/mobile/BackGesture.java)
registers only while the foreground scene has an action to handle.
[Implement all four callbacks](../../docs/APP_MIGRATION.md#android-返回手势) when updating a host.
The [callback test](tests/SystemBackTest.java) uses a test dispatcher to check
both edges, cancellation, direct invocation, interrupted gestures and late events.
Run it from the repository root with a connected Android 13+ device, JDK 17+,
`ANDROID_HOME`, Android SDK Platform 36 and Build Tools 36.0.0.
Set `ANDROID_SERIAL` if several devices are attached.

```sh
python gUIkits/examples/mobile_patterns/tests/run_system_back.py
```

The [runner](tests/run_system_back.py) removes its temporary DEX archive after the test.
It leaves the installed app and its data in place.

The [gesture layer](ui/app.xml) uses [percentage translation and grouped steps](../../docs/MOBILE_FEATURES.md#schedule-parallel-and-sequential-steps).
The opening cover and article run together, followed by the three stops.
With reduced motion the article still scrolls, the photo stays fixed and
the decorative progress bar stays hidden.
[Scroll timelines](../../docs/MOTION_DESIGN.md#用滚动距离驱动关键帧) explain
how each group chooses its own start and end offsets.

Drag slowly from the compact stop toward the top, reverse, then grab the
sheet again while it settles. The photo, scrim, party controls and itinerary
follow the displayed height. [XML](ui/app.xml) connects two groups to
`trip-sheet`. [Styles](styles/trip.css) control parallax, dimming, content
reveals and spring tuning. [Toad](scripts/trip.toad) receives the selected stop
on release. See [gesture-driven keyframes](../../docs/MOBILE_FEATURES.md#follow-a-widget-with-keyframes).

Tap **目的地** or press Ctrl/Command+K to search the local trips. Try
`海岛`, `haidao`, `island` or `浮潜`. Press Up or Down and Enter, or tap a
result. The cover, itinerary and quote switch together.

Tap **选日期**, then choose departure and return dates in 2027 or 2028.
The demo allows 1–14 nights. Each night above or below the package length
adds or deducts ¥280 per person. The dates carry over to other destinations.
Cancel, Escape or Android Back leaves the previous quote in place.
Tap **费用明细** next to the title to see the per-person calculation and
the adjustment for a shorter or longer stay. Tap again or press Back to close.

At the middle sheet position tap **航班与凭证**. Tap **单价** twice to
sort and reverse the order. Select a row to add the fare for every guest.
The selection survives sorting. Tap the same row again to remove the fare.
**完成**, Escape and Android Back return to the quote with changes applied.
Switching destinations removes the fare. Changing the flight clears a
confirmed demo booking.

Tap **添加出行凭证** to request one local image on Android or Windows.
Android also accepts a single dropped document. Other desktop hosts use a
sample file name. The panel checks the name and reported size, accepts
JPEG or PNG extensions up to 10,000,000 bytes and keeps the previous file
if a replacement fails. Only the base name and size are retained in memory.
The attachment stays with the trip until removed or the app closes.
No image data is read or uploaded. Use the × button or Delete to remove it.

Tap **模拟预订** and enter the displayed demo code `728416`. Press Enter or
**验证并预订** to confirm. A wrong code keeps the dialog open for another
attempt. **取消**, Escape or Android Back dismisses it and clears the field.
This example sends no SMS and takes no payment. Changing the destination,
dates, flight or party size clears a confirmed booking. **返回** returns to the board.
The quote keeps its own state until the app exits.

[XML](ui/app.xml) composes the built-in carousel, sheet, price, sortable list,
OTP field, command palette, date range, tooltip, toasts, data table, file picker and buttons. The board also uses the built-in table, date range, number flow, dropzone, progress bar, buttons and OTP input.
[Native Tailwind styles](styles/trip.css) position the controls.
[Toad](scripts/trip.toad) handles the quote and confirmation. Slate embeds these
files in both hosts with [one task](module.json). See the
[widget contracts](../../docs/MOBILE_FEATURES.md#compose-a-trip-quote-in-xml)
for properties, events and keyboard controls.

## Try the examples

The linked libraries provided interaction references. The desktop and Android hosts share the C++ implementation.

| Pattern | What to try |
| --- | --- |
| [cmdk](https://github.com/pacocoursey/cmdk) | Search for `沙漠` and select a result by tapping it or using the arrow keys and Enter. |
| [Embla Carousel](https://github.com/davidjerleke/embla-carousel) | Swipe the photo horizontally or use the arrows to cycle through destinations. |
| [DayPicker](https://github.com/gpbl/react-day-picker) | Advance to January 2027 and select the 2nd and 12th to book ten nights. |
| [NumberFlow](https://github.com/barvian/number-flow) | Increase the party to three and watch the total roll to ¥9,120 for those dates. |
| [dnd-kit](https://github.com/clauderic/dnd-kit) | Drag the right handle up or down to reorder a stop. Swipe a row left to reveal 完成 or 撤销 and tap the action to commit. |
| [Floating UI](https://github.com/floating-ui/floating-ui) | Hover over or tap an available seat to see its anchored hint. |
| [Sonner](https://github.com/emilkowalski/sonner) | Confirm a seat. Tap the notifications in the phone to expand them and swipe up to dismiss. |
| [TanStack Table](https://github.com/TanStack/table) | Tap a column heading to sort in descending order and tap again to reverse it. Select a flight to update the boarding pass. Tapping the selected row keeps that flight. |
| [react-dropzone](https://github.com/react-dropzone/react-dropzone) | Tap the dashed area on Windows or Android, or drag a file onto the Android panel. Only the name and reported size are checked for JPEG and PNG images up to 10 MB. Tap the sample filename to try progress without choosing a file. |
| [input-otp](https://github.com/guilhermerodz/input-otp) | Tap the fourth slot and type `416` after the prefilled `728`. The sample checks all six digits locally. |

## Detail views

Use the × button to close a detail view. Escape or Android Back dismisses
the active menu, selected pass or expanded sheet before leaving the view.

Use Tab to reach [detail buttons](../../docs/MOBILE_FEATURES.md#add-icon-buttons-to-a-detail-view).
Enter activates the focused button and Space activates it on release.
On **登机牌**, tap **…** or long-press a pass. Select **查看全部登机牌**
or **下一位旅客**. Arrow keys move between these choices. Closing the
menu returns focus to **…**. In the photo viewer, Left and Right change
photos even when a toolbar button is focused. The destination or room
last viewed supplies the thumbnail for the return animation.

| Entry on the travel board | Try this |
| --- | --- |
| 机场巴士 | Tap the map or its caption. Select either stop and drag the sheet to one of three heights. Continue dragging the contents to scroll. |
| 查看登机牌 | Tap a pass to expand it, pull down to return or long-press for the actions menu. The first traveler follows the selected seat. All barcodes are samples. |
| Destination or hotel photo | Tap the image, then swipe horizontally or use the filmstrip. Double-tap or pinch on Android to zoom. Drag to pan. At fit size, pull down to close. |
| 看票价 | Scrub across the graph or use Left and Right. Switch between 7, 14 and 30 days. The reminder uses the board's toggle state. |
| 找住宿 | Tap a room thumbnail to open the photo viewer. Return to the room last viewed. Tap 看地图 to compare nightly rates on the map. Tap the dates in the list to return to the calendar. |
| 旅途音乐 | Test play, pause, seeking, volume and track changes. The timer continues when the player is collapsed. This is a silent UI simulation. |

### Hotel list

On a phone, tap **当地** and the name below the room photos. The **找住宿**
shortcut also opens the list. Scroll up to collapse the title. The map
and booking buttons stay in place. Tap the date row to return to the
calendar.

* Pull down from the top until **松开刷新** appears and release. Move
  back up until the prompt changes to cancel. The refresh icon runs the same local
  loading preview. Dates, guests, favorites and the simulated booking stay
  unchanged.
* Swipe a row left, then tap **收藏** or **取消收藏**. The heart offers
  the same action. Tap elsewhere in the list or use Back to close the
  action. Tap the text on a card to select it.
* Tap a room photo or **看地图**. Returning preserves the scroll position
  unless a different room needs to come into view.
* With the list focused, use the arrow keys to select a room, F to toggle
  a favorite, Home and End to scroll, and Enter to show the map. Tab
  reaches the toolbar and booking controls.

See the [scrolling recipe](../../docs/MOBILE_FEATURES.md#collapse-a-title-and-pull-to-refresh)
for the reusable motion model.

### Materials, colors and loading

* Pan the bus or hotel map under the top controls. On Android, road
  labels, the route and price markers soften as they slide under the
  two capsules. Long-press a boarding pass to see the same effect over
  its header. The control icons and menu labels stay sharp. Desktop and
  large Android surfaces use the map image or pass artwork as an
  explicit source. See [scene sampling](../../docs/MOBILE_FEATURES.md#sample-the-scene-behind-floating-controls)
  for limits and the opaque fallback.
* Open a destination or room photo. The dark header shows the current
  image number and adds the zoom percentage when magnified. Tap a
  thumbnail in the bottom strip to switch images. On Android both
  controls use `backdrop-blur-md` over the photograph. Desktop uses
  the same layout on solid dark surfaces.
* Open 找住宿 to see a single sweep over placeholders matching the local
  room list. The top-right refresh button repeats the 920 ms demo. The
  list also reloads after a date or party change. No network request is
  made. Reduced motion shows results immediately.
* Open 旅途音乐 and change tracks. Each cover supplies nine colors for the
  player background. Press play to move the center of the mesh. Pausing
  freezes the drift. Collapsing stops texture updates while the simulated
  playback clock continues. Reduced motion skips the drift and palette blend.

### Hotel map

Tap a price or use Left and Right to select a room. Pinch, drag or use the
zoom buttons to explore. Drag the bottom sheet up for all three rooms and
down for a compact summary. Tap its handle to cycle through heights or use
Up and Down. Tap a photo to enlarge it. Returning keeps the sheet and zoom.
Use **模拟预订** or **取消预订** on the sheet or in the list. They share
one simulated reservation. Use **看列表** to return directly to the list.
Back collapses an expanded sheet before returning to the list.

Favorites are independent of the selected room. 模拟预订 records one room
for the current dates and party. Tap 已预订 to cancel. Changing dates or
party size clears the reservation. The total is the nightly rate times the
number of nights. All locations, ratings, prices and reservations are examples.

## Tokyo route map

Use + on the small map for an inline zoom. Drag to pan or tap again to reset.
In the detail view use +, − or a pinch gesture. The map is limited to the
bundled area.

The bundled [map](src/main/assets/tokyo.png) is an offline rendering of [OpenFreeMap](https://openfreemap.org/) vector tiles (© [OpenMapTiles](https://openmaptiles.org/), data © [OpenStreetMap contributors](https://www.openstreetmap.org/copyright), [ODbL 1.0](https://opendatacommons.org/licenses/odbl/1-0/)). The source tiles are zoom 12, x 3635–3640 and y 1612–1615, snapshot 20261220_080001_pt. The map uses Web Mercator centered at 139.74° E, 35.62° N and 590 logical units per degree of longitude. The [OSRM](https://project-osrm.org/) driving route from Haneda to Shinjuku illustrates the trip. The [projected route](tokyo_route.h) is simplified to a tolerance of 0.11
map units. Both bus views draw it separately from the base map, leaving the
hotel view clear. Opening the bus detail runs a single marker animation
along the path unless reduced motion is enabled. Its speed and the bus time
are illustrative. There is no live navigation or device location access.

## Implementation

[details.cpp](details.cpp) coordinates native controls, gestures and transitions.
[extras.cpp](extras.cpp) contains the fare, lodging and player examples.
See [the mobile recipes](../../docs/MOBILE_FEATURES.md#clip-content-and-present-a-three-position-sheet)
for rounded clips and multi-position sheets. See the
[visual effects recipe](../../docs/MOBILE_FEATURES.md#use-cover-colors-and-bounded-effect-surfaces)
for host setup, texture reuse and fallback behavior.

[app.xml](ui/app.xml) defines the screen, including board panels, detail buttons
and dialogs. [Board CSS](styles/board.css) sets the panel theme and spring
parameters. [Trip CSS](styles/trip.css) maps the named [keyframes](styles/motion.css)
to playback groups and continuous gesture sources. [Slate](module.json) embeds
these files and the three Toad sources into one document, stylesheet and controller
for both hosts. Edit the source assets and rebuild the screen target.

[App Toad](scripts/app.toad) manages launch and appearance. [Board Toad](scripts/board.toad)
validates the demo code and recalculates the fare when the dates or party size change.
[Board controls](native/board_controls.cpp) connect the picker, boarding pass,
simulated upload and price lock to the host. [Trip Toad](scripts/trip.toad) calculates prices and
handles booking, itinerary and reader events. [Gallery](gallery.cpp) coordinates
layout, input routing, Back and focus. [Panel geometry](layout.h) supplies
the logical bounds shared by native hit testing and painting.

The [native widgets](native/widgets.cpp) are local to this example. The launch
plane samples Motion progress, while [card drawing](art.cpp) uses render commands.
[Board motion](native/board_motion.cpp) advances springs and business timers.
The [itinerary](native/itinerary.cpp) combines a drag handle, two-line stops
and a swipe action. The trip quote uses the standard single-line sortable list.
Clipped cards defer painting until they reappear. The upload retains its finish
time and samples progress only while visible. The [desktop preview](main.cpp)
uses adaptive presentation. The [Android host](android_host.cpp) timestamps input
between frames and advances the UI once per display callback. Keep the gallery
alive for the lifetime of the application because the callbacks refer to it.

### Rendering the wallet and photo viewer

The wallet and photo viewer animate the shared element over the stage's
theme color. The board gets a collapsed CSS transform so the renderer skips
the whole subtree while the scroll offset and thumbnail layout stay available.
Other details retain their crossfade with the board.

A downward photo drag shrinks the image and lightens the background toward
the theme color. The board or hotel list reappears when the return completes.
Panning keeps the header and filmstrip cached. The percentage label updates
when its rounded value changes. An expanded ticket draws only that ticket.
A long press continues tracking its deadline without repainting the same stack.

The carousel, photo strip and player use the same image paths. The renderer
keeps one texture per path in its context. Zooming changes the drawing
transform and reuses the texture. While the carousel is visible and idle,
each existing timer tick can prepare one neighboring image and its player
palette. This adds no frame requests. It brings the memory cost forward and
still uses synchronous loading, so opening immediately can incur a cold load.

## Assets

The three example rooms use [a courtyard room](https://images.unsplash.com/photo-1611892440504-42a792e24d32),
[a king room](https://images.unsplash.com/photo-1618773928121-c32242e63f39)
and [a guest room](https://images.unsplash.com/photo-1566665797739-1674de7a421a)
from [Unsplash](https://unsplash.com/license).

The bundled [mountains](https://images.unsplash.com/photo-1512273222628-4daea6e55abb), [island](https://images.unsplash.com/photo-1518509562904-e7ef99cdcc86) and [clouds](https://images.unsplash.com/photo-1499346030926-9a72daac6c63) are from [Unsplash](https://unsplash.com/license). The [dunes](https://images.pexels.com/photos/998653/pexels-photo-998653.jpeg) are from [Pexels](https://www.pexels.com/license/). The bundled Chinese font uses the [SIL Open Font License](../fonts/OFL-Noto.txt).
