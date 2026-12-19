#pragma once

#include <android/asset_manager.h>
#include <android/log.h>
#include <graphics/gcanvas.h>
#include <initializer_list>
#include <memory>
#include <stdexcept>
#include <unistd.h>

namespace gUIkits::mobile {

// AssetManager is borrowed for this call. gCanvas copies the bytes before the asset closes.
inline bool register_asset_font(graphics::Renderer &renderer, const char *family,
                                AAssetManager *assets, const char *name) {
  if (!assets) return false;
  std::unique_ptr<AAsset, decltype(&AAsset_close)> asset(
      AAssetManager_open(assets, name, AASSET_MODE_BUFFER), AAsset_close);
  if (!asset) return false;
  const auto *data = static_cast<const unsigned char *>(AAsset_getBuffer(asset.get()));
  const auto size = AAsset_getLength64(asset.get());
  if (!data || size <= 0) return false;
  try {
    return graphics::gcanvas::register_font_data(renderer, family, data, static_cast<std::size_t>(size));
  } catch (const std::runtime_error &error) {
    __android_log_print(ANDROID_LOG_WARN, "gUIkits", "Font %s: %s", name, error.what());
    return false;
  }
}

inline bool register_system_font(graphics::Renderer &renderer, const char *family,
                                 std::initializer_list<const char *> paths) {
  for (const char *path : paths) {
    if (access(path, R_OK) != 0) continue;
    try {
      if (renderer.register_font(family, path)) return true;
    } catch (const std::runtime_error &error) {
      __android_log_print(ANDROID_LOG_WARN, "gUIkits", "Font %s: %s", path, error.what());
    }
  }
  return false;
}

} // namespace gUIkits::mobile
