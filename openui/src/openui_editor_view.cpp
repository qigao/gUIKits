#include "openui_group_view.h"
#include <gUIkits/components/datepicker_widget.h>
#include <gUIkits/components/input_widget.h>
#include <gUIkits/components/label_widget.h>
#include <gUIkits/components/select_widget.h>
#include <gUIkits/core/box.h>

#include <charconv>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <numeric>

namespace openui::detail {
namespace {
using namespace gUIkits;
using Type = OpenUIGroup::Kind;
using Value = JsonValue;

Date today() {
  const auto now = std::time(nullptr);
  std::tm parts{};
#ifdef _WIN32
  localtime_s(&parts, &now);
#else
  localtime_r(&now, &parts);
#endif
  return {parts.tm_year + 1900, parts.tm_mon + 1, parts.tm_mday};
}

std::string iso(const Date& date) {
  char buffer[32];
  std::snprintf(buffer, sizeof(buffer), "%04d-%02d-%02d", date.year, date.month, date.day);
  return buffer;
}

// The calendar can have a view date without the form having a selection.
class CalendarInput final : public DatePickerWidget {
public:
  CalendarInput() { on_change([this](const Date&) { empty_ = false; }); }
  void show(const std::string& text, const std::string& label) {
    label_ = label;
    if (text != selected() || !initialized_) {
      initialized_ = true;
      empty_ = text.empty();
      set_date(empty_ ? today() : Date{std::stoi(text.substr(0,4)), std::stoi(text.substr(5,2)),
                                       std::stoi(text.substr(8,2))});
    }
    describe();
  }
  std::string selected() const { return empty_ ? "" : iso(date()); }
  void project_disabled(bool disabled) override {
    disabled_ = disabled;
    if (disabled && is_open()) set_open(false);
    set_host_state("disabled", disabled);
    set_host_boolean_attribute("aria-disabled", disabled);
  }
  void emit_render_commands(const Element& host, RenderCommandList& commands) override {
    const auto& style = host.computed_style();
    const auto text = empty_ ? "Choose date" : selected();
    commands.draw_text(text, 10, (host.height() - 13) / 2, style.font_family, 13, false, style.text_color);
    if (host.width() >= 120) {
      const auto ink = Paint::solid(style.text_color);
      const float x = host.width() - 20, y = host.height() / 2;
      commands.draw_line(x - 4, y - 2, x, y + 2, ink, 1.5f);
      commands.draw_line(x, y + 2, x + 4, y - 2, ink, 1.5f);
    }
    describe();
  }
  bool handle_event(const Event& event, Element& host) override {
    if (disabled_) return false;
    if (event.type == EventType::FocusOut && is_open()) set_open(false);
    if (event.type != EventType::KeyDown) return DatePickerWidget::handle_event(event, host);
    switch (event.key) {
      case KeyCode::Backspace:
      case KeyCode::Delete: empty_ = true; set_open(false); break;
      case KeyCode::Escape: if (!is_open()) return false; set_open(false); break;
      case KeyCode::Space:
      case KeyCode::Enter:
        if (is_open()) empty_ = false;
        set_open(!is_open());
        break;
      case KeyCode::Left: case KeyCode::Right: case KeyCode::Up: case KeyCode::Down: {
        int delta = event.key == KeyCode::Left ? -1 : event.key == KeyCode::Right ? 1 :
                    event.key == KeyCode::Up ? -7 : 7;
        auto d = date();
        d.day += delta;
        if (d.day < 1) {
          if (--d.month < 1) { d.month = 12; --d.year; }
          d.day += CalendarWidget::days_in_month(d.year,d.month);
        } else if (d.day > CalendarWidget::days_in_month(d.year,d.month)) {
          d.day -= CalendarWidget::days_in_month(d.year,d.month);
          if (++d.month > 12) { d.month = 1; ++d.year; }
        }
        if (d.year >= 1 && d.year <= 9999) { set_date(d); empty_ = false; }
        break;
      }
      default: return false;
    }
    describe();
    host.mark_paint_dirty();
    return true;
  }
private:
  void describe() {
    set_host_attribute("data-value",selected());
    set_host_attribute("aria-label",label_ + (empty_ ? "" : " " + selected()));
  }
  bool initialized_ = false, empty_ = true, disabled_ = false;
  std::string label_;
};

const Value& day(const OpenUIGroup& group, size_t index) {
  return group.kind == Type::Date ? group.value : group.value.at(group.items[index].key);
}

std::string as_text(const Value& value) {
  return value.is_string() ? value.get<std::string>() : value.dump();
}

Value numeric_text(const std::string& text) {
  if (text.empty() || text.back() == '.') return text;
  double value = 0;
  auto last = text.data() + text.size();
  auto parsed = std::from_chars(text.data(),last,value);
  if (parsed.ec != std::errc{} || parsed.ptr != last || !std::isfinite(value)) return text;
  return value;
}

bool same_field(const AgentControl* old, const OpenUIGroup& group, size_t row, size_t col) {
  if (!old || !old->openui_info || !old->openui_info->group) return false;
  const auto& last = *old->openui_info->group;
  return last.kind == Type::Table && last.columns.size() == group.columns.size() && row < last.items.size() &&
         last.items[row].key == group.items[row].key && last.columns[col].key == group.columns[col].key &&
         last.columns[col].type == group.columns[col].type;
}

std::string cell_type(const OpenUIGroup::Column& column) {
  return column.type == "date-single" ? "date" : column.type == "select" ? "select" : "input";
}

Element* create_editor(Box& box, const std::string& type) {
  if (type == "header") {
    auto* label = box.create_widget<LabelWidget>("label","");
    label->focusable = false;
    label->add_class("agent-label");
    label->set_attribute("role","columnheader");
    return label;
  }
  auto* element = type == "date" ? box.create_widget<CalendarInput>("datepicker","") :
      type == "select" ? box.create_widget<SelectWidget>("select","") : box.create_widget<InputWidget>("input","");
  element->add_class("agent-input");
  return element;
}

void update_cell(Element& elem, const OpenUIGroup& group, size_t row, size_t col, bool same) {
  const auto& column = group.columns[col];
  const auto& data = group.value[row].at("values")[col];
  const auto label = column.label + " " + group.items[row].key;
  elem.set_attribute("aria-label",label);
  if (auto* calendar = elem.widget_as<CalendarInput>()) calendar->show(as_text(data), label);
  else if (auto* select = elem.widget_as<SelectWidget>()) {
    std::vector<SelectWidget::Option> options;
    for (const auto& item : column.options) options.push_back({item.label,item.key,false});
    select->set_items(std::move(options));
    select->reset_selection(select->find_option_index(as_text(data)));
  } else {
    auto* input = elem.widget_as<InputWidget>();
    if (!same) input->reset_edit_session();
    if (data.is_number() && same) {
      auto draft = numeric_text(input->text());
      if (draft.is_number() && draft.get<double>() == data.get<double>()) return;
    }
    input->set_text(as_text(data));
  }
}
} // namespace

bool date_or_table(const OpenUIGroup& group) {
  return group.kind == Type::Date || group.kind == Type::DateRange || group.kind == Type::Table;
}

void reset_editor(Element& element) {
  if (auto* area = element.widget_as<InputWidget>()) {
    area->set_change_callback({});
    area->set_submit_callback({});
    area->reset_edit_session();
  } else if (auto* calendar = element.widget_as<CalendarInput>()) {
    calendar->set_open(false);
    calendar->show("","");
  }
}

void display_editor(UiKeyedRepeater& cells, Element& host, const AgentControl& control,
                    bool enabled, const AgentControl* old) {
  const auto& group = *control.openui_info->group;
  const size_t count = group.columns.size();
  if (count || group.kind == Type::DateRange) host.set_attribute("data-columns",std::to_string(count ? count : 2));
  else host.remove_attribute("data-columns");
  std::vector<size_t> indices(count ? (group.items.size() + 1) * count : group.items.size());
  std::iota(indices.begin(), indices.end(), size_t(0));
  auto type = [&](size_t i) {
    if (!count) return std::string("date");
    return i < count ? std::string("header") : cell_type(group.columns[i % count]);
  };
  cells.reconcile(indices,
    [&](size_t i) { return type(i) + "-" + std::to_string(i < count ? i : i - count); },
    [&](Box& box, size_t i) { return create_editor(box, type(i)); },
    [&](Element& elem, size_t i) {
      if (i < count) {
        elem.widget_as<LabelWidget>()->set_text(group.columns[i].label);
        return;
      }
      if (!count) elem.widget_as<CalendarInput>()->show(as_text(day(group,i)),group.items[i].label);
      else {
        const size_t row = i / count - 1, col = i % count;
        update_cell(elem,group,row,col,same_field(old,group,row,col));
      }
      elem.widget->project_disabled(!enabled);
      elem.focusable = enabled;
    });
}

std::optional<OpenUIField> editor_edit(const Element& host, const AgentControl& field) {
  const auto& group = *field.openui_info->group;
  const size_t count = group.columns.size();
  auto value = group.value;
  bool changed = false;
  for (size_t i = 0; i < group.items.size(); ++i) {
    if (!count) {
      auto key = host.child_at(i)->widget_as<CalendarInput>()->selected();
      if (day(group,i) == key) continue;
      changed = true;
      if (group.kind == Type::Date) value = key;
      else value[group.items[i].key] = key;
      continue;
    }
    for (size_t col = 0; col < count; ++col) {
      const auto* elem = host.child_at((i + 1) * count + col);
      if (elem->has_state("disabled")) continue;
      auto& cell = value[i]["values"][col];
      if (auto* select = elem->widget_as<SelectWidget>()) {
        if (cell == select->selected_value()) continue;
        cell = select->selected_value();
      } else if (auto* calendar = elem->widget_as<CalendarInput>()) {
        if (cell == calendar->selected()) continue;
        cell = calendar->selected();
      } else {
        const auto* input = elem->widget_as<InputWidget>();
        if (!input || input->is_password() || input->is_readonly() || as_text(cell) == input->text()) continue;
        auto draft = group.columns[col].type == "number" ? numeric_text(input->text()) : Value(input->text());
        if (cell.is_number() && draft.is_number() && cell.get<double>() == draft.get<double>()) continue;
        cell = std::move(draft);
      }
      changed = true;
    }
  }
  if (!changed) return {};
  return OpenUIField{field.id,std::move(value)};
}
} // namespace openui::detail
