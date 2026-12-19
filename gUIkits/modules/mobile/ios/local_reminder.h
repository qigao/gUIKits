#pragma once

#import <UserNotifications/UserNotifications.h>

namespace gUIkits::mobile {
enum class ReminderResult { Scheduled, Disabled, Failed };

inline void schedule_reminder(NSString *key, NSString *title, NSString *body,
                              NSTimeInterval delay, void (^completion)(ReminderResult)) {
  UNUserNotificationCenter *center = UNUserNotificationCenter.currentNotificationCenter;
  void (^finish)(ReminderResult) = ^(ReminderResult result) {
    dispatch_async(dispatch_get_main_queue(), ^{ completion(result); });
  };
  if (!(delay > 0) || !key.length) return finish(ReminderResult::Failed);
  [center requestAuthorizationWithOptions:UNAuthorizationOptionAlert completionHandler:^(BOOL granted, NSError *error) {
    if (error || !granted) return finish(ReminderResult::Disabled);
    UNMutableNotificationContent *content = [[UNMutableNotificationContent alloc] init];
    content.title = title;
    content.body = body;
    auto *trigger = [UNTimeIntervalNotificationTrigger triggerWithTimeInterval:delay repeats:NO];
    auto *request = [UNNotificationRequest requestWithIdentifier:key content:content trigger:trigger];
    [center addNotificationRequest:request withCompletionHandler:^(NSError *failure) {
      finish(failure ? ReminderResult::Failed : ReminderResult::Scheduled);
    }];
  }];
}
} // namespace gUIkits::mobile
