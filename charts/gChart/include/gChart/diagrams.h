#pragma once

#include <string>

namespace gUIkits { class Box; class Element; }

namespace gChart::diagrams {

enum class Kind {
  Mark, Infographic, Flowchart, Mindmap, Block, C4, ClassDiagram, ER, Gantt,
  Journey, Kanban, Quadrant, Sankey, Sequence, StateDiagram, Timeline, XYChart, Dot
};

struct Source {
  const char *id;
  const char *name;
  Kind kind;
  const std::string &source;
  bool polyline = false;
};

// The Box owns the resulting diagram tree.
gUIkits::Element *create(gUIkits::Box &box, const Source &diagram, float width, float height);

} // namespace gChart::diagrams
