#include <openui/agent_stream.h>
#include "openui_internal.h"

#include <json_parser.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <initializer_list>
#include <set>
#include <stdexcept>
#include <utility>

namespace openui {
namespace {

using Widget = gUIkits::MarkdownWidget;
using Json = const json_value_t*;
using Keys = std::set<std::string_view>;
constexpr size_t max_fences = 128;
constexpr size_t max_bytes = 64 * 1024;
constexpr size_t max_controls = 64;

struct Invalid { const char* reason; };
void check(bool ok, const char* reason) {
  if (!ok) throw Invalid{reason};
}

void fields(Json obj, std::initializer_list<std::string_view> allowed) {
  check(obj && json_type(obj) == JSON_OBJECT, "Expected object");
  check(json_object_size(obj) <= allowed.size(), "Unexpected or duplicate field");
  Keys seen;
  for (size_t i = 0; i < json_object_size(obj); ++i) {
    std::string_view key(json_object_key(obj, i), json_object_key_len(obj, i));
    check(std::find(allowed.begin(), allowed.end(), key) != allowed.end(), "Unknown field");
    check(seen.insert(key).second, "Duplicate field");
  }
}

std::string text(Json value, size_t limit = 1024) {
  check(value && json_type(value) == JSON_STRING, "Expected string");
  const auto bytes = json_string_v(value);
  check(vstr_utf8_valid(bytes) && vstr_utf8_len(bytes) <= limit, "Invalid or oversized text");
  std::string result(json_string(value), json_string_len(value));
  check(result.find('\0') == result.npos, "NUL in text");
  return result;
}

std::string optional_text(Json obj, const char* key) {
  const auto field = json_object_get(obj, key);
  return field ? text(field) : std::string{};
}

std::string identifier(Json value) {
  auto id = text(value, 64);
  const auto alpha = [](char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); };
  check(!id.empty() && alpha(id.front()), "Invalid identifier");
  for (char c : id)
    check(alpha(c) || (c >= '0' && c <= '9') || c == '_' || c == '-', "Invalid identifier");
  return id;
}

std::string color(Json value) {
  const auto name = text(value);
  check(name == "green" || name == "blue" || name == "yellow" || name == "red" ||
        name == "neutral", "Unknown badge color");
  return name;
}

double percent(Json obj) {
  const auto value = json_object_get(obj, "value");
  check(value && json_type(value) == JSON_NUMBER, "Missing progress number");
  const double n = json_number(value);
  check(std::isfinite(n) && n >= 0 && n <= 100, "Progress outside 0..100");
  return n;
}

size_t count(Json array, size_t min, size_t max) {
  check(array && json_type(array) == JSON_ARRAY, "Expected array");
  const auto n = json_array_size(array);
  check(n >= min && n <= max, "Invalid array size");
  return n;
}

void collect_keys(const std::vector<AgentItem>& items, Keys& keys) {
  for (const auto& item : items) {
    keys.insert(item.key);
    collect_keys(item.children, keys);
  }
}

AgentItem item(Json obj, bool tree, size_t depth, Keys& keys) {
  check(depth <= 8, "Tree too deep");
  fields(obj, {"key", "text", "children"});
  auto key = json_object_get(obj, "key");
  AgentItem result{identifier(key), text(json_object_get(obj, "text")), {}};
  check(keys.emplace(json_string(key), json_string_len(key)).second, "Duplicate item key");
  check(keys.size() <= (tree ? 256u : 512u), "Too many items");
  if (auto children = json_object_get(obj, "children")) {
    check(tree, "List items cannot contain children");
    const auto n = count(children, 0, 256);
    for (size_t i = 0; i < n; ++i)
      result.children.push_back(item(json_array_get(children, i), true, depth + 1, keys));
  }
  return result;
}

void populate(AgentControl& node, Json obj, bool append) {
  if (node.kind == AgentKind::Table) {
    if (!append) {
      const auto columns = json_object_get(obj, "columns");
      const auto n = count(columns, 1, 16);
      for (size_t i = 0; i < n; ++i) {
        auto name = text(json_array_get(columns, i), 128);
        check(!name.empty(), "Empty column title");
        node.columns.push_back(std::move(name));
      }
    }
    const auto rows = json_object_get(obj, "rows");
    const auto n = count(rows, append ? 1 : 0, 512 - node.rows.size());
    for (size_t i = 0; i < n; ++i) {
      const auto row = json_array_get(rows, i);
      count(row, node.columns.size(), node.columns.size());
      auto& cells = node.rows.emplace_back();
      for (size_t j = 0; j < node.columns.size(); ++j)
        cells.push_back(text(json_array_get(row, j)));
    }
  } else {
    const auto items = json_object_get(obj, "items");
    const auto n = count(items, append ? 1 : 0, 512 - node.items.size());
    Keys keys;
    node.items.reserve(node.items.size() + n); // keep borrowed existing keys stable
    collect_keys(node.items, keys);
    for (size_t i = 0; i < n; ++i)
      node.items.push_back(item(json_array_get(items, i), node.kind == AgentKind::Tree, 1, keys));
  }
}

size_t interactive(AgentSnapshot& model, Json obj, bool field, bool openui = false);

size_t create(AgentSnapshot& model, Json obj, size_t depth = 1, bool in_card = false,
              bool openui = false) {
  check(depth <= 6, "Layout depth exceeds six controls");
  check(obj && json_type(obj) == JSON_OBJECT, "Expected control");
  check(depth == 1 || !json_object_get(obj, "v"), "Nested version");
  const auto index = model.controls.size();
  check(index < max_controls, "Control limit exceeded");
  const auto type = text(json_object_get(obj, "type"));
  if (openui && (type == "button" || type == "input" || type == "textarea" ||
                 type == "checkbox" || type == "select")) {
    check(model.openui(), "Interactive controls require a raw OpenUI session");
    return interactive(model, obj, false, true);
  }
  auto node = std::make_shared<AgentControl>();
  if (const auto id = json_object_get(obj, "id")) {
    node->id = identifier(id);
    check(!model.find(node->id), "Duplicate control id");
  }
  model.controls.push_back(node);
  if (openui && type == "fieldgroup") {
    fields(obj, {"type", "id", "label"});
    node->kind = AgentKind::FieldGroup;
    node->text = text(json_object_get(obj, "label"), 128);
  } else if (openui && type == "richtext") {
    fields(obj, {"type", "id", "text"});
    node->kind = AgentKind::RichText;
    node->text = text(json_object_get(obj, "text"), max_bytes);
    node->rich_text = gUIkits::MarkdownWidget::prepare(node->text);
    check(bool(node->rich_text), "Invalid Markdown body");
  } else if (openui && type == "image") {
    fields(obj, {"type", "id", "text", "key"});
    node->kind = AgentKind::Image;
    node->text = optional_text(obj, "text");
    node->image_key = text(json_object_get(obj, "key"), 2048);
  } else if (openui && type == "separator") {
    fields(obj, {"type", "id"});
    node->kind = AgentKind::Separator;
  } else if (openui && detail::is_diagram_type(type)) {
    fields(obj, {"type", "id", "source", "draft"});
    node->kind = AgentKind::Diagram;
    if (const auto draft = json_object_get(obj, "draft")) {
      check(json_type(draft) == JSON_BOOL, "Expected boolean");
      node->diagram_draft = json_bool(draft);
    }
    node->diagram_language = type;
    node->text = text(json_object_get(obj, "source"), max_bytes);
  } else if (openui && type == "chart") {
    fields(obj, {"type", "id", "option"});
    auto* option = json_object_get(obj, "option");
    check(option && json_type(option) == JSON_OBJECT, "Expected chart option");
    size_t len = 0;
    std::unique_ptr<char, decltype(&json_serialize_free)> data(
        json_serialize(option, &len), json_serialize_free);
    check(data && len <= max_bytes, "Invalid chart option");
    node->kind = AgentKind::Chart;
    node->text.assign(data.get(), len);
  } else if (type == "card" || type == "row" || type == "column" || type == "grid" ||
      type == "tabs" || type == "accordion") {
    const bool panels = type == "tabs" || type == "accordion";
    if (type == "card") {
      check(!in_card, "Directly nested card");
      fields(obj, {"type", "id", "v", "title", "children"});
      node->kind = AgentKind::Card;
      node->text = optional_text(obj, "title");
    } else if (type == "grid") {
      fields(obj, {"type", "id", "v", "columns", "children"});
      node->kind = AgentKind::Grid;
      const auto columns = json_object_get(obj, "columns");
      check(columns && json_type(columns) == JSON_NUMBER, "Expected grid column count");
      const auto n = json_number(columns);
      check(n >= 1 && n <= 4 && n == std::floor(n), "Grid needs 1..4 columns");
      node->grid_columns = static_cast<size_t>(n);
    } else {
      if (openui && (panels || type == "column")) {
        fields(obj, {"type", "id", "v", "children", "pending"});
        if (const auto pending = json_object_get(obj, "pending")) {
          check(json_type(pending) == JSON_BOOL, "Expected boolean");
          node->unresolved_children = json_bool(pending);
        }
      } else fields(obj, {"type", "id", "v", "children"});
      if (panels) node->kind = type == "tabs" ? AgentKind::Tabs : AgentKind::Accordion;
      else node->kind = type == "row" ? AgentKind::Row : AgentKind::Column;
    }
    const auto children = json_object_get(obj, "children");
    const auto n = count(children, panels && !openui ? 1 : 0, panels ? 8 : 16);
    for (size_t i = 0; i < n; ++i) {
      auto child = json_array_get(children, i);
      if (panels) {
        fields(child, {"key", "title", "content"});
        auto key = openui ? text(json_object_get(child, "key"), 64) : identifier(json_object_get(child, "key"));
        check(!key.empty(), "Empty panel key");
        auto title = text(json_object_get(child, "title"), 64);
        check(!title.empty(), "Empty panel title");
        for (const auto& panel : node->panels) check(panel.key != key, "Duplicate panel key");
        node->panels.push_back({std::move(key), std::move(title)});
        child = json_object_get(child, "content");
      }
      node->children.push_back(create(model, child, depth + 1, type == "card", openui));
    }
  } else if (type == "label" || type == "badge" || (openui && type == "prose")) {
    fields(obj, {"type", "id", "v", "text", "color"});
    node->kind = type == "badge" ? AgentKind::Badge : AgentKind::Label;
    node->text = text(json_object_get(obj, "text"), type == "prose" ? max_bytes : 1024);
    const auto c = json_object_get(obj, "color");
    if (node->kind == AgentKind::Badge) node->color = c ? color(c) : "neutral";
    else check(!c, "Label has no color");
  } else if (type == "progress") {
    fields(obj, {"type", "id", "v", "value", "label"});
    node->kind = AgentKind::Progress;
    node->value = percent(obj);
    node->text = optional_text(obj, "label");
  } else if (type == "table") {
    fields(obj, {"type", "id", "v", "columns", "rows"});
    node->kind = AgentKind::Table;
    populate(*node, obj, false);
  } else if (type == "tree" || type == "list") {
    fields(obj, {"type", "id", "v", "items"});
    node->kind = type == "tree" ? AgentKind::Tree : AgentKind::List;
    populate(*node, obj, false);
  } else throw Invalid{"Unsupported control"};
  return index;
}

std::string caption(Json value) {
  auto result = text(value, 128);
  check(!result.empty(), "Empty caption");
  return result;
}

// V2 is an explicitly negotiated extension. A form owns a flat list of
// editable fields. There are no wire-level event handlers or action URLs.
size_t interactive(AgentSnapshot& model, Json obj, bool field = false, bool openui) {
  check(obj && json_type(obj) == JSON_OBJECT, "Expected interactive control");
  check(!field || !json_object_get(obj, "v"), "Nested version");
  const auto index = model.controls.size();
  check(index < max_controls, "Control limit exceeded");
  auto node = std::make_shared<AgentControl>();
  node->id = identifier(json_object_get(obj, "id"));
  check(!model.find(node->id), "Duplicate control id");
  model.controls.push_back(node);
  const auto type = text(json_object_get(obj, "type"));
  if (type == "button" && !field) {
    fields(obj, {"v", "type", "id", "text"});
    node->kind = AgentKind::Button;
    node->text = caption(json_object_get(obj, "text"));
  } else if (type == "form" && !field) {
    fields(obj, {"v", "type", "id", "title", "submit", "children"});
    node->kind = AgentKind::Form;
    node->text = optional_text(obj, "title");
    node->submit = caption(json_object_get(obj, "submit"));
    auto children = json_object_get(obj, "children");
    const auto n = count(children, 1, 16);
    for (size_t i = 0; i < n; ++i)
      node->children.push_back(interactive(model, json_array_get(children, i), true));
  } else {
    node->text = caption(json_object_get(obj, "label"));
    if (type == "input" || (openui && type == "textarea")) {
      fields(obj, {"v", "type", "id", "label", "placeholder", "value"});
      node->kind = type == "input" ? AgentKind::Input : AgentKind::TextArea;
      node->initial_value = optional_text(obj, "value");
      node->placeholder = optional_text(obj, "placeholder");
    } else if (type == "checkbox") {
      fields(obj, {"v", "type", "id", "label", "checked"});
      node->kind = AgentKind::Checkbox;
      if (auto value = json_object_get(obj, "checked")) {
        check(json_type(value) == JSON_BOOL, "Expected boolean");
        node->checked = json_bool(value);
      }
    } else if (type == "select") {
      fields(obj, {"v", "type", "id", "label", "options", "value"});
      node->kind = AgentKind::Select;
      auto options = json_object_get(obj, "options");
      const auto n = count(options, 1, 32);
      Keys keys;
      for (size_t i = 0; i < n; ++i) {
        auto option = json_array_get(options, i);
        AgentItem choice;
        if (openui) {
          fields(option, {"key", "text"});
          auto key = json_object_get(option, "key");
          choice.key = text(key, 128);
          check(!choice.key.empty() && keys.emplace(json_string(key), json_string_len(key)).second,
                "Invalid or duplicate option value");
          choice.text = text(json_object_get(option, "text"));
        } else choice = item(option, false, 1, keys);
        check(!choice.text.empty(), "Empty option");
        node->items.push_back(std::move(choice));
      }
      if (auto value = json_object_get(obj, "value")) {
        node->initial_value = openui ? text(value, 128) : identifier(value);
        check(keys.count(node->initial_value), "Unknown selected key");
      }
    } else throw Invalid{"Unsupported interactive control"};
  }
  return index;
}

size_t change(AgentSnapshot& model, Json obj, const std::string& op) {
  const auto id = identifier(json_object_get(obj, "id"));
  size_t index = 0;
  while (index < model.controls.size() && model.controls[index]->id != id) ++index;
  check(index < model.controls.size(), "Unknown target");
  auto node = std::make_shared<AgentControl>(*model.controls[index]);
  const auto kind = node->kind;
  if (op == "update" && kind == AgentKind::Progress) {
    fields(obj, {"v", "id", "op", "value"});
    node->value = percent(obj);
  } else if (op == "update" && (kind == AgentKind::Badge || kind == AgentKind::Label)) {
    fields(obj, {"v", "id", "op", "text", "color"});
    node->text = text(json_object_get(obj, "text"));
    if (auto c = json_object_get(obj, "color")) {
      check(kind == AgentKind::Badge, "Label has no color");
      node->color = color(c);
    }
  } else if (op == "append" && (kind == AgentKind::Table || kind == AgentKind::List ||
                               kind == AgentKind::Tree)) {
    if (kind == AgentKind::Table) fields(obj, {"v", "id", "op", "rows"});
    else fields(obj, {"v", "id", "op", "items"});
    populate(*node, obj, true);
  } else throw Invalid{"Unsupported operation for target"};
  model.controls[index] = std::move(node);
  return index;
}

// Only find safe preview cuts and enforce the depth budget before DOM
// allocation. Salts parses every candidate, including the untouched final body.
std::string candidate(std::string_view body, bool preview) {
  check(body.size() <= max_bytes, "Fence exceeds 64 KiB");
  std::string_view key;
  std::string stack;
  bool collection = false;
  size_t cut = 0;
  for (size_t i = 0; i < body.size(); ++i) {
    const auto c = body[i];
    if (c == '"') {
      const auto start = ++i;
      for (; i < body.size() && body[i] != '"'; ++i)
        if (body[i] == '\\') ++i;
      if (i >= body.size()) break;
      if (stack == "{") key = body.substr(start, i - start);
    } else if (c == '{' || c == '[') {
      if (stack == "{") {
        collection = c == '[' && (key == "rows" || key == "items" || key == "children");
        cut = 0;
      }
      stack.push_back(c);
      check(stack.size() <= 24, "JSON too deep");
    } else if (c == '}' || c == ']') {
      check(!stack.empty() && stack.back() == (c == '}' ? '{' : '['), "Unmatched delimiter");
      if (collection && stack == "{[") cut = i;
      stack.pop_back();
      if (stack.empty()) collection = false;
    } else if (collection && stack == "{[" && c == ',') {
      cut = i;
    }
  }
  if (preview && collection && cut) return std::string(body.substr(0, cut)) + "]}";
  return std::string(body);
}

AgentBlock reduce(AgentSnapshot& model, const Widget::Fence& fence, AgentProtocol protocol) {
  AgentBlock block{fence.block};
  const auto before = model.controls.size();
  try {
    const auto input = candidate(fence.body, fence.open);
    std::unique_ptr<json_value_t, decltype(&json_free)> root(
        json_parse(input.data(), input.size()), &json_free);
    check(root && json_type(root.get()) == JSON_OBJECT, "Expected one JSON object");
    const auto version = json_object_get(root.get(), "v");
    check(!version || json_type(version) == JSON_NUMBER, "Invalid version");
    if (version && json_number(version) == 2) {
      check(protocol == AgentProtocol::InteractiveV2, "Interactive controls disabled");
      if (fence.open) return block; // never mount partially received forms
      block.target = interactive(model, root.get());
      block.creates = true;
    } else {
      check(!version || json_number(version) == 1, "Unsupported version");
      const auto op = json_object_get(root.get(), "op");
      block.target = op ? change(model, root.get(), text(op)) : create(model, root.get());
      block.creates = !op;
    }
    block.state = fence.open ? AgentBlockState::Preview : AgentBlockState::Committed;
  } catch (const Invalid& e) {
    // Changes are copy-on-write. A failed card may have staged several children.
    model.controls.resize(before);
    if (!fence.open || fence.body.size() > max_bytes) {
      block.state = AgentBlockState::Error;
      block.error = e.reason;
    }
  }
  return block;
}

} // namespace

