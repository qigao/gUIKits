#include "openui_react.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace openui::detail {
namespace {
using Value = gUIkits::JsonValue;

void check(bool ok, const char* message) {
  if (!ok) throw std::invalid_argument(message);
}

bool numeric(const Value& value) {
  return value.is_number() && std::isfinite(value.get<double>());
}

void numbers(const Value& values, size_t count, bool gaps, bool preview) {
  check(values.is_array() && (values.size() == count || (preview && values.size() < count)),
        "Chart labels and values must have equal lengths");
  for (const auto& item : values.as_array())
    check((gaps && item.is_null()) || numeric(item), "Expected finite chart value");
}

Value scatter(const Value& props) {
  Value option = Value::object(), series = Value::array();
  const auto& sets = props.at("datasets").as_array();
  check(sets.size() <= 32, "Too many scatter series");
  for (const auto& set : sets) {
    check(set.contains("name") && set.at("name").is_string() && set.contains("points") &&
          set.at("points").is_array(), "Expected ScatterSeries");
    auto data = Value::array();
    for (const auto& point : set.at("points").as_array()) {
      check(point.contains("x") && numeric(point.at("x")) && point.contains("y") &&
            numeric(point.at("y")), "Expected Point");
      auto item = Value::array({point.at("x"), point.at("y")});
      if (point.contains("z")) {
        check(numeric(point.at("z")), "Invalid point size");
        item.push_back(point.at("z"));
      }
      data.push_back(std::move(item));
    }
    series.push_back(Value::Object{{"name", set.at("name")}, {"type", "scatter"}, {"data", std::move(data)}});
  }
  option["xAxis"] = Value::Object{{"type", "value"}, {"name", props.value("xLabel", "")}};
  option["yAxis"] = Value::Object{{"type", "value"}, {"name", props.value("yLabel", "")}};
  option["series"] = std::move(series);
  return option;
}

Value one_dimension(std::string_view name, const Value& props, bool preview) {
  auto axis = props.at("labels");
  const auto& values = props.at("values");
  numbers(values, axis.size(), false, preview);
  // Omit not-yet-received segments. A fake zero would misrepresent them.
  if (axis.size() > values.size()) axis.as_array().resize(values.size());
  Value option = Value::object(), series = Value::array();
  if (name == "PieChart") {
    auto data = Value::array();
    for (size_t i = 0; i < axis.size(); ++i)
      data.push_back(Value::Object{{"name", axis[i]}, {"value", values[i]}});
    Value pie = Value::Object{{"type", "pie"}, {"data", std::move(data)}};
    if (props.value("variant", "") == "donut") pie["radius"] = Value::array({"42%", "72%"});
    if (props.value("appearance", "") == "semiCircular") {
      pie["startAngle"] = 180;
      pie["endAngle"] = 0;
      pie["center"] = Value::array({"50%", "75%"});
    }
    series.push_back(std::move(pie));
  } else if (name == "RadialChart") {
    auto data = Value::array();
    for (size_t i = 0; i < axis.size(); ++i)
      data.push_back(Value::Object{{"name", axis[i]}, {"value", values[i]}});
    option["polar"]["radius"] = Value::array({"12%", "76%"});
    option["radiusAxis"] = Value::Object{{"type", "category"}, {"data", axis}, {"show",false}};
    option["angleAxis"] = Value::Object{{"type", "value"}, {"show",false}};
    option["legend"]["show"] = true;
    series.push_back(Value::Object{{"type", "bar"}, {"coordinateSystem", "polar"}, {"data", std::move(data)},
                                   {"colorBy", "data"}, {"showBackground", true}, {"roundCap", true}});
  } else {
    check(axis.size() <= 32, "Too many stacked segments");
    option["legend"]["show"] = true;
    option["xAxis"] = Value::Object{{"type", "value"}};
    option["yAxis"] = Value::Object{{"type", "category"}, {"data", Value::array({""})}};
    for (size_t i = 0; i < axis.size(); ++i)
      series.push_back(Value::Object{{"type", "bar"}, {"name", axis[i]}, {"stack", "total"},
                                     {"data", Value::array({values[i]})}});
  }
  option["series"] = std::move(series);
  return option;
}

// Queries may also return a table whose first column contains category labels.
void from_rows(Value& axis, Value& items) {
  check(axis.size() >= 2 && axis.size() <= 33, "Invalid chart column count");
  auto points = Value::array(), series = Value::array();
  for (size_t i = 1; i < axis.size(); ++i)
    series.push_back(Value::Object{{"category", axis[i]}, {"values", Value::array()}});
  for (const auto& row : items.as_array()) {
    check(row.is_array() && row.size() == axis.size(), "Invalid chart row");
    points.push_back(row[0].is_string() ? row[0] : Value(row[0].is_null() ? "" : row[0].dump()));
    for (size_t i = 1; i < row.size(); ++i) series[i - 1]["values"].push_back(row[i]);
  }
  axis = std::move(points);
  items = std::move(series);
}
} // namespace

