#import "ios_attachments.h"
#import "photo_controller.h"
#import <AVFoundation/AVFoundation.h>
#import <ImageIO/ImageIO.h>
#import <PhotosUI/PhotosUI.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>

using gUIkits::mobile::AttachmentRequest;

namespace {
constexpr NSUInteger limit = 32 * 1024 * 1024;
NSString *const tooLarge = @"Choose a file up to 32 MB";
NSString *const unavailable = @"Unable to import file";

NSURL *attachment_root() {
  NSURL *cache = [NSFileManager.defaultManager URLsForDirectory:NSCachesDirectory
                                                     inDomains:NSUserDomainMask].firstObject;
  return [cache URLByAppendingPathComponent:@"guikits-attachments" isDirectory:YES];
}

BOOL make_thumbnail(NSURL *source, NSURL *target) {
  CGImageSourceRef decoder = CGImageSourceCreateWithURL((__bridge CFURLRef)source, nullptr);
  if (!decoder) return NO;
  NSDictionary *options = @{
    (__bridge NSString *)kCGImageSourceCreateThumbnailFromImageAlways: @YES,
    (__bridge NSString *)kCGImageSourceCreateThumbnailWithTransform: @YES,
    (__bridge NSString *)kCGImageSourceThumbnailMaxPixelSize: @384
  };
  CGImageRef frame = CGImageSourceCreateThumbnailAtIndex(decoder, 0, (__bridge CFDictionaryRef)options);
  CFRelease(decoder);
  if (!frame) return NO;
  UIImage *image = [UIImage imageWithCGImage:frame];
  CGImageRelease(frame);
  UIGraphicsImageRendererFormat *format = [UIGraphicsImageRendererFormat preferredFormat];
  format.scale = 1;
  UIGraphicsImageRenderer *renderer =
      [[UIGraphicsImageRenderer alloc] initWithSize:CGSizeMake(160, 160) format:format];
  NSData *png = [renderer PNGDataWithActions:^(UIGraphicsImageRendererContext *context) {
    const auto size = image.size;
    const CGFloat scale = 160 / MIN(size.width, size.height);
    [image drawInRect:CGRectMake(80 - size.width * scale / 2, 80 - size.height * scale / 2,
                                  size.width * scale, size.height * scale)];
  }];
  return [png writeToURL:target atomically:YES];
}
} // namespace

@interface GUIKitsAttachments () <PHPickerViewControllerDelegate, UIDocumentPickerDelegate,
    UIImagePickerControllerDelegate, UINavigationControllerDelegate, UIAdaptivePresentationControllerDelegate>
- (void)store:(NSURL *)url jpeg:(NSData *)jpeg photo:(BOOL)photo token:(int)token
         done:(GUIKitsPhotoStored)done;
@end

@implementation GUIKitsAttachments {
  __weak UIViewController *_host;
  GUIKitsAttachmentCompletion _completion;
  NSMutableDictionary<NSNumber *, NSURL *> *_files;
  AttachmentRequest _pending;
  __weak UIWindowScene *_permissionScene;
  int _permissionRequest;
  BOOL _permissionGranted;
}

- (instancetype)initWithHost:(UIViewController *)host completion:(GUIKitsAttachmentCompletion)completion {
  if ((self = [super init])) {
    _host = host;
    _completion = [completion copy];
    _files = [NSMutableDictionary dictionary];
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_UTILITY, 0), ^{
      NSFileManager *manager = NSFileManager.defaultManager;
      for (NSURL *folder in [manager contentsOfDirectoryAtURL:attachment_root()
                                  includingPropertiesForKeys:@[NSURLContentModificationDateKey]
                                                     options:0 error:nil]) {
        NSDate *date = nil;
        [folder getResourceValue:&date forKey:NSURLContentModificationDateKey error:nil];
        if (date && date.timeIntervalSinceNow < -86400) [manager removeItemAtURL:folder error:nil];
      }
    });
  }
  return self;
}

- (void)finish:(NSString *)error {
  if (!_pending.id) return;
  gUIkits::mobile::AttachmentResult result;
  result.id = _pending.id;
  result.error = error.UTF8String ?: "";
  _pending = {};
  _completion(result);
}

- (void)presentPicker:(UIViewController *)picker {
  if (!_host.view.window || _host.presentedViewController) {
    [self finish:@"Picker unavailable"];
    return;
  }
  [_host presentViewController:picker animated:YES completion:nil];
  picker.presentationController.delegate = self;
}

- (void)endPermissionWait {
  [NSNotificationCenter.defaultCenter removeObserver:self name:UISceneDidActivateNotification object:nil];
  [NSNotificationCenter.defaultCenter removeObserver:self name:UISceneDidEnterBackgroundNotification object:nil];
  [NSNotificationCenter.defaultCenter removeObserver:self name:UISceneDidDisconnectNotification object:nil];
  _permissionScene = nil;
  _permissionRequest = 0;
  _permissionGranted = NO;
}

