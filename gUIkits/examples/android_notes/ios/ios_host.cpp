#import <UIKit/UIKit.h>
#import <QuartzCore/QuartzCore.h>
#include <device_services.h>
#include <local_reminder.h>

#include "../notes_screen.h"
#include <ios_fonts.h>
#include <gUIkits/text_util.h>
#include <display_frames.h>
#include <metal_surface.h>
#include <cmath>
#include <stdexcept>

namespace {
using pocket_notes::Screen;

std::string utf8(NSString *text) {
  NSData *data = [text dataUsingEncoding:NSUTF8StringEncoding];
  return data.length ? std::string(static_cast<const char *>(data.bytes), data.length) : std::string{};
}

std::string asset(NSString *name) {
  NSString *path = [NSBundle.mainBundle pathForResource:name ofType:nil];
  NSString *text = path ? [NSString stringWithContentsOfFile:path encoding:NSUTF8StringEncoding error:nullptr] : nil;
  if (!text) throw std::runtime_error("Missing Pocket Notes asset");
  return utf8(text);
}

NSURL *note_url() {
  NSURL *folder = [NSFileManager.defaultManager URLsForDirectory:NSDocumentDirectory
                                                       inDomains:NSUserDomainMask].firstObject;
  return [folder URLByAppendingPathComponent:@"note.md"];
}
} // namespace

@interface NotesSurface : UIView
@end
@implementation NotesSurface
+ (Class)layerClass { return CAMetalLayer.class; }
@end

@interface NotesController : UIViewController <UITextViewDelegate, UIGestureRecognizerDelegate>
- (void)setActive:(BOOL)active;
@end

@implementation NotesController {
  NotesSurface *_surface;
  UITextView *_editor;
  UILabel *_error;
  CADisplayLink *_clock;
  gUIkits::FrameTiming _timing;
  gUIkits::mobile::DisplayCadence _cadence;
  std::unique_ptr<gcanvas::Context> _canvas;
  std::unique_ptr<gUIkits::graphics::Renderer> _renderer;
  std::unique_ptr<Screen> _screen;
  BOOL _active, _edited, _loaded, _dark;
  CGSize _drawableSize;
  CGFloat _scale;
  NSUInteger _revision;
}

- (void)viewDidLoad {
  [super viewDidLoad];
  self.view.backgroundColor = UIColor.systemBackgroundColor;
  _surface = [[NotesSurface alloc] init];
  _surface.translatesAutoresizingMaskIntoConstraints = NO;
  [_surface addGestureRecognizer:[[UITapGestureRecognizer alloc] initWithTarget:self action:@selector(tap:)]];
  UIPanGestureRecognizer *pan = [[UIPanGestureRecognizer alloc] initWithTarget:self action:@selector(scroll:)];
  pan.delegate = self;
  [_surface addGestureRecognizer:pan];
  [self.view addSubview:_surface];
  _editor = [[UITextView alloc] init];
  _editor.font = [UIFont preferredFontForTextStyle:UIFontTextStyleBody];
  _editor.adjustsFontForContentSizeCategory = YES;
  _editor.accessibilityLabel = @"Markdown source";
  _editor.autocorrectionType = UITextAutocorrectionTypeNo;
  _editor.keyboardDismissMode = UIScrollViewKeyboardDismissModeInteractive;
  _editor.textContainerInset = UIEdgeInsetsMake(14, 12, 14, 12);
  _editor.smartQuotesType = UITextSmartQuotesTypeNo;
  _editor.smartDashesType = UITextSmartDashesTypeNo;
  _editor.delegate = self;
  _editor.translatesAutoresizingMaskIntoConstraints = NO;
  [self.view addSubview:_editor];
  UILayoutGuide *safe = self.view.safeAreaLayoutGuide;
  NSLayoutConstraint *bottom = [_editor.bottomAnchor constraintEqualToAnchor:self.view.keyboardLayoutGuide.topAnchor];
  bottom.priority = UILayoutPriorityDefaultHigh;
  [NSLayoutConstraint activateConstraints:@[
    [_surface.topAnchor constraintEqualToAnchor:safe.topAnchor],
    [_surface.leadingAnchor constraintEqualToAnchor:safe.leadingAnchor],
    [_surface.trailingAnchor constraintEqualToAnchor:safe.trailingAnchor],
    [_surface.heightAnchor constraintEqualToAnchor:_editor.heightAnchor multiplier:1.5],
    [_editor.topAnchor constraintEqualToAnchor:_surface.bottomAnchor],
    [_editor.leadingAnchor constraintEqualToAnchor:safe.leadingAnchor],
    [_editor.trailingAnchor constraintEqualToAnchor:safe.trailingAnchor],
    [_editor.bottomAnchor constraintLessThanOrEqualToAnchor:safe.bottomAnchor], bottom
  ]];
  _error = [[UILabel alloc] initWithFrame:self.view.bounds];
  _error.autoresizingMask = UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight;
  _error.textAlignment = NSTextAlignmentCenter;
  _error.numberOfLines = 0;
  _error.backgroundColor = UIColor.systemBackgroundColor;
  [self.view addSubview:_error];
  self.overrideUserInterfaceStyle = UIUserInterfaceStyleLight;
}

