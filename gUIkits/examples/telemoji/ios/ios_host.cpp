#import <CoreText/CoreText.h>
#import <QuartzCore/QuartzCore.h>
#import <UIKit/UIKit.h>

#include "app.h"
#include <ios_attachments.h>
#include <device_services.h>
#ifdef GUIKITS_TURBO_AUDIO
#include <voice_access.h>
#endif
#include <metal_surface.h>
#include <ios_fonts.h>
#include <display_frames.h>

#include <graphics/gcanvas.h>
#include <gUIkits/text_util.h>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <stdexcept>

namespace {

std::string utf8(NSString *text) { return text.UTF8String ? text.UTF8String : ""; }

telemoji::Json load_demo() {
  NSString *asset = [NSBundle.mainBundle pathForResource:@"demo-data" ofType:@"json"];
  if (!asset) throw std::runtime_error("Telemoji demo data is missing");
  std::ifstream input(asset.fileSystemRepresentation);
  return telemoji::Json::parse(input);
}

std::filesystem::path preferences_path() {
  NSURL *directory = [NSFileManager.defaultManager URLsForDirectory:NSApplicationSupportDirectory
                                                        inDomains:NSUserDomainMask].firstObject;
  return directory ? std::filesystem::path(directory.fileSystemRepresentation) / "settings.json"
                   : std::filesystem::path{};
}

using gUIkits::mobile::register_system_font;

} // namespace

@interface ChatSurface : UIView
@property(nonatomic, copy) void (^pointer)(int, CGPoint, float);
@property(nonatomic) NSTimeInterval touchStart;
@end

@implementation ChatSurface
+ (Class)layerClass { return CAMetalLayer.class; }

- (void)touchesBegan:(NSSet<UITouch *> *)touches withEvent:(UIEvent *)event {
  self.touchStart = touches.anyObject.timestamp;
  if (self.pointer) self.pointer(0, [touches.anyObject locationInView:self], 0);
}
- (void)touchesMoved:(NSSet<UITouch *> *)touches withEvent:(UIEvent *)event {
  UITouch *touch = touches.anyObject;
  if (self.pointer) self.pointer(1, [touch locationInView:self], (touch.timestamp - self.touchStart) * 1000);
}
- (void)touchesEnded:(NSSet<UITouch *> *)touches withEvent:(UIEvent *)event {
  UITouch *touch = touches.anyObject;
  if (self.pointer) self.pointer(2, [touch locationInView:self], (touch.timestamp - self.touchStart) * 1000);
}
- (void)touchesCancelled:(NSSet<UITouch *> *)touches withEvent:(UIEvent *)event {
  if (self.pointer) self.pointer(3, CGPointMake(-1, -1), 0);
}
@end

@interface TelemojiController : UIViewController <UITextViewDelegate, UIGestureRecognizerDelegate>
- (void)pointer:(int)phase at:(CGPoint)point elapsed:(float)ms;
- (void)showError:(NSString *)message;
- (void)syncEditor:(BOOL)tapped;
- (void)setSceneActive:(BOOL)active;
- (void)requestFrame;
- (void)tick:(CADisplayLink *)link;
- (void)renderFrame:(double)timestamp resumed:(BOOL)resumed;
@end

@implementation TelemojiController {
  ChatSurface *_surface;
  GUIKitsAttachments *_attachments;
#ifdef GUIKITS_TURBO_AUDIO
  GUIKitsVoiceAccess *_audio;
#endif
  UITextView *_editor;
  CADisplayLink *_displayLink;
  NSTimer *_wake;
  BOOL _requested;
  BOOL _visible;
  BOOL _active;
  double _period;
  UILabel *_error;
  std::unique_ptr<telemoji::App> _chat;
  gUIkits::FrameTiming _timing;
  gUIkits::mobile::DisplayCadence _cadence;
  std::unique_ptr<gcanvas::Context> _canvas;
  std::unique_ptr<gUIkits::graphics::Renderer> _renderer;
  std::unique_ptr<gUIkits::DesktopApplication> _app;
  CGSize _logicalSize;
  CGSize _drawableSize;
  CGFloat _drawableScale;
  CFTimeInterval _lastFrame;
  int _field;
}

