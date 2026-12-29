#pragma once

#include "part_style.h"
#include <array>

namespace gUIkits::detail {

template<class Create>
void build_table_parts(Create create) {
  for (const char* name : {"header", "row", "selection", "highlight", "stripe", "divider"})
    virtual_part(create(name));
}

// Both table widgets render the same virtual cells. Keep the cache key in
// resolved colors so changing a theme or a part rule invalidates old commands.
struct TableColors {
  Color background, border, header, heading, body, text, selected, hover, stripe;
  Color header_divider, row_divider, selected_ink, hover_ink;

  std::array<Color, 13> key() const {
    return {background, border, header, heading, body, text, selected, hover, stripe,
            header_divider, row_divider, selected_ink, hover_ink};
  }

  template<class Find>
  TableColors(const Element& host, Find find) {
    const auto* head = find("header");
    const auto* row = find("row");
    const auto* selection = find("selection");
    const auto* highlight = find("highlight");
    const auto* divider = find("divider");
    background = part_fill(&host, {.06f, .09f, .16f, 1});
    border = part_border(&host, {.28f, .33f, .41f, 1});
    header = part_fill(head, {.12f, .16f, .23f, 1});
    heading = part_ink(head, {.58f, .64f, .72f, 1});
    body = part_fill(row, {0, 0, 0, 0});
    text = part_ink(row, control_ink(host.computed_style(), {.97f, .98f, .99f, 1}));
    selected = part_fill(selection, {.23f, .51f, .96f, .3f});
    hover = part_fill(highlight, {1, 1, 1, .05f});
    stripe = part_fill(find("stripe"), {1, 1, 1, .02f});
    header_divider = part_ink(divider, {.28f, .33f, .41f, .4f});
    row_divider = part_ink(divider, {.28f, .33f, .41f, .3f});
    selected_ink = part_ink(selection, text);
    hover_ink = part_ink(highlight, text);
  }
};

} // namespace gUIkits::detail
