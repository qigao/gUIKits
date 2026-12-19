#pragma once
#import <Foundation/Foundation.h>

// Main-thread owner. The host declares UIBackgroundModes/audio for background use.
@interface GUIKitsMusicPlayer : NSObject
- (BOOL)play:(NSURL *)url;
- (void)pause;
- (BOOL)resume;
- (void)stop;
@end
