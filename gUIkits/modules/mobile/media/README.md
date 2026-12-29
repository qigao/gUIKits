# Select mobile media components

For the shared PCM, camera, screen and external video interfaces see
[gUIkits Media](../../media/README.md). The targets below select individual mobile features.

[Platform coverage](../../../docs/MEDIA_CAPABILITIES.md) describes the app
integrations and remaining device checks. Select a component when staging
the SDK, enable the matching Slate features and link the target in the
consumer. Building a preset alone does not attach every target to the UI.

| SDK component | Slate features | Consumer target | Entry point |
| --- | --- | --- | --- |
| None | None | `guikits_mobile_media` | [media.h](../include/gUIkits/mobile/media.h) |
| `playback` | `turbo-playback` | `guikits_mobile_playback` | [playback.h](../include/gUIkits/mobile/playback.h) |
| `audio` (default) | `turbo-playback`, `turbo-audio` | `guikits_mobile_voice` | [audio.h](../include/gUIkits/mobile/audio.h) and [voice.h](../include/gUIkits/mobile/voice.h) |
| `surface` | `video-frames`, `video-surface` | `guikits_video_surface` | [SDR surface](../video/README.md) |
| Native video layer | `video-surface` | `guikits_android_hdr` or `guikits_ios_hdr` | [HDR display and tone mapping](../video/README.md#hdr-display-and-tone-mapping) |
| `camera` | `video-frames`, `turbo-camera` | `guikits_mobile_camera` | [VideoCapture](../include/gUIkits/mobile/video_capture.h) |
| `video` | `turbo-video` | `guikits_mobile_video` | TurboMedia `turbo_video_codec.h` |
| `rtc` (Android arm64) | `turbo-rtc` | `guikits_mobile_rtc` | [rtc.h](../include/gUIkits/mobile/rtc.h) and TurboMedia `turbo_rtc_client.h` |

The existing Telemoji voice presets enable both audio features. Update
custom presets that previously specified only `turbo-audio` to include
`turbo-playback`. For music and communication devices see the separate
[platform adapters](../voice/STREAMING.md).

## Stage and link

Supply a TurboMedia source tree matching the target archives and vcpkg
triplet. Keep a separate output directory for each ABI and selection.
The following PowerShell example runs from the NanoGUI root after the
[Android SDK setup](../../../docs/MOBILE_PORTING.md#android-device).

```powershell
python -B gUIkits/modules/mobile/voice/stage.py --platform android --source $TurboMedia --lib $ArchiveDir --vcpkg $Triplet --component playback --out build/media-playback
$env:GUIKITS_TURBOMEDIA_ROOT = (Resolve-Path build/media-playback).Path
slate exec with-options -- build --preset android-ndk-arm64 --features turbo-playback --target guikits_mobile_playback
```

Repeat `--component` to combine selections. For Android RTC add
`--rtc-runtime` with the matched arm64 shared libraries listed in
[stage.py](../voice/stage.py). Use one compatible Salts and NDK C++
runtime for the application. The RTC target stages the remaining shared
libraries via Slate runtimeBins. Package the target runtime and the vendor
notices for every distributed library. The SDK staging step only copies
the supplied TurboMedia and selected static dependency notices.

Choose `android-ndk-arm64` or `ios-clang-arm64` and pass `--features` with
`turbo-playback`, `turbo-audio`, `video-surface`, `turbo-camera` or `turbo-video`.
For the combined Android case use `--features turbo-audio,turbo-video,turbo-rtc,turbo-camera`.
The [options helper](../../../../tools/slate/README.md) adds playback for
audio and the frame and surface dependencies for camera. For iOS, stage
iPhoneOS arm64 archives with `--platform ios`.
Header-only targets expose the upstream API and link dependencies to
the executable or shared library that consumes them.

The stage writes `components.txt`. Telemoji only enables voice notes
and microphone declarations for an audio selection. Existing unmarked
voice SDKs retain their original behavior. A video-only or RTC-only SDK
does not turn the chat preview into a call. The application supplies
permissions, focus and any required network configuration.

## Runtime decisions

Call `compiled_media()` in the consumer that links the selected targets.
Pass its value to shared UI code. The snapshot describes dependencies of
that target. It never probes a device, requests permission or tests network
reachability.

```cpp
#include <gUIkits/mobile/media.h>

using namespace gUIkits::mobile;

MediaStatus microphone(MediaPermission access, bool attached, bool capturing) {
  return compiled_media().status(MediaFeature::Microphone, [&](MediaFeature) {
    if (!attached) return MediaStatus::NoHost;
    return capturing ? MediaStatus::Active : MediaStatus::Idle;
  }, access);
}
```

A missing component returns `NotBuilt` before the probe runs. An unknown
microphone grant returns `NeedsPermission` and refusal returns `Denied`.
The probe reads the latest owner-thread device status. Return `Busy` or
`Unavailable` when opening fails. An idle device may still fail to start.
Camera streams use the same permission gate. Screen streaming is unavailable.

* **Surface** converts 8-bit I420 or NV12 and draws an image through gCanvas.
  Link it alone to display decoder frames without camera access.
* **Camera** adds a TurboMedia device producer. The camera preset also
  enables the surface. Link both targets for live preview. Host camera
  sessions can separately supply [JPEG and HDR](../video/README.md).
  Check the selected device and profile before offering each operation.

* **Playback** accepts interleaved S16 PCM. Only the output endpoint is
  linked. No Opus, camera backend or RTC runtime is needed.
* **Audio** adds capture, Opus and short voice notes. TurboMedia shares
  its capture dispatcher with camera and screen capture. It pulls in some
  device libraries even when the app has no camera access.
* **Video** uses TurboMedia's static video codec and its libvpx, OpenH264,
  x265 and libde265 dependencies. Use contiguous I420 frames and always
  set output capacity before encode/decode. Own and destroy each codec on
  a worker. Only the VP8 round trip has been exercised here.
* **RTC** uses the Android WHIP audio publisher. Its SDK brings a combined
  codec runtime and device libraries. It accepts PCM from the host, with
  no implicit microphone grant. Drive the upstream client on a single
  worker. Read `publisher_status(client)` there and publish a snapshot to
  the UI. `Ready` means prepared, `Active` requires a connected session.
  Stop before destroying a remote session and handle cleanup failures.
  No subscriber, signaling UI or two-way call is included.

## Run the Android matrix

Use the NDK tools for the target ABI. The runner creates a different build
directory per case, checks linked libraries and symbols, then runs each
executable in a temporary directory on the selected device. It removes the
files afterwards. The eight cases cover `none`, `playback`, `audio`, `surface`,
`camera`, `video`, `rtc` and `all`. Repeat `--case` to run a subset. The RTC cases use only
the upstream test CA and never start signaling. Playback sends digital
silence. No case opens a microphone or camera.

```powershell
$bin = "$env:ANDROID_NDK_TOOLCHAIN_DIR/bin"
python -B gUIkits/modules/mobile/media/check_android.py --serial $Serial --source $TurboMedia --lib $ArchiveDir --vcpkg $Triplet --rtc-runtime $RtcRuntime --out build/media-check --cxx "$Runtime/libc++_shared.so" --nm "$bin/llvm-nm.exe" --readelf "$bin/llvm-readelf.exe"
```

See [test_media.cpp](test_media.cpp) for the VP8, playback and publisher
checks. Each case writes `build.log` and, on success, `result.txt`.
