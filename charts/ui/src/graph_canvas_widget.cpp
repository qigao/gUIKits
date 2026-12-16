#include <charts/ui/graph_canvas_widget.h>

#include <gUIkits/element.h>
#include <gUIkits/event.h>
#include <gUIkits/native_canvas_widget.h>
#include <gUIkits/render_command.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <memory>
#include <limits>
#include <optional>
#include <stdexcept>
#include <vector>
#include <string>
#include <utility>

namespace charts::ui {
namespace {

constexpr double kMinZoom = 0.1;
constexpr double kMaxZoom = 3.0;
constexpr double kPortHitRadiusPx = 11.0;
constexpr double kLinkHitRadiusPx = 6.0;
constexpr double kDragStartThresholdPx = 4.0;
// The Box borrower inspector currently caps each Widget at 1024 owned parts.
// M0 is an intentionally bounded, fully materialized semantic graph.
constexpr std::size_t kMaxSemanticParts = 1024;
std::atomic<std::uint64_t> next_graph_mount_generation{1};

enum class GestureMode {
  Idle, ArmedNode, MoveNode, ArmedGroup, MoveGroup,
  ArmedMarquee, Marquee, Connect, BindBoundary, Pan
};

struct SelectionGuide {
  GraphSelectionAxis axis;
  GraphSelectionLayout operation;
  std::uint64_t revision;
};

struct Interaction {
  std::weak_ptr<GraphEditDocument> document;
  GraphCanvasViewport view;
  GraphCanvasRoutingMode routing_mode = GraphCanvasRoutingMode::Synchronous;
  std::uint64_t mount_generation = 0;
  GraphRouteWorker worker;
  bool routing_pending = false;
  std::string routing_state = "idle";
  GestureMode mode = GestureMode::Idle;
  std::string selected_node; // Active original NodeId for single-node gestures.
  std::vector<std::string> selected_nodes; // Stable multi-selection, never Element*.
  bool marquee_additive = false; // Shift+marquee, captured by one Box host.
  std::string selected_group;
  std::string selected_edge;
  std::string source_port;
  std::string boundary_source_port; // User-picked original PortId.
  std::string status_message;
  std::optional<SelectionGuide> selection_guide;
  double press_x = 0.0;
  double press_y = 0.0;
  double previous_x = 0.0;
  double previous_y = 0.0;
  double cursor_x = 0.0;
  double cursor_y = 0.0;
  std::uint64_t edge_sequence = 1;