std::string_view detail::agent_language(const std::string& info) {
  const auto start = info.find_first_not_of(" \t");
  auto name = start == info.npos ? std::string_view{} :
         std::string_view(info).substr(start, info.find_last_not_of(" \t") - start + 1);
  return name == "openui-lang" ? "openui" : name;
}

size_t detail::admit_openui(AgentSnapshot& model, const std::string& tree) {
  const auto before = model.controls.size();
  try {
    const auto validated = candidate(tree, false);
    std::unique_ptr<json_value_t, decltype(&json_free)> root(
        json_parse(validated.data(), validated.size()), json_free);
    return create(model, root.get(), 1, false, true);
  } catch (const Invalid& e) {
    model.controls.resize(before);
    throw std::invalid_argument(e.reason);
  }
}

const AgentControl* AgentSnapshot::find(std::string_view id) const {
  if (!id.empty())
    for (const auto& control : controls)
      if (control->id == id) return control.get();
  return nullptr;
}

namespace {
std::atomic<std::uint64_t> next_generation{1};

// Salts reports the first invalid scalar. Only withhold the suffix if
// another chunk can still complete it, including the lead-specific bounds
// that exclude overlong encodings, surrogates and values above U+10FFFF.
bool partial_scalar(std::string_view suffix) {
  if (suffix.empty() || suffix.size() > 3) return false;
  const auto first = static_cast<unsigned char>(suffix.front());
  if (first < 0xc2 || first > 0xf4) return false;
  if (suffix.size() == 1) return true;
  const auto second = static_cast<unsigned char>(suffix[1]);
  if (first < 0xe0 || second < 0x80 || second > 0xbf ||
      (first == 0xe0 && second < 0xa0) || (first == 0xed && second >= 0xa0) ||
      (first == 0xf0 && second < 0x90) || (first == 0xf4 && second >= 0x90)) return false;
  return suffix.size() == 2 || (first >= 0xf0 && (static_cast<unsigned char>(suffix[2]) & 0xc0) == 0x80);
}

AgentAppend append_bytes(std::string& source, size_t offset, std::string_view bytes, size_t capacity) {
  if (offset > source.size()) return AgentAppend::Gap;
  const auto overlap = std::min(bytes.size(), source.size() - offset);
  if (std::string_view(source).substr(offset, overlap) != bytes.substr(0, overlap))
    return AgentAppend::Conflict;
  bytes.remove_prefix(overlap);
  if (bytes.empty()) return AgentAppend::Duplicate;
  if (bytes.size() > capacity - source.size()) return AgentAppend::CapacityExceeded;
  source.append(bytes.data(), bytes.size());
  return AgentAppend::Accepted;
}
}

