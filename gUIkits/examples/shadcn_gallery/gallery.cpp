#include "gallery.h"

#include <gChart/gChart.h>
#include <gChart/guikits_chart.h>
#include <gUIkits/application_toad.h>
#include <gUIkits/shadcn.h>
#include <gUIkits/text_input_common.h>
#include <gUIkits/widgets/button_widget.h>
#include <gUIkits/widgets/calendar_widget.h>
#include <gUIkits/widgets/checkbox_widget.h>
#include <gUIkits/widgets/input_widget.h>
#include <gUIkits/widgets/select_widget.h>
#include <gUIkits/widgets/splitter_widget.h>
#include <gUIkits/widgets/spinner_widget.h>
#include <gUIkits/widgets/table_widget.h>
#include <gUIkits/widgets/tabs_widget.h>
#include <gUIkits/widgets/textarea_widget.h>
#include <gUIkits/widgets/toast_widget.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <functional>
#include <iterator>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <utility>
#include <vector>

namespace shadcn_gallery {
namespace {

using namespace gUIkits;

bool unmodified_key_down(const Event &event) {
  constexpr int lock_keys = static_cast<int>(KeyMod::CapsLock) | static_cast<int>(KeyMod::NumLock);
  return event.type == EventType::KeyDown && (event.mods & ~lock_keys) == 0;
}

class CommandInput final : public InputWidget {
public:
  CommandInput() : InputWidget("Search by name") {}

  bool handle_event(const Event &event, Element &host) override {
    if (unmodified_key_down(event) && (event.key == KeyCode::Up || event.key == KeyCode::Down)) {
      return false;
    }
    return InputWidget::handle_event(event, host);
  }
};

class PlatformComboboxInput final : public InputWidget {
public:
  PlatformComboboxInput() : InputWidget("Find a platform") {}

  void on_navigation(std::function<bool(KeyCode)> callback) { navigation_ = std::move(callback); }
  void on_layout(std::function<void()> callback) { after_layout_ = std::move(callback); }
  bool handle_event(const Event &event, Element &host) override {
    if (unmodified_key_down(event) && navigation_ && navigation_(event.key)) return true;
    return InputWidget::handle_event(event, host);
  }
  void sync_host_semantics_for_layout(Element &host) override {
    InputWidget::sync_host_semantics_for_layout(host);
    if (after_layout_) after_layout_();
  }

protected:
  const char *input_role() const noexcept override { return "combobox"; }

private:
  std::function<bool(KeyCode)> navigation_;
  std::function<void()> after_layout_;
};

class PreviewCodeInput final : public InputWidget {
public:
  static constexpr std::size_t length = 6;

  bool handle_event(const Event &event, Element &host) override {
    if (event.type == EventType::TextInput) return insert_digits(event, host);

    constexpr int paste_modifiers = static_cast<int>(KeyMod::Control) | static_cast<int>(KeyMod::Super);
    if (event.type == EventType::KeyDown && event.key == KeyCode::V && (event.mods & paste_modifiers)) {
      if (is_readonly() || is_disabled()) return true;
      std::string pasted;
      if (text_input_common::read_clipboard_text(host, pasted)) {
        return insert_digits(Event::text_input(std::move(pasted)), host);
      }
      return true;
    }
    return InputWidget::handle_event(event, host);
  }

private:
  bool insert_digits(const Event &event, Element &host) {
    const auto retained = text().size() - selected_text().size();
    const auto available = retained < length ? length - retained : 0;
    Event digits = event;
    digits.text.clear();
    for (const char ch : event.text) {
      if (digits.text.size() == available) break;
      if (ch >= '0' && ch <= '9') digits.text.push_back(ch);
    }
    return digits.text.empty() || InputWidget::handle_event(digits, host);
  }
};

class PreviewCheckSpinner final : public SpinnerWidget {
public:
  PreviewCheckSpinner() { stop(); }

  void begin(std::function<void()> completed) {
    completed_ = std::move(completed);
    elapsed_ms_ = 0;
    start();
  }

  bool needs_frame_update(const Element &) const override { return is_spinning(); }

  void update(float delta_ms, Element &host) override {
    SpinnerWidget::update(delta_ms, host);
    elapsed_ms_ += delta_ms;
    if (elapsed_ms_ >= 850) {
      auto completed = std::move(completed_);
      stop();
      completed();
    }
  }

private:
  std::function<void()> completed_;
  float elapsed_ms_ = 0;
};

class DiscussionViewport final : public Widget {
public:
  DiscussionViewport() { follow_latest(); }

  const char *type_name() const override { return "DiscussionViewport"; }
  void emit_render_commands(const Element &, RenderCommandList &) override {}
  bool needs_frame_update(const Element &) const override { return false; }

  void follow_latest() {
    pending_scroll_ = [](Element &viewport) { viewport.set_scroll_offset(0, viewport.max_scroll_y()); };
  }

  void reveal_report(Element &report) {
    pending_scroll_ = [&report](Element &viewport) {
      if (!report.is_visible()) return;
      constexpr float padding[4]{8, 0, 8, 0};
      constexpr float margin[4]{};
      viewport.scroll_descendant_into_view(&report, padding, margin);
    };
  }

  void cancel_scheduled_scroll() { pending_scroll_ = {}; }

  void on_layout(std::function<void()> callback) { on_layout_ = std::move(callback); }

  void sync_host_semantics_for_layout(Element &viewport) override {
    if (!viewport.has_layout() || !viewport.is_scroll_container() || viewport.height() <= 0) return;
    if (auto scroll = std::exchange(pending_scroll_, {})) scroll(viewport);
    if (on_layout_) on_layout_();
  }

private:
  std::function<void(Element &)> pending_scroll_;
  std::function<void()> on_layout_;
};

class ArtifactMenuPopup final : public Widget {
public:
  using KeyHandler = std::function<bool(const Event &)>;

  const char *type_name() const override { return "ArtifactMenuPopup"; }
  void emit_render_commands(const Element &, RenderCommandList &) override {}
  bool needs_frame_update(const Element &) const override { return false; }

  void on_key(KeyHandler handler) { on_key_ = std::move(handler); }
  bool handle_event(const Event &event, Element &) override {
    return unmodified_key_down(event) && on_key_ && on_key_(event);
  }

private:
  KeyHandler on_key_;
};

class TraceDivider final : public SplitterWidget {
public:
  TraceDivider() {
    set_resize_callback([this](float delta) {
      auto *host = host_element();
      if (!host || !host->parent_elem()) return;
      const auto &panels = *host->parent_elem();
      const float extent = vertical_panels_ ? panels.height() : panels.width();
      if (extent > 0) resize(*host, percent_ + delta * 100 / extent);
    });
  }

  const char *type_name() const override { return "TraceDivider"; }
  bool needs_frame_update(const Element &) const override { return false; }

  void sync_host_semantics_for_layout(Element &host) override {
    const auto *panels = host.parent_elem();
    if (!panels || !panels->computed_style || wants_mouse_capture()) return;
    vertical_panels_ = panels->computed_style->flex_direction == FlexDirection::Column;
    set_orientation(vertical_panels_ ? Orientation::Vertical : Orientation::Horizontal);
    host.set_attribute("aria-orientation", vertical_panels_ ? "horizontal" : "vertical");
  }

  void emit_render_commands(const Element &host, RenderCommandList &commands) override {
    const auto color = host.computed_style->get_variable_color("--muted-foreground", Color::Black);
    for (const float offset : {-4.0f, 0.0f, 4.0f}) {
      commands.draw_circle(host.width() / 2 + (vertical_panels_ ? offset : 0),
                           host.height() / 2 + (vertical_panels_ ? 0 : offset),
                           1.5f, Paint::solid(color), Paint::none(), 0);
    }
  }

  bool handle_event(const Event &event, Element &host) override {
    if (unmodified_key_down(event)) {
      const auto decrease = vertical_panels_ ? KeyCode::Up : KeyCode::Left;
      const auto increase = vertical_panels_ ? KeyCode::Down : KeyCode::Right;
      if (event.key == decrease || event.key == increase) {
        resize(host, percent_ + (event.key == decrease ? -4 : 4));
        return true;
      }
      if (event.key == KeyCode::Home || event.key == KeyCode::End) {
        resize(host, event.key == KeyCode::Home ? min_percent : max_percent);
        return true;
      }
    }
    if ((event.type == EventType::MouseDown || event.type == EventType::MouseUp) && event.button != MouseButton::Left) {
      return false;
    }
    if (event.type == EventType::FocusOut && wants_mouse_capture()) {
      SplitterWidget::handle_event(Event::mouse_up(0, 0), host);
    }
    return SplitterWidget::handle_event(event, host);
  }

private:
  void resize(Element &host, float percent) {
    percent_ = std::clamp(percent, min_percent, max_percent);
    host.parent_elem()->set_custom_property("--trace-list-size", std::to_string(percent_) + "%");
    host.set_attribute("aria-valuenow", std::to_string(std::lround(percent_)));
  }

