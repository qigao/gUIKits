#pragma once

#include <gUIkits/gcanvas_window_host.h>

#include <filesystem>
#include <memory>

namespace shadcn_dashboard {

std::unique_ptr<gUIkits::GCanvasWindowHost> open(const std::filesystem::path &assets,
                                                 int width = 1280,
                                                 int height = 820,
                                                 bool visible = true);
void check(const gUIkits::GCanvasWindowHostResult &result);

} // namespace shadcn_dashboard
