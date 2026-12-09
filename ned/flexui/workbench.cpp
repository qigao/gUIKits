#include "workbench.h"

#include <flexUI/widgets/input_widget.h>
#include <flexUI/widgets/listview_widget.h>
#include <flexUI/widgets/tabs_widget.h>

#include <algorithm>
#include <cctype>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <system_error>
#include <utility>

namespace ned {
namespace fs = std::filesystem;
namespace {

std::string load_text(const fs::path& path) {
  std::ifstream stream(path, std::ios::binary);
  if (!stream) throw std::runtime_error("Cannot read " + path.u8string());
  return {std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};
}

flexUI::Element& element(flexUI::Box& box, const char* id) {
  auto* result = box.get_by_id(id);
  if (!result) throw std::runtime_error(std::string("Missing NED element ") + id);
  return *result;
}

template<class T> T& widget(flexUI::Element& host) {
  auto* result = host.widget_as<T>();
  if (!result) throw std::runtime_error("Wrong NED widget for " + host.id());
  return *result;
}

std::string lower(std::string text) {
  std::transform(text.begin(), text.end(), text.begin(), [](unsigned char byte) {
    return static_cast<char>(std::tolower(byte));
  });
  return text;
}

void show(flexUI::Element& status, const std::string& text) {
  if (status.text() != text) status.set_text(text);
}

} // namespace

class Workbench::FileList final : public flexUI::ListViewWidget {
public:
  void set_open(std::function<void(const std::string&)> open) { open_ = std::move(open); }
  void set_current(int index) { index_ = index; }
  void replace(std::vector<Item> incoming) {
    clear();
    set_items(std::move(incoming));
    index_ = 0;
    select_current();
  }

