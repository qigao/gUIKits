#include <charts/ui/graph_edit_document.h>

#include <json_parser.h>

#include <cmath>
#include <cstddef>
#include <cstring>
#include <initializer_list>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

namespace charts::ui {
namespace {

namespace gl = graphlayout;

struct JsonDeleter {
  void operator()(json_value_t *p) const noexcept { json_free(p); }
};
using JsonPtr = std::unique_ptr<json_value_t, JsonDeleter>;

constexpr std::size_t kMaxDocumentBytes = 1024U * 1024U;
constexpr std::size_t kMaxNodes = 256;
constexpr std::size_t kMaxPorts = 4096;
constexpr std::size_t kMaxEdges = 1024;
constexpr std::size_t kMaxGroups = 256;

GraphEditStatus invalid(std::string message) {
  return {GraphEditError::InvalidInput, std::move(message)};
}

const json_value_t *obj_find(const json_value_t *obj, const char *key) noexcept {
  if (!obj || json_type(obj) != JSON_OBJECT) return nullptr;
  const std::size_t key_len = std::strlen(key);
  const std::size_t n = json_object_size(obj);
  for (std::size_t i = 0; i < n; ++i) {
    const char *k = json_object_key(obj, i);
    if (k && json_object_key_len(obj, i) == key_len &&
        std::memcmp(k, key, key_len) == 0) {
      return json_object_value(obj, i);
    }
  }
  return nullptr;
}

bool keys(const json_value_t *value, std::initializer_list<const char *> names) noexcept {
  if (!value || json_type(value) != JSON_OBJECT ||
      json_object_size(value) != names.size()) {
    return false;
  }
  for (const auto *name : names) {
    if (!obj_find(value, name)) return false;
  }
  return true;
}

const char *side_name(gl::Side side) noexcept {
  switch (side) {
  case gl::Side::North: return "north";
  case gl::Side::East: return "east";
  case gl::Side::South: return "south";
  case gl::Side::West: return "west";
  default: return nullptr;
  }
}

bool parse_side(const std::string &name, gl::Side &side) noexcept {
  if (name == "north") side = gl::Side::North;
  else if (name == "east") side = gl::Side::East;
  else if (name == "south") side = gl::Side::South;
  else if (name == "west") side = gl::Side::West;
  else return false;
  return true;
}

bool is_integer_token(const char *txt, std::size_t len) noexcept {
  if (!txt || len == 0) return false;
  std::size_t i = 0;
  if (txt[0] == '-' || txt[0] == '+') ++i;
  if (i >= len) return false;
  for (; i < len; ++i) {
    if (txt[i] < '0' || txt[i] > '9') return false;
  }
  return true;
}

bool number(const json_value_t *field, double &out) noexcept {
  if (!field || json_type(field) != JSON_NUMBER) return false;
  out = json_number(field);
  return std::isfinite(out);
}

bool text(const json_value_t *field, std::string &out) {
  if (!field || json_type(field) != JSON_STRING) return false;
  const char *s = json_string(field);
  const std::size_t len = json_string_len(field);
  if (len > 128) return false;
  out.assign(s ? s : "", len);
  return true;
}

bool scalar_fields(const json_value_t *value, std::string &id,
                   double &x, double &y, double &w, double &h) {
  return text(obj_find(value, "id"), id) &&
         number(obj_find(value, "x"), x) && number(obj_find(value, "y"), y) &&
         number(obj_find(value, "width"), w) &&
         number(obj_find(value, "height"), h);
}

bool fixed_array(const json_value_t *parent, const char *key,
                 std::size_t maximum) noexcept {
  const json_value_t *arr = obj_find(parent, key);
  return arr && json_type(arr) == JSON_ARRAY && json_array_size(arr) <= maximum;
}

bool add_field(json_value_t *obj, const char *key, JsonPtr val) noexcept {
  if (!obj || !val) return false;
  if (!json_object_add_n(obj, key, std::strlen(key), val.get())) return false;
  val.release();
  return true;
}

bool add_elem(json_value_t *arr, JsonPtr val) noexcept {
  if (!arr || !val) return false;
  if (!json_array_add_checked(arr, val.get())) return false;
  val.release();
  return true;
}

JsonPtr make_string(std::string_view s) noexcept {
  return JsonPtr(json_create_string_n(s.data(), s.size()));
}

} // namespace

GraphEditStatus GraphEditDocument::save_json(std::string &out) const {
  if (committed_.revision == 0)
    return invalid("cannot serialize an uninitialized graph");

  JsonPtr document(json_create_object());
  JsonPtr nodes(json_create_array());
  JsonPtr ports(json_create_array());
  JsonPtr edges(json_create_array());
  JsonPtr groups(json_create_array());
  if (!document || !nodes || !ports || !edges || !groups)
    return invalid("graph JSON encode failed: allocation failed");

  for (const auto &node : committed_.nodes) {
    JsonPtr rec(json_create_object());
    if (!rec ||
        !add_field(rec.get(), "id", make_string(node.id)) ||
        !add_field(rec.get(), "x", JsonPtr(json_create_number(node.x))) ||
        !add_field(rec.get(), "y", JsonPtr(json_create_number(node.y))) ||
        !add_field(rec.get(), "width", JsonPtr(json_create_number(node.width))) ||
        !add_field(rec.get(), "height", JsonPtr(json_create_number(node.height))) ||
        !add_field(rec.get(), "locked", JsonPtr(json_create_bool(node.locked))) ||
        !add_elem(nodes.get(), std::move(rec))) {
      return invalid("graph JSON encode failed: node serialization error");
    }
  }

  for (const auto &port : committed_.ports) {
    const char *side = side_name(port.side);
    if (!side) return invalid("unmeasured original port cannot be serialized");
    JsonPtr rec(json_create_object());
    if (!rec ||
        !add_field(rec.get(), "id", make_string(port.id)) ||
        !add_field(rec.get(), "node", make_string(port.node_id)) ||
        !add_field(rec.get(), "side", make_string(side)) ||
        !add_field(rec.get(), "x", JsonPtr(json_create_number(port.local_x))) ||
        !add_field(rec.get(), "y", JsonPtr(json_create_number(port.local_y))) ||
        !add_field(rec.get(), "output", JsonPtr(json_create_bool(port.output))) ||
        !add_elem(ports.get(), std::move(rec))) {
      return invalid("graph JSON encode failed: port serialization error");
    }
  }

  for (const auto &edge : committed_.edges) {
    JsonPtr rec(json_create_object());
    if (!rec ||
        !add_field(rec.get(), "id", make_string(edge.id)) ||
        !add_field(rec.get(), "source", make_string(edge.source_port)) ||
        !add_field(rec.get(), "target", make_string(edge.target_port)) ||
        !add_elem(edges.get(), std::move(rec))) {
      return invalid("graph JSON encode failed: edge serialization error");
    }
  }

  for (const auto &group : committed_.groups) {
    JsonPtr rec(json_create_object());
    JsonPtr members(json_create_array());
    JsonPtr proxy_ports(json_create_array());
    if (!rec || !members || !proxy_ports)
      return invalid("graph JSON encode failed: allocation failed");
    for (const auto &member : group.member_node_ids) {
      if (!add_elem(members.get(), make_string(member)))
        return invalid("graph JSON encode failed: member serialization error");
    }
    for (const auto &proxy : group.proxy_ports) {
      const char *side = side_name(proxy.side);
      if (!side) return invalid("unmeasured proxy port cannot be serialized");
      JsonPtr prec(json_create_object());
      if (!prec ||
          !add_field(prec.get(), "id", make_string(proxy.id)) ||
          !add_field(prec.get(), "original", make_string(proxy.original_port_id)) ||
          !add_field(prec.get(), "side", make_string(side)) ||
          !add_field(prec.get(), "x", JsonPtr(json_create_number(proxy.local_x))) ||
          !add_field(prec.get(), "y", JsonPtr(json_create_number(proxy.local_y))) ||
          !add_elem(proxy_ports.get(), std::move(prec))) {
        return invalid("graph JSON encode failed: proxy port serialization error");
      }
    }
    if (!add_field(rec.get(), "id", make_string(group.id)) ||
        !add_field(rec.get(), "parent", make_string(group.parent_group_id)) ||
        !add_field(rec.get(), "x", JsonPtr(json_create_number(group.x))) ||
        !add_field(rec.get(), "y", JsonPtr(json_create_number(group.y))) ||
        !add_field(rec.get(), "width", JsonPtr(json_create_number(group.width))) ||
        !add_field(rec.get(), "height", JsonPtr(json_create_number(group.height))) ||
        !add_field(rec.get(), "collapsed", JsonPtr(json_create_bool(group.collapsed))) ||
        !add_field(rec.get(), "members", std::move(members)) ||
        !add_field(rec.get(), "proxy_ports", std::move(proxy_ports)) ||
        !add_elem(groups.get(), std::move(rec))) {
      return invalid("graph JSON encode failed: group serialization error");
    }
  }

  if (!add_field(document.get(), "format", make_string("stun.graphcanvas.logical")) ||
      !add_field(document.get(), "version", JsonPtr(json_create_int64(1))) ||
      !add_field(document.get(), "nodes", std::move(nodes)) ||
      !add_field(document.get(), "ports", std::move(ports)) ||
      !add_field(document.get(), "edges", std::move(edges)) ||
      !add_field(document.get(), "groups", std::move(groups))) {
    return invalid("graph JSON encode failed: root serialization error");
  }

  std::size_t out_len = 0;
  char *raw = json_serialize(document.get(), &out_len);
  if (!raw) return invalid("graph JSON encode failed: serialize error");
  std::string encoded(raw, out_len);
  json_serialize_free(raw);

  if (encoded.size() > kMaxDocumentBytes)
    return {GraphEditError::CapacityExceeded,
            "serialized logical graph exceeds one-megabyte budget"};
  out = std::move(encoded);
  return {};
}

GraphEditStatus GraphEditDocument::load_json(std::string_view bytes) {
  if (bytes.empty()) return invalid("empty logical graph JSON");
  if (bytes.size() > kMaxDocumentBytes)
    return {GraphEditError::CapacityExceeded,
            "logical graph JSON exceeds one-megabyte budget"};
  if (bytes.find('\0') != std::string_view::npos)
    return invalid("logical graph JSON contains embedded NUL");

  JsonPtr root(json_parse(bytes.data(), bytes.size()));
  if (!root) {
    const char *msg = json_get_error();
    return invalid(std::string("graph JSON decode failed: ") +
                   (msg && *msg ? msg : "syntax error"));
  }

  if (!keys(root.get(), {"format", "version", "nodes", "ports", "edges", "groups"}))
    return invalid("unknown or unsupported logical graph schema");
  const json_value_t *fmt = obj_find(root.get(), "format");
  const json_value_t *ver = obj_find(root.get(), "version");
  std::size_t ver_len = 0;
  const char *ver_txt = ver && json_type(ver) == JSON_NUMBER ? json_number_text(ver, &ver_len) : nullptr;
  if (!fmt || json_type(fmt) != JSON_STRING ||
      std::string_view(json_string(fmt), json_string_len(fmt)) != "stun.graphcanvas.logical" ||
      !is_integer_token(ver_txt, ver_len) ||
      json_number(ver) != 1.0) {
    return invalid("unknown or unsupported logical graph schema");
  }
  if (!fixed_array(root.get(), "nodes", kMaxNodes) ||
      !fixed_array(root.get(), "ports", kMaxPorts) ||
      !fixed_array(root.get(), "edges", kMaxEdges) ||
      !fixed_array(root.get(), "groups", kMaxGroups)) {
    return invalid("logical graph collection exceeds native schema bounds");
  }

  GraphEditSnapshot candidate;
  const json_value_t *nodes = obj_find(root.get(), "nodes");
  for (std::size_t i = 0; i < json_array_size(nodes); ++i) {
    const json_value_t *item = json_array_get(nodes, i);
    const json_value_t *locked = obj_find(item, "locked");
    if (!keys(item, {"id", "x", "y", "width", "height", "locked"}) ||
        !locked || json_type(locked) != JSON_BOOL) {
      return invalid("malformed original node");
    }
    GraphEditNode node;
    if (!scalar_fields(item, node.id, node.x, node.y, node.width, node.height))
      return invalid("nonfinite or malformed original node");
    node.locked = json_bool(locked);
    candidate.nodes.push_back(std::move(node));
  }

  const json_value_t *ports = obj_find(root.get(), "ports");
  for (std::size_t i = 0; i < json_array_size(ports); ++i) {
    const json_value_t *item = json_array_get(ports, i);
    const json_value_t *output = obj_find(item, "output");
    if (!keys(item, {"id", "node", "side", "x", "y", "output"}) ||
        !output || json_type(output) != JSON_BOOL) {
      return invalid("malformed original port");
    }
    GraphEditPort port;
    std::string direction;
    if (!text(obj_find(item, "id"), port.id) ||
        !text(obj_find(item, "node"), port.node_id) ||
        !text(obj_find(item, "side"), direction) ||
        !parse_side(direction, port.side) ||
        !number(obj_find(item, "x"), port.local_x) ||
        !number(obj_find(item, "y"), port.local_y)) {
      return invalid("invalid measured original port");
    }
    port.output = json_bool(output);
    candidate.ports.push_back(std::move(port));
  }

  const json_value_t *edges = obj_find(root.get(), "edges");
  for (std::size_t i = 0; i < json_array_size(edges); ++i) {
    const json_value_t *item = json_array_get(edges, i);
    if (!keys(item, {"id", "source", "target"}))
      return invalid("malformed logical edge");
    GraphEditEdge edge;
    if (!text(obj_find(item, "id"), edge.id) ||
        !text(obj_find(item, "source"), edge.source_port) ||
        !text(obj_find(item, "target"), edge.target_port)) {
      return invalid("invalid logical edge identity");
    }
    candidate.edges.push_back(std::move(edge));
  }

  const json_value_t *groups = obj_find(root.get(), "groups");
  for (std::size_t i = 0; i < json_array_size(groups); ++i) {
    const json_value_t *item = json_array_get(groups, i);
    const json_value_t *collapsed = obj_find(item, "collapsed");
    const json_value_t *members = obj_find(item, "members");
    const json_value_t *proxy_ports = obj_find(item, "proxy_ports");
    if (!keys(item, {"id", "parent", "x", "y", "width", "height",
                     "collapsed", "members", "proxy_ports"}) ||
        !collapsed || json_type(collapsed) != JSON_BOOL ||
        !members || json_type(members) != JSON_ARRAY ||
        json_array_size(members) > kMaxNodes ||
        !proxy_ports || json_type(proxy_ports) != JSON_ARRAY ||
        json_array_size(proxy_ports) > kMaxPorts) {
      return invalid("malformed compound group");
    }
    GraphEditGroup group;
    if (!scalar_fields(item, group.id, group.x, group.y, group.width, group.height) ||
        !text(obj_find(item, "parent"), group.parent_group_id)) {
      return invalid("nonfinite or malformed group transform");
    }
    group.collapsed = json_bool(collapsed);
    for (std::size_t m = 0; m < json_array_size(members); ++m) {
      std::string id;
      if (!text(json_array_get(members, m), id))
        return invalid("invalid group member identity");
      group.member_node_ids.push_back(std::move(id));
    }
    for (std::size_t p = 0; p < json_array_size(proxy_ports); ++p) {
      const json_value_t *entry = json_array_get(proxy_ports, p);
      if (!keys(entry, {"id", "original", "side", "x", "y"}))
        return invalid("malformed group proxy port");
      GraphEditGroupProxyPort port;
      std::string direction;
      if (!text(obj_find(entry, "id"), port.id) ||
          !text(obj_find(entry, "original"), port.original_port_id) ||
          !text(obj_find(entry, "side"), direction) ||
          !parse_side(direction, port.side) ||
          !number(obj_find(entry, "x"), port.local_x) ||
          !number(obj_find(entry, "y"), port.local_y)) {
        return invalid("invalid measured group proxy port");
      }
      group.proxy_ports.push_back(std::move(port));
    }
    candidate.groups.push_back(std::move(group));
  }

  return initialize(std::move(candidate));
}

} // namespace charts::ui
