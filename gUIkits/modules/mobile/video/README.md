# Camera outputs, HDR display and SDR preview

Choose one camera owner per device. Stop the current session before
changing formats. The Android example opens a separate session for each
check. Saving a DNG or PNG requires an explicit action and destination.
The sample never records audio or connects to RTC.

| Need | Entry point | Delivery |
| --- | --- | --- |
| Live preview | [VideoCapture](../include/gUIkits/mobile/video_capture.h) and [VideoSurface](../include/gUIkits/mobile/video_surface.h) | I420 or NV12 to RGBA8 |
| Display a decoder frame | [VideoFrames](../include/gUIkits/mobile/video_frames.h) and VideoSurface | Explicit plane lengths, strides and SDR matrix |
| Native MJPEG | `VideoCapture::start_mjpeg` | One borrowed JPEG per callback, only when the backend advertises MJPEG |
| Still photo | [CameraOutputs](android/org/guikits/mobile/CameraOutputs.java) or [iOS delegates](../ios/camera_outputs.h) | Encoded JPEG, including any supplied metadata |
| [RAW photo](#raw-stills) | Camera2 RAW_SENSOR or AVFoundation Bayer RAW | One DNG with capture metadata. Android also exposes the borrowed mosaic |
| 10-bit HDR input | Same host adapters | P010 with HLG or PQ transfer |
| [HDR display and tone mapping](#hdr-display-and-tone-mapping) | Android GLES or iOS Metal | A dedicated video layer and optional SDR output |

## Build the Android sample

Use the [Android prerequisites](../../../docs/MOBILE_PORTING.md#android-device)
and ABI-matched dependencies from the [media setup](../media/README.md).
Run from the NanoGUI root in PowerShell.

```powershell
python -B gUIkits/modules/mobile/voice/stage.py --platform android --source $TurboMedia --lib $ArchiveDir --vcpkg $Triplet --component camera --out build/camera-sdk
$env:GUIKITS_TURBOMEDIA_ROOT = (Resolve-Path build/camera-sdk).Path
Push-Location gUIkits/examples/android
./gradlew.bat :camera-preview:publishDebugApk
Pop-Location
adb -s $Serial install -r build/camera-preview/camera-preview-debug.apk
adb -s $Serial shell am start -n org.flexui.camera.preview/org.guikits.preview.PreviewActivity
```

[Camera Preview](../../../examples/camera_preview/build.gradle.kts) requests camera access
on a button press. **Preview** runs the rear SDR stream until stopped or
paused. **JPEG** decodes and displays a still with EXIF rotation.
**10-bit HLG** displays a single P010 capture. Both modes limit the
request to 1920×1080, close the camera after capture and keep the still
in memory until **Clear**, a mode change or pause. HLG reports precision
as inconclusive if all low sample bits are zero.

The standalone [PreviewLayout](../include/gUIkits/mobile/preview_layout.h)
shares safe-area placement with the JPEG attachment screen. It measures
both tool sets together so switching from capture to RAW keeps the same
preview rectangle. In wide landscape windows the controls sit to the right.
The controls use three to five rows depending on available width and font
scale. When height is limited, scroll the tools to reach tone mapping or
file export. The image and output status remain fixed.

The [Android host](android-screen/src/main/java/org/guikits/preview/PreviewPanel.java)
converts the four screen rectangles from dp into device pixels. The remaining
rectangles are relative to the scroll content, with separate capture and RAW
groups. Only one group is mounted at a time. Camera access, surface lifetime
and image processing are independent of layout measurement.

**RAW** captures one sensor frame, encodes a DNG in memory and displays
a GPU preview. The label reports the actual display path, original dimensions
and DNG size in KiB. The sample limits input to 16,777,216 pixels and
reserves two bytes per pixel plus 2 MiB for the DNG. Full-size PNG export
holds another two bytes per pixel for the sensor mosaic. At 4080×3072,
these two buffers use about 49.8 MiB combined, before preview buffers,
camera images and GPU resources. If the mosaic allocation fails, PNG is
disabled and the DNG remains available.

* Select **EV**, **Warmth**, **Highlights** or **Shadows**, then drag
  the slider. **Reset** returns all four values to zero. These controls
  affect the preview and the edited PNG. The original DNG is unchanged.
* **HDR** switches between 10-bit BT.2020 HLG and SDR on compatible
  displays. The app negotiates the EGL surface, reports the actual
  output and disables HDR when unavailable. A failed GPU setup or draw
  falls back to a CPU-rendered SDR bitmap. No switch recaptures the photo.
* **Save original DNG** writes the unmodified capture. **Save PNG** renders
  the current adjustments at sensor resolution as 16-bit-per-channel sRGB.
  PNG is SDR even when the display is in HLG mode. The output applies
  rotation to pixels and contains no camera or location metadata.
* Both actions open the [system document picker](https://developer.android.com/training/data-storage/shared/documents-files).
  Choosing a destination starts the background write. A document provider
  may be local or remote. No storage permission is requested. If the user
  cancels or the write fails, the active screen offers a retry without
  showing the old image. Check the destination for an incomplete file
  after an I/O failure.
* **Clear** and ordinary backgrounding drop both the original and preview.
  During the picker, the export request keeps the original, plus the mosaic
  and a copy of the adjustments for PNG. These survive a pause or configuration
  change in the same process. No backup is written. A confirmed write can
  finish after the screen closes.

**Live HDR** requests a continuous HLG camera stream. **Stop** releases
the current session. **HLG chart** and **PQ chart** render a generated
ramp, BT.2020 color bars and luminance steps without opening the camera.
Toggle **Tone map HDR to SDR** to compare the same HLG still without
recapturing it. During live HDR, the next frame uses the replacement
output surface while capture continues.

## Use the camera as an attachment screen

The [Android screen module](android-screen/build.gradle.kts) is shared by the
standalone app and the [optional Telemoji build](../../../examples/telemoji/README.md#embedded-android-camera).
Both use the same native bridge and [C++ screen policy](../include/gUIkits/mobile/camera_screen.h).
The policy selects an advertised size, enforces budgets and gates the chat
route to SDR preview and JPEG.

The [PhotoScreen controller](../include/gUIkits/mobile/camera_screen.h)
defines the ordered controls, labels, visibility and allowed transitions
for Android and [iOS](../../../examples/telemoji/README.md#embedded-ios-camera).
The host renders native buttons, retains the current JPEG and filters
late completions before calling `next`. A second shutter during capture
and duplicate submissions during a write are ignored. A failed write
restores review for retry. No pixel data crosses the UI control bridge.

[PhotoLayout](../include/gUIkits/mobile/photo_layout.h) places the title,
preview, status and buttons inside the safe viewport. Pass width and height
in Android dp or iOS points after subtracting insets, plus the system text
scale as a percentage. Apply the safe origin once when positioning views.
The [Android panel](android-screen/src/main/java/org/guikits/preview/PhotoPanel.java)
and [UIKit controller](../ios/photo_controller.cpp) use the same rectangles,
type sizes, foreground and background colors. Native views handle text
measurement, accessible actions, focus and pressed feedback.

On wide landscape screens the controls sit to the right of the preview.
Narrow screens reserve two rows for controls, including the space needed
for **Use photo** during review. A shutter press therefore keeps the
preview rectangle stable. Short windows drop the title first. The
attachment panel never constructs the standalone RAW editor or HDR controls.

The default attachment provider launches the system camera. The optional
build points `Attachments.setCameraActivity` to the non-exported activity
in the same application. Its output must be the application's FileProvider
URI for `attachments/<request UUID>/Camera.jpg`. The screen asks for
permission on **Preview** or **Take photo**. It never opens the device
on entry. A JPEG is reviewed from owned bytes after capture. Preview
rotation leaves those bytes intact. **Use photo** writes the original to
the private destination on a worker and reports success after stream
close. The existing attachment worker validates the import and makes
the chat thumbnail. No image payload travels through an Activity result.

## Preserve the camera output

[CameraOutput](../include/gUIkits/mobile/camera_output.h) is a view.
Consume it in the callback or copy to application-owned storage before
returning. Keep encoding, dimensions, orientation and timestamp with the
copy. The timestamp is in microseconds on the source clock. JPEG marker
checks alone do not prove a complete image can be decoded.

```cpp
#include <gUIkits/mobile/camera_output.h>

void consume(const gUIkits::mobile::CameraOutput &sample,
             std::uint8_t *storage, std::size_t capacity) {
  const auto bytes = sample.packed_size();
  if (!bytes || !sample.copy_to(storage, capacity)) return;
  // Consume storage[0..bytes) after the camera callback returns.
}
```

P010 storage is little-endian Y followed by interleaved CbCr. Samples
occupy the upper ten bits of each 16-bit word. A packed frame uses
`width * height * 3` bytes. Padded input rows and separate Android Cb and
Cr views are supported. The packing helper accepts even dimensions up to
4096×2160 pixels in area. P010 describes storage. The camera profile or
frame attachments establish HDR. A raw sample carries no HDR mastering
metadata, gain map or container. An application that needs these must
preserve them separately. Packing leaves the source transfer intact.

### Android

Include [CameraOutputs](android/org/guikits/mobile/CameraOutputs.java)
in the Android host. On a camera HandlerThread, call `CameraOutputs.inspect(manager)`
for immutable per-device metadata without opening a camera or prompting.
Check lens, sensor orientation, optional flash and zoom, YUV availability,
and `sizes(format)` for each single output. Call `select(format, width, height)`
on the snapshot for the largest fitting size. A null result means no match.
These lists do not guarantee simultaneous outputs. Request `CAMERA` through
the system permission flow before opening the device.
`open` requests JPEG, RAW_SENSOR, P010_HLG or P010_HDR10. HDR requires Android 13+
and both an advertised P010 size and a matching dynamic range profile.
Session creation can still fail. Never silently substitute SDR.

For a single photo or HDR frame pass `continuous=false`. For HDR video
pass `true` and call `close()` on the owner thread on pause or cancellation.
The callback borrows an [Android Image](https://developer.android.com/reference/android/media/Image)
until return. The reader acquires the newest frame. Keep callbacks short.
The [activity](android-screen/src/main/java/org/guikits/preview/PreviewActivity.java)
passes direct buffer slices and byte strides to [JNI](../../../examples/camera_preview/android_host.cpp)
while the image is open. No full-frame Java array is needed for P010.

### RAW stills

Use `CameraOutputs.inspect(manager)` and check `sizes(Format.RAW_SENSOR)`.
Choose a supported sensor size within your memory budget. A 1080p video
limit can exclude every RAW size. Pass the selected size, clockwise
rotation and `continuous=false` to `CameraOutputs.open`. The worker pairs
the image with its total capture result by sensor timestamp in either
arrival order. A mismatch, timeout or cancellation closes the pending
image. There is no automatic fallback to JPEG.

Override `Sink.onRaw` to consume the borrowed
[RawPhoto](android/org/guikits/mobile/RawPhoto.java). Its `image`, `camera`
and `result` describe the same exposure. Call `photo.writeDng(output)`
before returning to stream the DNG to a caller-owned `OutputStream`.
The caller handles I/O errors and closes the stream. Android's
[DngCreator](https://developer.android.com/reference/android/hardware/camera2/DngCreator)
writes sensor samples with capture metadata and orientation. Keep this
work off the UI thread. See the [sample](android-screen/src/main/java/org/guikits/preview/PreviewActivity.java)
for a bounded memory destination.

Call `RawPhoto.retainDng(maxBytes)` in the callback when export should
happen later. The [DngPhoto](android/org/guikits/mobile/DngPhoto.java)
holds immutable bytes, dimensions, rotation and source timestamp without
retaining the image or camera. Check its envelope before publishing it.
`data()` returns a read-only direct view. `writeTo(stream)` uses an independent
cursor and a 64 KiB maximum scratch buffer on every attempt.

C++ `CameraEncoding::Dng` uses the first plane for the complete file.
`packed_size()` checks a classic TIFF header and the DNGVersion tag,
with a 128 MiB envelope limit. It does not decode or validate all image
data. `copy_to()` preserves the exact bytes. Neither HDR renderer accepts
DNG. The optional [Bayer16](../include/gUIkits/mobile/bayer16.h) helper
uses the original little-endian 16-bit sensor words, row stride, CFA,
black levels, white level and RGB gains. It averages Bayer cells into
a linear thumbnail. Word size does not establish sensor precision. An
unsupported mosaic can still yield a DNG without a thumbnail.

#### RAW preview pipeline

`Bayer16::linear_preview` emits little-endian RGB16 up to 1024×1024.
The Android [thumbnail adapter](android-screen/src/main/java/org/guikits/preview/RawThumbnail.java)
reads Camera2 white balance and the sensor-to-linear-sRGB
[color transform](https://developer.android.com/reference/android/hardware/camera2/CaptureResult#COLOR_CORRECTION_TRANSFORM)
from that exposure. It stores the matrix in column order. With no usable
matrix, the preview uses neutral-point gains when available and reports
**Approx. color**. This lightweight path omits lens shading correction
and full-resolution demosaicing.

On the video owner, call `AndroidHdrSurface::create_raw` with a
`RawPreview`. It uploads one RGB16 integer texture per surface. Only
`RawAdjustments` uniforms change between edits. Call `present_raw`
with the rotation and mirror settings. Recreate on a change to the
output profile. The [editor](android-screen/src/main/java/org/guikits/preview/RawEditor.java)
coalesces slider changes and rejects late results after clear. The CPU
fallback uses `RawPreview::render` with the same matrix and controls.
RGB16 and fallback RGBA8 buffers together use at most 10 MiB, excluding
GPU storage, original DNG and display bitmaps.

* Exposure scales linear light by 2^EV within ±3 stops. Warmth shifts
  red and blue in opposite directions by up to one stop. It is relative
  to the as-shot balance and has no calibrated Kelvin scale.
* Highlights and shadows apply luminance-dependent gains. Lowering
  highlights also estimates partially clipped channels from the remaining
  white-balanced channels. This is approximate. A fully saturated region
  contains no recoverable texture.
* The GPU converts linear sRGB to BT.2020 for HLG, with a soft shoulder
  and diffuse white at 75% HLG signal. The SDR paths use a soft shoulder
  and the sRGB transfer function. The RAW path does not produce P010 or
  encode an HDR file.

#### Full-resolution development

[RawNegative](android-screen/src/main/java/org/guikits/preview/RawNegative.java)
copies the sensor plane row by row before the camera callback returns.
No capture or camera permission is required for subsequent rendering.
`Bayer16::develop_rows` processes a range of output rows, accounting for
clockwise rotation. It uses per-site black and white levels, bilinear
demosaicing with reflected edges, and the CPU preview's color transform
and adjustments. The resulting RGB16 is big-endian. Its 16-bit precision
describes the file encoding, not the original sensor bit depth. This path
does not apply lens profiles or noise reduction. Fine details can differ
from the averaged fast preview.

[Rgb16Png](android/org/guikits/mobile/Rgb16Png.java) streams uncompressed
bands of at most 32 rows and 1 MiB into a single deflate stream with a
horizontal filter. It writes directly to a caller-owned stream without
creating a full RGB bitmap. The Android sample uses this writer only
after explicit confirmation.

The [instrumentation test](../../../examples/camera_preview/src/androidTest/java/org/guikits/preview/RawEditorTest.java)
uses synthetic sensor values and intercepts the picker. It switches HLG
and PQ charts through forced SDR and runs [native layout checks](../../../examples/camera_preview/src/androidTest/java/org/guikits/preview/PreviewLayoutTest.java)
with asymmetric insets, five viewport sizes and 100% and 160% text.
It exercises the editor, verifies byte preservation after a simulated I/O failure and
decodes a synthetic 4080×3072 sensor export rotated to 3072×4080. It
checks the PNG header, chunk CRCs, scanlines and pixel direction without
opening a camera or creating a document. Add `-e inspectDisplay true`
before the test component to hold each output for compositor inspection.
Run from the NanoGUI root
after setting the same environment as for the APK build.

```powershell
gUIkits/examples/android/gradlew.bat -p gUIkits/examples/android :camera-preview:publishDebugApk :camera-preview:assembleDebugAndroidTest
adb -s $Serial install -r build/camera-preview/camera-preview-debug.apk
adb -s $Serial install -r -t build/camera-preview/gradle/app/outputs/apk/androidTest/debug/camera-preview-debug-androidTest.apk
adb -s $Serial shell am instrument -w org.flexui.camera.preview.test/org.guikits.preview.RawEditorTest
```

### Preview lifetime on Android

* Share one [MediaSession](../include/gUIkits/mobile/media_session.h)
  per exclusive camera. Zero from `begin` means busy. Keep its ID on
  every callback. On cancellation call `retire` immediately. Only call
  `released` after `Sink.onClosed`, after the native capture has stopped,
  or when opening failed before ownership transferred.
* The sample polls `expire` every 250 ms on the UI thread. It allows eight
  seconds for the first valid input. Live input and presentation each
  need progress within two seconds or five configured frame intervals,
  whichever is longer. A timeout covers the old image and stops preview.
  Retry explicitly. Holding a captured image needs no further input.
* [VideoBinding](android/org/guikits/mobile/VideoBinding.java) owns the
  surface on a separate thread. Revoke before replacing the binding.
  Detach synchronously on surface destruction so the last window access
  finishes. Device shutdown and JPEG decoding run on the camera worker.
* For SDR, hand off `VideoCapture::share_frames()` on the camera owner.
  Live HLG uses [LatestVideoFrame](android/org/guikits/mobile/LatestVideoFrame.java)
  with one slot each for writing, pending and rendering. A new frame can
  replace the pending one. Only schedule rendering when `publish` returns
  true. At 1080p these three P010 buffers use about 17.8 MiB.

Run the [queue test](tests/LatestVideoFrameTest.java) from this directory
with a JDK and an empty output directory.

```sh
javac --release 17 -d out android/org/guikits/mobile/LatestVideoFrame.java tests/LatestVideoFrameTest.java
java -cp out LatestVideoFrameTest
```

### iOS

Link `guikits_ios_photo_screen` for the [UIKit attachment controller](../ios/photo_controller.h).
Obtain camera permission before presenting. Supply an importer that
finishes on the main thread and a cancellation handler. The controller
uses a rear wide-angle camera, an SDR 1920 × 1080 session preset and
one JPEG output. It closes the session before review. ImageIO applies
orientation to a bounded preview and the importer receives the original
JPEG bytes. Missing capabilities, interruptions and timeouts require a
new user action. Session configuration, start and stop use a serial queue
as recommended for [AVCaptureSession](https://developer.apple.com/documentation/avfoundation/avcapturesession).
This implementation still needs an Xcode build and device validation.

Link `guikits_ios_camera_outputs` for the AVFoundation delegates. The
host supplies `NSCameraUsageDescription`, requests access and owns its
session, device and serial queues. Obtain fresh `jpeg_settings` for each
JPEG photo and pass a successful photo callback to `deliver_jpeg`.

For RAW, call `raw_settings` after attaching the photo output. A nil
result indicates no [Bayer RAW format](https://developer.apple.com/documentation/avfoundation/avcapturephotooutput/availablerawphotopixelformattypes-5fatm?language=objc).
Pass the successful RAW photo to `deliver_raw` and copy the borrowed DNG
inside the sink if needed. The adapter does not enable Apple ProRAW.

Select an HDR-capable device format and color space on the host before
calling `request_p010` on the attached video output. Pass the sample
buffer to `deliver_hdr`. It accepts video-range bi-planar 10-bit frames
tagged BT.2020 with HLG or PQ transfer and unlocks the buffer on return.
Missing tags or an incompatible format fail closed. This adapter still
needs an iPhone build and device test. See Apple's [photo output](https://developer.apple.com/documentation/avfoundation/saving-captured-photos)
and [pixel format selection](https://developer.apple.com/documentation/avfoundation/avcapturevideodataoutput/availablevideocvpixelformattypes).

## HDR display and tone mapping

Both presenters accept video-range BT.2020 non-constant luminance P010.
Luma spans 64–940 and neutral chroma is 512. Supply the source transfer
explicitly. Convert full-range or differently tagged input before calling
these APIs. Neither adapter can infer a transfer function from bit depth.
Keep gCanvas UI on its usual layer and place the video layer underneath.
Passing HDR through `VideoFrames` would quantize it to RGBA8.

The [shared shader](hdr_color.h) decodes PQ using ST 2084 and HLG using
a 1000-nit reference display with system gamma 1.2. When targeting SDR,
it applies a luminance curve `1.0075 * Y / (Y + 75)` with Y in nits.
203-nit reference white maps to about 74% linear SDR. The shader converts
linear BT.2020 to Rec.709, reduces out-of-gamut chroma toward neutral at
constant luminance and encodes sRGB. This is a fixed curve. Dynamic
metadata and scene analysis are outside this path.

### Android window

Link `guikits_android_hdr` with the `video-surface` feature. On a dedicated
EGL worker without a current context, create an
[AndroidHdrSurface](../include/gUIkits/mobile/android_hdr_surface.h)
from a SurfaceView window. Pass `allow_hdr=true` only when the display
advertises the matching HLG or HDR10 capability and the user permits HDR.
The renderer verifies the EGL surface color space and 10-bit configuration.
On negotiation failure it tries an 8-bit SDR surface. Report the actual
`output()` to the UI. A null result means neither path could initialize.

Call `present(frame, clockwiseDegrees, mirror)` on that worker before the
frame expires. The renderer uploads integer Y and CbCr textures, repacking
split planes when necessary. HDR output preserves the original transfer.
A mismatched profile, invalid plane, invalid rotation or failed swap
returns false. Destroy the presenter on the same thread before the window
disappears. Recreate it when the screen, input profile or preference changes.

### iOS video layer

Link `guikits_ios_hdr` with `video-surface`. Pass a dedicated CAMetalLayer
with an up-to-date drawable size to [MetalHdrSurface](../ios/hdr_surface.h).
On main, enable EDR only for a capable screen when the user allows it.
On iOS 16+ that selects RGBA16Float in extended linear BT.2020. Otherwise
the layer uses BGRA8Unorm with sRGB output. See Apple's
[EDR layer configuration](https://developer.apple.com/documentation/metal/displaying-hdr-content-in-a-metal-layer).
Pass a current display headroom snapshot to `present` on the serial render
queue. The EDR shader compresses highlights above 75% reference white
toward that limit. The upload ring holds three buffers. Skip a frame if
its slot remains in use. A native iPhone build and display check are pending.

#### iOS RAW preview

On the capture queue, pass an AVFoundation Bayer photo to
[`prepare_raw_preview`](../ios/camera_outputs.h) with per-capture
`RawCalibration` and caller-owned byte storage. The adapter accepts
nonplanar 14-bit Bayer formats stored in little-endian 16-bit words.
Use black levels in CFA tile order, a matching sensor white level, RGB
gains and a column-major sensor-to-linear-sRGB matrix. The host supplies
these values. The adapter does not infer them from the DNG or support
ProRAW. Check `RawPreview::valid()` before presentation. DNG delivery
remains independent of display support.

On the serial Metal owner, call `upload_raw` once before releasing the
RGB16 storage. Pass edits, current headroom, clockwise orientation and
mirroring to `present_raw` on each update. Call `clear_raw` on dismissal
and cover the native layer. GPU submissions already in flight retain
their input until completion. The [shared color functions](raw_color.h)
provide the same white balance, matrix and tone controls on GLES and Metal.
Metal outputs extended linear BT.2020 with a headroom limit or sRGB. The
iOS host UI, file export and device verification remain separate work.

On macOS with Xcode and its Metal toolchain installed, run
`python3 gUIkits/modules/mobile/ios/check_camera.py` from the repository
root to compile the Objective-C++ adapters and the assembled Metal source.
A physical EDR display test remains necessary.

### Verify presentation

With the camera permission denied, select each chart, toggle SDR and
compare the displayed label with `adb shell dumpsys SurfaceFlinger` for the
sample's SurfaceView. On Pixel 8 Pro, HLG and PQ selected RGBA_1010102
with BT2020_HLG and BT2020_PQ respectively. Forced SDR selected RGBA_8888
with V0_SRGB. The bottom row targets 0, 10, 50, 100, 203, 400, 600 and
1000 nits. These are encoded targets. Compositor checks and GPU readback
cannot measure physical panel luminance or color accuracy.

## Draw SDR on the gCanvas owner thread

Link `guikits_mobile_camera` and `guikits_video_surface`. For decoder-only
use, stage `surface` and link only `guikits_video_surface`. Check
`compiled_media()` in the consumer. `CameraStream` describes the TurboMedia
adapter. Native Camera2 and AVFoundation output profiles require separate
device queries.

1. Open `VideoCapture` on a serial worker after permission. The adapter
   selects the largest allowed native mode and then the highest matching
   rounded frame rate. Wait for a valid frame before reporting active.
2. Keep one producer and one render consumer per fixed-size `VideoFrames`.
   The three buffers hold at most 1920×1080 pixels each. Stale frames
   are dropped. The default Android I420 path assumes BT.601 limited
   range and iOS NV12 assumes BT.601 full range. Direct publishers can
   specify BT.601 or BT.709 with either range.
3. Create one `VideoSurface` per fixed extent on the context owner. Call
   `upload` before drawing, then `draw` with the clockwise rotation and
   display-space mirror flag. The preview uses libyuv on CPU and updates
   a gCanvas RGBA8 image. The GPU handles placement, fitting and rotation.
   The context owns the image until teardown.
4. Revoke consumers on permission loss or backgrounding. Keep the shared
   queue alive until both owners finish. Destroy the video surface before
   the context, then the EGL host.

The [Android matrix](../media/README.md#run-the-android-matrix) exercises
permission gates, JPEG markers, padded P010 planes, concurrent publication
and GLES pixel readback without opening a camera. Pixel 8 Pro hardware
checks verified JPEG display, HLG still presentation, switching the same
still to SDR and back to HLG, and both generated HDR charts.
The live test switched rear SDR to HLG, tone mapped to SDR and restored
HLG. The compositor reported 10-bit BT.2020 HLG and 8-bit sRGB. The two
camera opens matched two closes and no active client remained after Home.
A single rear RAW capture produced a 4080×3072 DNG and an SDR thumbnail.
Clearing the result left no active camera client. Separate synthetic
tests exercise RAW GPU display and the HLG/SDR switch, compare SDR
readback with the CPU path within two 8-bit codes and check a 10-bit
HLG ramp. These tests do not assess photographic color accuracy.
MJPEG, PQ camera input and iOS remain separate device checks.
