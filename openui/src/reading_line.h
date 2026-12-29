#pragma once

#include <cstddef>
#include <optional>
#include <vector>

namespace gUIkits { class Box; class Element; }

namespace openui::detail {

// A path into a Markdown block or a plain text control. No borrowed elements
// or document strings survive a publication. Ordinary scrolling only records
// geometry. Resolve the first visible character when the text actually wraps
// to a different width.
class ReadingLine {
public:
  static std::optional<ReadingLine> capture(const gUIkits::Element& block, float y);
  std::optional<float> restore(gUIkits::Box& box, const gUIkits::Element& block);
  bool rewrapped() const { return first_.value_or(0) != 0; }

private:
  std::vector<std::size_t> path_;
  float width_ = 0, height_ = 0, offset_ = 0;
  std::optional<std::size_t> first_;
  float inset_ = 0;
};

} // namespace openui::detail
