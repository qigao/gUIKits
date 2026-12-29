#include "openui_react.h"
#include <core/vstr.h>
#include <gUIkits/components/calendar_widget.h>

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace openui::detail {
namespace {
using Value = gUIkits::JsonValue;
using Group = OpenUIGroup;
using Type = Group::Kind;

void check(bool ok, const char* why) {
  if (!ok) throw std::invalid_argument(why);
}

bool bounded(const std::string& text, size_t limit) {
  return text.size() <= limit && text.find('\0') == text.npos &&
      vstr_utf8_valid(vstr_from_buf(text.data(),text.size()));
}

bool date(const Value& value) {
  if (!value.is_string()) return false;
  const auto& s = value.get_ref<const std::string&>();
  if (s.empty()) return true;
  if (s.size() != 10 || s[4] != '-' || s[7] != '-') return false;
  for (size_t i = 0; i < s.size(); ++i)
    if (i != 4 && i != 7 && (s[i] < '0' || s[i] > '9')) return false;
  const int year = std::stoi(s.substr(0,4)), month = std::stoi(s.substr(5,2)), day = std::stoi(s.substr(8,2));
  return year > 0 && month > 0 && month <= 12 && day > 0 && day <= gUIkits::CalendarWidget::days_in_month(year,month);
}

void date_picker(Group& group, OpenUIControlInfo& info, const Value& props, Value initial) {
  bool range = props.value("mode", "single") == "range";
  group.kind = range ? Type::DateRange : Type::Date;
  for (const auto& rule : info.rules) check(rule.first == "required", "DatePicker only accepts required");
  if (range) {
    info.height = 40;
    if (initial.is_null()) initial = Value::object();
    check(initial.is_object(), "Expected a date range");
    for (const auto* key : {"from","to"}) {
      if (!initial.contains(key) || initial.at(key).is_null()) initial[key] = "";
      group.items.push_back({key, info.field + " " + key});
    }
  } else {
    if (initial.is_null()) initial = "";
    group.items.push_back({"date", info.field});
  }
  check(valid_date_or_table(group,initial), "Invalid calendar date");
  group.value = std::move(initial);
  const auto& day = range ? group.value.at("from") : group.value;
  info.validation_error = react_validation_error(info, day.get<std::string>());
  if (range) {
    const auto& end = group.value.at("to");
    if ((day == "") != (end == "")) info.validation_error = "Choose both dates";
    else if (day.get<std::string>() > end.get<std::string>()) info.validation_error = "End precedes start";
  }
}

void table_columns(Group& group, const Value& props) {
  const auto& columns = props.at("columns").as_array();
  check(!columns.empty() && columns.size() <= 6, "Expected 1 to 6 editable columns");
  std::set<std::string> keys;
  for (const auto& col : columns) {
    auto type = col.value("type","");
    check(react_choice("text|url|number|date-single|select",type), "Unknown editable column");
    auto key = col.value("key", "col" + std::to_string(group.columns.size() + 1));
    auto title = col.value("header", key);
    check(!key.empty() && bounded(key,64) && bounded(title,128) && keys.insert(key).second,"Invalid column");
    auto& result = group.columns.emplace_back(Group::Column{key, title.empty() ? key : title, type});
    if (type == "select") {
      check(col.contains("options") && col.at("options").is_array() && !col.at("options").empty() &&
            col.at("options").size() <= 32, "Expected editable select options");
      std::set<std::string> seen;
      for (const auto& option : col.at("options").as_array()) {
        auto value = option.value("value",""), label = option.value("label","");
        check(!value.empty() && !label.empty() && bounded(value,128) && bounded(label,256) &&
              seen.insert(value).second, "Invalid column option");
        result.options.push_back({value,label});
      }
    }
  }
}
} // namespace

bool valid_date_or_table(const Group& group, const Value& next) {
  if (group.kind == Type::Date) return date(next);
  if (group.kind == Type::DateRange) return next.is_object() && next.size() == 2 &&
      next.contains("from") && next.contains("to") && date(next.at("from")) && date(next.at("to"));
  if (!next.is_array() || next.size() != group.items.size()) return false;
  for (size_t i = 0; i < next.size(); ++i) {
    const auto& row = next[i];
    if (!row.is_object() || row.size() != 2 || !row.contains("id") || !(row.at("id") == group.items[i].key) ||
        !row.contains("values")) return false;
    const auto& cells = row.at("values");
    if (!cells.is_array() || cells.size() != group.columns.size()) return false;
    for (size_t col = 0; col < cells.size(); ++col) {
      const auto& column = group.columns[col];
      const auto& cell = cells[col];
      if (column.type == "number" && cell.is_number() && std::isfinite(cell.get<double>())) continue;
      if (!cell.is_string() || !bounded(cell.get_ref<const std::string&>(),1024)) return false;
      if (column.type == "date-single" && !date(cell)) return false;
      if (column.type == "select" && std::none_of(column.options.begin(), column.options.end(),
          [&](const auto& option) { return cell == option.key; })) return false;
    }
  }
  return next.dump().size() <= 64 * 1024;
}

void make_date_or_table(Group& group, OpenUIControlInfo& info, const Value& props, Value initial) {
  if (info.component == "DatePicker") return date_picker(group, info, props, std::move(initial));
  group.kind = Type::Table;
  table_columns(group, props);
  const auto& rows = props.at("data");
  check(rows.size() <= 24 && rows.size() * group.columns.size() <= 64, "Editable table limit");
  // The flex parent cannot infer the implicit row count of a grid. Reserve
  // a header plus 40px controls and 6px gaps, scroll longer tables in place.
  info.height = 28 + static_cast<int>(std::min<size_t>(rows.size(), 8)) * 46;
  std::set<std::string> keys;
  for (const auto& row : rows.as_array()) {
    auto key = row.value("id","");
    check(!key.empty() && bounded(key,128) && keys.insert(key).second, "Invalid row identity");
    group.items.push_back({key,key});
  }
  check(valid_date_or_table(group, rows), "Invalid editable rows");
  if (!initial.is_null()) check(valid_date_or_table(group, initial), "Invalid stored rows");
  group.value = initial.is_null() ? rows : std::move(initial);
  // Draft text such as a trailing decimal point must survive a frame. Keep
  // the editor active and withhold submit until the column is valid.
  for (const auto& row : group.value.as_array()) {
    const auto& values = row.at("values");
    for (size_t i = 0; i < values.size(); ++i) {
      const auto& type = group.columns[i].type;
      if (type != "url" && type != "number") continue;
      if (!values[i].is_string()) continue;
      OpenUIControlInfo rule;
      rule.rules[type == "url" ? "url" : "numeric"] = true;
      info.validation_error = react_validation_error(rule, values[i].get<std::string>());
      if (!info.validation_error.empty()) {
        info.validation_error = group.columns[i].label + " · " + info.validation_error;
        return;
      }
    }
  }
}
} // namespace openui::detail
