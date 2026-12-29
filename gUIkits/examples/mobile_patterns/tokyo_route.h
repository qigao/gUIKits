#pragma once

namespace patterns {
// OSRM, OpenStreetMap contributors (ODbL). See README.md for the projection and data sources.
struct RoutePoint { float x, y; };
inline constexpr RoutePoint bus_route[] = {
    {164.77f, 123.09f},
    {163.13f, 120.30f},
    {163.46f, 118.93f},
    {161.37f, 115.66f},
    {150.90f, 108.86f},
    {149.62f, 107.01f},
    {147.01f, 96.50f},
    {146.91f, 81.89f},
    {145.43f, 80.26f},
    {145.50f, 72.93f},
    {143.72f, 72.18f},
    {136.25f, 74.00f},
    {132.53f, 70.59f},
    {129.44f, 70.07f},
    {121.00f, 64.41f},
    {114.41f, 53.82f},
    {108.45f, 48.66f},
    {109.04f, 43.87f},
    {107.10f, 40.15f},
    {107.35f, 25.64f},
    {113.78f, 21.15f},
    {113.48f, 19.55f},
    {113.74f, 20.70f},
};
} // namespace patterns
