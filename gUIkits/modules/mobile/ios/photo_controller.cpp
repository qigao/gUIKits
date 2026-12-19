#import "photo_controller.h"
#import "camera_outputs.h"
#import <ImageIO/ImageIO.h>
#include <gUIkits/mobile/photo_layout.h>
#include <atomic>

using Screen = gUIkits::mobile::PhotoScreen;
using Layout = gUIkits::mobile::PhotoLayout;

namespace {
UIColor *color(std::uint32_t argb) {
  return [UIColor colorWithRed:((argb >> 16) & 255) / 255.0
                         green:((argb >> 8) & 255) / 255.0
                          blue:(argb & 255) / 255.0 alpha:(argb >> 24) / 255.0];
}

UIFont *font(int size, UIFontWeight weight) {
  return [UIFontMetrics.defaultMetrics scaledFontForFont:[UIFont systemFontOfSize:size weight:weight]
                                     maximumPointSize:size * 1.6];
}

dispatch_queue_t camera_queue() {
  static dispatch_queue_t queue = dispatch_queue_create("org.guikits.photo", DISPATCH_QUEUE_SERIAL);
  return queue;
}

AVCaptureVideoOrientation orientation(UIInterfaceOrientation value) {
  switch (value) {
  case UIInterfaceOrientationLandscapeLeft: return AVCaptureVideoOrientationLandscapeLeft;
  case UIInterfaceOrientationLandscapeRight: return AVCaptureVideoOrientationLandscapeRight;
  case UIInterfaceOrientationPortraitUpsideDown: return AVCaptureVideoOrientationPortraitUpsideDown;
  default: return AVCaptureVideoOrientationPortrait;
  }
}

UIImage *review_image(NSData *data) {
  if (!data.length) return nil;
  CGImageSourceRef source = CGImageSourceCreateWithData((__bridge CFDataRef)data, nullptr);
  if (!source) return nil;
  NSDictionary *options = @{
    (__bridge NSString *)kCGImageSourceCreateThumbnailFromImageAlways: @YES,
    (__bridge NSString *)kCGImageSourceCreateThumbnailWithTransform: @YES,
    (__bridge NSString *)kCGImageSourceThumbnailMaxPixelSize: @1920
  };
  CGImageRef pixels = CGImageSourceCreateThumbnailAtIndex(source, 0, (__bridge CFDictionaryRef)options);
  CFRelease(source);
  if (!pixels) return nil;
  UIImage *image = [UIImage imageWithCGImage:pixels];
  CGImageRelease(pixels);
  return image;
}

struct OwnedPhoto {
  NSData *bytes = nil;
};

void copy_jpeg(const gUIkits::mobile::CameraOutput &frame, void *user) {
  if (frame.first.bytes <= 32 * 1024 * 1024)
    static_cast<OwnedPhoto *>(user)->bytes =
        [NSData dataWithBytes:frame.first.data length:frame.first.bytes];
}
} // namespace

// One owner per preview and at most one shutter per owner. A replacement
// starts behind stopRunning on the same queue. No UI waits on the device.
@interface GUIKitsPhotoSession : NSObject <AVCapturePhotoCaptureDelegate>
@property(nonatomic, readonly) AVCaptureVideoPreviewLayer *layer;
@property(nonatomic, copy) void (^result)(NSData *, UIImage *, NSString *);
- (void)start;
- (void)shoot:(AVCaptureVideoOrientation)direction;
- (void)stop;
@end

@implementation GUIKitsPhotoSession {
  AVCaptureSession *_session;
  AVCapturePhotoOutput *_output;
  std::atomic<bool> _retired;
  NSData *_bytes; // camera_queue only
}

- (instancetype)init {
  if ((self = [super init])) {
    _retired.store(false);
    _session = [[AVCaptureSession alloc] init];
    _layer = [AVCaptureVideoPreviewLayer layerWithSession:_session];
    _layer.videoGravity = AVLayerVideoGravityResizeAspect;
    for (NSString *name in @[AVCaptureSessionRuntimeErrorNotification,
                             AVCaptureSessionWasInterruptedNotification]) {
      [NSNotificationCenter.defaultCenter addObserver:self selector:@selector(interrupted:)
                                                name:name object:_session];
    }
  }
  return self;
}