  ~Interaction() {
    // Cancel the worker before the Box can retire this widget; the worker
    // owns only immutable numeric graph snapshots, never Element pointers.
    worker.cancel();
    // The widget may be destroyed without a final FocusOut. No Box/Element
    // pointers are touched here. The worker destructor joins the task.
    if (mode == GestureMode::MoveNode || mode == GestureMode::MoveGroup) {
      if (auto owner = document.lock()) owner->cancel_move();
    }
  }
};

bool inside(const gUIkits::Element &elem, double x, double y) {
  return x >= 0.0 && y >= 0.0 &&
         x <= static_cast<double>(elem.width()) &&
         y <= static_cast<double>(elem.height());
}

const GraphEditNode *find_node(const GraphEditSnapshot &snapshot,
                                const std::string &id) {
  for (const auto &node : snapshot.nodes)
    if (node.id == id) return &node;
  return nullptr;
}

const GraphEditSnapshot *visible_graph(const GraphEditDocument &model,
                                      GraphEditSnapshot &projected) {
  const auto &committed = model.snapshot();
  if (committed.groups.empty()) return &committed;
  return model.visible_snapshot(projected) ? &projected : nullptr;
}

std::string hit_edge(const GraphEditDocument &model, const Interaction &state,
                     double local_x, double local_y) {
  GraphEditSnapshot projected;
  const auto *visible = visible_graph(model, projected);
  double x, y;
  if (!visible || !state.view.to_world(local_x, local_y, x, y)) return {};
  double distance = kLinkHitRadiusPx / state.view.zoom;
  std::string_view selected;
  for (const auto &route : visible->routes) {
    for (std::size_t i = 1; i < route.points.size(); ++i) {
      const auto &a = route.points[i - 1], &b = route.points[i];
      // Validated orthogonal segments fill their axis-aligned bounds.
      const double closest_x = std::clamp(x, std::min(a.x, b.x), std::max(a.x, b.x));
      const double closest_y = std::clamp(y, std::min(a.y, b.y), std::max(a.y, b.y));
      const double candidate = std::hypot(x - closest_x, y - closest_y);
      if (candidate <= distance) {
        distance = candidate;
        selected = route.edge_id;
      }
    }
  }
  return std::string(selected);
}

bool fit_graph(const GraphEditDocument &model, GraphCanvasViewport &view,
               const gUIkits::Element &element) {
  GraphEditSnapshot projected;
  const auto *visible = visible_graph(model, projected);
  if (!visible) return false;
  const double infinity = std::numeric_limits<double>::infinity();
  double left = infinity, top = infinity, right = -infinity, bottom = -infinity;
  const auto include = [&](double x, double y) {
    left = std::min(left, x);
    right = std::max(right, x);
    top = std::min(top, y);
    bottom = std::max(bottom, y);
  };
  for (const auto &node : visible->nodes) {
    include(node.x, node.y);
    include(node.x + node.width, node.y + node.height);
  }
  for (const auto &group : model.snapshot().groups) {
    if (group.collapsed || !model.group_is_visible(group.id)) continue;
    GraphEditNode rect;
    if (!model.group_world_rect(group.id, rect)) continue;
    include(rect.x, rect.y);
    include(rect.x + rect.width, rect.y + rect.height);
  }
  for (const auto &route : visible->routes)
    for (const auto &point : route.points) include(point.x, point.y);
  constexpr double margin = 24.0;
  const double width = element.width(), height = element.height();
  if (!std::isfinite(left) || !std::isfinite(width) || !std::isfinite(height) ||
      width <= 2 * margin || height <= 2 * margin) return false;
  const double zoom = std::clamp(std::min((width - 2 * margin) / (right - left),
                                         (height - 2 * margin) / (bottom - top)),
                                 kMinZoom, kMaxZoom);
  view = {zoom, (width - (left + right) * zoom) / 2,
                (height - (top + bottom) * zoom) / 2};
  return true;
}

void paint_selection_guide(const GraphEditSnapshot &snapshot, const Interaction &state,
                           gUIkits::RenderCommandList &commands) {
  if (!state.selection_guide || state.selection_guide->revision != snapshot.revision)
    return;
  const auto &guide = *state.selection_guide;
  const bool horizontal = guide.axis == GraphSelectionAxis::Horizontal;
  const auto origin = [horizontal](const GraphEditNode &node) {
    return horizontal ? node.x : node.y;
  };
  const auto extent = [horizontal](const GraphEditNode &node) {
    return horizontal ? node.width : node.height;
  };
  std::vector<const GraphEditNode *> nodes;
  double cross_start = std::numeric_limits<double>::infinity();
  double cross_end = -cross_start;
  for (const auto &id : state.selected_nodes) {
    const auto *node = find_node(snapshot, id);
    if (!node) continue;
    nodes.push_back(node);
    const double cross = horizontal ? node->y : node->x;
    cross_start = std::min(cross_start, cross);
    cross_end = std::max(cross_end, cross + (horizontal ? node->height : node->width));
  }
  if (nodes.size() < 2) return;

  const auto paint = gUIkits::Paint::solid({0.49F, 0.78F, 1.0F, 0.85F});
  const auto line = [&](double a, double u, double b, double v) {
    double x0, y0, x1, y1;
    if (state.view.to_local(horizontal ? a : u, horizontal ? u : a, x0, y0) &&
        state.view.to_local(horizontal ? b : v, horizontal ? v : b, x1, y1))
      commands.draw_line(static_cast<float>(x0), static_cast<float>(y0),
                         static_cast<float>(x1), static_cast<float>(y1), paint, 1.0F);
  };
  const double pad = 8.0 / state.view.zoom;
  if (guide.operation == GraphSelectionLayout::Distribute) {
    std::sort(nodes.begin(), nodes.end(), [&](const auto *a, const auto *b) {
      return origin(*a) < origin(*b);
    });
    const double rail = cross_start - pad;
    for (std::size_t i = 1; i < nodes.size(); ++i) {
      const double a = origin(*nodes[i - 1]) + extent(*nodes[i - 1]);
      const double b = origin(*nodes[i]);
      line(a, rail, b, rail);
      line(a, rail - pad / 2, a, rail + pad / 2);
      line(b, rail - pad / 2, b, rail + pad / 2);
    }
  } else {
    const auto &node = *nodes.front();
    double position = origin(node);
    if (guide.operation == GraphSelectionLayout::AlignCenter) position += extent(node) / 2;
    if (guide.operation == GraphSelectionLayout::AlignEnd) position += extent(node);
    line(position, cross_start - pad, position, cross_end + pad);
  }
}

bool is_group_proxy(const GraphEditDocument &model,
                    std::string_view id) {
  for (const auto &group : model.snapshot().groups)
    if (group.collapsed && id == "group@" + group.id) return true;
  return false;
}

bool node_rect(const GraphEditNode &node, const Interaction &interaction,
               const GraphEditDocument &document, double &x, double &y,
               double &w, double &h) {
  double nx = node.x, ny = node.y;
  document.preview_position(node.id, nx, ny);
  w = node.width * interaction.view.zoom;
  h = node.height * interaction.view.zoom;
  return interaction.view.to_local(nx, ny, x, y);
}

std::optional<GraphEditNode> hit_node(const GraphEditDocument &model,
                                       const Interaction &interaction,
                                       double local_x, double local_y) {
  GraphEditSnapshot projected;
  const auto *visible = visible_graph(model, projected);
  if (!visible) return std::nullopt;
  const auto &nodes = visible->nodes;
  for (auto i = nodes.rbegin(); i != nodes.rend(); ++i) {
    double x, y, w, h;
    if (node_rect(*i, interaction, model, x, y, w, h) &&
        local_x >= x && local_x <= x + w &&
        local_y >= y && local_y <= y + h) return *i;
  }
  return std::nullopt;
}

bool port_anchor(const GraphEditDocument &document,
                 const GraphEditSnapshot &snapshot, const GraphEditPort &port,
                 const Interaction &interaction, double &x, double &y) {
  const auto *node = find_node(snapshot, port.node_id);
  if (!node) return false;
  double px = node->x, py = node->y;
  document.preview_position(node->id, px, py);
  return interaction.view.to_local(
      px + port.local_x, py + port.local_y, x, y);
}

std::optional<GraphEditPort> hit_port(const GraphEditDocument &model,
                                       const Interaction &interaction,
                                       double local_x, double local_y,
                                       bool output) {
  GraphEditSnapshot projected;
  const auto *visible = visible_graph(model, projected);
  if (!visible) return std::nullopt;
  for (const auto &port : visible->ports) {
    if (port.output != output) continue;
    double x, y;
    if (!port_anchor(model, *visible, port, interaction, x, y)) continue;
    const double dx = local_x - x, dy = local_y - y;
    if (dx * dx + dy * dy <= kPortHitRadiusPx * kPortHitRadiusPx)
      return port;
  }
  return std::nullopt;
}

// A user explicitly releases on one measured side of the selected group.
// Reject interior release, outside release and ambiguous corners. Only the
// tangential coordinate comes from the pointer; the perpendicular coordinate
// snaps to that exact side within the bounded CSS-pixel hit tolerance.
bool measure_group_border(const GraphEditNode &world, double wx, double wy,
                          double tolerance, graphlayout::Side &side,
                          double &local_x, double &local_y) {
  if (!std::isfinite(wx) || !std::isfinite(wy) ||
      !std::isfinite(tolerance) || tolerance <= 0.0 ||
      !std::isfinite(world.x) || !std::isfinite(world.y) ||
      !std::isfinite(world.width) || !std::isfinite(world.height))
    return false;
  using Side = graphlayout::Side;
  struct Edge {
    Side side;
    double distance;
    double x;
    double y;
    bool valid;
  };
  const double lx = wx - world.x, ly = wy - world.y;
  const std::array<Edge, 4> candidates{{
      {Side::West, std::abs(lx), 0.0, ly,
       ly >= 0.0 && ly <= world.height},
      {Side::East, std::abs(lx - world.width), world.width, ly,
       ly >= 0.0 && ly <= world.height},
      {Side::North, std::abs(ly), lx, 0.0,
       lx >= 0.0 && lx <= world.width},
      {Side::South, std::abs(ly - world.height), lx, world.height,
       lx >= 0.0 && lx <= world.width},
  }};
  const Edge *chosen = nullptr;
  for (const auto &candidate : candidates) {
    if (!candidate.valid || candidate.distance > tolerance) continue;
    if (!chosen || candidate.distance < chosen->distance) {
      chosen = &candidate;
    }
  }
  if (!chosen) return false;
  // A pointer placed exactly on a corner gives no unambiguous side. Require
  // an explicit location away from that tie rather than fabricate intent.
  for (const auto &candidate : candidates)
    if (&candidate != chosen && candidate.valid &&
        candidate.distance <= tolerance &&
        std::abs(candidate.distance - chosen->distance) < 1.0e-6)
      return false;
  side = chosen->side;
  local_x = chosen->x;
  local_y = chosen->y;
  return true;
}

struct MarqueeBounds {
  double left = 0.0;
  double top = 0.0;
  double right = 0.0;
  double bottom = 0.0;
};

// Gesture coordinates are in bounded host-local CSS pixels. The pointer can
// move outside the canvas while its host holds capture; clamp the preview to
// the host rather than creating unbounded or foreign-Element geometry.
MarqueeBounds marquee_bounds(const Interaction &state,
                             const gUIkits::Element &host) noexcept {
  const double width = std::max(0.0, static_cast<double>(host.width()));
  const double height = std::max(0.0, static_cast<double>(host.height()));
  const double x0 = std::clamp(state.press_x, 0.0, width);
  const double y0 = std::clamp(state.press_y, 0.0, height);
  const double x1 = std::clamp(state.cursor_x, 0.0, width);
  const double y1 = std::clamp(state.cursor_y, 0.0, height);
  return {std::min(x0, x1), std::min(y0, y1),
          std::max(x0, x1), std::max(y0, y1)};
}

std::vector<std::string> marquee_original_nodes(
    const GraphEditDocument &model, const Interaction &state,
    const gUIkits::Element &host) {
  GraphEditSnapshot visible;
  if (!model.visible_snapshot(visible)) return {};
  const auto bounds = marquee_bounds(state, host);
  std::vector<std::string> selected;
  selected.reserve(visible.nodes.size());
  for (const auto &node : visible.nodes) {
    // A collapsed group proxy is NOT an original NodeId. Its rendered AABB
    // must never leak into a root-level Ctrl+G membership mutation.
    if (!find_node(model.snapshot(), node.id)) continue;
    double x = 0.0, y = 0.0, w = 0.0, h = 0.0;
    if (!node_rect(node, state, model, x, y, w, h)) continue;
    if (x >= bounds.left && y >= bounds.top &&
        x + w <= bounds.right && y + h <= bounds.bottom)
      selected.push_back(node.id);
  }
  // The native view is based on stable, normalized original IDs. Selection
  // is never an additional document revision or a new visual scene tree.
  return selected;
}

void build_semantic_parts(gUIkits::NativeCanvasWidget &widget,
                          gUIkits::Element &host, const GraphEditDocument &model,
                          Interaction &state) {
  const auto &snapshot = model.snapshot();
  std::size_t group_parts = snapshot.groups.size();
  for (const auto &group : snapshot.groups)
    group_parts += group.proxy_ports.size();
  if (snapshot.nodes.size() + snapshot.ports.size() + group_parts >
      kMaxSemanticParts) {
    throw std::invalid_argument(
        "GraphCanvas exceeds Box's bounded Widget-owned semantic-part capacity");
  }

  host.set_attribute("role", "region");
  host.set_attribute("aria-label", "Interactive graph editor");
  host.set_attribute("aria-keyshortcuts",
      "L F Control+A Control+Z Control+Y Control+G Control+Shift+G Shift+Click Shift+Drag "
      "Control+Alt+Drag ArrowUp ArrowDown ArrowLeft ArrowRight Delete Backspace "
      "Control+Shift+ArrowLeft Control+Shift+ArrowRight Control+Shift+ArrowUp "
      "Control+Shift+ArrowDown Control+Shift+H Control+Shift+V Control+Alt+H Control+Alt+V");
  host.set_attribute("data-boundary-authoring", "explicit-measured");
  host.set_attribute("data-selection", "single-or-multiple");
  host.set_attribute("data-slot", "graph-canvas");
  host.set_attribute("data-routing", state.routing_state);

  for (const auto &node : snapshot.nodes) {
    const auto name = "node:" + node.id;
    auto *part = widget.declare_semantic_part("graph-node", name.c_str());
    if (!part) throw std::runtime_error("could not create GraphCanvas semantic node");
    part->set_attribute("role", "group");
    part->set_attribute("aria-hidden", "false");
    part->set_attribute("aria-label", "Graph node " + node.id);
    part->set_attribute("data-slot", "graph-node");
    part->set_attribute("data-node-id", node.id);
    part->set_attribute("aria-current", "false");
    part->set_attribute("data-selected", "false");
    part->set_attribute("data-state", "idle");
  }

  for (const auto &port : snapshot.ports) {
    const auto name = "port:" + port.id;
    auto *part = widget.declare_semantic_part("graph-port", name.c_str());
    if (!part) throw std::runtime_error("could not create GraphCanvas semantic port");
    part->set_attribute("role", "group");
    part->set_attribute("aria-hidden", "false");
    part->set_attribute("aria-label",
        (port.output ? "Output " : "Input ") + port.id +
        " on graph node " + port.node_id);
    part->set_attribute("data-slot", "graph-port");
    part->set_attribute("data-port-id", port.id);
    part->set_attribute("data-node-id", port.node_id);
    part->set_attribute("data-direction", port.output ? "output" : "input");
  }
  // Predeclare existing compound proxies in this Box's single semantic tree.
  // Runtime group insertion/removal still needs the separate scoped dynamic
  // semantic-part reconciliation gate (#378/#375).
  for (const auto &group : snapshot.groups) {
    const std::string proxy = "group@" + group.id;
    const auto name = "node:" + proxy;
    auto *part = widget.declare_semantic_part("graph-node", name.c_str());
    if (!part) throw std::runtime_error("could not create graph group semantic node");
    part->set_attribute("role", "group");
    part->set_attribute("aria-label", "Graph group " + group.id);
    part->set_attribute("data-slot", "graph-node");
    part->set_attribute("data-node-id", proxy);
    part->set_attribute("aria-current", "false");
    part->set_attribute("data-state", "idle");
    part->set_attribute("aria-hidden", "true");
    for (const auto &bound : group.proxy_ports) {
      const auto port_name = "port:" + bound.id;
      auto *port_part = widget.declare_semantic_part(
          "graph-port", port_name.c_str());
      if (!port_part)
        throw std::runtime_error("could not create graph proxy semantic port");
      port_part->set_attribute("role", "group");
      port_part->set_attribute("aria-label", "Group boundary " + bound.id);
      port_part->set_attribute("data-slot", "graph-port");
      port_part->set_attribute("data-port-id", bound.id);
      port_part->set_attribute("data-node-id", proxy);
      port_part->set_attribute("aria-hidden", "true");
    }
  }
}

// The single Box child list is the sole semantic ownership source. Never
// hold Element* in an application-side cache: dynamic removals can physically
// retire a part between owner frames, invalidating any borrowed old pointer.
void sync_semantic_parts(const GraphEditDocument &model,
                         Interaction &state, gUIkits::Element &host) {
  GraphEditSnapshot projected;
  const auto *visible = visible_graph(model, projected);
  if (!visible) return;
  const auto &snapshot = *visible;
  const auto update_bounds = [](gUIkits::Element &part, double x, double y,
                                double w, double h) {
    if (!std::isfinite(x) || !std::isfinite(y) ||
        !std::isfinite(w) || !std::isfinite(h)) return;
    const auto px = static_cast<float>(x), py = static_cast<float>(y);
    const auto pw = static_cast<float>(w), ph = static_cast<float>(h);
    if (part.x() != px || part.y() != py ||
        part.width() != pw || part.height() != ph)
      part.set_layout_bounds(px, py, pw, ph);
  };
  const auto set_attr = [](gUIkits::Element &part,
                           const char *name, const std::string &value) {
    const auto *current = part.attribute(name);
    if (!current || *current != value) part.set_attribute(name, value);
  };
  const auto hidden = [&](gUIkits::Element &part) {
    update_bounds(part, 0.0, 0.0, 0.0, 0.0);
    set_attr(part, "aria-hidden", "true");
  };

  if (!state.selected_edge.empty() &&
      std::none_of(snapshot.routes.begin(), snapshot.routes.end(),
          [&](const GraphEditRoute &route) { return route.edge_id == state.selected_edge; }))
    state.selected_edge.clear();
  set_attr(host, "data-selected-edge", state.selected_edge);

  for (auto *raw : host.children()) {
    auto *part = dynamic_cast<gUIkits::Element *>(raw);
    if (!part || !part->is_widget_owned()) continue;
    const auto *name = part->attribute("part");
    if (!name) continue;
    if (name->rfind("node:", 0) == 0) {
      const std::string id = name->substr(5);
      const auto *node = find_node(snapshot, id);
      if (!node) { hidden(*part); continue; }
      double x, y, w, h;
      if (!node_rect(*node, state, model, x, y, w, h)) {
        hidden(*part);
        continue;
      }
      update_bounds(*part, x, y, w, h);
      set_attr(*part, "aria-hidden", "false");
      set_attr(*part, "data-node-id", id);
      set_attr(*part, "data-selected",
               std::find(state.selected_nodes.begin(),
                         state.selected_nodes.end(), id) !=
                   state.selected_nodes.end() ? "true" : "false");
      set_attr(*part, "aria-current",
               state.selected_node == id ? "true" : "false");
      set_attr(*part, "data-state",
               node->locked ? "locked" :
               state.selected_node == id ? "selected" : "idle");
      continue;
    }
    if (name->rfind("port:", 0) == 0) {
      const std::string id = name->substr(5);
      const auto it = std::find_if(
          snapshot.ports.begin(), snapshot.ports.end(),
          [&](const GraphEditPort &port) { return port.id == id; });
      if (it == snapshot.ports.end()) { hidden(*part); continue; }
      double x, y;
      if (!port_anchor(model, snapshot, *it, state, x, y)) {
        hidden(*part);
        continue;
      }
      update_bounds(*part, x - 7.0, y - 7.0, 14.0, 14.0);
      set_attr(*part, "aria-hidden", "false");
      set_attr(*part, "data-port-id", it->id);
      set_attr(*part, "data-node-id", it->node_id);
      set_attr(*part, "data-direction", it->output ? "output" : "input");
      // Original-port metadata can change under a successful JSON reload
      // while the stable PortId retains the same Box-owned Element.
      bool proxy = false;
      for (const auto &group : model.snapshot().groups)
        for (const auto &boundary : group.proxy_ports)
          if (boundary.id == it->id) proxy = true;
      set_attr(*part, "aria-label",
               proxy ? "Group boundary " + it->id :
               (it->output ? "Output " : "Input ") + it->id +
                   " on graph node " + it->node_id);
    }
  }
  set_attr(host, "data-routing", state.routing_state);
}

std::vector<gUIkits::WidgetSemanticPart>
desired_graph_semantics(const GraphEditDocument &model) {
  const auto &snapshot = model.snapshot();
  std::size_t total = snapshot.nodes.size() + snapshot.ports.size() +
                      snapshot.groups.size();
  for (const auto &group : snapshot.groups)
    total += group.proxy_ports.size();
  if (total > kMaxSemanticParts)
    throw std::length_error("GraphCanvas dynamic part budget exceeded");
  std::vector<gUIkits::WidgetSemanticPart> desired;
  desired.reserve(total);
  for (const auto &node : snapshot.nodes) {
    desired.push_back({"node:" + node.id, "graph-node",
        {{"role", "group"}, {"aria-label", "Graph node " + node.id},
         {"data-slot", "graph-node"}, {"data-node-id", node.id},
         {"aria-current", "false"}, {"data-selected", "false"},
         {"data-state", "idle"}, {"aria-hidden", "true"}}});
  }
  for (const auto &port : snapshot.ports) {
    desired.push_back({"port:" + port.id, "graph-port",
        {{"role", "group"},
         {"aria-label", (port.output ? "Output " : "Input ") + port.id +
                             " on graph node " + port.node_id},
         {"data-slot", "graph-port"}, {"data-port-id", port.id},
         {"data-node-id", port.node_id},
         {"data-direction", port.output ? "output" : "input"},
         {"aria-hidden", "true"}}});
  }
  for (const auto &group : snapshot.groups) {
    const std::string node = "group@" + group.id;
    desired.push_back({"node:" + node, "graph-node",
        {{"role", "group"}, {"aria-label", "Graph group " + group.id},
         {"data-slot", "graph-node"}, {"data-node-id", node},
         {"aria-current", "false"}, {"data-state", "idle"},
         {"aria-hidden", "true"}}});
    for (const auto &port : group.proxy_ports) {
      desired.push_back({"port:" + port.id, "graph-port",
          {{"role", "group"}, {"aria-label", "Group boundary " + port.id},
           {"data-slot", "graph-port"}, {"data-port-id", port.id},
           {"data-node-id", node}, {"aria-hidden", "true"}}});
    }
  }
  return desired;
}

void paint_canvas(const GraphEditDocument &model, const Interaction &interaction,
                  const gUIkits::Element &element,
                  gUIkits::RenderCommandList &commands) {
  using gUIkits::Color;
  using gUIkits::Paint;
  const float width = element.width(), height = element.height();
  const auto background = Paint::solid(Color{0.09F, 0.13F, 0.17F, 1.0F});
  const auto grid = Paint::solid(Color{0.19F, 0.24F, 0.31F, 0.5F});
  const auto link = Paint::solid(Color{0.40F, 0.71F, 0.61F, 1.0F});
  const auto selected_link = Paint::solid(Color{0.98F, 0.76F, 0.43F, 1.0F});
  const auto light = Color{0.88F, 0.93F, 0.94F, 1.0F};
  const auto muted = Color{0.59F, 0.68F, 0.74F, 1.0F};

  commands.draw_rect(0, 0, width, height, 5.0F, background, Paint::none(), 0);
  commands.save();
  commands.clip_rect(0, 0, width, height);

  // A bounded visual grid, never an Element subtree or a second scene graph.
  if (!std::isfinite(interaction.view.zoom) || interaction.view.zoom <= 0.0) {
    commands.restore();
    throw std::invalid_argument("GraphCanvasViewport zoom must be finite and positive");
  }
  double spacing = 32.0 * interaction.view.zoom;
  while (spacing < 16.0) spacing *= 2.0;
  const double grid_start_x = std::fmod(interaction.view.pan_x, spacing);
  const double grid_start_y = std::fmod(interaction.view.pan_y, spacing);
  for (double x = grid_start_x; x < width; x += spacing)
    commands.draw_line(static_cast<float>(x), 0.0F,
                       static_cast<float>(x), height, grid, 1.0F);
  for (double y = grid_start_y; y < height; y += spacing)
    commands.draw_line(0.0F, static_cast<float>(y),
                       width, static_cast<float>(y), grid, 1.0F);

  GraphEditSnapshot projected;
  const auto *visible = visible_graph(model, projected);
  if (!visible) {
    commands.restore();
    return;
  }
  const auto &snapshot = *visible;
  // Expanded groups are document geometry, not a second UI/Element tree.
  for (const auto &group : model.snapshot().groups) {
    if (group.collapsed || !model.group_is_visible(group.id)) continue;
    GraphEditNode world;
    if (!model.group_world_rect(group.id, world)) continue;
    double wx = world.x, wy = world.y;
    model.preview_position(world.id, wx, wy);
    double gx, gy;
    if (!interaction.view.to_local(wx, wy, gx, gy)) continue;
    commands.draw_rect(static_cast<float>(gx), static_cast<float>(gy),
        static_cast<float>(world.width * interaction.view.zoom),
        static_cast<float>(world.height * interaction.view.zoom),
        5.0F, Paint::none(),
        Paint::solid(Color{0.37F, 0.52F, 0.66F, 1.0F}), 1.0F);
    commands.draw_text("GROUP " + group.id + " [-]",
        static_cast<float>(gx + 6.0), static_cast<float>(gy + 16.0),
        "Arial", 11.0F, false, light);
  }
  for (const auto &route : snapshot.routes) {
    const bool selected = route.edge_id == interaction.selected_edge;
    for (std::size_t i = 1; i < route.points.size(); ++i) {
      double x0, y0, x1, y1;
      if (!interaction.view.to_local(route.points[i - 1].x, route.points[i - 1].y,
                                      x0, y0) ||
          !interaction.view.to_local(route.points[i].x, route.points[i].y,
                                      x1, y1)) continue;
      commands.draw_line(static_cast<float>(x0), static_cast<float>(y0),
                         static_cast<float>(x1), static_cast<float>(y1),
                         selected ? selected_link : link, selected ? 3.0F : 2.0F);
    }
  }

  for (const auto &node : snapshot.nodes) {
    const bool selected = std::find(interaction.selected_nodes.begin(),
                                    interaction.selected_nodes.end(),
                                    node.id) != interaction.selected_nodes.end();
    const bool preview = model.has_preview() && selected;
    double x, y, w, h;
    if (!node_rect(node, interaction, model, x, y, w, h)) continue;
    const auto fill = Paint::solid(preview
        ? Color{0.32F, 0.37F, 0.31F, 1.0F}
        : selected ? Color{0.23F, 0.33F, 0.39F, 1.0F}
                   : Color{0.17F, 0.24F, 0.30F, 1.0F});
    const auto outline = Paint::solid(selected
        ? Color{0.66F, 0.79F, 0.63F, 1.0F}
        : Color{0.36F, 0.46F, 0.51F, 1.0F});
    commands.draw_rect(static_cast<float>(x), static_cast<float>(y),
                       static_cast<float>(w), static_cast<float>(h), 6.0F,
                       fill, outline, selected ? 2.0F : 1.0F);
    const bool proxy = is_group_proxy(model, node.id);
    commands.draw_text(proxy ? "GROUP " + node.id.substr(6) + " [+]" : node.id,
                       static_cast<float>(x + 12.0),
                       static_cast<float>(y + 26.0), "Arial", 12.0F, true, light);
    if (node.locked)
      commands.draw_text("LOCKED", static_cast<float>(x + 12.0),
                         static_cast<float>(y + 47.0), "Arial", 10.0F, false, muted);
  }

  for (const auto &port : snapshot.ports) {
    double x, y;
    if (!port_anchor(model, snapshot, port, interaction, x, y)) continue;
    commands.draw_circle(static_cast<float>(x), static_cast<float>(y), 5.5F,
                         Paint::solid(port.output
                             ? Color{0.55F, 0.87F, 0.63F, 1.0F}
                             : Color{0.85F, 0.67F, 0.47F, 1.0F}),
                         Paint::solid(Color{0.15F, 0.22F, 0.29F, 1.0F}), 1.0F);
  }

  if (interaction.mode == GestureMode::Marquee) {
    const auto box = marquee_bounds(interaction, element);
    commands.draw_rect(static_cast<float>(box.left),
                       static_cast<float>(box.top),
                       static_cast<float>(box.right - box.left),
                       static_cast<float>(box.bottom - box.top),
                       0.0F,
                       Paint::solid(Color{0.31F, 0.60F, 0.71F, 0.10F}),
                       Paint::solid(Color{0.63F, 0.84F, 0.82F, 0.92F}),
                       1.0F);
  }

  if (interaction.mode == GestureMode::Connect ||
      interaction.mode == GestureMode::BindBoundary) {
    const auto &selected_port = interaction.mode == GestureMode::BindBoundary
        ? interaction.boundary_source_port : interaction.source_port;
    for (const auto &port : snapshot.ports) {
      if (port.id != selected_port) continue;
      double x, y;
      if (port_anchor(model, snapshot, port, interaction, x, y)) {
        commands.draw_line(static_cast<float>(x), static_cast<float>(y),
                           static_cast<float>(interaction.cursor_x),
                           static_cast<float>(interaction.cursor_y),
                           Paint::solid(Color{0.97F, 0.70F, 0.38F, 0.7F}), 1.5F);
      }
      break;
    }
  }
  paint_selection_guide(snapshot, interaction, commands);
  commands.restore();

  commands.draw_text("Drag nodes or ports  |  Middle-drag to pan  |  Scroll to zoom  |  L: Layout  F: Fit  Del: Delete",
                     12.0F, 14.0F, "Arial", 10.0F, false, muted);
  if (model.has_preview()) {
    commands.draw_text("MOVE PREVIEW (uncommitted)", 12.0F, height - 8.0F,
                       "Arial", 10.0F, false, muted);
  } else if (interaction.routing_pending) {
    commands.draw_text("ROUTING PENDING (uncommitted)", 12.0F, height - 8.0F,
                       "Arial", 10.0F, false, muted);
  } else if (!interaction.status_message.empty()) {
    commands.draw_text(interaction.status_message, 12.0F, height - 8.0F,
                       "Arial", 10.0F, false, muted);
  }
}

GraphEditStatus arrange_selection(Interaction &state, GraphEditDocument &document,
                                  gUIkits::Element &host, GraphSelectionAxis axis,
                                  GraphSelectionLayout operation) {
  const auto revision = document.snapshot().revision;
  const auto result = state.mode != GestureMode::Idle || state.worker.pending()
      ? GraphEditStatus{GraphEditError::Busy, "Finish the active graph gesture first"}
      : document.layout_selection(state.selected_nodes, axis, operation);
  if (result) {
    const auto arranged = document.snapshot().revision;
    state.selection_guide = SelectionGuide{axis, operation, arranged};
    state.status_message = arranged == revision ? "Selection is already arranged" : "Selection arranged";
  } else {
    state.selection_guide.reset();
    state.status_message = result.message;
  }
  host.mark_paint_dirty();
  return result;
}

class GraphCanvasWidget final : public gUIkits::NativeCanvasWidget {
public:
  GraphCanvasWidget(Callbacks callbacks, std::shared_ptr<Interaction> state)
      : NativeCanvasWidget(std::move(callbacks)), state_(std::move(state)) {}

