#include "editor_widget.h"
#include "editor/util/editor_text_utils.h"
#include "files/document_file.h"

#include <flexUI/box.h>
#include <flexUI/computed_style.h>
#include <flexUI/detail/css_render_transform.h>
#include <flexUI/render_command.h>
#include <flexUI/text_layout.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <exception>
#include <string_view>
#include <utility>

namespace ned {
namespace {

constexpr float gutter_width = 58;
constexpr float inset = 10;
constexpr auto code_font = "NedMono";

float font_size(const flexUI::Element& element) {
  return element.computed_style ? element.computed_style->font_size : 15.0f;
}

class TextColumns {
public:
  TextColumns(const flexUI::Element& element, float cell) : element_(element), cell_(cell) {}

  int visual_column(std::string_view line, int offset) const {
    int column = 0;
    line = line.substr(0, static_cast<std::size_t>(offset));
    for (std::size_t i = 0; i < line.size();) {
      const auto end = next_character(line, i);
      column += width_in_columns(line.substr(i, end - i), column);
      i = end;
    }
    return column;
  }

  int byte_column(std::string_view line, float target) const {
    int column = 0;
    std::size_t i = 0;
    while (i < line.size()) {
      const auto end = next_character(line, i);
      const int next = column + width_in_columns(line.substr(i, end - i), column);
      if (target < (column + next) * 0.5f) break;
      column = next;
      i = end;
    }
    return static_cast<int>(i);
  }

  std::string expand_tabs(std::string_view bytes, int& column) const {
    std::string text;
    for (std::size_t i = 0; i < bytes.size();) {
      const auto end = next_character(bytes, i);
      const auto glyph = bytes.substr(i, end - i);
      const int width = width_in_columns(glyph, column);
      if (glyph.front() == '\t') text.append(width, ' ');
      else text.append(glyph);
      column += width;
      i = end;
    }
    return text;
  }

private:
  const flexUI::Element& element_;
  float cell_;

  static std::size_t next_character(std::string_view text, std::size_t offset) {
    while (++offset < text.size() && (static_cast<unsigned char>(text[offset]) & 0xc0) == 0x80) {}
    return offset;
  }