- (void)publish:(NSData *)data image:(UIImage *)image error:(NSString *)error {
  dispatch_async(dispatch_get_main_queue(), ^{
    if (!self->_retired.load() && self.result) self.result(data, image, error);
  });
}

- (void)interrupted:(NSNotification *)note {
  [self publish:nil image:nil error:@"Camera interrupted. Try again."];
}

- (void)stop {
  if (_retired.exchange(true)) return;
  [NSNotificationCenter.defaultCenter removeObserver:self];
  [_layer removeFromSuperlayer];
  self.result = nil;
  dispatch_async(camera_queue(), ^{
    [self->_session stopRunning];
    self->_bytes = nil;
  });
}

- (BOOL)configure {
  AVCaptureDevice *device = [AVCaptureDevice defaultDeviceWithDeviceType:AVCaptureDeviceTypeBuiltInWideAngleCamera
                                                              mediaType:AVMediaTypeVideo
                                                               position:AVCaptureDevicePositionBack];
  if (!device) return NO;
  AVCaptureDeviceInput *input = [AVCaptureDeviceInput deviceInputWithDevice:device error:nil];
  if (!input || ![_session canAddInput:input]) return NO;
  [_session addInput:input];
  if (![_session canSetSessionPreset:AVCaptureSessionPreset1920x1080]) return NO;
  _session.sessionPreset = AVCaptureSessionPreset1920x1080;
  _output = [[AVCapturePhotoOutput alloc] init];
  if (![_session canAddOutput:_output]) return NO;
  [_session addOutput:_output];
  return [_output.availablePhotoCodecTypes containsObject:AVVideoCodecTypeJPEG];
}

- (void)start {
  dispatch_async(camera_queue(), ^{
    if (self->_retired.load()) return;
    if (![self configure]) {
      [self publish:nil image:nil error:@"Rear JPEG camera unavailable"];
      return;
    }
    if (self->_retired.load()) return;
    [self->_session startRunning];
    if (!self->_session.isRunning)
      [self publish:nil image:nil error:@"Unable to start camera"];
    else
      [self publish:nil image:nil error:nil];
  });
}

- (void)shoot:(AVCaptureVideoOrientation)direction {
  dispatch_async(camera_queue(), ^{
    if (self->_retired.load() || !self->_session.isRunning) return;
    AVCaptureConnection *video = [self->_output connectionWithMediaType:AVMediaTypeVideo];
    AVCapturePhotoSettings *settings = gUIkits::mobile::ios::jpeg_settings(self->_output);
    if (!settings || !video.isActive || !video.isVideoOrientationSupported) {
      [self publish:nil image:nil error:@"JPEG capture unavailable"];
      return;
    }
    video.videoOrientation = direction;
    [self->_output capturePhotoWithSettings:settings delegate:self];
  });
}

- (void)photoOutput:(AVCapturePhotoOutput *)output didFinishProcessingPhoto:(AVCapturePhoto *)photo
              error:(NSError *)error {
  if (error || _retired.load()) return;
  dispatch_async(camera_queue(), ^{
    if (self->_retired.load()) return;
    OwnedPhoto jpeg;
    if (gUIkits::mobile::ios::deliver_jpeg(photo, copy_jpeg, &jpeg)) self->_bytes = jpeg.bytes;
  });
}

- (void)photoOutput:(AVCapturePhotoOutput *)output
    didFinishCaptureForResolvedSettings:(AVCaptureResolvedPhotoSettings *)settings error:(NSError *)error {
  dispatch_async(camera_queue(), ^{
    if (self->_retired.load()) return;
    NSData *data = error ? nil : self->_bytes;
    self->_bytes = nil;
    [self->_session stopRunning];
    UIImage *image = review_image(data);
    [self publish:data image:image error:image ? nil : @"JPEG capture failed. Try again."];
  });
}
@end

@implementation GUIKitsPhotoController {
  GUIKitsPhotoImport _store;
  dispatch_block_t _cancel;
  GUIKitsPhotoSession *_camera;
  NSData *_jpeg;
  UIImageView *_stage;
  UILabel *_status;
  UILabel *_heading;
  UIButton *_buttons[Screen::slots];
  int _state;
  NSUInteger _generation;
}

