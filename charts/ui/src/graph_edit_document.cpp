#include <charts/ui/graph_edit_document.h>

#include <graphlayout/port_bindings.h>
#include <graphlayout/projection.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <exception>
#include <iterator>
#include <limits>
#include <map>
#include <set>
#include <utility>

namespace charts::ui {
namespace {

namespace gl = graphlayout;

GraphEditStatus reject(GraphEditError error, std::string message) {
  return {error, std::move(message)};
}

bool valid_id(const std::string &id) {
  return !id.empty() && id.size() <= 128;
}

// Remove every logical relationship owned by a retired original PortId.
// Do this on one uncommitted GraphEditSnapshot; the single publish() call
// routes/validates the resulting full graph and creates exactly one history
// entry, or leaves all previous state untouched on failure.
void prune_port_dependencies(GraphEditSnapshot &candidate,
                             const std::set<std::string> &removed) {
  candidate.edges.erase(
      std::remove_if(candidate.edges.begin(), candidate.edges.end(),
          [&](const GraphEditEdge &edge) {
            return removed.count(edge.source_port) ||
                   removed.count(edge.target_port);
          }),
      candidate.edges.end());
  for (auto &group : candidate.groups) {
    group.proxy_ports.erase(
        std::remove_if(group.proxy_ports.begin(), group.proxy_ports.end(),
            [&](const GraphEditGroupProxyPort &proxy) {
              return removed.count(proxy.original_port_id) != 0;
            }),
        group.proxy_ports.end());
  }
}

bool finite_geometry(const GraphEditNode &n) {
  constexpr double kMaxCoordinate = 1.0e6;
  return std::isfinite(n.x) && std::isfinite(n.y) &&
         std::isfinite(n.width) && std::isfinite(n.height) &&
         n.width > 0.0 && n.height > 0.0 &&
         std::abs(n.x) <= kMaxCoordinate &&
         std::abs(n.y) <= kMaxCoordinate &&
         n.width <= kMaxCoordinate && n.height <= kMaxCoordinate &&
         std::abs(n.x + n.width) <= kMaxCoordinate &&
         std::abs(n.y + n.height) <= kMaxCoordinate;
}

bool overlap(const GraphEditNode &a, const GraphEditNode &b) {
  return a.x < b.x + b.width && b.x < a.x + a.width &&
         a.y < b.y + b.height && b.y < a.y + a.height;
}

void set_committed_revisions(GraphEditSnapshot &snapshot,
                             std::uint64_t revision) noexcept {
  snapshot.revision = revision;
  snapshot.document_revision = revision;
  snapshot.geometry_revision = revision;
}


struct SweptObstacle {
  // Conservative broad-phase union of OLD and NEW clearance-inflated bounds.
  // Touching a boundary may over-invalidate but never silently reuse an edge
  // that the moved obstacle could block at the committed destination.
  double left = 0.0, top = 0.0, right = 0.0, bottom = 0.0;
};

SweptObstacle swept_clearance(const GraphEditNode &old_node,
                              const GraphEditNode &new_node,
                              double clearance) noexcept {
  return {std::min(old_node.x, new_node.x) - clearance,
          std::min(old_node.y, new_node.y) - clearance,
          std::max(old_node.x + old_node.width,
                   new_node.x + new_node.width) + clearance,
          std::max(old_node.y + old_node.height,
                   new_node.y + new_node.height) + clearance};
}

bool same_route_schema(const GraphEditSnapshot &a,
                       const GraphEditSnapshot &b) noexcept {
  // A compound-proxy route must never be reused as an original-node route.
  // M2a conservatively fully routes every group-containing transaction.
  if (!a.groups.empty() || !b.groups.empty()) return false;
  // Dynamic node/port insertion and dimension/port changes are NOT M1a.
  // Rebuild all on such changes; do not reuse routes with stale anchors.
  if (a.nodes.size() != b.nodes.size() ||
      a.ports.size() != b.ports.size()) return false;
  for (std::size_t i = 0; i < a.nodes.size(); ++i) {
    const auto &x = a.nodes[i], &y = b.nodes[i];
    if (x.id != y.id || x.width != y.width || x.height != y.height)
      return false;
  }
  for (std::size_t i = 0; i < a.ports.size(); ++i) {
    const auto &x = a.ports[i], &y = b.ports[i];
    if (x.id != y.id || x.node_id != y.node_id ||
        x.side != y.side || x.local_x != y.local_x ||
        x.local_y != y.local_y || x.output != y.output) return false;
  }
  return true;
}

GraphEditError routing_error(gl::RouteError error) {
  switch (error) {
  case gl::RouteError::CapacityExceeded: return GraphEditError::CapacityExceeded;
  case gl::RouteError::NoPath: return GraphEditError::NoPath;
  case gl::RouteError::InternalInvariant: return GraphEditError::InternalInvariant;
  default: return GraphEditError::InvalidGeometry;
  }
}

// Bounded, allocation-free ancestry checks permit safe calls from the
// noexcept Box paint/semantic preview path. A cycle fails validation before
// any candidate is published; these helpers also stop after N+1 hops.
const GraphEditGroup *find_group(const GraphEditSnapshot &snapshot,
                                 std::string_view id) noexcept {
  for (const auto &group : snapshot.groups)
    if (group.id.size() == id.size() &&
        std::equal(group.id.begin(), group.id.end(), id.begin()))
      return &group;
  return nullptr;
}

bool descendant_or_self(const GraphEditSnapshot &snapshot,
                        std::string_view candidate,
                        std::string_view ancestor) noexcept {
  auto current = candidate;
  for (std::size_t hops = 0; hops <= snapshot.groups.size(); ++hops) {
    if (current == ancestor) return true;
    const auto *group = find_group(snapshot, current);
    if (!group || group->parent_group_id.empty()) return false;
    current = group->parent_group_id;
  }
  return false;
}

bool world_origin(const GraphEditSnapshot &snapshot, std::string_view group_id,
                  double &world_x, double &world_y) noexcept {
  const GraphEditGroup *group = find_group(snapshot, group_id);
  if (!group) return false;
  double x = 0.0, y = 0.0;
  for (std::size_t hops = 0; hops <= snapshot.groups.size(); ++hops) {
    x += group->x;
    y += group->y;
    if (!std::isfinite(x) || !std::isfinite(y)) return false;
    if (group->parent_group_id.empty()) {
      world_x = x;
      world_y = y;
      return true;
    }
    group = find_group(snapshot, group->parent_group_id);
    if (!group) return false;
  }
  return false;
}

bool group_ancestors_expanded(const GraphEditSnapshot &snapshot,
                             std::string_view group_id) noexcept {
  const auto *group = find_group(snapshot, group_id);
  if (!group) return false;
  for (std::size_t hops = 0; hops <= snapshot.groups.size(); ++hops) {
    if (group->parent_group_id.empty()) return true;
    group = find_group(snapshot, group->parent_group_id);
    if (!group || group->collapsed) return false;
  }
  return false;
}

const GraphEditGroup *direct_owner(const GraphEditSnapshot &snapshot,
                                   std::string_view node_id) noexcept {
  for (const auto &group : snapshot.groups)
    for (const auto &member : group.member_node_ids)
      if (member.size() == node_id.size() &&
          std::equal(member.begin(), member.end(), node_id.begin()))
        return &group;
  return nullptr;
}

bool belongs_to_subtree(const GraphEditSnapshot &snapshot,
                        std::string_view node_id,
                        std::string_view group_id) noexcept {
  const auto *owner = direct_owner(snapshot, node_id);
  return owner && descendant_or_self(snapshot, owner->id, group_id);
}

const GraphEditGroup *outermost_collapsed_owner(
    const GraphEditSnapshot &snapshot, std::string_view node_id) noexcept {
  const auto *group = direct_owner(snapshot, node_id);
  const GraphEditGroup *effective = nullptr;
  for (std::size_t hops = 0; group && hops <= snapshot.groups.size(); ++hops) {
    if (group->collapsed) effective = group;
    if (group->parent_group_id.empty()) break;
    group = find_group(snapshot, group->parent_group_id);
  }
  return effective;
}

GraphEditStatus project_visible_graph(const GraphEditSnapshot &source,
                                      GraphEditSnapshot &view) {
  // The logical graph retains every real node and edge, even when collapsed.
  // Keep native GraphOrthogonal's exact budgets; no virtual capacity increase.
  if (source.nodes.size() > 256 || source.edges.size() > 1024 ||
      source.ports.size() > 4096 || source.groups.size() > 256)
    return reject(GraphEditError::CapacityExceeded,
                  "compound document exceeds native graph budget");

  gl::Layout original_layout;
  std::map<std::string, const GraphEditNode *> nodes;
  std::map<std::string, std::size_t> node_indices;
  for (const auto &node : source.nodes) {
    if (!valid_id(node.id) || !finite_geometry(node) ||
        !nodes.emplace(node.id, &node).second)
      return reject(GraphEditError::InvalidInput,
                    "compound document has invalid or duplicate node");
    node_indices.emplace(node.id, original_layout.nodes.size());
    original_layout.nodes.push_back(
        {node.x, node.y, node.width, node.height, 0, 0});
  }
  // Validate the independently persisted original graph, rather than only
  // the smaller visible collapse projection.
  for (std::size_t i = 0; i < source.nodes.size(); ++i)
    for (std::size_t j = i + 1; j < source.nodes.size(); ++j)
      if (overlap(source.nodes[i], source.nodes[j]))
        return reject(GraphEditError::InvalidGeometry,
                      "original group member rectangles overlap");

  std::map<std::string, const GraphEditPort *> ports;
  std::vector<gl::MeasuredNamedPort> original_measurements;
  for (const auto &port : source.ports) {
    const auto n = node_indices.find(port.node_id);
    if (!valid_id(port.id) || n == node_indices.end() ||
        !ports.emplace(port.id, &port).second)
      return reject(GraphEditError::InvalidInput,
                    "compound document has duplicate or orphan port");
    if (!std::isfinite(port.local_x) || !std::isfinite(port.local_y))
      return reject(GraphEditError::InvalidGeometry,
                    "nonfinite original port measurement");
    original_measurements.push_back(
        {n->second, port.id, port.side, {port.local_x, port.local_y}});
  }
  gl::NamedPortBindings original_bindings;
  const auto originals = gl::bind_named_ports(
      original_layout, original_measurements, original_bindings);
  if (!originals)
    return reject(GraphEditError::InvalidGeometry,
                  "invalid original measured port: " + originals.message);

  std::set<std::string> edge_ids;
  for (const auto &edge : source.edges) {
    const auto a = ports.find(edge.source_port);
    const auto b = ports.find(edge.target_port);
    if (!valid_id(edge.id) || !edge_ids.insert(edge.id).second ||
        a == ports.end() || b == ports.end() ||
        !a->second->output || b->second->output)
      return reject(GraphEditError::InvalidInput,
                    "invalid original logical edge or endpoint");
  }

  std::map<std::string, const GraphEditGroup *> groups;
  for (const auto &group : source.groups) {
    const std::string proxy_id = "group@" + group.id;
    if (!valid_id(group.id) || !valid_id(proxy_id) ||
        !groups.emplace(group.id, &group).second ||
        nodes.count(proxy_id) ||
        !std::isfinite(group.x) || !std::isfinite(group.y))
      return reject(GraphEditError::InvalidInput,
                    "invalid or duplicate group identity/local origin");
  }
  // Validate parent references and detect EVERY cycle regardless of the
  // collapsed state; malformed hidden data must not become a valid snapshot.
  for (const auto &group : source.groups) {
    std::set<std::string> seen;
    auto *current = &group;
    while (current) {
      if (!seen.insert(current->id).second)
        return reject(GraphEditError::InvalidInput,
                      "cyclic group hierarchy");
      if (current->parent_group_id.empty()) break;
      const auto parent = groups.find(current->parent_group_id);
      if (parent == groups.end())
        return reject(GraphEditError::InvalidInput,
                      "group parent ID does not exist");
      current = parent->second;
    }
  }

  std::map<std::string, GraphEditNode> world_groups;
  for (const auto &group : source.groups) {
    double x = 0.0, y = 0.0;
    if (!world_origin(source, group.id, x, y))
      return reject(GraphEditError::InvalidGeometry,
                    "nonfinite or unresolved group local transform");
    GraphEditNode measured{"group@" + group.id, x, y,
                           group.width, group.height, true};
    if (!finite_geometry(measured))
      return reject(GraphEditError::InvalidGeometry,
                    "invalid resolved group world rectangle");
    world_groups.emplace(group.id, std::move(measured));
  }

  std::map<std::string, std::string> membership;
  std::set<std::string> all_proxy_ids;
  for (const auto &group : source.groups) {
    for (const auto &id : group.member_node_ids) {
      if (nodes.find(id) == nodes.end() ||
          !membership.emplace(id, group.id).second)
        return reject(GraphEditError::InvalidInput,
                      "missing or multiply owned leaf node");
    }
    std::set<std::string> local_port_sources;
    gl::Layout proxy_layout;
    const auto &rect = world_groups.at(group.id);
    proxy_layout.nodes.push_back(
        {rect.x, rect.y, rect.width, rect.height, 0, 0});
    std::vector<gl::MeasuredNamedPort> boundary;
    for (const auto &binding : group.proxy_ports) {
      if (!valid_id(binding.id) ||
          ports.find(binding.original_port_id) == ports.end() ||
          !all_proxy_ids.insert(binding.id).second ||
          ports.count(binding.id) ||
          !local_port_sources.insert(binding.original_port_id).second)
        return reject(GraphEditError::InvalidInput,
                      "invalid or duplicate stable proxy-port binding");
      boundary.push_back(
          {0, binding.id, binding.side,
           {binding.local_x, binding.local_y}});
    }
    if (!boundary.empty()) {
      gl::NamedPortBindings checked;
      const auto bound = gl::bind_named_ports(
          proxy_layout, boundary, checked);
      if (!bound)
        return reject(GraphEditError::InvalidGeometry,
                      "invalid measured group boundary: " + bound.message);
    }
  }
  // A proxy may map a direct leaf or any descendant leaf, but never an
  // unrelated leaf (even if the proxy is currently expanded/hidden).
  for (const auto &group : source.groups) {
    for (const auto &binding : group.proxy_ports) {
      const auto *port = ports.at(binding.original_port_id);
      const auto member = membership.find(port->node_id);
      if (member == membership.end() ||
          !descendant_or_self(source, member->second, group.id))
        return reject(GraphEditError::InvalidInput,
                      "proxy port is not owned by this group subtree");
    }
  }

  std::map<std::string, std::string> hidden_members;
  for (const auto &node : source.nodes) {
    const auto *collapsed = outermost_collapsed_owner(source, node.id);
    if (collapsed) hidden_members.emplace(node.id, collapsed->id);
  }

  view = {};
  view.revision = source.revision;
  view.document_revision = source.document_revision;
  view.geometry_revision = source.geometry_revision;
  view.routes = source.routes;
  for (const auto &node : source.nodes)
    if (!hidden_members.count(node.id)) view.nodes.push_back(node);
  for (const auto &port : source.ports)
    if (!hidden_members.count(port.node_id)) view.ports.push_back(port);
  for (const auto &group : source.groups) {
    if (!group.collapsed || !group_ancestors_expanded(source, group.id))
      continue;
    view.nodes.push_back(world_groups.at(group.id));
    for (const auto &binding : group.proxy_ports) {
      const auto *original = ports.at(binding.original_port_id);
      view.ports.push_back({binding.id, "group@" + group.id,
                            binding.side, binding.local_x,
                            binding.local_y, original->output});
    }
  }

  for (const auto &edge : source.edges) {
    const auto *from = ports.at(edge.source_port);
    const auto *to = ports.at(edge.target_port);
    const auto ga = hidden_members.find(from->node_id);
    const auto gb = hidden_members.find(to->node_id);
    if (ga != hidden_members.end() && gb != hidden_members.end() &&
        ga->second == gb->second)
      continue; // Internal logical edge remains persisted but is not drawn.
    GraphEditEdge visible_edge = edge;
    const auto bind_visible = [&](const std::string &group_id,
                                  const std::string &original_id,
                                  std::string &visible_port) {
      const auto *group = groups.at(group_id);
      const auto binding = std::find_if(
          group->proxy_ports.begin(), group->proxy_ports.end(),
          [&](const GraphEditGroupProxyPort &port) {
            return port.original_port_id == original_id;
          });
      if (binding == group->proxy_ports.end()) return false;
      visible_port = binding->id;
      return true;
    };
    if (ga != hidden_members.end() &&
        !bind_visible(ga->second, edge.source_port, visible_edge.source_port))
      return reject(GraphEditError::InvalidInput,
                    "missing explicit outermost source boundary mapping");
    if (gb != hidden_members.end() &&
        !bind_visible(gb->second, edge.target_port, visible_edge.target_port))
      return reject(GraphEditError::InvalidInput,
                    "missing explicit outermost target boundary mapping");
    view.edges.push_back(std::move(visible_edge));
  }
  return {};
}

} // namespace

GraphEditStatus GraphEditDocument::build_route_index(
    const GraphEditSnapshot &snapshot,
    std::vector<IndexedRouteSegment> &index,
    std::vector<IndexedRouteSegment> &index_y) {
  // Fail closed above a fixed bend budget instead of unbounded allocations.
  // This does NOT increase the native GraphOrthogonal 256/1024 caps.
  constexpr std::size_t kMaximumSegments = 131072;
  index.clear();
  for (const auto &route : snapshot.routes) {
    if (route.points.size() < 2)
      return reject(GraphEditError::InternalInvariant,
                    "indexed committed route is empty");
    for (std::size_t j = 1; j < route.points.size(); ++j) {
      const auto a = route.points[j - 1], b = route.points[j];
      if (!std::isfinite(a.x) || !std::isfinite(a.y) ||
          !std::isfinite(b.x) || !std::isfinite(b.y) ||
          (a.x != b.x && a.y != b.y) ||
          (a.x == b.x && a.y == b.y)) {
        return reject(GraphEditError::InternalInvariant,
                      "invalid indexed orthogonal segment");
      }
      if (index.size() == kMaximumSegments)
        return reject(GraphEditError::CapacityExceeded,
                      "bounded route segment index exceeded capacity");
      index.push_back({route.edge_id, std::min(a.x, b.x),
                       std::max(a.x, b.x), std::min(a.y, b.y),
                       std::max(a.y, b.y), 0.0, 0.0});
    }
  }
  std::sort(index.begin(), index.end(),
            [](const IndexedRouteSegment &a, const IndexedRouteSegment &b) {
              if (a.left != b.left) return a.left < b.left;
              if (a.right != b.right) return a.right < b.right;
              if (a.top != b.top) return a.top < b.top;
              if (a.bottom != b.bottom) return a.bottom < b.bottom;
              return a.edge_id < b.edge_id;
            });
  double maximum = -std::numeric_limits<double>::infinity();
  for (auto &segment : index) {
    maximum = std::max(maximum, segment.right);
    segment.prefix_max_right = maximum;
  }
  index_y = index;
  std::sort(index_y.begin(), index_y.end(),
            [](const IndexedRouteSegment &a, const IndexedRouteSegment &b) {
              if (a.top != b.top) return a.top < b.top;
              if (a.bottom != b.bottom) return a.bottom < b.bottom;
              if (a.left != b.left) return a.left < b.left;
              if (a.right != b.right) return a.right < b.right;
              return a.edge_id < b.edge_id;
            });
  double max_bottom = -std::numeric_limits<double>::infinity();
  for (auto &seg : index_y) {
    max_bottom = std::max(max_bottom, seg.bottom);
    seg.prefix_max_bottom = max_bottom;
  }
  return {};
}

GraphEditStatus GraphEditDocument::validate_and_route(
    GraphEditSnapshot &next, const GraphEditSnapshot *previous,
    const std::vector<IndexedRouteSegment> *previous_index,
    const std::vector<IndexedRouteSegment> *previous_index_y,
    GraphRouteUpdateStats &stats) {
  stats = {};
  if (!next.groups.empty()) {
    // Normalize stable ID ordering in the persisted document as well as the
    // transient solver view; input permutations cannot affect Undo replay.
    const auto by_id = [](const auto &a, const auto &b) {
      return a.id < b.id;
    };
    std::sort(next.nodes.begin(), next.nodes.end(), by_id);
    std::sort(next.ports.begin(), next.ports.end(), by_id);
    std::sort(next.edges.begin(), next.edges.end(), by_id);
    std::sort(next.groups.begin(), next.groups.end(), by_id);
    for (auto &group : next.groups) {
      std::sort(group.member_node_ids.begin(), group.member_node_ids.end());
      std::sort(group.proxy_ports.begin(), group.proxy_ports.end(), by_id);
    }
    GraphEditSnapshot visible;
    const auto projected = project_visible_graph(next, visible);
    if (!projected) return projected;
    // The sole native GraphLayout receives one flat, measured view. M2a does
    // not try to reuse old routes across a compound-proxy transition.
    const auto routed = validate_and_route(
        visible, nullptr, nullptr, nullptr, stats);
    if (!routed) return routed;
    next.routes = std::move(visible.routes);
    return {};
  }
  // The existing geometric router's bounds remain hard constraints, even if
  // the caller could draw a larger graph without routing any connectors.
  if (next.nodes.size() > 256 || next.edges.size() > 1024 ||
      next.ports.size() > 4096) {
    return reject(GraphEditError::CapacityExceeded,
                  "graph exceeds the native routing or port capacity");
  }

  auto by_id = [](const auto &a, const auto &b) { return a.id < b.id; };
  std::sort(next.nodes.begin(), next.nodes.end(), by_id);
  std::sort(next.ports.begin(), next.ports.end(), by_id);
  std::sort(next.edges.begin(), next.edges.end(), by_id);

  gl::Layout layout;
  layout.nodes.reserve(next.nodes.size());
  std::map<std::string, std::size_t> node_indices;
  for (const auto &node : next.nodes) {
    if (!valid_id(node.id) ||
        !node_indices.emplace(node.id, layout.nodes.size()).second) {
      return reject(GraphEditError::InvalidInput, "duplicate or invalid node ID");
    }
    if (!finite_geometry(node)) {
      return reject(GraphEditError::InvalidGeometry, "nonfinite or invalid node rectangle");
    }
    layout.nodes.push_back({node.x, node.y, node.width, node.height, 0, 0});
  }
  for (std::size_t i = 0; i < next.nodes.size(); ++i) {
    for (std::size_t j = i + 1; j < next.nodes.size(); ++j) {
      if (overlap(next.nodes[i], next.nodes[j])) {
        return reject(GraphEditError::InvalidGeometry,
                      "node rectangles overlap");
      }
    }
  }

  std::map<std::string, const GraphEditPort *> port_by_id;
  std::vector<gl::MeasuredNamedPort> measurements;
  measurements.reserve(next.ports.size());
  for (const auto &port : next.ports) {
    const auto node = node_indices.find(port.node_id);
    if (!valid_id(port.id) || node == node_indices.end() ||
        !port_by_id.emplace(port.id, &port).second) {
      return reject(GraphEditError::InvalidInput, "duplicate port ID or missing node");
    }
    if (!std::isfinite(port.local_x) || !std::isfinite(port.local_y)) {
      return reject(GraphEditError::InvalidGeometry, "nonfinite local port anchor");
    }
    measurements.push_back(
        {node->second, port.id, port.side, {port.local_x, port.local_y}});
  }

  gl::NamedPortBindings bindings;
  const auto bound = gl::bind_named_ports(layout, measurements, bindings);
  if (!bound) {
    return reject(bound.error == gl::NamedPortError::CapacityExceeded
                      ? GraphEditError::CapacityExceeded : GraphEditError::InvalidGeometry,
                  "invalid measured boundary port: " + bound.message);
  }

  std::vector<gl::RouteRequest> requests;
  requests.reserve(next.edges.size());
  std::string previous_edge_id;
  for (const auto &edge : next.edges) {
    if (!valid_id(edge.id) || (!previous_edge_id.empty() &&
                               previous_edge_id == edge.id)) {
      return reject(GraphEditError::InvalidInput, "duplicate or invalid edge ID");
    }
    previous_edge_id = edge.id;
    const auto source = port_by_id.find(edge.source_port);
    const auto target = port_by_id.find(edge.target_port);
    if (source == port_by_id.end() || target == port_by_id.end() ||
        !source->second->output || target->second->output) {
      return reject(GraphEditError::InvalidInput, "edge requires real output and input ports");
    }
    const auto source_node = node_indices.find(source->second->node_id);
    const auto target_node = node_indices.find(target->second->node_id);
    const auto *from = gl::find_named_port(bindings, source_node->second,
                                           source->second->id);
    const auto *to = gl::find_named_port(bindings, target_node->second,
                                         target->second->id);
    if (!from || !to) {
      return reject(GraphEditError::InvalidGeometry, "edge port was not measured");
    }
    requests.push_back({from->port, to->port});
  }

  stats.total_routes = next.edges.size();
  const bool reuse_allowed =
      previous && previous_index && previous_index_y &&
      previous_index->size() == previous_index_y->size() &&
      previous->revision != 0 &&
      same_route_schema(*previous, next) &&
      previous->routes.size() == previous->edges.size();
  stats.full_rebuild = !reuse_allowed;

  // The immutable previous-revision index narrows swept-obstacle tests by
  // x using prefix maximum-right bounds, followed by inclusive y overlap.
  // All cached and newly routed paths still receive full postcondition checks.
  std::set<std::string> moved_nodes;
  std::vector<SweptObstacle> swept_obstacles;
  std::map<std::string, const GraphEditEdge *> old_edges;
  std::map<std::string, const GraphEditRoute *> old_routes;
  std::set<std::string> swept_dirty_edges;
  if (reuse_allowed) {
    stats.queried_segments = previous_index->size();
    for (std::size_t i = 0; i < next.nodes.size(); ++i) {
      const auto &before = previous->nodes[i], &after = next.nodes[i];
      if (before.x == after.x && before.y == after.y) continue;
      moved_nodes.insert(after.id);
      swept_obstacles.push_back(swept_clearance(before, after, 8.0));
    }
    for (const auto &edge : previous->edges) old_edges.emplace(edge.id, &edge);
    for (const auto &route : previous->routes)
      old_routes.emplace(route.edge_id, &route);
    for (const auto &region : swept_obstacles) {
      ++stats.index_queries;
      // Evaluate both axis intervals from the SAME committed revision.
      // Use the smaller interval, then verify both dimensions. Inclusive
      // boundaries deliberately over-invalidate instead of missing a route.
      const auto x_upper = std::upper_bound(
          previous_index->begin(), previous_index->end(), region.right,
          [](double right, const IndexedRouteSegment &seg) {
            return right < seg.left;
          });
      const auto x_lower = std::lower_bound(
          previous_index->begin(), x_upper, region.left,
          [](const IndexedRouteSegment &seg, double left) {
            return seg.prefix_max_right < left;
          });
      const auto y_upper = std::upper_bound(
          previous_index_y->begin(), previous_index_y->end(), region.bottom,
          [](double bottom, const IndexedRouteSegment &seg) {
            return bottom < seg.top;
          });
      const auto y_lower = std::lower_bound(
          previous_index_y->begin(), y_upper, region.top,
          [](const IndexedRouteSegment &seg, double top) {
            return seg.prefix_max_bottom < top;
          });
      const bool use_y = (y_upper - y_lower) < (x_upper - x_lower);
      if (use_y) ++stats.y_axis_queries;
      const auto inspect = [&](const IndexedRouteSegment &seg) {
        ++stats.segment_candidates;
        if (seg.left <= region.right && seg.right >= region.left &&
            seg.top <= region.bottom && seg.bottom >= region.top)
          swept_dirty_edges.insert(seg.edge_id);
      };
      if (use_y) {
        for (auto it = y_lower; it != y_upper; ++it) inspect(*it);
      } else {
        for (auto it = x_lower; it != x_upper; ++it) inspect(*it);
      }
    }
  }

  std::vector<std::size_t> dirty_indices;
  std::vector<gl::RouteRequest> dirty_requests;
  gl::Routes combined;
  combined.edges.resize(next.edges.size());
  for (std::size_t i = 0; i < next.edges.size(); ++i) {
    const auto &edge = next.edges[i];
    bool incident = !reuse_allowed;
    const GraphEditRoute *prior_route = nullptr;
    if (reuse_allowed) {
      const auto prior_edge = old_edges.find(edge.id);
      const auto route = old_routes.find(edge.id);
      incident = prior_edge == old_edges.end() ||
                 prior_edge->second->source_port != edge.source_port ||
                 prior_edge->second->target_port != edge.target_port ||
                 route == old_routes.end();
      if (!incident) {
        const auto *from = port_by_id.at(edge.source_port);
        const auto *to = port_by_id.at(edge.target_port);
        incident = moved_nodes.count(from->node_id) != 0 ||
                   moved_nodes.count(to->node_id) != 0;
      }
      if (!incident) prior_route = route->second;
    }

    const bool obstructed = prior_route &&
                            swept_dirty_edges.count(edge.id) != 0;
    if (incident || obstructed) {
      dirty_indices.push_back(i);
      dirty_requests.push_back(requests[i]);
      if (incident) ++stats.incident_invalidated;
      else ++stats.obstacle_invalidated;
    } else {
      // Reuse the exact prior polyline in request-index order. This is only
      // provisional; the full combined postcondition is checked below.
      combined.edges[i].points = prior_route->points;
      ++stats.reused;
    }
  }

  if (!dirty_requests.empty()) {
    // IMPORTANT: same full layout, all of the new obstacle rectangles.
    // Never remove distant obstacles to make a partial route "succeed".
    gl::Routes rerouted;
    const auto status = gl::route_orthogonal(layout, dirty_requests, rerouted);
    if (!status) {
      return reject(routing_error(status.error),
                    "incremental route rejected: " + status.message);
    }
    if (rerouted.edges.size() != dirty_indices.size()) {
      return reject(GraphEditError::InternalInvariant,
                    "incremental router returned an incomplete edge batch");
    }
    for (std::size_t j = 0; j < dirty_indices.size(); ++j) {
      combined.edges[dirty_indices[j]] = std::move(rerouted.edges[j]);
    }
  }
  stats.rerouted = dirty_indices.size();

  // Mandatory complete-graph proof for every reused AND new route before
  // publishing any new positions, routes or Undo history. A missed dependency
  // fails the transaction; there is no silent full reroute/straight fallback.
  const auto checked = gl::validate_orthogonal_routes(layout, requests, combined);
  if (!checked) {
    return reject(GraphEditError::InvalidGeometry,
                  "combined graph route validation failed at edge " +
                  std::to_string(checked.route_index) + ": " + checked.message);
  }
  next.routes.clear();
  next.routes.reserve(next.edges.size());
  for (std::size_t i = 0; i < next.edges.size(); ++i) {
    next.routes.push_back({next.edges[i].id, std::move(combined.edges[i].points)});
  }
  return {};
}

GraphEditStatus GraphEditDocument::initialize(GraphEditSnapshot initial) {
  if (move_) return reject(GraphEditError::Busy, "cannot replace an active edit");
  // Replacement MUST consume a new revision. Reusing revision 1 could let a
  // worker from an earlier document incarnation pass a stale acceptance gate.
  if (committed_.revision == std::numeric_limits<std::uint64_t>::max())
    return reject(GraphEditError::CapacityExceeded, "graph revision exhausted");
  const auto next_revision = committed_.revision + 1;
  GraphRouteUpdateStats prepared_stats;
  const auto status = validate_and_route(initial, nullptr, nullptr, nullptr,
                                         prepared_stats);
  if (!status) return status;
  std::vector<IndexedRouteSegment> index, index_y;
  const auto indexed = build_route_index(initial, index, index_y);
  if (!indexed) return indexed;
  set_committed_revisions(initial, next_revision);
  prepared_stats.committed_revision = initial.revision;
  prepared_stats.indexed_segments = index.size();
  committed_ = std::move(initial);
  route_stats_ = prepared_stats;
  route_segments_.swap(index);
  route_segments_y_.swap(index_y);
  route_index_revision_ = committed_.revision;
  undo_.clear();
  redo_.clear();
  return {};
}

GraphEditStatus GraphEditDocument::begin_move(std::string_view id) {
  if (move_) return reject(GraphEditError::Busy, "another gesture is active");
  if (outermost_collapsed_owner(committed_, id))
    return reject(GraphEditError::LockedNode,
                  "node is hidden by a collapsed ancestor group");
  for (const auto &node : committed_.nodes) {
    if (node.id != id) continue;
    if (node.locked) return reject(GraphEditError::LockedNode, "node is locked");
    move_ = MovePreview{node.id, node.x, node.y, node.x, node.y};
    return {};
  }
  return reject(GraphEditError::MissingNode, "unknown stable node ID");
}

GraphEditStatus GraphEditDocument::begin_group_move(
    std::string_view group_id) {
  if (move_) return reject(GraphEditError::Busy, "another gesture is active");
  const auto *group = find_group(committed_, group_id);
  if (!group) return reject(GraphEditError::MissingGroup,
                            "unknown stable group ID");
  if (!group_ancestors_expanded(committed_, group_id))
    return reject(GraphEditError::LockedNode,
                  "group is hidden by a collapsed ancestor");

  // A parent's single gesture owns every descendant leaf, including locked
  // children that could otherwise bypass ordinary node-move constraints.
  for (const auto &node : committed_.nodes)
    if (belongs_to_subtree(committed_, node.id, group_id) && node.locked)
      return reject(GraphEditError::LockedNode,
                    "group subtree contains a locked original node");

  double x = 0.0, y = 0.0;
  if (!world_origin(committed_, group_id, x, y))
    return reject(GraphEditError::InvalidGeometry,
                  "cannot resolve group parent-local transform");
  move_ = MovePreview{group->id, x, y, x, y, true};
  return {};
}

GraphEditStatus GraphEditDocument::preview_move(double dx, double dy) {
  if (!move_) return reject(GraphEditError::Conflict, "no active move gesture");
  const double x = move_->original_x + dx;
  const double y = move_->original_y + dy;
  if (!std::isfinite(x) || !std::isfinite(y) ||
      std::abs(x) > 1.0e6 || std::abs(y) > 1.0e6)
    return reject(GraphEditError::InvalidGeometry,
                  "invalid drag preview coordinates");
  if (move_->group) {
    if (!find_group(committed_, move_->id))
      return reject(GraphEditError::MissingGroup,
                    "group was retired during the gesture");
    // All descendants translate rigidly in world space. The nested group
    // origins themselves stay parent-local; only their world projection
    // shifts until the owner commits the parent translation.
    for (const auto &group : committed_.groups) {
      if (!descendant_or_self(committed_, group.id, move_->id)) continue;
      double gx = 0.0, gy = 0.0;
      if (!world_origin(committed_, group.id, gx, gy))
        return reject(GraphEditError::InvalidGeometry,
                      "invalid descendant local group transform");
      const GraphEditNode moved{"group@" + group.id, gx + dx, gy + dy,
                                group.width, group.height, true};
      if (!finite_geometry(moved))
        return reject(GraphEditError::InvalidGeometry,
                      "descendant group leaves geometry bounds");
    }
    for (const auto &node : committed_.nodes) {
      if (!belongs_to_subtree(committed_, node.id, move_->id)) continue;
      GraphEditNode moved = node;
      moved.x += dx;
      moved.y += dy;
      if (!finite_geometry(moved))
        return reject(GraphEditError::InvalidGeometry,
                      "descendant node leaves geometry bounds");
    }
  }
  move_->x = x;
  move_->y = y;
  return {};
}

bool GraphEditDocument::preview_position(std::string_view id, double &x,
                                          double &y) const noexcept {
  if (!move_) return false;
  if (!move_->group) {
    if (id != move_->id) return false;
    x = move_->x;
    y = move_->y;
    return true;
  }
  const double dx = move_->x - move_->original_x;
  const double dy = move_->y - move_->original_y;
  if (id.size() > 6 && id.substr(0, 6) == "group@") {
    const auto group_id = id.substr(6);
    if (!descendant_or_self(committed_, group_id, move_->id)) return false;
    double gx = 0.0, gy = 0.0;
    if (!world_origin(committed_, group_id, gx, gy)) return false;
    x = gx + dx;
    y = gy + dy;
    return true;
  }
  if (!belongs_to_subtree(committed_, id, move_->id)) return false;
  for (const auto &node : committed_.nodes) {
    if (node.id != id) continue;
    x = node.x + dx;
    y = node.y + dy;
    return true;
  }
  return false;
}

GraphEditStatus GraphEditDocument::publish(GraphEditSnapshot candidate) {
  if (committed_.revision == std::numeric_limits<std::uint64_t>::max()) {
    return reject(GraphEditError::CapacityExceeded, "graph revision exhausted");
  }
  GraphRouteUpdateStats prepared_stats;
  const bool valid_index = route_index_revision_ == committed_.revision;
  const auto *index = valid_index ? &route_segments_ : nullptr;
  const auto *index_y = valid_index ? &route_segments_y_ : nullptr;
  const auto status = validate_and_route(candidate, &committed_, index, index_y,
                                         prepared_stats);
  if (!status) return status;
  std::vector<IndexedRouteSegment> next_index, next_index_y;
  const auto indexed = build_route_index(candidate, next_index, next_index_y);
  if (!indexed) return indexed;
  // All potentially failing validation runs before replacing the committed
  // document. History is bounded and stores complete validated snapshots.
  undo_.push_back(committed_);
  if (undo_.size() > kMaxHistory) undo_.erase(undo_.begin());
  redo_.clear();
  set_committed_revisions(candidate, committed_.revision + 1);
  prepared_stats.committed_revision = candidate.revision;
  prepared_stats.indexed_segments = next_index.size();
  committed_ = std::move(candidate);
  route_stats_ = prepared_stats;
  route_segments_.swap(next_index);
  route_segments_y_.swap(next_index_y);
  route_index_revision_ = committed_.revision;
  return {};
}

GraphEditStatus GraphEditDocument::commit_move() {
  if (!move_) return reject(GraphEditError::Conflict, "no pending move to commit");
  const auto preview = std::move(*move_);
  move_.reset();
  if (preview.x == preview.original_x && preview.y == preview.original_y) {
    return {}; // A click does not add an Undo step or increment revision.
  }
  GraphEditSnapshot candidate = committed_;
  if (preview.group) {
    const auto group = std::find_if(
        candidate.groups.begin(), candidate.groups.end(),
        [&](const GraphEditGroup &g) { return g.id == preview.id; });
    if (group == candidate.groups.end())
      return reject(GraphEditError::MissingGroup,
                    "dragged group was retired");
    const double dx = preview.x - preview.original_x;
    const double dy = preview.y - preview.original_y;
    // The group's own origin is stored parent-local; translating that one
    // origin moves every descendant group's resolved world rectangle.
    // Their nested local transforms must remain byte-for-byte unchanged.
    group->x += dx;
    group->y += dy;
    for (auto &node : candidate.nodes) {
      if (!belongs_to_subtree(committed_, node.id, preview.id)) continue;
      node.x += dx;
      node.y += dy;
    }
    // The single existing publish() validates all projected routes first,
    // then atomically replaces the original document, dual-axis indexes and
    // ONE Undo entry. Failure preserves old geometry, history and caches.
    return publish(std::move(candidate));
  }
  for (auto &node : candidate.nodes) {
    if (node.id == preview.id) {
      node.x = preview.x;
      node.y = preview.y;
      return publish(std::move(candidate));
    }
  }
  return reject(GraphEditError::Conflict, "dragged node was retired");
}

GraphEditStatus GraphEditDocument::add_node(
    GraphEditNode node, std::vector<GraphEditPort> ports) {
  if (move_) return reject(GraphEditError::Busy,
                            "cannot insert a node during a live gesture");
  // A node and its measured original ports must commit together. This is
  // distinct from document replacement: existing Undo/Redo and stable IDs
  // remain owned by this same GraphEditDocument.
  for (const auto &port : ports)
    if (port.node_id != node.id)
      return reject(GraphEditError::InvalidInput,
                    "new node port owner must match the stable NodeId");
  GraphEditSnapshot candidate = committed_;
  candidate.nodes.push_back(std::move(node));
  candidate.ports.insert(candidate.ports.end(),
                         std::make_move_iterator(ports.begin()),
                         std::make_move_iterator(ports.end()));
  return publish(std::move(candidate));
}

GraphEditStatus GraphEditDocument::add_port(GraphEditPort port) {
  if (move_) return reject(GraphEditError::Busy,
                            "cannot insert a port during a live gesture");
  const auto node = std::find_if(committed_.nodes.begin(),
                                committed_.nodes.end(),
      [&](const GraphEditNode &existing) { return existing.id == port.node_id; });
  if (node == committed_.nodes.end())
    return reject(GraphEditError::MissingNode,
                  "new port references a missing original node");
  if (node->locked)
    return reject(GraphEditError::LockedNode,
                  "cannot alter a locked node's port schema");
  GraphEditSnapshot candidate = committed_;
  candidate.ports.push_back(std::move(port));
  return publish(std::move(candidate));
}

GraphEditStatus GraphEditDocument::remove_port(std::string_view port_id) {
  if (move_) return reject(GraphEditError::Busy,
                            "cannot delete a port during a live gesture");
  const auto original = std::find_if(committed_.ports.begin(),
                                    committed_.ports.end(),
      [&](const GraphEditPort &port) { return port.id == port_id; });
  if (original == committed_.ports.end())
    return reject(GraphEditError::InvalidInput, "unknown original PortId");
  for (const auto &node : committed_.nodes)
    if (node.id == original->node_id && node.locked)
      return reject(GraphEditError::LockedNode,
                    "cannot remove a locked node's port");
  GraphEditSnapshot candidate = committed_;
  const std::set<std::string> removed{original->id};
  candidate.ports.erase(
      std::remove_if(candidate.ports.begin(), candidate.ports.end(),
          [&](const GraphEditPort &port) {
            return removed.count(port.id) != 0;
          }),
      candidate.ports.end());
  prune_port_dependencies(candidate, removed);
  return publish(std::move(candidate));
}

GraphEditStatus GraphEditDocument::remove_node(std::string_view node_id) {
  return remove_nodes({std::string(node_id)});
}

GraphEditStatus GraphEditDocument::remove_nodes(
    const std::vector<std::string> &node_ids) {
  if (move_) return reject(GraphEditError::Busy,
                            "cannot delete a node during a live gesture");
  if (node_ids.empty()) return {};
  const std::set<std::string> removed_nodes(node_ids.begin(), node_ids.end());
  std::size_t found = 0;
  for (const auto &node : committed_.nodes) {
    if (!removed_nodes.count(node.id)) continue;
    if (node.locked)
      return reject(GraphEditError::LockedNode, "cannot delete a locked node");
    ++found;
  }
  if (found != removed_nodes.size())
    return reject(GraphEditError::MissingNode, "unknown original NodeId");
  GraphEditSnapshot candidate = committed_;
  std::set<std::string> removed_ports;
  for (const auto &port : candidate.ports)
    if (removed_nodes.count(port.node_id)) removed_ports.insert(port.id);
  candidate.nodes.erase(
      std::remove_if(candidate.nodes.begin(), candidate.nodes.end(),
          [&](const GraphEditNode &node) { return removed_nodes.count(node.id); }),
      candidate.nodes.end());
  candidate.ports.erase(
      std::remove_if(candidate.ports.begin(), candidate.ports.end(),
          [&](const GraphEditPort &port) {
            return removed_ports.count(port.id) != 0;
          }),
      candidate.ports.end());
  prune_port_dependencies(candidate, removed_ports);
  for (auto &group : candidate.groups) {
    group.member_node_ids.erase(
        std::remove_if(group.member_node_ids.begin(), group.member_node_ids.end(),
            [&](const std::string &id) { return removed_nodes.count(id); }),
        group.member_node_ids.end());
  }
  return publish(std::move(candidate));
}

GraphEditStatus GraphEditDocument::connect(std::string source_port,
                                            std::string target_port,
                                            std::string edge_id) {
  if (move_) return reject(GraphEditError::Busy, "cannot connect during node drag");
  // UI may pass a visible proxy port. Persist only the original stable port
  // IDs, never an ephemeral collapsed-view edge endpoint.
  for (const auto &group : committed_.groups) {
    if (!group.collapsed) continue;
    for (const auto &binding : group.proxy_ports) {
      if (source_port == binding.id) source_port = binding.original_port_id;
      if (target_port == binding.id) target_port = binding.original_port_id;
    }
  }
  GraphEditSnapshot candidate = committed_;
  candidate.edges.push_back(
      {std::move(edge_id), std::move(source_port), std::move(target_port)});
  return publish(std::move(candidate));
}

GraphEditStatus GraphEditDocument::remove_edge(std::string_view edge_id) {
  if (move_) return reject(GraphEditError::Busy, "cannot delete a link during a live gesture");
  const auto edge = std::find_if(committed_.edges.begin(), committed_.edges.end(),
      [&](const GraphEditEdge &entry) { return entry.id == edge_id; });
  if (edge == committed_.edges.end())
    return reject(GraphEditError::MissingEdge, "unknown EdgeId");
  GraphEditSnapshot candidate = committed_;
  candidate.edges.erase(candidate.edges.begin() + (edge - committed_.edges.begin()));
  return publish(std::move(candidate));
}

GraphEditStatus GraphEditDocument::auto_layout(gl::Direction direction) {
  if (move_) return reject(GraphEditError::Busy, "cannot lay out during a live gesture");

  // Root groups are rigid units for placement. Include hidden descendants
  // in their footprint so a later expansion still has room at the new position.
  std::vector<GraphEditNode> units;
  std::map<std::string_view, std::size_t> group_indices;
  for (const auto &group : committed_.groups) {
    if (!group.parent_group_id.empty()) continue;
    group_indices.emplace(group.id, units.size());
    units.push_back({"group@" + group.id, group.x, group.y, group.width, group.height});
  }
  const auto root_group = [&](const GraphEditGroup *group) {
    while (group && !group->parent_group_id.empty())
      group = find_group(committed_, group->parent_group_id);
    return group;
  };
  const auto include = [](GraphEditNode &bounds, const GraphEditNode &rect) {
    const double right = std::max(bounds.x + bounds.width, rect.x + rect.width);
    const double bottom = std::max(bounds.y + bounds.height, rect.y + rect.height);
    bounds.x = std::min(bounds.x, rect.x);
    bounds.y = std::min(bounds.y, rect.y);
    bounds.width = right - bounds.x;
    bounds.height = bottom - bounds.y;
    bounds.locked = bounds.locked || rect.locked;
  };
  for (const auto &group : committed_.groups) {
    if (group.parent_group_id.empty()) continue;
    double x, y;
    if (!world_origin(committed_, group.id, x, y))
      return reject(GraphEditError::InvalidGeometry, "cannot resolve group placement footprint");
    include(units[group_indices.at(root_group(&group)->id)],
            {group.id, x, y, group.width, group.height});
  }
  std::map<std::string_view, std::size_t> node_indices;
  for (const auto &node : committed_.nodes) {
    const auto *group = root_group(direct_owner(committed_, node.id));
    if (group) {
      const auto index = group_indices.at(group->id);
      include(units[index], node);
      node_indices.emplace(node.id, index);
    } else {
      node_indices.emplace(node.id, units.size());
      units.push_back(node);
    }
  }
  if (units.size() < 2) return {};

  gl::Graph graph;
  gl::ProjectionConstraints constraints;
  std::map<std::string_view, std::size_t> port_nodes;
  double left = units.front().x, top = units.front().y;
  for (const auto &node : units) {
    const auto index = graph.nodes.size();
    graph.nodes.push_back({node.id, node.width, node.height});
    if (node.locked) constraints.pins.push_back({index, node.x, node.y});
    left = std::min(left, node.x);
    top = std::min(top, node.y);
  }
  if (constraints.pins.size() == graph.nodes.size()) return {};
  for (const auto &port : committed_.ports)
    port_nodes.emplace(port.id, node_indices.at(port.node_id));
  for (const auto &edge : committed_.edges) {
    const auto source = port_nodes.at(edge.source_port);
    const auto target = port_nodes.at(edge.target_port);
    if (source != target) graph.edges.push_back({source, target});
  }

  gl::Options options;
  options.direction = direction;
  gl::Layout placement;
  const auto placed = gl::layout_layered(graph, placement, options);
  if (!placed)
    return reject(placed.error == gl::Error::CapacityExceeded
                      ? GraphEditError::CapacityExceeded : GraphEditError::InvalidGeometry,
                  placed.message);
  double origin_x = placement.nodes.front().x, origin_y = placement.nodes.front().y;
  if (constraints.pins.empty()) {
    for (const auto &node : placement.nodes) {
      origin_x = std::min(origin_x, node.x);
      origin_y = std::min(origin_y, node.y);
    }
  } else {
    const auto &anchor = constraints.pins.front();
    left = anchor.x;
    top = anchor.y;
    origin_x = placement.nodes[anchor.node].x;
    origin_y = placement.nodes[anchor.node].y;
  }
  for (auto &node : placement.nodes) {
    node.x = left + (node.x - origin_x);
    node.y = top + (node.y - origin_y);
  }
  if (!constraints.pins.empty()) {
    gl::Layout projected;
    const auto status = gl::project_graph(graph, placement, constraints, projected);
    if (!status)
      return reject(status.error == gl::ProjectionError::CapacityExceeded
                        ? GraphEditError::CapacityExceeded : GraphEditError::InvalidGeometry,
                    status.message);
    placement = std::move(projected);
  }

  GraphEditSnapshot candidate = committed_;
  bool changed = false;
  const auto translate = [&](auto &item, std::size_t index) {
    const double x = item.x + (placement.nodes[index].x - units[index].x);
    const double y = item.y + (placement.nodes[index].y - units[index].y);
    changed |= x != item.x || y != item.y;
    item.x = x;
    item.y = y;
  };
  for (auto &node : candidate.nodes) translate(node, node_indices.at(node.id));
  for (auto &group : candidate.groups)
    if (group.parent_group_id.empty()) translate(group, group_indices.at(group.id));
  return changed ? publish(std::move(candidate)) : GraphEditStatus{};
}

GraphEditStatus GraphEditDocument::layout_selection(
    const std::vector<std::string> &node_ids, GraphSelectionAxis axis,
    GraphSelectionLayout operation) {
  if (move_) return reject(GraphEditError::Busy, "Finish the active graph gesture first");
  const std::set<std::string_view> ids(node_ids.begin(), node_ids.end());
  const bool distribute = operation == GraphSelectionLayout::Distribute;
  if (ids.size() < (distribute ? 3U : 2U))
    return reject(GraphEditError::InvalidInput, distribute
        ? "Select at least three nodes to distribute" : "Select at least two nodes to align");

  GraphEditSnapshot candidate = committed_;
  std::vector<GraphEditNode *> selected;
  for (auto &node : candidate.nodes) {
    if (!ids.count(node.id)) continue;
    if (outermost_collapsed_owner(committed_, node.id))
      return reject(GraphEditError::InvalidInput, "Expand the group to arrange its hidden nodes");
    selected.push_back(&node);
  }
  if (selected.size() != ids.size())
    return reject(GraphEditError::MissingNode, "Selection contains an unknown NodeId");

  const bool horizontal = axis == GraphSelectionAxis::Horizontal;
  const auto origin = [horizontal](GraphEditNode &node) -> double & {
    return horizontal ? node.x : node.y;
  };
  const auto extent = [horizontal](const GraphEditNode &node) {
    return horizontal ? node.width : node.height;
  };
  std::vector<double> destinations(selected.size());
  if (distribute) {
    std::stable_sort(selected.begin(), selected.end(), [&](const auto *a, const auto *b) {
      return (horizontal ? a->x : a->y) < (horizontal ? b->x : b->y);
    });
    const auto &last = *selected.back();
    const double first_position = origin(*selected.front());
    const double last_position = origin(*selected.back());
    double total_extent = 0.0;
    for (const auto *node : selected) total_extent += extent(*node);
    const double gaps = last_position - first_position + extent(last) - total_extent;
    if (gaps < 0.0)
      return reject(GraphEditError::InvalidGeometry, "The selection has too little space for equal gaps");
    const double gap = gaps / static_cast<double>(selected.size() - 1);
    destinations.front() = first_position;
    for (std::size_t i = 1; i + 1 < selected.size(); ++i)
      destinations[i] = destinations[i - 1] + extent(*selected[i - 1]) + gap;
    destinations.back() = last_position;
  } else {
    double fraction = 0.0;
    if (operation == GraphSelectionLayout::AlignCenter) fraction = 0.5;
    if (operation == GraphSelectionLayout::AlignEnd) fraction = 1.0;
    double start = origin(*selected.front()), end = start + extent(*selected.front());
    GraphEditNode *anchor = nullptr;
    for (auto *node : selected) {
      start = std::min(start, origin(*node));
      end = std::max(end, origin(*node) + extent(*node));
      if (node->locked && !anchor) anchor = node;
    }
    const double target = anchor ? origin(*anchor) + fraction * extent(*anchor)
                                 : start + fraction * (end - start);
    for (std::size_t i = 0; i < selected.size(); ++i)
      destinations[i] = target - fraction * extent(*selected[i]);
  }

  bool changed = false;
  for (std::size_t i = 0; i < selected.size(); ++i) {
    auto &node = *selected[i];
    double &position = origin(node);
    if (std::abs(position - destinations[i]) <= 1.0e-9) continue;
    if (node.locked)
      return reject(GraphEditError::LockedNode, "Locked nodes prevent this arrangement");
    position = destinations[i];
    changed = true;
  }
  return changed ? publish(std::move(candidate)) : GraphEditStatus{};
}

GraphEditStatus GraphEditDocument::visible_snapshot(
    GraphEditSnapshot &view) const {
  if (committed_.groups.empty()) {
    view = committed_;
    return {};
  }
  return project_visible_graph(committed_, view);
}

GraphEditStatus GraphEditDocument::group_world_rect(
    std::string_view id, GraphEditNode &rect) const {
  const auto *group = find_group(committed_, id);
  if (!group) return reject(GraphEditError::MissingGroup,
                            "unknown stable group ID");
  double x = 0.0, y = 0.0;
  if (!world_origin(committed_, id, x, y))
    return reject(GraphEditError::InvalidGeometry,
                  "invalid group parent-local transform");
  GraphEditNode measured{"group@" + group->id, x, y,
                         group->width, group->height, true};
  if (!finite_geometry(measured))
    return reject(GraphEditError::InvalidGeometry,
                  "invalid measured group world rectangle");
  rect = std::move(measured);
  return {};
}

bool GraphEditDocument::group_is_visible(
    std::string_view id) const noexcept {
  return group_ancestors_expanded(committed_, id);
}

GraphEditStatus GraphEditDocument::add_group(GraphEditGroup group) {
  if (move_) return reject(GraphEditError::Busy, "cannot group during drag");
  GraphEditSnapshot candidate = committed_;
  candidate.groups.push_back(std::move(group));
  return publish(std::move(candidate));
}

GraphEditStatus GraphEditDocument::group_nodes(
    std::string group_id, std::vector<std::string> node_ids, double padding) {
  if (move_) return reject(GraphEditError::Busy,
                            "cannot group selected nodes during active drag");
  if (!valid_id(group_id) || !valid_id("group@" + group_id))
    return reject(GraphEditError::InvalidInput, "invalid stable GroupId");
  if (!std::isfinite(padding) || padding < 0.0 || padding > 1024.0)
    return reject(GraphEditError::InvalidGeometry,
                  "group padding is outside finite measured bounds");
  if (node_ids.size() < 2)
    return reject(GraphEditError::InvalidInput,
                  "group requires at least two original nodes");
  if (node_ids.size() > 256)
    return reject(GraphEditError::CapacityExceeded,
                  "selection exceeds native node budget");

  std::sort(node_ids.begin(), node_ids.end());
  if (std::adjacent_find(node_ids.begin(), node_ids.end()) != node_ids.end())
    return reject(GraphEditError::InvalidInput,
                  "duplicate original NodeId in group selection");
  if (find_group(committed_, group_id))
    return reject(GraphEditError::InvalidInput,
                  "GroupId already exists in the document");

  std::string parent_id;
  bool first = true;
  double left = std::numeric_limits<double>::infinity();
  double top = std::numeric_limits<double>::infinity();
  double right = -std::numeric_limits<double>::infinity();
  double bottom = -std::numeric_limits<double>::infinity();
  for (const auto &id : node_ids) {
    const auto found = std::find_if(
        committed_.nodes.begin(), committed_.nodes.end(),
        [&](const GraphEditNode &node) { return node.id == id; });
    if (found == committed_.nodes.end())
      return reject(GraphEditError::MissingNode,
                    "selected stable NodeId no longer exists");
    const auto *owner = direct_owner(committed_, id);
    const std::string current_parent = owner ? owner->id : "";
    if (first) {
      parent_id = current_parent;
      first = false;
    } else if (current_parent != parent_id) {
      return reject(GraphEditError::InvalidInput,
                    "selected original nodes have different direct owners");
    }
    if (owner &&
        (owner->collapsed || !group_ancestors_expanded(committed_, owner->id)))
      return reject(GraphEditError::InvalidInput,
                    "cannot author a group inside a collapsed ancestor");
    left = std::min(left, found->x);
    top = std::min(top, found->y);
    right = std::max(right, found->x + found->width);
    bottom = std::max(bottom, found->y + found->height);
  }

  // Geometry is measured from the ORIGINAL leaf rectangles (not a renderer
  // hit-test AABB or a synthetic GraphLayout proxy). Parent-relative x/y
  // keep the original world geometry unchanged under nested grouping.
  GraphEditNode bbox{"group@" + group_id, left - padding, top - padding,
                     right - left + 2.0 * padding,
                     bottom - top + 2.0 * padding, true};
  if (!finite_geometry(bbox))
    return reject(GraphEditError::InvalidGeometry,
                  "measured selection rectangle exceeds native bounds");
  GraphEditGroup group;
  group.id = std::move(group_id);
  group.parent_group_id = parent_id;
  group.x = bbox.x;
  group.y = bbox.y;
  group.width = bbox.width;
  group.height = bbox.height;
  group.member_node_ids = std::move(node_ids);
  // Never silently invent a group-boundary PortId. An external edge remains
  // connected while the group is expanded; a later collapse must fail until
  // every crossing original PortId has an explicitly authored boundary.
  if (!parent_id.empty()) {
    double parent_x = 0.0, parent_y = 0.0;
    if (!world_origin(committed_, parent_id, parent_x, parent_y))
      return reject(GraphEditError::InvalidGeometry,
                    "selected direct owner has invalid world origin");
    group.x -= parent_x;
    group.y -= parent_y;
    if (!std::isfinite(group.x) || !std::isfinite(group.y))
      return reject(GraphEditError::InvalidGeometry,
                    "nonfinite nested group local origin");
  }

  GraphEditSnapshot candidate = committed_;
  if (!parent_id.empty()) {
    const auto parent = std::find_if(candidate.groups.begin(),
                                    candidate.groups.end(),
        [&](const GraphEditGroup &existing) { return existing.id == parent_id; });
    if (parent == candidate.groups.end())
      return reject(GraphEditError::InvalidInput,
                    "selected group owner was retired");
    const std::set<std::string> selected(
        group.member_node_ids.begin(), group.member_node_ids.end());
    parent->member_node_ids.erase(
        std::remove_if(parent->member_node_ids.begin(),
                       parent->member_node_ids.end(),
                       [&](const std::string &id) { return selected.count(id) != 0; }),
        parent->member_node_ids.end());
  }
  candidate.groups.push_back(std::move(group));
  // ONE native GraphOrthogonal validation/atomic Undo entry. Failure leaves
  // both original parent membership and every route-index intact.
  return publish(std::move(candidate));
}

GraphEditStatus GraphEditDocument::set_group_boundary_ports(
    std::string_view group_id,
    std::vector<GraphEditGroupProxyPort> bindings) {
  if (move_) return reject(GraphEditError::Busy,
                            "cannot edit measured group ports during drag");
  GraphEditSnapshot candidate = committed_;
  const auto group = std::find_if(candidate.groups.begin(),
                                  candidate.groups.end(),
      [&](const GraphEditGroup &g) { return g.id == group_id; });
  if (group == candidate.groups.end())
    return reject(GraphEditError::MissingGroup, "unknown stable GroupId");
  if (bindings.size() > 4096)
    return reject(GraphEditError::CapacityExceeded,
                  "measured group proxy-port budget exceeded");
  std::sort(bindings.begin(), bindings.end(),
      [](const auto &a, const auto &b) { return a.id < b.id; });
  bool identical = bindings.size() == group->proxy_ports.size();
  if (identical)
    for (std::size_t i = 0; i < bindings.size(); ++i) {
      const auto &a = bindings[i], &b = group->proxy_ports[i];
      if (a.id != b.id || a.original_port_id != b.original_port_id ||
          a.side != b.side || a.local_x != b.local_x ||
          a.local_y != b.local_y) {
        identical = false;
        break;
      }
    }
  if (identical) return {}; // A repeated measurement is not an Undo entry.
  group->proxy_ports = std::move(bindings);
  // The original GraphOrthogonal binder checks side/exact boundary point,
  // original descendant PortId, uniqueness, capacity and any collapsed
  // crossing links before changing the committed graph or route indexes.
  return publish(std::move(candidate));
}

GraphEditStatus GraphEditDocument::upsert_group_boundary_port(
    std::string_view group_id, GraphEditGroupProxyPort binding) {
  if (move_) return reject(GraphEditError::Busy,
                            "cannot edit measured group ports during drag");
  const auto it = std::find_if(committed_.groups.begin(),
                               committed_.groups.end(),
      [&](const GraphEditGroup &group) { return group.id == group_id; });
  if (it == committed_.groups.end())
    return reject(GraphEditError::MissingGroup, "unknown stable GroupId");
  auto bindings = it->proxy_ports;
  const auto matching = std::find_if(bindings.begin(), bindings.end(),
      [&](const GraphEditGroupProxyPort &port) {
        return port.original_port_id == binding.original_port_id;
      });
  if (matching != bindings.end()) {
    // Existing visible port identity must survive a measured reposition.
    // Rename/retirement are separate explicit transactions with history.
    if (matching->id != binding.id)
      return reject(GraphEditError::InvalidInput,
                    "cannot rename a stable measured proxy PortId");
    *matching = std::move(binding);
  } else {
    bindings.push_back(std::move(binding));
  }
  return set_group_boundary_ports(group_id, std::move(bindings));
}

GraphEditStatus GraphEditDocument::remove_group_boundary_port(
    std::string_view group_id, std::string_view proxy_port_id) {
  if (move_) return reject(GraphEditError::Busy,
                            "cannot remove measured group ports during drag");
  const auto it = std::find_if(committed_.groups.begin(),
                               committed_.groups.end(),
      [&](const GraphEditGroup &group) { return group.id == group_id; });
  if (it == committed_.groups.end())
    return reject(GraphEditError::MissingGroup, "unknown stable GroupId");
  auto bindings = it->proxy_ports;
  const auto old_size = bindings.size();
  bindings.erase(std::remove_if(bindings.begin(), bindings.end(),
      [&](const GraphEditGroupProxyPort &port) {
        return port.id == proxy_port_id;
      }), bindings.end());
  if (bindings.size() == old_size)
    return reject(GraphEditError::InvalidInput,
                  "unknown stable measured boundary PortId");
  return set_group_boundary_ports(group_id, std::move(bindings));
}

GraphEditStatus GraphEditDocument::remove_group(std::string_view group_id) {
  if (move_) return reject(GraphEditError::Busy, "cannot ungroup during drag");
  GraphEditSnapshot candidate = committed_;
  const auto it = std::find_if(candidate.groups.begin(), candidate.groups.end(),
      [&](const GraphEditGroup &group) { return group.id == group_id; });
  if (it == candidate.groups.end())
    return reject(GraphEditError::MissingGroup, "unknown stable group ID");

  // M2h: removing a group is a topology reparenting transaction, NOT a
  // deletion of original nodes/ports/edges. The group's local origin is
  // expressed in its parent's coordinates; adding it to each direct child
  // group's local origin retains the child's EXACT world rectangle when
  // reparented to the grandparent (or promoted to the world/root frame).
  const GraphEditGroup removed = *it;
  for (auto &child : candidate.groups) {
    if (child.parent_group_id != removed.id) continue;
    const double child_x = child.x + removed.x;
    const double child_y = child.y + removed.y;
    if (!std::isfinite(child_x) || !std::isfinite(child_y))
      return reject(GraphEditError::InvalidGeometry,
                    "nested ungroup exceeds finite local transform bounds");
    child.x = child_x;
    child.y = child_y;
    child.parent_group_id = removed.parent_group_id;
  }

  // Direct leaves inherit the surviving parent group; root-level leaves
  // become ungrouped. All descendants retain their original NodeId, PortId
  // and EdgeId. No guessed or transient visible proxy mapping is persisted.
  if (!removed.parent_group_id.empty()) {
    const auto parent = std::find_if(
        candidate.groups.begin(), candidate.groups.end(),
        [&](const GraphEditGroup &group) {
          return group.id == removed.parent_group_id;
        });
    if (parent == candidate.groups.end())
      return reject(GraphEditError::InvalidInput,
                    "nested ungroup has no owning parent");
    parent->member_node_ids.insert(parent->member_node_ids.end(),
                                   removed.member_node_ids.begin(),
                                   removed.member_node_ids.end());
  }

  // Removed group's proxy ports no longer have a visual owner. All surviving
  // ancestor/descendant explicit measured mappings remain intact, and the
  // sole native GraphLayout validates the entire projected view again.
  candidate.groups.erase(it);
  return publish(std::move(candidate)); // ONE Undo entry; no partial commit.
}

GraphEditStatus GraphEditDocument::set_group_collapsed(
    std::string_view group_id, bool collapsed) {
  if (move_) return reject(GraphEditError::Busy, "cannot collapse during drag");
  GraphEditSnapshot candidate = committed_;
  for (auto &group : candidate.groups) {
    if (group.id != group_id) continue;
    if (group.collapsed == collapsed) return {}; // No-op, no history entry.
    group.collapsed = collapsed;
    return publish(std::move(candidate));
  }
  return reject(GraphEditError::MissingGroup, "unknown stable group ID");
}

GraphEditStatus GraphEditDocument::undo() {
  if (move_) return reject(GraphEditError::Busy, "cancel the active edit first");
  if (undo_.empty()) return reject(GraphEditError::Conflict, "no undo available");
  if (committed_.revision == std::numeric_limits<std::uint64_t>::max()) {
    return reject(GraphEditError::CapacityExceeded, "graph revision exhausted");
  }
  std::vector<IndexedRouteSegment> restored_index, restored_index_y;
  const auto indexed = build_route_index(undo_.back(), restored_index, restored_index_y);
  if (!indexed) return indexed;
  redo_.push_back(committed_);
  if (redo_.size() > kMaxHistory) redo_.erase(redo_.begin());
  auto previous = std::move(undo_.back());
  undo_.pop_back();
  set_committed_revisions(previous, committed_.revision + 1);
  committed_ = std::move(previous);
  route_stats_ = {committed_.revision, committed_.routes.size(),
                  0, committed_.routes.size(), 0, 0, false};
  route_segments_.swap(restored_index);
  route_segments_y_.swap(restored_index_y);
  route_index_revision_ = committed_.revision;
  route_stats_.indexed_segments = route_segments_.size();
  return {};
}

GraphEditStatus GraphEditDocument::redo() {
  if (move_) return reject(GraphEditError::Busy, "cancel the active edit first");
  if (redo_.empty()) return reject(GraphEditError::Conflict, "no redo available");
  if (committed_.revision == std::numeric_limits<std::uint64_t>::max()) {
    return reject(GraphEditError::CapacityExceeded, "graph revision exhausted");
  }
  std::vector<IndexedRouteSegment> restored_index, restored_index_y;
  const auto indexed = build_route_index(redo_.back(), restored_index, restored_index_y);
  if (!indexed) return indexed;
  undo_.push_back(committed_);
  if (undo_.size() > kMaxHistory) undo_.erase(undo_.begin());
  auto next = std::move(redo_.back());
  redo_.pop_back();
  set_committed_revisions(next, committed_.revision + 1);
  committed_ = std::move(next);
  route_stats_ = {committed_.revision, committed_.routes.size(),
                  0, committed_.routes.size(), 0, 0, false};
  route_segments_.swap(restored_index);
  route_segments_y_.swap(restored_index_y);
  route_index_revision_ = committed_.revision;
  route_stats_.indexed_segments = route_segments_.size();
  return {};
}


GraphEditStatus GraphEditDocument::accept_prepared_move(
    PreparedMove &&prepared, std::uint64_t current_mount_generation) {
  // Only the original document owner may publish the worker's geometry.
  if (std::this_thread::get_id() != owner_thread_)
    return reject(GraphEditError::Conflict, "wrong graph document owner thread");
  if (move_) return reject(GraphEditError::Busy, "owner gesture still active");
  if (prepared.cancelled_ &&
      prepared.cancelled_->load(std::memory_order_acquire))
    return reject(GraphEditError::Conflict, "worker operation was canceled");
  if (!prepared.status_) return prepared.status_;
  if (prepared.document_token_ != identity_.token)
    return reject(GraphEditError::Conflict, "worker result belongs to a different document");
  if (prepared.mount_generation_ == 0 ||
      current_mount_generation != prepared.mount_generation_)
    return reject(GraphEditError::Conflict, "graph widget mount generation changed");
  if (prepared.expected_revision_ != committed_.revision ||
      prepared.expected_document_revision_ != committed_.document_revision ||
      prepared.expected_geometry_revision_ != committed_.geometry_revision)
    return reject(GraphEditError::Conflict, "stale graph snapshot revision");
  if (committed_.revision == std::numeric_limits<std::uint64_t>::max())
    return reject(GraphEditError::CapacityExceeded, "graph revision exhausted");

  // The only possible success candidate came from the sealed, in-tree
  // GraphRouteWorker and passed the full GraphOrthogonal postcondition
  // before it left the worker. No caller can rewrite the private buffers.
  undo_.push_back(committed_);
  if (undo_.size() > kMaxHistory) undo_.erase(undo_.begin());
  redo_.clear();
  set_committed_revisions(prepared.next_, committed_.revision + 1);
  prepared.stats_.committed_revision = prepared.next_.revision;
  prepared.stats_.indexed_segments = prepared.index_.size();
  committed_ = std::move(prepared.next_);
  route_stats_ = prepared.stats_;
  route_segments_.swap(prepared.index_);
  route_segments_y_.swap(prepared.index_y_);
  route_index_revision_ = committed_.revision;
  return {};
}

GraphRouteWorker::~GraphRouteWorker() {
  cancel();
  wait(); // Join bounded native GraphOrthogonal; never detach a worker.
}

GraphEditStatus GraphRouteWorker::submit_move(
    const GraphEditDocument &owner, std::string node_id,
    double dx, double dy, std::uint64_t mount_generation) {
  if (future_.valid())
    return reject(GraphEditError::Busy, "worker already has an outstanding task");
  if (std::this_thread::get_id() != owner.owner_thread_)
    return reject(GraphEditError::Conflict, "submit from a non-owner thread");
  if (owner.has_preview())
    return reject(GraphEditError::Busy, "synchronous graph gesture is active");
  if (owner.committed_.revision == 0 ||
      owner.route_index_revision_ != owner.committed_.revision ||
      mount_generation == 0)
    return reject(GraphEditError::Conflict, "missing stable graph or widget generation");
  if (!std::isfinite(dx) || !std::isfinite(dy) ||
      std::abs(dx) > 1.0e6 || std::abs(dy) > 1.0e6)
    return reject(GraphEditError::InvalidGeometry, "invalid worker move displacement");
  // An optional single-node worker must not bypass the owner-side visibility
  // gate for a leaf hidden behind any collapsed ancestor.
  if (outermost_collapsed_owner(owner.committed_, node_id))
    return reject(GraphEditError::LockedNode,
                  "cannot asynchronously move a hidden group member");

  // Replacing a finished task revokes any result that was polled but not
  // yet published by the document owner. A stale handoff never remains
  // acceptable merely because the future was already consumed.
  if (cancellation_) cancellation_->store(true, std::memory_order_release);

  // These are the ONLY values captured by the worker. It cannot reach the
  // live document, a Box subtree, Widget, Element or render resource.
  GraphEditSnapshot baseline = owner.committed_;
  auto old_index = owner.route_segments_;
  auto old_index_y = owner.route_segments_y_;
  auto flag = std::make_shared<std::atomic_bool>(false);
  try {
    future_ = std::async(
        std::launch::async,
        [baseline = std::move(baseline), old_index = std::move(old_index),
         old_index_y = std::move(old_index_y),
         flag, document_token = owner.identity_.token, id = std::move(node_id),
         dx, dy, mount_generation]() mutable {
          GraphEditDocument::PreparedMove result;
          result.cancelled_ = flag;
          result.document_token_ = std::move(document_token);
          result.expected_revision_ = baseline.revision;
          result.expected_document_revision_ = baseline.document_revision;
          result.expected_geometry_revision_ = baseline.geometry_revision;
          result.mount_generation_ = mount_generation;
          const auto cancelled = [&]() {
            if (!flag->load(std::memory_order_acquire)) return false;
            result.status_ = reject(GraphEditError::Conflict,
                                    "worker operation was canceled");
            return true;
          };
          if (cancelled()) return result;

          result.next_ = baseline;
          bool found = false;
          for (auto &node : result.next_.nodes) {
            if (node.id != id) continue;
            found = true;
            if (node.locked) {
              result.status_ = reject(GraphEditError::LockedNode,
                                      "worker move target is locked");
              return result;
            }
            node.x += dx;
            node.y += dy;
            break;
          }
          if (!found) {
            result.status_ = reject(GraphEditError::MissingNode,
                                    "worker move target is missing");
            return result;
          }
          // This step may run bounded A* in the one, existing GraphLayout
          // engine. No preemption inside that engine is claimed.
          result.status_ = GraphEditDocument::validate_and_route(
              result.next_, &baseline, &old_index, &old_index_y,
              result.stats_);
          if (!result.status_ || cancelled()) return result;
          result.status_ = GraphEditDocument::build_route_index(
              result.next_, result.index_, result.index_y_);
          if (cancelled()) return result;
          return result;
        });
    cancellation_ = std::move(flag);
  } catch (const std::exception &error) {
    return reject(GraphEditError::InternalInvariant,
                  std::string("failed to launch graph worker: ") + error.what());
  }
  return {};
}

std::optional<GraphEditDocument::PreparedMove> GraphRouteWorker::poll() {
  if (!future_.valid() ||
      future_.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
    return std::nullopt;
  GraphEditDocument::PreparedMove completed;
  try {
    completed = future_.get();
  } catch (const std::exception &error) {
    completed.status_ = reject(GraphEditError::InternalInvariant,
                               std::string("graph worker failed: ") + error.what());
  } catch (...) {
    completed.status_ = reject(GraphEditError::InternalInvariant,
                               "graph worker failed with unknown exception");
  }
  completed.cancelled_ = cancellation_;
  if (cancellation_ &&
      cancellation_->load(std::memory_order_acquire))
    completed.status_ = reject(GraphEditError::Conflict,
                               "graph worker canceled before result publication");
  // Keep the cancellation token until the next submission or worker
  // retirement. Even AFTER poll(), cancel() must revoke the prepared result.
  return std::optional<GraphEditDocument::PreparedMove>{std::move(completed)};
}

void GraphRouteWorker::cancel() noexcept {
  if (cancellation_) cancellation_->store(true, std::memory_order_release);
}

void GraphRouteWorker::wait() noexcept {
  if (future_.valid()) future_.wait();
}

} // namespace charts::ui