- (void)viewDidLoad {
  [super viewDidLoad];
  self.view.backgroundColor = [UIColor colorWithRed:.11 green:.16 blue:.23 alpha:1];
  _field = -1;
  _editor = [[UITextView alloc] initWithFrame:CGRectMake(0, 0, 1, 1)];
  _editor.alpha = .02;
  _editor.isAccessibilityElement = NO;
  _editor.delegate = self;
  [self.view addSubview:_editor];

  _surface = [[ChatSurface alloc] initWithFrame:CGRectZero];
  _surface.opaque = YES;
  _surface.translatesAutoresizingMaskIntoConstraints = NO;
  [self.view addSubview:_surface];
  UILayoutGuide *safe = self.view.safeAreaLayoutGuide;
  NSLayoutConstraint *keyboard = [_surface.bottomAnchor constraintEqualToAnchor:self.view.keyboardLayoutGuide.topAnchor];
  keyboard.priority = UILayoutPriorityDefaultHigh;
  [NSLayoutConstraint activateConstraints:@[
    [_surface.leadingAnchor constraintEqualToAnchor:safe.leadingAnchor],
    [_surface.trailingAnchor constraintEqualToAnchor:safe.trailingAnchor],
    [_surface.topAnchor constraintEqualToAnchor:safe.topAnchor],
    [_surface.bottomAnchor constraintLessThanOrEqualToAnchor:safe.bottomAnchor], keyboard
  ]];
  __weak TelemojiController *owner = self;
  _surface.pointer = ^(int phase, CGPoint point, float ms) {
    [owner pointer:phase at:point elapsed:ms];
  };
  UIScreenEdgePanGestureRecognizer *back =
      [[UIScreenEdgePanGestureRecognizer alloc] initWithTarget:self action:@selector(edgeBack:)];
  back.edges = UIRectEdgeLeft;
  back.delaysTouchesBegan = YES;
  back.delegate = self;
  [_surface addGestureRecognizer:back];
  UILongPressGestureRecognizer *hold =
      [[UILongPressGestureRecognizer alloc] initWithTarget:self action:@selector(longPress:)];
  hold.cancelsTouchesInView = NO;
  hold.delaysTouchesEnded = NO;
  [hold requireGestureRecognizerToFail:back];
  [_surface addGestureRecognizer:hold];
}

- (BOOL)gestureRecognizerShouldBegin:(UIGestureRecognizer *)gesture {
  return _active && _visible && !_error && _chat && _chat->can_preview_back();
}

- (void)longPress:(UILongPressGestureRecognizer *)gesture {
  if (gesture.state != UIGestureRecognizerStateBegan || !_active || !_visible || _error ||
      !_chat || !_chat->long_press()) return;
  gUIkits::mobile::long_press_feedback();
  [self requestFrame];
}

- (void)edgeBack:(UIScreenEdgePanGestureRecognizer *)gesture {
  if (!_active || !_visible || _error || !_chat) return;
  const CGFloat width = std::max<CGFloat>(1, _surface.bounds.size.width);
  const CGFloat progress = [gesture translationInView:_surface].x / width;
  switch (gesture.state) {
  case UIGestureRecognizerStateBegan:
    if (!_chat->begin_back()) return;
    _chat->update_back(progress);
    break;
  case UIGestureRecognizerStateChanged:
    _chat->update_back(progress);
    break;
  case UIGestureRecognizerStateEnded: {
    const CGFloat velocity = [gesture velocityInView:_surface].x;
    _chat->update_back(progress);
    _chat->release_back(progress + .16 * velocity / width >= .35);
    break;
  }
  case UIGestureRecognizerStateCancelled:
  case UIGestureRecognizerStateFailed:
    _chat->release_back(false);
    break;
  default: return;
  }
  [self requestFrame];
}