  bool handle_event(const flexUI::Event& event, flexUI::Element& host) override {
    using flexUI::KeyCode;
    if (event.type == flexUI::EventType::KeyDown && !items().empty()) {
      if ((event.key == KeyCode::Enter || event.key == KeyCode::KeypadEnter) && open_) {
        const std::string id = items()[static_cast<std::size_t>(index_)].id;
        open_(id);
        return true;
      }
      if (event.key == KeyCode::Up || event.key == KeyCode::Down) {
        index_ = std::clamp(index_ + (event.key == KeyCode::Up ? -1 : 1), 0,
                            static_cast<int>(items().size()) - 1);
        select_current();
        scroll_to_item(index_);
        host.mark_paint_dirty();
        return true;
      }
    }
    return flexUI::ListViewWidget::handle_event(event, host);
  }

private:
  void select_current() {
    for (std::size_t i = 0; i < items().size(); ++i)
      items()[i].selected = static_cast<int>(i) == index_;
    if (auto* host = host_element()) sync_host_semantics_for_layout(*host);
  }
  int index_ = 0;
  std::function<void(const std::string&)> open_;
};

flexUI::DesktopApplicationBuilder Workbench::builder(const fs::path& assets) {
  auto registry = flexUI::WidgetRegistry::builtins();
  const auto editor = register_editor_widget(registry);
  const auto list = registry.register_widget("ned-files", [](const auto&) {
    return std::make_unique<FileList>();
  });
  if (editor || list) throw std::runtime_error(editor ? editor.message : list.message);
  flexUI::DesktopApplicationBuilder builder;
  builder.widget_registry(std::move(registry))
      .xml_entry(load_text(assets / "workbench.xml"))
      .stylesheet(load_text(assets / "workbench.css"));
  return builder;
}

Workbench::Workbench(flexUI::Box& box, const fs::path& assets, fs::path initial_directory)
    : box_(box), directory_(fs::absolute(std::move(initial_directory)).lexically_normal()),
      editor_element_(element(box, "document")),
      editor_(widget<EditorWidget>(editor_element_)), path_element_(element(box, "path")),
      path_(widget<flexUI::InputWidget>(path_element_)), filter_element_(element(box, "filter")),
      filter_(widget<flexUI::InputWidget>(filter_element_)), search_element_(element(box, "find")),
      search_(widget<flexUI::InputWidget>(search_element_)), files_element_(element(box, "files")),
      files_(widget<FileList>(files_element_)), tabs_element_(element(box, "tabs")),
      tabs_(widget<flexUI::TabsWidget>(tabs_element_)), status_(element(box, "status")) {
  register_editor_font(box, assets / "SourceCodePro-Regular.ttf");
  editor_.set_tab_indents(true);
  editor_.set_shortcut([this](const flexUI::Event& event) { return shortcut(event); });
  editor_.set_error_handler([this](const std::string& error) { status(error); });
  editor_.set_document(nullptr);
  path_.set_text(directory_.u8string());
  path_.set_submit_callback([this](const std::string& path) { open(fs::u8path(path)); });
  filter_.set_change_callback([this](const std::string&) { refresh_files(); });
  search_.set_submit_callback([this](const std::string& query) { find_next(query); });
  files_.set_open([this](const std::string& id) { open(fs::u8path(id)); });
  files_.on_select([this](int index, const flexUI::ListViewWidget::Item& item) {
    files_.set_current(index);
    const auto path = fs::u8path(item.id);
    open(path);
  });
  tabs_.set_change_callback([this](int index, const std::string&) { activate(index); });
  element(box, "open").on_click([this] { open(fs::u8path(path_.text())); });
  element(box, "save").on_click([this] { save_active(); });
  element(box, "close").on_click([this] { close_active(); });
  element(box, "find-button").on_click([this] { find_next(search_.text()); });
  refresh_files();
  box.set_focus(&path_element_);
}

Workbench::~Workbench() {
  editor_.set_document(nullptr);
  editor_.set_shortcut({});
  editor_.set_error_handler({});
  editor_.set_tab_indents(false);
  path_.set_submit_callback({});
  filter_.set_change_callback({});
  search_.set_submit_callback({});
  files_.set_open({});
  files_.on_select({});
  tabs_.set_change_callback({});
  for (const char* id : {"open", "save", "close", "find-button"})
    element(box_, id).on_click({});
}

const Document* Workbench::active_document() const {
  return active_ < 0 ? nullptr : documents_[static_cast<std::size_t>(active_)].get();
}

bool Workbench::open(const fs::path& input) {
  if (input.empty()) return false;
  try {
    const fs::path path = fs::canonical(directory_ / input);
    if (fs::is_directory(path)) {
      directory_ = path;
      path_.set_text(path.u8string());
      refresh_files();
      status("Opened " + path.u8string());
      return true;
    }
    const auto existing = std::find_if(documents_.begin(), documents_.end(), [&](const auto& document) {
      return fs::u8path(document->state.path) == path;
    });
    if (existing != documents_.end()) {
      activate(static_cast<int>(existing - documents_.begin()));
      return true;
    }
    std::string error;
    auto document = Document::open_file(box_.clipboard_port(), {}, path, error);
    if (!document) {
      status(error);
      return false;
    }
    documents_.push_back(std::move(document));
    refresh_tabs();
    activate(static_cast<int>(documents_.size() - 1));
    return true;
  } catch (const std::exception& error) {
    status(error.what());
    return false;
  }
}

void Workbench::refresh_files() {
  struct Entry { fs::path path; bool directory; };
  std::vector<Entry> entries;
  std::error_code error;
  for (fs::directory_iterator iterator(directory_, fs::directory_options::skip_permission_denied, error), end;
       iterator != end && !error; iterator.increment(error)) {
    std::error_code type_error;
    const bool folder = iterator->is_directory(type_error);
    if (folder || iterator->is_regular_file(type_error)) entries.push_back({iterator->path(), folder});
  }
  std::sort(entries.begin(), entries.end(), [](const Entry& a, const Entry& b) {
    if (a.directory != b.directory) return a.directory > b.directory;
    return a.path.filename() < b.path.filename();
  });
  const auto needle = lower(filter_.text());
  std::vector<flexUI::ListViewWidget::Item> items;
  if (directory_.has_relative_path())
    items.push_back({directory_.parent_path().u8string(), "..", "Parent folder"});
  for (const auto& entry : entries) {
    std::string name = entry.path.filename().u8string();
    if (lower(name).find(needle) != std::string::npos) {
      if (entry.directory) name += '/';
      items.push_back({entry.path.u8string(), std::move(name), {}});
    }
  }
  files_.replace(std::move(items));
  files_element_.mark_paint_dirty();
}

void Workbench::refresh_tabs() {
  tabs_.clear_tabs();
  for (const auto& document : documents_) {
    const auto path = fs::u8path(document->state.path);
    tabs_.add_tab(path.filename().u8string(), path.u8string());
  }
  tabs_element_.mark_paint_dirty();
}

void Workbench::activate(int index) {
  if (index < 0 || index >= static_cast<int>(documents_.size())) return;
  active_ = index;
  notice_.clear();
  tabs_.set_active_index(index);
  editor_.set_document(documents_[static_cast<std::size_t>(active_)]);
  box_.set_focus(&editor_element_);
  update_status();
}

bool Workbench::save_active() {
  if (active_ < 0) return true;
  auto& document = *documents_[static_cast<std::size_t>(active_)];
  document.save.save();
  if (document.state.dirty) {
    status("Save failed · " + fs::u8path(document.state.path).filename().u8string());
    return false;
  }
  notice_.clear();
  update_status();
  return true;
}

bool Workbench::save_all() {
  bool saved = true;
  for (const auto& document : documents_) {
    document->save.save();
    saved = saved && !document->state.dirty;
  }
  return saved;
}

void Workbench::close_active() {
  if (active_ < 0 || !save_active()) return;
  documents_.erase(documents_.begin() + active_);
  refresh_tabs();
  if (!documents_.empty()) {
    activate(std::min(active_, static_cast<int>(documents_.size()) - 1));
    return;
  }
  active_ = -1;
  editor_.set_document(nullptr);
  status("Open a file to start editing");
  box_.set_focus(&path_element_);
}

void Workbench::tick() {
  for (const auto& document : documents_)
    document->save.poll();
  if (box_.focused_element() == &editor_element_) update_status();
}

void Workbench::update_status() {
  const auto* document = active_document();
  if (!notice_.empty()) {
    show(status_, notice_);
    return;
  }
  if (!document) return;
  show(status_, fs::u8path(document->state.path).filename().u8string() +
                   (document->read_only ? " · Read-only preview" : "") +
                   (document->state.dirty ? " · Unsaved" : "") + "   Ln " +
                   std::to_string(document->view.row + 1) + ", Col " +
                   std::to_string(document->view.column + 1));
}

void Workbench::status(const std::string& message) {
  notice_ = message;
  update_status();
}

void Workbench::find_next(const std::string& query) {
  if (active_ < 0 || query.empty()) {
    box_.set_focus(&search_element_);
    return;
  }
  auto& document = *documents_[static_cast<std::size_t>(active_)];
  const auto text = document.state.join();
  const auto start = document.state.offsetFromRowCol(document.view.row, document.view.column);
  std::size_t found = text.find(query, start);
  if (found == std::string::npos) found = text.find(query);
  if (found == std::string::npos) {
    status("No matches for " + query);
    return;
  }
  int sr, sc, er, ec;
  document.state.rowColFromOffset(found, sr, sc);
  document.state.rowColFromOffset(found + query.size(), er, ec);
  document.commands.setSelection(sr, sc, er, ec, EditorCommands::CursorReveal::center);
  notice_.clear();
  editor_element_.mark_paint_dirty();
  box_.set_focus(&editor_element_);
  update_status();
}

bool Workbench::shortcut(const flexUI::Event& event) {
  using flexUI::KeyCode;
  const auto* document = active_document();
  if (event.key == KeyCode::Escape && document && document->view.selections.size() == 1 &&
      document->view.selections.front().empty()) {
    box_.set_focus(&path_element_);
    return true;
  }
#ifdef __APPLE__
  constexpr auto modifier = flexUI::KeyMod::Super;
#else
  constexpr auto modifier = flexUI::KeyMod::Control;
#endif
  if (!(event.mods & static_cast<int>(modifier))) return false;
  switch (event.key) {
  case KeyCode::S: save_active(); return true;
  case KeyCode::W: close_active(); return true;
  case KeyCode::F: box_.set_focus(&search_element_); return true;
  case KeyCode::P: box_.set_focus(&filter_element_); return true;
  case KeyCode::O: box_.set_focus(&path_element_); return true;
  default: return false;
  }
}

} // namespace ned

