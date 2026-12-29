#include "diagram_preview.h"

#include <block/block_ast.h>
#include <c4/c4_ast.h>
#include <classdiagram/classdiagram_ast.h>
#include <er/er_ast.h>
#include <statediagram/statediagram_ast.h>

#include <algorithm>
#include <sstream>
#include <unordered_map>

extern "C" {
BlockDiagram *block_parse(const char *);
void block_free(BlockDiagram *);
C4Diagram *c4_parse(const char *);
void c4_free_diagram(C4Diagram *);
ClassDiagram *classdiagram_parse(const char *);
void classdiagram_free(ClassDiagram *);
ERDiagram *er_parse(const char *);
void er_free(ERDiagram *);
StateDiagram *statediagram_parse(const char *);
void statediagram_free(StateDiagram *);
}

namespace gChart::diagrams {
namespace {

using gUIkits::Box;

const char *value(const char *s) { return s ? s : ""; }

std::string quoted(std::string_view text) {
  std::string out = "\"";
  for (char ch : text) {
    if (ch == '\n') {
      out += "\\n";
    } else {
      if (ch == '"' || ch == '\\') out += '\\';
      out += ch;
    }
  }
  return out + '"';
}

// Reuse DotGraph's layout & routing, then strip internal prefix for clean Toad node IDs.
class RelationGraph {
public:
  RelationGraph(const Source &sample, std::string_view direction)
      : prefix_(std::string(sample.id ? sample.id : "m") + "-") {
    source_ << "digraph { rankdir=" << quoted(direction) << ";\n"
            << "node [shape=box];\n";
  }