- (void)requestFrame {
  if (!_active || _clock || !_loaded) return;
  _cadence.request();
  _clock = [CADisplayLink displayLinkWithTarget:self selector:@selector(draw:)];
  gUIkits::mobile::configure_display_link(_clock, _surface);
  [_clock addToRunLoop:NSRunLoop.mainRunLoop forMode:NSRunLoopCommonModes];
}

- (void)setActive:(BOOL)active {
  [self loadViewIfNeeded];
  _active = active && UIApplication.sharedApplication.protectedDataAvailable;
  if (_screen) _screen->set_active(_active);
  if (!_active) {
    _cadence.suspend();
    gUIkits::mobile::report_frames(_timing);
    _error.hidden = NO;
    _error.text = nil;
    [_editor resignFirstResponder];
    [_clock invalidate];
    _clock = nil;
    return;
  }
  if (!_loaded) {
    NSError *error = nil;
    NSString *text = [NSString stringWithContentsOfURL:note_url() encoding:NSUTF8StringEncoding error:&error];
    if (!text && !([error.domain isEqualToString:NSCocoaErrorDomain] && error.code == NSFileReadNoSuchFileError)) {
      _error.text = @"Unable to read the saved note.";
      return;
    }
    _editor.text = text ?: @"";
    _loaded = YES;
  }
  [self requestFrame];
}

- (void)viewDidLayoutSubviews {
  [super viewDidLayoutSubviews];
  [self requestFrame];
}

- (void)publishSource {
  if (!_edited) return;
  _screen->edit(utf8(_editor.text));
  _edited = NO;
}

