#pragma once

#include <gChart/diagrams.h>
#include <array>
#include <string>
#include <string_view>
#include <vector>

namespace chart_gallery {

enum class Family { gChart, Infographic, Mermaid, DotGraph };
using Kind = gChart::diagrams::Kind;

inline constexpr std::array families{
    Family::gChart, Family::Infographic, Family::Mermaid, Family::DotGraph};

struct Category {
  const char *id;
  const char *name;
  Family family;
};

struct Sample {
  const char *id;
  const char *name;
  Family family;
  Kind kind;
  std::string source;
  bool polyline = false;
  const char *category = "";
};

const std::vector<Category> &categories();
const Category *find_category(std::string_view id);
const std::vector<Sample> &samples();

} // namespace chart_gallery