  int width_in_columns(std::string_view glyph, int column) const {
    if (glyph.front() == '\t') return EditorUtils::kTabSize - column % EditorUtils::kTabSize;
    stun::graphics::TextMetrics metrics{};
    if (glyph.size() > 1 && element_.owner_box_ &&
        element_.owner_box_->measure_text(std::string(glyph), code_font, font_size(element_), false, metrics))
      return std::max(0, static_cast<int>(std::lround(metrics.width / cell_)));
    return 1;
  }
};

bool has_mod(int mods, flexUI::KeyMod mod) {
  return (mods & static_cast<int>(mod)) != 0;
}

bool shortcut_mod(int mods) {
#ifdef __APPLE__
  return has_mod(mods, flexUI::KeyMod::Super);
#else
  return has_mod(mods, flexUI::KeyMod::Control);
#endif
}

void rect(flexUI::RenderCommandList& draw, float x, float y, float w, float h,
          const flexUI::Color& color) {
  if (w > 0 && h > 0)
    draw.draw_rect(x, y, w, h, 0, flexUI::Paint::solid(color), flexUI::Paint::none(), 0);
}

} // namespace

Document::Document(flexUI::clipboard::Port clipboard, const std::filesystem::path& queries,
                   const std::string& text, std::string language_id, std::string file_path)
    : highlight(state, operations, queries),
      commands(state, view, operations, undo, events, save,
               clipboard.available()
                   ? EditorClipboard{[clipboard] { return clipboard.read_text(); },
                                     [clipboard](const std::string& text) { clipboard.write_text(text); }}
                   : EditorClipboard{}) {
  state.setFromString(text);
  state.path = std::move(file_path);
  state.languageId = std::move(language_id);
  highlight.resetForDocument(state.lineCount());
  highlight.highlightContent();
  events.subscribeDidEdit([this](const EditorEvents::DidEdit&) {
    save.onDidEdit();
    highlight.highlightContent();
  });
}

std::shared_ptr<Document> Document::open_file(flexUI::clipboard::Port clipboard,
    const std::filesystem::path& queries, const std::filesystem::path& path,
    std::string& error) {
  std::error_code path_error;
  const auto absolute = std::filesystem::absolute(path, path_error);
  std::string raw;
  bool read_only = false;
  if (path_error || !read_document_file(absolute, raw, &read_only)) {
    error = raw.empty() ? "Cannot open " + path.u8string() : std::move(raw);
    return {};
  }
  const auto name = absolute.u8string();
  auto document = std::make_shared<Document>(clipboard, queries, raw,
      EditorState::languageIdFromPath(name), name);
  document->read_only = read_only;
  return document;
}

flexUI::WidgetRegistryError register_editor_widget(flexUI::WidgetRegistry& registry) {
  return registry.register_widget("ned-editor", [](const auto&) {
    return std::make_unique<EditorWidget>();
  }, flexUI::UiContentModel::Empty);
}

bool register_editor_font(flexUI::Box& box, const std::filesystem::path& font) {
  return box.register_font(code_font, font.u8string());
}

flexUI::clipboard::Port EditorWidget::clipboard_port() const {
  const auto* host = host_element();
  return host && host->owner_box_ ? host->owner_box_->clipboard_port() : flexUI::clipboard::Port{};
}

void EditorWidget::set_text(const std::string& text, std::string language_id,
                            const std::filesystem::path& queries) {
  set_document(std::make_shared<Document>(clipboard_port(), queries, text, std::move(language_id)));
}

bool EditorWidget::open_file(const std::filesystem::path& path, const std::filesystem::path& queries) {
  std::string error;
  auto opened = Document::open_file(clipboard_port(), queries, path, error);
  if (!opened) {
    if (error_handler_) error_handler_(error);
    return false;
  }
  set_document(std::move(opened));
  return true;
}

bool EditorWidget::save_file() {
  const auto document = document_;
  if (!document || document->state.path.empty()) return false;
  document->save.save();
  const bool saved = !document->state.dirty;
  if (!saved && error_handler_)
    error_handler_("Save failed · " + document->state.path);
  return saved;
}

std::string EditorWidget::text() const {
  return document_ ? document_->state.join() : std::string{};
}

void EditorWidget::sync_host_semantics() {
  set_host_attribute("role", "textbox");
  set_host_boolean_attribute("aria-multiline", true);
  set_host_boolean_attribute("aria-readonly", !wants_text_input());
}

void EditorWidget::set_document(std::shared_ptr<Document> document) {
  document_ = std::move(document);
  highlight_generation_ = 0;
  marked_line_ = -1;
  composition_.clear();
  dragging_ = false;
  blink_ms_ = 0;
  if (auto* element = host_element()) {
    sync_host_semantics();
    element->mark_paint_dirty();
  }
}

void EditorWidget::set_marked_line(int row) {
  if (marked_line_ == row) return;
  marked_line_ = row;
  if (auto* element = host_element())
    element->mark_paint_dirty();
}

void EditorWidget::set_shortcut(std::function<bool(const flexUI::Event&)> shortcut) {
  shortcut_ = std::move(shortcut);
}

void EditorWidget::set_error_handler(std::function<void(const std::string&)> handler) {
  error_handler_ = std::move(handler);
}

float EditorWidget::line_height(const flexUI::Element& element) const {
  return std::ceil(element.computed_style
      ? flexUI::resolve_line_height_with_default_multiplier(element.computed_style, 1.55f)
      : font_size(element) * 1.55f);
}

float EditorWidget::glyph_width(const flexUI::Element& element) const {
  stun::graphics::TextMetrics metrics{};
  if (element.owner_box_ && element.owner_box_->measure_text("M", code_font, font_size(element), false, metrics)
      && metrics.width > 0)
    return metrics.width;
  return font_size(element) * 0.6f;
}

void EditorWidget::get_caret_rect(const flexUI::Element& element, float& x, float& y,
                                 float& w, float& h) const {
  x = gutter_width + inset;
  y = 0;
  w = 2;
  h = line_height(element);
  if (!document_) return;
  const auto& view = document_->view;
  const float cell = glyph_width(element);
  const TextColumns columns(element, cell);
  x += cell * columns.visual_column(document_->state.line(view.row), view.column)
       - document_->scroll_x;
  y = view.row * h - document_->scroll_y;
}

void EditorWidget::emit_render_commands(const flexUI::Element& element,
                                        flexUI::RenderCommandList& draw) {
  if (!document_ || element.width() <= gutter_width || element.height() <= 0) return;
  const auto& document = *document_;
  const auto& style = *element.computed_style;
  const auto text = style.get_variable_color("--ned-text", {0.83f, 0.87f, 0.95f, 1});
  const auto muted = style.get_variable_color("--ned-muted", {0.51f, 0.57f, 0.67f, 1});
  const auto accent = style.get_variable_color("--ned-accent", {0.50f, 0.92f, 0.77f, 1});
  const auto select = style.get_variable_color("--ned-selection", {0.19f, 0.36f, 0.42f, 1});
  const auto active = style.get_variable_color("--ned-active-line", {0.12f, 0.16f, 0.21f, 1});
  const auto gutter = style.get_variable_color("--ned-gutter-bg", {0, 0, 0, 0});
  const auto marked = style.get_variable_color("--ned-marked-line", active);
  std::array<flexUI::Color, static_cast<std::size_t>(ThemeSlot::Count)> syntax;
  for (std::size_t i = 0; i < syntax.size(); ++i)
    syntax[i] = style.get_variable_color(std::string("--ned-") + kThemeKeys[i], text);
  const float line = line_height(element);
  const float cell = glyph_width(element);
  const TextColumns columns(element, cell);
  const float width = element.width();
  const float height = element.height();
  const float origin = gutter_width + inset - document.scroll_x;
  const int first = std::max(0, static_cast<int>(document.scroll_y / line));
  const int last = std::min(document.state.lineCount(),
      static_cast<int>((document.scroll_y + height) / line) + 1);

  draw.save();
  draw.clip_rect(0, 0, width, height);
  if (gutter.a > 0)
    rect(draw, 0, 0, gutter_width, height, gutter);
  for (int row = first; row < last; ++row) {
    const float y = row * line - document.scroll_y;
    const bool focused_row = row == document.view.row && element.is_focus();
    if (focused_row)
      rect(draw, 0, y, width, line, active);
    if (row == marked_line_)
      rect(draw, 0, y, gutter_width, line, marked);
    const auto number = std::to_string(row + 1);
    draw.draw_text(number, gutter_width - inset - number.size() * cell,
                   y + (line - font_size(element)) * 0.5f, code_font,
                   font_size(element), false, row == document.view.row || row == marked_line_ ? accent : muted);
  }
  draw.restore();
  draw.save();
  draw.clip_rect(gutter_width, 0, width - gutter_width, height);
  for (int row = first; row < last; ++row) {
    const std::string raw = document.state.line(row);
    const float y = row * line - document.scroll_y;
    for (const Selection& selection : document.view.selections) {
      int from_row, from_col, to_row, to_col;
      selection.getOrdered(from_row, from_col, to_row, to_col);
      if (!selection.empty() && row >= from_row && row <= to_row) {
        const int begin = row == from_row ? columns.visual_column(raw, from_col) : 0;
        const int end = row == to_row ? columns.visual_column(raw, to_col)
                                      : columns.visual_column(raw, static_cast<int>(raw.size())) + 1;
        rect(draw, origin + begin * cell, y, (end - begin) * cell, line, select);
      }
      if (row == selection.headRow && element.is_focus() && blink_ms_ < 700)
        rect(draw, origin + columns.visual_column(raw, selection.headColumn) * cell,
             y + 2, 2, line - 4, accent);
    }
    // Render only the visible byte range, including the first and last partial cells.
    const float from = std::max(0.0f, (gutter_width - origin) / cell - 1.0f);
    int byte = columns.byte_column(raw, from);
    const int end = columns.byte_column(raw, (width - origin) / cell + 1);
    int column = columns.visual_column(raw, byte);
    auto paint_text = [&](int stop, flexUI::Color color) {
      if (stop <= byte) return;
      const float x = origin + column * cell;
      auto content = columns.expand_tabs(std::string_view(raw).substr(byte, stop - byte), column);
      draw.draw_text(std::move(content), x, y + (line - font_size(element)) * 0.5f,
                     code_font, font_size(element), false, color);
      byte = stop;
    };
    for (const auto& span : document.highlight.spansForLine(row)) {
      if (span.start >= end) break;
      paint_text(span.start, text);
      paint_text(std::min(span.end, end), syntax[static_cast<std::size_t>(span.slot)]);
    }
    paint_text(end, text);
  }
  if (!composition_.empty() && element.is_focus()) {
    float x, y, w, h;
    get_caret_rect(element, x, y, w, h);
    draw.draw_text(composition_, x + 3, y + 2, code_font, font_size(element), false, accent);
  }
  draw.restore();
}

void EditorWidget::scroll(const flexUI::Element& element, float x, float y) {
  auto& document = *document_;
  document.scroll_x = std::max(0.0f, x);
  document.scroll_y = std::clamp(y, 0.0f, std::max(0.0f,
      document.state.lineCount() * line_height(element) - element.height()));
}

void EditorWidget::reveal(const flexUI::Element& element) {
  auto& document = *document_;
  float x, y, w, h;
  get_caret_rect(element, x, y, w, h);
  const float delta_x = x < gutter_width + inset ? x - gutter_width - inset
      : std::max(0.0f, x + inset - element.width());
  float delta_y = y < 0 ? y : std::max(0.0f, y + h - element.height());
  if (document.view.centerCursorVertical)
    delta_y = y + h * 0.5f - element.height() * 0.5f;
  scroll(element, document.scroll_x + delta_x, document.scroll_y + delta_y);
  document.view.ensureCursorVisible = {};
  document.view.centerCursorVertical = false;
}

void EditorWidget::select_at(const flexUI::Event& event, const flexUI::Element& element,
                             bool extend) {
  const auto local = flexUI::detail::css_render_to_local(&element, {event.x, event.y});
  const auto& document = *document_;
  const int row = std::clamp(static_cast<int>((local.y + document.scroll_y) / line_height(element)),
                             0, document.state.lineCount() - 1);
  const float cell = glyph_width(element);
  const float column = (local.x - gutter_width - inset + document.scroll_x) / cell;
  document_->commands.setCursor(row, TextColumns(element, cell).byte_column(document.state.line(row), column), extend);
}

bool EditorWidget::handle_key(const flexUI::Event& event, const flexUI::Element& element) {
  using flexUI::KeyCode;
  auto& commands = document_->commands;
  const bool editable = wants_text_input();
  const bool select = has_mod(event.mods, flexUI::KeyMod::Shift);
  const bool mod = shortcut_mod(event.mods);
  const bool alt = has_mod(event.mods, flexUI::KeyMod::Alt);
  if (mod && !alt) {
    switch (event.key) {
    case KeyCode::A: commands.selectAll(); return true;
    case KeyCode::C: commands.copy(); return true;
    case KeyCode::X: if (editable) commands.cut(); return true;
    case KeyCode::V: if (editable) commands.paste(); return true;
    case KeyCode::S:
      if (document_->state.path.empty()) return false;
      save_file();
      return true;
    case KeyCode::Z:
      if (editable) {
        if (select) commands.redo();
        else commands.undo();
      }
      return true;
    case KeyCode::Y: if (editable) commands.redo(); return true;
    default: break;
    }
  }
  switch (event.key) {
  case KeyCode::Left: if (mod) commands.moveWordLeft(select); else commands.moveLeft(select); break;
  case KeyCode::Right: if (mod) commands.moveWordRight(select); else commands.moveRight(select); break;
  case KeyCode::Up: if (alt) commands.addCursorAbove(); else commands.moveUp(select); break;
  case KeyCode::Down: if (alt) commands.addCursorBelow(); else commands.moveDown(select); break;
  case KeyCode::Home: if (mod) commands.moveDocStart(select); else commands.moveLineStart(select); break;
  case KeyCode::End: if (mod) commands.moveDocEnd(select); else commands.moveLineEnd(select); break;
  case KeyCode::PageUp: commands.moveLines(-std::max(1, static_cast<int>(element.height() / line_height(element))), select); break;
  case KeyCode::PageDown: commands.moveLines(std::max(1, static_cast<int>(element.height() / line_height(element))), select); break;
  case KeyCode::Backspace: if (editable) commands.deleteLeft(mod); break;
  case KeyCode::Delete: if (editable) commands.deleteRight(mod); break;
  case KeyCode::Enter: case KeyCode::KeypadEnter: if (editable) commands.insertNewline(); break;
  case KeyCode::Tab:
    if (mod || !editable || !tab_indents_) return false;
    if (select) commands.outdent();
    else commands.indent();
    break;
  case KeyCode::Escape: commands.collapseSelection(); break;
  default: return false;
  }
  return true;
}

bool EditorWidget::handle_event(const flexUI::Event& event, flexUI::Element& element) {
  using flexUI::EventType;
  try {
    if (event.type == EventType::KeyDown && shortcut_ && shortcut_(event)) return true;
    if (!document_) return false;
    switch (event.type) {
    case EventType::FocusOut: dragging_ = false; composition_.clear(); return false;
    case EventType::MouseDown:
      if (event.button != flexUI::MouseButton::Left) return false;
      dragging_ = true;
      select_at(event, element, has_mod(event.mods, flexUI::KeyMod::Shift));
      break;
    case EventType::MouseMove: if (!dragging_) return false; select_at(event, element, true); break;
    case EventType::MouseUp: if (!dragging_) return false; dragging_ = false; break;
    case EventType::MouseWheel:
      scroll(element, document_->scroll_x - event.delta_x * 40.0f,
             document_->scroll_y - event.delta_y * 40.0f);
      break;
    case EventType::CompositionStart: composition_.clear(); break;
    case EventType::CompositionUpdate:
      if (wants_text_input()) composition_ = event.composition_text;
      break;
    case EventType::CompositionEnd: composition_.clear(); break;
    case EventType::TextInput:
      if (wants_text_input()) document_->commands.typeText(event.text);
      break;
    case EventType::KeyDown: if (!handle_key(event, element)) return false; break;
    default: return false;
    }
  } catch (const std::exception& error) {
    if (error_handler_) error_handler_(error.what());
    return true;
  }
  if (document_ && (document_->view.ensureCursorVisible.horizontal ||
                    document_->view.ensureCursorVisible.vertical ||
                    document_->view.centerCursorVertical))
    reveal(element);
  blink_ms_ = 0;
  element.mark_paint_dirty();
  return true;
}

void EditorWidget::update(float delta_ms, flexUI::Element& element) {
  const auto document = document_;
  if (!document) return;
  document->save.poll();
  if (document != document_) return;
  document_->highlight.poll();
  const auto generation = document_->highlight.visualGeneration();
  if (generation != highlight_generation_) {
    highlight_generation_ = generation;
    element.mark_paint_dirty();
  }
  if (document_->view.ensureCursorVisible.horizontal || document_->view.ensureCursorVisible.vertical ||
      document_->view.centerCursorVertical) {
    reveal(element);
    element.mark_paint_dirty();
  }
  if (element.is_focus()) {
    const bool visible = blink_ms_ < 700;
    blink_ms_ = std::fmod(blink_ms_ + delta_ms, 1100.0f);
    if (visible != (blink_ms_ < 700)) element.mark_paint_dirty();
  }
}

} // namespace ned