  GraphEditStatus arrange(gUIkits::Element &host, GraphSelectionAxis axis,
                          GraphSelectionLayout operation) {
    auto document = state_->document.lock();
    if (!document) return {GraphEditError::Conflict, "The graph document has been retired"};
    return arrange_selection(*state_, *document, host, axis, operation);
  }

private:
  std::shared_ptr<Interaction> state_;
};

bool handle_layout_shortcut(const gUIkits::Event &event, Interaction &state,
                            GraphEditDocument &document, gUIkits::Element &host) {
  using Key = gUIkits::KeyCode;
  using Axis = GraphSelectionAxis;
  using Layout = GraphSelectionLayout;
  constexpr int control = static_cast<int>(gUIkits::KeyMod::Control);
  constexpr int shift = static_cast<int>(gUIkits::KeyMod::Shift);
  constexpr int alt = static_cast<int>(gUIkits::KeyMod::Alt);
  struct Binding { Key key; int modifiers; Axis axis; Layout operation; };
  constexpr Binding bindings[] = {
      {Key::Left,  control | shift, Axis::Horizontal, Layout::AlignStart},
      {Key::Right, control | shift, Axis::Horizontal, Layout::AlignEnd},
      {Key::Up,    control | shift, Axis::Vertical,   Layout::AlignStart},
      {Key::Down,  control | shift, Axis::Vertical,   Layout::AlignEnd},
      {Key::H,     control | shift, Axis::Horizontal, Layout::AlignCenter},
      {Key::V,     control | shift, Axis::Vertical,   Layout::AlignCenter},
      {Key::H,     control | alt,   Axis::Horizontal, Layout::Distribute},
      {Key::V,     control | alt,   Axis::Vertical,   Layout::Distribute},
  };
  for (const auto &binding : bindings) {
    if (event.key != binding.key || event.mods != binding.modifiers) continue;
    if (!event.repeat) arrange_selection(state, document, host, binding.axis, binding.operation);
    return true;
  }
  return false;
}

void cancel_pending(Interaction &state, gUIkits::Element &element) {
  if (state.routing_mode != GraphCanvasRoutingMode::AsyncCommit ||
      (!state.worker.pending() && !state.routing_pending)) return;
  state.worker.cancel();
  state.routing_pending = false;
  state.routing_state = "canceled";
  state.status_message = "Graph routing canceled";
  element.mark_paint_dirty();
}

void cancel(Interaction &state, GraphEditDocument &document,
            gUIkits::NativeCanvasWidget &widget, gUIkits::Element &element) {
  if (state.mode == GestureMode::MoveNode ||
      state.mode == GestureMode::MoveGroup) document.cancel_move();
  state.mode = GestureMode::Idle;
  state.marquee_additive = false;
  state.source_port.clear();
  state.boundary_source_port.clear();
  widget.release_pointer_capture();
  element.mark_paint_dirty();
}

bool handle_input(Interaction &state, GraphEditDocument &model,
                  gUIkits::NativeCanvasWidget &widget,
                  const gUIkits::Event &event, gUIkits::Element &element) {
  using gUIkits::EventType;
  using gUIkits::KeyCode;
  using gUIkits::MouseButton;
  if (event.type == EventType::FocusOut) {
    if (state.mode != GestureMode::Idle) cancel(state, model, widget, element);
    cancel_pending(state, element);
    return false;
  }
  if (event.type == EventType::KeyDown) {
    if (event.key == KeyCode::Escape &&
        (state.mode != GestureMode::Idle || state.routing_pending)) {
      if (state.mode != GestureMode::Idle) cancel(state, model, widget, element);
      cancel_pending(state, element);
      return true;
    }
    // Do not race new Undo/Redo or arrow edits with an in-flight edit.
    // Escape/FocusOut can revoke it, and the frame callback drains it.
    if (state.routing_mode == GraphCanvasRoutingMode::AsyncCommit &&
        state.worker.pending()) return true;
    if (state.mode == GestureMode::Idle &&
        handle_layout_shortcut(event, state, model, element)) return true;
    if (state.mode == GestureMode::Idle && event.key == KeyCode::A &&
        event.mods == static_cast<int>(gUIkits::KeyMod::Control)) {
      GraphEditSnapshot projected;
      const auto *visible = visible_graph(model, projected);
      if (!visible) return false;
      state.selected_nodes.clear();
      for (const auto &node : visible->nodes)
        if (find_node(model.snapshot(), node.id)) state.selected_nodes.push_back(node.id);
      state.selected_node = state.selected_nodes.empty() ? "" : state.selected_nodes.back();
      state.selected_group.clear();
      state.selected_edge.clear();
      state.selection_guide.reset();
      state.status_message.clear();
      element.mark_paint_dirty();
      return true;
    }
    if (state.mode == GestureMode::Idle && event.mods == 0 &&
        (event.key == KeyCode::L || event.key == KeyCode::F)) {
      if (event.key == KeyCode::L) {
        const auto result = model.auto_layout();
        state.status_message = result ? "" : result.message;
      } else {
        state.status_message = fit_graph(model, state.view, element)
            ? "" : "No graph bounds to fit in this view";
      }
      element.mark_paint_dirty();
      return true;
    }
    if (state.mode == GestureMode::Idle &&
        (event.mods & static_cast<int>(gUIkits::KeyMod::Control)) &&
        (event.mods & static_cast<int>(gUIkits::KeyMod::Shift)) &&
        event.key == KeyCode::G) {
      // M2h: the existing GraphCanvas pointer selection identifies one
      // stable GroupId. Ungroup through the SAME native document owner;
      // only a successful reparent/route/Undo transaction clears selection.
      if (state.selected_group.empty()) return false;
      const auto result = model.remove_group(state.selected_group);
      if (result) {
        state.selected_group.clear();
        state.selected_node.clear();
        state.selected_nodes.clear();
      }
      state.status_message = result ? "" : result.message;
      element.mark_paint_dirty();
      return true;
    }
    if (state.mode == GestureMode::Idle &&
        (event.mods & static_cast<int>(gUIkits::KeyMod::Control)) &&
        !(event.mods & static_cast<int>(gUIkits::KeyMod::Shift)) &&
        event.key == KeyCode::G) {
      if (state.selected_nodes.size() < 2) return false;
      // Stable bounded group identity for this one authoring transaction.
      // The document remains authoritative and rejects collisions/capacity.
      const auto &snapshot = model.snapshot();
      const std::string prefix =
          "selection-" + std::to_string(snapshot.revision);
      std::string group_id;
      for (std::size_t attempt = 0; attempt <= snapshot.groups.size(); ++attempt) {
        const std::string candidate = attempt == 0 ? prefix :
            prefix + "-" + std::to_string(attempt);
        const bool exists = std::any_of(snapshot.groups.begin(),
                                       snapshot.groups.end(),
            [&](const GraphEditGroup &group) { return group.id == candidate; });
        if (!exists) { group_id = candidate; break; }
      }
      if (group_id.empty()) {
        state.status_message = "No stable GroupId available";
        element.mark_paint_dirty();
        return true;
      }
      const auto result = model.group_nodes(group_id, state.selected_nodes);
      if (result) {
        state.selected_nodes.clear();
        state.selected_node.clear();
        state.selected_group = group_id;
      }
      state.status_message = result ? "" : result.message;
      element.mark_paint_dirty();
      return true;
    }
    if (state.mode == GestureMode::Idle && (event.mods & static_cast<int>(gUIkits::KeyMod::Control))) {
      GraphEditStatus result;
      if (event.key == KeyCode::Z) result = model.undo();
      else if (event.key == KeyCode::Y) result = model.redo();
      else return false;
      if (result) {
        // Undo/Redo can retire a selected NodeId/GroupId. No stale UI
        // selection outlives the document revision it was derived from.
        state.selected_node.clear();
        state.selected_nodes.clear();
        state.selected_group.clear();
        state.selected_edge.clear();
      }
      state.status_message = result ? "" : result.message;
      element.mark_paint_dirty();
      return true;
    }
    if (state.mode == GestureMode::Idle &&
        (event.key == KeyCode::Delete || event.key == KeyCode::Backspace) &&
        (!state.selected_nodes.empty() || !state.selected_edge.empty())) {
      const auto result = state.selected_edge.empty()
          ? model.remove_nodes(state.selected_nodes) : model.remove_edge(state.selected_edge);
      if (result) {
        state.selected_node.clear();
        state.selected_nodes.clear();
        state.selected_edge.clear();
      }
      state.status_message = result ? "" : result.message;
      element.mark_paint_dirty();
      return true;
    }
    if (state.mode == GestureMode::Idle && !state.selected_node.empty()) {
      const double step = (event.mods & static_cast<int>(gUIkits::KeyMod::Shift))
          ? 32.0 : 8.0;
      double dx = 0.0, dy = 0.0;
      if (event.key == KeyCode::Left) dx = -step;
      else if (event.key == KeyCode::Right) dx = step;
      else if (event.key == KeyCode::Up) dy = -step;
      else if (event.key == KeyCode::Down) dy = step;
      else return false;

      auto result = model.begin_move(state.selected_node);
      if (result) {
        result = model.preview_move(dx, dy);
        if (result) result = model.commit_move();
        else model.cancel_move();
      }
      state.status_message = result ? "" : result.message;
      element.mark_paint_dirty();
      return true;
    }
    return false;
  }
  if (event.type != EventType::MouseDown &&
      event.type != EventType::MouseMove &&
      event.type != EventType::MouseUp &&
      event.type != EventType::MouseWheel) return false;
  if (!std::isfinite(event.x) || !std::isfinite(event.y)) {
    if (state.mode != GestureMode::Idle) cancel(state, model, widget, element);
    return false;
  }
  const double x = static_cast<double>(event.x - element.absolute_x());
  const double y = static_cast<double>(event.y - element.absolute_y());
  state.cursor_x = x;
  state.cursor_y = y;

  if (event.type == EventType::MouseWheel) {
    if (!inside(element, x, y)) return false;
    if (state.view.zoom_at(x, y, event.delta_y)) {
      element.mark_paint_dirty();
      return true;
    }
    return false;
  }

  if (event.type == EventType::MouseDown) {
    if (state.routing_mode == GraphCanvasRoutingMode::AsyncCommit &&
        state.worker.pending()) return true;
    if (state.mode != GestureMode::Idle || !inside(element, x, y)) return false;
    state.press_x = state.previous_x = x;
    state.press_y = state.previous_y = y;
    if (event.button == MouseButton::Middle) {
      state.mode = GestureMode::Pan;
      widget.request_pointer_capture();
      return true;
    }
    if (event.button != MouseButton::Left) return false;
    state.selection_guide.reset();
    // Expanded group header is a reversible collapse affordance. Its content
    // geometry and all logical port identities remain untouched on failure.
    // The most deeply nested matching expanded header wins (smallest
    // rectangle); no invisible descendant can steal a collapsed parent's
    // pointer capture. The one Box still owns all EventDispatcher routing.
    std::string header_group;
    double smallest_area = std::numeric_limits<double>::infinity();
    for (const auto &group : model.snapshot().groups) {
      if (group.collapsed || !model.group_is_visible(group.id)) continue;
      GraphEditNode world;
      if (!model.group_world_rect(group.id, world)) continue;
      double gx, gy;
      if (!state.view.to_local(world.x, world.y, gx, gy)) continue;
      const double gw = world.width * state.view.zoom;
      const double area = world.width * world.height;
      if (x >= gx + 4.0 && x <= gx + gw - 4.0 &&
          y >= gy && y <= gy + 20.0 && area < smallest_area) {
        smallest_area = area;
        header_group = group.id;
      }
    }
    if (!header_group.empty()) {
      // A click toggles collapse on MouseUp. A >4px drag translates the
      // entire local subtree using the existing one-document transaction.
      state.selected_node.clear();
      state.selected_nodes.clear();
      state.selected_edge.clear();
      state.selected_group = std::move(header_group);
      state.mode = GestureMode::ArmedGroup;
      state.status_message.clear();
      widget.request_pointer_capture();
      element.mark_paint_dirty();
      return true;
    }
    // Ctrl+Alt drag begins at one VISIBLE ORIGINAL port, then ends on
    // an explicitly measured side of the currently selected expanded group.
    // No inferred nearest PortId or hidden semantic Element is ever bound.
    const int boundary_mods = static_cast<int>(gUIkits::KeyMod::Control) |
                              static_cast<int>(gUIkits::KeyMod::Alt);
    if ((event.mods & boundary_mods) == boundary_mods &&
        !state.selected_group.empty()) {
      auto original = hit_port(model, state, x, y, true);
      if (!original) original = hit_port(model, state, x, y, false);
      if (original) {
        const auto found = std::find_if(model.snapshot().ports.begin(),
                                        model.snapshot().ports.end(),
            [&](const GraphEditPort &port) {
              return port.id == original->id;
            });
        if (found != model.snapshot().ports.end()) {
          state.boundary_source_port = original->id;
          state.mode = GestureMode::BindBoundary;
          state.status_message = "Release original port on selected group boundary";
          widget.request_pointer_capture();
          element.mark_paint_dirty();
          return true;
        }
      }
      state.status_message = "Select an original measured port inside the group";
      element.mark_paint_dirty();
      return true;
    }
    if (const auto source = hit_port(model, state, x, y, true)) {
      state.source_port = source->id;
      state.mode = GestureMode::Connect;
      widget.request_pointer_capture();
      element.mark_paint_dirty();
      return true;
    }
    if (const auto node = hit_node(model, state, x, y)) {
      state.selected_edge.clear();
      if (is_group_proxy(model, node->id)) {
        state.selected_node.clear();
        state.selected_nodes.clear();
        state.selected_group = node->id.substr(6);
        state.mode = GestureMode::ArmedGroup;
        state.status_message.clear();
        widget.request_pointer_capture();
        element.mark_paint_dirty();
        return true;
      }
      state.selected_group.clear(); // A node click supersedes prior group selection.
      if (event.mods & static_cast<int>(gUIkits::KeyMod::Shift)) {
        // Shift+Click is selection-only, never an implicit drag. A multi-
        // selection is a short list of stable original NodeIds, not UI parts.
        const auto found = std::find(state.selected_nodes.begin(),
                                     state.selected_nodes.end(), node->id);
        if (found == state.selected_nodes.end()) {
          if (state.selected_nodes.size() >= 256) {
            state.status_message = "Selection exceeds native graph budget";
          } else {
            state.selected_nodes.push_back(node->id);
            state.selected_node = node->id;
            state.status_message.clear();
          }
        } else {
          state.selected_nodes.erase(found);
          state.selected_node = state.selected_nodes.empty() ? "" :
                                state.selected_nodes.back();
          state.status_message.clear();
        }
        element.mark_paint_dirty();
        return true;
      }
      state.selected_node = node->id;
      state.selected_nodes.assign(1, node->id);
      if (!node->locked) {
        // Reserve capture for the gesture, but do NOT begin a document
        // transaction until the pointer moves beyond the CSS-pixel threshold.
        // A normal click must not generate an Undo entry or dirty routes.
        state.mode = GestureMode::ArmedNode;
        state.status_message.clear();
        widget.request_pointer_capture();
      } else {
        state.status_message = "Node is locked";
      }
      element.mark_paint_dirty();
      return true;
    }
    const bool additive = (event.mods & static_cast<int>(gUIkits::KeyMod::Shift)) != 0;
    if (auto edge = additive ? std::string{} : hit_edge(model, state, x, y);
        !edge.empty()) {
      state.selected_edge = std::move(edge);
      state.selected_node.clear();
      state.selected_nodes.clear();
      state.selected_group.clear();
      state.status_message.clear();
      element.mark_paint_dirty();
      return true;
    }
    // Blank primary down arms a Box-owned rubber-band gesture. Unlike an
    // eager blank deselect, this does NOT change stable selection until
    // MouseUp. Escape/FocusOut can cancel with no partial UI/document edit.
    state.marquee_additive = additive;
    state.mode = GestureMode::ArmedMarquee;
    state.status_message.clear();
    widget.request_pointer_capture();
    element.mark_paint_dirty();
    return true;
  }

  if (event.type == EventType::MouseMove) {
    if (state.mode == GestureMode::Idle) return false;
    if (state.mode == GestureMode::ArmedMarquee ||
        state.mode == GestureMode::Marquee) {
      const double dx = x - state.press_x, dy = y - state.press_y;
      if (state.mode == GestureMode::ArmedMarquee &&
          dx * dx + dy * dy >
              kDragStartThresholdPx * kDragStartThresholdPx)
        state.mode = GestureMode::Marquee;
      element.mark_paint_dirty();
      return true;
    }
    if (state.mode == GestureMode::Pan) {
      state.view.pan_x += x - state.previous_x;
      state.view.pan_y += y - state.previous_y;
      state.previous_x = x;
      state.previous_y = y;
    } else if (state.mode == GestureMode::ArmedNode ||
               state.mode == GestureMode::MoveNode ||
               state.mode == GestureMode::ArmedGroup ||
               state.mode == GestureMode::MoveGroup) {
      const double dx = x - state.press_x, dy = y - state.press_y;
      if (state.mode == GestureMode::ArmedNode ||
          state.mode == GestureMode::ArmedGroup) {
        if (dx * dx + dy * dy <=
            kDragStartThresholdPx * kDragStartThresholdPx) {
          return true; // Still a click, not a graph-document preview.
        }
        const bool group = state.mode == GestureMode::ArmedGroup;
        const auto started = group
            ? model.begin_group_move(state.selected_group)
            : model.begin_move(state.selected_node);
        if (!started) {
          state.status_message = started.message;
          cancel(state, model, widget, element);
          return true;
        }
        state.mode = group ? GestureMode::MoveGroup : GestureMode::MoveNode;
      }
      const auto status = model.preview_move(
          dx / state.view.zoom, dy / state.view.zoom);
      if (!status) state.status_message = status.message;
    }
    element.mark_paint_dirty();
    return true;
  }

  if (event.type == EventType::MouseUp && state.mode != GestureMode::Idle) {
    // Any unpaired MouseUp cancels rather than leaving an uncaptured gesture.
    const bool matching = (state.mode == GestureMode::Pan)
        ? event.button == MouseButton::Middle
        : event.button == MouseButton::Left;
    if (matching && (state.mode == GestureMode::ArmedMarquee ||
                     state.mode == GestureMode::Marquee)) {
      if (state.mode == GestureMode::Marquee) {
        state.selected_edge.clear();
        auto selected = marquee_original_nodes(model, state, element);
        if (state.marquee_additive) {
          for (auto &id : selected)
            if (std::find(state.selected_nodes.begin(),
                          state.selected_nodes.end(), id) ==
                state.selected_nodes.end())
              state.selected_nodes.push_back(std::move(id));
        } else {
          state.selected_nodes = std::move(selected);
        }
        state.selected_node = state.selected_nodes.empty() ? "" :
                              state.selected_nodes.back();
        state.selected_group.clear();
      } else if (!state.marquee_additive) {
        // A true blank click still clears the selection, but does so only
        // when the matching release ends the temporary host capture.
        state.selected_node.clear();
        state.selected_nodes.clear();
        state.selected_group.clear();
        state.selected_edge.clear();
      }
      state.status_message.clear();
    } else if (matching && state.mode == GestureMode::MoveNode) {
      if (state.routing_mode == GraphCanvasRoutingMode::AsyncCommit) {
        double px = 0.0, py = 0.0;
        const bool has_position =
            model.preview_position(state.selected_node, px, py);
        const auto *original = find_node(model.snapshot(), state.selected_node);
        if (has_position && original) {
          const auto dx = px - original->x, dy = py - original->y;
          // Release the transaction preview BEFORE submitting a frozen
          // immutable snapshot; the worker may never read the live owner.
          model.cancel_move();
          const auto result = state.worker.submit_move(
              model, state.selected_node, dx, dy, state.mount_generation);
          state.routing_pending = static_cast<bool>(result);
          state.routing_state = result ? "pending" : "error";
          state.status_message = result ? "" : result.message;
        } else {
          model.cancel_move();
          state.routing_state = "error";
          state.status_message = "drag preview was not available";
        }
      } else {
        const auto status = model.commit_move();
        state.status_message = status ? "" : status.message;
      }
    } else if (matching && state.mode == GestureMode::MoveGroup) {
      // M2b: compound move is an atomic synchronous UI-owner commit.
      // AsyncCommit's existing native worker currently handles single nodes;
      // group async scheduling is a separate gate, not an implicit fallback.
      const auto status = model.commit_move();
      state.status_message = status ? "" : status.message;
    } else if (matching && state.mode == GestureMode::ArmedGroup) {
      // Subthreshold click toggles the existing stable group rather than
      // appending a useless move transaction to Undo/Redo.
      const auto &groups = model.snapshot().groups;
      const auto found = std::find_if(groups.begin(), groups.end(),
          [&](const GraphEditGroup &g) {
            return g.id == state.selected_group;
          });
      if (found != groups.end()) {
        const auto status = model.set_group_collapsed(
            found->id, !found->collapsed);
        state.status_message = status ? "" : status.message;
      } else {
        state.status_message = "Group was retired";
      }
    } else if (matching && state.mode == GestureMode::BindBoundary) {
      GraphEditNode measured;
      double wx = 0.0, wy = 0.0, px = 0.0, py = 0.0;
      graphlayout::Side side = graphlayout::Side::Auto;
      const auto group_status =
          model.group_world_rect(state.selected_group, measured);
      if (!group_status || !model.group_is_visible(state.selected_group) ||
          !state.view.to_world(x, y, wx, wy) ||
          !measure_group_border(measured, wx, wy, 8.0 / state.view.zoom,
                                side, px, py)) {
        state.status_message = group_status ?
            "Release on an unambiguous measured group border" :
            group_status.message;
      } else {
        // Reposition an existing binding using the SAME immutable PortId;
        // only a new binding receives a fresh bounded stable ID.
        std::string proxy_id;
        const auto &snapshot = model.snapshot();
        const auto group = std::find_if(
            snapshot.groups.begin(), snapshot.groups.end(),
            [&](const GraphEditGroup &g) {
              return g.id == state.selected_group;
            });
        if (group != snapshot.groups.end())
          for (const auto &existing : group->proxy_ports)
            if (existing.original_port_id == state.boundary_source_port)
              proxy_id = existing.id;
        if (proxy_id.empty()) {
          const auto prefix = "boundary-" +
              std::to_string(snapshot.revision);
          for (std::size_t attempt = 0; attempt <= snapshot.ports.size() +
                                                    snapshot.groups.size(); ++attempt) {
            const auto candidate = attempt == 0 ? prefix :
                prefix + "-" + std::to_string(attempt);
            bool used = std::any_of(snapshot.ports.begin(), snapshot.ports.end(),
                [&](const GraphEditPort &port) { return port.id == candidate; });
            for (const auto &g : snapshot.groups)
              for (const auto &binding : g.proxy_ports)
                if (binding.id == candidate) used = true;
            if (!used) { proxy_id = candidate; break; }
          }
        }
        if (proxy_id.empty()) {
          state.status_message = "Measured proxy PortId budget exhausted";
        } else {
          const GraphEditGroupProxyPort binding{
              proxy_id, state.boundary_source_port, side, px, py};
          const auto result = model.upsert_group_boundary_port(
              state.selected_group, binding);
          state.status_message = result ? "Group boundary measured" :
                                           result.message;
        }
      }
    } else if (matching && state.mode == GestureMode::Connect) {
      const auto target = hit_port(model, state, x, y, false);
      if (target) {
        std::string edge_id;
        bool used;
        do {
          edge_id = "edge-" + std::to_string(state.edge_sequence++);
          used = false;
          for (const auto &edge : model.snapshot().edges)
            if (edge.id == edge_id) used = true;
        } while (used);
        const auto status = model.connect(state.source_port, target->id,
                                          std::move(edge_id));
        state.status_message = status ? "" : status.message;
      } else {
        state.status_message = "Connection canceled (no input port)";
      }
    }
    cancel(state, model, widget, element);
    return true;
  }
  return false;
}

void poll_routing(Interaction &state, GraphEditDocument &document,
                  gUIkits::Element &element) {
  if (state.routing_mode != GraphCanvasRoutingMode::AsyncCommit) return;
  auto result = state.worker.poll(); // zero-time wait, on UI owner thread.
  if (!result) return;
  if (state.routing_pending) {
    auto status = document.accept_prepared_move(
        std::move(*result), state.mount_generation);
    state.routing_state = status ? "committed" : "error";
    state.status_message = status ? "Graph routing committed" : status.message;
  } else {
    // A canceled job may complete later. No result is ever applied to the
    // graph after Escape, FocusOut or scope cancellation.
    state.routing_state = "canceled";
  }
  state.routing_pending = false;
  sync_semantic_parts(document, state, element);
  element.mark_paint_dirty();
}

} // namespace

bool GraphCanvasViewport::to_local(double world_x, double world_y,
                                    double &local_x, double &local_y) const noexcept {
  if (!std::isfinite(world_x) || !std::isfinite(world_y) ||
      !std::isfinite(zoom) || !std::isfinite(pan_x) ||
      !std::isfinite(pan_y) || zoom < kMinZoom || zoom > kMaxZoom) return false;
  local_x = world_x * zoom + pan_x;
  local_y = world_y * zoom + pan_y;
  return std::isfinite(local_x) && std::isfinite(local_y);
}

bool GraphCanvasViewport::to_world(double local_x, double local_y,
                                    double &world_x, double &world_y) const noexcept {
  if (!std::isfinite(local_x) || !std::isfinite(local_y) ||
      !std::isfinite(zoom) || !std::isfinite(pan_x) ||
      !std::isfinite(pan_y) || zoom < kMinZoom || zoom > kMaxZoom) return false;
  world_x = (local_x - pan_x) / zoom;
  world_y = (local_y - pan_y) / zoom;
  return std::isfinite(world_x) && std::isfinite(world_y);
}

bool GraphCanvasViewport::zoom_at(double local_x, double local_y,
                                  double wheel_delta) noexcept {
  double world_x, world_y;
  if (!std::isfinite(wheel_delta) || wheel_delta == 0.0 ||
      !to_world(local_x, local_y, world_x, world_y)) return false;
  const double desired = std::clamp(zoom *
      std::pow(1.2, std::clamp(wheel_delta, -3.0, 3.0)), kMinZoom, kMaxZoom);
  const double next_x = local_x - world_x * desired;
  const double next_y = local_y - world_y * desired;
  if (!std::isfinite(next_x) || !std::isfinite(next_y)) return false;
  const bool changed = desired != zoom;
  zoom = desired;
  pan_x = next_x;
  pan_y = next_y;
  return changed;
}

gUIkits::WidgetRegistryError register_graph_canvas_widget(
    gUIkits::WidgetRegistry &registry, std::shared_ptr<GraphEditDocument> document,
    GraphCanvasRoutingMode mode) {
  if (!document) {
    return {gUIkits::WidgetRegistryErrorCode::InvalidFactory,
            "GraphCanvas requires one application-owned graph document"};
  }
  return registry.register_widget(
      "graph",
      [document = std::move(document), mode](const gUIkits::UiNodeDefinition &)
          -> std::unique_ptr<gUIkits::Widget> {
        auto state = std::make_shared<Interaction>();
        state->document = document;
        state->routing_mode = mode;
        state->mount_generation =
            next_graph_mount_generation.fetch_add(1, std::memory_order_relaxed);
        if (state->mount_generation == 0)
          throw std::overflow_error("GraphCanvas mount generation exhausted");
        gUIkits::NativeCanvasWidget::Callbacks callbacks;
        callbacks.paint = [document, state](
            const gUIkits::Element &element, gUIkits::RenderCommandList &commands) {
          paint_canvas(*document, *state, element, commands);
        };
        callbacks.input = [document, state](
            gUIkits::NativeCanvasWidget &widget, const gUIkits::Event &event,
            gUIkits::Element &element) {
          return handle_input(*state, *document, widget, event, element);
        };
        if (mode == GraphCanvasRoutingMode::AsyncCommit) {
          callbacks.frame = [document, state](float, gUIkits::Element &elem) {
            poll_routing(*state, *document, elem);
          };
        }
        callbacks.mount = [document, state](gUIkits::NativeCanvasWidget &widget,
                                            gUIkits::Element &host) {
          build_semantic_parts(widget, host, *document, *state);
        };
        callbacks.sync_semantics = [document, state](gUIkits::NativeCanvasWidget &,
                                                     gUIkits::Element &host) {
          sync_semantic_parts(*document, *state, host);
        };
        // The Box alone reconciles dynamic semantic leaves after
        // EventDispatcher/frame/layout borrowers retire. No Element* or
        // renderer handles cross this immutable document callback.
        callbacks.parts_revision = [document] {
          return document->snapshot().revision;
        };
        callbacks.desired_parts = [document] {
          return desired_graph_semantics(*document);
        };
        callbacks.owns_part_paint = [](std::string_view name) {
          // The draw commands paint nodes/ports; their Box Elements provide
          // CSS query, metadata and geometry without duplicate box painting.
          return name.substr(0, 5) == "node:" ||
                 name.substr(0, 5) == "port:";
        };
        return std::make_unique<GraphCanvasWidget>(std::move(callbacks), std::move(state));
      },
      gUIkits::UiContentModel::Empty);
}

GraphEditStatus layout_graph_canvas_selection(gUIkits::Element &host,
                                              GraphSelectionAxis axis,
                                              GraphSelectionLayout operation) {
  auto *widget = dynamic_cast<GraphCanvasWidget *>(host.widget);
  if (!widget) return {GraphEditError::InvalidInput, "The selected element is not a graph canvas"};
  return widget->arrange(host, axis, operation);
}

} // namespace charts::ui