AgentStreamSession::AgentStreamSession() : AgentStreamSession(AgentProtocol::DisplayV1) {}

AgentStreamSession::AgentStreamSession(AgentProtocol protocol)
    : generation_(next_generation.fetch_add(1, std::memory_order_relaxed)), protocol_(protocol) {}

AgentStreamSession::~AgentStreamSession() = default;

AgentAppend AgentStreamSession::append(size_t offset, std::string_view bytes) {
  if (evaluating_ || closed_) return AgentAppend::Closed;
  const auto before = source_.size();
  const size_t capacity = protocol_ == AgentProtocol::OpenUI ? max_bytes :
      protocol_ == AgentProtocol::OpenUIMessage ? detail::max_openui_message : Widget::kMaxMarkdownBytes - 1;
  const auto result = append_bytes(source_, offset, bytes, capacity);
  if (result != AgentAppend::Accepted) return result;
  if (protocol_ == AgentProtocol::OpenUIMessage) {
    const auto last = std::string_view(source_).substr(before).rfind('\n');
    if (last != source_.npos) message_end_ = before + last + 1;
  }
  dirty_ = true;
  return AgentAppend::Accepted;
}

AgentAppend OpenUIPatch::append(size_t offset, std::string_view bytes) {
  if (!basis_ || !basis_->openui() || !basis_->closed() || basis_->cancelled() || basis_->pending_effect)
    return AgentAppend::Closed;
  return append_bytes(bytes_, offset, bytes, max_bytes);
}

