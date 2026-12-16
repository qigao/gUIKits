#import <CoreText/CoreText.h>
#import <QuartzCore/QuartzCore.h>
#import <UIKit/UIKit.h>

#include "app.h"
#include "metal_surface.h"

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

void register_system_font(stun::graphics::Renderer &renderer, const char *family, CFStringRef name) {
  CTFontRef font = CTFontCreateWithName(name, 16, nullptr);
  if (!font) return;
  NSURL *url = CFBridgingRelease(CTFontCopyAttribute(font, kCTFontURLAttribute));
  CFRelease(font);
  const char *path = url.fileSystemRepresentation;
  if (path && std::filesystem::is_regular_file(path))
    renderer.register_font(family, path);
}

} // namespace

@interface ChatSurface : UIView
@property(nonatomic, copy) void (^pointer)(int, CGPoint);
@end

@implementation ChatSurface
+ (Class)layerClass { return CAMetalLayer.class; }

- (void)touchesBegan:(NSSet<UITouch *> *)touches withEvent:(UIEvent *)event {
  if (self.pointer) self.pointer(0, [touches.anyObject locationInView:self]);
}
- (void)touchesMoved:(NSSet<UITouch *> *)touches withEvent:(UIEvent *)event {
  if (self.pointer) self.pointer(1, [touches.anyObject locationInView:self]);
}
- (void)touchesEnded:(NSSet<UITouch *> *)touches withEvent:(UIEvent *)event {
  if (self.pointer) self.pointer(2, [touches.anyObject locationInView:self]);
}
- (void)touchesCancelled:(NSSet<UITouch *> *)touches withEvent:(UIEvent *)event {
  if (self.pointer) self.pointer(2, CGPointMake(-1, -1));
}
@end

@interface TelemojiController : UIViewController <UITextViewDelegate>
- (void)pointer:(int)phase at:(CGPoint)point;
- (void)showError:(NSString *)message;
- (void)syncEditor:(BOOL)tapped;
- (void)tick:(CADisplayLink *)link;
- (void)renderFrame:(double)elapsed resumed:(BOOL)resumed;
@end

@implementation TelemojiController {
  ChatSurface *_surface;
  UITextView *_editor;
  CADisplayLink *_displayLink;
  UILabel *_error;
  std::unique_ptr<telemoji::App> _chat;
  std::unique_ptr<gcanvas::Context> _canvas;
  std::unique_ptr<stun::graphics::Renderer> _renderer;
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
  _surface.pointer = ^(int phase, CGPoint point) { [owner pointer:phase at:point]; };
}

- (void)viewDidAppear:(BOOL)animated {
  [super viewDidAppear:animated];
  if (!_surface || _error) return;
  _lastFrame = 0;
  _displayLink = [CADisplayLink displayLinkWithTarget:self selector:@selector(tick:)];
  [_displayLink addToRunLoop:NSRunLoop.mainRunLoop forMode:NSRunLoopCommonModes];
}

- (void)viewWillDisappear:(BOOL)animated {
  [_displayLink invalidate];
  _displayLink = nil;
  [super viewWillDisappear:animated];
}

- (void)dealloc {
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
  if (!_surface.window || UIApplication.sharedApplication.applicationState != UIApplicationStateActive) {
    _lastFrame = 0;
    return;
  }
  const bool resumed = _lastFrame == 0;
  const double elapsed = resumed ? 0 : std::clamp(link.timestamp - _lastFrame, 0.0, 0.1);
  _lastFrame = link.timestamp;
  try {
    [self renderFrame:elapsed resumed:resumed];
  } catch (const std::exception &error) {
    [self showError:[NSString stringWithUTF8String:error.what()]];
  }
}

- (void)renderFrame:(double)elapsed resumed:(BOOL)resumed {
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
    // gCanvas requests transfer-source swapchain images for pixel readback.
    layer.framebufferOnly = NO;
    gcanvas::vulkan::CreateInfo config;
    config.metrics = metrics;
    config.host = telemoji::metal_surface_host((__bridge void *)layer);
    _canvas = gcanvas::vulkan::create_context(config);
    _renderer = stun::graphics::gcanvas::create_renderer(*_canvas);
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
  _chat->advance();
  box.update_time(static_cast<float>(elapsed * 1000));
  if (!box.is_dirty()) return;
  box.update();
  _canvas->present_frame();
  _chat->sync_fields();
  [self syncEditor:NO];
}

- (void)pointer:(int)phase at:(CGPoint)point {
  if (!_app || _error) return;
  using gUIkits::Event;
  const auto event = phase == 0 ? Event::mouse_down(point.x, point.y) :
                     phase == 1 ? Event::mouse_move(point.x, point.y) :
                                  Event::mouse_up(point.x, point.y);
  _app->dispatch_event(event);
  _chat->sync_fields();
  if (phase == 2) [self syncEditor:YES];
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
    _editor.returnKeyType = field == telemoji::Composer ? UIReturnKeySend : UIReturnKeyDone;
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
}

- (BOOL)textView:(UITextView *)editor shouldChangeTextInRange:(NSRange)range replacementText:(NSString *)text {
  if (![text isEqualToString:@"\n"] || editor.markedTextRange) return YES;
  if (_field == telemoji::Composer) {
    _app->dispatch_event(gUIkits::Event::key_down(gUIkits::KeyCode::Enter));
    [self syncEditor:NO];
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
