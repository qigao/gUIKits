#pragma once

#include <gUIkits/types.h>

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

namespace streamflow {

enum class Lang { Zh, En };

struct BiText {
  std::string zh;
  std::string en;

  const std::string &pick(Lang lang) const {
    if (lang == Lang::En && !en.empty()) return en;
    return !zh.empty() ? zh : en;
  }
  void set(Lang lang, std::string value) {
    if (lang == Lang::En) en = std::move(value);
    else zh = std::move(value);
  }
};

struct ColorTheme {
  std::string key;
  std::string label;
  gUIkits::Color border;
  gUIkits::Color fill;
  gUIkits::Color soft_fill;
  gUIkits::Color header_bg;
  gUIkits::Color text;
};

gUIkits::Color hex_color(std::uint32_t rgb, float alpha = 1.0f);
const ColorTheme &frame_theme(const std::string &key);
const ColorTheme &shape_theme(const std::string &key);
const std::vector<std::string> &frame_theme_keys();
const std::vector<std::string> &shape_theme_keys();

struct PortDef {
  std::string id;
  std::string label;
  gUIkits::Color color;
};

enum class NodeCategory { Source, Router, App, Output };

struct NodeParams {
  // Source / router
  std::string stream_id = "cam01";
  std::string device_id = "34020000001320000001";
  std::string transport = "UDP/TCP";
  std::string scene = "road"; // "road" | "warehouse"
  std::string hook_url = "http://127.0.0.1:15123/index/hook";
  bool gop_cache = true;
  int fps = 25;
  int bitrate_kbps = 3500;
  int srt_latency_ms = 120;

  // AI
  std::string ai_model = "yolov8n.onnx";
  float ai_conf = 0.45f;
  bool ai_draw_boxes = true;
  std::string ai_classes = "person,car,truck";

  // OSD
  std::string osd_text = "EastGate-CAM01";
  std::string osd_position = "top-right"; // "top-right" | "top-left" | "bottom-left"
  bool osd_timestamp = true;

  // Transcode
  std::string codec = "H.264"; // "H.264" | "H.265"
  std::string resolution = "1280x720"; // "1920x1080" | "1280x720" | "854x480"

  // Filter
  std::string filter = "normal"; // "normal" | "contrast" | "grayscale"
  float zoom_crop = 1.0f;
  int audio_gain_db = 0;

  // Privacy mask
  std::string privacy_region = "center"; // "center" | "left-lane" | "right-gate"
  int mosaic_size = 14;
  std::string mask_label = "ROI Mask";

  // Output sinks
  int ice_port = 8000;
  int hls_segment_sec = 2;
  int segment_minutes = 15;
  int retention_days = 30;
  std::string cdn_url = "rtmp://push.cdn-edge.com/live";
};

struct FlowNode {
  std::string id;
  NodeCategory category = NodeCategory::App;
  std::string subtype;
  bool locked = false;
  float x = 0.0f;
  float y = 0.0f;
  BiText title;
  BiText subtitle;
  std::string stream_key;
  std::string badge;
  gUIkits::Color accent;
  int latency_ms = 0;
  bool bypassed = false;
  std::vector<PortDef> in_ports;
  std::vector<PortDef> out_ports;
  NodeParams params;
  std::map<std::string, std::string> router_routes;
};

struct FlowEdge {
  std::string id;
  std::string from_node;
  std::string from_port;
  std::string to_node;
  std::string to_port;
  gUIkits::Color color;
};

struct GroupFrame {
  std::string id;
  BiText title;
  BiText notes;
  std::string theme = "teal";
  bool lock_members = false;
  float x = 0.0f;
  float y = 0.0f;
  float w = 360.0f;
  float h = 320.0f;
};

struct CanvasShape {
  std::string id;
  std::string kind = "note_sticky";
  float x = 0.0f;
  float y = 0.0f;
  float w = 240.0f;
  float h = 148.0f;
  std::string theme = "amber";
  bool dashed = false;
  bool front_layer = true;
  BiText text;
  BiText subtext;
};

struct ActiveProcessorInfo {
  std::string id;
  std::string badge;
  std::string name;
  gUIkits::Color color;
};

struct PrivacyMask {
  float x;
  float y;
  float width;
  float height;
  int block_size;
};

struct StreamContext {
  std::string base_stream_id;
  std::string derived_stream_id;
  std::string scene = "road";
  std::string codec = "H.264";
  std::string resolution = "1920x1080";
  int fps = 25;
  int bitrate_kbps = 3500;
  int latency_ms = 0;

  bool has_ai = false;
  std::string ai_model;
  float ai_conf = 0.45f;
  bool ai_draw_boxes = true;

