#pragma once

#include <gUIkits/types.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

namespace streamflow {

inline std::string color_to_hex(gUIkits::Color c) {
  auto ch = [](float v) -> unsigned int {
    return static_cast<unsigned int>(std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f));
  };
  char buf[16];
  std::snprintf(buf, sizeof(buf), "#%02x%02x%02x", ch(c.r), ch(c.g), ch(c.b));
  return buf;
}

inline std::string make_svg(const std::string &inner, const std::string &stroke_hex,
                            float stroke_width = 2.0f) {
  char sw[16];
  std::snprintf(sw, sizeof(sw), "%.2f", static_cast<double>(stroke_width));
  return "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 24 24\" fill=\"none\" "
         "stroke=\"" +
         stroke_hex + "\" stroke-width=\"" + std::string(sw) +
         "\" stroke-linecap=\"round\" stroke-linejoin=\"round\">" + inner + "</svg>";
}

// Brand topology icon matching streamflow_media_pipeline_canvas.html header
inline std::string icon_brand_graph(const std::string &hex = "#ffffff") {
  return make_svg(
      "<circle cx=\"6\" cy=\"6\" r=\"2.5\"/>"
      "<circle cx=\"18\" cy=\"6\" r=\"2.5\"/>"
      "<circle cx=\"12\" cy=\"18\" r=\"2.5\"/>"
      "<path d=\"M8.2 7.2L10.8 16M15.8 7.2L13.2 16M8.5 6h7\"/>",
      hex, 2.2f);
}

inline std::string icon_folder(const std::string &hex) {
  return make_svg(
      "<path d=\"M3 7a2 2 0 0 1 2-2h4l2 2h8a2 2 0 0 1 2 2v8a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2z\"/>",
      hex, 1.9f);
}

inline std::string icon_layers(const std::string &hex) {
  return make_svg(
      "<polygon points=\"12 3 2 8 12 13 22 8 12 3\"/>"
      "<polyline points=\"2 13 12 18 22 13\"/>"
      "<polyline points=\"2 18 12 22 22 18\"/>",
      hex, 1.9f);
}

inline std::string icon_lock(const std::string &hex) {
  return make_svg(
      "<rect x=\"5\" y=\"11\" width=\"14\" height=\"10\" rx=\"2\"/>"
      "<path d=\"M8 11V7a4 4 0 0 1 8 0v4\"/>",
      hex, 2.0f);
}

inline std::string icon_palette(const std::string &hex) {
  return make_svg(
      "<rect x=\"3\" y=\"3\" width=\"7\" height=\"7\" rx=\"1.5\"/>"
      "<rect x=\"14\" y=\"3\" width=\"7\" height=\"7\" rx=\"1.5\"/>"
      "<rect x=\"3\" y=\"14\" width=\"7\" height=\"7\" rx=\"1.5\"/>"
      "<rect x=\"14\" y=\"14\" width=\"7\" height=\"7\" rx=\"1.5\"/>",
      hex, 1.9f);
}

inline std::string icon_terminal(const std::string &hex) {
  return make_svg("<polyline points=\"4 17 10 11 4 5\"/><line x1=\"12\" y1=\"19\" x2=\"20\" y2=\"19\"/>",
                  hex, 2.1f);
}

inline std::string icon_layout(const std::string &hex) {
  return make_svg(
      "<rect x=\"3\" y=\"4\" width=\"6\" height=\"6\" rx=\"1.5\"/>"
      "<rect x=\"15\" y=\"4\" width=\"6\" height=\"6\" rx=\"1.5\"/>"
      "<rect x=\"15\" y=\"14\" width=\"6\" height=\"6\" rx=\"1.5\"/>"
      "<path d=\"M9 7h6M12 7v10h3\"/>",
      hex, 1.9f);
}

inline std::string icon_warning(const std::string &hex) {
  return make_svg(
      "<path d=\"M10.3 3.9L1.8 18a2 2 0 0 0 1.7 3h17a2 2 0 0 0 1.7-3L13.7 3.9a2 2 0 0 0-3.4 0z\"/>"
      "<line x1=\"12\" y1=\"9\" x2=\"12\" y2=\"13\"/>"
      "<line x1=\"12\" y1=\"17\" x2=\"12.01\" y2=\"17\"/>",
      hex, 2.1f);
}

inline std::string icon_hand(const std::string &hex) {
  return make_svg(
      "<path d=\"M18 11V6a2 2 0 0 0-4 0v4M14 10V4a2 2 0 0 0-4 0v6M10 10V5a2 2 0 0 0-4 0v9"
      "a6 6 0 0 0 12 0v-3z\"/>",
      hex, 1.9f);
}

