#pragma once

#import <UIKit/UIKit.h>

namespace gUIkits::mobile {
inline void copy_text(NSString *text) {
  if (text) UIPasteboard.generalPasteboard.string = text;
}

inline void long_press_feedback() {
  UIImpactFeedbackGenerator *feedback =
      [[UIImpactFeedbackGenerator alloc] initWithStyle:UIImpactFeedbackStyleLight];
  [feedback impactOccurred];
}

inline void selection_feedback() {
  UISelectionFeedbackGenerator *feedback = [[UISelectionFeedbackGenerator alloc] init];
  [feedback selectionChanged];
}

// Call and finish on the main thread. Expiration and completion can race.
inline dispatch_block_t begin_background_task(NSString *name) {
  __block UIBackgroundTaskIdentifier token = UIBackgroundTaskInvalid;
  dispatch_block_t finish = ^{
    if (token == UIBackgroundTaskInvalid) return;
    UIBackgroundTaskIdentifier current = token;
    token = UIBackgroundTaskInvalid;
    [UIApplication.sharedApplication endBackgroundTask:current];
  };
  token = [UIApplication.sharedApplication beginBackgroundTaskWithName:name expirationHandler:finish];
  return finish;
}
} // namespace gUIkits::mobile
