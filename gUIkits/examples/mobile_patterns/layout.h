#pragma once
#include <array>

namespace patterns {
enum Tile {
  Flights,
  Upload,
  Help,
  Pass,
  Party,
  Code,
  Options,
  Weather,
  Currency,
  Actions,
  Ticket,
  Bag,
  Explore,
  Itinerary,
  Route,
  Tags,
  Booking,
  Seats,
  Hotel,
  Review,
  Phone,
  Coupon,
  Rating,
  Network,
  Alert,
  Count
};

struct Panel {
  const char *id;
  float width, height;
  int column;
};
inline constexpr std::array<Panel, Count> panels{{
    {"flights", 242, 164, 0},
    {"upload", 242, 148, 0},
    {"help", 242, 124, 0},
    {"pass", 242, 172, 0},
    {"party", 242, 108, 0},
    {"code", 184, 64, 1},
    {"options", 184, 134, 1},
    {"weather", 184, 120, 1},
    {"currency", 184, 62, 1},
    {"actions", 184, 124, 1},
    {"ticket", 184, 42, 1},
    {"bag", 184, 120, 1},
    {"explore", 304, 252, 2},
    {"itinerary", 304, 270, 2},
    {"route", 304, 198, 2},
    {"tags", 304, 44, 2},
    {"booking", 352, 240, 3},
    {"seats", 352, 250, 3},
    {"hotel", 352, 192, 3},
    {"review", 352, 66, 3},
    {"phone", 182, 386, 4},
    {"coupon", 182, 70, 4},
    {"rating", 182, 118, 4},
    {"network", 182, 78, 4},
    {"alert", 182, 78, 4},
}};
} // namespace patterns
