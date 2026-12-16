#pragma once

#include <array>
#include <string>
#include <string_view>
#include <vector>

namespace chart_gallery {

enum class Family { gChart, Infographic, Mermaid, DotGraph };
enum class Kind {
  Mark, Infographic, Flowchart, Mindmap, Block, C4, ClassDiagram, ER, Gantt,
  Journey, Kanban, Quadrant, Sankey, Sequence, StateDiagram, Timeline, XYChart, Dot
};

inline constexpr std::array families{
    Family::gChart, Family::Infographic, Family::Mermaid, Family::DotGraph};

struct Category {
  const char *id;
  const char *name;
  Family family;
};

struct Sample {
  const char *id;
  const char *name;
  Family family;
  Kind kind;
  std::string source;
  bool polyline = false;
  const char *category = "";
};

const std::vector<Category> &categories();
const Category *find_category(std::string_view id);
const std::vector<Sample> &samples();

} // namespace chart_gallery
