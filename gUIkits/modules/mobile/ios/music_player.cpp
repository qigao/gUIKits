#import "music_player.h"
#import <AVFoundation/AVFoundation.h>

@implementation GUIKitsMusicPlayer {
  AVPlayer *_player;
  BOOL _activated;
  NSMutableArray *_listeners;
}

- (BOOL)play:(NSURL *)url {
  [self stop];
  if (!url) return NO;
  AVPlayerItem *item = [AVPlayerItem playerItemWithURL:url];
  _player = [AVPlayer playerWithPlayerItem:item];
  if (!_player) return NO;
  _listeners = [NSMutableArray array];
  __weak GUIKitsMusicPlayer *owner = self;
  NSNotificationCenter *center = NSNotificationCenter.defaultCenter;
  for (NSString *name in @[AVPlayerItemDidPlayToEndTimeNotification,
                            AVPlayerItemFailedToPlayToEndTimeNotification,
                            AVAudioSessionInterruptionNotification,
                            AVAudioSessionRouteChangeNotification]) {
    BOOL deviceEvent = [name isEqual:AVAudioSessionInterruptionNotification] ||
                       [name isEqual:AVAudioSessionRouteChangeNotification];
    id listener = [center addObserverForName:name object:(deviceEvent ? nil : item)
        queue:NSOperationQueue.mainQueue usingBlock:^(NSNotification *event) {
          GUIKitsMusicPlayer *strong = owner;
          if (!strong || strong->_player.currentItem != item) return;
          if ([name isEqual:AVAudioSessionRouteChangeNotification]) {
            if ([event.userInfo[AVAudioSessionRouteChangeReasonKey] unsignedIntegerValue] ==
                AVAudioSessionRouteChangeReasonOldDeviceUnavailable) [strong pause];
          } else if ([name isEqual:AVAudioSessionInterruptionNotification]) {
            if ([event.userInfo[AVAudioSessionInterruptionTypeKey] unsignedIntegerValue] ==
                AVAudioSessionInterruptionTypeBegan) [strong pause];
          } else [strong stop];
        }];
    [_listeners addObject:listener];
  }
  if ([self resume]) return YES;
  [self stop];
  return NO;
}

- (BOOL)resume {
  if (!_player || _player.currentItem.status == AVPlayerItemStatusFailed) return NO;
  AVAudioSession *session = AVAudioSession.sharedInstance;
  if (![session setCategory:AVAudioSessionCategoryPlayback mode:AVAudioSessionModeDefault
      options:0 error:nil] || ![session setActive:YES error:nil]) return NO;
  _activated = YES;
  [_player play];
  return YES;
}

- (void)pause {
  [_player pause];
  if (_activated) {
    [AVAudioSession.sharedInstance setActive:NO
        withOptions:AVAudioSessionSetActiveOptionNotifyOthersOnDeactivation error:nil];
    _activated = NO;
  }
}

- (void)stop {
  for (id listener in _listeners) [NSNotificationCenter.defaultCenter removeObserver:listener];
  _listeners = nil;
  [self pause];
  _player = nil;
}

- (void)dealloc { [self stop]; }
@end