- (void)cancelPermission:(NSNotification *)notification {
  if (!_permissionRequest) return;
  [self endPermissionWait];
  [self finish:nil];
}

- (void)camera {
  if ([NSBundle.mainBundle.infoDictionary[@"GUIKitsEmbeddedCamera"] boolValue]) {
    const int token = _pending.id;
    __weak GUIKitsAttachments *owner = self;
    GUIKitsPhotoController *screen = [[GUIKitsPhotoController alloc]
        initWithImport:^(NSData *jpeg, GUIKitsPhotoStored done) {
          GUIKitsAttachments *host = owner;
          if (!host || host->_pending.id != token) { done(unavailable); return; }
          dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
            [host store:nil jpeg:jpeg photo:YES token:token done:done];
          });
        } cancel:^{
          GUIKitsAttachments *host = owner;
          if (host && host->_pending.id == token) [host finish:nil];
        }];
    [self presentPicker:screen];
    return;
  }
  UIImagePickerController *camera = [[UIImagePickerController alloc] init];
  camera.sourceType = UIImagePickerControllerSourceTypeCamera;
  camera.delegate = self;
  [self presentPicker:camera];
}

// A system permission prompt can complete while the scene is inactive.
// Wait for that same scene to return, but never revive a backgrounded request.
- (void)presentAuthorizedCamera:(NSNotification *)notification {
  if (!_permissionGranted || _permissionRequest != _pending.id) return;
  UIWindowScene *scene = _host.view.window.windowScene;
  if (scene != _permissionScene) { [self cancelPermission:nil]; return; }
  if (scene && scene.activationState == UISceneActivationStateForegroundInactive) return;
  [self endPermissionWait];
  if (scene && scene.activationState == UISceneActivationStateForegroundActive) [self camera];
  else [self finish:nil];
}

- (void)start:(AttachmentRequest)request {
  if (_pending.id) {
    gUIkits::mobile::AttachmentResult result{request.id, {}, {}, "Import already in progress"};
    _completion(result);
    return;
  }
  _pending = request;
  switch (request.kind) {
  case AttachmentRequest::Photo: {
    PHPickerConfiguration *config = [[PHPickerConfiguration alloc] init];
    config.filter = PHPickerFilter.imagesFilter;
    config.selectionLimit = 1;
    PHPickerViewController *picker = [[PHPickerViewController alloc] initWithConfiguration:config];
    picker.delegate = self;
    [self presentPicker:picker];
    break;
  }
  case AttachmentRequest::Camera: {
    if (![UIImagePickerController isSourceTypeAvailable:UIImagePickerControllerSourceTypeCamera]) {
      [self finish:@"Camera unavailable"];
      break;
    }
    UIWindowScene *scene = _host.view.window.windowScene;
    if (!scene || scene.activationState != UISceneActivationStateForegroundActive) {
      [self finish:nil];
      break;
    }
    _permissionScene = scene;
    _permissionRequest = request.id;
    NSNotificationCenter *notifications = NSNotificationCenter.defaultCenter;
    [notifications addObserver:self selector:@selector(presentAuthorizedCamera:)
                          name:UISceneDidActivateNotification object:scene];
    [notifications addObserver:self selector:@selector(cancelPermission:)
                          name:UISceneDidEnterBackgroundNotification object:scene];
    [notifications addObserver:self selector:@selector(cancelPermission:)
                          name:UISceneDidDisconnectNotification object:scene];
    const int token = request.id;
    [AVCaptureDevice requestAccessForMediaType:AVMediaTypeVideo completionHandler:^(BOOL granted) {
      dispatch_async(dispatch_get_main_queue(), ^{
        if (self->_permissionRequest != token || self->_pending.id != token) return;
        if (!granted) {
          [self endPermissionWait];
          [self finish:@"Camera access denied"];
          return;
        }
        self->_permissionGranted = YES;
        [self presentAuthorizedCamera:nil];
      });
    }];
    break;
  }
  case AttachmentRequest::Document: {
    UIDocumentPickerViewController *picker =
        [[UIDocumentPickerViewController alloc] initForOpeningContentTypes:@[UTTypeData] asCopy:NO];
    picker.delegate = self;
    [self presentPicker:picker];
    break;
  }
  case AttachmentRequest::Share: {
    NSURL *url = _files[@(request.file_id)];
    if (![url checkResourceIsReachableAndReturnError:nil]) {
      [self finish:@"File unavailable"];
      break;
    }
    UIActivityViewController *share = [[UIActivityViewController alloc]
        initWithActivityItems:@[url] applicationActivities:nil];
    share.popoverPresentationController.sourceView = _host.view;
    share.popoverPresentationController.sourceRect =
        CGRectMake(CGRectGetMidX(_host.view.bounds), CGRectGetMaxY(_host.view.bounds) - 60, 1, 1);
    [self presentPicker:share];
    [self finish:nil];
    break;
  }
  default: [self finish:nil]; break;
  }
}

- (void)presentationControllerDidDismiss:(UIPresentationController *)controller { [self finish:nil]; }
- (void)documentPickerWasCancelled:(UIDocumentPickerViewController *)controller { [self finish:nil]; }

