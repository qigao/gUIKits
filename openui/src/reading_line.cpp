#include "reading_line.h"
#include <gUIkits/core/box.h>
#include <gUIkits/text_layout.h>

#include <algorithm>

namespace openui::detail {
namespace {
using namespace gUIkits;

// Use the host's font metrics and the same text layout as RenderManager.
// A formatted paragraph can have several independently wrapping spans.
TextLayoutBlock layout(const Element& leaf, float width, float height) {
  const auto& style = leaf.computed_style();
  const auto& pad = style.padding;
  const auto align = leaf.has_class("agent-label") ? TextVerticalAlign::Top : TextVerticalAlign::Middle;
  return layout_text_block(&style, leaf.text(), pad[3], pad[0],
      width - pad[1] - pad[3], height - pad[0] - pad[2], style.text_color,
      resolve_text_vertical_align(&style, align));
}

float line_top(const TextLayoutBlock& block, const TextLayoutLine& line) {
  return line.baseline_y - std::max(block.line_height - block.font_size, 0.0f) * .5f;
}

// Soft wraps can trim spaces at either end. Count only non-space UTF-8
// bytes, and only at whole gUIkits line boundaries. Repeated text is
// unambiguous and no offsets are ever used to slice a grapheme.
std::size_t content_size(const TextLayoutLine& line) {
  return std::count_if(line.text.begin(), line.text.end(), [](char c) {
    return c != ' ' && !(c >= '\t' && c <= '\r');
  });
}
} // namespace

std::optional<ReadingLine> ReadingLine::capture(const Element& block, float y) {
  if (y < 0 || !(block.has_class("md-p") || block.has_class("md-header") ||
                 block.has_class("agent-label"))) return {};
  ReadingLine result;
  const Element* leaf = &block;
  while (leaf->child_count()) {
    std::size_t i = 0;
    for (; i < leaf->child_count(); ++i) {
      const auto* child = leaf->child_at(i);
      if (child->y() <= y && y < child->y() + child->height() && child->is_effectively_visible())
        break;
    }
    if (i == leaf->child_count()) return {};
    result.path_.push_back(i);
    leaf = leaf->child_at(i);
    y -= leaf->y();
  }
  if (leaf->text().empty() || leaf->width() <= 0) return {};
  result.width_ = leaf->width();
  result.height_ = leaf->height();
  result.offset_ = y;
  return result;
}

std::optional<float> ReadingLine::restore(Box& box, const Element& block) {
  const Element* leaf = &block;
  float top = 0;
  for (auto i : path_) {
    if (i >= leaf->child_count()) return {};
    leaf = leaf->child_at(i);
    top += leaf->y();
  }
  // MarkdownWidget stores a sole text run on its parent. Appending inline
  // markup moves that prefix into the first child of the same node.
  if (leaf->child_count() && leaf->child_at(0)->child_count() == 0) {
    leaf = leaf->child_at(0);
    top += leaf->y();
    path_.push_back(0);
  }
  if (leaf->child_count() || leaf->text().empty() || !leaf->is_effectively_visible() ||
      leaf->width() <= 0 || leaf->height() <= 0) return {};
  if (width_ == leaf->width()) return top + std::min(offset_, leaf->height());

  ScopedTextMeasurer metrics([](void* owner, const std::string& text, const std::string& family,
                                float size, bool bold, float& width) {
    return static_cast<Box*>(owner)->measure_text_width(text, family, size, bold, width);
  }, &box);
  if (!first_) {
    const auto old = layout(*leaf, width_, height_);
    std::size_t cursor = 0;
    for (const auto& line : old.lines) {
      const float dy = offset_ - line_top(old, line);
      // A scroll offset can lose a fraction of a pixel when the message
      // and span origins are subtracted at an exact line boundary.
      if (dy >= -.001f && dy < old.line_height - .001f) {
        if (!content_size(line)) return {};
        first_ = cursor;
        inset_ = std::max(0.f, dy);
        break;
      }
      cursor += content_size(line);
    }
    if (!first_) return {};
  }

  const auto current = layout(*leaf, leaf->width(), leaf->height());
  std::size_t end = 0;
  for (const auto& line : current.lines) {
    end += content_size(line);
    if (end <= *first_) continue;
    width_ = leaf->width();
    offset_ = line_top(current, line) + std::min(inset_, current.line_height);
    return top + offset_;
  }
  return {};
}

} // namespace openui::detail
