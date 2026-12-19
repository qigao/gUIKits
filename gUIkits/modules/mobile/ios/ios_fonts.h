#pragma once

#import <CoreText/CoreText.h>
#import <Foundation/Foundation.h>
#include <graphics/gcanvas.h>
#include <filesystem>
#include <stdexcept>

namespace gUIkits::mobile {

inline bool register_font_file(graphics::Renderer &renderer, const char *family, const char *path) {
  std::error_code error;
  if (!path || !std::filesystem::is_regular_file(path, error)) return false;
  try {
    return renderer.register_font(family, path);
  } catch (const std::runtime_error &failure) {
    NSLog(@"Font %s: %s", family, failure.what());
    return false;
  }
}

inline bool register_asset_font(graphics::Renderer &renderer, const char *family, NSString *name) {
  NSString *path = [NSBundle.mainBundle pathForResource:name ofType:nil];
  return register_font_file(renderer, family, path.fileSystemRepresentation);
}

inline void register_system_font(gUIkits::graphics::Renderer &renderer, const char *family, CFStringRef name) {
  CTFontRef font = CTFontCreateWithName(name, 16, nullptr);
  if (!font) return;
  NSURL *url = CFBridgingRelease(CTFontCopyAttribute(font, kCTFontURLAttribute));
  CFRelease(font);
  register_font_file(renderer, family, url.fileSystemRepresentation);
}

} // namespace gUIkits::mobile
