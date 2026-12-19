#import "voice_access.h"
#import <AVFoundation/AVFoundation.h>

@implementation GUIKitsVoiceAccess {
  void (^_decision)(int, BOOL);
  int _token;
  BOOL _active, _acquired;
  id _interrupt, _route;
}

- (instancetype)initWithDecision:(void (^)(int, BOOL))decision {
  if ((self = [super init])) {
    _decision = [decision copy];
    __weak GUIKitsVoiceAccess *owner = self;
    NSNotificationCenter *center = NSNotificationCenter.defaultCenter;
    _interrupt = [center addObserverForName:AVAudioSessionInterruptionNotification object:nil
        queue:NSOperationQueue.mainQueue usingBlock:^(NSNotification *event) {
          if ([event.userInfo[AVAudioSessionInterruptionTypeKey] unsignedIntegerValue] ==
              AVAudioSessionInterruptionTypeBegan) [owner stop];
        }];
    _route = [center addObserverForName:AVAudioSessionRouteChangeNotification object:nil
        queue:NSOperationQueue.mainQueue usingBlock:^(NSNotification *event) {
          if ([event.userInfo[AVAudioSessionRouteChangeReasonKey] unsignedIntegerValue] ==
              AVAudioSessionRouteChangeReasonOldDeviceUnavailable) [owner stop];
        }];
  }
  return self;
}

- (void)releaseFocus {
  if (_acquired) {
    [AVAudioSession.sharedInstance setActive:NO
        withOptions:AVAudioSessionSetActiveOptionNotifyOthersOnDeactivation error:nil];
    _acquired = NO;
  }
}

- (void)dealloc {
  if (_interrupt) [NSNotificationCenter.defaultCenter removeObserver:_interrupt];
  if (_route) [NSNotificationCenter.defaultCenter removeObserver:_route];
  [self releaseFocus];
}

- (void)stop {
  int old = _token;
  _token = 0;
  if (old) _decision(old, NO);
  [self releaseFocus];
}

- (void)acquire {
  if (!_token || !_active || _acquired) return;
  AVAudioSession *session = AVAudioSession.sharedInstance;
  if (_token > 0) {
    if (session.recordPermission == AVAudioSessionRecordPermissionDenied) {
      [self stop];
      return;
    }
    if (session.recordPermission == AVAudioSessionRecordPermissionUndetermined) {
      const int requested = _token;
      [session requestRecordPermission:^(BOOL granted) {
        dispatch_async(dispatch_get_main_queue(), ^{
          if (requested != self->_token) return;
          if (granted) [self acquire];
          else [self stop];
        });
      }];
      return;
    }
  } else if (![session setCategory:AVAudioSessionCategoryPlayback error:nil] ||
             ![session setActive:YES error:nil]) {
    [self stop];
    return;
  }
  // TurboMedia sets the PlayAndRecord category and preferred input format.
  _acquired = YES;
  _decision(_token, YES);
}

- (void)setActive:(BOOL)active {
  _active = active;
  if (active) [self acquire];
  else if (_acquired) [self stop];
}

- (void)update:(int)token {
  if (_token == token) return;
  [self releaseFocus];
  _token = token;
  [self acquire];
}
@end