  bool has_osd = false;
  std::string osd_text;
  std::string osd_position = "top-right";
  bool osd_timestamp = true;

  std::vector<PrivacyMask> privacy_masks;

  std::string filter = "normal";
  float zoom_crop = 1.0f;
  int audio_gain_db = 0;

  std::vector<ActiveProcessorInfo> active_processors;
  std::vector<std::string> bypassed_processors;
  std::vector<std::string> ffmpeg_video_filters;
  std::vector<std::string> ffmpeg_audio_filters;
  std::vector<std::string> conflicts;
};

struct PaletteEntry {
  std::string key;
  std::string group_key;
  std::string badge;
  gUIkits::Color color;
  BiText title;
  BiText desc;
};

struct UndoSnapshot {
  std::vector<GroupFrame> frames;
  std::vector<FlowNode> nodes;
  std::vector<FlowEdge> edges;
  std::vector<CanvasShape> shapes;
};

struct PipelineState {
  static constexpr float kNodeWidth = 264.0f;

  Lang lang = Lang::Zh;
  bool live = true;
  std::string project_name_zh = "默认多协议流媒体工程";
  std::string project_name_en = "Default Multi-Protocol Pipeline";
  bool dirty = false;

  std::vector<GroupFrame> frames;
  std::vector<CanvasShape> shapes;
  std::vector<FlowNode> nodes;
  std::vector<FlowEdge> edges;

  std::string selected_node_id;
  std::string selected_frame_id;
  std::string selected_shape_id;
  std::set<std::string> multi_nodes;
  std::set<std::string> multi_shapes;

  std::optional<UndoSnapshot> undo_snapshot;
  std::string toast_message;
  bool toast_has_undo = false;
  double toast_remaining_sec = 0.0;

  std::uint64_t next_uid = 100;

  PipelineState();

  void load_preset(const std::string &preset_id);

  FlowNode *find_node(const std::string &id);
  const FlowNode *find_node(const std::string &id) const;
  GroupFrame *find_frame(const std::string &id);
  const GroupFrame *find_frame(const std::string &id) const;
  CanvasShape *find_shape(const std::string &id);
  const CanvasShape *find_shape(const std::string &id) const;

  static float estimate_node_height(const FlowNode &node);
  static void port_world_pos(const FlowNode &node, bool is_output, std::size_t index,
                             float &out_x, float &out_y);

  FlowNode make_node_from_template(const std::string &tpl_key, float x, float y);
  std::string add_node_from_template(const std::string &tpl_key, float x, float y);
  std::string instantiate_framework(const std::string &fw_key, float x, float y);
  std::string add_shape_from_template(const std::string &shape_kind, float x, float y);

  bool connect_ports(const std::string &from_node, const std::string &from_port,
                     const std::string &to_node, const std::string &to_port);
  bool remove_edge(const std::string &edge_id);

  StreamContext resolve_stream_context(const std::string &target_node_id) const;
  bool edge_has_conflict(const FlowEdge &edge) const;
  std::string first_conflict_node_id() const;

  std::string build_node_uri(const FlowNode &node) const;
  std::string compile_node_cli(const FlowNode &node) const;
  std::string build_node_context_json(const FlowNode &node) const;
  std::string build_global_cli() const;
  std::string build_global_dag_json() const;

  std::vector<std::string> node_summary_pills(const FlowNode &node) const;
  std::vector<FlowNode *> nodes_inside_frame(const GroupFrame &frame);
  std::vector<const FlowNode *> nodes_inside_frame(const GroupFrame &frame) const;
  bool is_member_position_locked(const FlowNode &node) const;
  std::vector<CanvasShape *> shapes_inside_frame(const GroupFrame &frame);

  void select_node(const std::string &id);
  void select_frame(const std::string &id);
  void select_shape(const std::string &id);
  void clear_selection();

  void toggle_bypass_node(const std::string &id);
  void delete_node_with_undo(const std::string &id);
  void delete_shape_with_undo(const std::string &id);
  void ungroup_frame_only(const std::string &id);
  void delete_frame_and_contents(const std::string &id);
  void batch_bypass_frame_nodes(const std::string &id);
  void duplicate_frame(const std::string &id);
  void duplicate_shape(const std::string &id);

  void group_selected_items();
  void align_selected_left();
  void align_selected_top();
  void duplicate_selected_items();
  void delete_selected_items();
  bool undo_last_delete();

  void auto_arrange_pipeline();
  void show_toast(std::string msg, bool with_undo = false);
  void tick_toast(double dt);
};

const std::vector<PaletteEntry> &palette_nodes();
const std::vector<PaletteEntry> &palette_frameworks();
const std::vector<PaletteEntry> &palette_shapes();

} // namespace streamflow
