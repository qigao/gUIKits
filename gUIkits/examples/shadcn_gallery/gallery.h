#pragma once

#include <gUIkits/gcanvas_window_host.h>

#include <filesystem>

namespace shadcn_gallery {

std::unique_ptr<gUIkits::GCanvasWindowHost> open(const std::filesystem::path &assets,
                                               int width, bool visible);
void check(const gUIkits::GCanvasWindowHostResult &result);

} // namespace shadcn_gallery
