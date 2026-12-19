#pragma once

#import <AVFoundation/AVFoundation.h>
#include <cstdint>

// One foreground call. Create a fresh instance for each call. Open, route
// and stop on main. A transport worker reads/writes mono 48 kHz S16 PCM.
@interface GUIKitsCallAudio : NSObject
- (BOOL)start;
- (NSArray<AVAudioSessionPortDescription *> *)routes;
- (BOOL)selectInput:(NSString *)uid;
- (NSUInteger)read:(int16_t *)pcm count:(NSUInteger)count;
- (NSUInteger)write:(const int16_t *)pcm count:(NSUInteger)count;
- (BOOL)active;
- (void)stop;
@end
