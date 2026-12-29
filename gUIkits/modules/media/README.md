# gUIkits Media

Include the [media headers](../../include/gUIkits/media/) that declare the APIs you use.
For example, `<gUIkits/media/audio.h>` declares `AudioInput` and `AudioOutput`,
and `<gUIkits/media/camera.h>` declares `Camera`. All use the `gUIkits::media` namespace.

The optional device library delegates device I/O to TurboMedia `device_io/capture_playback`. SIP, WebRTC, codec negotiation, transport, echo processing and call state stay in the calling engine. Permission prompts, routes, background services and interruption handling belong to the OS host.

## Choose a target

- Link the header-only `guikits_media` for `VideoSink`, capability checks, reservations and `MediaSession`. Relay and Meeting use `<gUIkits/media/stream.h>` to display existing call and settings frames. Their engines own device access. The host supplies separate reservation callbacks to each native engine.
- Link `guikits_media_devices` for `DeviceManager::enumerate`, `AudioInput`, `AudioOutput`, `Camera`, `ScreenCapture`, `VideoFrames` and `VideoSurface`. This source target requires matching TurboMedia and gView SDKs. The published gUIkits 0.3.0 binary package predates these additions.
- The [mobile component targets](../mobile/media/README.md) still work individually. The old AudioRecorder, AudioPlayer and VideoCapture names are aliases. Rebuild consumers from source. The devices preset includes PCM, SDR preview and native MJPEG where supported. Opus, RTC, HDR and RAW have separate targets or host adapters.

## Build and test

Use the repository's matching SDK environment for the selected platform. Stage one directory per ABI. For example, on Windows with LLVM-MinGW x64 use the TurboMedia release library directory and its matching vcpkg triplet directory.

```powershell
python -B gUIkits/modules/mobile/voice/stage.py --component devices --platform windows --source $TurboMedia --lib $MediaLib --vcpkg $Triplet --out $env:GUIKITS_TURBOMEDIA_ROOT
slate exec with-options -- test --preset windows-llvm-mingw --features media-devices --targets media_devices
```

For Android arm64 use `--platform android` and `slate exec with-options -- build --preset android-ndk-arm64 --features media-devices --tests --targets guikits_media_test`. Run the test on the device with matching `libsalts.so` and `libc++_shared.so` on its library path. For iOS use `--platform ios` and `slate exec with-options -- build --preset ios-clang-arm64 --features media-devices --targets guikits_media_devices` on macOS. The iOS target requires device validation. Windows, Android and iOS are the currently configured targets.

## Applications

For a decoded image that the application already owns, construct one sink with the renderer's upload callable. On the render thread, mark the image dirty only if `present` succeeds.

```cpp
gUIkits::media::VideoSink sink(upload);
if (sink.present("remote", {width, height, rgba.data(), rgba.size()}))
  image.mark_paint_dirty();
```

For local devices, enumerate on the control thread. Use a microphone or camera ID, the complete speaker Device or the screen index. IDs are scoped to the backend and can change after hotplug. For audio, request a mode in `AudioSession` and authorize its token from the corresponding host result. Start the authorized endpoints on a worker. For a camera preview, call `MediaSession::begin` and `Camera::start_preview`. Report submitted frames from the renderer and poll `expire` from the control owner. Retire the session, stop the camera and acknowledge `released` before opening another session.

For screen input, pass an explicit host grant and a nonblocking callback to `ScreenCapture::start`. On Android attach `android_surface(env)` to a host-owned MediaProjection VirtualDisplay. Handle a null surface, display failure and revocation by detaching the display and stopping capture. The Android producer delivers packed I420. ReplayKit delivers NV12 on iOS and DXGI delivers BGRA on Windows. The callback can consume the native bytes directly or call `ScreenFrame::publish` on a matching fixed-size queue. Recreate the queue on a size change, outside the callback. The preview queue accepts even dimensions up to 3840 per side and 1920 × 1080 total pixels. Larger screens need an external sink or downscaling. Screen input provides video only. Recording, audio loopback and transmission require additional components.

## Native engine ownership

Bind `manager.reservation(Endpoint::Camera)` on the host and pass the returned callable into the engine when constructing it. On the control worker, invoke the callable before the first device operation. An empty token means busy. Hold the successful token until capture stops, its callbacks drain and the handle is destroyed. Copies share the token. The last release returns the slot. This bridge uses `std::function` and `std::shared_ptr`, so both sides must use a compatible C++ runtime and the host must remain loaded until its workers and tokens are gone.

Relay and Meeting pass these callbacks through `turbomedia::DeviceAccess`. Their UI and native media libraries can share one host table even when built as different Android shared objects. Relay reserves both directions before starting a call. If the speaker is busy, the microphone reservation is returned immediately. Meeting shares the same callbacks between settings and the call worker. The Android MediaProjection producer reserves the screen when preparing the surface. The sending track reads from that producer without a second reservation. Windows capture reserves its own DXGI producer.

Standalone engines can omit a hook to retain direct backend access. A host must supply hooks for every role it wants to arbitrate. Each process has its own table. Android permissions, native device contention and the system projection grant remain independent checks.

## Ownership and delivery

- Use one DeviceManager per device domain. The default manager shares a reservation table within one linked module. Pass the same manager to all inputs, outputs and cameras in an application. Reserve the corresponding endpoint before an external engine opens it. A reservation covers one endpoint role, including all device IDs for that role. Other roles remain available. An unsuccessful reservation returns an empty lease. Release after the backend has stopped and its callbacks have drained. The manager cannot arbitrate unrelated processes or unregistered native handles.
- The control owner serializes open, stop and destruction outside callbacks. Permission and session tokens come from the host. No device is opened by a capability query. A failed open rolls back its reservation. On revocation, stop the producer, join its worker and then release the permission session.
- Interleaved signed PCM16 input and screen samples are borrowed until callback return. Callbacks may arrive during start. They must not throw, block, mutate lifecycle state or retain raw pointers. A playback short write leaves the unaccepted suffix with the producer. The backend bounds its queue in milliseconds.
- For a fixed-size preview, one producer publishes into VideoFrames and one render owner calls take or VideoSurface::upload. Three fixed RGBA slots retain the latest pending frame. A superseded pending frame increments dropped(). Invalid input leaves the previous frame intact. The consumer's view expires on its next take. Retain share_frames() before crossing threads. Stop publishing before destroying the stream.
- A SIP or RTC engine can instead use its existing frame storage. Present a borrowed RGBA image through VideoSink on the renderer thread. The sink validates the extent and exact byte count before a synchronous upload. It queues no frames, opens no device and does not extend the buffer lifetime. A rejected frame never reaches the renderer.
