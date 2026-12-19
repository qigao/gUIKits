#import "call_audio.h"
#import <AudioToolbox/AudioToolbox.h>
#import <UIKit/UIKit.h>

#include <gUIkits/mobile/audio_queue.h>

namespace {
struct Duplex {
  AudioUnit unit = nullptr;
  std::atomic<bool> active{false};
  gUIkits::mobile::AudioQueue<4096> input, output;
  std::array<int16_t, 4096> scratch{};
};

OSStatus capture(void *ref, AudioUnitRenderActionFlags *flags, const AudioTimeStamp *time,
                 UInt32 bus, UInt32 frames, AudioBufferList *) {
  auto &io = *static_cast<Duplex *>(ref);
  if (!io.active.load()) return noErr;
  if (frames > io.scratch.size()) return kAudioUnitErr_TooManyFramesToProcess;
  AudioBufferList buffers{};
  buffers.mNumberBuffers = 1;
  buffers.mBuffers[0] = {1, UInt32(frames * sizeof(int16_t)), io.scratch.data()};
  OSStatus status = AudioUnitRender(io.unit, flags, time, bus, frames, &buffers);
  if (!status) io.input.write(io.scratch.data(), frames);
  return status;
}

OSStatus render(void *ref, AudioUnitRenderActionFlags *, const AudioTimeStamp *,
                UInt32, UInt32 frames, AudioBufferList *buffers) {
  auto &io = *static_cast<Duplex *>(ref);
  if (!buffers || buffers->mNumberBuffers != 1 || !buffers->mBuffers[0].mData ||
      buffers->mBuffers[0].mDataByteSize < frames * sizeof(int16_t)) return kAudio_ParamError;
  auto *out = static_cast<int16_t *>(buffers->mBuffers[0].mData);
  size_t got = io.active.load() ? io.output.read(out, frames) : 0;
  std::fill(out + got, out + frames, 0);
  return noErr;
}

bool configure(Duplex &io) {
  AudioComponentDescription desc{kAudioUnitType_Output, kAudioUnitSubType_VoiceProcessingIO,
                                 kAudioUnitManufacturer_Apple, 0, 0};
  AudioComponent component = AudioComponentFindNext(nullptr, &desc);
  if (!component || AudioComponentInstanceNew(component, &io.unit)) return false;
  const AudioStreamBasicDescription pcm{48000, kAudioFormatLinearPCM,
      kAudioFormatFlagIsSignedInteger | kAudioFormatFlagIsPacked, 2, 1, 2, 1, 16, 0};
  const UInt32 on = 1, bypass = 0;
  AURenderCallbackStruct in{capture, &io}, out{render, &io};
  auto set = [&](AudioUnitPropertyID prop, AudioUnitScope scope, UInt32 bus, const auto &value) {
    return AudioUnitSetProperty(io.unit, prop, scope, bus, &value, sizeof(value)) == noErr;
  };
  return set(kAudioOutputUnitProperty_EnableIO, kAudioUnitScope_Input, 1, on) &&
         set(kAudioUnitProperty_StreamFormat, kAudioUnitScope_Output, 1, pcm) &&
         set(kAudioUnitProperty_StreamFormat, kAudioUnitScope_Input, 0, pcm) &&
         set(kAUVoiceIOProperty_BypassVoiceProcessing, kAudioUnitScope_Global, 0, bypass) &&
         set(kAudioOutputUnitProperty_SetInputCallback, kAudioUnitScope_Global, 1, in) &&
         set(kAudioUnitProperty_SetRenderCallback, kAudioUnitScope_Input, 0, out) &&
         AudioUnitInitialize(io.unit) == noErr;
}
} // namespace

@implementation GUIKitsCallAudio {
  Duplex _io;
  BOOL _used, _session;
}

- (BOOL)start {
  AVAudioSession *session = AVAudioSession.sharedInstance;
  if (_used || UIApplication.sharedApplication.applicationState != UIApplicationStateActive ||
      session.recordPermission != AVAudioSessionRecordPermissionGranted) return NO;
  _used = YES;
  if (![session setCategory:AVAudioSessionCategoryPlayAndRecord mode:AVAudioSessionModeVoiceChat
                options:AVAudioSessionCategoryOptionAllowBluetooth error:nil] ||
      ![session setActive:YES error:nil]) return NO;
  _session = YES;
  NSNotificationCenter *center = NSNotificationCenter.defaultCenter;
  [center addObserver:self selector:@selector(interrupt:) name:AVAudioSessionInterruptionNotification object:nil];
  [center addObserver:self selector:@selector(interrupt:) name:AVAudioSessionRouteChangeNotification object:nil];
  [center addObserver:self selector:@selector(interrupt:) name:UIApplicationWillResignActiveNotification object:nil];
  if (!configure(_io) || AudioOutputUnitStart(_io.unit)) {
    [self stop];
    return NO;
  }
  _io.active = true;
  return YES;
}

- (void)interrupt:(NSNotification *)event {
  if ([event.name isEqual:AVAudioSessionRouteChangeNotification] &&
      [event.userInfo[AVAudioSessionRouteChangeReasonKey] unsignedIntegerValue] !=
          AVAudioSessionRouteChangeReasonOldDeviceUnavailable) return;
  if (NSThread.isMainThread) [self stop];
  else dispatch_async(dispatch_get_main_queue(), ^{ [self stop]; });
}

- (BOOL)active { return _io.active.load(); }
- (NSArray<AVAudioSessionPortDescription *> *)routes {
  if (![self active]) return @[];
  return AVAudioSession.sharedInstance.availableInputs ?: @[];
}

- (BOOL)selectInput:(NSString *)uid {
  for (AVAudioSessionPortDescription *port in [self routes])
    if ([port.UID isEqualToString:uid])
      return [AVAudioSession.sharedInstance setPreferredInput:port error:nil];
  return NO;
}

- (NSUInteger)read:(int16_t *)pcm count:(NSUInteger)count {
  return _io.active.load() ? _io.input.read(pcm, count) : 0;
}

- (NSUInteger)write:(const int16_t *)pcm count:(NSUInteger)count {
  return _io.active.load() ? _io.output.write(pcm, count) : 0;
}

- (void)stop {
  _io.active = false;
  [NSNotificationCenter.defaultCenter removeObserver:self];
  if (_io.unit) {
    AudioOutputUnitStop(_io.unit);
    AudioUnitUninitialize(_io.unit);
    AudioComponentInstanceDispose(_io.unit);
    _io.unit = nullptr;
  }
  if (_session) {
    [AVAudioSession.sharedInstance setActive:NO
        withOptions:AVAudioSessionSetActiveOptionNotifyOthersOnDeactivation error:nil];
    _session = NO;
  }
}

- (void)dealloc { [self stop]; }
@end