  static constexpr float min_percent = 36;
  static constexpr float max_percent = 64;
  float percent_ = 44;
  bool vertical_panels_ = false;
};

class TraceOwnerTrigger final : public ButtonWidget {
public:
  void on_focus(std::function<void(bool)> callback) { focus_ = std::move(callback); }

  bool handle_event(const Event &event, Element &host) override {
    if (focus_ && (event.type == EventType::FocusIn || event.type == EventType::FocusOut)) {
      focus_(event.type == EventType::FocusIn);
    }
    return ButtonWidget::handle_event(event, host);
  }

private:
  std::function<void(bool)> focus_;
};

std::string read_asset(const std::filesystem::path &path) {
  std::ifstream stream(path, std::ios::binary);
  if (!stream) throw std::runtime_error("Cannot open " + path.string());
  return {std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};
}

Element &element(Box &box, const char *id) {
  if (auto *found = box.get_by_id(id)) return *found;
  throw std::runtime_error(std::string("Missing gallery element ") + id);
}

void set_hidden(Element &element, bool hidden) {
  if (hidden) {
    element.set_attribute("hidden");
  } else {
    element.remove_attribute("hidden");
  }
  element.set_visible(!hidden);
}

bool is_inside(const Element &target, const Element &container) {
  for (auto *element = &target; element; element = element->parent_elem()) {
    if (element == &container) return true;
  }
  return false;
}

bool contains_ignore_case(std::string_view text, std::string_view query) {
  return query.empty() ||
      std::search(text.begin(), text.end(), query.begin(), query.end(), [](unsigned char left, unsigned char right) {
        return std::tolower(left) == std::tolower(right);
      }) != text.end();
}

struct Release {
  const char *version;
  const char *channel;
  const char *status;
};

constexpr std::array release_history{
    Release{"2.4.0", "Preview", "Ready"},
    Release{"2.3.1", "Stable", "Published"},
    Release{"2.3.0", "Stable", "Archived"},
    Release{"2.2.2", "Stable", "Published"},
    Release{"2.2.1", "Preview", "Archived"},
    Release{"2.2.0", "Stable", "Archived"},
    Release{"2.1.4", "Stable", "Archived"},
};

void set_button_disabled(Element &host, bool disabled) {
  host.widget_as<ButtonWidget>()->set_disabled(disabled);
  host.set_state("disabled", disabled);
}

void copy_text(Box &box, Element &status, const std::string &text) {
  try {
    box.clipboard_port().write_text(text);
    status.set_text("Copied");
  } catch (const std::exception &) {
    status.set_text("Clipboard unavailable");
  }
}

void connect_release_history(Box &box) {
  auto &filter_host = element(box, "release-filter");
  auto &filter = *filter_host.widget_as<InputWidget>();
  auto &order = *element(box, "release-order").widget_as<SelectWidget>();
  auto &table_host = element(box, "release-table");
  auto &table = *table_host.widget_as<TableWidget>();
  auto &count = element(box, "release-count");
  auto &empty = element(box, "release-empty");
  auto &pagination = element(box, "release-pagination");
  auto &page_label = element(box, "release-page");
  auto &previous = element(box, "previous-release-page");
  auto &next = element(box, "next-release-page");
  const auto current_page = std::make_shared<int>(1);

  const auto show_page = [&, current_page](int requested_page) {
    const auto &query = filter.text();
    std::vector<const Release *> matches;
    for (const auto &release : release_history) {
      if (contains_ignore_case(release.version, query) || contains_ignore_case(release.channel, query) ||
          contains_ignore_case(release.status, query)) {
        matches.push_back(&release);
      }
    }
    if (order.selected_value() == "oldest") std::reverse(matches.begin(), matches.end());

    constexpr int page_size = 3;
    const int match_count = static_cast<int>(matches.size());
    const int pages = (match_count + page_size - 1) / page_size;
    *current_page = std::clamp(requested_page, 1, std::max(pages, 1));
    const int first = (*current_page - 1) * page_size;
    table.clear();
    for (int index = first; index < std::min(first + page_size, match_count); ++index) {
      const auto &release = *matches[index];
      table.add_row({release.version, release.channel, release.status});
    }
    table_host.mark_paint_dirty();

    count.set_text(std::to_string(match_count) + (match_count == 1 ? " release" : " releases"));
    set_hidden(table_host, matches.empty());
    set_hidden(empty, !matches.empty());
    set_hidden(pagination, matches.empty());
    page_label.set_text(pages > 0 ? "Page " + std::to_string(*current_page) + " of " + std::to_string(pages) : "");
    set_button_disabled(previous, *current_page <= 1);
    set_button_disabled(next, *current_page >= pages);
  };

  filter.set_change_callback([show_page](const std::string &) { show_page(1); });
  order.set_change_callback([show_page](int, const std::string &) { show_page(1); });
  previous.on_click([&previous, current_page, show_page] {
    if (!previous.has_state("disabled")) show_page(*current_page - 1);
  });
  next.on_click([&next, current_page, show_page] {
    if (!next.has_state("disabled")) show_page(*current_page + 1);
  });
  element(box, "clear-release-filter").on_click([&box, &filter_host, &filter, show_page] {
    filter.set_text("");
    show_page(1);
    box.set_focus(&filter_host);
  });
  show_page(1);
}

struct ModalPanel {
  Box &box;
  Element &overlay;
  Element &panel;
  Element &trigger;
  Element &initial_focus;

  void open() const {
    set_open(true);
    box.set_focus(&initial_focus);
  }

