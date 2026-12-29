# Audio and video across platforms

**Telemoji can record and play local voice notes in voice-enabled mobile
builds. Its call screen is a preview.** No gUIkits example connects a
remote media peer through this integration. Photo capture, file import,
microphone recording, camera streaming and screen sharing are separate
operations.

[gUIkits Media](../modules/media/README.md) provides an optional devices
target for Windows, Android and iOS. The external Relay and Meeting clients
use its header-only video sink. Their protocol engines retain device ownership.
For mobile feature flags, dependencies and runtime queries see the
[component build guide](../modules/mobile/media/README.md).

For the proposed shared app interface, see the [SDK design](MOBILE_SDK_DESIGN.md)
and [camera session contract](CAMERA_SESSION_DESIGN.md). The table below tracks
only the current implementation.

## What an application can use

The table describes this checkout. **Integrated** means the example calls
the adapter. **Adapter** means a host can opt in and must provide lifecycle
and configuration. **Preview** means UI or fixtures only. **Absent** means
no gUIkits integration for that operation. These labels describe code,
not a grant of permission or a device test.

| Operation | Android | iOS | Windows, Linux, macOS |
| --- | --- | --- | --- |
| Telemoji voice note, local replay | Integrated with voice build | Integrated with voice build | Absent |
| PCM streaming | C++ adapter | C++ adapter | Windows devices target |
| 20 ms Opus packets | Mobile voice target | Mobile voice target | Mobile target excluded |
| Full-duplex call devices | Adapter via AudioRecord and AudioTrack | Adapter via VoiceProcessingIO | Absent |
| Echo cancellation | Optional recording-session effect, check enablement | Voice processing requested on duplex unit | Absent |
| Call device selection | Communication device ID on API 31+, otherwise system routing | Preferred input UID, paired output follows OS routing | Absent |
| Background music | Opt-in media playback service and MediaSession | Opt-in AVPlayer and audio background mode | Absent |
| Background microphone or capture of other apps’ audio | Absent | Absent | Absent |
| Still photo, file import and sharing | Integrated through system UI | Integrated through system UI | Mobile adapters excluded |
| SDR camera preview | Camera Preview and optional Telemoji screen, TurboMedia I420 | Optional AVFoundation preview and separate TurboMedia NV12 adapter, untested | Windows Media Foundation adapter |
| Native JPEG | Camera2 single shot and reviewed attachment | [AVFoundation JPEG attachment](../examples/telemoji/README.md#embedded-ios-camera), untested | Mobile target excluded |
| RAW still | [Camera2 RAW_SENSOR](../modules/mobile/video/README.md#raw-stills) with matching metadata, original DNG, GPU HLG/SDR editing and full-size SDR RGB16 PNG | AVFoundation DNG and 14-bit Bayer to Metal EDR/SDR adapters with host calibration, untested | Mobile target excluded |
| 10-bit P010 | Camera2 HLG10 or HDR10 when advertised | AVFoundation delegate adapter for tagged BT.2020 HLG or PQ, untested | Mobile target excluded |
| [HDR display and tone mapping](../modules/mobile/video/README.md#hdr-display-and-tone-mapping) | GLES 10-bit HLG and PQ, sRGB fallback | Metal EDR and sRGB adapter, untested | Mobile target excluded |
| Screen frames | I420 adapter with host MediaProjection | ReplayKit NV12 adapter, untested | Windows DXGI BGRA adapter |
| Video recording | Absent | Absent | Absent |
| Raw I420 video encode/decode | Opt-in SDK, VP8 tested | Opt-in SDK, untested | Mobile target excluded |
| SDR video surface | gCanvas GLES, tested | gCanvas adapter, untested | Windows gCanvas adapter |
| Synchronized playback | Absent | Absent | Absent |
| WHIP audio publisher | Opt-in SDK, offline setup tested | Absent | Mobile target excluded |
| Peer audio/video call or screen sharing | Preview only for voice calls | Preview only for voice calls | Preview only |

The [mobile voice target](../modules/mobile/voice/module.json) requires
Android or iOS with `turbo-playback` and `turbo-audio`. The [Telemoji build](../examples/telemoji/module.json)
does not link that target on desktop. A build without it reports unavailable
on a microphone tap. A message with only a title and duration has no
playable payload. Recorded notes stay in memory for the current session.

[Call devices and music](../modules/mobile/voice/STREAMING.md) are independent
host integrations. The shipping chat apps do not register the Android music
service or enable background audio on iOS. Pocket Notes does not request
microphone access. The [attachment path](../modules/mobile/ATTACHMENTS.md)
can copy a media file as opaque data. It exposes neither a frame stream nor
a media player. The [softphone preview](../examples/softphone/video-preview-assets.md)
uses two still images.

## What TurboMedia supplies

The companion checkout selects these source backends in
`device_io/capture_playback/module.json`. This is an inventory of upstream
code. It does not establish a working gUIkits port on the listed hardware.

| Platform | Microphone | PCM output | Camera | Screen input |
| --- | --- | --- | --- | --- |
| Android | OpenSL ES | miniaudio | Camera2 NDK | ImageReader with host MediaProjection |
| iOS | AVAudioEngine | miniaudio | AVFoundation | ReplayKit |
| Windows | miniaudio | miniaudio | Media Foundation | DXGI |
| Linux | miniaudio | miniaudio | V4L2 | PipeWire or X11 |
| macOS | miniaudio | miniaudio | AVFoundation | ScreenCaptureKit |

The [staging script](../modules/mobile/voice/stage.py) selects components
per ABI. The playback target pulls the PCM sink from a static archive.
Microphone capture uses a dispatcher shared with camera and screen
backends, so the full voice build can still require Android camera and
media libraries. Neither the playback nor voice target links the video
codec SDK or RTC publisher. RTC has its own upstream dependencies,
including the shared codec runtime. It does not automatically expose
the standalone video codec API to a consumer.

The optional video SDK accepts and returns raw frames. There is no
`turbo_media_player` integration. Test hardware acceleration, formats,
resolutions and frame rates independently for each device.

## Ownership and runtime decisions

1. **Shared C++** owns UI intent, request identity, bounded PCM storage,
   Opus encode/decode and local clip lifetime. [AudioSession](../modules/mobile/include/gUIkits/mobile/audio.h)
   matches callbacks to the pending request. A call-mode token alone
   provides no AEC, routing, network connection or background execution.
2. **Platform host** owns permission prompts, focus, route selection,
   interruptions and lifecycle. Use one device owner at a time. Choose
   either the raw capture/playback pair or the platform duplex adapter.
   If AEC is required and cannot be enabled, fail the request. A route
   selection request can succeed before the OS switches devices.
3. **Application and transport** own peer identity, signaling, transport
   security, packet sequencing, jitter policy, synchronization and reconnect.
   Do not show a connected or encrypted state based on a running codec or
   local device. Stop and join workers before releasing their storage.
4. **Rendering** consumes the latest SDR frame on the gCanvas owner
   thread. The [camera guide](../modules/mobile/video/README.md) describes
   plane layout, color assumptions and lifetimes. Keep JPEG, RAW and 10-bit
   outputs separate from the RGBA8 preview. The host selects the profile
   and owns camera access. No camera target requires RTC.

Check the build and host registration before requesting access. Check
permission, device open and actual route separately. Only a running endpoint
may drive a recording or playback indicator. On refusal or interruption,
invalidate pending requests, release the device and report the reason.
Never create a message from an elapsed timer.

## Verification and release scope

| Evidence | Coverage | Still requires a device test |
| --- | --- | --- |
| [Android component checks](../modules/mobile/media/check_android.py) on Pixel 8 Pro | Base, playback, voice, surface, camera, video, RTC and combined builds. VP8 synthetic frame round trip. RTC prepared and closed without connecting | Network publishing, remote reception, live video, clock synchronization |
| [Camera Preview](../modules/mobile/video/README.md) on Pixel 8 Pro | Rear JPEG and HLG still display at 1920×1080, 4080×3072 RAW to DNG with SDR thumbnail, live SDR and HLG, and SDR mapping without reopening HLG capture. Synthetic GLES rotation, mirror, texture updates, HLG/PQ display, SDR conversion and full-size RGB16 PNG round trip | Real photo export to a document provider, sustained HDR streaming, PQ camera input, MJPEG devices |
| [Android native checks](../modules/mobile/voice/check_android.py) on Pixel 8 Pro | Synthetic duplex PCM, Opus round trip and packet loss, partial writes, real silent output | Physical microphone, audible quality and acoustic echo cancellation |
| [Android soak checks](../examples/telemoji/README.md) on Pixel 8 Pro | Missing microphone permission, background completion of a silent WAV in a test service, fixture imports | Interactive permission grant, headset changes, real camera, interruptions and lock screen |
| [Windows Vulkan smoke test](../examples/telemoji/test_interactions.cpp) | UI behavior, unavailable microphone and call preview | The Telemoji desktop example omits the optional devices target |
| iOS, macOS and Linux | Source review only for this change | Build and run on each target before claiming parity |

For a new capability, update the operation row, identify its owning target
and opt-in configuration, then record the exact build, device and test.
For calls require two independent peers with measured send and receive
paths. For video include orientation, resume, route loss, sustained frame
delivery and audio/video drift. Keep unsupported, permission denied, busy
and disconnected outcomes distinct in new host APIs.