  void node(std::string_view id, std::string_view label, const char *shape = "box") {
    source_ << key(id) << " [label=" << quoted(label) << " shape=" << shape << "];\n";
  }
  void edge(std::string_view from, std::string_view to, std::string_view label) {
    source_ << key(from) << " -> " << key(to) << " [label=" << quoted(label) << "];\n";
  }
  void begin_group(std::string_view id, std::string_view label) {
    source_ << "subgraph " << quoted("cluster_" + prefix_ + std::string(id))
            << " { label=" << quoted(label) << ";\n";
  }
  void end_group() { source_ << "}\n"; }
  DiagramScene build(const Box *box, const charts::ui::ChartThemeTokens &theme) {
    source_ << "}\n";
    return build_dot_scene(box, source_.str(), theme, false, prefix_);
  }

private:
  std::string key(std::string_view id) const { return quoted(prefix_ + std::string(id)); }
  std::string prefix_;
  std::ostringstream source_;
};

DiagramScene class_diagram(const Box *box, const Source &sample,
                           const charts::ui::ChartThemeTokens &theme) {
  const auto diagram = parse_mermaid<classdiagram_parse, classdiagram_free>(sample);
  RelationGraph graph(sample, "LR");
  for (auto *node = diagram->classes; node; node = node->next) {
    std::string label = value(node->name);
    if (node->annotation) label = std::string(node->annotation) + "\n" + label;
    for (auto *member = node->members; member; member = member->next) {
      label += "\n";
      constexpr char visibility[] = {' ', '+', '-', '#', '~'};
      label += visibility[member->visibility];
      label += value(member->name);
      if (member->is_method) label += "()";
      if (member->type && *member->type) label += std::string(" ") + member->type;
      if (member->return_type && *member->return_type) label += std::string(" ") + member->return_type;
    }
    graph.node(value(node->name), label);
  }
  for (auto *edge = diagram->relationships; edge; edge = edge->next) {
    static constexpr const char *relationships[]{
        "inherits", "contains", "aggregates", "associates", "depends on", "implements", ""};
    std::string label = edge->label ? edge->label : relationships[edge->type];
    if (edge->from_cardinality || edge->to_cardinality)
      label = std::string(value(edge->from_cardinality)) + " " + label + " " + value(edge->to_cardinality);
    graph.edge(value(edge->from), value(edge->to), label);
  }
  return graph.build(box, theme);
}

DiagramScene entity_relationship(const Box *box, const Source &sample,
                                 const charts::ui::ChartThemeTokens &theme) {
  const auto diagram = parse_mermaid<er_parse, er_free>(sample);
  RelationGraph graph(sample, "LR");
  for (auto *entity = diagram->entities; entity; entity = entity->next) {
    std::string label = value(entity->name);
    for (auto *attr = entity->attributes; attr; attr = attr->next) {
      label += std::string("\n") + value(attr->name) + "  " + value(attr->type);
      if (attr->keys) label += std::string("  ") + attr->keys;
    }
    graph.node(value(entity->name), label);
  }
  for (auto *edge = diagram->relationships; edge; edge = edge->next) {
    static constexpr const char *cardinality[]{"0..1", "0..*", "1..*", "1"};
    const auto label = std::string(cardinality[edge->card1]) + " " + value(edge->role) +
                       " " + cardinality[edge->card2];
    graph.edge(value(edge->entity1), value(edge->entity2), label);
  }
  return graph.build(box, theme);
}

void c4_nodes(RelationGraph &graph, const C4Element *elements) {
  for (auto *element = elements; element; element = element->next) {
    if (element->children) {
      graph.begin_group(value(element->alias), value(element->label));
      c4_nodes(graph, element->children);
      graph.end_group();
      continue;
    }
    const bool person = element->type == C4_EL_PERSON || element->type == C4_EL_PERSON_EXT;
    std::string label = value(element->label);
    if (element->technology) label += std::string("\n") + element->technology;
    if (element->descr && *element->descr) label += std::string("\n") + element->descr;
    graph.node(value(element->alias), label, person ? "ellipse" : "box");
  }
}

DiagramScene c4_diagram(const Box *box, const Source &sample,
                        const charts::ui::ChartThemeTokens &theme) {
  const auto diagram = parse_mermaid<c4_parse, c4_free_diagram>(sample);
  RelationGraph graph(sample, "LR");
  c4_nodes(graph, diagram->elements);
  for (auto *rel = diagram->relationships; rel; rel = rel->next) {
    std::string label = value(rel->label);
    if (rel->technology && *rel->technology) label += std::string(" (") + rel->technology + ")";
    graph.edge(value(rel->from), value(rel->to), label);
    if (rel->type == C4_RT_BIREL) graph.edge(value(rel->to), value(rel->from), "");
  }
  return graph.build(box, theme);
}

void state_nodes(RelationGraph &graph, const StateDoc &doc, const std::string &scope) {
  for (auto *node = doc.nodes; node; node = node->next) {
    const std::string_view name = value(node->id);
    if (node->type == STATE_TYPE_START_END || name == "[*]") continue;
    const std::string id = scope + std::string(name);
    const auto label = node->description ? node->description : name;
    graph.node(id, label, node->type == STATE_TYPE_CHOICE ? "diamond" : "box");
    if (node->doc) {
      graph.begin_group(id, label);
      state_nodes(graph, *node->doc, id + "/");
      graph.end_group();
    }
  }
  for (auto *edge = doc.transitions; edge; edge = edge->next) {
    const std::string_view from = value(edge->id1);
    const std::string_view to = value(edge->id2);
    const bool first = from == "[*]";
    const bool last = to == "[*]";
    const auto start = scope + (first ? "[*] start" : std::string(from));
    const auto end = scope + (last ? "[*] end" : std::string(to));
    if (first) graph.node(start, "Start", "circle");
    if (last) graph.node(end, "End", "doublecircle");
    graph.edge(start, end, value(edge->description));
  }
}

DiagramScene state_diagram(const Box *box, const Source &sample,
                           const charts::ui::ChartThemeTokens &theme) {
  const auto diagram = parse_mermaid<statediagram_parse, statediagram_free>(sample);
  RelationGraph graph(sample, diagram->direction ? diagram->direction : "LR");
  if (diagram->root) state_nodes(graph, *diagram->root, "");
  return graph.build(box, theme);
}

struct BlockCard {
  std::string id;
  float x, y, width, height;
  std::string label;
};

DiagramScene block_diagram(const Box *box, const Source &sample,
                           const charts::ui::ChartThemeTokens &theme) {
  const auto diagram = parse_mermaid<block_parse, block_free>(sample);
  constexpr float margin = 30, col = 170, row = 88, gap = 24;
  int columns = 3;
  for (auto *stmt = diagram->statements; stmt; stmt = stmt->next)
    if (stmt->type == BLOCK_STMT_COLUMNS && stmt->data.columns.count > 0)
      columns = stmt->data.columns.count;
  int cell = 0;
  std::vector<BlockCard> cards;
  std::unordered_map<std::string, std::size_t> positions;
  for (auto *stmt = diagram->statements; stmt; stmt = stmt->next) {
    if (stmt->type == BLOCK_STMT_SPACE) {
      cell += (std::max)(1, stmt->data.space.width);
    } else if (stmt->type == BLOCK_STMT_NODE) {
      const auto &node = stmt->data.node;
      const auto [position, inserted] = positions.try_emplace(value(node.id), cards.size());
      if (!inserted) {
        if (node.label) cards[position->second].label = node.label;
        continue;
      }
      const int span = std::clamp(node.width, 1, columns);
      if (cell % columns + span > columns) cell += columns - cell % columns;
      cards.push_back({value(node.id), margin + (cell % columns) * col, margin + (cell / columns) * row,
                       span * col - gap, row - gap, node.label ? node.label : value(node.id)});
      cell += span;
    }
  }
  Diagram view(box, theme, 2 * margin + columns * col - gap,
               2 * margin + ((cell + columns - 1) / columns) * row - gap);
  for (auto *stmt = diagram->statements; stmt; stmt = stmt->next) {
    if (stmt->type != BLOCK_STMT_EDGE) continue;
    const auto &edge = stmt->data.edge;
    const auto from = positions.find(value(edge.id1));
    const auto to = positions.find(value(edge.id2));
    if (from == positions.end() || to == positions.end()) continue;
    const auto &a = cards[from->second];
    const auto &b = cards[to->second];
    const float ax = a.x + a.width / 2, ay = a.y + a.height / 2;
    const float bx = b.x + b.width / 2, by = b.y + b.height / 2;
    if (std::abs(ax - bx) >= std::abs(ay - by)) {
      const float direction = bx > ax ? 1.0f : -1.0f;
      view.arrow(ax + direction * a.width / 2, ay, bx - direction * b.width / 2, by);
    } else {
      const float direction = by > ay ? 1.0f : -1.0f;
      view.arrow(ax, ay + direction * a.height / 2, bx, by - direction * b.height / 2);
    }
    if (edge.label) view.center(edge.label, (ax + bx) / 2, (ay + by) / 2 - 14, 12, view.muted());
  }
  for (const auto &card : cards) {
    view.rect(card.x, card.y, card.width, card.height, view.surface(), view.rule());
    view.center(card.label, card.x + card.width / 2, card.y + card.height / 2, 15, view.ink(), true);
    view.hit_box(card.id, "block", card.label, card.x, card.y, card.width, card.height);
  }
  return view.finish();
}

} // namespace

DiagramScene build_mermaid_graph_scene(const Box *box, const Source &sample,
                                       const charts::ui::ChartThemeTokens &theme) {
  switch (sample.kind) {
  case Kind::Block: return block_diagram(box, sample, theme);
  case Kind::C4: return c4_diagram(box, sample, theme);
  case Kind::ClassDiagram: return class_diagram(box, sample, theme);
  case Kind::ER: return entity_relationship(box, sample, theme);
  case Kind::StateDiagram: return state_diagram(box, sample, theme);
  default: throw std::logic_error("Unknown Mermaid graph");
  }
}

} // namespace gChart::diagrams
