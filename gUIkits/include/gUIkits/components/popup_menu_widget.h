#pragma once

#include <gUIkits/export.h>

#include <gUIkits/components/desktop_commands.h>
#include <gUIkits/components/listview_widget.h>

namespace gUIkits {

struct GUIKITS_API PopupMenu {
  using Action = std::function<void()>;
  using Builder = std::function<PopupMenu()>;
  std::vector<ListViewWidget::Item> rows;
  std::vector<Action> actions;
  std::vector<Builder> branches;

  void add(std::string title, std::string hint, Action action);
  void add(std::string title, Action action) { add(std::move(title), {}, std::move(action)); }
  void command(std::string title, std::string hint, std::string id);
  void submenu(std::string title, Builder build);
};

// Link one sibling host per popup depth. Each host owns its scroll position,
// current selection and lazy builders. The root owns dismissal and commands.
class GUIKITS_API PopupMenuWidget final : public ListViewWidget {
public:
  PopupMenuWidget();
  const char* type_name() const override { return "PopupMenuWidget"; }
  void set_submenu(PopupMenuWidget& child);
  void open(PopupMenu menu, Element& viewport, float x, float y, DesktopCommands* commands = nullptr);
  void close();
  void select(int index);
  bool has_submenu(int index) const;
  int open_index() const { return open_index_; }
  bool handle_event(const Event&, Element&) override;

  float preferred_width = 312, max_height = 378, row_height = 27;
  std::function<void()> dismissed, cancelled, branch_closed;
  std::function<void(const Item&, float, float)> context_menu;
  std::function<void(const std::vector<Item>&)> presenting;

private:
  void sync_host_semantics() override;
  void show(PopupMenu, float x, float y, bool focus);
  bool enabled(int index) const;
  void activate(int index);
  void expand(int index, bool focus);
  void collapse();
  PopupMenuWidget& root();
  PopupMenuWidget* parent_ = nullptr;
  PopupMenuWidget* child_ = nullptr;
  Element* viewport_ = nullptr;
  Element* origin_ = nullptr;
  DesktopCommands* commands_ = nullptr;
  std::vector<PopupMenu::Action> actions_;
  std::vector<PopupMenu::Builder> branches_;
  int index_ = -1, open_index_ = -1;
  float x_ = 0, y_ = 0, width_ = 0;
};

} // namespace gUIkits
