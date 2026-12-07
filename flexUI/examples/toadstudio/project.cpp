#include "project.h"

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
    for (const auto *name : {"sender", "receiver", "action", "anchor"}) {
      auto attr = node.attribute(name);
      const auto it = ids.find(attr.value());
      if (attr && it != ids.end())
        attr.set_value(it->second.c_str());
    }
    if (auto expr = node.attribute("expr")) {
      std::string rewritten;
      const std::string text = expr.value();
      for (std::size_t i = 0; i < text.size();) {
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

} // namespace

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

std::vector<Xml> widgets(Xml owner) {
  std::vector<Xml> result;
  for (auto node : owner.children("widget"))
    result.push_back(node);
  return result;
}

bool container(Xml node) {
  const std::string_view kind = node.attribute("class").value();
  return kind == "Panel" || kind == "Card" || kind == "SplitView" || kind == "Viewport" ||
         kind == "Window";
}

std::string prop(Xml node, std::string_view key) {
  const auto name = std::string(key);
  const auto child = node.find_child_by_attribute("property", "name", name.c_str());
  return child ? child.attribute("value").value() : node.attribute(name.c_str()).value();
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
                   token == "text-xl"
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

bool Document::update(std::string text) {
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
  std::set<std::string> ids;
  if (type != "project") {
    for_nodes(root, [&](Xml node) {
      const auto tag = std::string_view(node.name());
      if (tag != "widget" && tag != "object" && tag != "action")
        return;
      const std::string id = node.attribute("id").value();
      if (!identifier(id))
        error = "Invalid component ID: " + id;
      else if (!ids.insert(id).second)
        error = "Duplicate component ID: " + id;
    });
  }
  if (!error.empty())
    return false;
  parsed = std::move(candidate);
  return true;
}

void Document::commit() {
  remember(undo, source);
  redo.clear();
  std::ostringstream out;
  parsed.save(out, "  ", pugi::format_default, pugi::encoding_utf8);
  source = out.str();
}

Project::Project(Json data)
    : palette(std::move(data.at("palette"))), colors(std::move(data.at("colors"))) {
  for (auto &[name, text] : data.at("documents").items()) {
    if (!docs[name].update(text.get<std::string>()))
      throw std::runtime_error("Invalid initial project document " + name + ": " +
                               docs[name].error);
  }
  for (const auto &user : data.at("users"))
    users.push_back({user.at("id").get<std::string>(), user.at("name").get<std::string>(),
                     user.at("dept").get<std::string>(), user.at("role").get<std::string>(),
                     user.at("online").get<bool>()});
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
    id = root(doc).child("widget").attribute("id").value();
  state.selection = {std::move(doc), std::move(id)};
}

bool Project::edit_source(std::string text) {
  auto &doc = active();
  if (text == doc.source)
    return doc.error.empty();
  if (doc.error.empty())
    remember(doc.undo, doc.source);
  doc.redo.clear();
  const bool valid = doc.update(std::move(text));
  if (valid && !selected())
    state.selection.id = root(state.selection.doc).child("widget").attribute("id").value();
  return valid;
}

bool Project::can_edit(Document &doc) {
  if (doc.error.empty())
    return true;
  state.notice = "XML 有语法错误，请先修复源码。画布保留最近有效版本。";
  return false;
}

bool Project::commit(Document &doc) {
  doc.commit();
  state.notice = "XML 已同步到设计视图";
  return true;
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
  attribute(item, "id", id);
  update_refs(root(state.selection.doc), {{old, id}});
  state.selection.id = id;
  return commit(doc);
}

bool Project::property(std::string key, std::string value) {
  key = trim(std::move(key));
  auto &doc = active();
  const auto item = selected();
  if (!item || !identifier(key) || !can_edit(doc))
    return false;
  if (std::string_view(item.name()) == "action")
    attribute(item, key.c_str(), value);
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
  if (!item || std::string_view(item.name()) != "widget" || !can_edit(doc))
    return false;
  attribute(item, "tw", trim(std::move(tokens)));
  return commit(doc);
}

bool Project::set_style_group(std::string_view group, std::string token) {
  const auto item = selected();
  if (!item)
    return false;
  auto tokens = words(item.attribute("tw").value());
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
      destination = tree.child("widget");
    if (destination && !container(destination))
      destination = destination.parent();
    if (!destination || std::string_view(destination.name()) != "widget")
      destination = tree;
    child = destination.append_child("widget");
    attribute(child, "tw", item.value("tw", ""));
  }
  attribute(child, "id", id);
  if (kind != "Action")
    attribute(child, "class", klass);
  if (item.contains("props")) {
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
  select(target.doc, id);
  return commit(owner->second);
}

bool Project::remove() {
  auto &doc = active();
  auto item = selected();
  if (!item || item == root(state.selection.doc) || !can_edit(doc))
    return false;
  auto parent = item.parent();
  std::set<std::string> removed;
  for_nodes(item, [&](Xml child) {
    if (auto id = child.attribute("id"))
      removed.insert(id.value());
  });
  parent.remove_child(item);
  auto links = root(state.selection.doc).child("connections");
  for (auto link = links.child("connection"); link;) {
    const auto next = link.next_sibling("connection");
    if (removed.count(link.attribute("sender").value()) ||
        removed.count(link.attribute("receiver").value()))
      links.remove_child(link);
    link = next;
  }
  select(state.selection.doc, parent.attribute("id").value());
  return commit(doc);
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
  state.selection.id = clone.attribute("id").value();
  return commit(doc);
}

bool Project::move(int direction) {
  auto &doc = active();
  auto item = selected();
  if (!item || !can_edit(doc))
    return false;
  const auto sibling =
      direction < 0 ? item.previous_sibling(item.name()) : item.next_sibling(item.name());
  if (!sibling)
    return false;
  if (direction < 0)
    item.parent().insert_move_before(item, sibling);
  else
    item.parent().insert_move_after(item, sibling);
  return commit(doc);
}

bool Project::wrap_row() {
  auto &doc = active();
  const auto item = selected();
  if (std::string_view(item.name()) != "widget" || !can_edit(doc))
    return false;
  auto panel = item.parent().insert_child_before("widget", item);
  attribute(panel, "id", unique(root(state.selection.doc), "flexPanel"));
  attribute(panel, "class", "Panel");
  attribute(panel, "tw", "flex flex-row gap-2 p-2");
  panel.append_move(item);
  state.selection.id = panel.attribute("id").value();
  return commit(doc);
}

bool Project::toggle_axis() {
  if (!container(selected()))
    return false;
  const std::string classes = selected().attribute("tw").value();
  return set_style_group("axis",
                         classes.find("flex-col") != std::string::npos ? "flex-row" : "flex-col");
}

bool Project::connect(std::string signal, std::string receiver, std::string slot) {
  auto &doc = active();
  if (!selected() || trim(signal).empty() || trim(receiver).empty() || trim(slot).empty() ||
      !can_edit(doc))
    return false;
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
  if (!exists)
    connect("onClick", "$controller", "handle" + id + "()");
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
  doc.update(std::move(text));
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
      if (std::string_view(n.name()) == "widget")
        emit(n, "Native");
    });
    out << "}\n";
  }
  return out.str();
}

