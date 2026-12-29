#pragma once

#include <gUIkits/export.h>

#include <gUIkits/components/desktop_commands.h>
#include <gUIkits/components/desktop_control.h>
#include <gUIkits/components/menu_widget.h>

namespace gUIkits {

// The same item model supports buttons, menu headings and movable toolbar bands.
class GUIKITS_API CommandBarWidget : public DesktopControl {
public:
  struct Item {
    std::string command;
    std::string label;
    std::vector<std::string> menu; // Empty IDs within a popup are separators.
    static Item button(std::string id) { return {std::move(id), {}, {}}; }
    static Item separator() { return {}; }
    static Item popup(std::string title, std::vector<std::string> ids) {
      return {{}, std::move(title), std::move(ids)};
    }
  };
  struct Band {
    std::string id;
    std::vector<Item> items;
    float width = 0; // Preferred width, at least the total item width.
  };

  // In child mode CSS lays out actual buttons. Each button's element ID names
  // its command. Keep normal button hit testing, focus, icons and tooltips.
  struct ChildControls {};
  CommandBarWidget(ChildControls, std::shared_ptr<DesktopCommands> commands)
      : CommandBarWidget(std::move(commands), Kind::Toolbar, {}) {}
  explicit CommandBarWidget(std::shared_ptr<DesktopCommands> commands,
                            std::vector<Item> items = {});
  CommandBarWidget(const CommandBarWidget&) = delete;
  CommandBarWidget& operator=(const CommandBarWidget&) = delete;
  const char* type_name() const override { return "CommandBarWidget"; }
  DesktopCommands& commands() const { return *commands_; }
  bool measure_intrinsic_size(const Element&, float, float, float&, float&) const override;
  void emit_render_commands(const Element&, RenderCommandList&) override;
  void emit_overlay_commands(const Element&, RenderCommandList&) override;
  bool handle_event(const Event&, Element&) override;
  bool needs_frame_update(const Element& elem) const override {
    return highlight_.active() || popup_.needs_frame_update(elem);
  }
  void update(float, Element&) override;
  bool has_overlay() const override { return popup_.is_visible(); }
  bool wants_mouse_capture() const override;
  void sync_host_semantics_for_layout(Element&) override;

protected:
  enum class Kind { Toolbar, MenuBar, ReBar };
  CommandBarWidget(std::shared_ptr<DesktopCommands>, Kind, std::vector<Band>);
  bool insert_band(Band);
  bool reorder(size_t from, size_t to);
  bool resize(size_t index, float width);
  void invalidate_layout();
  void reset();
  std::vector<Band> bands_;

private:
  struct Slot { const Item* item; float x, width; };
  struct Span { float left, right; };
  struct Layout { std::vector<Slot> slots; std::vector<Span> spans; float width = 0; };
  Layout layout(const Element&) const;
  const Layout& hit_layout(const Element&);
  const std::string& label(const Item&) const;
  bool enabled(const Item&) const;
  void sync_host_semantics() override;
  void changed(const std::string& id, bool label_changed);
  void close();
  void open(Element&, const Slot&, int index, int step);
  void refresh_popup(const Element&, const Slot&);
  void navigate_popup(int step);
  void invoke_popup(int index);
  bool key_down(const Event&, Element&, const Layout&);

  bool uses_children() const { return kind_ != Kind::ReBar && bands_.empty(); }
  bool navigate_children(const Event&, Element&);
  Kind kind_;
  std::optional<Layout> hit_layout_;
  std::shared_ptr<DesktopCommands> commands_;
  DesktopCommands::Subscription subscription_;
  MenuWidget popup_;
  detail::WidgetTransition highlight_;
  int hover_ = -1, cursor_ = -1, pressed_ = -1, open_ = -1;
  int drag_ = -1;
  bool resizing_ = false;
  float start_x_ = 0, start_width_ = 0;
};

class GUIKITS_API MenuBarWidget final : public CommandBarWidget {
public:
  MenuBarWidget(ChildControls, std::shared_ptr<DesktopCommands> commands)
      : CommandBarWidget(std::move(commands), Kind::MenuBar, {}) {}
  MenuBarWidget(std::shared_ptr<DesktopCommands> commands, std::vector<Item> menus)
      : CommandBarWidget(std::move(commands), Kind::MenuBar, {{"", std::move(menus)}}) {}
  const char* type_name() const override;
};

class GUIKITS_API ReBarWidget final : public CommandBarWidget {
public:
  explicit ReBarWidget(std::shared_ptr<DesktopCommands> commands)
      : CommandBarWidget(std::move(commands), Kind::ReBar, {}) {}
  const char* type_name() const override;
  const std::vector<Band>& bands() const { return bands_; }
  bool add_band(Band band) { return insert_band(std::move(band)); }
  bool move_band(size_t from, size_t to) { return reorder(from, to); }
  // Transfer to another row sharing the same command scope.
  bool dock_band(size_t index, ReBarWidget& destination);
  bool resize_band(size_t index, float width) { return resize(index, width); }
};

} // namespace gUIkits