- (void)viewDidAppear:(BOOL)animated {
  [super viewDidAppear:animated];
  _visible = YES;
  [self setSceneActive:self.view.window.windowScene.activationState == UISceneActivationStateForegroundActive];
}

- (void)viewDidLayoutSubviews {
  [super viewDidLayoutSubviews];
  [self requestFrame];
}

- (void)viewWillDisappear:(BOOL)animated {
  _visible = NO;
  [self setSceneActive:NO];
  [super viewWillDisappear:animated];
}

- (void)setSceneActive:(BOOL)active {
  _active = active;
#ifdef GUIKITS_TURBO_AUDIO
  [_audio setActive:active];
#endif
  _lastFrame = 0;
  if (active) {
    [self requestFrame];
  } else {
    if (_chat) _chat->suspend_input();
    [_wake invalidate];
    _wake = nil;
    [_displayLink invalidate];
    _displayLink = nil;
    _cadence = {};
    gUIkits::mobile::report_frames(_timing);
  }
}

- (void)requestFrame {
  if (!_active || !_visible || !_surface || _error) return;
  [_wake invalidate];
  _wake = nil;
  _requested = YES;
  if (_displayLink) return;
  _cadence.request();
  _displayLink = [CADisplayLink displayLinkWithTarget:self selector:@selector(tick:)];
  gUIkits::mobile::configure_display_link(_displayLink, _surface);
  [_displayLink addToRunLoop:NSRunLoop.mainRunLoop forMode:NSRunLoopCommonModes];
}

- (void)stopVoice {
#ifdef GUIKITS_TURBO_AUDIO
  [_audio stop];
#endif
}

- (void)dealloc {
  if (_chat) _chat->suspend_input();
  if (_app) {
    _app->request_close();
    _app->shutdown();
  }
  _app.reset();
  _renderer.reset();
  _canvas.reset();
}

- (void)showError:(NSString *)message {
  [_displayLink invalidate];
  _displayLink = nil;
  _error = [[UILabel alloc] init];
  _error.text = message;
  _error.textColor = UIColor.whiteColor;
  _error.textAlignment = NSTextAlignmentCenter;
  _error.numberOfLines = 0;
  _error.translatesAutoresizingMaskIntoConstraints = NO;
  [self.view addSubview:_error];
  [NSLayoutConstraint activateConstraints:@[
    [_error.leadingAnchor constraintEqualToAnchor:self.view.safeAreaLayoutGuide.leadingAnchor constant:24],
    [_error.trailingAnchor constraintEqualToAnchor:self.view.safeAreaLayoutGuide.trailingAnchor constant:-24],
    [_error.centerYAnchor constraintEqualToAnchor:self.view.safeAreaLayoutGuide.centerYAnchor]
  ]];
}

- (void)tick:(CADisplayLink *)link {
  _requested = NO;
  if (!_surface.window || !_active || !_visible) {
    [link invalidate];
    _displayLink = nil;
    _lastFrame = 0;
    _cadence = {};
    return;
  }
  _period = _cadence.tick(link, _timing);
  const bool resumed = _lastFrame == 0;
  _lastFrame = link.timestamp;
  try {
    [self renderFrame:link.timestamp resumed:resumed];
#ifdef GUIKITS_TURBO_AUDIO
    if (_chat) [_audio update:_chat->audio_token()];
#endif
    const bool ready = _app && _surface.bounds.size.width >= 1 && _surface.bounds.size.height >= 1;
    const int delay = ready ? _chat->next_wake_ms(_app->box()) : -1;
    if (ready && (_requested || delay == 0)) {
      _cadence.adjacent = true;
      gUIkits::mobile::configure_display_link(link, _surface);
      return;
    }
    [link invalidate];
    _displayLink = nil;
    if (delay > 0) {
      __weak TelemojiController *owner = self;
      _wake = [NSTimer scheduledTimerWithTimeInterval:delay / 1000.0 repeats:NO
                                                block:^(NSTimer *) { [owner requestFrame]; }];
    }
  } catch (const std::exception &error) {
    [self showError:[NSString stringWithUTF8String:error.what()]];
  }
}