std::string Project::controller() const {
  const auto tree = root(state.selection.doc);
  const auto klass = class_name(tree);
  if (klass.empty())
    return "// app.project.xml configures routes and modules\n";
  std::ostringstream out;
  out << "// views/" << klass << ".toad — controller scaffold\n"
      << "import { Controller, signal } from \"@toad/core\";\n"
      << "import type { " << klass << "Refs } from \"../target/gen/"
      << state.selection.doc.substr(0, state.selection.doc.size() - 4) << ".d.toad\";\n\n"
      << "export class " << klass << "Controller extends Controller<" << klass << "Refs> {\n"
      << "  readonly syncCount = signal<number>(1);\n\n"
      << "  override onMount(): void {\n    console.log(\"" << klass << " mounted\");\n  }\n";
  std::set<std::string> slots;
  for (auto link : tree.child("connections").children("connection")) {
    if (std::string_view(link.attribute("receiver").value()) != "$controller")
      continue;
    auto slot = std::string(link.attribute("slot").value());
    slot = slot.substr(0, slot.find('('));
    if (identifier(slot))
      slots.insert(slot);
  }
  for (const auto &slot : slots) {
    out << "\n  async " << slot << "(): Promise<void> {\n";
    if (slot == "handleManualSync" && by_id(tree, "userApi")) {
      if (by_id(tree, "actRefresh"))
        out << "    this.ui.actRefresh.enabled = false;\n";
      out << "    try {\n      await this.ui.userApi.reload();\n"
          << "      this.syncCount.set(this.syncCount() + 1);\n    } finally {\n";
      if (by_id(tree, "actRefresh"))
        out << "      this.ui.actRefresh.enabled = true;\n";
      out << "    }\n";
    } else
      out << "    console.log(\"Triggered slot: " << slot << "\");\n";
    out << "  }\n";
  }
  out << "}\n";
  return out.str();
}

void Project::toggle_live() {
  state.live = !state.live;
  state.modal_open = false;
  state.department_menu = false;
  state.runtime_doc = state.selection.doc;
  state.notice = state.live ? "实时运行 · 本地示例数据" : "设计态 · WYSIWYG 与 XML 双向同步";
}

void Project::sync() {
  if (!state.live)
    return;
  state.syncing_until = Clock::now() + 650ms;
  state.notice = "正在同步员工数据…";
}

bool Project::tick(Clock::time_point now) {
  if (state.syncing_until == Clock::time_point{} || now < state.syncing_until)
    return false;
  state.syncing_until = {};
  state.notice = "同步完成 · 已刷新员工数据";
  return true;
}

bool Project::save_user(std::string name, std::string role) {
  if (state.selected_user >= users.size() || trim(name).empty() || trim(role).empty()) {
    state.notice = "请输入员工姓名和岗位角色";
    return false;
  }
  auto &user = users[state.selected_user];
  user.name = trim(std::move(name));
  user.role = trim(std::move(role));
  state.modal_open = false;
  state.notice = "员工角色已保存";
  return true;
}

} // namespace toadstudio