// Build only the supported plotting options. No query value is interpreted
// as chart configuration or passed through as an image or callback.
gUIkits::JsonValue react_chart(std::string_view name, const Value& props, bool preview) {
  if (name == "ScatterChart") return scatter(props);
  if (props.contains("values")) return one_dimension(name, props, preview);
  auto axis = props.at("labels");
  auto items = props.at("series");
  if (!items.empty() && items[0].is_array()) from_rows(axis, items);
  check(items.size() <= 32, "Too many chart series");
  auto series = Value::array();
  for (auto& item : items.as_array()) {
    check(item.contains("category") && item.at("category").is_string() && item.contains("values"),
          "Expected Series");
    numbers(item.at("values"), axis.size(), true, preview);
    if (name == "RadarChart" && preview) item["values"].as_array().resize(axis.size());
  }
  auto option = Value::object();
  if (name == "RadarChart") {
    auto indicators = Value::array(), data = Value::array();
    for (size_t i = 0; i < axis.size(); ++i) {
      double max = 1, min = 0;
      for (const auto& item : items.as_array()) {
        const auto& point = item.at("values")[i];
        if (!point.is_null()) {
          max = std::max(max, point.get<double>());
          min = std::min(min, point.get<double>());
        }
      }
      indicators.push_back(Value::Object{{"name", axis[i]}, {"min", min}, {"max", max}});
    }
    for (const auto& item : items.as_array())
      data.push_back(Value::Object{{"name", item.at("category")}, {"value", item.at("values")}});
    option["radar"]["indicator"] = std::move(indicators);
    series.push_back(Value::Object{{"type", "radar"}, {"colorBy", "data"}, {"data", std::move(data)}});
  } else {
    const bool horizontal = name == "HorizontalBarChart";
    const bool bar = horizontal || name == "BarChart";
    option["xAxis"] = Value::Object{{"type", horizontal ? "value" : "category"}, {"name", props.value("xLabel", "")}};
    option["yAxis"] = Value::Object{{"type", horizontal ? "category" : "value"}, {"name", props.value("yLabel", "")}};
    option[horizontal ? "yAxis" : "xAxis"]["data"] = std::move(axis);
    const auto variant = props.value("variant", "");
    for (const auto& item : items.as_array()) {
      const auto label = item.at("category").get<std::string>();
      Value line = Value::Object{{"name", label}, {"type", bar ? "bar" : "line"}, {"data", item.at("values")}};
      if (variant == "stacked") line["stack"] = "total";
      else if (props.contains("stackGroups") && props.at("stackGroups").contains(label)) {
        const auto& group = props.at("stackGroups").at(label);
        check(group.is_string(), "Invalid stack group");
        line["stack"] = group;
      }
      if (variant == "natural") line["smooth"] = true;
      if (variant == "step") line["step"] = "middle";
      if (name == "AreaChart") line["areaStyle"]["opacity"] = .25;
      series.push_back(std::move(line));
    }
  }
  if (items.size() > 1) option["legend"]["show"] = true;
  option["series"] = std::move(series);
  return option;
}
} // namespace openui::detail
