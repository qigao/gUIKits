/*
 * gUIkits - AccordionWidget
 *
 * Collapsible sections - 使用 RenderCommandList 渲染
 */

#ifndef GUIKITS_ACCORDION_WIDGET_H
#define GUIKITS_ACCORDION_WIDGET_H

#include <gUIkits/export.h>

#include <gUIkits/core/widget.h>
#include <gUIkits/motion/timeline.h>
#include <gUIkits/render_command.h>
#include <string>
#include <vector>
#include <functional>

namespace gUIkits {

class GUIKITS_API AccordionWidget : public Widget {
public:
  struct Section {
    std::string title;
    std::string id;
    bool expanded = false;
    float content_height = 0;
  };

  AccordionWidget();

  void emit_render_commands(const Element& elem, RenderCommandList& commands) override;
  bool handle_event(const Event& event, Element& elem) override;
  void update(float delta_ms, Element& elem) override;
  bool needs_frame_update(const Element&) const override;
  const char* type_name() const override { return "AccordionWidget"; }

  void add_section(const std::string& title, const std::string& id, float content_height = 100.0f);
  void remove_section(const std::string& id);
  void clear_sections();

  void expand(const std::string& id);
  void collapse(const std::string& id);
  void toggle(const std::string& id);
  bool is_expanded(const std::string& id) const;

  bool allow_multiple() const { return allow_multiple_; }
  void set_allow_multiple(bool allow) { allow_multiple_ = allow; }

  using ChangeCallback = std::function<void(const std::string& id, bool expanded)>;
  void set_change_callback(ChangeCallback cb) { on_change_ = std::move(cb); }

private:
  void build_semantic_tree() override;
  void sync_host_semantics() override;
  void changed();
  float panel_height(size_t i) const;
  void set_expanded(const std::string& id, bool expanded);
  void render_arrow(RenderCommandList& commands, float x, float y, bool expanded);
  struct Reveal {
    motion::Transition timing;
    float from = 0;
    float value = 0;
  };
  std::vector<Reveal> reveals_;
  std::vector<Section> sections_;
  bool allow_multiple_ = false;
  ChangeCallback on_change_;
};

} // namespace gUIkits

#endif // GUIKITS_ACCORDION_WIDGET_H