- (void)draw:(CADisplayLink *)clock {
  CGSize size = _surface.bounds.size;
  if (!_active || size.width < 1 || size.height < 1) {
    _cadence.suspend();
    [clock invalidate];
    _clock = nil;
    return;
  }
  const auto period = _cadence.tick(clock, _timing);
  try {
    auto *layer = (CAMetalLayer *)_surface.layer;
    CGFloat scale = _surface.contentScaleFactor;
    int w = static_cast<int>(std::lround(size.width * scale));
    int h = static_cast<int>(std::lround(size.height * scale));
    bool resized = !CGSizeEqualToSize(_drawableSize, CGSizeMake(w, h)) || _scale != scale;
    layer.contentsScale = scale;
    layer.drawableSize = CGSizeMake(w, h);
    gcanvas::CanvasMetrics metrics{static_cast<int>(std::lround(size.width)),
                                    static_cast<int>(std::lround(size.height)), 1, 1, 0, 0,
                                    static_cast<float>(scale)};
    if (!_screen) {
      layer.framebufferOnly = NO;
      _canvas = gUIkits::mobile::create_ios_context((__bridge void *)layer, metrics);
      _renderer = gUIkits::graphics::gcanvas::create_renderer(*_canvas);
      using gUIkits::mobile::register_system_font;
      register_system_font(*_renderer, gUIkits::get_emoji_font_name(), CFSTR("AppleColorEmoji"));
      register_system_font(*_renderer, "sans-serif", CFSTR("ArialMT"));
      register_system_font(*_renderer, "sans-serif-bold", CFSTR("Arial-BoldMT"));
      gUIkits::mobile::register_asset_font(*_renderer, "note-font", @"studio-ui-sc.otf");
      gUIkits::mobile::register_asset_font(*_renderer, "note-code", @"studio-code-sc.otf");
      register_system_font(*_renderer, "cjk", CFSTR("PingFangSC-Regular"));
      register_system_font(*_renderer, "monospace", CFSTR("Menlo-Regular"));
      __weak NotesController *owner = self;
      dispatch_block_t wake = ^{ [owner requestFrame]; };
      _screen = std::make_unique<Screen>(_renderer.get(), asset(@"notes.xml"),
                                         asset(@"notes.css"), asset(@"notes.toad"), utf8(_editor.text),
                                         [wake] { dispatch_async(dispatch_get_main_queue(), wake); });
      resized = true;
    } else if (resized) {
      _canvas->resize_context(w, h);
    }
    if (resized) {
      _drawableSize = CGSizeMake(w, h);
      _scale = scale;
      _canvas->set_metrics(metrics);
      _screen->box().set_viewport(metrics.width, metrics.height);
      _screen->box().invalidate();
    }
    const auto start = gUIkits::FrameTiming::Clock::now();
    [self publishSource];
    if (_screen->draw(clock.timestamp, UIAccessibilityIsReduceMotionEnabled())) {
      _timing.present(start, period, [self] { self->_canvas->present_frame(); });
      _timing.collect_gpu(*_canvas);
    }
    _error.hidden = YES;
    if (_screen->next_wake_ms() == 0) {
      _cadence.adjacent = true;
      gUIkits::mobile::configure_display_link(clock, _surface);
      return;
    }
  } catch (const std::exception &error) {
    _error.hidden = NO;
    _error.text = [NSString stringWithUTF8String:error.what()];
  }
  _cadence.scene.idle();
  [clock invalidate];
  _clock = nil;
}

- (void)textViewDidChange:(UITextView *)view {
  ++_revision;
  _edited = YES;
  [self requestFrame];
}

- (void)status:(NSString *)message {
  if (!_screen) return;
  _screen->status(utf8(message));
  [self requestFrame];
}

- (void)save {
  NSData *data = [_editor.text dataUsingEncoding:NSUTF8StringEncoding];
  NSUInteger revision = _revision;
  [self status:@"Saving…"];
  dispatch_block_t finish = gUIkits::mobile::begin_background_task(@"Save note");
  __weak NotesController *owner = self;
  void (^complete)(BOOL) = ^(BOOL ok) {
    finish();
    NotesController *controller = owner;
    if (controller && controller->_revision == revision)
      [controller status:ok ? @"Saved on device" : @"Save failed"];
  };
  try {
    auto admitted = gUIkits::runtime::serial_io_executor().try_post([data, complete] {
      @autoreleasepool {
        BOOL ok = [data writeToURL:note_url() options:NSDataWritingAtomic | NSDataWritingFileProtectionComplete
                             error:nullptr];
        dispatch_async(dispatch_get_main_queue(), ^{ complete(ok); });
      }
    });
    if (admitted != gUIkits::runtime::Admission::Accepted) complete(NO);
  } catch (const std::exception &) {
    complete(NO);
  }
}

- (void)remind {
  using gUIkits::mobile::ReminderResult;
  __weak NotesController *owner = self;
  gUIkits::mobile::schedule_reminder(@"review", @"Pocket Notes", @"Review your note", 3600,
      ^(ReminderResult result) {
        [owner status:result == ReminderResult::Scheduled ? @"Reminder set for ~1h" :
                      result == ReminderResult::Disabled ? @"Notifications off" : @"Reminder failed"];
      });
}