- (instancetype)initWithImport:(GUIKitsPhotoImport)store cancel:(dispatch_block_t)cancel {
  if ((self = [super initWithNibName:nil bundle:nil])) {
    _store = [store copy];
    _cancel = [cancel copy];
    self.modalPresentationStyle = UIModalPresentationFullScreen;
  }
  return self;
}

- (BOOL)advance:(int)event {
  const int next = Screen::next(_state, event);
  if (next == Screen::ignored) return NO;
  _state = next;
  if (next == Screen::Closed) return YES;
  _heading.text = [NSString stringWithUTF8String:Layout::style(next, Layout::Title).text];
  for (int slot = 0; slot < Screen::slots; ++slot) {
    UIButton *button = _buttons[slot];
    const auto style = Layout::style(next, slot);
    button.hidden = !style.text;
    button.enabled = style.enabled;
    if (!style.text) continue;
    button.backgroundColor = color(style.background);
    [button setTitleColor:color(style.foreground) forState:UIControlStateNormal];
    [button setTitleColor:color(style.foreground) forState:UIControlStateDisabled];
    [button setTitle:[NSString stringWithUTF8String:style.text] forState:UIControlStateNormal];
    button.titleLabel.font = font(style.size, UIFontWeightSemibold);
  }
  [self.view setNeedsLayout];
  return YES;
}

- (UILabel *)labelForPart:(int)part {
  const auto style = Layout::style(Screen::Idle, part);
  UILabel *label = [[UILabel alloc] init];
  label.textColor = color(style.foreground);
  label.text = [NSString stringWithUTF8String:style.text];
  label.numberOfLines = part == Layout::Status ? 2 : 1;
  label.font = font(style.size, part == Layout::Title ? UIFontWeightBold : UIFontWeightRegular);
  label.adjustsFontForContentSizeCategory = YES;
  label.adjustsFontSizeToFitWidth = YES;
  label.minimumScaleFactor = .7;
  label.textAlignment = NSTextAlignmentCenter;
  [self.view addSubview:label];
  return label;
}

- (void)viewDidLoad {
  [super viewDidLoad];
  self.view.backgroundColor = color(Layout::canvas);
  _heading = [self labelForPart:Layout::Title];
  _heading.accessibilityTraits = UIAccessibilityTraitHeader;
  _stage = [[UIImageView alloc] init];
  _stage.backgroundColor = color(Layout::style(Screen::Idle, Layout::Stage).background);
  _stage.contentMode = UIViewContentModeScaleAspectFit;
  _stage.clipsToBounds = YES;
  [self.view addSubview:_stage];
  _status = [self labelForPart:Layout::Status];
  for (int slot = 0; slot < Screen::slots; ++slot) {
    UIButton *button = [UIButton buttonWithType:UIButtonTypeSystem];
    button.tag = slot;
    button.titleLabel.adjustsFontForContentSizeCategory = YES;
    button.titleLabel.adjustsFontSizeToFitWidth = YES;
    button.titleLabel.minimumScaleFactor = .7;
    [button addTarget:self action:@selector(tap:) forControlEvents:UIControlEventTouchUpInside];
    _buttons[slot] = button;
    [self.view addSubview:button];
  }
  [self advance:Screen::Reset];
  [NSNotificationCenter.defaultCenter addObserver:self selector:@selector(resigning:)
      name:UISceneWillDeactivateNotification object:nil];
}

