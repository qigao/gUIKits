#pragma once

#import <UIKit/UIKit.h>
#include <gUIkits/mobile/attachments.h>

typedef BOOL (^GUIKitsAttachmentCompletion)(const gUIkits::mobile::AttachmentResult &result);

@interface GUIKitsAttachments : NSObject
- (instancetype)initWithHost:(UIViewController *)host completion:(GUIKitsAttachmentCompletion)completion;
- (void)start:(gUIkits::mobile::AttachmentRequest)request;
@end
