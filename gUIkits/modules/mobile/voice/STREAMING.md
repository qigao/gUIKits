# Streaming audio on mobile

## Choose an owner

Use [Voice](../include/gUIkits/mobile/voice.h) for a short, local recording.
For PCM output only, link `guikits_mobile_playback` and include
[playback.h](../include/gUIkits/mobile/playback.h). Recording and Opus
require `guikits_mobile_voice` and [audio.h](../include/gUIkits/mobile/audio.h).
See [component selection](../media/README.md). Each app coordinates one audio
owner at a time. Stop an existing recording, music player or call before
opening the next one. A session tracks a request within one owner. It does
not grant operating system permissions or arbitrate between apps.

## Play a PCM stream

On the control thread, keep an `AudioSession` alive and call
`session.request(AudioSession::Mode::Playback)`. A zero result means the
request failed. Pass the signed token to Android `VoiceAccess.update` or
iOS `GUIKitsVoiceAccess`. Forward their decision to
`session.authorize(token, allowed)`. Start the worker only on success.
A later focus loss for that token means cancel, join, then release. Ignore
late callbacks for older tokens.

The following function runs on a worker with an authorized session.
`next` fills one interleaved stereo block and returns a frame count.
It returns zero at EOF and must observe cancellation if it blocks.

```cpp
#include <gUIkits/mobile/playback.h>
#include <atomic>
#include <chrono>
#include <thread>

template<class Source>
bool play(gUIkits::mobile::AudioSession &session, Source next,
          const std::atomic<bool> &cancel) {
  using namespace std::chrono_literals;
  using Clock = std::chrono::steady_clock;
  gUIkits::mobile::AudioPlayer player;
  if (!player.start(session, 48000, 2, 120)) return false;
  std::int16_t samples[960 * 2];
  while (!cancel) {
    std::size_t frames = next(samples, 960);
    if (frames > 960) return false;
    if (!frames) break;
    auto deadline = Clock::now() + 2s;
    for (std::size_t offset = 0; offset < frames; ) {
      std::size_t accepted;
      if (cancel || Clock::now() >= deadline ||
          !player.write(samples + offset * 2, frames - offset, accepted)) return false;
      offset += accepted;
      if (!accepted) std::this_thread::sleep_for(5ms);
    }
  }
  auto deadline = Clock::now() + 2s;
  while (!cancel && player.buffered()) {
    if (Clock::now() >= deadline) return false;
    std::this_thread::sleep_for(5ms);
  }
  // The sink can still hold a device period after the ring drains.
  if (!cancel) std::this_thread::sleep_for(120ms);
  return !cancel;
}
```

After the worker exits, call `session.release()` and update the platform
access object with zero. `AudioPlayer::pause()` and `resume()` retain the
device. Stop the producer before `stop()`. Rates are 8, 16, 24 or 48 kHz,
one or two channels. Device support varies.

For microphone input use `Mode::Record` and `AudioRecorder::start`. Allocate
the callback context first. The PCM pointer is borrowed. Copy only complete
frames to preallocated storage. Stop before freeing the context. The callback
must not allocate, block or invoke UI code. [AudioQueue](../include/gUIkits/mobile/audio_queue.h)
provides a bounded single-producer, single-consumer mono queue. It returns
the number of samples transferred. Track overruns instead of blocking the
device callback.

## Call audio

Use the platform duplex endpoint for acoustic echo cancellation. The
ordinary TurboMedia pair in `Mode::Call` supports concurrent input and
output but cannot promise echo cancellation. Use one device path per call.

* Android hosts add `RECORD_AUDIO` and `MODIFY_AUDIO_SETTINGS`, request
  microphone access on a user action and wait for the Activity to regain
  focus. Create [CallAudio](../android/java/org/guikits/mobile/CallAudio.java)
  on main with an interruption callback. `start(true)` requires a working
  [platform AEC](https://developer.android.com/reference/android/media/audiofx/AcousticEchoCanceler)
  on the recording session. For optional AEC, call `start(false)` and
  inspect `echoEnabled()`. Check the start result before starting a worker.
  On Android 12 and later present `routes()` and pass a current device ID
  to `selectRoute`. Confirm the resulting route with `currentRoute()`.
  Earlier versions use system routing. A pause, focus loss or removal of
  an explicitly selected device stops the endpoints. Close on hangup.
* iOS hosts link `guikits_ios_voice_access`, provide
  `NSMicrophoneUsageDescription` and obtain permission first.
  [GUIKitsCallAudio](../ios/call_audio.h) starts VoiceProcessingIO with
  voice chat mode and Bluetooth input support. Use `routes` and
  `selectInput:` with an available input UID. OS routing determines the
  paired output. Observe `active` on the worker and stop on hangup.
  Interruption, loss of an old route or inactivity ends this session.

Both endpoints expose 48 kHz mono S16. Android transfers samples in
`short[]` and iOS uses `int16_t *`. Keep partial reads until a frame is
full. A zero transfer means no progress. Negative Android results indicate
errors. Use bounded retries and abandon stale packets. Create a new endpoint
per call. Keep it alive until the worker exits.

For the transport worker construct `OpusStream(AudioSession::Mode::Call)`
and check it succeeded. Encode each 960-sample `OpusStream::Frame` into a
caller-owned `OpusStream::Packet`. Send exactly the returned byte count.
Zero indicates failure. Decode ordered packets into a separate frame,
or call `conceal_loss` for one missing 20 ms packet. Retry only the
unwritten suffix when delivering PCM to the speaker. Never encode,
decode or perform network I/O on the hardware callback thread.

The application supplies the peer, signaling, transport, packet ordering
and playout timing. Telemoji has local demo conversations only. Its call
preview neither opens the microphone nor contacts a peer.

## Background music

On Android include the shared mobile Java sources. Add these declarations
to the manifest of the app that needs background playback.

```xml
<manifest xmlns:android="http://schemas.android.com/apk/res/android">
    <uses-permission android:name="android.permission.FOREGROUND_SERVICE"/>
    <uses-permission android:name="android.permission.FOREGROUND_SERVICE_MEDIA_PLAYBACK"/>
    <application>
        <service android:name="org.guikits.mobile.MusicService"
            android:foregroundServiceType="mediaPlayback" android:exported="false"/>
    </application>
</manifest>
```

From a visible Activity on a play action call
`MusicService.play(this, uri, title)` with a readable media URI. For a
network source declare Internet access. The [service](../android/java/org/guikits/mobile/MusicService.java)
owns MediaPlayer, media controls and audio focus. Use the notification
for pause, resume and stop or call
`stopService(new Intent(this, MusicService.class))`. Preparation times out
after 30 seconds and a pause expires after one minute. The service ends on
completion, failure or a noisy route. See the [Android playback service
requirements](https://developer.android.com/develop/background-work/services/fgs/service-types#media).

On iOS depend on `guikits_ios_music`, enable the audio background mode
(`UIBackgroundModes` containing `audio`) for the music app, and retain
[GUIKitsMusicPlayer](../ios/music_player.h) on the main thread. Use
`play:` with an NSURL, `pause`, `resume` and `stop`. The play result signals
session activation and startup, not completion of asynchronous media loading.
See [Apple's playback configuration](https://developer.apple.com/documentation/avfoundation/configuring-your-app-for-media-playback).

Neither music adapter enables background recording. The Telemoji shipping
manifests leave background playback disabled. For the Android test fixture
see [the instrumentation flags](../../../examples/telemoji/README.md).