- (void)viewDidLayoutSubviews {
  [super viewDidLayoutSubviews];
  if (_state == Screen::Closed) return;
  const CGRect safe = self.view.safeAreaLayoutGuide.layoutFrame;
  const CGFloat scale = [UIFontMetrics.defaultMetrics scaledValueForValue:100];
  const auto layout = Layout::measure(_state, static_cast<int>(safe.size.width),
                                      static_cast<int>(safe.size.height), static_cast<int>(scale));
  const auto frame = [&](int part) {
    const auto &rect = layout.frames[part];
    return CGRectMake(safe.origin.x + rect.x, safe.origin.y + rect.y, rect.width, rect.height);
  };
  _heading.frame = frame(Layout::Title);
  _heading.hidden = CGRectIsEmpty(_heading.frame);
  _stage.frame = frame(Layout::Stage);
  _status.frame = frame(Layout::Status);
  for (int slot = 0; slot < Screen::slots; ++slot) {
    _buttons[slot].frame = frame(slot);
    _buttons[slot].layer.cornerRadius = _buttons[slot].bounds.size.height / 2;
  }
  _camera.layer.frame = _stage.bounds;
  AVCaptureConnection *connection = _camera.layer.connection;
  if (connection.isVideoOrientationSupported)
    connection.videoOrientation = orientation(self.view.window.windowScene.interfaceOrientation);
}

- (void)clearContent {
  ++_generation;
  [_camera stop];
  _camera = nil;
  _stage.image = nil;
  _jpeg = nil;
}

- (void)reset:(NSString *)message {
  [self clearContent];
  [self advance:Screen::Reset];
  _status.text = message;
}

- (void)resigning:(NSNotification *)notification {
  if (notification.object != self.view.window.windowScene) return;
  if (_state == Screen::Writing) _stage.image = nil;
  else [self reset:@"Stopped"];
}

- (void)viewDidDisappear:(BOOL)animated {
  [super viewDidDisappear:animated];
  [self clearContent];
}

- (void)openCamera {
  if ([AVCaptureDevice authorizationStatusForMediaType:AVMediaTypeVideo] != AVAuthorizationStatusAuthorized) {
    [self reset:@"Camera access denied"];
    return;
  }
  _camera = [[GUIKitsPhotoSession alloc] init];
  [_stage.layer addSublayer:_camera.layer];
  _camera.layer.frame = _stage.bounds;
  _status.text = @"Opening camera…";
  __weak GUIKitsPhotoController *owner = self;
  _camera.result = ^(NSData *jpeg, UIImage *image, NSString *error) {
    GUIKitsPhotoController *screen = owner;
    if (!screen) return;
    if (error) { [screen reset:error]; return; }
    if (!image) {
      [screen.view setNeedsLayout];
      if (screen->_state == Screen::Previewing) {
        ++screen->_generation;
        screen->_status.text = @"Live / SDR";
      }
      return;
    }
    if (![screen advance:Screen::Decoded]) return;
    [screen clearContent];
    screen->_jpeg = jpeg;
    screen->_stage.image = image;
    screen->_status.text = @"Use photo to add it to chat";
  };
  [_camera start];
}

- (void)tap:(UIButton *)button {
  if (self.view.window.windowScene.activationState != UISceneActivationStateForegroundActive ||
      ![self advance:static_cast<int>(button.tag)]) return;
  __weak GUIKitsPhotoController *owner = self;
  switch (_state) {
  case Screen::Idle:
    [self reset:@"Stopped"];
    return;
  case Screen::Closed:
    [self clearContent];
    [self dismissViewControllerAnimated:YES completion:_cancel];
    return;
  case Screen::Writing: {
    _status.text = @"Adding photo…";
    _store(_jpeg, ^(NSString *error) {
      GUIKitsPhotoController *screen = owner;
      if (!screen || ![screen advance:error ? Screen::WriteFailed : Screen::Saved]) return;
      if (error) {
        if (!screen->_stage.image) [screen reset:error];
        else screen->_status.text = error;
      } else {
        [screen clearContent];
        [screen dismissViewControllerAnimated:YES completion:nil];
      }
    });
    return;
  }
  case Screen::Previewing:
  case Screen::Capturing:
    if (!_camera) {
      [self clearContent];
      [self openCamera];
      if (!_camera) return;
    }
    if (_state == Screen::Capturing) {
      _status.text = @"Taking photo…";
      [_camera shoot:orientation(self.view.window.windowScene.interfaceOrientation)];
    }
    break;
  default: return;
  }
  const NSUInteger generation = ++_generation;
  dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 8 * NSEC_PER_SEC), dispatch_get_main_queue(), ^{
    GUIKitsPhotoController *screen = owner;
    if (screen && generation == screen->_generation) [screen reset:@"Camera timed out. Try again."];
  });
}
@end