- (void)tap:(UITapGestureRecognizer *)gesture {
  if (!_screen || !_active) return;
  CGPoint p = [gesture locationInView:_surface];
  try {
    [self publishSource];
    switch (_screen->tap(p.x, p.y)) {
      case Screen::Action::Save: [self save]; break;
      case Screen::Action::Remind: [self remind]; break;
      case Screen::Action::Theme:
        _dark = !_dark;
        self.overrideUserInterfaceStyle = _dark ? UIUserInterfaceStyleDark : UIUserInterfaceStyleLight;
        break;
      default: [_editor resignFirstResponder]; break;
    }
    [self requestFrame];
  } catch (const std::exception &) {
    [self status:@"Unable to perform action."];
  }
}

- (BOOL)gestureRecognizer:(UIGestureRecognizer *)gesture shouldReceiveTouch:(UITouch *)touch {
  if (_screen && _active) _screen->fling(0);
  return YES;
}

- (void)scroll:(UIPanGestureRecognizer *)gesture {
  if (!_screen || !_active) return;
  if (gesture.state == UIGestureRecognizerStateCancelled ||
      gesture.state == UIGestureRecognizerStateFailed) {
    _screen->fling(0);
    return;
  }
  _screen->scroll(-[gesture translationInView:_surface].y);
  [gesture setTranslation:CGPointZero inView:_surface];
  if (gesture.state == UIGestureRecognizerStateEnded)
    _screen->fling(-[gesture velocityInView:_surface].y);
  [self requestFrame];
}
@end

@interface NotesScene : UIResponder <UIWindowSceneDelegate>
@property(nonatomic, strong) UIWindow *window;
@property(nonatomic, strong) NotesController *notes;
@end
@implementation NotesScene
- (void)scene:(UIScene *)scene willConnectToSession:(UISceneSession *)session
             options:(UISceneConnectionOptions *)options {
  self.window = [[UIWindow alloc] initWithWindowScene:(UIWindowScene *)scene];
  self.notes = [[NotesController alloc] init];
  self.window.rootViewController = self.notes;
  [self.window makeKeyAndVisible];
  NSNotificationCenter *center = NSNotificationCenter.defaultCenter;
  [center addObserver:self selector:@selector(protectionLost:)
                 name:UIApplicationProtectedDataWillBecomeUnavailable object:nil];
  [center addObserver:self selector:@selector(protectionRestored:)
                 name:UIApplicationProtectedDataDidBecomeAvailable object:nil];
}
- (void)protectionLost:(NSNotification *)notification { [self.notes setActive:NO]; }
- (void)protectionRestored:(NSNotification *)notification {
  if (self.window.windowScene.activationState == UISceneActivationStateForegroundActive)
    [self.notes setActive:YES];
}
- (void)sceneDidBecomeActive:(UIScene *)scene { [self.notes setActive:YES]; }
- (void)sceneWillResignActive:(UIScene *)scene { [self.notes setActive:NO]; }
- (void)sceneDidDisconnect:(UIScene *)scene {
  [NSNotificationCenter.defaultCenter removeObserver:self];
  [self.notes setActive:NO];
}
@end

@interface NotesDelegate : UIResponder <UIApplicationDelegate, UNUserNotificationCenterDelegate>
@end
@implementation NotesDelegate
- (BOOL)application:(UIApplication *)app didFinishLaunchingWithOptions:(NSDictionary *)options {
  UNUserNotificationCenter.currentNotificationCenter.delegate = self;
  return YES;
}
- (void)userNotificationCenter:(UNUserNotificationCenter *)center
       willPresentNotification:(UNNotification *)notification
         withCompletionHandler:(void (^)(UNNotificationPresentationOptions))completion {
  completion(UNNotificationPresentationOptionBanner);
}
@end

int main(int argc, char **argv) {
  @autoreleasepool {
    return UIApplicationMain(argc, argv, nil, NSStringFromClass(NotesDelegate.class));
  }
}
