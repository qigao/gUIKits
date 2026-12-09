#pragma once

#include "editor/editor_commands.h"
#include "editor/editor_events.h"
#include "editor/editor_state.h"
#include "editor/editor_view_state.h"
#include "editor/services/highlight/highlight_service.h"
#include "editor/services/save_service.h"

#include <flexUI/clipboard.h>
#include <flexUI/widget.h>
#include <flexUI/widget_registry.h>

#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>

namespace flexUI {
class Box;
}

namespace ned {

struct Document {
  Document(flexUI::clipboard::Port clipboard, const std::filesystem::path& queries,
           const std::string& text = {}, std::string language_id = {},
           std::string file_path = {});

  static std::shared_ptr<Document> open_file(flexUI::clipboard::Port clipboard,
      const std::filesystem::path& queries, const std::filesystem::path& path,
      std::string& error);

  EditorState state;
  EditorEvents events;
  EditorOperations operations{state};
  EditorViewState view{state};
  EditorHighlight highlight;
  EditorSave save{state, events};
  ProjectUndo undo;
  EditorCommands commands;
  bool read_only = false;
  float scroll_x = 0;
  float scroll_y = 0;
};

class EditorWidget final : public flexUI::Widget {
public:
  // Load a fresh document on the FlexUI owner thread after mounting the widget.
  void set_text(const std::string& text, std::string language_id = {},
                const std::filesystem::path& queries = {});
  bool open_file(const std::filesystem::path& path, const std::filesystem::path& queries = {});
  bool save_file();
  std::string text() const;
  const Document* document() const { return document_.get(); }

  void set_document(std::shared_ptr<Document> document);
  void set_marked_line(int row);
  void set_tab_indents(bool enabled) { tab_indents_ = enabled; }
  void set_shortcut(std::function<bool(const flexUI::Event&)> shortcut);
  void set_error_handler(std::function<void(const std::string&)> handler);
  const char* type_name() const override { return "NedEditor"; }
  bool wants_text_input() const override { return document_ && !document_->read_only; }
  bool wants_mouse_capture() const override { return dragging_; }
  void get_caret_rect(const flexUI::Element&, float& x, float& y, float& w,
                      float& h) const override;
  void emit_render_commands(const flexUI::Element&, flexUI::RenderCommandList&) override;
  bool handle_event(const flexUI::Event&, flexUI::Element&) override;
  void update(float delta_ms, flexUI::Element&) override;

private:
  void sync_host_semantics() override;
  flexUI::clipboard::Port clipboard_port() const;
  bool handle_key(const flexUI::Event&, const flexUI::Element&);
  void select_at(const flexUI::Event&, const flexUI::Element&, bool extend);
  void reveal(const flexUI::Element&);
  void scroll(const flexUI::Element&, float x, float y);
  float line_height(const flexUI::Element&) const;
  float glyph_width(const flexUI::Element&) const;

  std::shared_ptr<Document> document_;
  std::function<bool(const flexUI::Event&)> shortcut_;
  std::function<void(const std::string&)> error_handler_;
  std::string composition_;
  std::uint64_t highlight_generation_ = 0;
  int marked_line_ = -1;
  float blink_ms_ = 0;
  bool dragging_ = false;
  bool tab_indents_ = false;
};

flexUI::WidgetRegistryError register_editor_widget(flexUI::WidgetRegistry& registry);
bool register_editor_font(flexUI::Box& box, const std::filesystem::path& font);

} // namespace ned