bool OpenUIPatch::finish(AgentStreamSession& session) {
  auto basis = std::move(basis_);
  return basis && session.apply_openui_patch(*basis, bytes_);
}

bool AgentStreamSession::flush() {
  if (evaluating_) return false;
  if (!dirty_) return valid_;
  if (protocol_ == AgentProtocol::OpenUI) return publish_openui(program_, false);
  if (protocol_ == AgentProtocol::OpenUIMessage) return flush_openui_message();
  const bool mixed = protocol_ == AgentProtocol::OpenUIMarkdown;
  size_t ready = source_.size();
  if (mixed) {
    // Transport offsets count all bytes. Only complete scalars enter the
    // Markdown parser, including in prose before or after a UI fence.
    const auto fresh = std::string_view(source_).substr(markdown_bytes_);
    const auto invalid = vstr_utf8_invalid_offset(vstr_from_buf(fresh.data(), fresh.size()));
    if (invalid != VSTR_NPOS) {
      if (closed_ || !partial_scalar(fresh.substr(invalid))) {
        dirty_ = valid_ = false;
        return false;
      }
      ready = markdown_bytes_ + invalid;
      if (valid_ && ready == markdown_bytes_) {
        dirty_ = false;
        return true;
      }
    }
  }
  auto document = Widget::prepare(source_.substr(0,ready));
  if (!document) {
    dirty_ = valid_ = false;
    return false;
  }

  auto fences = Widget::top_level_fences(document, closed_);
  fences.erase(std::remove_if(fences.begin(), fences.end(),
                              [&](const auto& f) {
                                const auto lang = detail::agent_language(f.info);
                                return lang != "guikits" &&
                                    !(protocol_ == AgentProtocol::OpenUIMarkdown && lang == "openui");
                              }), fences.end());
  // Reuse only an identical sequence of completed bodies. RichDoc positions
  // may move when subsequent reference definitions reclassify earlier prose.
  const auto complete = fences.size() - (!fences.empty() && fences.back().open ? 1u : 0u);
  const bool reuse = committed_ && complete >= bodies_.size() &&
      std::equal(bodies_.begin(), bodies_.end(), fences.begin(),
                 [mixed](const auto& body, const auto& fence) {
                   if (!mixed) return body == fence.body;
                   return body.front() == (detail::agent_language(fence.info) == "openui" ? 'o' : 'g') &&
                          std::string_view(body).substr(1) == fence.body;
                 });
  std::shared_ptr<AgentSnapshot> next(reuse ? new AgentSnapshot(*committed_) : new AgentSnapshot);
  next->generation_ = generation_;
  next->revision_ = visible_ ? visible_->revision_ + 1 : 1;
  next->closed_ = closed_;
  next->document = std::move(document);
  if (!reuse || complete != bodies_.size() || complete == fences.size() ||
      detail::agent_language(fences.back().info) != "openui") open_fence_.reset();
  for (size_t i = 0; i < next->blocks.size(); ++i)
    next->blocks[i].block = fences[i].block;
  auto apply = [&](AgentSnapshot& model, size_t i) {
    if (i < max_fences) model.blocks.push_back(detail::agent_language(fences[i].info) == "openui"
        ? detail::openui_block(model, fences[i], library_, components_, open_fence_, visible_.get())
        : reduce(model, fences[i], protocol_));
    else model.blocks.push_back({fences[i].block, AgentBlockState::Error,
                                 std::string::npos, false, "Too many UI fences"});
  };
  for (size_t i = next->blocks.size(); i < complete; ++i) apply(*next, i);
  auto visible = next;
  if (complete < fences.size()) {
    visible.reset(new AgentSnapshot(*next));
    apply(*visible, complete);
  }
  std::vector<std::string> bodies;
  bodies.reserve(complete);
  for (size_t i = 0; i < complete; ++i) {
    if (mixed) bodies.push_back((detail::agent_language(fences[i].info) == "openui" ? "o" : "g") + fences[i].body);
    else bodies.push_back(std::move(fences[i].body));
  }
  bodies_.swap(bodies);
  committed_ = std::move(next);
  visible_ = std::move(visible);
  markdown_bytes_ = ready;
  dirty_ = false;
  valid_ = true;
  return true;
}

bool AgentStreamSession::finish() {
  if (evaluating_) return false;
  if (!closed_) {
    closed_ = true;
    dirty_ = true;
  }
  return flush();
}

void AgentStreamSession::cancel() {
  if (evaluating_ || closed_) return;
  open_fence_.reset();
  program_.reset();
  if (visible_) {
    std::shared_ptr<AgentSnapshot> restored(new AgentSnapshot(*committed_));
    if (visible_ != committed_ && !visible_->openui())
      restored->blocks.push_back({visible_->blocks.back().block, AgentBlockState::Cancelled});
    restored->closed_ = true;
    restored->cancelled_ = true;
    restored->revision_ = visible_->revision() + 1;
    visible_ = std::move(restored);
  }
  closed_ = true;
  dirty_ = false;
  valid_ = bool(visible_);
}

} // namespace openui