inline std::string icon_select_box(const std::string &hex) {
  return make_svg(
      "<path d=\"M4 4h4M10 4h4M16 4h4v4M20 10v4M20 16v4h-4M14 20h-4M8 20H4v-4M4 14v-4M4 8V4\"/>",
      hex, 2.0f);
}

inline std::string icon_fit(const std::string &hex) {
  return make_svg(
      "<path d=\"M4 9V4h5M20 9V4h-5M4 15v5h5M20 15v5h-5\"/>",
      hex, 2.0f);
}

inline std::string icon_for_node_subtype(const std::string &subtype, const std::string &hex) {
  if (subtype == "src_rtmp") {
    // Broadcast radio waves
    return make_svg(
        "<circle cx=\"12\" cy=\"12\" r=\"2\"/>"
        "<path d=\"M16.2 7.8a6 6 0 0 1 0 8.4M7.8 16.2a6 6 0 0 1 0-8.4"
        "M19.1 4.9a10 10 0 0 1 0 14.2M4.9 19.1a10 10 0 0 1 0-14.2\"/>",
        hex, 1.9f);
  }
  if (subtype == "src_rtsp") {
    // Video camera
    return make_svg(
        "<rect x=\"2\" y=\"6\" width=\"14\" height=\"12\" rx=\"2\"/>"
        "<polygon points=\"22 8 16 12 22 16 22 8\"/>",
        hex, 1.9f);
  }
  if (subtype == "src_gb") {
    // GB28181 security dome / shield
    return make_svg(
        "<path d=\"M12 3l7 3v5c0 4.5-3 8.2-7 10-4-1.8-7-5.5-7-10V6l7-3z\"/>"
        "<circle cx=\"12\" cy=\"11\" r=\"2.5\"/>",
        hex, 1.9f);
  }
  if (subtype == "src_srt") {
    // Low-latency lightning bolt
    return make_svg("<polygon points=\"13 2 3 14 12 14 11 22 21 10 12 10 13 2\"/>", hex, 1.9f);
  }
  if (subtype == "zlm_core" || subtype == "core_gateway") {
    // Media router hub
    return make_svg(
        "<circle cx=\"12\" cy=\"12\" r=\"3\"/>"
        "<circle cx=\"5\" cy=\"5\" r=\"2\"/><circle cx=\"19\" cy=\"5\" r=\"2\"/>"
        "<circle cx=\"5\" cy=\"19\" r=\"2\"/><circle cx=\"19\" cy=\"19\" r=\"2\"/>"
        "<path d=\"M6.6 6.6L9.8 9.8M17.4 6.6L14.2 9.8M6.6 17.4L9.8 14.2M17.4 17.4L14.2 14.2\"/>",
        hex, 1.9f);
  }
  if (subtype == "app_ai") {
    // AI neural CPU chip
    return make_svg(
        "<rect x=\"6\" y=\"6\" width=\"12\" height=\"12\" rx=\"2\"/>"
        "<rect x=\"9.5\" y=\"9.5\" width=\"5\" height=\"5\" rx=\"0.8\"/>"
        "<path d=\"M9 2v4M15 2v4M9 18v4M15 18v4M2 9h4M2 15h4M18 9h4M18 15h4\"/>",
        hex, 1.8f);
  }
  if (subtype == "app_osd") {
    // Watermark / HUD label
    return make_svg(
        "<rect x=\"3\" y=\"5\" width=\"18\" height=\"14\" rx=\"2\"/>"
        "<path d=\"M7 10h6M7 14h10\"/>",
        hex, 1.9f);
  }
  if (subtype == "app_transcode") {
    // FFmpeg sliders / transcode controls
    return make_svg(
        "<line x1=\"4\" y1=\"6\" x2=\"20\" y2=\"6\"/><circle cx=\"9\" cy=\"6\" r=\"2\"/>"
        "<line x1=\"4\" y1=\"12\" x2=\"20\" y2=\"12\"/><circle cx=\"15\" cy=\"12\" r=\"2\"/>"
        "<line x1=\"4\" y1=\"18\" x2=\"20\" y2=\"18\"/><circle cx=\"10\" cy=\"18\" r=\"2\"/>",
        hex, 1.9f);
  }
  if (subtype == "app_filter") {
    // Color & audio equalizer
    return make_svg(
        "<path d=\"M12 3l1.8 4.8L18.5 9.5l-4.7 1.7L12 16l-1.8-4.8L5.5 9.5l4.7-1.7L12 3z\"/>"
        "<path d=\"M5 19h14\"/>",
        hex, 1.9f);
  }
  if (subtype == "app_privacy") {
    // ROI Privacy shield / eye-off
    return make_svg(
        "<path d=\"M3 3l18 18\"/>"
        "<path d=\"M10.6 10.6a2 2 0 0 0 2.8 2.8\"/>"
        "<path d=\"M9.9 5.1A10.5 10.5 0 0 1 12 5c6 0 9.5 7 9.5 7a16 16 0 0 1-3.3 4.2\"/>"
        "<path d=\"M6.6 6.6A15.8 15.8 0 0 0 2.5 12s3.5 7 9.5 7a10.2 10.2 0 0 0 4.5-1.1\"/>",
        hex, 1.9f);
  }
  if (subtype == "out_webrtc") {
    // Real-time globe
    return make_svg(
        "<circle cx=\"12\" cy=\"12\" r=\"9\"/>"
        "<path d=\"M3 12h18M12 3a13 13 0 0 1 0 18M12 3a13 13 0 0 0 0 18\"/>",
        hex, 1.9f);
  }
  if (subtype == "out_hls") {
    // HLS playlist play
    return make_svg(
        "<line x1=\"4\" y1=\"6\" x2=\"15\" y2=\"6\"/>"
        "<line x1=\"4\" y1=\"11\" x2=\"12\" y2=\"11\"/>"
        "<line x1=\"4\" y1=\"16\" x2=\"10\" y2=\"16\"/>"
        "<polygon points=\"15 11 21 15 15 19 15 11\"/>",
        hex, 1.9f);
  }
  if (subtype == "out_record") {
    // Storage disc / MP4 archive
    return make_svg(
        "<rect x=\"3\" y=\"13\" width=\"18\" height=\"7\" rx=\"2\"/>"
        "<path d=\"M5.5 13l2-7h9l2 7\"/>"
        "<circle cx=\"16.5\" cy=\"16.5\" r=\"1\"/>",
        hex, 1.9f);
  }
  if (subtype == "out_rtmp_cdn") {
    // Cloud push CDN
    return make_svg(
        "<path d=\"M17.5 19H7a4.5 4.5 0 0 1-.5-8.97A6 6 0 0 1 18.2 8.5 4 4 0 0 1 17.5 19z\"/>"
        "<polyline points=\"12 12 12 16\"/><polyline points=\"9.5 13.5 12 11 14.5 13.5\"/>",
        hex, 1.9f);
  }
  return icon_layers(hex);
}