- (void)imagePickerControllerDidCancel:(UIImagePickerController *)picker {
  [picker dismissViewControllerAnimated:YES completion:nil];
  [self finish:nil];
}

// Always consume a provider's temporary URL inside its callback. Only the
// private copy and the small, orientation-corrected thumbnail outlive it.
- (void)store:(NSURL *)url jpeg:(NSData *)jpeg photo:(BOOL)photo token:(int)token
         done:(GUIKitsPhotoStored)done {
  NSFileManager *manager = NSFileManager.defaultManager;
  NSURL *dir = [attachment_root() URLByAppendingPathComponent:NSUUID.UUID.UUIDString isDirectory:YES];
  NSString *name = jpeg ? @"Camera.jpg" : url.lastPathComponent;
  if (!name.length || [name hasPrefix:@"."]) name = photo ? @"Photo" : @"Document";
  NSURL *file = [dir URLByAppendingPathComponent:name isDirectory:NO];
  NSURL *preview = [dir URLByAppendingPathComponent:@".thumb.png"];
  NSString *error = nil;
  NSUInteger bytes = 0;
  if (![manager createDirectoryAtURL:dir withIntermediateDirectories:YES attributes:nil error:nil]) {
    error = unavailable;
  } else if (jpeg) {
    bytes = jpeg.length;
    if (bytes > limit) error = tooLarge;
    else if (![jpeg writeToURL:file atomically:YES]) error = unavailable;
  } else if (url.isFileURL) {
    NSInputStream *input = [NSInputStream inputStreamWithURL:url];
    NSOutputStream *output = [NSOutputStream outputStreamWithURL:file append:NO];
    [input open];
    [output open];
    uint8_t buffer[32768];
    while (!error) {
      NSInteger count = [input read:buffer maxLength:sizeof(buffer)];
      if (count < 0) error = unavailable;
      if (count <= 0) break;
      bytes += count;
      if (bytes > limit) { error = tooLarge; break; }
      for (NSInteger offset = 0; offset < count;) {
        NSInteger written = [output write:buffer + offset maxLength:count - offset];
        if (written <= 0) { error = unavailable; break; }
        offset += written;
      }
    }
    [input close];
    [output close];
    if (!error && ![file checkResourceIsReachableAndReturnError:nil]) error = unavailable;
  } else error = unavailable;
  if (!error && photo && !make_thumbnail(file, preview)) error = unavailable;
  dispatch_async(dispatch_get_main_queue(), ^{
    if (self->_pending.id == token) {
      if (error) {
        if (done) done(error);
        else [self finish:error];
      } else {
        gUIkits::mobile::AttachmentResult result{token, name.UTF8String,
            photo ? preview.fileSystemRepresentation : "", {}, static_cast<int>(bytes),
            file.fileSystemRepresentation};
        self->_pending = {};
        if (done) done(nil);
        if (self->_completion(result)) {
          self->_files[@(token)] = file;
          return;
        }
      }
    }
    [manager removeItemAtURL:dir error:nil];
  });
}

- (void)picker:(PHPickerViewController *)picker didFinishPicking:(NSArray<PHPickerResult *> *)results {
  [picker dismissViewControllerAnimated:YES completion:nil];
  if (!results.count) { [self finish:nil]; return; }
  const int token = _pending.id;
  [results.firstObject.itemProvider loadFileRepresentationForTypeIdentifier:UTTypeImage.identifier
      completionHandler:^(NSURL *url, NSError *error) {
        [self store:url jpeg:nil photo:YES token:token done:nil];
      }];
}

- (void)documentPicker:(UIDocumentPickerViewController *)picker didPickDocumentsAtURLs:(NSArray<NSURL *> *)urls {
  NSURL *source = urls.firstObject;
  if (!source) { [self finish:nil]; return; }
  const int token = _pending.id;
  dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
    BOOL access = [source startAccessingSecurityScopedResource];
    NSFileCoordinator *reader = [[NSFileCoordinator alloc] initWithFilePresenter:nil];
    NSError *error = nil;
    [reader coordinateReadingItemAtURL:source options:0 error:&error byAccessor:^(NSURL *url) {
      [self store:url jpeg:nil photo:NO token:token done:nil];
    }];
    if (access) [source stopAccessingSecurityScopedResource];
    if (error) dispatch_async(dispatch_get_main_queue(), ^{
      if (self->_pending.id == token) [self finish:unavailable];
    });
  });
}

- (void)imagePickerController:(UIImagePickerController *)picker
    didFinishPickingMediaWithInfo:(NSDictionary<UIImagePickerControllerInfoKey, id> *)info {
  UIImage *image = info[UIImagePickerControllerOriginalImage];
  [picker dismissViewControllerAnimated:YES completion:nil];
  const int token = _pending.id;
  dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
    [self store:nil jpeg:UIImageJPEGRepresentation(image, .92) photo:YES token:token done:nil];
  });
}
@end