- (void)renderFrame:(double)timestamp resumed:(BOOL)resumed {
  const CGSize size = _surface.bounds.size;
  const CGFloat scale = _surface.contentScaleFactor;
  const auto width = static_cast<int>(std::lround(size.width * scale));
  const auto height = static_cast<int>(std::lround(size.height * scale));
  if (size.width < 1 || size.height < 1 || width < 1 || height < 1) return;

  const CGSize drawable = CGSizeMake(width, height);
  const bool extentChanged = !CGSizeEqualToSize(_drawableSize, drawable);
  const bool viewportChanged = extentChanged || !CGSizeEqualToSize(_logicalSize, size) ||
                               _drawableScale != scale;
  CAMetalLayer *layer = (CAMetalLayer *)_surface.layer;
  if (viewportChanged) {
    layer.contentsScale = scale;
    layer.drawableSize = drawable;
  }
  const gcanvas::CanvasMetrics metrics{static_cast<int>(std::lround(size.width)),
                                      static_cast<int>(std::lround(size.height)),
                                      1, 1, 0, 0, static_cast<float>(scale)};
  if (!_canvas) {
    // Both presentation paths support pixel readback.
    layer.framebufferOnly = NO;
    _canvas = gUIkits::mobile::create_ios_context((__bridge void *)layer, metrics);
    _renderer = gUIkits::graphics::gcanvas::create_renderer(*_canvas);
    register_system_font(*_renderer, "sans-serif", CFSTR("ArialMT"));
    register_system_font(*_renderer, "sans-serif-bold", CFSTR("Arial-BoldMT"));
    register_system_font(*_renderer, "telemoji-cjk", CFSTR("PingFangSC-Regular"));
    NSString *font = [NSBundle.mainBundle pathForResource:@"TelemojiEmoji64" ofType:@"ttf"];
    if (font) _renderer->register_font(gUIkits::get_emoji_font_name(), font.fileSystemRepresentation);
    _chat = std::make_unique<telemoji::App>(load_demo(), preferences_path());
    auto result = _chat->builder().renderer(_renderer.get()).build();
    if (!result) throw std::runtime_error(result.error.message + " " + result.error.ui_error.message);
    _app = std::move(result.application);
    _chat->attach(_app->box());
#ifdef GUIKITS_TURBO_AUDIO
    __weak TelemojiController *owner = self;
    _audio = [[GUIKitsVoiceAccess alloc] initWithDecision:^(int token, BOOL granted) {
      TelemojiController *controller = owner;
      if (!controller || !controller->_chat) return;
      controller->_chat->audio_access(token, granted);
      [controller requestFrame];
    }];
    [_audio setActive:_active];
#endif
  } else if (extentChanged) {
    _canvas->resize_context(width, height);
  }

  auto &box = _app->box();
  if (viewportChanged) {
    _drawableSize = drawable;
    _logicalSize = size;
    _drawableScale = scale;
    _canvas->set_metrics(metrics);
    box.set_viewport(metrics.width, metrics.height);
  }
  if (viewportChanged || resumed) box.invalidate();
  const auto start = gUIkits::FrameTiming::Clock::now();
  _chat->advance(box, timestamp, resumed, UIAccessibilityIsReduceMotionEnabled());
  if (!box.is_dirty()) return;
  box.update();
  _timing.present(start, _period, [self] { self->_canvas->present_frame(); });
  _timing.collect_gpu(*_canvas);
  _chat->sync_fields();
  [self syncEditor:NO];
}

