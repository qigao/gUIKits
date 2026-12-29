#include "openui_react.h"

#include <algorithm>
#include <stdexcept>

namespace openui::detail {
namespace {
using Value = gUIkits::JsonValue;

void check(bool ok, const char* what) {
  if (!ok) throw std::invalid_argument(what);
}

bool present(const Expr& e, size_t index) {
  return index < e.args.size() && (e.args[index].kind != Kind::Literal || e.args[index].name != "null");
}

Value label(std::string text) {
  return Value::Object{{"type","label"}, {"text",std::move(text)}};
}

Value image(const std::string& src, const std::string& alt) {
  return Value::Object{{"type","image"}, {"key",src}, {"text",alt}};
}

void add(Value& items, const std::string& encoded) {
  if (!encoded.empty()) items.push_back(Value::parse(encoded));
}

std::string encode(const Value& node) {
  auto json = node.dump();
  check(json.size() <= 64 * 1024, "Collection too large");
  return json;
}

std::string join(const std::string& title, const std::string& subtitle) {
  return title + (subtitle.empty() ? "" : "\n" + subtitle);
}

Value pair_row(const Value& row) {
  check(row.contains("left") && row.at("left").is_string() && row.contains("right") &&
        row.at("right").is_string(), "Expected a pair of labels");
  return Value::array({row.at("left"), row.at("right")});
}

void pages(Value& node, Value& items) {
  check(items.size() <= 8, "Too many carousel pages");
  auto tabs = Value::array();
  for (auto& item : items.as_array()) {
    auto n = std::to_string(tabs.size() + 1);
    tabs.push_back(Value::Object{{"key","page" + n}, {"title",n + " / " + std::to_string(items.size())},
                                 {"content",std::move(item)}});
  }
  node["type"] = "tabs";
  node["children"] = std::move(tabs);
}
} // namespace

std::string ComponentContext::react_collection(const Expr& e, size_t depth, const std::string& id,
                                               const Value& p, Value node) {
  const auto& name = e.name;
  auto& info = control_info.at(id);
  auto attr = [&](const char* key) { return p.value(key, ""); };
  auto list = Value::array();
  auto finish = [&](const char* type) {
    node["type"] = type;
    node["children"] = std::move(list);
    return encode(node);
  };
  auto nested = [&](size_t index) {
    if (present(e, index)) add(list, component(e.args[index], depth + 1, {}));
  };
  if (name == "EntityList") {
    node["type"] = "table";
    node["columns"] = p.contains("header") ? pair_row(p.at("header")) : Value::array({"Item","Value"});
    for (const auto& row : p.at("rows").as_array()) list.push_back(pair_row(row));
    if (p.contains("footer")) list.push_back(pair_row(p.at("footer")));
    node["rows"] = std::move(list);
    return encode(node);
  }
  if (name == "Text" || name == "BoldText" || name == "MetricIndicatorWithStrikethrough" || name == "Slice") {
    const bool strong = name == "BoldText" || name == "MetricIndicatorWithStrikethrough";
    const auto sz = attr("size");
    info.style = (sz == "lg" || sz == "md") ? (strong ? "large-heavy" : "large") :
                                             (strong ? "small-heavy" : "small");
    node["type"] = "label";
    if (name == "Slice") node["text"] = attr("category") + "  " + p.at("value").dump();
    else {
      auto text = attr("value");
      if (p.contains("previousValue")) text += "  (was " + attr("previousValue") + ")";
      node["text"] = join(text, attr("subtext"));
    }
    return encode(node);
  }
  if (name == "IconText" || name == "ImageText" || name == "ImageTextLarge") {
    auto text = join(attr("title"), attr("subtitle"));
    if (name == "IconText") {
      node["type"] = "label";
      if (p.value("bold",false)) info.style = "small-heavy";
      node["text"] = text;
      return encode(node);
    }
    list.push_back(image(attr("src"),attr("alt")));
    list.push_back(label(text));
    return finish(name == "ImageTextLarge" || attr("layout") == "vertical" ? "column" : "row");
  }
  if (name == "Carousel") {
    const auto& entries = resolve(e.args[0], depth + 1);
    check(entries.kind == Kind::Array && entries.args.size() <= 8, "Expected carousel pages");
    for (const auto& entry : entries.args)
      list.push_back(Value::Object{{"type","card"}, {"children", Value::parse(children(entry, depth + 1))}});
    if (list.empty()) return {};
    pages(node, list);
    return encode(node);
  }
  if (name == "Modal") {
    if (!p.value("open",false)) return {};
    // Agent-authored dialogs stay inside the transcript. Opening one never
    // takes focus away from host UI, shows a system window or captures input.
    node["title"] = attr("title");
    list = Value::parse(children(e.args[2], depth + 1));
    if (raw && e.args[1].kind == Kind::Ref && e.args[1].name.front() == '$') {
      auto& close = generated_actions.emplace_back(Expr{Kind::Call,"Button", {
          {Kind::Literal,R"("Close")"}, {Kind::Call,"@Set",{e.args[1], {Kind::Literal,"false"}}},
          {Kind::Literal,R"("secondary")"}
      }});
      add(list, component(close, depth + 1, id + "-close"));
    }
    return finish("card");
  }
  if (name == "ListBlock" || name.find("CardBlock") != name.npos) {
    const bool cards = name != "ListBlock";
    const auto item = name.substr(0, name.size() - 5) + "Item";
    const auto* action = cards && present(e,3) ? &e.args[3] : nullptr;
    Scope<Collection> scope(collection, {id, item, action, 0, attr("variant") == "number"});
    list = Value::parse(children(e.args[0], depth + 1));
    if (!cards || list.empty()) return finish("column");
    if (attr("layout") == "carousel") {
      pages(node, list);
      return encode(node);
    }
    info.wrap = p.value("responsive", true);
    node["columns"] = list.size() < 2 ? 1 : 2;
    return finish("grid");
  }
  check(name == collection.item, "Item needs a matching collection");
  const auto index = collection.index++;
  const auto prefix = collection.id + "-item" + std::to_string(index + 1);
  const auto* action = collection.action;
  const auto item_key = attr("id");
  auto& context = info.item_context;
  context["itemIndex"] = static_cast<int>(index);
  if (!item_key.empty()) context["itemId"] = item_key;
  if (p.contains("title")) context["itemTitle"] = attr("title");
  if (p.contains("bgImageSrc")) {
    list.push_back(image(attr("bgImageSrc"), attr("bgImageAlt")));
    context["itemBgImageSrc"] = attr("bgImageSrc");
  }
  const bool plain = name == "ListItem";
  if (plain) {
    if (p.contains("image")) {
      const auto& icon = p.at("image");
      list.push_back(image(icon.value("src",""), icon.value("alt","")));
    }
    const auto number = collection.numbered ? std::to_string(index + 1) + ". " : "";
    list.push_back(label(number + join(attr("title"), attr("subtitle"))));
    if (present(e,4)) action = &e.args[4];
  } else if (name == "SnippetCardItem" || name == "OverviewCardItem") {
    nested(1);
    nested(2);
    if (!list.empty() && list[0].contains("text")) context["itemTitle"] = list[0].at("text");
    if (list.size() > 1 && list[1].contains("text"))
      context[name == "OverviewCardItem" ? "itemMetricValue" : "itemValue"] = list[1].at("text");
  } else if (name == "ContextCardItem") {
    node["title"] = attr("title");
    if (p.contains("body")) {
      list.push_back(label(attr("body")));
      context["itemBody"] = attr("body");
    }
    if (p.contains("bgColor")) info.style = "sunk";
  } else if (name == "VisualCardItem") {
    nested(3);
    nested(0);
    if (!list.empty() && list.as_array().back().contains("text"))
      context["itemBody"] = list.as_array().back().at("text");
  } else if (name == "CompositeCardItem") {
    nested(1);
    if (present(e,2)) {
      auto body = Value::parse(children(e.args[2], depth + 1));
      context["itemBodyCount"] = static_cast<int>(body.size());
      for (auto& child : body.as_array()) list.push_back(std::move(child));
    }
    if (present(e,3)) {
      const auto& footer = resolve(e.args[3],depth+1);
      check(footer.kind == Kind::Object, "Expected price or button in footer");
      for (size_t i = 0; i < footer.args.size(); ++i) {
        check(footer.keys[i] == "price" || footer.keys[i] == "button", "Invalid card footer");
        add(list, component(footer.args[i], depth + 1, {}));
      }
    }
  } else throw std::invalid_argument("Unknown collection item");
  if (action) {
    auto caption = p.value("actionLabel", "Open");
    auto& button = generated_actions.emplace_back(Expr{Kind::Call,"Button", {
        {Kind::Literal,Value(caption).dump()}, *action
    }});
    add(list, component(button, depth + 1, prefix));
    if (!plain) control_info.at(prefix).item_context = context;
  }
  return finish(plain ? "column" : "card");
}
} // namespace openui::detail
