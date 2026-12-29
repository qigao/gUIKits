#include <gUIkits/presets/daisyui.h>
#include <gUIkits/presets/mobile_ui.h>
#include <gUIkits/presets/shadcn.h>
#include <tinytest.hpp>

namespace {
bool defines_token(const gUIkits::StyleLayerSpec& layer, const char* token) {
  for (const auto& rule : layer.rules) {
    for (const auto& decl : rule.declarations) {
      if (decl.property == token && !decl.value.empty() && !rule.targets.empty()) return true;
    }
  }
  return false;
}
} // namespace

spec("Standalone component style presets") {
  it("caches independent daisyUI and shadcn rule sets") {
    const auto& daisy = gUIkits::daisyui_style_layer();
    const auto& shadcn = gUIkits::shadcn_style_layer();
    check(&daisy == &gUIkits::daisyui_style_layer());
    check(&shadcn == &gUIkits::shadcn_style_layer());
    check(&daisy != &shadcn);
    check(defines_token(daisy, "--color-base-100"));
    check(defines_token(shadcn, "--background"));
  }

  it("gives each caller a separately editable mobile layer") {
    auto first = gUIkits::mobile_ui_style_layer();
    check(defines_token(first, "--mobile-canvas"));
    first.rules.clear();
    check(defines_token(gUIkits::mobile_ui_style_layer(), "--mobile-canvas"));
  }
}