  void close(Element *restore = nullptr) const {
    set_open(false);
    box.set_focus(restore ? restore : &trigger);
  }

private:
  void set_open(bool open) const {
    for (const char *id : {"gallery-header", "gallery-scroll", "saved-toast"}) {
      auto &background = element(box, id);
      if (open) background.set_attribute("inert");
      else background.remove_attribute("inert");
    }
    set_hidden(overlay, !open);
  }
};

ModalPanel modal_panel(Box &box, const char *overlay, const char *panel, const char *trigger, const char *initial_focus) {
  return {box, element(box, overlay), element(box, panel), element(box, trigger), element(box, initial_focus)};
}

Box::EventCallback connect_release_overlays(Box &box) {
  auto &toast_host = element(box, "saved-toast");
  auto &toast = *toast_host.widget_as<ToastWidget>();
  toast.set_dismiss_callback([&toast_host] {
    set_hidden(toast_host, true);
  });
  const auto show_toast = [&toast_host, &toast](const std::string &message) {
    set_hidden(toast_host, false);
    toast.set_message(message);
    toast.show();
  };
  element(box, "show-toast").on_click([show_toast] {
    show_toast("Release notification received.");
  });

  const auto review = modal_panel(box, "review-overlay", "review-dialog", "open-dialog", "cancel-review");
  const auto alert = modal_panel(box, "clear-review-overlay", "clear-review-dialog", "open-clear-review", "cancel-clear-review");
  const auto sheet = modal_panel(box, "release-sheet-overlay", "release-sheet", "open-release-sheet", "close-release-sheet");
  auto &status = element(box, "review-status");

  review.trigger.on_click([review] { review.open(); });
  review.initial_focus.on_click([review] { review.close(); });
  element(box, "review-backdrop").on_click([review] { review.close(); });
  element(box, "confirm-review").on_click([&status, review, alert, show_toast] {
    status.set_text("Version 2.4 reviewed.");
    set_button_disabled(alert.trigger, false);
    review.close();
    show_toast(status.text());
  });

  const auto awaiting_review = status.text();
  set_button_disabled(alert.trigger, true);
  alert.trigger.on_click([alert] {
    if (!alert.trigger.has_state("disabled")) alert.open();
  });
  alert.initial_focus.on_click([alert] { alert.close(); });
  element(box, "confirm-clear-review").on_click([&status, awaiting_review, alert, review, show_toast] {
    status.set_text(awaiting_review);
    set_button_disabled(alert.trigger, true);
    alert.close(&review.trigger);
    show_toast("Release review cleared.");
  });

  sheet.trigger.on_click([&box, &status, sheet] {
    const auto &values = box.bindings().inputs();
    element(box, "sheet-project").set_text(values.string("project"));
    element(box, "sheet-channel").set_text(values.string("channel"));
    element(box, "sheet-schedule").set_text(element(box, "schedule-date-status").text());
    element(box, "sheet-review").set_text(status.text());
    sheet.open();
  });
  sheet.initial_focus.on_click([sheet] { sheet.close(); });
  element(box, "release-sheet-backdrop").on_click([sheet] { sheet.close(); });
  auto &notes_trigger = element(box, "toggle-sheet-notes");
  auto &notes = element(box, "sheet-notes");
  notes_trigger.on_click([&notes_trigger, &notes] {
    const bool opening = notes.has_attribute("hidden");
    notes_trigger.set_attribute("aria-expanded", opening ? "true" : "false");
    notes_trigger.set_text(opening ? "Hide release notes" : "Show release notes");
    set_hidden(notes, !opening);
  });

  const std::array panels{review, alert, sheet};
  return [panels](Element &target, const Event &event) {
    if (event.type != EventType::KeyDown || event.key != KeyCode::Escape) return;
    for (const auto &modal : panels) {
      if (&target == &modal.panel && !modal.overlay.has_attribute("hidden")) {
        modal.close();
        return;
      }
    }
  };
}

Box::EventCallback connect_artifact_actions(Box &box) {
  enum MenuIndex : std::size_t { File, View, Context };
  struct Menu {
    Element &anchor;
    Element &trigger;
    Element &panel;
    std::array<Element *, 2> items;
  };
  auto &context = element(box, "artifact-context");
  auto &action_trigger = element(box, "artifact-actions-trigger");
  const std::array menus{
      Menu{element(box, "artifact-file-anchor"), element(box, "artifact-file-trigger"), element(box, "artifact-file-menu"),
           {&element(box, "artifact-file-manifest"), &element(box, "artifact-file-copy")}},
      Menu{element(box, "artifact-view-anchor"), element(box, "artifact-view-trigger"), element(box, "artifact-view-menu"),
           {&element(box, "artifact-view-build"), &element(box, "artifact-view-target")}},
      Menu{context, action_trigger, element(box, "artifact-context-menu"),
           {&element(box, "artifact-context-manifest"), &element(box, "artifact-context-copy")}},
  };
  struct Interaction {
    std::optional<MenuIndex> open;
    Element *opener = nullptr;
    Element *drawer_opener = nullptr;
    bool non_primary_press = false;
  };
  const auto state = std::make_shared<Interaction>();
  auto &viewport = element(box, "gallery-scroll");
  auto &filename = element(box, "artifact-name");
  auto &status = element(box, "artifact-status");
  auto &manifest_status = element(box, "manifest-status");
  const auto drawer = modal_panel(box, "manifest-overlay", "manifest-drawer", "artifact-file-trigger", "close-manifest");

  const auto set_tab_stop = [menus](MenuIndex selected) {
    for (const auto index : {File, View}) {
      auto &trigger = menus[index].trigger;
      trigger.tab_index = index == selected ? 0 : -1;
      trigger.set_attribute("tabindex", index == selected ? "0" : "-1");
    }
  };
  const auto close_menu = [&box, &context, menus, state](bool restore_focus) {
    if (!state->open) return;
    const auto index = *state->open;
    const auto &menu = menus[index];
    state->open.reset();
    menu.trigger.set_attribute("aria-expanded", "false");
    if (index == Context) context.set_attribute("aria-expanded", "false");
    set_hidden(menu.panel, true);
    if (restore_focus) box.set_focus(state->opener);
    state->opener = nullptr;
  };

  using PointerLocation = std::optional<std::pair<float, float>>;
  const auto open_menu = [&box, &context, &viewport, menus, state, close_menu, set_tab_stop]
      (MenuIndex index, Element &opener, bool last = false, PointerLocation pointer = std::nullopt) {
    close_menu(false);
    if (index != Context) set_tab_stop(index);
    const auto &menu = menus[index];
    constexpr float width = 190;
    constexpr float height = 78;
    constexpr float inset = 6;
    const float left = viewport.absolute_x() + inset;
    const float top = viewport.absolute_y() + inset;
    const float right = std::max(left, viewport.absolute_x() + viewport.width() - width - inset);
    const float bottom = std::max(top, viewport.absolute_y() + viewport.height() - height - inset);
    const float x = pointer ? pointer->first : opener.absolute_x();
    const float below = pointer ? pointer->second : opener.absolute_y() + opener.height() + 4;
    const float above = pointer ? pointer->second - height : opener.absolute_y() - height - 4;
    const float y = below > bottom ? above : below;
    menu.panel.set_custom_property("--artifact-popup-x", std::to_string(std::clamp(x, left, right) - menu.anchor.absolute_x()) + "px");
    menu.panel.set_custom_property("--artifact-popup-y", std::to_string(std::clamp(y, top, bottom) - menu.anchor.absolute_y()) + "px");
    state->open = index;
    state->opener = &opener;
    menu.trigger.set_attribute("aria-expanded", "true");
    if (index == Context) context.set_attribute("aria-expanded", "true");
    set_hidden(menu.panel, false);
    box.set_focus(last ? menu.items.back() : menu.items.front());
  };

  const auto activate = [state](Element &button, Element::ClickCallback action) {
    button.on_click([state, action = std::move(action)] {
      if (!state->non_primary_press) action();
    });
  };
  for (const auto index : {File, View, Context}) {
    auto &trigger = menus[index].trigger;
    activate(trigger, [state, close_menu, open_menu, index, &trigger] {
      if (state->open == index && state->opener == &trigger) close_menu(true);
      else open_menu(index, trigger);
    });
    menus[index].panel.widget_as<ArtifactMenuPopup>()->on_key([&box, menus, index, close_menu, open_menu](const Event &event) {
      const auto &items = menus[index].items;
      switch (event.key) {
        case KeyCode::Escape: close_menu(true); return true;
        case KeyCode::Left:
        case KeyCode::Right: {
          if (index == Context) return false;
          const auto adjacent = index == File ? View : File;
          open_menu(adjacent, menus[adjacent].trigger);
          return true;
        }
        case KeyCode::Up:
        case KeyCode::Down: box.set_focus(event.target == items.front() ? items.back() : items.front()); return true;
        case KeyCode::Home: box.set_focus(items.front()); return true;
        case KeyCode::End: box.set_focus(items.back()); return true;
        default: return false;
      }
    });
  }

  const auto open_manifest = [state, close_menu, drawer, &manifest_status] {
    state->drawer_opener = state->opener;
    close_menu(false);
    manifest_status.set_text("");
    drawer.open();
  };
  const auto close_manifest = [state, drawer] {
    drawer.close(state->drawer_opener);
    state->drawer_opener = nullptr;
  };
  const auto copy_filename = [&box, &status, &filename, close_menu] {
    close_menu(true);
    copy_text(box, status, filename.text());
  };
  for (const auto index : {File, Context}) {
    activate(*menus[index].items[0], open_manifest);
    activate(*menus[index].items[1], copy_filename);
  }
  const std::array metadata{&element(box, "artifact-build"), &element(box, "artifact-target")};
  for (std::size_t index = 0; index < metadata.size(); ++index) {
    auto &item = *menus[View].items[index];
    auto &detail = *metadata[index];
    activate(item, [&item, &detail, close_menu] {
      const bool visible = detail.has_attribute("hidden");
      set_hidden(detail, !visible);
      item.set_attribute("aria-checked", visible ? "true" : "false");
      close_menu(true);
    });
  }
  activate(drawer.initial_focus, close_manifest);
  activate(element(box, "manifest-backdrop"), close_manifest);
  activate(element(box, "copy-manifest-filename"), [&box, &manifest_status, &filename] {
    copy_text(box, manifest_status, filename.text());
  });

  return [&box, &context, menus, state, drawer, close_menu, open_menu, close_manifest, set_tab_stop]
      (Element &target, const Event &event) {
    if (&target != event.target) return;
    if (event.type == EventType::MouseDown) state->non_primary_press = event.button != MouseButton::Left;
    if (event.type == EventType::KeyDown) state->non_primary_press = false;
    if (event.type == EventType::MouseUp) {
      state->non_primary_press = false;
      if (event.button == MouseButton::Right && is_inside(target, context) &&
          !is_inside(target, menus[Context].panel)) {
        open_menu(Context, context, false, std::pair{event.x, event.y});
        return;
      }
    }
    if (event.type == EventType::KeyDown && event.key == KeyCode::Escape &&
        !drawer.overlay.has_attribute("hidden") && is_inside(target, drawer.panel)) {
      close_manifest();
      return;
    }
    if (state->open) {
      const auto &menu = menus[*state->open];
      const bool inside = is_inside(target, menu.panel);
      if ((event.type == EventType::KeyUp && event.key == KeyCode::Tab && !inside) ||
          (event.type == EventType::MouseDown && !inside && &target != &menu.trigger) ||
          event.type == EventType::MouseWheel) {
        const auto *focused = box.focused_element();
        close_menu(focused && is_inside(*focused, menu.panel));
        return;
      }
    }
    constexpr int shift = static_cast<int>(KeyMod::Shift);
    constexpr int locks = static_cast<int>(KeyMod::CapsLock) | static_cast<int>(KeyMod::NumLock);
    const bool context_key = unmodified_key_down(event) && event.key == KeyCode::Menu;
    const bool shift_f10 = event.type == EventType::KeyDown && event.key == KeyCode::F10 && (event.mods & ~locks) == shift;
    if ((context_key || shift_f10) && (&target == &context || &target == &menus[Context].trigger)) {
      open_menu(Context, target);
      return;
    }
    if (!unmodified_key_down(event)) return;
    const bool horizontal = event.key == KeyCode::Left || event.key == KeyCode::Right;
    const bool vertical = event.key == KeyCode::Up || event.key == KeyCode::Down;
    for (const auto index : {File, View, Context}) {
      if (&target != &menus[index].trigger) continue;
      if (vertical) open_menu(index, target, event.key == KeyCode::Up);
      else if (horizontal && index != Context) {
        const auto adjacent = index == File ? View : File;
        set_tab_stop(adjacent);
        box.set_focus(&menus[adjacent].trigger);
      }
      return;
    }
  };
}

Box::EventCallback connect_formatting(Box &box) {
  const std::array options{&element(box, "format-bold"), &element(box, "format-caps"),
                           &element(box, "format-underline")};
  const std::array classes{"is-bold", "is-uppercase", "is-underlined"};
  auto &preview = element(box, "format-preview");
  const auto set_tab_stop = [options](Element &active) {
    for (auto *option : options) {
      option->tab_index = option == &active ? 0 : -1;
      option->set_attribute("tabindex", option == &active ? "0" : "-1");
    }
  };
  for (std::size_t index = 0; index < options.size(); ++index) {
    auto &option = *options[index];
    option.on_click([&option, &preview, style = classes[index], set_tab_stop] {
      const bool pressed = !preview.has_class(style);
      if (pressed) {
        preview.add_class(style);
      } else {
        preview.remove_class(style);
      }
      option.set_attribute("aria-pressed", pressed ? "true" : "false");
      set_tab_stop(option);
    });
  }
  return [&box, options, set_tab_stop](Element &current, const Event &event) {
    if (!unmodified_key_down(event)) return;
    const auto option = std::find(options.begin(), options.end(), &current);
    if (option == options.end()) return;
    const auto index = static_cast<std::size_t>(option - options.begin());
    std::size_t next;
    switch (event.key) {
      case KeyCode::Left: next = (index + options.size() - 1) % options.size(); break;
      case KeyCode::Right: next = (index + 1) % options.size(); break;
      default: return;
    }
    set_tab_stop(*options[next]);
    box.set_focus(options[next]);
  };
}

int days_in_month(int year, int month) {
  constexpr std::array lengths{31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  const bool leap_year = year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
  return lengths[month - 1] + (month == 2 && leap_year ? 1 : 0);
}

std::optional<Date> parse_release_date(std::string_view text) {
  if (text.size() != 10 || text[4] != '-' || text[7] != '-') return std::nullopt;
  const auto decimal = [](std::string_view digits) {
    int value = 0;
    for (const char digit : digits) {
      if (digit < '0' || digit > '9') return -1;
      value = value * 10 + (digit - '0');
    }
    return value;
  };
  const Date date{decimal(text.substr(0, 4)), decimal(text.substr(5, 2)), decimal(text.substr(8, 2))};
  if (date.year < 1 || date.month < 1 || date.month > 12 || date.day < 1 ||
      date.day > days_in_month(date.year, date.month)) return std::nullopt;
  return date;
}

std::string format_release_date(const Date &date) {
  char text[32];
  std::snprintf(text, sizeof(text), "%04d-%02d-%02d", date.year, date.month, date.day);
  return text;
}

Date move_calendar_date(Date date, int offset) {
  date.day += offset;
  const int month_length = days_in_month(date.year, date.month);
  if (date.day < 1) {
    if (--date.month < 1) {
      date.month = 12;
      --date.year;
    }
    date.day += days_in_month(date.year, date.month);
  } else if (date.day > month_length) {
    date.day -= month_length;
    if (++date.month > 12) {
      date.month = 1;
      ++date.year;
    }
  }
  if (date.year < 1) return {1, 1, 1};
  if (date.year > 9999) return {9999, 12, 31};
  return date;
}

Box::EventCallback connect_release_date(Box &box) {
  auto &schedule = element(box, "release-schedule");
  auto &field = element(box, "schedule-date-field");
  auto &input_host = element(box, "schedule-date");
  auto &input = *input_host.widget_as<InputWidget>();
  auto &trigger = element(box, "open-schedule-calendar");
  auto &calendar_host = element(box, "schedule-calendar");
  auto &calendar = *calendar_host.widget_as<CalendarWidget>();
  auto &error = element(box, "schedule-date-error");
  auto &status = element(box, "schedule-date-status");
  const auto scheduled = std::make_shared<Date>(Date{2026, 12, 15});

  const auto set_invalid = [&field, &input_host, &error](bool invalid) {
    if (invalid) field.set_attribute("data-invalid");
    else field.remove_attribute("data-invalid");
    input_host.set_attribute("aria-invalid", invalid ? "true" : "false");
    input_host.set_attribute("aria-describedby", invalid ? "schedule-date-help schedule-date-error" : "schedule-date-help");
    set_hidden(error, !invalid);
  };
  const auto move_cursor = [&calendar, &calendar_host](const Date &date) {
    calendar.set_view_date(date);
    calendar.set_selected_date(date);
    calendar_host.mark_paint_dirty();
  };
  const auto set_open = [&trigger, &calendar_host, &input, scheduled, move_cursor](bool open) {
    if (open) move_cursor(parse_release_date(input.text()).value_or(*scheduled));
    trigger.set_attribute("aria-expanded", open ? "true" : "false");
    set_hidden(calendar_host, !open);
  };
  const auto choose = [&box, &input, &trigger, set_invalid, set_open](const Date &date) {
    if (date.year < 1 || date.year > 9999) return;
    input.set_text(format_release_date(date));
    set_invalid(false);
    set_open(false);
    box.set_focus(&trigger);
  };
  const auto submit = [&box, &input_host, &input, &status, scheduled, set_invalid, set_open] {
    const auto date = parse_release_date(input.text());
    set_open(false);
    set_invalid(!date);
    if (date) {
      *scheduled = *date;
      status.set_text("Release scheduled for " + format_release_date(*date) + ".");
    } else {
      box.set_focus(&input_host);
    }
  };

  trigger.on_click([&calendar_host, set_open] { set_open(calendar_host.has_attribute("hidden")); });
  calendar.set_select_callback(choose);
  input.set_change_callback([&field, set_invalid](const std::string &) {
    if (field.has_attribute("data-invalid")) set_invalid(false);
  });
  input.set_submit_callback([submit](const std::string &) { submit(); });
  element(box, "save-schedule-date").on_click(submit);

  return [&box, &schedule, &trigger, &calendar_host, &calendar, set_open, choose, move_cursor]
      (Element &current, const Event &event) {
    if (calendar_host.has_attribute("hidden") || &current != event.target) return;
    if ((event.type == EventType::MouseDown || event.type == EventType::MouseUp ||
         (event.type == EventType::KeyUp && event.key == KeyCode::Tab)) && !is_inside(current, schedule)) {
      set_open(false);
      return;
    }
    if (!unmodified_key_down(event)) return;
    if (event.key == KeyCode::Escape && is_inside(current, schedule)) {
      set_open(false);
      box.set_focus(&trigger);
      return;
    }
    if (&current != &calendar_host) return;
    auto date = calendar.selected_date();
    const auto month = calendar.view_date();
    if (month.year != date.year || month.month != date.month) {
      date = {month.year, month.month, 1};
    }
    switch (event.key) {
      case KeyCode::Left: move_cursor(move_calendar_date(date, -1)); break;
      case KeyCode::Right: move_cursor(move_calendar_date(date, 1)); break;
      case KeyCode::Up: move_cursor(move_calendar_date(date, -7)); break;
      case KeyCode::Down: move_cursor(move_calendar_date(date, 7)); break;
      case KeyCode::Enter:
      case KeyCode::Space: choose(date); break;
      default: break;
    }
  };
}

Box::EventCallback connect_popover(Box &box) {
  auto &anchor = element(box, "share-popover");
  auto &trigger = element(box, "open-share-options");
  auto &panel = element(box, "share-options");
  auto &viewport = element(box, "gallery-scroll");
  const auto set_open = [&trigger, &panel, &viewport](bool open) {
    if (open) {
      const float above = trigger.absolute_y() - viewport.absolute_y();
      const float below = viewport.height() - above - trigger.height();
      const float preferred_clearance = std::max(160.0f, viewport.height() / 3.0f);
      panel.set_attribute("data-side", above < preferred_clearance && below > above ? "bottom" : "top");
    }
    trigger.set_attribute("aria-expanded", open ? "true" : "false");
    set_hidden(panel, !open);
  };
  trigger.on_click([&panel, set_open] { set_open(panel.has_attribute("hidden")); });
  element(box, "close-share-options").on_click([&box, &trigger, set_open] {
    set_open(false);
    box.set_focus(&trigger);
  });
  return [&anchor, &box, &panel, &trigger, set_open](Element &current, const Event &event) {
    if (panel.has_attribute("hidden")) return;
    if (event.type == EventType::KeyDown && event.key == KeyCode::Escape && &current == &anchor) {
      set_open(false);
      box.set_focus(&trigger);
      return;
    }
    const bool pointer_click = (event.type == EventType::MouseDown || event.type == EventType::MouseUp) &&
                               event.button == MouseButton::Left;
    const bool tab_released = event.type == EventType::KeyUp && event.key == KeyCode::Tab;
    if (&current != event.target || (!pointer_click && !tab_released)) return;
    if (!is_inside(current, anchor)) set_open(false);
  };
}

Box::EventCallback connect_command(Box &box) {
  auto &field = element(box, "command-query");
  auto &input = *field.widget_as<InputWidget>();
  auto &empty = element(box, "command-empty");
  auto &result = element(box, "command-result");
  const std::array commands{&element(box, "command-project"), &element(box, "command-channel"),
                            &element(box, "command-review")};
  const auto filter = [commands, &empty, &result](const std::string &query) {
    bool any = false;
    for (auto *command : commands) {
      const bool matches = contains_ignore_case(command->text(), query);
      set_hidden(*command, !matches);
      any |= matches;
    }
    set_hidden(empty, any);
    set_hidden(result, true);
  };
  input.set_change_callback(filter);
  input.set_submit_callback([commands](const std::string &) {
    for (auto *command : commands) {
      if (!command->has_attribute("hidden")) {
        command->click_callback()();
        return;
      }
    }
  });

  const auto show_result = [&box, &field, &result](std::string message) {
    result.set_text(message);
    set_hidden(result, false);
    box.set_focus(&field);
  };
  auto &values = box.bindings().inputs();
  commands[0]->on_click([&values, show_result] {
    show_result("Project name is " + values.string("project") + ".");
  });
  commands[1]->on_click([&values, show_result] {
    show_result("Release channel is " + values.string("channel") + ".");
  });
  auto &review = element(box, "review-status");
  commands[2]->on_click([&review, show_result] { show_result(review.text()); });

  return [&box, &field, &input, commands, filter](Element &current, const Event &event) {
    if (!unmodified_key_down(event)) return;
    const auto command = std::find(commands.begin(), commands.end(), &current);
    if (&current != &field && command == commands.end()) return;
    if (event.key == KeyCode::Escape) {
      input.set_text("");
      filter("");
      box.set_focus(&field);
    } else if (event.key == KeyCode::Down) {
      const auto begin = &current == &field ? commands.begin() : command + 1;
      const auto next = std::find_if(begin, commands.end(), [](Element *item) { return !item->has_attribute("hidden"); });
      if (next != commands.end()) box.set_focus(*next);
    } else if (event.key == KeyCode::Up && command != commands.end()) {
      for (auto previous = command; previous != commands.begin();) {
        --previous;
        if (!(*previous)->has_attribute("hidden")) {
          box.set_focus(*previous);
          return;
        }
      }
      box.set_focus(&field);
    }
  };
}

Box::EventCallback connect_release_metrics(Box &box) {
  auto &viewport = element(box, "metrics-viewport");
  auto &previous = element(box, "previous-metric");
  auto &next = element(box, "next-metric");
  auto &position = element(box, "metric-position");
  const std::array slides{&element(box, "downloads-slide"), &element(box, "duration-slide")};
  const auto current = std::make_shared<int>(0);

  const auto show = [&, slides, current](int requested) {
    const int last = static_cast<int>(slides.size()) - 1;
    const int selected = std::clamp(requested, 0, last);
    auto *focused = box.focused_element();
    const bool focus_leaving_slide = selected != *current && focused && is_inside(*focused, *slides[*current]);
    *current = selected;
    for (int index = 0; index <= last; ++index) {
      set_hidden(*slides[index], index != *current);
    }
    position.set_text("Chart " + std::to_string(*current + 1) + " of " + std::to_string(slides.size()));
    set_button_disabled(previous, *current == 0);
    set_button_disabled(next, *current == last);
    if (focus_leaving_slide || (focused == &previous && *current == 0) || (focused == &next && *current == last)) {
      box.set_focus(&viewport);
    }
  };
  show(0);
  previous.on_click([show, current] { show(*current - 1); });
  next.on_click([show, current] { show(*current + 1); });

  return [&viewport, show, current](Element &target, const Event &event) {
    if (&target != event.target || !is_inside(target, viewport) || !unmodified_key_down(event)) return;
    if (event.key == KeyCode::Left) show(*current - 1);
    if (event.key == KeyCode::Right) show(*current + 1);
  };
}

Box::EventCallback connect_typography(Box &box) {
  constexpr int default_size = 100;
  constexpr int size_step = 10;
  auto &preview = element(box, "typography-preview");
  auto &decrease = element(box, "decrease-preview-size");
  auto &reset = element(box, "reset-preview-size");
  auto &increase = element(box, "increase-preview-size");
  auto &typeface = element(box, "preview-typeface");
  const auto size = std::make_shared<int>(default_size);

  const auto resize = [&, size](int requested) {
    constexpr int min_size = 80;
    constexpr int max_size = 140;
    const int percent = std::clamp(requested, min_size, max_size);
    if (percent == *size) return;
    *size = percent;
    const auto label = std::to_string(percent) + "%";
    reset.set_text(label);
    reset.set_attribute("aria-label", "Reset preview size (" + label + ")");
    set_button_disabled(decrease, percent == min_size);
    set_button_disabled(increase, percent == max_size);
    const auto scaled = [percent](int pixels) { return std::to_string(pixels * percent / 100.0) + "px"; };
    preview.set_custom_property("--preview-title-size", scaled(24));
    preview.set_custom_property("--preview-lead-size", scaled(16));
    preview.set_custom_property("--preview-body-size", scaled(14));
  };

  decrease.on_click([resize, size] { resize(*size - size_step); });
  reset.on_click([resize] { resize(default_size); });
  increase.on_click([resize, size] { resize(*size + size_step); });
  typeface.on_click([&preview, &typeface] {
    const bool monospace = !preview.has_attribute("data-typeface");
    if (monospace) preview.set_attribute("data-typeface", "monospace");
    else preview.remove_attribute("data-typeface");
    typeface.set_attribute("aria-pressed", monospace ? "true" : "false");
  });

  return [&preview, resize, size](Element &target, const Event &event) {
    if (&target != &preview || event.target != &preview || !unmodified_key_down(event)) return;
    if (event.key == KeyCode::Left) resize(*size - size_step);
    if (event.key == KeyCode::Right) resize(*size + size_step);
    if (event.key == KeyCode::Num0 || event.key == KeyCode::Keypad0) resize(default_size);
  };
}

Box::EventCallback connect_workspace_navigation(Box &box) {
  auto &menu = element(box, "workspace-menu");
  auto &menu_trigger = element(box, "toggle-workspace-menu");
  auto &menu_links = element(box, "workspace-menu-links");
  auto &sidebar = element(box, "workspace-sidebar");
  auto &sidebar_trigger = element(box, "toggle-workspace-sidebar");
  auto &sidebar_home = element(box, "sidebar-workspace-home");
  auto &sidebar_releases = element(box, "sidebar-workspace-releases");
  auto &breadcrumb_parent = element(box, "breadcrumb-release-parent");
  auto &location = element(box, "workspace-location");
  auto &heading = element(box, "workspace-page-title");
  auto &viewport = element(box, "gallery-scroll");
  auto &schedule = element(box, "workspace-version-schedule");
  auto &review = element(box, "workspace-version-review");
  const std::array menu_items{&element(box, "menu-workspace-home"), &element(box, "menu-workspace-releases"),
                              &element(box, "menu-workspace-version")};
  const std::array pages{&element(box, "workspace-home"), &element(box, "workspace-releases"),
                         &element(box, "workspace-version")};
  enum Page : std::size_t { Overview, Releases, Version };

  const auto current = [](Element &item, const char *value) {
    if (value) item.set_attribute("aria-current", value);
    else item.remove_attribute("aria-current");
  };
  const auto navigate = [&, menu_items, pages, current](Page page) {
    for (std::size_t index = 0; index < pages.size(); ++index) {
      set_hidden(*pages[index], index != page);
      current(*menu_items[index], index == page ? "page" : nullptr);
    }
    current(sidebar_home, page == Overview ? "page" : nullptr);
    current(sidebar_releases, page == Releases ? "page" : page == Version ? "location" : nullptr);
    set_hidden(breadcrumb_parent, page != Version);
    heading.set_text(menu_items[page]->text());
    location.set_text(page == Version ? "2.4.0" : heading.text());
    if (page == Version) {
      schedule.set_text(element(box, "schedule-date-status").text());
      review.set_text(element(box, "review-status").text());
    }
  };
  const auto navigate_and_focus = [&box, &heading, navigate](Page page) {
    navigate(page);
    box.set_focus(&heading);
  };

  const auto set_menu_open = [&menu_trigger, &menu_links, &viewport](bool open) {
    if (open) {
      const float above = menu_trigger.absolute_y() - viewport.absolute_y();
      const float below = viewport.height() - above - menu_trigger.height();
      menu_links.set_attribute("data-side", below < 128 && above > below ? "top" : "bottom");
    }
    menu_trigger.set_attribute("aria-expanded", open ? "true" : "false");
    set_hidden(menu_links, !open);
  };
  menu_trigger.on_click([&menu_links, set_menu_open] { set_menu_open(menu_links.has_attribute("hidden")); });
  for (std::size_t index = 0; index < menu_items.size(); ++index) {
    menu_items[index]->on_click([navigate_and_focus, set_menu_open, page = static_cast<Page>(index)] {
      set_menu_open(false);
      navigate_and_focus(page);
    });
  }
  sidebar_trigger.on_click([&sidebar, &sidebar_trigger] {
    const bool open = sidebar.has_attribute("hidden");
    set_hidden(sidebar, !open);
    sidebar_trigger.set_attribute("aria-expanded", open ? "true" : "false");
    sidebar_trigger.set_text(open ? "Hide sidebar" : "Show sidebar");
  });
  sidebar_home.on_click([navigate_and_focus] { navigate_and_focus(Overview); });
  sidebar_releases.on_click([navigate_and_focus] { navigate_and_focus(Releases); });
  element(box, "breadcrumb-workspace-home").on_click([navigate_and_focus] { navigate_and_focus(Overview); });
  element(box, "breadcrumb-workspace-releases").on_click([navigate_and_focus] { navigate_and_focus(Releases); });
  element(box, "open-workspace-version").on_click([navigate_and_focus] { navigate_and_focus(Version); });
  navigate(Overview);

  return [&box, &menu, &menu_links, &menu_trigger, menu_items, set_menu_open](Element &target, const Event &event) {
    if (menu_links.has_attribute("hidden") || &target != event.target) return;
    if (!is_inside(target, menu)) {
      if (event.type == EventType::MouseDown || event.type == EventType::MouseUp ||
          (event.type == EventType::KeyUp && event.key == KeyCode::Tab)) {
        set_menu_open(false);
      }
      return;
    }
    if (!unmodified_key_down(event)) return;
    if (event.key == KeyCode::Escape) {
      set_menu_open(false);
      box.set_focus(&menu_trigger);
    } else if (event.key == KeyCode::Down || event.key == KeyCode::Up) {
      const auto found = std::find(menu_items.begin(), menu_items.end(), &target);
      const auto index = static_cast<std::size_t>(found - menu_items.begin());
      const auto count = menu_items.size();
      if (found == menu_items.end()) box.set_focus(event.key == KeyCode::Down ? menu_items.front() : menu_items.back());
      else box.set_focus(menu_items[(index + (event.key == KeyCode::Down ? 1 : count - 1)) % count]);
    }
  };
}

void connect_preview_verification(Box &box) {
  constexpr std::string_view sample_code = "246810";
  auto &input_host = element(box, "preview-code");
  auto &input = *input_host.widget_as<PreviewCodeInput>();
  auto &verify = element(box, "verify-preview-code");
  auto &item = element(box, "verification-item");
  auto &message = element(box, "verification-status");
  auto &spinner_host = element(box, "verification-spinner");
  auto &spinner = *spinner_host.widget_as<PreviewCheckSpinner>();

  const auto show_result = [&](const char *state, const char *text) {
    item.set_attribute("data-state", state);
    message.set_text(text);
  };
  const auto show_error = [&, show_result](const char *text) {
    input_host.set_attribute("aria-invalid", "true");
    show_result("error", text);
    if (box.focused_element() == &verify || box.focused_element() == &input_host) {
      box.set_focus(&input_host);
      input.select_all();
    }
  };

  const auto submit = [&, sample_code, show_result, show_error] {
    if (spinner.is_spinning()) return;
    if (input.text().size() != PreviewCodeInput::length) {
      show_error("Enter all six digits.");
      return;
    }
    input_host.remove_attribute("aria-invalid");
    const bool matches = input.text() == sample_code;
    if (box.focused_element() == &verify) box.set_focus(&input_host);
    input.set_readonly(true);
    set_button_disabled(verify, true);
    set_hidden(spinner_host, false);
    show_result("checking", "Checking the sample code…");
    spinner.begin([&, show_result, show_error, matches] {
      input.set_readonly(false);
      set_button_disabled(verify, false);
      set_hidden(spinner_host, true);
      if (matches) show_result("success", "Sample code verified.");
      else show_error("Code did not match. Try 246810.");
    });
  };
  verify.on_click(submit);
  input.set_submit_callback([submit](const std::string &) { submit(); });
  input.set_change_callback([&input_host, show_result](const std::string &) {
    input_host.remove_attribute("aria-invalid");
    show_result("idle", "Waiting for verification.");
  });
}

void connect_release_discussion(Box &box) {
  auto &viewport = element(box, "discussion-viewport");
  auto &scroller = *viewport.widget_as<DiscussionViewport>();
  auto &add = element(box, "add-discussion-update");
  auto &jump = element(box, "jump-discussion-latest");
  auto &status = element(box, "discussion-status");
  auto &report = element(box, "discussion-report");
  auto &preview = element(box, "toggle-discussion-report");
  const std::array updates{&element(box, "discussion-update-one"), &element(box, "discussion-update-two"),
                           &element(box, "discussion-update-three")};
  struct Progress {
    std::size_t added = 0;
    std::size_t unread = 0;
  };
  const auto progress = std::make_shared<Progress>();

  const auto at_latest = [&viewport] { return viewport.max_scroll_y() - viewport.scroll_y() <= 1; };
  const auto sync_scroll_state = [&, progress, at_latest] {
    const bool latest = at_latest();
    if (latest) progress->unread = 0;
    if (jump.has_state("disabled") != latest) set_button_disabled(jump, latest);
    if (progress->unread == 0) status.set_text("");
    else status.set_text(std::to_string(progress->unread) + (progress->unread == 1 ? " unread update" : " unread updates"));
  };
  scroller.on_layout(sync_scroll_state);
  viewport.on_scroll([&scroller, at_latest, sync_scroll_state](float, float) {
    if (!at_latest()) scroller.cancel_scheduled_scroll();
    sync_scroll_state();
  });

  add.on_click([&, updates, progress, at_latest, sync_scroll_state] {
    if (progress->added == updates.size()) return;
    if (at_latest()) scroller.follow_latest();
    else ++progress->unread;
    set_hidden(*updates[progress->added++], false);
    sync_scroll_state();
    if (progress->added == updates.size()) {
      if (box.focused_element() == &add) box.set_focus(&viewport);
      set_button_disabled(add, true);
    }
  });
  jump.on_click([&] {
    box.set_focus(&viewport);
    viewport.set_scroll_offset(0, viewport.max_scroll_y());
  });
  preview.on_click([&] {
    const bool open = report.has_attribute("hidden");
    set_hidden(report, !open);
    preview.set_attribute("aria-expanded", open ? "true" : "false");
    preview.set_attribute("aria-label", open ? "Hide release-checks.txt" : "Preview release-checks.txt");
    preview.set_text(open ? "Hide" : "Preview");
    if (open) scroller.reveal_report(report);
  });
}

Box::EventCallback connect_release_inspector(Box &box) {
  struct TraceStep {
    Element &button;
    const char *state;
    const char *result;
    const char *description;
    const char *log;
  };
  const std::array steps{
      TraceStep{element(box, "trace-dependencies"), "done", "Passed in 2.4 seconds",
                "All pinned dependencies were available in the local cache.", "lockfile unchanged\n3 packages restored from cache"},
      TraceStep{element(box, "trace-package"), "done", "Passed in 8.1 seconds",
                "The dry run assembled the preview archive and generated its manifest.", "archive release-2.4.0.zip\nmanifest generated"},
      TraceStep{element(box, "trace-smoke"), "error", "Failed after 3.3 seconds",
                "The installer opened. The upgrade check could not find its older build fixture.", "installer launch: PASS\nupgrade fixture: MISSING"},
  };
  auto &output = element(box, "trace-output");
  auto &heading = element(box, "trace-output-heading");
  auto &result = element(box, "trace-output-result");
  auto &description = element(box, "trace-output-description");
  auto &log = element(box, "trace-output-log");

  const auto show_step = [&, steps](std::size_t index) {
    const auto &step = steps[index];
    for (const auto &candidate : steps) {
      if (&candidate.button == &step.button) candidate.button.set_attribute("aria-current", "true");
      else candidate.button.remove_attribute("aria-current");
    }
    heading.set_text(step.button.text());
    result.set_text(step.result);
    description.set_text(step.description);
    log.set_text(step.log);
    output.set_attribute("data-state", step.state);
    output.set_scroll_offset(0, 0);
  };
  for (std::size_t index = 0; index < steps.size(); ++index) {
    steps[index].button.on_click([show_step, index] { show_step(index); });
  }
  show_step(0);

  auto &anchor = element(box, "trace-owner");
  auto &trigger = element(box, "trace-owner-trigger");
  auto &preview = element(box, "trace-owner-preview");
  auto &viewport = element(box, "gallery-scroll");
  struct PreviewState {
    bool pointed = false;
    bool focused = false;
    bool pinned = false;
    bool dismissed = false;
    bool non_primary_press = false;
  };
  const auto state = std::make_shared<PreviewState>();
  const auto sync_preview = [&, state] {
    const bool open = !state->dismissed && (state->pointed || state->focused || state->pinned);
    if (open == !preview.has_attribute("hidden")) return;
    if (open) {
      const float above = anchor.absolute_y() - viewport.absolute_y();
      const float below = viewport.height() - above - anchor.height();
      preview.set_attribute("data-side", below < 110 && above > below ? "above" : "below");
    }
    trigger.set_attribute("aria-expanded", open ? "true" : "false");
    set_hidden(preview, !open);
  };
  trigger.widget_as<TraceOwnerTrigger>()->on_focus([state, sync_preview](bool focused) {
    state->focused = focused;
    if (focused) state->dismissed = false;
    sync_preview();
  });
  trigger.on_click([state, sync_preview] {
    if (state->non_primary_press) return;
    state->pinned = !state->pinned;
    state->dismissed = !state->pinned;
    sync_preview();
  });

  return [&anchor, &preview, state, sync_preview](Element &target, const Event &event) {
    if (&target != event.target) return;
    if (event.type == EventType::MouseDown) state->non_primary_press = event.button != MouseButton::Left;
    if (event.type == EventType::MouseUp || event.type == EventType::KeyDown) state->non_primary_press = false;
    const bool inside = is_inside(target, anchor);
    if (event.type == EventType::MouseMove && state->pointed != inside) {
      state->pointed = inside;
      if (inside) state->dismissed = false;
      sync_preview();
    }
    if (preview.has_attribute("hidden")) return;
    const bool escape = unmodified_key_down(event) && event.key == KeyCode::Escape;
    if (escape || event.type == EventType::MouseWheel || (event.type == EventType::MouseDown && !inside)) {
      state->pinned = false;
      state->dismissed = true;
      sync_preview();
    }
  };
}

Box::EventCallback connect_release_checklist(Box &box) {
  auto &checklist = element(box, "release-checklist");
  auto &combo = element(box, "checklist-combobox");
  auto &field = element(box, "checklist-platform");
  auto &input = *field.widget_as<PlatformComboboxInput>();
  auto &toggle = element(box, "checklist-platform-toggle");
  auto &popup = element(box, "checklist-platform-popup");
  auto &empty = element(box, "checklist-platform-empty");
  auto &platform_error = element(box, "checklist-platform-error");
  auto &viewport = element(box, "gallery-scroll");
  const std::array options{&element(box, "platform-windows-x64"), &element(box, "platform-windows-arm"),
                           &element(box, "platform-macos"), &element(box, "platform-linux")};

  struct ChecklistState {
    Element *selected = nullptr;
    Element *active = nullptr;
    std::vector<Element *> matches;
    std::size_t step = 0;
  };
  const auto state = std::make_shared<ChecklistState>();

  const auto highlight = [&field, state](Element *option) {
    if (state->active) state->active->set_attribute("aria-selected", "false");
    state->active = option;
    if (option) {
      option->set_attribute("aria-selected", "true");
      field.set_attribute("aria-activedescendant", option->id());
    } else {
      field.remove_attribute("aria-activedescendant");
    }
  };
  const auto set_open = [&field, &toggle, &popup, highlight](bool open) {
    field.set_attribute("aria-expanded", open ? "true" : "false");
    toggle.set_attribute("aria-expanded", open ? "true" : "false");
    set_hidden(popup, !open);
    if (!open) highlight(nullptr);
  };
  const auto show_options = [&, options, state, set_open, highlight](std::string_view query) {
    state->matches.clear();
    for (auto *option : options) {
      const bool matches = contains_ignore_case(option->text(), query);
      set_hidden(*option, !matches);
      if (matches) state->matches.push_back(option);
    }
    set_hidden(empty, !state->matches.empty());
    const auto rows = std::max<std::size_t>(1, state->matches.size());
    const float height = static_cast<float>(34 * rows + 10);
    const float above = combo.absolute_y() - viewport.absolute_y();
    const float below = viewport.height() - above - combo.height();
    popup.set_custom_property("--platform-popup-height", std::to_string(height) + "px");
    popup.set_attribute("data-side", below < height + 4 && above > below ? "above" : "below");
    highlight(query.empty() ? state->selected : nullptr);
    set_open(true);
  };
  const auto clear_platform_error = [&field, &platform_error] {
    field.remove_attribute("aria-invalid");
    field.remove_attribute("aria-describedby");
    set_hidden(platform_error, true);
  };
  const auto select = [&, state, set_open, clear_platform_error](Element &option) {
    state->selected = &option;
    input.set_text(option.text());
    set_open(false);
    clear_platform_error();
    box.set_focus(&field);
  };
  input.on_layout([&box, &combo, &popup, set_open] {
    auto *focused = box.focused_element();
    if (!popup.has_attribute("hidden") && (!focused || !is_inside(*focused, combo))) set_open(false);
  });

  for (auto *option : options) {
    option->on_click([option, select] { select(*option); });
  }
  toggle.on_click([&box, &field, &popup, show_options, set_open] {
    if (popup.has_attribute("hidden")) {
      box.set_focus(&field);
      show_options("");
    } else {
      set_open(false);
      box.set_focus(&field);
    }
  });
  input.add_edit_observer([state, show_options, clear_platform_error](const std::string &query) {
    state->selected = nullptr;
    clear_platform_error();
    show_options(query);
  });
  input.on_navigation([&, state, show_options, set_open, highlight, select](KeyCode key) {
    const bool open = !popup.has_attribute("hidden");
    if (key == KeyCode::Down || key == KeyCode::Up) {
      if (!open) show_options(state->selected ? std::string_view{} : input.text());
      const auto &matches = state->matches;
      if (matches.empty()) return true;
      const auto active = std::find(matches.begin(), matches.end(), state->active);
      const auto index = static_cast<std::size_t>(active - matches.begin());
      if (active == matches.end()) highlight(key == KeyCode::Down ? matches.front() : matches.back());
      else highlight(matches[(index + (key == KeyCode::Down ? 1 : matches.size() - 1)) % matches.size()]);
      return true;
    }
    if (open && (key == KeyCode::Enter || key == KeyCode::KeypadEnter)) {
      if (state->active) select(*state->active);
      else if (state->matches.size() == 1) select(*state->matches.front());
      return true;
    }
    if (open && key == KeyCode::Escape) {
      set_open(false);
      return true;
    }
    return false;
  });

  auto &progress = element(box, "checklist-progress");
  auto &actions = element(box, "checklist-actions");
  auto &previous = element(box, "checklist-previous");
  auto &skip = element(box, "checklist-skip");
  auto &next = element(box, "checklist-next");
  auto &checks_error = element(box, "checklist-checks-error");
  auto &note = *element(box, "checklist-note").widget_as<TextAreaWidget>();
  auto &summary_platform = element(box, "checklist-summary-platform");
  auto &summary_checks = element(box, "checklist-summary-checks");
  auto &summary_note = element(box, "checklist-summary-note");
  const std::array steps{&element(box, "checklist-platform-step"), &element(box, "checklist-checks-step"),
                         &element(box, "checklist-note-step"), &element(box, "checklist-complete")};
  const std::array headings{&element(box, "checklist-platform-heading"), &element(box, "checklist-checks-heading"),
                            &element(box, "checklist-note-heading"), &element(box, "checklist-complete-heading")};
  const std::array checks{element(box, "checklist-install").widget_as<CheckboxWidget>(),
                          element(box, "checklist-upgrade").widget_as<CheckboxWidget>(),
                          element(box, "checklist-launch").widget_as<CheckboxWidget>()};
  const auto show_step = [&, steps, headings, state, set_open](std::size_t step, bool focus = true) {
    const auto summary = steps.size() - 1;
    state->step = step;
    set_open(false);
    for (std::size_t index = 0; index < steps.size(); ++index) set_hidden(*steps[index], index != step);
    set_hidden(actions, step == summary);
    set_hidden(progress, step == summary);
    set_hidden(skip, step != 1);
    set_button_disabled(previous, step == 0);
    if (step != summary) {
      progress.set_text("Question " + std::to_string(step + 1) + " of " + std::to_string(summary));
      next.set_text(step + 1 == summary ? "Show summary" : "Next");
    }
    if (focus) box.set_focus(headings[step]);
  };
  for (auto *check : checks) {
    check->set_change_callback([&checks_error](bool) { set_hidden(checks_error, true); });
  }
  previous.on_click([state, show_step] { if (state->step > 0) show_step(state->step - 1); });
  skip.on_click([checks, &checks_error, show_step] {
    for (auto *check : checks) check->set_checked(false);
    set_hidden(checks_error, true);
    show_step(2);
  });
  next.on_click([&, state, checks, show_step, set_open] {
    if (state->step == 0 && !state->selected) {
      field.set_attribute("aria-invalid", "true");
      field.set_attribute("aria-describedby", "checklist-platform-error");
      set_hidden(platform_error, false);
      set_open(false);
      box.set_focus(&field);
      return;
    }
    if (state->step == 1 && std::none_of(checks.begin(), checks.end(), [](const auto *check) { return check->is_checked(); })) {
      set_hidden(checks_error, false);
      return;
    }
    if (state->step == 2) {
      std::string passed;
      for (const auto *check : checks) {
        if (!check->is_checked()) continue;
        if (!passed.empty()) passed += ", ";
        passed += check->label();
      }
      summary_platform.set_text("Platform: " + state->selected->text());
      summary_checks.set_text(passed.empty() ? "Checks skipped." : "Checks passed: " + passed);
      summary_note.set_text(note.text());
      set_hidden(summary_note, note.text().empty());
    }
    show_step(state->step + 1);
  });
  element(box, "checklist-edit").on_click([show_step] { show_step(0); });
  auto &direction = *element(box, "checklist-direction").widget_as<SelectWidget>();
  direction.set_change_callback([&checklist, set_open](int, const std::string &value) {
    set_open(false);
    checklist.set_attribute("dir", value);
  });
  show_step(0, false);

  return [&combo, &popup, set_open](Element &target, const Event &event) {
    if (&target != event.target || popup.has_attribute("hidden")) return;
    const bool outside_click = event.type == EventType::MouseDown && !is_inside(target, combo);
    const bool focus_left = event.type == EventType::KeyUp && event.key == KeyCode::Tab && !is_inside(target, combo);
    if (outside_click || focus_left || event.type == EventType::MouseWheel) set_open(false);
  };
}

void connect(Box &box) {
  connect_release_history(box);
  connect_preview_verification(box);
  connect_release_discussion(box);

  auto &commands = element(box, "gallery-code-text");
  commands.set_text(R"powershell(slate run --preset release-mingw `
  --target shadcn_gallery

slate test --preset release-mingw `
  --target test_shadcn_gallery)powershell");
  auto &code_status = element(box, "gallery-code-status");
  element(box, "copy-gallery-code").on_click([&] { copy_text(box, code_status, commands.text()); });

  auto &tabs = *element(box, "release-tabs").widget_as<TabsWidget>();
  tabs.set_tab_page("overview-tab", &element(box, "overview-panel"));
  tabs.set_tab_page("activity-tab", &element(box, "activity-panel"));

  auto &targets = box.bindings().targets();
  targets.bind_attribute(element(box, "shadcn-gallery"), "data-section", "section");
  targets.bind_attribute(element(box, "show-foundations"), "aria-current", "foundations_current");
  targets.bind_attribute(element(box, "show-forms"), "aria-current", "forms_current");
  targets.bind_attribute(element(box, "show-overlays"), "aria-current", "overlays_current");
  targets.bind_attribute(element(box, "theme-toggle"), "aria-pressed", "dark", "true", "false");
  targets.bind_attribute(element(box, "toggle-details"), "aria-expanded", "details", "true", "false");

  auto &scroll = element(box, "gallery-scroll");
  for (const char *id : {"show-foundations", "show-forms", "show-overlays"}) {
    auto &button = element(box, id);
    button.on_click([&scroll, &button] {
      const auto *current = button.attribute("aria-current");
      if (!current || *current != "page") {
        scroll.set_scroll_offset(0, 0);
      }
    });
  }

  const std::array handlers{connect_release_overlays(box), connect_artifact_actions(box), connect_formatting(box), connect_release_date(box),
                            connect_release_checklist(box), connect_release_inspector(box), connect_popover(box),
                            connect_command(box), connect_release_metrics(box), connect_typography(box),
                            connect_workspace_navigation(box)};
  box.set_event_callback([handlers](Element &current, const Event &event) {
    for (const auto &handle : handlers) handle(current, event);
  });

  auto &status = element(box, "copy-status");
  element(box, "shortcut-trigger").on_click([&] {
    copy_text(box, status, element(box, "project-preview").text());
  });
}

void register_release_charts(WidgetRegistry &registry) {
  std::string error;
  gChart::Option parsed_dl, parsed_dur;
  if (!gChart::parse_option(R"json({
    "xAxis": { "type": "category", "data": ["W1", "W2", "W3", "W4"] },
    "yAxis": { "type": "value" },
    "series": [{ "type": "bar", "data": [24, 38, 46, 66] }]
  })json", parsed_dl, error)) {
    throw std::runtime_error("Cannot parse the downloads chart: " + error);
  }
  if (!gChart::parse_option(R"json({
    "xAxis": { "type": "category", "data": ["W1", "W2", "W3", "W4"] },
    "yAxis": { "type": "value" },
    "series": [{ "type": "line", "data": [18, 15, 16, 12] }]
  })json", parsed_dur, error)) {
    throw std::runtime_error("Cannot parse the build duration chart: " + error);
  }
  const auto downloads = std::make_shared<gChart::Option>(std::move(parsed_dl));
  const auto duration = std::make_shared<gChart::Option>(std::move(parsed_dur));

  if (const auto registration = gChart::api::register_chart_widget(registry, [downloads, duration](std::string_view spec) {
        if (spec == "downloads") return downloads;
        return spec == "duration" ? duration : nullptr;
      })) {
    throw std::runtime_error(registration.message);
  }
}

} // namespace

void check(const GCanvasWindowHostResult &result) {
  if (result) return;
  std::string message = result.error.message + " " + result.error.application_error.message;
  for (const auto &diagnostic : result.error.application_error.css_diagnostics) {
    message += "\n" + diagnostic.selector + " " + diagnostic.property + " " + diagnostic.message;
  }
  throw std::runtime_error(message);
}

std::unique_ptr<GCanvasWindowHost> open(const std::filesystem::path &assets, int width, bool visible) {
  ToadControllerOptions toad;
  toad.execution_mode = ToadExecutionMode::Interpreter;
  auto registry = WidgetRegistry::builtins();
  if (const auto error = registry.register_widget("command-input", [](const UiNodeDefinition &) {
        return std::make_unique<CommandInput>();
      }, UiContentModel::Empty)) {
    throw std::runtime_error(error.message);
  }
  if (const auto error = registry.register_widget("platform-combobox-input", [](const UiNodeDefinition &) {
        return std::make_unique<PlatformComboboxInput>();
      }, UiContentModel::Empty)) {
    throw std::runtime_error(error.message);
  }
  if (const auto error = registry.register_widget("preview-code-input", [](const UiNodeDefinition &) {
        return std::make_unique<PreviewCodeInput>();
      }, UiContentModel::Empty)) {
    throw std::runtime_error(error.message);
  }
  if (const auto error = registry.register_widget("preview-check-spinner", [](const UiNodeDefinition &) {
        return std::make_unique<PreviewCheckSpinner>();
      }, UiContentModel::Empty)) {
    throw std::runtime_error(error.message);
  }
  if (const auto error = registry.register_widget("discussion-viewport", [](const UiNodeDefinition &) {
        return std::make_unique<DiscussionViewport>();
      }, UiContentModel::Children)) {
    throw std::runtime_error(error.message);
  }
  if (const auto error = registry.register_widget("artifact-menu-popup", [](const UiNodeDefinition &) {
        return std::make_unique<ArtifactMenuPopup>();
      }, UiContentModel::Children)) {
    throw std::runtime_error(error.message);
  }
  if (const auto error = registry.register_widget("trace-divider", [](const UiNodeDefinition &) {
        return std::make_unique<TraceDivider>();
      }, UiContentModel::Empty)) {
    throw std::runtime_error(error.message);
  }
  if (const auto error = registry.register_widget("trace-owner-trigger", [](const UiNodeDefinition &) {
        return std::make_unique<TraceOwnerTrigger>();
      }, UiContentModel::Text)) {
    throw std::runtime_error(error.message);
  }
  register_release_charts(registry);
  DesktopApplicationBuilder builder;
  builder.xml_entry(read_asset(assets / "shadcn-gallery.xml"))
      .widget_registry(std::move(registry))
      .native_styles(shadcn_styles()).native_styles(read_asset(assets / "shadcn-gallery.styles.json"))
      .script(read_asset(assets / "shadcn-gallery.toad"), make_toad_desktop_module_factory(toad), "shadcn-gallery")
      .binding_input_string("section", "foundations")
      .binding_input_string("foundations_current", "page")
      .binding_input_string("forms_current", "false")
      .binding_input_string("overlays_current", "false")
      .binding_input_bool("dark", false)
      .binding_input_bool("details", false)
      .binding_input_string("theme_action", "Dark")
      .binding_input_string("example_status", "Ready to run.")
      .binding_input_string("project", "Release workspace")
      .binding_input_string("channel", "Preview");

  GCanvasWindowHostConfig config;
  config.window.title = "gUIkits shadcn/ui Gallery";
  config.window.width = width;
  config.window.height = 780;
  config.window.visible = visible;
  config.window.backend = gcanvas::Backend::Vulkan;
  config.frame_mode = GCanvasWindowHostFrameMode::Continuous;
  auto built = GCanvasWindowHost::create(config, std::move(builder));
  if (!built) {
    std::string message = built.error.message + " " + built.error.application_error.message;
    for (const auto &diagnostic : built.error.application_error.css_diagnostics)
      message += "\n" + diagnostic.selector + " " + diagnostic.property + " " + diagnostic.message;
    throw std::runtime_error(message);
  }
  auto &box = built.host->application().box();
  const auto font = assets / "studio-code-sc.otf";
  if (!box.register_font("monospace", font.string())) {
    throw std::runtime_error("Cannot register monospace font " + font.string());
  }
  connect(box);
  return std::move(built.host);
}

} // namespace shadcn_gallery
