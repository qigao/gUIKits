# Mobile audio

`guikits_mobile_voice` wraps TurboMedia's `turbo_media_capture_playback`
and `turbo_media_audio_codec` static libraries. It handles foreground
microphone capture and app playback. It does not record other applications,
enable a background microphone or upload recordings. The data path uses
48 kHz mono S16 and 20 ms Opus packets targeting 24 kbit/s. The compressed
clip is an in-memory packet sequence, without a file container.

Use [the streaming and call guide](STREAMING.md) for raw PCM, two-way
Opus, platform echo cancellation, Bluetooth routing and opt-in music playback.

Check the [platform matrix](../../../docs/MEDIA_CAPABILITIES.md) before
using the voice target for a new app. Video and peer transport are separate.

For standalone playback, video codecs and RTC publishing see the
[component build guide](../media/README.md). The example below uses the
default audio selection, which includes playback.

## Enable a build

Build the two TurboMedia targets for the same ABI as the host. Supply the
matching TurboMedia checkout, archive directory and vcpkg triplet directory.
The capture target also needs the same Salts ABI used by gUIkits. Use a
separate staging directory per ABI. From the NanoGUI root on Windows, for
example, use the following with directories from your TurboMedia build.

```powershell
python -B gUIkits/modules/mobile/voice/stage.py --platform android --source $TurboMedia --lib $ArchiveDir --vcpkg $AndroidTriplet --out build/voice-sdk/android
$env:GUIKITS_TURBOMEDIA_ROOT = (Resolve-Path build/voice-sdk/android).Path
slate exec telemoji-android
```

The Android stage includes Opus, libyuv and JPEG archives in addition to
the two TurboMedia archives. The debug and release variants merge the
microphone permission and include the licenses. The isolated soak APK
does not request microphone access. Gradle selects `turbo-audio` on
`android-ndk-arm64`. Pass the normal SDK and vcpkg options from the
[Telemoji build guide](../../../examples/telemoji/README.md) if needed.

On macOS run the staging script with `--platform ios`, iPhoneOS arm64
archives, and an iOS vcpkg directory containing Opus and the license files.
Export the absolute path as `GUIKITS_TURBOMEDIA_ROOT` before running the
regular iOS bundle builder. It enables `turbo-audio` alongside the selected
`moltenvk` or `metal` renderer and adds the microphone usage description.
Unset the variable for builds without voice support.

## Integrate a host

Keep one [Voice](../include/gUIkits/mobile/voice.h) on the UI thread.
Call `record()` or `play(clip)` from an explicit user action. Pass the
signed token to the host. Positive requests need microphone access,
negative requests need playback focus, and zero releases the current
session. Forward the matching decision to `authorize()`. A denied or stale
decision cannot open the microphone. Only show a live recording indicator
when `capturing()` is true. Poll on a short timer while work is outstanding.
When `full()` is true, release focus and await a user decision. Call
`send()` to encode, or `cancel()` to discard immediately. Resume polling after
send. Attach a clip only after a successful result. Telemoji retains up to
32 local recordings in memory, released on message deletion or app exit.

* Android uses [VoiceAccess](../android/java/org/guikits/mobile/VoiceAccess.java)
  for runtime permission, audio focus and noisy route changes. Forward
  permission results and the resume, pause and stop lifecycle callbacks.
* iOS uses [GUIKitsVoiceAccess](../ios/voice_access.cpp) for permission,
  interruption and route loss. TurboMedia configures the recording format.
  Suspend devices when inactive and invalidate pending requests when the
  scene enters the background.

## Ownership and shutdown

One UI owner requests permission and audio focus before starting a job.
One worker owns capture, playback and Opus instances. The single microphone
callback copies borrowed S16 mono samples into a fixed 30-second buffer
(48 kHz, 2,880,000 bytes). It never waits for the UI or calls JNI.
At capacity the worker closes the device and waits for explicit confirmation.
Only after capture has stopped and callbacks have quiesced may the worker
encode the samples. One clip holds up to 1,500 Opus packets with a 256 KiB
payload budget. Oversize clips and device failures report an error.
The UI takes a completed result once through `poll()`. The worker feeds
one decoded frame at a time and retries only the unwritten suffix on
backpressure. Device stalls time out. Cancelling invalidates permission
requests and detaches the UI from the result immediately. A process-wide
worker keeps the job and its buffers alive until the device stops. During
that interval `Voice::busy()` stays true and another screen cannot take the
endpoint. Check the return value of `record()` or `play()` on every attempt.
Only worker shutdown at process exit joins the thread.
Interruption and backgrounding discard unsent audio. No automatic restart.

## Verify

After the Android build, run both device checks with the target-matched
runtime libraries. The script creates a temporary directory on the selected
device and removes it after both runs.

```powershell
python -B gUIkits/modules/mobile/voice/check_android.py --serial $Serial --adb "$env:ANDROID_HOME/platform-tools/adb.exe" --clang "$env:ANDROID_NDK_TOOLCHAIN_DIR/bin/clang++.exe" --sdk $env:GUIKITS_TURBOMEDIA_ROOT --runtime build/android-telemoji/gradle/app/generated/slate/jniLibs/release/arm64-v8a
```

Compile `../../media/playback.cpp`, `../../media/audio.cpp`, `audio.cpp`, `voice.cpp` and [test_voice.cpp](test_voice.cpp) as C++17 against
both gUIkits and mobile include directories, the staged headers, TurboMedia audio codec and Opus with assertions enabled.
This test substitutes the device endpoints and checks split input buffers,
backpressure, cancellation, stale permissions, a concurrent PCM queue,
two-way Opus with one lost packet and an actual Opus round trip.
For [test_playback.cpp](test_playback.cpp) link the full production device
libraries and Salts. It plays only 300 ms of digitally silent audio. Neither
test captures ambient sound. On a consenting device separately verify the
microphone prompt, a spoken recording, playback quality, route changes,
interruption, old clips after deleting another clip and cancellation on
backgrounding. Check that a denied prompt adds no message.