- (void)pointer:(int)phase at:(CGPoint)point elapsed:(float)ms {
  if (!_app || _error) return;
  _app->dispatch_event(telemoji::pointer_event(phase, point.x, point.y, ms));
  if (_chat->take_swipe_feedback()) {
    gUIkits::mobile::selection_feedback();
  }
  _chat->sync_fields();
  if (phase == 2) {
    [self syncEditor:YES];
    const auto copy = _chat->take_copy();
    if (!copy.empty()) gUIkits::mobile::copy_text([NSString stringWithUTF8String:copy.c_str()]);
#ifdef GUIKITS_TURBO_AUDIO
    [_audio update:_chat->audio_token()];
#endif
    const auto request = _chat->attachments().take_request();
    if (request.id) {
      if (!_attachments) {
        __weak TelemojiController *owner = self;
        _attachments = [[GUIKitsAttachments alloc] initWithHost:self
            completion:^BOOL(const gUIkits::mobile::AttachmentResult &result) {
              TelemojiController *controller = owner;
              if (!controller || !controller->_chat) return NO;
              const bool accepted = controller->_chat->attachments().finish(result);
              [controller requestFrame];
              return accepted;
            }];
      }
      [_attachments start:request];
    }
  }
  [self requestFrame];
}

- (void)syncEditor:(BOOL)tapped {
  const int field = _chat->focused_field();
  const bool changed = _field != field;
  _field = field;
  if (field < 0) {
    [_editor resignFirstResponder];
    return;
  }
  if (!_editor.markedTextRange) {
    const auto value = _chat->field_text(static_cast<telemoji::Field>(field));
    if (value != utf8(_editor.text)) _editor.text = [NSString stringWithUTF8String:value.c_str()];
  }
  if (changed || tapped) {
    _editor.returnKeyType = field == telemoji::Composer ? UIReturnKeySend :
                            _chat->poll_has_next() ? UIReturnKeyNext : UIReturnKeyDone;
    if (_editor.isFirstResponder) [_editor reloadInputViews];
    else [_editor becomeFirstResponder];
  }
}

- (void)textViewDidChange:(UITextView *)editor {
  if (_field < 0 || editor.markedTextRange) return;
  const auto value = utf8(editor.text);
  const NSRange selection = editor.selectedRange;
  const NSUInteger position = selection.location == NSNotFound ? editor.text.length
      : std::min(NSMaxRange(selection), editor.text.length);
  const auto cursor = utf8([editor.text substringToIndex:position]).size();
  _chat->edit_field(static_cast<telemoji::Field>(_field), value, static_cast<int>(cursor));
  [self requestFrame];
}

- (BOOL)textView:(UITextView *)editor shouldChangeTextInRange:(NSRange)range replacementText:(NSString *)text {
  if (![text isEqualToString:@"\n"] || editor.markedTextRange) return YES;
  if (_chat->poll_return()) {
    _chat->sync_fields();
    [self syncEditor:NO];
    [self requestFrame];
  } else if (_field == telemoji::Composer) {
    _app->dispatch_event(gUIkits::Event::key_down(gUIkits::KeyCode::Enter));
    [self syncEditor:NO];
    [self requestFrame];
  } else {
    [editor resignFirstResponder];
  }
  return NO;
}
@end

@interface TelemojiScene : UIResponder <UIWindowSceneDelegate>
@property(nonatomic, strong) UIWindow *window;
@end

@implementation TelemojiScene
- (void)sceneDidBecomeActive:(UIScene *)scene {
  [(TelemojiController *)self.window.rootViewController setSceneActive:YES];
}
- (void)sceneDidEnterBackground:(UIScene *)scene {
  [(TelemojiController *)self.window.rootViewController stopVoice];
}
- (void)sceneWillResignActive:(UIScene *)scene {
  [(TelemojiController *)self.window.rootViewController setSceneActive:NO];
}
- (void)scene:(UIScene *)scene willConnectToSession:(UISceneSession *)session
             options:(UISceneConnectionOptions *)options {
  self.window = [[UIWindow alloc] initWithWindowScene:(UIWindowScene *)scene];
  self.window.rootViewController = [[TelemojiController alloc] init];
  [self.window makeKeyAndVisible];
}
@end

@interface TelemojiDelegate : UIResponder <UIApplicationDelegate>
@end
@implementation TelemojiDelegate
@end

int main(int argc, char **argv) {
  @autoreleasepool {
    return UIApplicationMain(argc, argv, nil, NSStringFromClass(TelemojiDelegate.class));
  }
}
