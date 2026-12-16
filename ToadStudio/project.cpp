#include "project.h"

#include <gUIkits/controller_toad.h>

#include <algorithm>
#include <cctype>
#include <functional>
#include <set>
#include <sstream>
#include <stdexcept>

namespace toadstudio {
namespace {

constexpr unsigned parse_flags =
    pugi::parse_default | pugi::parse_declaration | pugi::parse_comments;

Xml by_id(Xml root, std::string_view id) {
  if (id.empty() || !root)
    return {};
  if (id == root.attribute("id").value())
    return root;
  for (Xml child : root.children()) {
    if (auto found = by_id(child, id))
      return found;
  }
  return {};
}

bool identifier(std::string_view id) {
  const auto first = [](unsigned char c) { return std::isalpha(c) || c == '_'; };
  if (id.empty() || !first(static_cast<unsigned char>(id.front())))
    return false;
  return std::all_of(id.begin() + 1, id.end(),
                     [&](unsigned char c) { return first(c) || std::isdigit(c); });
}

void attribute(Xml node, const char *name, const std::string &value) {
  auto attr = node.attribute(name);
  if (!attr)
    attr = node.append_attribute(name);
  attr.set_value(value.c_str());
}

void write_offset(Xml node, WidgetOffset offset) {
  const auto set = [&](const char *name, int value) {
    if (value) attribute(node, name, std::to_string(value));
    else node.remove_attribute(name);
  };
  set("offsetX", offset.x);
  set("offsetY", offset.y);
}

Xml ensure(Xml node, const char *name) {
  if (auto child = node.child(name))
    return child;
  return node.append_child(name);
}

Xml set_named(Xml node, const char *tag, const char *key, const std::string &name) {
  if (auto value = node.find_child_by_attribute(tag, key, name.c_str()))
    return value;
  auto entry = node.append_child(tag);
  attribute(entry, key, name);
  return entry;
}

void apply_widget_template(Xml node, const Json &item) {
  attribute(node, "tw", item.value("tw", ""));
  for (auto key : {"kit", "variant", "size"})
    if (item.contains(key)) attribute(node, key, item.at(key).get<std::string>());
  if (auto props = item.find("props"); props != item.end())
    for (const auto &[key, value] : props->items())
      attribute(set_named(node, "property", "name", key), "value", value.get<std::string>());
}

std::vector<std::string> words(const std::string &source) {
  std::vector<std::string> tokens;
  std::istringstream in(source);
  for (std::string token; in >> token;)
    tokens.push_back(std::move(token));
  return tokens;
}

std::string join(const std::vector<std::string> &tokens) {
  std::string result;
  for (const auto &token : tokens) {
    if (!result.empty())
      result += ' ';
    result += token;
  }
  return result;
}

std::string class_name(Xml root) {
  return root.attribute("class") ? root.attribute("class").value()
                                 : std::string(root.attribute("id").value());
}

void for_nodes(Xml node, const std::function<void(Xml)> &visit) {
  if (!node || node.type() != pugi::node_element)
    return;
  visit(node);
  for (auto child : node.children())
    for_nodes(child, visit);
}

void update_refs(Xml root, const std::map<std::string, std::string> &ids) {
  for_nodes(root, [&](Xml node) {
    for (const auto *name : {"sender", "receiver", "action", "anchor", "initialPage"}) {
      auto attr = node.attribute(name);
      const auto it = ids.find(attr.value());
      if (attr && it != ids.end())
        attr.set_value(it->second.c_str());
    }
    if (std::string_view(node.name()) == "property") {
      const auto name = std::string_view(node.attribute("name").value());
      auto value = node.attribute("value");
      const auto it = ids.find(value.value());
      if ((name == "action" || name == "anchor") && value && it != ids.end())
        value.set_value(it->second.c_str());
    }
    if (auto expr = node.attribute("expr")) {
      std::string rewritten;
      const std::string text = expr.value();
      for (std::size_t i = 0; i < text.size();) {
        if (text[i] == '\'' || text[i] == '"') {
          const auto quote = text[i];
          rewritten += text[i++];
          while (i < text.size()) {
            const char ch = text[i++];
            rewritten += ch;
            if (ch == quote) break;
            if (ch == '\\' && i < text.size()) rewritten += text[i++];
          }
          continue;
        }
        const auto c = static_cast<unsigned char>(text[i]);
        if (!std::isalpha(c) && c != '_') {
          rewritten += text[i++];
          continue;
        }
        const auto start = i++;
        while (i < text.size() &&
               (std::isalnum(static_cast<unsigned char>(text[i])) || text[i] == '_'))
          ++i;
        const auto token = text.substr(start, i - start);
        const auto it = ids.find(token);
        rewritten += it != ids.end() ? it->second : token;
      }
      expr.set_value(rewritten.c_str());
    }
  });
}

void remember(std::vector<std::string> &history, const std::string &text) {
  if (history.empty() || history.back() != text)
    history.push_back(text);
  if (history.size() > 48)
    history.erase(history.begin());
}

bool valid_connection(Xml root, std::string_view sender_id, std::string_view signal,
                      std::string_view receiver_id, const SlotCall &call) {
  const auto sender = by_id(root, sender_id);
  const auto kind = widget_kind(sender);
  const auto sender_tag = std::string_view(sender.name());
  const bool click = (kind == "Button" || sender_tag == "action") && signal == "onClick";
  const bool text_change = (kind == "Input" || kind == "Select") && signal == "onChange(text)";
  const bool toggle = (kind == "Switch" || kind == "Checkbox") && signal == "onChange(checked)";
  const bool slider = kind == "Slider" && signal == "onChange(value)";
  const bool tick = kind == "Timer" && signal == "onTick";
  const bool selection = kind == "DataTable" && signal == "onSelect(row)";
  const bool chart_selection = kind == "Chart" && signal == "onSelect(point)";
  if ((!click && !text_change && !toggle && !slider && !tick && !selection && !chart_selection) ||
      call.name.empty())
    return false;
  if (receiver_id == "$controller") return call.argument.empty();
  if (chart_selection) return false;
  if (receiver_id == "$router")
    return (call.name == "replace" || call.name == "openModal") &&
           call.argument.size() > 2 &&
           ((call.argument.front() == '\'' && call.argument.back() == '\'') ||
            (call.argument.front() == '"' && call.argument.back() == '"'));
  if (receiver_id == "$modal")
    return call.name == "close" && (call.argument == "true" || call.argument == "false");
  const auto receiver = by_id(root, receiver_id);
  const auto receiver_kind = widget_kind(receiver);
  if (receiver_kind == "HttpClient") return call.name == "reload" && call.argument.empty();
  if (receiver_kind == "DataTable")
    return (call.name == "filter" || call.name == "filterDepartment") &&
           call.argument == "text" && text_change;
  if (receiver_kind == "Label" || receiver_kind == "Input" || receiver_kind == "Button")
    return call.name == "setText" && (call.argument == "text" && text_change);
  return false;
}

} // namespace

SlotCall parse_slot(std::string_view value) {
  const auto start = value.find('(');
  if (start == std::string_view::npos || value.back() != ')') return {};
  auto name = trim(std::string(value.substr(0, start)));
  if (!identifier(name)) return {};
  return {std::move(name), trim(std::string(value.substr(start + 1, value.size() - start - 2)))};
}

std::string trim(std::string text) {
  const auto visible = [](unsigned char c) { return !std::isspace(c); };
  const auto from = std::find_if(text.begin(), text.end(), visible);
  return from == text.end()
             ? ""
             : std::string(from, std::find_if(text.rbegin(), text.rend(), visible).base());
}

std::string fold(std::string text) {
  std::transform(text.begin(), text.end(), text.begin(),
                 [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
  return text;
}

bool contains(std::string text, const std::string &query) {
  return fold(std::move(text)).find(fold(query)) != std::string::npos;
}

std::string_view widget_kind(Xml node) {
  const std::string_view tag = node.name();
  if (tag == "widget" || tag == "object")
    return node.attribute("class").value();
  if (tag == "div" || tag == "main" || tag == "section" || tag == "article" ||
      tag == "nav" || tag == "header" || tag == "footer" || tag == "aside" ||
      tag == "form" || tag == "fieldset")
    return "Panel";
  if (tag == "button") return "Button";
  if (tag == "input") return "Input";
  if (tag == "select") return "Select";
  if (tag == "slider") return "Slider";
  if (tag == "checkbox") return "Checkbox";
  if (tag == "switch") return "Switch";
  if (tag == "label" || tag == "span" || tag == "p" || tag == "legend" ||
      (tag.size() == 2 && tag[0] == 'h' && tag[1] >= '1' && tag[1] <= '6'))
    return "Label";
  return {};
}

bool native_widget(Xml node) {
  const std::string_view tag = node.name();
  return tag != "widget" && tag != "object" && !widget_kind(node).empty();
}

bool visual_widget(Xml node) {
  return std::string_view(node.name()) == "widget" || native_widget(node);
}

const char *widget_classes(Xml node) {
  return node.attribute(native_widget(node) ? "class" : "tw").value();
}

Xml first_widget(Xml owner) {
  for (auto node : owner.children())
    if (visual_widget(node)) return node;
  return {};
}

std::vector<Xml> widgets(Xml owner) {
  std::vector<Xml> result;
  for (auto node : owner.children())
    if (visual_widget(node)) result.push_back(node);
  return result;
}

bool container(Xml node) {
  return container_kind(widget_kind(node));
}

std::string prop(Xml node, std::string_view key) {
  const auto name = std::string(key);
  const auto child = node.find_child_by_attribute("property", "name", name.c_str());
  if (child) return child.attribute("value").value();
  if (const auto attr = node.attribute(name.c_str())) return attr.value();
  if (key == "text" && native_widget(node)) return node.text().get();
  return {};
}

std::string binding_value(Xml node, std::string_view key) {
  return node.find_child_by_attribute("bind", "property", std::string(key).c_str())
      .attribute("expr")
      .value();
}

std::string node_label(Xml node) {
  for (const auto *key : {"text", "title", "placeholder", "value"}) {
    if (auto value = prop(node, key); !value.empty())
      return value;
  }
  return node.attribute("id").value();
}

static std::string validate_visual_children(Xml owner) {
  const std::string_view owner_tag = owner.name();
  unsigned visual_roots = 0;
  bool native_root = false;
  for (auto node : owner.children()) {
    if (((owner_tag == "input" || owner_tag == "select") &&
         (node.type() == pugi::node_pcdata || node.type() == pugi::node_cdata)) &&
        !trim(node.value()).empty())
      return "Unsupported text inside <" + std::string(owner_tag) + ">";
    if (node.type() != pugi::node_element) continue;
    const std::string_view tag = node.name();
    if (owner_tag == "select" && tag == "option") {
      for (auto content : node.children()) {
        if (content.type() == pugi::node_element)
          return "An option in a visual document must contain text";
      }
      continue;
    }
    if ((owner_tag == "ui" && (tag == "imports" || tag == "nonvisual" || tag == "actions" ||
                              tag == "connections")) ||
        (owner_tag != "ui" && (tag == "property" || tag == "bind")))
      continue;
    if (!visual_widget(node) || owner_tag == "input" || owner_tag == "select" ||
        owner_tag == "label") {
      return "Unsupported <" + std::string(tag) + "> inside <" + std::string(owner_tag) + ">";
    }
    if ((widget_kind(owner) == "Tabs" || widget_kind(owner) == "Accordion") &&
        (!container(node) || !*node.attribute("id").value()))
      return "Tab and accordion pages need a container with an ID";
    if (owner_tag == "ui") {
      ++visual_roots;
      native_root |= native_widget(node);
      if (native_root && visual_roots > 1)
        return "A native visual document requires one root control";
    }
    if (native_widget(node)) {
      for (auto attr : node.attributes()) {
        const std::string_view name = attr.name();
        if (name.rfind("on:", 0) == 0 || name.rfind("bind:", 0) == 0)
          return "Use ToadStudio connections and bindings for " + std::string(name);
      }
    }
    if (auto error = validate_visual_children(node); !error.empty()) return error;
  }
  return {};
}

std::string token_group(std::string_view token) {
  const auto colon = token.find(':');
  if (colon != std::string_view::npos)
    token.remove_prefix(colon + 1);
  if (token == "flex-row" || token == "flex-col")
    return "axis";
  if (token == "flex" || token == "grid" || token == "hidden")
    return "display";
  if (token == "border" || token == "border-0" || token == "border-b" || token == "border-r")
    return "stroke";
  if (token == "rounded" || token.rfind("rounded-", 0) == 0)
    return "radius";
  if (token.rfind("font-", 0) == 0)
    return "weight";
  if (token.rfind("border-", 0) == 0)
    return "borderColor";
  if (token.rfind("text-", 0) == 0) {
    return token == "text-xs" || token == "text-sm" || token == "text-base" || token == "text-lg" ||
                   token == "text-xl" || token == "text-2xl"
               ? "fontSize"
               : "textColor";
  }
  if (token.rfind("bg-", 0) == 0)
    return "background";
  if (token.rfind("gap-", 0) == 0)
    return "gap";
  if (token.rfind("w-", 0) == 0)
    return "width";
  if (token.rfind("h-", 0) == 0)
    return "height";
  if (token.rfind("items-", 0) == 0)
    return "items";
  if (token.rfind("justify-", 0) == 0)
    return "justify";
  if (token.rfind("p-", 0) == 0 || token.rfind("px-", 0) == 0 || token.rfind("py-", 0) == 0 ||
      token.rfind("pt-", 0) == 0 || token.rfind("pr-", 0) == 0 || token.rfind("pb-", 0) == 0 ||
      token.rfind("pl-", 0) == 0)
    return std::string(token.substr(0, token.find('-')));
  return {};
}

bool Document::update(std::string text, const Validate &validate) {
  source = std::move(text);
  pugi::xml_document candidate;
  const auto result =
      candidate.load_buffer(source.data(), source.size(), parse_flags, pugi::encoding_utf8);
  if (!result) {
    error = std::string(result.description()) + " near byte " + std::to_string(result.offset);
    return false;
  }
  const auto root = candidate.document_element();
  const std::string_view type = root.name();
  if (type != "ui" && type != "project" && type != "datamodule") {
    error = "Expected <ui>, <project>, or <datamodule>";
    return false;
  }
  unsigned root_count = 0;
  for (const auto child : candidate.children())
    root_count += child.type() == pugi::node_element;
  if (root_count != 1) {
    error = "The document must have a single root element";
    return false;
  }
  error.clear();
  if (type == "ui") {
    error = validate_visual_children(root);
    if (!error.empty()) return false;
  }
  std::set<std::string> ids;
  if (type != "project") {
    for_nodes(root, [&](Xml node) {
      const auto tag = std::string_view(node.name());
      if (!visual_widget(node) && tag != "object" && tag != "action" && tag != "option")
        return;
      const std::string id = node.attribute("id").value();
      if (id.empty() && (native_widget(node) || tag == "option"))
        return;
      if (!identifier(id))
        error = "Invalid component ID: " + id;
      else if (!ids.insert(id).second)
        error = "Duplicate component ID: " + id;
    });
  }
  if (!error.empty())
    return false;
  for (auto link : root.child("connections").children("connection")) {
    const auto sender = link.attribute("sender").value();
    const auto signal = link.attribute("signal").value();
    const auto receiver = link.attribute("receiver").value();
    const auto slot = link.attribute("slot").value();
    if (!valid_connection(root, sender, signal, receiver, parse_slot(slot))) {
      error = std::string("Invalid connection: ") + sender + "." + signal + " -> " +
              receiver + "." + slot;
      return false;
    }
  }
  if (validate) {
    error = validate(root);
    if (!error.empty()) return false;
  }
  parsed = std::move(candidate);
  last_valid_source = source;
  return true;
}

bool Document::commit(std::string &diagnostic, const Validate &validate) {
  const auto previous = source;
  std::ostringstream out;
  parsed.save(out, "  ", pugi::format_default, pugi::encoding_utf8);
  if (!update(out.str(), validate)) {
    diagnostic = error;
    update(previous);
    return false;
  }
  if (source != previous) {
    remember(undo, previous);
    redo.clear();
  }
  return true;
}

Project::Project(Json data)
    : palette(std::move(data.at("palette"))), colors(std::move(data.at("colors"))) {
  for (auto& group : palette) {
    if (group.value("id", "") != "data") continue;
    auto& items = group.at("items");
    if (std::none_of(items.begin(), items.end(),
                     [](const Json& item) { return item.value("kind", "") == "Chart"; })) {
      items.push_back({{"kind", "Chart"}, {"className", "Chart"}, {"label", "Chart (图表)"},
                       {"desc", "gChart 图表，可连接 Toad 数据点选择"},
                       {"tw", "w-full h-[280px] rounded-lg bg-slate-900 border border-slate-800"},
                       {"props", {{"spec", R"json({"title":{"text":"Revenue"},"legend":{"show":true},"xAxis":{"type":"category","data":["Jan","Feb"]},"yAxis":{"type":"value"},"series":[{"name":"Retail","type":"bar","data":[{"id":"jan","name":"Jan","value":[0,35]}]},{"name":"Wholesale","type":"bar","data":[{"id":"feb","name":"Feb","value":[1,84]}]}]})json"}}}});
    }
    break;
  }
  native_catalog_ = make_catalog(palette, Catalog::Native);
  daisy_catalog_ = make_catalog(palette, Catalog::Daisy);
  shadcn_catalog_ = make_catalog(palette, Catalog::Shadcn);
  for (auto &[name, text] : data.at("documents").items()) {
    if (!docs[name].update(text.get<std::string>()))
      throw std::runtime_error("Invalid initial project document " + name + ": " +
                               docs[name].error);
  }
  for (const auto &user : data.at("users"))
    users.push_back({user.at("id").get<std::string>(), user.at("name").get<std::string>(),
                     user.at("dept").get<std::string>(), user.at("role").get<std::string>(),
                     user.at("online").get<bool>()});
  if (auto entries = data.find("controllers"); entries != data.end())
    for (const auto &[doc, source] : entries->items())
      if (docs.count(doc)) controllers.emplace(doc, source.get<std::string>());
  if (const auto error = validate_references({}, {}); !error.empty())
    throw std::runtime_error(error);
  if (auto drafts = data.find("drafts"); drafts != data.end())
    for (const auto &[doc, source] : drafts->items()) {
      const auto &name = doc;
      if (auto it = docs.find(doc); it != docs.end())
        it->second.update(source.get<std::string>(),
            [&](Xml root) { return validate_references(name, root); });
    }
  if (docs.empty()) throw std::runtime_error("The project has no documents");
  if (auto active = data.find("active_document"); active != data.end())
    select(active->get<std::string>(), data.value("selection", std::string{}));
  if (!docs.count(state.selection.doc)) select(docs.begin()->first);
  if (!selected()) select(state.selection.doc);
  state.catalog = widget_catalog(selected());
}

Json Project::snapshot() const {
  Json documents = Json::object(), drafts = Json::object(), data = Json::array();
  for (const auto &[name, doc] : docs) {
    documents[name] = doc.last_valid_source;
    if (!doc.error.empty()) drafts[name] = doc.source;
  }
  for (const auto &user : users)
    data.push_back({{"id", user.id}, {"name", user.name}, {"dept", user.dept},
                    {"role", user.role}, {"online", user.online}});
  return {{"documents", std::move(documents)}, {"drafts", std::move(drafts)},
          {"palette", palette}, {"colors", colors}, {"users", std::move(data)},
          {"controllers", controllers}, {"active_document", state.selection.doc},
          {"selection", state.selection.id}};
}

Document &Project::active() { return docs.at(state.selection.doc); }
const Document &Project::active() const { return docs.at(state.selection.doc); }
Xml Project::selected() const { return node(state.selection.doc, state.selection.id); }

Xml Project::root(std::string_view name) const {
  const auto it = docs.find(name);
  return it == docs.end() ? Xml{} : it->second.parsed.document_element();
}

Xml Project::node(std::string_view doc, std::string_view id) const { return by_id(root(doc), id); }

void Project::select(std::string doc, std::string id) {
  if (docs.find(doc) == docs.end())
    return;
  if (id.empty())
    id = first_widget(root(doc)).attribute("id").value();
  state.selection = {std::move(doc), std::move(id)};
  for (auto page = selected(); page; page = page.parent()) {
    auto owner = page.parent();
    if (widget_kind(owner) == "Tabs" || widget_kind(owner) == "Accordion")
      design_pages_[{state.selection.doc, owner.attribute("id").value()}] = page.attribute("id").value();
  }
}

bool Project::edit_source(std::string text) {
  auto &doc = active();
  if (text == doc.source)
    return doc.error.empty();
  if (doc.error.empty())
    remember(doc.undo, doc.source);
  doc.redo.clear();
  const bool valid = doc.update(std::move(text), [&](Xml root) {
    return validate_references(state.selection.doc, root);
  });
  ++revision;
  if (valid && !selected())
    state.selection.id = first_widget(root(state.selection.doc)).attribute("id").value();
  return valid;
}

void Project::edit_controller(std::string text) {
  auto &source = controllers[state.selection.doc];
  if (source == text) return;
  source = std::move(text);
  ++revision;
}

bool Project::can_edit(Document &doc) {
  if (doc.error.empty())
    return true;
  state.notice = "XML 有语法错误，请先修复源码。画布保留最近有效版本。";
  return false;
}

bool Project::commit(Document &doc) {
  const auto previous = doc.source;
  std::string diagnostic;
  const auto owner = std::find_if(docs.begin(), docs.end(),
      [&](const auto &entry) { return &entry.second == &doc; });
  if (!doc.commit(diagnostic, [&](Xml root) { return validate_references(owner->first, root); })) {
    state.notice = std::move(diagnostic);
    return false;
  }
  if (doc.source != previous) ++revision;
  state.notice = "XML synced with the canvas";
  return true;
}

std::string Project::validate_references(std::string_view replacement, Xml candidate) const {
  const auto document_root = [&](std::string_view name) {
    return name == replacement ? candidate : root(name);
  };
  std::string error;
  for (const auto &[name, _] : docs) {
    const auto &document_name = name;
    const auto tree = document_root(name);
    for_nodes(tree, [&](Xml item) {
      if (!error.empty() || !visual_widget(item)) return;
      const auto action = prop(item, "action");
      if (!action.empty()) {
        const auto local = by_id(tree, action);
        if (std::string_view(local.name()) == "action") return;
        std::size_t matches = 0;
        if (!local) {
          for (const auto &[other, doc] : docs)
            if (other != document_name &&
                std::string_view(by_id(document_root(other), action).name()) == "action") ++matches;
        }
        if (matches != 1) error = document_name + ": unresolved or ambiguous Action " + action;
      }
    });
    if (!error.empty()) return error;
    for (const auto link : tree.child("connections").children("connection")) {
      if (std::string_view(link.attribute("receiver").value()) != "$router") continue;
      const auto call = parse_slot(link.attribute("slot").value());
      const auto target = call.argument.substr(1, call.argument.size() - 2);
      const auto matches = std::count_if(docs.begin(), docs.end(), [&](const auto &entry) {
        const auto page = document_root(entry.first);
        return std::string_view(page.name()) == "ui" && target == page.attribute("class").value();
      });
      if (matches != 1) return name + ": unresolved or ambiguous page " + target;
    }
  }
  return {};
}

std::string Project::unique(Xml tree, std::string_view stem) const {
  auto name = std::string(stem);
  if (!by_id(tree, name))
    return name;
  for (unsigned n = 2;; ++n) {
    auto candidate = name + std::to_string(n);
    if (!by_id(tree, candidate))
      return candidate;
  }
}

bool Project::rename(const std::string &raw) {
  auto &doc = active();
  const auto id = trim(raw);
  const auto old = state.selection.id;
  auto item = selected();
  if (!item || id == old || !can_edit(doc))
    return false;
  if (!identifier(id) || node(state.selection.doc, id)) {
    state.notice = "ID 必须是唯一的标识符";
    return false;
  }
  if (std::string_view(item.name()) == "action" && referenced_outside_document(old)) {
    state.notice = "此 Action 被其他文档引用";
    return false;
  }
  attribute(item, "id", id);
  update_refs(root(state.selection.doc), {{old, id}});
  if (!commit(doc)) return false;
  select(state.selection.doc, id);
  return true;
}

bool Project::property(std::string key, std::string value) {
  key = trim(std::move(key));
  auto &doc = active();
  const auto item = selected();
  if (!item || !identifier(key) || !can_edit(doc))
    return false;
  if (key == "id") return rename(value);
  if (std::string_view(item.name()) == "action")
    attribute(item, key.c_str(), value);
  else if (native_widget(item)) {
    if (key == "text" && !item.attribute("text")) item.text().set(value.c_str());
    else attribute(item, key.c_str(), value);
  }
  else
    attribute(set_named(item, "property", "name", key), "value", value);
  return commit(doc);
}

bool Project::binding(std::string key, std::string value) {
  key = trim(std::move(key));
  auto &doc = active();
  auto item = selected();
  if (!item || !identifier(key) || !can_edit(doc))
    return false;
  if (trim(value).empty()) {
    item.remove_child(item.find_child_by_attribute("bind", "property", key.c_str()));
  } else {
    attribute(set_named(item, "bind", "property", key), "expr", value);
  }
  return commit(doc);
}

bool Project::set_classes(std::string tokens) {
  auto &doc = active();
  const auto item = selected();
  if (!item || !visual_widget(item) || !can_edit(doc))
    return false;
  attribute(item, native_widget(item) ? "class" : "tw", trim(std::move(tokens)));
  return commit(doc);
}

bool Project::set_style_group(std::string_view group, std::string token) {
  const auto item = selected();
  if (!item)
    return false;
  auto tokens = words(widget_classes(item));
  const auto prefix = state.variant.empty() ? "" : state.variant + ":";
  tokens.erase(std::remove_if(tokens.begin(), tokens.end(),
                              [&](const std::string &existing) {
                                const auto end = existing.find(':');
                                const auto variant =
                                    end == std::string::npos ? "" : existing.substr(0, end + 1);
                                return variant == prefix && token_group(existing) == group;
                              }),
               tokens.end());
  if (!token.empty())
    tokens.push_back(prefix + token);
  return set_classes(join(tokens));
}

const Json &Project::catalog() const {
  if (state.catalog == Catalog::Daisy) return daisy_catalog_;
  if (state.catalog == Catalog::Shadcn) return shadcn_catalog_;
  return native_catalog_;
}

Xml Project::active_page(Xml owner, bool design) const {
  if (design) {
    // Selection takes priority after an XML edit, rename, or undo.
    for (auto page = selected(); page; page = page.parent())
      if (page.parent() == owner) return page;
    const auto saved = design_pages_.find({state.selection.doc, owner.attribute("id").value()});
    if (saved != design_pages_.end())
      if (auto page = owner.find_child_by_attribute("id", saved->second.c_str())) return page;
  }
  if (auto initial = owner.attribute("initialPage"))
    if (auto page = owner.find_child_by_attribute("id", initial.value())) return page;
  return first_widget(owner);
}

bool Project::set_initial_page(const std::string &id) {
  auto owner = selected();
  auto page = node(state.selection.doc, id);
  if (!can_edit(active()) || (widget_kind(owner) != "Tabs" && widget_kind(owner) != "Accordion") ||
      !page || page.parent() != owner || !container(page)) return false;
  attribute(owner, "initialPage", id);
  if (!commit(active())) return false;
  design_pages_[{state.selection.doc, state.selection.id}] = id;
  return true;
}

bool Project::set_theme(Catalog kit, const std::string &name) {
  auto &doc = active();
  const auto &choices = theme_options(kit);
  auto tree = root(state.selection.doc);
  if (std::string_view(tree.name()) != "ui" || !can_edit(doc) ||
      std::find(choices.begin(), choices.end(), name) == choices.end()) return false;
  attribute(tree, kit == Catalog::Daisy ? "daisyTheme" : "shadcnTheme", name);
  return commit(doc);
}

bool Project::set_appearance(std::string_view option, const std::string &value) {
  auto item = selected();
  const auto kit = widget_catalog(item);
  if (!item || kit == Catalog::Native || !can_edit(active())) return false;
  if (option == "variant") {
    const auto &options = variant_options(kit, widget_kind(item));
    if (std::find(options.begin(), options.end(), value) == options.end()) return false;
  } else if (option != "size" || widget_kind(item) != "Button" ||
             (value != "sm" && value != "md" && value != "lg")) return false;
  attribute(item, option == "size" ? "size" : "variant", value);
  return commit(active());
}

bool Project::insert(const Json &item, Selection target) {
  auto owner = docs.find(target.doc);
  if (owner == docs.end() || !can_edit(owner->second))
    return false;
  auto tree = root(target.doc);
  const auto kind = item.value("kind", "");
  const auto klass = item.value("className", "");
  if (kind.empty() || klass.empty() || std::string_view(tree.name()) == "project")
    return false;
  std::string stem = kind;
  stem.front() = static_cast<char>(std::tolower(static_cast<unsigned char>(stem.front())));
  const auto id = unique(tree, stem);
  auto destination = node(target.doc, target.id);
  Xml child;
  if (item.value("isNonVisual", false)) {
    child = kind == "Action" ? ensure(tree, "actions").append_child("action")
                             : ensure(tree, "nonvisual").append_child("object");
  } else {
    if (std::string_view(tree.name()) != "ui")
      return false;
    if (!destination)
      destination = first_widget(tree);
    if (destination && !container(destination))
      destination = destination.parent();
    if (!destination || !visual_widget(destination))
      destination = tree;
    if (widget_kind(destination) == "Viewport") return false;
    const bool split = widget_kind(destination) == "SplitView" &&
                       std::string_view(widget_classes(destination)).find("flex-row") != std::string_view::npos;
    if ((widget_kind(destination) == "Tabs" || widget_kind(destination) == "Accordion" || split) &&
        !container_kind(klass)) {
      destination = split ? first_widget(destination) : active_page(destination, target.doc == state.selection.doc);
      if (!destination) return false;
    }
    child = destination.append_child("widget");
    apply_widget_template(child, item);
    if (auto parts = item.find("children"); parts != item.end() && parts->is_array() && container_kind(klass)) {
      for (const auto &part : *parts) {
        if (!part.is_object() || !part.contains("className") || !part.at("className").is_string()) continue;
        const auto type = part.at("className").get<std::string>();
        if (!identifier(type)) continue;
        auto widget = child.append_child("widget");
        attribute(widget, "id", unique(tree, id + type));
        attribute(widget, "class", type);
        apply_widget_template(widget, part);
      }
    }
    if (kind == "Tabs" || kind == "Accordion" || kind == "SplitView") {
      for (int i = 1; i <= 2; ++i) {
        auto section = child.append_child("widget");
        attribute(section, "class", "Panel");
        attribute(section, "id", unique(tree, id + "Page" + std::to_string(i)));
        attribute(section, "tw", "flex flex-col gap-2 p-3 rad-page");
        if (kind == "SplitView") continue;
        attribute(set_named(section, "property", "name", "title"), "value",
                  std::string(kind == "Tabs" ? "Tab " : "Section ") + std::to_string(i));
      }
    }
  }
  attribute(child, "id", id);
  if (kind != "Action")
    attribute(child, "class", klass);
  if (item.value("isNonVisual", false) && item.contains("props")) {
    for (const auto &[key, value] : item.at("props").items()) {
      if (kind == "Action")
        attribute(child, key.c_str(), value.get<std::string>());
      else
        attribute(set_named(child, "property", "name", key), "value", value.get<std::string>());
    }
  }
  if (item.contains("binds")) {
    for (const auto &entry : item.at("binds"))
      attribute(set_named(child, "bind", "property", entry.value("property", "")), "expr",
                entry.value("expr", ""));
  }
  if (item.value("isCompositeTemplate", false)) {
    auto input = child.append_child("widget");
    attribute(input, "id", unique(tree, "headerSearch"));
    attribute(input, "class", "Input");
    attribute(input, "tw",
              "w-[200px] px-3 py-1.5 rounded-md bg-slate-900 border border-slate-700 text-xs");
    attribute(set_named(input, "property", "name", "placeholder"), "value", "输入搜索条件...");
    auto button = child.append_child("widget");
    attribute(button, "id", unique(tree, "headerButton"));
    attribute(button, "class", "Button");
    attribute(button, "tw", "px-3 py-1.5 rounded-md bg-indigo-600 text-white text-xs");
    attribute(set_named(button, "property", "name", "text"), "value", "搜索");
  }
  if (!commit(owner->second)) return false;
  select(target.doc, id);
  return true;
}

bool Project::referenced_outside_document(std::string_view id) const {
  for (const auto &[name, doc] : docs) {
    if (name == state.selection.doc || node(name, id)) continue;
    bool used = false;
    for_nodes(doc.parsed.document_element(), [&](Xml item) {
      if (visual_widget(item)) used |= id == prop(item, "action");
    });
    if (used) return true;
  }
  return false;
}

bool Project::remove() {
  auto &doc = active();
  auto item = selected();
  if (!item || item == root(state.selection.doc) || !can_edit(doc))
    return false;
  auto parent = item.parent();
  std::set<std::string> removed;
  bool externally_referenced = false;
  for_nodes(item, [&](Xml child) {
    if (auto id = child.attribute("id")) {
      removed.insert(id.value());
      if (std::string_view(child.name()) == "action")
        externally_referenced |= referenced_outside_document(id.value());
    }
  });
  if (externally_referenced) {
    state.notice = "此 Action 被其他文档引用";
    return false;
  }
  const std::string parent_id = parent.attribute("id").value();
  parent.remove_child(item);
  const auto tree = root(state.selection.doc);
  for_nodes(tree, [&](Xml child) {
    for (const auto *name : {"action", "anchor", "initialPage"})
      if (removed.count(child.attribute(name).value())) child.remove_attribute(name);
    const auto action = child.find_child_by_attribute("property", "name", "action");
    if (action && removed.count(action.attribute("value").value())) child.remove_child(action);
  });
  auto links = tree.child("connections");
  for (auto link = links.child("connection"); link;) {
    const auto next = link.next_sibling("connection");
    if (removed.count(link.attribute("sender").value()) ||
        removed.count(link.attribute("receiver").value()))
      links.remove_child(link);
    link = next;
  }
  if (!commit(doc)) return false;
  select(state.selection.doc, parent_id);
  return true;
}

bool Project::duplicate() {
  auto &doc = active();
  const auto item = selected();
  if (!item || item == root(state.selection.doc) || !can_edit(doc))
    return false;
  const auto tree = root(state.selection.doc);
  auto clone = item.parent().insert_copy_after(item, item);
  std::map<std::string, std::string> ids;
  for_nodes(clone, [&](Xml n) {
    if (const auto id = n.attribute("id")) {
      auto replacement = unique(tree, std::string(id.value()) + "Copy");
      ids[id.value()] = replacement;
      attribute(n, "id", replacement);
    }
  });
  update_refs(clone, ids);
  auto links = tree.child("connections");
  std::vector<Xml> outgoing;
  for (const auto link : links.children("connection"))
    if (ids.count(link.attribute("sender").value())) outgoing.push_back(link);
  for (auto link : outgoing) update_refs(links.append_copy(link), ids);
  const std::string id = clone.attribute("id").value();
  if (!commit(doc)) return false;
  select(state.selection.doc, id);
  return true;
}

bool Project::move(int direction) {
  auto &doc = active();
  auto item = selected();
  if (!item || !can_edit(doc))
    return false;
  const auto step = [&](Xml node) {
    return direction < 0 ? node.previous_sibling() : node.next_sibling();
  };
  auto sibling = step(item);
  while (sibling && (visual_widget(item) ? !visual_widget(sibling)
                                        : std::string_view(sibling.name()) != item.name()))
    sibling = step(sibling);
  if (!sibling)
    return false;
  if (direction < 0)
    item.parent().insert_move_before(item, sibling);
  else
    item.parent().insert_move_after(item, sibling);
  return commit(doc);
}

Project::WidgetMove Project::resolve_widget_move(const Selection &source, const Selection &target,
                                                 WidgetDrop drop) const {
  const auto doc = docs.find(source.doc);
  if (source.doc != target.doc || doc == docs.end() || !doc->second.error.empty())
    return {};
  const auto item = node(source.doc, source.id);
  const auto anchor = node(target.doc, target.id);
  if (!visual_widget(item) || !visual_widget(item.parent()) || !visual_widget(anchor) ||
      item == anchor)
    return {};

  const auto parent = drop == WidgetDrop::Inside ? anchor : anchor.parent();
  if (!visual_widget(parent) || !container(parent) || widget_kind(parent) == "Viewport" ||
      ((widget_kind(parent) == "Tabs" || widget_kind(parent) == "Accordion") && !container(item)))
    return {};
  for (auto ancestor = parent; ancestor; ancestor = ancestor.parent())
    if (ancestor == item)
      return {};

  if (parent == item.parent()) {
    auto sibling = drop == WidgetDrop::After ? item.previous_sibling() : item.next_sibling();
    while (sibling && !visual_widget(sibling))
      sibling = drop == WidgetDrop::After ? sibling.previous_sibling() : sibling.next_sibling();
    if (drop == WidgetDrop::Inside ? !sibling : sibling == anchor) return {};
  }
  return {item, parent, anchor};
}

bool Project::can_move_widget(const Selection &source, const Selection &target,
                              WidgetDrop drop) const {
  return static_cast<bool>(resolve_widget_move(source, target, drop).item);
}

bool Project::move_widget(const Selection &source, const Selection &target, WidgetDrop drop) {
  auto move = resolve_widget_move(source, target, drop);
  if (!move.item)
    return false;
  auto previous = move.item.parent();
  Xml moved;
  switch (drop) {
  case WidgetDrop::Before:
    moved = move.parent.insert_move_before(move.item, move.anchor);
    break;
  case WidgetDrop::After:
    moved = move.parent.insert_move_after(move.item, move.anchor);
    break;
  case WidgetDrop::Inside:
    moved = move.parent.append_move(move.item);
    break;
  }
  // A drop on a sibling or another container returns the item to that layout.
  if (moved) write_offset(moved, {});
  if (moved && previous != move.parent && source.id == previous.attribute("initialPage").value())
    previous.remove_attribute("initialPage");
  if (!moved || !commit(docs.at(source.doc)))
    return false;
  select(source.doc, source.id);
  return true;
}

WidgetOffset widget_offset(Xml widget) {
  return {widget.attribute("offsetX").as_int(), widget.attribute("offsetY").as_int()};
}

bool Project::position_widget(const Selection &source, WidgetOffset offset) {
  auto owner = docs.find(source.doc);
  auto item = node(source.doc, source.id);
  if (owner == docs.end() || !can_edit(owner->second) || !visual_widget(item) ||
      !visual_widget(item.parent())) return false;
  const auto before = widget_offset(item);
  if (offset.x == before.x && offset.y == before.y) return false;
  write_offset(item, offset);
  if (!commit(owner->second)) return false;
  select(source.doc, source.id);
  return true;
}

bool Project::resize_widget(const Selection &source, std::optional<int> width,
                            std::optional<int> height, bool fix_main_axis) {
  auto owner = docs.find(source.doc);
  const auto item = node(source.doc, source.id);
  const auto valid = [](std::optional<int> size) { return !size || (*size >= 1 && *size <= 3000); };
  if (owner == docs.end() || !visual_widget(item) || !visual_widget(item.parent()) ||
      (!width && !height) || !valid(width) || !valid(height) || !can_edit(owner->second))
    return false;

  auto tokens = words(widget_classes(item));
  tokens.erase(std::remove_if(tokens.begin(), tokens.end(), [&](const std::string &token) {
    if (token.find(':') != std::string::npos) return false;
    const auto group = token_group(token);
    return (width && group == "width") || (height && group == "height") ||
           (fix_main_axis && token == "flex-1");
  }), tokens.end());
  const auto dimension = [](char axis, int size) {
    return std::string(1, axis) + "-[" + std::to_string(size) + "px]";
  };
  if (width) tokens.push_back(dimension('w', *width));
  if (height) tokens.push_back(dimension('h', *height));
  const auto classes = join(tokens);
  if (classes == trim(widget_classes(item))) return false;
  attribute(item, native_widget(item) ? "class" : "tw", classes);
  if (!commit(owner->second)) return false;
  select(source.doc, source.id);
  return true;
}

bool Project::wrap_row() {
  auto &doc = active();
  const auto item = selected();
  if (!visual_widget(item) || !can_edit(doc))
    return false;
  auto panel = item.parent().insert_child_before("widget", item);
  attribute(panel, "id", unique(root(state.selection.doc), "flexPanel"));
  attribute(panel, "class", "Panel");
  attribute(panel, "tw", "flex flex-row gap-2 p-2");
  panel.append_move(item);
  const std::string id = panel.attribute("id").value();
  auto owner = panel.parent();
  if (widget_kind(owner) == "Tabs" || widget_kind(owner) == "Accordion") {
    const auto title = prop(item, "title");
    if (!title.empty()) attribute(set_named(panel, "property", "name", "title"), "value", title);
    if (state.selection.id == owner.attribute("initialPage").value()) attribute(owner, "initialPage", id);
  }
  if (!commit(doc)) return false;
  select(state.selection.doc, id);
  return true;
}

bool Project::toggle_axis() {
  if (!container(selected()))
    return false;
  const std::string classes = widget_classes(selected());
  return set_style_group("axis",
                         classes.find("flex-col") != std::string::npos ? "flex-row" : "flex-col");
}

bool Project::connect(std::string signal, std::string receiver, std::string slot) {
  auto &doc = active();
  if (!selected() || !can_edit(doc)) return false;
  signal = trim(std::move(signal));
  receiver = trim(std::move(receiver));
  slot = trim(std::move(slot));
  const auto call = parse_slot(slot);
  if (!valid_connection(root(state.selection.doc), state.selection.id, signal, receiver, call) ||
      (receiver == "$controller" && !controller_has_slot(state.selection.doc, call.name))) {
    state.notice = "无效的信号、接收者或槽函数";
    return false;
  }
  auto links = ensure(root(state.selection.doc), "connections");
  for (const auto link : links.children("connection")) {
    if (state.selection.id == link.attribute("sender").value() &&
        signal == link.attribute("signal").value() &&
        receiver == link.attribute("receiver").value() && slot == link.attribute("slot").value())
      return false;
  }
  auto link = links.append_child("connection");
  attribute(link, "sender", state.selection.id);
  attribute(link, "signal", signal);
  attribute(link, "receiver", receiver);
  attribute(link, "slot", slot);
  return commit(doc);
}

bool Project::controller_has_slot(std::string_view doc, const std::string &name) const {
  if ((doc == user_page && name == "handleManualSync") ||
      (doc == "AuthStore.dm.xml" && name == "logout")) return true;
  const auto source = controllers.find(doc);
  if (source == controllers.end() || source->second.empty()) return false;
  auto module = gUIkits::create_toad_controller_module(source->second);
  if (!module) return false;
  const auto result = module.module->resolve_export(name, gUIkits::ScriptCallbackKind::Event);
  return result && result.handle.has_value();
}

bool Project::delete_connection(std::size_t index) {
  auto &doc = active();
  if (!can_edit(doc))
    return false;
  auto links = root(state.selection.doc).child("connections");
  for (auto link : links.children("connection")) {
    if (index-- == 0) {
      links.remove_child(link);
      return commit(doc);
    }
  }
  return false;
}

void Project::jump_slot() {
  if (!selected())
    return;
  auto receiver = root(state.selection.doc).child("connections");
  bool exists = false;
  for (auto link : receiver.children("connection")) {
    if (state.selection.id == link.attribute("sender").value() &&
        std::string_view(link.attribute("receiver").value()) == "$controller")
      exists = true;
  }
  auto id = state.selection.id;
  id.front() = static_cast<char>(std::toupper(static_cast<unsigned char>(id.front())));
  const auto kind = std::string_view(selected().attribute("class").value());
  if (!exists && (kind == "Chart" || kind == "Button" || std::string_view(selected().name()) == "action")) {
    const auto name = "handle" + id;
    if (!controller_has_slot(state.selection.doc, name))
      edit_controller(controller() + "\nfunction " + name +
                      "(event) { return null; };\nexport(\"" + name + "\");\n");
    connect(kind == "Chart" ? "onSelect(point)" : "onClick", "$controller", name + "()");
  }
  state.code = WorkbenchState::Code::Controller;
  if (state.dock == WorkbenchState::Dock::Hidden)
    state.dock = WorkbenchState::Dock::Bottom;
}

bool Project::restore(bool undo) {
  auto &doc = active();
  auto &from = undo ? doc.undo : doc.redo;
  auto &to = undo ? doc.redo : doc.undo;
  if (from.empty())
    return false;
  remember(to, doc.source);
  auto text = std::move(from.back());
  from.pop_back();
  doc.update(std::move(text), [&](Xml root) {
    return validate_references(state.selection.doc, root);
  });
  ++revision;
  if (!selected())
    select(state.selection.doc);
  return true;
}

std::string Project::types() const {
  const auto tree = root(state.selection.doc);
  std::ostringstream out;
  if (std::string_view(tree.name()) == "project") {
    out << "// target/gen/app.router.d.toad\nexport interface RouteMap {\n";
    for_nodes(tree, [&](Xml n) {
      const auto kind = std::string_view(n.name());
      if (kind != "window" && kind != "page" && kind != "modal")
        return;
      out << "  " << n.attribute("id").value() << ": { params: ";
      if (auto in = n.attribute("in"))
        out << "{ " << in.value() << " }";
      else
        out << "void";
      out << "; result: " << n.attribute("out").as_string("void") << " };\n";
    });
    out << "}\n\nexport declare namespace AppRouter {\n"
        << "  function replace(target: keyof RouteMap): void;\n}\n";
  } else {
    out << "// target/gen/" << state.selection.doc.substr(0, state.selection.doc.size() - 4)
        << ".d.toad — uic 自动生成\n"
        << "import type { Native, NonVisual } from \"@toad/runtime\";\n\n"
        << "export declare interface " << class_name(tree) << "Refs {\n";
    const auto emit = [&](Xml n, const char *space) {
      out << "  readonly " << n.attribute("id").value() << ": " << space << "."
          << n.attribute("class").as_string("Action") << ";\n";
    };
    for (auto n : tree.child("nonvisual").children("object"))
      emit(n, "NonVisual");
    for (auto n : tree.child("actions").children("action"))
      emit(n, "Native");
    for_nodes(tree, [&](Xml n) {
      if (visual_widget(n) && n.attribute("id")) {
        if (native_widget(n))
          out << "  readonly " << n.attribute("id").value() << ": Native." << widget_kind(n) << ";\n";
        else
          emit(n, "Native");
      }
    });
    out << "}\n";
  }
  return out.str();
}

std::string Project::controller() const {
  const auto it = controllers.find(state.selection.doc);
  return it == controllers.end() ? "// Export a Toad handler to use it as a controller slot.\n"
                                 : it->second;
}

void Project::toggle_live() {
  state.live = !state.live;
  state.runtime_doc = state.selection.doc;
  state.notice = state.live ? "Opening preview" : "Visual editor";
}

bool Project::save_user(std::string name, std::string role) {
  if (state.selected_user >= users.size() || trim(name).empty() || trim(role).empty()) {
    state.notice = "请输入员工姓名和岗位角色";
    return false;
  }
  auto &user = users[state.selected_user];
  user.name = trim(std::move(name));
  user.role = trim(std::move(role));
  ++revision;
  state.notice = "员工角色已保存";
  return true;
}

} // namespace toadstudio
