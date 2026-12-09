#pragma once

#include <nlohmann/json.hpp>
#include <pugixml.hpp>

#include <chrono>
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace toadstudio {

using Xml = pugi::xml_node;
using Json = nlohmann::ordered_json;
using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;

inline constexpr auto user_page = "UserListPage.ui.xml";
inline constexpr auto shell = "MainShell.ui.xml";
inline constexpr auto modal = "UserEditDialog.ui.xml";

struct Document {
  using Validate = std::function<std::string(Xml)>;
  std::string source, last_valid_source, error;
  pugi::xml_document parsed;
  std::vector<std::string> undo, redo;
  bool update(std::string text, const Validate &validate = {});
  bool commit(std::string &diagnostic, const Validate &validate);
};

struct User {
  std::string id, name, dept, role;
  bool online;
};

struct Selection {
  std::string doc = user_page;
  std::string id = "btnSync";
};

enum class WidgetDrop { Before, After, Inside };

struct SlotCall {
  std::string name, argument;
};

SlotCall parse_slot(std::string_view value);

struct FontSettings {
  static constexpr int default_ui = 14, min_ui = 12, max_ui = 18;
  static constexpr int default_editor = 16, min_editor = 12, max_editor = 24;
  static constexpr int default_gap = 9, min_gap = 4, max_gap = 16;
  int ui = default_ui;
  int editor = default_editor;
  int gap = default_gap;

  int editor_line_height() const { return editor + gap; }
  bool operator==(const FontSettings &other) const {
    return ui == other.ui && editor == other.editor && gap == other.gap;
  }
};

struct WorkbenchState {
  Selection selection;
  FontSettings fonts;
  enum class Dock { Hidden, Bottom, Right, Full } dock = Dock::Bottom;
  enum class Code { Xml, Types, Controller } code = Code::Xml;
  enum class Tab { Style, Properties, Signals } tab = Tab::Style;
  std::string variant;
  bool tree = true, inspector = true, palette = false, pinned = false, zen = false;
  bool compact_palette = false, quick = false, embedded = true, tray = true, live = false;
  bool font_settings_open = false;
  int zoom = 100;
  float stage_width = 820;
  std::string runtime_doc = user_page;
  std::size_t selected_user = 0;
  std::string notice = "就绪：按 P 打开组件库，按 / 速插控件，按 F9 实时运行";
};

class Project {
public:
  explicit Project(Json fixture);
  std::map<std::string, Document, std::less<>> docs;
  Json palette, colors;
  std::vector<User> users;
  std::map<std::string, std::string, std::less<>> controllers;
  WorkbenchState state;
  std::uint64_t revision = 0;

  Document &active();
  const Document &active() const;
  Xml selected() const;
  Xml node(std::string_view doc, std::string_view id) const;
  Xml root(std::string_view doc) const;
  void select(std::string doc, std::string id = {});
  bool edit_source(std::string text);
  void edit_controller(std::string text);
  Json snapshot() const;
  bool rename(const std::string &id);
  bool property(std::string key, std::string value);
  bool binding(std::string key, std::string value);
  bool set_classes(std::string tokens);
  bool set_style_group(std::string_view group, std::string token);
  bool insert(const Json &item, Selection target);
  bool remove();
  bool duplicate();
  bool move(int direction);
  bool can_move_widget(const Selection &source, const Selection &target, WidgetDrop drop) const;
  bool move_widget(const Selection &source, const Selection &target, WidgetDrop drop);
  bool wrap_row();
  bool toggle_axis();
  bool connect(std::string signal, std::string receiver, std::string slot);
  bool delete_connection(std::size_t index);
  void jump_slot();
  bool restore(bool undo);
  std::string types() const;
  std::string controller() const;
  void toggle_live();
  bool save_user(std::string name, std::string role);

private:
  struct WidgetMove {
    Xml item, parent, anchor;
  };
  WidgetMove resolve_widget_move(const Selection &source, const Selection &target,
                                 WidgetDrop drop) const;
  bool commit(Document &doc);
  bool controller_has_slot(std::string_view doc, const std::string &name) const;
  bool referenced_outside_document(std::string_view id) const;
  std::string validate_references(std::string_view replacement, Xml candidate) const;
  std::string unique(Xml root, std::string_view stem) const;
  bool can_edit(Document &doc);
};

bool container(Xml node);
bool visual_widget(Xml node);
bool native_widget(Xml node);
std::string_view widget_kind(Xml node);
const char *widget_classes(Xml node);
Xml first_widget(Xml owner);
std::string prop(Xml node, std::string_view key);
std::string binding_value(Xml node, std::string_view key);
std::string node_label(Xml node);
std::vector<Xml> widgets(Xml owner);
std::string trim(std::string text);
std::string fold(std::string text);
bool contains(std::string text, const std::string &query);
std::string token_group(std::string_view token);

} // namespace toadstudio
