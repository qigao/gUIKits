#pragma once
#import <Foundation/Foundation.h>

@interface GUIKitsVoiceAccess : NSObject
- (instancetype)initWithDecision:(void (^)(int, BOOL))decision;
- (void)update:(int)token;
- (void)setActive:(BOOL)active;
- (void)stop;
@end
