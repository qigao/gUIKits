#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace gUIkits {
class Box;
class Element;
class WidgetRegistry;
struct WidgetRegistryError;
}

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

/// Parse a string kind name ("flowchart", "sequence", "mindmap", "dot", ...).
std::optional<Kind> parse_kind(std::string_view name);

/// Detect Mermaid or Graphviz DOT kind from DSL source text.
Kind detect_kind(std::string_view source);

/// Registers the interactive XML <diagram kind="..." source="..." polyline="..." interactive="..."/>
/// widget supporting all 15 Mermaid diagram types + Graphviz DOT with CSS/Tailwind themes,
/// node hit-testing, PanZoom + gUIkits::motion spring animations, and bidirectional Toad bindings
/// (bind:value, bind:selected, data-diagram-kind, data-diagram-selection, data-diagram-highlight,
/// data-diagram-action, on:click, on:change).
gUIkits::WidgetRegistryError register_diagram_widget(gUIkits::WidgetRegistry &registry);

// The Box owns the resulting interactive diagram element.
gUIkits::Element *create(gUIkits::Box &box, const Source &diagram, float width, float height);

} // namespace gChart::diagrams
