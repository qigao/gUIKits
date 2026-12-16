#pragma once

#include <nlohmann/json.hpp>
#include <pugixml.hpp>

#include <chrono>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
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
inline constexpr int max_grid_columns = 24;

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

struct WidgetOffset {
  int x = 0, y = 0;
};
WidgetOffset widget_offset(Xml widget);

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

enum class Catalog { Native, Daisy, Shadcn };
const char *catalog_name(Catalog kit);
Catalog widget_catalog(Xml node);
bool container_kind(std::string_view kind);
const std::vector<std::string> &theme_options(Catalog kit);
const std::vector<std::string> &variant_options(Catalog kit, std::string_view kind);
std::string document_theme(Xml root, Catalog kit);
Json make_catalog(const Json &palette, Catalog kit);

struct WorkbenchState {
  Catalog catalog = Catalog::Native;
  Selection selection;
  FontSettings fonts;
  enum class Dock { Hidden, Bottom, Right, Full } dock = Dock::Hidden;
  enum class Code { Xml, Types, Controller } code = Code::Xml;
  enum class Tab { Style, Properties, Signals } tab = Tab::Properties;
  std::string variant;
  bool inspector = true, palette = true, zen = false;
  bool grid = true, quick = false, embedded = true, tray = false, live = false;
  bool font_settings_open = false;
  int zoom = 100;
  float stage_width = 820;
  std::string runtime_doc = user_page;
  std::size_t selected_user = 0;
  std::string notice = "Drag a widget onto the canvas or press / to insert";
};

class Project {
public:
  explicit Project(Json fixture);
  std::map<std::string, Document, std::less<>> docs;
  Json palette, colors;
  const Json &catalog() const;
  Xml active_page(Xml owner, bool design) const;
  bool set_initial_page(const std::string &id);
  bool set_theme(Catalog kit, const std::string &name);
  bool set_appearance(std::string_view option, const std::string &value);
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
  bool position_widget(const Selection &source, WidgetOffset offset);
  bool resize_widget(const Selection &source, std::optional<int> width,
                     std::optional<int> height, bool fix_main_axis);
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
  // Editing another control should not reset the visible pages in the designer.
  std::map<std::pair<std::string, std::string>, std::string> design_pages_;
  Json native_catalog_, daisy_catalog_, shadcn_catalog_;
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