inline std::string icon_for_shape_kind(const std::string &kind, const std::string &hex) {
  if (kind == "note_sticky") {
    return make_svg(
        "<path d=\"M5 3h14a2 2 0 0 1 2 2v10l-6 6H5a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2z\"/>"
        "<polyline points=\"15 21 15 15 21 15\"/>",
        hex, 1.9f);
  }
  if (kind == "note_callout") {
    return make_svg(
        "<path d=\"M21 11.5a8.5 8.5 0 0 1-8.5 8.5 8.4 8.4 0 0 1-3.8-.9L3 21l1.9-5.7"
        "A8.5 8.5 0 1 1 21 11.5z\"/>",
        hex, 1.9f);
  }
  if (kind == "shape_zone") {
    return make_svg(
        "<rect x=\"3\" y=\"4\" width=\"18\" height=\"16\" rx=\"3\" stroke-dasharray=\"3 2\"/>"
        "<circle cx=\"9\" cy=\"12\" r=\"1.5\"/><circle cx=\"15\" cy=\"12\" r=\"1.5\"/>"
        "<line x1=\"10.5\" y1=\"12\" x2=\"13.5\" y2=\"12\"/>",
        hex, 1.9f);
  }
  if (kind == "shape_cylinder") {
    return make_svg(
        "<ellipse cx=\"12\" cy=\"6\" rx=\"7\" ry=\"3\"/>"
        "<path d=\"M5 6v12c0 1.66 3.13 3 7 3s7-1.34 7-3V6\"/>",
        hex, 1.9f);
  }
  if (kind == "shape_cloud") {
    return make_svg(
        "<path d=\"M17.5 19H7a4.5 4.5 0 0 1-.5-8.97A6 6 0 0 1 18.2 8.5 4 4 0 0 1 17.5 19z\"/>",
        hex, 1.9f);
  }
  return make_svg("<rect x=\"4\" y=\"5\" width=\"16\" height=\"14\" rx=\"2\"/>", hex, 1.9f);
}

} // namespace streamflow
