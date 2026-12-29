#include <gUIkits/detail/motion_access.h>
#include <gUIkits/motion/spring.h>
#include "notes_screen.h"
#include <gUIkits/detail/css_render_transform.h>
#include <cmath>
#include <gUIkits/components/markdown_widget.h>

#include <atomic>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace {
using pocket_notes::Screen;

void check(bool ok, const char *message) {
  if (!ok) throw std::runtime_error(message);
}

bool contains(const gUIkits::Element &element, const char *name) {
  if (element.has_class(gUIkits::Symbol(name))) return true;
  for (std::size_t i = 0; i < element.child_count(); ++i)
    if (contains(*element.child_at(i), name)) return true;
  return false;
}
} // namespace

int main(int argc, char **argv) try {
  check(argc == 2, "Missing Pocket Notes assets");
  auto read = [&](const char *name) {
    std::ifstream file(std::filesystem::path(argv[1]) / name);
    check(file.good(), name);
    return std::string(std::istreambuf_iterator<char>(file), {});
  };
  const std::string source = u8"# Field notes\n\n- **中文**\n- [x] done\n\n> quote\n\n```cpp\nint a;\n```";
  std::atomic<int> wakes{0};
  Screen screen(nullptr, read("notes.xml"), read("notes.css"), read("notes.toad"), source,
                [&] { ++wakes; });
  auto &pool = gUIkits::runtime::compute_executor();
  auto &box = screen.box();
  box.set_viewport(360, 380);
  check(pool.wait_idle(), "Worker did not drain");
  screen.draw();
  check(box.get_by_id("scroll")->computed_style().background_color.a == 1, "Preview needs an opaque background");
  auto *preview = box.get_by_id("preview");
  check(preview->computed_style().font_family == "sans-serif, note-font, cjk",
        "Preview lost bundled or system fallback");
  check(preview->widget_as<gUIkits::MarkdownWidget>()->markdown() == source, "Raw source lost");
  for (auto name : {"h1", "md-ul", "md-strong", "md-quote", "md-code-block"})
    check(contains(*preview, name), name);
  check(wakes == 1, "Initial document did not wake the host");
  auto *widget = preview->widget_as<gUIkits::MarkdownWidget>();
  auto invalid = gUIkits::MarkdownWidget::prepare(std::string(gUIkits::MarkdownWidget::kMaxMarkdownBytes, 'x'));
  check(!invalid && !widget->apply_prepared(*preview, invalid), "Accepted oversized document");
  check(widget->markdown() == source && contains(*preview, "h1"), "Lost last valid tree");
  check(!widget->apply_prepared(*box.get_by_id("page"), gUIkits::MarkdownWidget::prepare("other")),
        "Accepted a document for a different widget");
  screen.set_active(false);
  screen.edit("temporary");
  check(pool.wait_idle() && wakes == 1 && !screen.draw(), "Inactive view ran preview work");
  screen.edit("## New\n\n`x`");
  screen.set_active(true);
  check(pool.wait_idle(), "Worker did not drain");
  screen.draw();
  check(!contains(*preview, "h1") && contains(*preview, "h2") && contains(*preview, "md-code"),
        "Live preview failed to replace the old tree");
  auto tap = [&](const char *id) {
    auto *button = box.get_by_id(id);
    return screen.tap(button->absolute_x() + button->width() / 2,
                      button->absolute_y() + button->height() / 2);
  };
  check(box.get_by_id("scroll")->height() > 0 && preview->width() > 0, "Preview collapsed");
  check(tap("save") == Screen::Action::Save, "Save button");
  check(tap("remind") == Screen::Action::Remind, "Reminder button");
  check(tap("theme") == Screen::Action::Theme, "Theme button");
  check(pool.wait_idle(), "Worker did not drain");
  screen.draw();
  check(box.bindings().inputs().string("theme") == "dark", "Theme binding");
  check(contains(*preview, "md-code"), "Theme switch changed Markdown");
  screen.status("Saved on device");
  check(pool.wait_idle(), "Worker did not drain");
  screen.draw();
  check(box.get_by_id("status")->text() == "Saved on device", "Missing save result");
  auto* save = box.get_by_id("save");
  auto scale = [&] { return gUIkits::detail::PresentationTransform(*save).scale_x; };
  auto* status = box.get_by_id("status");
  auto offset = [&] { return gUIkits::detail::PresentationTransform(*status).y; };
  check(offset() > 5, "Bound status did not start its XML rise animation");
  check(screen.next_wake_ms() == 0, "Tap did not schedule motion");
  screen.draw(0.060);
  check(std::abs(scale() - 0.93f) < 0.005f, "Button missed its compression keyframe");
  check(offset() > 0 && offset() < 6, "Status transform did not progress");
  const float pressed = scale();
  check(tap("save") == Screen::Action::Save && scale() == pressed, "Repeated tap jumped");
  screen.set_active(false);
  check(screen.next_wake_ms() < 0 && !screen.draw(40), "Inactive animation requested frames");
  screen.set_active(true);
  screen.draw(400);
  check(scale() == pressed, "Background time advanced animation");
  for (int i = 1; i <= 5; ++i) screen.draw(400 + i * 0.09);
  check(scale() == 1 && offset() == 0 && screen.next_wake_ms() < 0, "Final frame never settled");
  const float previous_x = status->x();
  screen.status("OK");
  screen.draw(400.6);
  check(status->x() != previous_x &&
            std::abs(status->x() + status->layout_transform().x - previous_x) < .01f,
        "Status did not slide from its old layout after text changed");
  for (int i = 1; i <= 3; ++i) screen.draw(400.6 + i * .09);
  check(status->layout_transform().x == 0 && screen.next_wake_ms() < 0,
        "Status layout failed to settle");
  check(tap("theme") == Screen::Action::Theme, "Theme toggle after animation");
  screen.draw(400.9);
  check(gUIkits::detail::MotionAccess::transitions(box).has_any_active(), "Native style did not start theme transition");
  screen.draw(401, true);
  check(!box.needs_animation_frame(), "Reduced motion continued playback");
  screen.status("Saved again");
  screen.draw(401.1, true);
  check(screen.next_wake_ms() < 0, "Reduced motion started status animation");
  screen.draw(402, false);

  for (double ratio : {0.7, 1.0, 1.5}) {
    gUIkits::motion::Spring slow{1, -2}, fast = slow;
    for (int i = 0; i < 12; ++i) slow.advance(1.0 / 60, 0, 22, ratio);
    for (int i = 0; i < 24; ++i) fast.advance(1.0 / 120, 0, 22, ratio);
    check(std::abs(slow.position - fast.position) < 1e-6 &&
          std::abs(slow.velocity - fast.velocity) < 1e-6, "Refresh-dependent spring");
  }

  std::string long_note;
  for (int i = 0; i < 40; ++i) long_note += source + "\n\n";
  screen.edit(long_note);
  check(pool.wait_idle(), "Long preview worker did not drain");
  screen.draw();
  auto *scroll = box.get_by_id("scroll");
  check(scroll->max_scroll_y() > 240, "Expected a scrollable document");
  const auto height = preview->height();
  const auto top = preview->absolute_y();
  scroll->clear_dirty();
  for (int frame = 1; frame <= 30; ++frame) {
    screen.scroll(8);
    check(scroll->is_dirty(gUIkits::layout::DirtyFlags::Visual) && !scroll->is_dirty(gUIkits::layout::DirtyFlags::Layout), "Scroll requested a new layout");
    screen.draw();
    check(preview->height() == height && preview->absolute_y() == top - frame * 8,
          "Scroll changed document geometry or lost the offset");
  }
  screen.fling(1200);
  screen.draw(500);
  screen.draw(500.016);
  const float shifted = scroll->scroll_y();
  check(shifted > 240 && screen.next_wake_ms() == 0, "Inertial scroll did not advance");
  screen.fling(0);
  screen.draw(500.032);
  check(scroll->scroll_y() == shifted, "Touch-down did not stop momentum");
  screen.fling(-5000);
  for (int i = 1; i <= 40; ++i) screen.draw(501 + i * 0.016);
  check(scroll->scroll_y() == 0 && screen.next_wake_ms() < 0, "Scroll did not stop at boundary");
  screen.fling(1200);
  screen.draw(502, true);
  check(screen.next_wake_ms() < 0 && scroll->scroll_y() == 0, "Reduced motion kept inertia");
  screen.draw(503);
  screen.scroll(240);
  screen.edit("Short note");
  check(pool.wait_idle(), "Replacement preview worker did not drain");
  screen.draw();
  check(scroll->scroll_y() == 0 && scroll->max_scroll_y() == 0 && preview->height() < height,
        "Shorter document retained stale scroll bounds");
  screen.edit(std::string(gUIkits::MarkdownWidget::kMaxMarkdownBytes, 'x'));
  check(pool.wait_idle(), "Worker did not drain");
  screen.draw();
  check(preview->child_count() == 0, "Oversized input showed stale content");
  screen.edit("# Restored");
  check(pool.wait_idle(), "Worker did not drain");
  screen.draw();
  check(contains(*preview, "h1"), "Failed to recover after oversized input");
  screen.edit("");
  check(pool.wait_idle(), "Worker did not drain");
  screen.draw();
  check(preview->child_count() == 0, "Clearing left stale preview");
  return 0;
} catch (const std::exception &error) {
  std::cerr << error.what() << '\n';
  return 1;
}
