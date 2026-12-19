#pragma once

#import <UIKit/UIKit.h>

// The host obtains camera permission before presenting. The importer
// completes on main with nil on success, or a retryable error message.
typedef void (^GUIKitsPhotoStored)(NSString *error);
typedef void (^GUIKitsPhotoImport)(NSData *jpeg, GUIKitsPhotoStored done);

@interface GUIKitsPhotoController : UIViewController
- (instancetype)initWithImport:(GUIKitsPhotoImport)store cancel:(dispatch_block_t)cancel;
@end
