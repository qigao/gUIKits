#include "pipeline.h"

#include <gUIkits/json_value.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
#include <sstream>
#include <unordered_set>

namespace streamflow {

using json = gUIkits::JsonValue;

gUIkits::Color hex_color(std::uint32_t rgb, float alpha) {
  return gUIkits::Color(
      static_cast<float>((rgb >> 16) & 0xFFu) / 255.0f,
      static_cast<float>((rgb >> 8) & 0xFFu) / 255.0f,
      static_cast<float>(rgb & 0xFFu) / 255.0f,
      alpha);
}

namespace {

const std::vector<ColorTheme> &all_frame_themes() {
  static const std::vector<ColorTheme> themes = {
      {"teal", "Teal", hex_color(0x14b8a6), hex_color(0xccfbf1), hex_color(0x14b8a6, 0.065f),
       hex_color(0x14b8a6, 0.16f), hex_color(0x0f766e)},
      {"blue", "Blue", hex_color(0x3b82f6), hex_color(0xdbeafe), hex_color(0x3b82f6, 0.065f),
       hex_color(0x3b82f6, 0.16f), hex_color(0x1d4ed8)},
      {"violet", "Violet", hex_color(0x8b5cf6), hex_color(0xede9fe), hex_color(0x8b5cf6, 0.065f),
       hex_color(0x8b5cf6, 0.16f), hex_color(0x6d28d9)},
      {"emerald", "Emerald", hex_color(0x10b981), hex_color(0xd1fae5), hex_color(0x10b981, 0.065f),
       hex_color(0x10b981, 0.16f), hex_color(0x047857)},
      {"amber", "Amber", hex_color(0xf59e0b), hex_color(0xfef3c7), hex_color(0xf59e0b, 0.07f),
       hex_color(0xf59e0b, 0.17f), hex_color(0xb45309)},
      {"slate", "Slate", hex_color(0x64748b), hex_color(0xf1f5f9), hex_color(0x64748b, 0.065f),
       hex_color(0x64748b, 0.16f), hex_color(0x334155)},
  };
  return themes;
}

const std::vector<ColorTheme> &all_shape_themes() {
  static const std::vector<ColorTheme> themes = {
      {"amber", "Amber", hex_color(0xf59e0b), hex_color(0xfef3c7), hex_color(0xf59e0b, 0.11f),
       hex_color(0xfde68a), hex_color(0x92400e)},
      {"blue", "Blue", hex_color(0x3b82f6), hex_color(0xdbeafe), hex_color(0x3b82f6, 0.09f),
       hex_color(0xbfdbfe), hex_color(0x1e40af)},
      {"teal", "Teal", hex_color(0x14b8a6), hex_color(0xccfbf1), hex_color(0x14b8a6, 0.09f),
       hex_color(0x99f6e4), hex_color(0x115e59)},
      {"violet", "Violet", hex_color(0x8b5cf6), hex_color(0xede9fe), hex_color(0x8b5cf6, 0.09f),
       hex_color(0xddd6fe), hex_color(0x5b21b6)},
      {"emerald", "Emerald", hex_color(0x10b981), hex_color(0xd1fae5), hex_color(0x10b981, 0.09f),
       hex_color(0xa7f3d0), hex_color(0x065f46)},
      {"rose", "Rose", hex_color(0xf43f5e), hex_color(0xffe4e6), hex_color(0xf43f5e, 0.09f),
       hex_color(0xfecdd3), hex_color(0x9f1239)},
      {"slate", "Slate", hex_color(0x64748b), hex_color(0xf1f5f9), hex_color(0x64748b, 0.08f),
       hex_color(0xe2e8f0), hex_color(0x334155)},
  };
  return themes;
}

std::string join_strings(const std::vector<std::string> &items, const char *sep) {
  std::string out;
  for (std::size_t i = 0; i < items.size(); ++i) {
    if (i > 0) out += sep;
    out += items[i];
  }
  return out;
}

const PortDef *find_port(const std::vector<PortDef> &ports, const std::string &id) {
  const auto it = std::find_if(ports.begin(), ports.end(),
                               [&](const PortDef &port) { return port.id == id; });
  return it == ports.end() ? nullptr : &*it;
}

bool reaches_node(const std::vector<FlowEdge> &edges, const std::string &start,
                  const std::string &target) {
  std::vector<std::string> pending{start};
  std::unordered_set<std::string> visited;
  while (!pending.empty()) {
    auto current = std::move(pending.back());
    pending.pop_back();
    if (current == target) return true;
    if (!visited.insert(current).second) continue;
    for (const auto &edge : edges) {
      if (edge.from_node == current) pending.push_back(edge.to_node);
    }
  }
  return false;
}

bool frame_contains_node(const GroupFrame &frame, const FlowNode &node) {
  const float cx = node.x + PipelineState::kNodeWidth * 0.5f;
  const float cy = node.y + 65.0f;
  return cx >= frame.x && cx <= frame.x + frame.w && cy >= frame.y && cy <= frame.y + frame.h;
}

PrivacyMask make_privacy_mask(const NodeParams &params) {
  const int block_size = std::clamp(params.mosaic_size, 6, 28);
  if (params.privacy_region == "left-lane") return {0.08f, 0.44f, 0.28f, 0.32f, block_size};
  if (params.privacy_region == "right-gate") return {0.62f, 0.36f, 0.28f, 0.32f, block_size};
  return {0.33f, 0.36f, 0.34f, 0.28f, block_size};
}

std::string privacy_filter(const PrivacyMask &mask, std::size_t index) {
  const std::string suffix = std::to_string(index) + "]";
  const std::string base = "[base" + suffix;
  const std::string roi = "[roi" + suffix;
  const std::string mosaic = "[mosaic" + suffix;
  const std::string x = std::to_string(mask.x);
  const std::string y = std::to_string(mask.y);
  const std::string size = std::to_string(mask.block_size);
  return "split" + base + roi + ";" + roi +
         "crop=w=iw*" + std::to_string(mask.width) + ":h=ih*" + std::to_string(mask.height) +
         ":x=iw*" + x + ":y=ih*" + y + ",pixelize=w=" + size + ":h=" + size +
         mosaic + ";" + base + mosaic + "overlay=x=main_w*" + x + ":y=main_h*" + y;
}

std::string escape_filter_option(const std::string &value) {
  // Escape the option value, then escape that result for the enclosing filtergraph.
  const auto escape = [](const std::string &text, const std::string &special) {
    std::string result;
    for (const char c : text) {
      if (special.find(c) != std::string::npos) result += '\\';
      result += c;
    }
    return result;
  };
  return escape(escape(value, "\\': \t\r\n"), "\\'[],;");
}

std::string shell_arg(const std::string &value) {
  std::string quoted = "'";
  for (const char c : value) {
    if (c == '\'') quoted += "'\\''";
    else quoted += c;
  }
  return quoted + "'";
}

std::string compile_publish_command(const StreamContext &ctx) {
  if (ctx.active_processors.empty()) return {};
  std::ostringstream out;
  out << "ffmpeg -rtsp_transport tcp -i " << shell_arg("rtsp://127.0.0.1:554/live/" + ctx.base_stream_id)
      << " -map 0:v:0 -map '0:a?'";
  if (!ctx.ffmpeg_video_filters.empty()) {
    out << " -vf " << shell_arg(join_strings(ctx.ffmpeg_video_filters, ","));
  }
  if (!ctx.ffmpeg_audio_filters.empty()) {
    out << " -af " << shell_arg(join_strings(ctx.ffmpeg_audio_filters, ","));
  }
  out << " -c:v " << (ctx.codec == "H.265" ? "libx265" : "libx264")
      << " -preset veryfast -b:v " << ctx.bitrate_kbps
      << "k -c:a aac -f flv " << shell_arg("rtmp://127.0.0.1:1935/" + ctx.derived_stream_id);
  return out.str();
}

std::string stream_endpoint(const FlowNode &node, const StreamContext &ctx) {
  if (ctx.derived_stream_id.empty()) return {};
  if (node.subtype == "out_webrtc") return "webrtc://127.0.0.1:" + std::to_string(node.params.ice_port) + "/" + ctx.derived_stream_id;
  if (node.subtype == "out_hls") return "http://127.0.0.1:80/" + ctx.derived_stream_id + "/hls.m3u8";
  if (node.subtype == "out_record") return "/data/zlm/record/" + ctx.derived_stream_id + "/";
  if (node.subtype == "out_rtmp_cdn") {
    const auto &url = node.params.cdn_url;
    return url.empty() ? std::string{} : url + (url.back() == '/' ? "" : "/") + ctx.base_stream_id;
  }
  if (node.subtype == "src_rtmp") return "rtmp://127.0.0.1:1935/" + ctx.derived_stream_id;
  if (node.subtype == "src_srt") return "srt://127.0.0.1:9000?streamid=#!::r=" + ctx.derived_stream_id + ",m=publish";
  return "rtsp://127.0.0.1:554/" + ctx.derived_stream_id;
}

json node_settings(const FlowNode &node) {
  const auto &p = node.params;
  if (node.category == NodeCategory::Source) {
    json settings = {{"streamId", p.stream_id}, {"fps", p.fps}, {"bitrateKbps", p.bitrate_kbps},
                     {"scene", p.scene}};
    if (node.subtype == "src_gb") {
      settings["deviceId"] = p.device_id;
      settings["transport"] = p.transport;
    }
    if (node.subtype == "src_srt") settings["latencyMs"] = p.srt_latency_ms;
    return settings;
  }
  if (node.category == NodeCategory::Router) {
    return {{"hookUrl", p.hook_url}, {"gopCache", p.gop_cache}, {"routes", json::Object(node.router_routes.begin(), node.router_routes.end())}};
  }
  if (node.subtype == "app_ai") {
    return {{"model", p.ai_model}, {"confidence", p.ai_conf}, {"drawBoxes", p.ai_draw_boxes},
            {"classes", p.ai_classes}};
  }
  if (node.subtype == "app_osd") {
    return {{"text", p.osd_text}, {"position", p.osd_position}, {"timestamp", p.osd_timestamp}};
  }
  if (node.subtype == "app_transcode") {
    return {{"codec", p.codec}, {"resolution", p.resolution}, {"bitrateKbps", p.bitrate_kbps}};
  }
  if (node.subtype == "app_filter") {
    return {{"filter", p.filter}, {"zoomCrop", p.zoom_crop}, {"audioGainDb", p.audio_gain_db}};
  }
  if (node.subtype == "app_privacy") {
    return {{"region", p.privacy_region}, {"mosaicSize", p.mosaic_size}, {"label", p.mask_label}};
  }
  if (node.subtype == "out_webrtc") return {{"icePort", p.ice_port}};
  if (node.subtype == "out_hls") return {{"segmentSeconds", p.hls_segment_sec}};
  if (node.subtype == "out_record") {
    return {{"segmentMinutes", p.segment_minutes}, {"retentionDays", p.retention_days}};
  }
  if (node.subtype == "out_rtmp_cdn") return {{"cdnUrl", p.cdn_url}};
  return json::object();
}

std::string compile_sink(const FlowNode &node, const StreamContext &ctx) {
  const auto endpoint = stream_endpoint(node, ctx);
  std::string output = "# " + node.subtype + " " + json(endpoint).dump() + " " + node_settings(node).dump();
  if (node.subtype == "out_rtmp_cdn" && !endpoint.empty()) {
    output += "\nffmpeg -rtsp_transport tcp -i " + shell_arg("rtsp://127.0.0.1:554/" + ctx.derived_stream_id) +
              " -c copy -f flv " + shell_arg(endpoint);
  }
  return output;
}

} // namespace

const ColorTheme &frame_theme(const std::string &key) {
  for (const auto &t : all_frame_themes()) {
    if (t.key == key) return t;
  }
  return all_frame_themes().front();
}

const ColorTheme &shape_theme(const std::string &key) {
  for (const auto &t : all_shape_themes()) {
    if (t.key == key) return t;
  }
  return all_shape_themes().front();
}

const std::vector<std::string> &frame_theme_keys() {
  static const std::vector<std::string> keys = {"teal", "blue", "violet", "emerald", "amber", "slate"};
  return keys;
}

const std::vector<std::string> &shape_theme_keys() {
  static const std::vector<std::string> keys = {"amber", "blue", "teal", "violet", "emerald", "rose", "slate"};
  return keys;
}

const std::vector<PaletteEntry> &palette_nodes() {
  static const std::vector<PaletteEntry> entries = {
      {"src_rtmp", "source", "RTMP", hex_color(0x3b82f6),
       {"RTMP 推流接入", "RTMP Push Ingest"}, {":1935 直播编码器推流", ":1935 Live Encoder Ingest"}},
      {"src_rtsp", "source", "RTSP", hex_color(0x10b981),
       {"RTSP 拉流源", "RTSP Pull Proxy"}, {":554 IPC 摄像机拉流", ":554 IPC Camera Pull"}},
      {"src_gb", "source", "GB28181", hex_color(0xeab308),
       {"GB/T28181 国标接入", "GB/T28181 Ingest"}, {"SIP 信令 + RTP 媒体流", "SIP + RTP 20000-20100"}},
      {"src_srt", "source", "SRT", hex_color(0x06b6d4),
       {"SRT 低延迟源", "SRT Low-Latency"}, {":9000 抗弱网传输接入", ":9000 Reliable UDP Stream"}},
      {"core_gateway", "router", "CORE", hex_color(0x8b5cf6),
       {"ZLMediaKit + GOWVP", "ZLM + GOWVP Router"}, {"多协议互转与 Hook 总线", "Protocol Mux & Hook Hub"}},
      {"app_ai", "app", "AI", hex_color(0x8b5cf6),
       {"AI 视觉检测 (YOLOv8)", "AI Vision (YOLOv8)"}, {"实时人车检测与画框叠加", "ONNX Object Detection"}},
      {"app_osd", "app", "OSD", hex_color(0x0d9488),
       {"OSD 动态水印叠加", "OSD Watermark"}, {"通道名称与毫秒时间戳", "Text & Clock Overlay"}},
      {"app_transcode", "app", "FFMPEG", hex_color(0x0ea5e9),
       {"FFmpeg 转码与缩放", "FFmpeg Transcode"}, {"H.264/H.265 分辨率控制", "Codec, Scale & Bitrate"}},
      {"app_filter", "app", "FILTER", hex_color(0x14b8a6),
       {"画面滤镜与音频增益", "Filter & Audio Gain"}, {"色彩增强、裁剪与音量 dB", "Color, Crop & Audio dB"}},
      {"app_privacy", "app", "MASK", hex_color(0xec4899),
       {"ROI 隐私打码脱敏", "ROI Privacy Mosaic"}, {"敏感区域实时马赛克", "Sensitive Region Blur"}},
      {"out_webrtc", "output", "WEBRTC", hex_color(0xf97316),
       {"WebRTC 超低延迟播放", "WebRTC Sink"}, {":8000 UDP 毫秒级预览", ":8000 UDP Sub-second Play"}},
      {"out_hls", "output", "CDN", hex_color(0xf59e0b),
       {"HLS / HTTP-FLV 分发", "HLS / HTTP-FLV"}, {":80 全终端网页拉流", ":80 Web & Mobile Stream"}},
      {"out_record", "output", "REC", hex_color(0xea580c),
       {"云端 NVR MP4 录像", "Cloud NVR Archive"}, {"分片录制与循环存储", "Segmented MP4 Storage"}},
      {"out_rtmp_cdn", "output", "PUSH", hex_color(0xe11d48),
       {"RTMP CDN 转推", "RTMP CDN Relay"}, {"第三方公有云边缘转推", "Relay to Cloud Edge CDN"}},
  };
  return entries;
}

const std::vector<PaletteEntry> &palette_frameworks() {
  static const std::vector<PaletteEntry> entries = {
      {"fw_blank", "frame", "CONTAINER", hex_color(0x64748b),
       {"空白分组框架", "Blank Stage Container"}, {"自由缩放与整体拖拽内部节点", "Resizable group container"}},
      {"fw_gb_ai_security", "frame", "5 NODES", hex_color(0x8b5cf6),
       {"国标 AI 安防识别框架", "GB28181 AI Security"}, {"GB28181 -> YOLOv8 + OSD -> WebRTC & NVR", "GB28181 -> YOLOv8 + OSD -> WebRTC & NVR"}},
      {"fw_live_abr_cdn", "frame", "5 NODES", hex_color(0x0ea5e9),
       {"直播多码率转码分发框架", "Live ABR & CDN Frame"}, {"RTMP -> Transcode + OSD -> HLS & CDN", "RTMP -> Transcode + OSD -> HLS & CDN"}},
      {"fw_rtsp_privacy_archive", "frame", "4 NODES", hex_color(0xec4899),
       {"拉流脱敏归档框架", "RTSP Privacy Archive"}, {"RTSP -> ROI Mask + Filter -> MP4 NVR", "RTSP -> ROI Mask + Filter -> MP4 NVR"}},
  };
  return entries;
}

const std::vector<PaletteEntry> &palette_shapes() {
  static const std::vector<PaletteEntry> entries = {
      {"note_sticky", "note", "NOTE", hex_color(0xf59e0b),
       {"便签注释 (Sticky)", "Sticky Note"}, {"记录端口策略与运维备忘", "Operational notes & reminders"}},
      {"note_callout", "note", "CALLOUT", hex_color(0x2563eb),
       {"架构说明卡 (Callout)", "Architecture Callout"}, {"SLA 指标、带宽或防火墙提示", "SLA & firewall callout"}},
      {"note_text", "note", "TEXT", hex_color(0x334155),
       {"纯文本标题标注", "Text Heading Label"}, {"无边框分区标题或网段标签", "Clean typography zone label"}},
      {"shape_zone", "shape", "ZONE", hex_color(0x3b82f6),
       {"虚线网络分区框", "Subnet / DMZ Zone"}, {"公安专网、DMZ 隔离区边界", "Dashed subnet boundary"}},
      {"shape_rect", "shape", "RECT", hex_color(0x0d9488),
       {"矩形模块框", "Rectangle Block"}, {"外部系统或微服务框图", "Standard module rectangle"}},
      {"shape_diamond", "shape", "LOGIC", hex_color(0x8b5cf6),
       {"菱形路由判定框", "Decision Diamond"}, {"码率分流或鉴权条件判定", "Conditional branch check"}},
      {"shape_cylinder", "shape", "STORAGE", hex_color(0x10b981),
       {"存储圆柱体 (DB/NAS)", "Storage / DB Block"}, {"MinIO 对象存储或磁盘阵列", "Database, Redis or OSS"}},
      {"shape_cloud", "shape", "CLOUD", hex_color(0x0ea5e9),
       {"云端/公网边界", "Public Cloud"}, {"公有云 CDN 或跨网云网关", "Internet or CDN cloud"}},
      {"shape_pill", "shape", "PILL", hex_color(0xf43f5e),
       {"胶囊终端标签", "Capsule Terminal"}, {"客户端 App 或大屏终端", "Rounded pill terminal"}},
  };
  return entries;
}

PipelineState::PipelineState() { load_preset("default"); }

void PipelineState::load_preset(const std::string &preset_id) {
  frames.clear();
  shapes.clear();
  nodes.clear();
  edges.clear();
  clear_selection();
  undo_snapshot.reset();
  toast_has_undo = false;
  dirty = false;

  if (preset_id == "blank") {
    project_name_zh = "新建空白编排工程";
    project_name_en = "Blank Pipeline Project";
    auto core = make_node_from_template("core_gateway", 392.0f, 170.0f);
    core.locked = true;
    nodes.push_back(std::move(core));
    show_toast(lang == Lang::Zh ? "已创建空白工程" : "Created blank pipeline");
    return;
  }

  if (preset_id == "gb_security") {
    project_name_zh = "GB/T28181 国标安防 AI 脱敏巡检工程";
    project_name_en = "GB/T28181 AI Security & Privacy Pipeline";
    frames.push_back({"frame_gb_ai",
                      {"国标视频 AI 分析与隐私脱敏流水线", "GB28181 AI & Privacy Pipeline"},
                      {"串联 YOLOv8 推理 -> ROI 车牌打码 -> OSD 台标叠加", "YOLOv8 -> ROI Mosaic -> OSD"},
                      "violet", false, 734.0f, 38.0f, 320.0f, 620.0f});
    auto s1 = make_node_from_template("src_gb", 46.0f, 110.0f);
    s1.id = "gb_src_1";
    s1.title = {"东门国标球机 #01", "East Gate GB PTZ #01"};
    auto s2 = make_node_from_template("src_gb", 46.0f, 330.0f);
    s2.id = "gb_src_2";
    s2.title = {"周界红外枪机 #02", "Perimeter GB Bullet #02"};
    s2.params.device_id = "34020000001320000002";
    auto core = make_node_from_template("core_gateway", 392.0f, 170.0f);
    core.id = "zlm_core_1";
    core.locked = true;
    core.in_ports = {{"in_rtp", "RTP Camera #01", s1.accent},
                     {"in_rtp_2", "RTP Camera #02", s2.accent}};
    core.router_routes = {{"out_bus_1", "in_rtp"}, {"out_bus_2", "in_rtp_2"}};
    auto ai = make_node_from_template("app_ai", 762.0f, 86.0f);
    ai.id = "app_ai_1";
    auto mask = make_node_from_template("app_privacy", 762.0f, 275.0f);
    mask.id = "app_mask_1";
    auto osd = make_node_from_template("app_osd", 762.0f, 455.0f);
    osd.id = "app_osd_1";
    osd.params.osd_text = "GB28181-AI-SEC";
    auto rtc = make_node_from_template("out_webrtc", 1152.0f, 140.0f);
    rtc.id = "out_rtc_1";
    auto rec = make_node_from_template("out_record", 1152.0f, 360.0f);
    rec.id = "out_rec_1";
    nodes = {s1, s2, core, ai, mask, osd, rtc, rec};
    edges = {
        {"eg1", s1.id, "out_rtp", core.id, "in_rtp", hex_color(0xeab308)},
        {"eg2", s2.id, "out_rtp", core.id, "in_rtp_2", hex_color(0xeab308)},
        {"eg3", core.id, "out_bus_1", ai.id, "in_v", hex_color(0x8b5cf6)},
        {"eg4", ai.id, "out_v", mask.id, "in_v", hex_color(0xec4899)},
        {"eg5", mask.id, "out_v", osd.id, "in_v", hex_color(0x0d9488)},
        {"eg6", osd.id, "out_v", rtc.id, "in_sink", hex_color(0xf97316)},
        {"eg7", osd.id, "out_v", rec.id, "in_sink", hex_color(0xea580c)},
    };
    show_toast(lang == Lang::Zh ? "已加载国标安防 AI 模板" : "Loaded GB/T28181 AI Security template");
    return;
  }

  if (preset_id == "live_abr") {
    project_name_zh = "直播多码率转码与公有云 CDN 分发工程";
    project_name_en = "Live ABR Transcode & Cloud CDN Pipeline";
    frames.push_back({"frame_abr",
                      {"直播转码与多码率分发框架", "Live ABR & CDN Processing Frame"},
                      {"RTMP/SRT 双源 -> FFmpeg 720p 转码 + OSD -> HLS & RTMP CDN", "RTMP/SRT -> Transcode + OSD -> HLS & CDN"},
                      "blue", false, 734.0f, 44.0f, 320.0f, 540.0f});
    auto s1 = make_node_from_template("src_rtmp", 46.0f, 110.0f);
    s1.id = "abr_rtmp";
    auto s2 = make_node_from_template("src_srt", 46.0f, 330.0f);
    s2.id = "abr_srt";
    auto core = make_node_from_template("core_gateway", 392.0f, 180.0f);
    core.id = "zlm_core_1";
    core.locked = true;
    core.router_routes = {{"out_bus_1", "in_srt"}, {"out_bus_2", "in_rtmp"}};
    auto tr = make_node_from_template("app_transcode", 762.0f, 96.0f);
    tr.id = "abr_trans";
    auto osd = make_node_from_template("app_osd", 762.0f, 320.0f);
    osd.id = "abr_osd";
    osd.params.osd_text = "LIVE-HD-CDN";
    auto hls = make_node_from_template("out_hls", 1152.0f, 130.0f);
    hls.id = "abr_hls";
    auto cdn = make_node_from_template("out_rtmp_cdn", 1152.0f, 340.0f);
    cdn.id = "abr_cdn";
    nodes = {s1, s2, core, tr, osd, hls, cdn};
    edges = {
        {"ea1", s1.id, "out_main", core.id, "in_rtmp", hex_color(0x3b82f6)},
        {"ea2", s2.id, "out_main", core.id, "in_srt", hex_color(0x06b6d4)},
        {"ea3", core.id, "out_bus_1", tr.id, "in_v", hex_color(0x0ea5e9)},
        {"ea4", tr.id, "out_v", osd.id, "in_v", hex_color(0x0d9488)},
        {"ea5", osd.id, "out_v", hls.id, "in_sink", hex_color(0xf59e0b)},
        {"ea6", osd.id, "out_v", cdn.id, "in_sink", hex_color(0xe11d48)},
    };
    show_toast(lang == Lang::Zh ? "已加载直播 ABR 分发模板" : "Loaded Live ABR CDN template");
    return;
  }

  // Default multi-protocol media pipeline matching streamflow_media_pipeline_canvas.html
  project_name_zh = "默认多协议流媒体工程";
  project_name_en = "Default Multi-Protocol Pipeline";

  shapes.push_back({"shape_zone_ingest", "shape_zone", 24.0f, 44.0f, 308.0f, 610.0f,
                    "blue", true, false,
                    {"前端设备接入网段 (VLAN 10)", "Camera Ingest Subnet (VLAN 10)"},
                    {"开放 TCP/UDP :1935, :554, :20000-20100", "Open Ports :1935, :554, :20000-20100"}});
  shapes.push_back({"note_sticky_guide", "note_sticky", 372.0f, 505.0f, 308.0f, 150.0f,
                    "amber", false, true,
                    {"架构师便签 (点击右侧可编辑)", "Architect Note (Click to inspect)"},
                    {"1. 切左下角「框选」或 Shift+拖拽可多选成组 (Ctrl+G)\n2. WebRTC 仅支持 H.264，转码切 H.265 自动冲突预警",
                     "1. Use Select mode or Shift+Drag to box-select & Group\n2. WebRTC needs H.264; H.265 triggers conflict alert"}});

  frames.push_back({"frame_default_apps",
                    {"流媒体 AI 与转码处理框架", "AI Vision & Transcode Stage Frame"},
                    {"串联与并联流媒体算子处理区，拖动标题栏可整体移动内部节点",
                     "Drag frame header to move all enclosed processors together"},
                    "teal", false, 734.0f, 44.0f, 320.0f, 690.0f});

  {
    FlowNode n;
    n.id = "src_rtmp_1";
    n.category = NodeCategory::Source;
    n.subtype = "src_rtmp";
    n.x = 46.0f; n.y = 70.0f;
    n.title = {"RTMP 推流", "RTMP Push Ingest"};
    n.subtitle = {":1935 · live/cam01", ":1935 · live/cam01"};
    n.stream_key = "cam01";
    n.badge = "RTMP";
    n.accent = hex_color(0x3b82f6);
    n.out_ports = {{"out_main", "RTMP :1935 (live/cam01)", hex_color(0x3b82f6)}};
    n.params.stream_id = "cam01";
    n.params.fps = 30;
    n.params.bitrate_kbps = 4000;
    n.params.scene = "road";
    nodes.push_back(std::move(n));
  }
  {
    FlowNode n;
    n.id = "src_rtsp_1";
    n.category = NodeCategory::Source;
    n.subtype = "src_rtsp";
    n.x = 46.0f; n.y = 270.0f;
    n.title = {"RTSP 拉流代理", "RTSP Pull Proxy"};
    n.subtitle = {":554 · 东门车牌枪机", ":554 · East Gate IPC"};
    n.stream_key = "ipc_east";
    n.badge = "RTSP";
    n.accent = hex_color(0x10b981);
    n.out_ports = {{"out_main", "RTSP :554 (live/ipc_east)", hex_color(0x10b981)}};
    n.params.stream_id = "ipc_east";
    n.params.fps = 25;
    n.params.bitrate_kbps = 3500;
    n.params.scene = "road";
    nodes.push_back(std::move(n));
  }
  {
    FlowNode n;
    n.id = "src_gb_1";
    n.category = NodeCategory::Source;
    n.subtype = "src_gb";
    n.x = 46.0f; n.y = 480.0f;
    n.title = {"GB/T28181 国标设备", "GB/T28181 Device"};
    n.subtitle = {"34020000001320000001", "34020000001320000001"};
    n.stream_key = "gb_0001";
    n.badge = "GB28181";
    n.accent = hex_color(0xeab308);
    n.out_ports = {{"out_rtp", "RTP :20000-20100 (UDP/TCP)", hex_color(0xeab308)}};
    n.params.stream_id = "gb_0001";
    n.params.device_id = "34020000001320000001";
    n.params.fps = 25;
    n.params.bitrate_kbps = 3000;
    n.params.scene = "warehouse";
    nodes.push_back(std::move(n));
  }
  {
    FlowNode n;
    n.id = "zlm_core_1";
    n.category = NodeCategory::Router;
    n.subtype = "zlm_core";
    n.locked = true;
    n.x = 392.0f; n.y = 170.0f;
    n.title = {"ZLMediaKit + GOWVP", "ZLMediaKit + GOWVP"};
    n.subtitle = {"流媒体核心路由与国标信令网关", "Media Router & GB Signaling Hub"};
    n.badge = "CORE";
    n.accent = hex_color(0x8b5cf6);
    n.in_ports = {
        {"in_rtmp", "RTMP :1935", hex_color(0x3b82f6)},
        {"in_rtsp", "RTSP :554", hex_color(0x10b981)},
        {"in_rtp", "RTP :20000-20100", hex_color(0xeab308)},
    };
    n.out_ports = {
        {"out_bus_1", "主干流总线 A (Bus-A)", hex_color(0x8b5cf6)},
        {"out_bus_2", "分发流总线 B (Bus-B)", hex_color(0x0d9488)},
        {"out_http", "GOWVP Hook :15123", hex_color(0xf97316)},
    };
    n.router_routes = {{"out_bus_1", "in_rtmp"}, {"out_bus_2", "in_rtsp"}};
    nodes.push_back(std::move(n));
  }
  {
    FlowNode n;
    n.id = "app_ai_1";
    n.category = NodeCategory::App;
    n.subtype = "app_ai";
    n.x = 762.0f; n.y = 92.0f;
    n.title = {"AI 视觉检测 (YOLOv8)", "AI Vision (YOLOv8)"};
    n.subtitle = {"实时人车目标识别与画框", "Real-time Object Detection"};
    n.badge = "AI";
    n.latency_ms = 14;
    n.accent = hex_color(0x8b5cf6);
    n.in_ports = {{"in_v", "原始视频帧输入", hex_color(0x8b5cf6)}};
    n.out_ports = {{"out_v", "AI 标注流 +SEI 元数据", hex_color(0x8b5cf6)}};
    n.params.ai_model = "yolov8n.onnx";
    n.params.ai_conf = 0.45f;
    n.params.ai_draw_boxes = true;
    nodes.push_back(std::move(n));
  }
  {
    FlowNode n;
    n.id = "app_osd_2";
    n.category = NodeCategory::App;
    n.subtype = "app_osd";
    n.x = 762.0f; n.y = 315.0f;
    n.title = {"OSD 动态水印叠加", "OSD Dynamic Watermark"};
    n.subtitle = {"通道名称与实时时间戳", "Channel Title & Live Clock"};
    n.badge = "OSD";
    n.latency_ms = 4;
    n.accent = hex_color(0x0d9488);
    n.in_ports = {{"in_v", "上游视频流输入", hex_color(0x0d9488)}};
    n.out_ports = {{"out_v", "水印合成视频输出", hex_color(0x0d9488)}};
    n.params.osd_text = "东门主干道-CAM01";
    n.params.osd_position = "top-right";
    n.params.osd_timestamp = true;
    nodes.push_back(std::move(n));
  }
  {
    FlowNode n;
    n.id = "app_transcode_1";
    n.category = NodeCategory::App;
    n.subtype = "app_transcode";
    n.x = 762.0f; n.y = 525.0f;
    n.title = {"FFmpeg 转码与缩放", "FFmpeg Transcode & Scale"};
    n.subtitle = {"编码格式转换与多码率控制", "Codec & Resolution Control"};
    n.badge = "FFMPEG";
    n.latency_ms = 22;
    n.accent = hex_color(0x0ea5e9);
    n.in_ports = {{"in_v", "原始流拉取输入", hex_color(0x0ea5e9)}};
    n.out_ports = {{"out_v", "重编码压缩流输出", hex_color(0x0ea5e9)}};
    n.params.codec = "H.264";
    n.params.resolution = "1280x720";
    n.params.bitrate_kbps = 2000;
    nodes.push_back(std::move(n));
  }
  {
    FlowNode n;
    n.id = "out_webrtc_1";
    n.category = NodeCategory::Output;
    n.subtype = "out_webrtc";
    n.x = 1152.0f; n.y = 120.0f;
    n.title = {"WebRTC 超低延迟播放", "WebRTC Low-Latency Sink"};
    n.subtitle = {"UDP :8000 · 毫秒级监控大屏", "UDP :8000 · Sub-second Play"};
    n.badge = "WEBRTC";
    n.accent = hex_color(0xf97316);
    n.in_ports = {{"in_sink", "WebRTC 播放订阅输入", hex_color(0xf97316)}};
    nodes.push_back(std::move(n));
  }
  {
    FlowNode n;
    n.id = "out_hls_1";
    n.category = NodeCategory::Output;
    n.subtype = "out_hls";
    n.x = 1152.0f; n.y = 330.0f;
    n.title = {"HLS / HTTP-FLV 分发", "HLS / HTTP-FLV Sink"};
    n.subtitle = {"HTTP :80 · Web 与移动端拉流", "HTTP :80 · Web & Mobile Stream"};
    n.badge = "CDN";
    n.accent = hex_color(0xf59e0b);
    n.in_ports = {{"in_sink", "HTTP-FLV / M3U8 切片输入", hex_color(0xf59e0b)}};
    nodes.push_back(std::move(n));
  }
  {
    FlowNode n;
    n.id = "out_record_1";
    n.category = NodeCategory::Output;
    n.subtype = "out_record";
    n.x = 1152.0f; n.y = 530.0f;
    n.title = {"云端 NVR MP4 录像", "Cloud NVR MP4 Archive"};
    n.subtitle = {"分片归档 · 30天循环留存", "Segmented MP4 · 30d Retention"};
    n.badge = "REC";
    n.accent = hex_color(0xea580c);
    n.in_ports = {{"in_sink", "MP4 录制写入通道", hex_color(0xea580c)}};
    nodes.push_back(std::move(n));
  }

  edges = {
      {"e1", "src_rtmp_1", "out_main", "zlm_core_1", "in_rtmp", hex_color(0x3b82f6)},
      {"e2", "src_rtsp_1", "out_main", "zlm_core_1", "in_rtsp", hex_color(0x10b981)},
      {"e3", "src_gb_1", "out_rtp", "zlm_core_1", "in_rtp", hex_color(0xeab308)},
      {"e4", "zlm_core_1", "out_bus_1", "app_ai_1", "in_v", hex_color(0x8b5cf6)},
      {"e5", "app_ai_1", "out_v", "app_osd_2", "in_v", hex_color(0x0d9488)},
      {"e6", "zlm_core_1", "out_bus_2", "app_transcode_1", "in_v", hex_color(0x0ea5e9)},
      {"e7", "app_osd_2", "out_v", "out_webrtc_1", "in_sink", hex_color(0xf97316)},
      {"e8", "app_transcode_1", "out_v", "out_hls_1", "in_sink", hex_color(0xf59e0b)},
      {"e9", "app_transcode_1", "out_v", "out_record_1", "in_sink", hex_color(0xea580c)},
  };
}

FlowNode *PipelineState::find_node(const std::string &id) {
  for (auto &n : nodes) if (n.id == id) return &n;
  return nullptr;
}
const FlowNode *PipelineState::find_node(const std::string &id) const {
  for (const auto &n : nodes) if (n.id == id) return &n;
  return nullptr;
}
GroupFrame *PipelineState::find_frame(const std::string &id) {
  for (auto &f : frames) if (f.id == id) return &f;
  return nullptr;
}
const GroupFrame *PipelineState::find_frame(const std::string &id) const {
  for (const auto &f : frames) if (f.id == id) return &f;
  return nullptr;
}
CanvasShape *PipelineState::find_shape(const std::string &id) {
  for (auto &s : shapes) if (s.id == id) return &s;
  return nullptr;
}
const CanvasShape *PipelineState::find_shape(const std::string &id) const {
  for (const auto &s : shapes) if (s.id == id) return &s;
  return nullptr;
}

float PipelineState::estimate_node_height(const FlowNode &node) {
  const std::size_t port_rows = std::max<std::size_t>({node.in_ports.size(), node.out_ports.size(), 1});
  return 94.0f + static_cast<float>(port_rows) * 28.0f;
}

void PipelineState::port_world_pos(const FlowNode &node, bool is_output, std::size_t index,
                                   float &out_x, float &out_y) {
  out_x = is_output ? (node.x + kNodeWidth) : node.x;
  out_y = node.y + 84.0f + static_cast<float>(index) * 28.0f;
}

FlowNode PipelineState::make_node_from_template(const std::string &tpl_key, float x, float y) {
  const std::uint64_t uid = next_uid++;
  const std::string suid = std::to_string(uid);
  FlowNode n;
  n.id = "n_" + suid;
  n.x = std::round(x);
  n.y = std::round(y);
  n.subtype = tpl_key;

  if (tpl_key == "src_rtmp") {
    n.category = NodeCategory::Source;
    n.title = {"RTMP 推流 #" + suid, "RTMP Push #" + suid};
    n.subtitle = {":1935 · live/rtmp_" + suid, ":1935 · live/rtmp_" + suid};
    n.stream_key = "rtmp_" + suid;
    n.badge = "RTMP";
    n.accent = hex_color(0x3b82f6);
    n.out_ports = {{"out_main", "RTMP :1935 (rtmp_" + suid + ")", n.accent}};
    n.params.stream_id = n.stream_key;
    n.params.fps = 30;
    n.params.bitrate_kbps = 4000;
  } else if (tpl_key == "src_rtsp") {
    n.category = NodeCategory::Source;
    n.title = {"RTSP 拉流源 #" + suid, "RTSP Pull #" + suid};
    n.subtitle = {":554 · live/ipc_" + suid, ":554 · live/ipc_" + suid};
    n.stream_key = "ipc_" + suid;
    n.badge = "RTSP";
    n.accent = hex_color(0x10b981);
    n.out_ports = {{"out_main", "RTSP :554 (ipc_" + suid + ")", n.accent}};
    n.params.stream_id = n.stream_key;
  } else if (tpl_key == "src_gb") {
    n.category = NodeCategory::Source;
    n.title = {"GB/T28181 国标设备", "GB/T28181 Camera"};
    n.subtitle = {"3402000000132000" + suid, "3402000000132000" + suid};
    n.stream_key = "gb_" + suid;
    n.badge = "GB28181";
    n.accent = hex_color(0xeab308);
    n.out_ports = {{"out_rtp", "RTP :20000-20100", n.accent}};
    n.params.stream_id = n.stream_key;
    n.params.device_id = "3402000000132000" + suid;
    n.params.scene = "warehouse";
  } else if (tpl_key == "src_srt") {
    n.category = NodeCategory::Source;
    n.title = {"SRT 低延迟源 #" + suid, "SRT Low-Latency #" + suid};
    n.subtitle = {":9000 · live/srt_" + suid, ":9000 · live/srt_" + suid};
    n.stream_key = "srt_" + suid;
    n.badge = "SRT";
    n.accent = hex_color(0x06b6d4);
    n.out_ports = {{"out_main", "SRT :9000 (srt_" + suid + ")", n.accent}};
    n.params.stream_id = n.stream_key;
    n.params.fps = 30;
    n.params.bitrate_kbps = 4500;
  } else if (tpl_key == "core_gateway") {
    n.category = NodeCategory::Router;
    n.subtype = "zlm_core";
    n.title = {"ZLMediaKit + GOWVP #" + suid, "ZLM + GOWVP #" + suid};
    n.subtitle = {"多协议分发与 WebHook 路由", "Edge Media Router & Hook"};
    n.badge = "CORE";
    n.accent = hex_color(0x8b5cf6);
    n.in_ports = {{"in_rtmp", "RTMP/SRT 接入", hex_color(0x3b82f6)},
                  {"in_rtsp", "RTSP 接入", hex_color(0x10b981)},
                  {"in_rtp", "RTP 接入", hex_color(0xeab308)},
                  {"in_srt", "SRT 接入", hex_color(0x06b6d4)}};
    n.out_ports = {{"out_bus_1", "主媒体总线 (Bus-A)", hex_color(0x8b5cf6)},
                   {"out_bus_2", "副分发总线 (Bus-B)", hex_color(0x0d9488)}};
  } else if (tpl_key == "app_ai") {
    n.category = NodeCategory::App;
    n.title = {"AI 视觉检测 (YOLOv8)", "AI Vision (YOLOv8)"};
    n.subtitle = {"实时目标检测与框选叠加", "ONNX Object Detection"};
    n.badge = "AI";
    n.latency_ms = 14;
    n.accent = hex_color(0x8b5cf6);
    n.in_ports = {{"in_v", "视频帧输入", n.accent}};
    n.out_ports = {{"out_v", "AI 标注视频流输出", n.accent}};
  } else if (tpl_key == "app_osd") {
    n.category = NodeCategory::App;
    n.title = {"OSD 动态水印叠加", "OSD Dynamic Watermark"};
    n.subtitle = {"通道标题与毫秒时钟叠加", "Title & Timestamp Overlay"};
    n.badge = "OSD";
    n.latency_ms = 4;
    n.accent = hex_color(0x0d9488);
    n.in_ports = {{"in_v", "视频流输入", n.accent}};
    n.out_ports = {{"out_v", "水印合成输出", n.accent}};
    n.params.osd_text = "CAM-" + suid;
  } else if (tpl_key == "app_transcode") {
    n.category = NodeCategory::App;
    n.title = {"FFmpeg 转码与缩放", "FFmpeg Transcode & Scale"};
    n.subtitle = {"编码器与分辨率码率控制", "Codec, Scale & Bitrate"};
    n.badge = "FFMPEG";
    n.latency_ms = 22;
    n.accent = hex_color(0x0ea5e9);
    n.in_ports = {{"in_v", "原始流输入", n.accent}};
    n.out_ports = {{"out_v", "转码后媒体流输出", n.accent}};
    n.params.codec = "H.264";
    n.params.resolution = "1280x720";
    n.params.bitrate_kbps = 2000;
  } else if (tpl_key == "app_filter") {
    n.category = NodeCategory::App;
    n.title = {"画面滤镜与音频增益", "Video Filter & Audio Gain"};
    n.subtitle = {"色彩滤镜、裁剪与音量增益", "Color, Crop & Audio Gain"};
    n.badge = "FILTER";
    n.latency_ms = 5;
    n.accent = hex_color(0x14b8a6);
    n.in_ports = {{"in_v", "音视频流输入", n.accent}};
    n.out_ports = {{"out_v", "滤镜调音流输出", n.accent}};
    n.params.filter = "contrast";
    n.params.zoom_crop = 1.15f;
    n.params.audio_gain_db = 4;
  } else if (tpl_key == "app_privacy") {
    n.category = NodeCategory::App;
    n.title = {"ROI 隐私打码脱敏", "ROI Privacy Mosaic"};
    n.subtitle = {"敏感车牌/人脸区域实时打码", "Real-time Region Mosaic"};
    n.badge = "MASK";
    n.latency_ms = 6;
    n.accent = hex_color(0xec4899);
    n.in_ports = {{"in_v", "原始视频帧输入", n.accent}};
    n.out_ports = {{"out_v", "脱敏合规流输出", n.accent}};
  } else if (tpl_key == "out_webrtc") {
    n.category = NodeCategory::Output;
    n.title = {"WebRTC 超低延迟播放", "WebRTC Low-Latency Sink"};
    n.subtitle = {"UDP :8000 · 毫秒级预览", "UDP :8000 · Sub-second Play"};
    n.badge = "WEBRTC";
    n.accent = hex_color(0xf97316);
    n.in_ports = {{"in_sink", "WebRTC 订阅输入", n.accent}};
  } else if (tpl_key == "out_hls") {
    n.category = NodeCategory::Output;
    n.title = {"HLS / HTTP-FLV 分发", "HLS / HTTP-FLV Sink"};
    n.subtitle = {"HTTP :80 · 网页与移动端拉流", "HTTP :80 · Web & Mobile"};
    n.badge = "CDN";
    n.accent = hex_color(0xf59e0b);
    n.in_ports = {{"in_sink", "HTTP-FLV / HLS 输入", n.accent}};
  } else if (tpl_key == "out_record") {
    n.category = NodeCategory::Output;
    n.title = {"MP4 录像存储", "MP4 Record Sink"};
    n.subtitle = {"云端 NVR 分片归档", "Segmented MP4 Storage"};
    n.badge = "REC";
    n.accent = hex_color(0xea580c);
    n.in_ports = {{"in_sink", "MP4 录制写入通道", n.accent}};
  } else {
    n.category = NodeCategory::Output;
    n.subtype = "out_rtmp_cdn";
    n.title = {"RTMP CDN 边缘转推", "RTMP CDN Relay Push"};
    n.subtitle = {"公有云直播 CDN 转推节点", "Cloud CDN Edge Relay"};
    n.badge = "PUSH";
    n.accent = hex_color(0xe11d48);
    n.in_ports = {{"in_sink", "RTMP 转推通道", n.accent}};
  }
  return n;
}

std::string PipelineState::add_node_from_template(const std::string &tpl_key, float x, float y) {
  auto n = make_node_from_template(tpl_key, x, y);
  const std::string id = n.id;
  const std::string label = n.title.pick(lang);
  nodes.push_back(std::move(n));
  select_node(id);
  dirty = true;
  show_toast((lang == Lang::Zh ? "已添加节点: " : "Added node: ") + label);
  return id;
}

std::string PipelineState::instantiate_framework(const std::string &fw_key, float x, float y) {
  const std::uint64_t uid = next_uid++;
  const std::string fid = "frame_" + std::to_string(uid);
  if (fw_key == "fw_blank") {
    frames.push_back({fid, {"自定义处理框架 #" + std::to_string(uid), "Custom Stage Frame #" + std::to_string(uid)},
                      {"将节点拖入此框架即可归组联动管理", "Drop nodes inside to group them"},
                      "blue", false, x, y, 360.0f, 320.0f});
  } else if (fw_key == "fw_gb_ai_security") {
    frames.push_back({fid, {"国标 AI 安防识别框架", "GB28181 AI Security Frame"},
                      {"GB28181 -> YOLOv8 + OSD -> WebRTC & NVR", "GB28181 -> YOLOv8 + OSD -> WebRTC & NVR"},
                      "violet", false, x, y, 980.0f, 430.0f});
    auto n_src = make_node_from_template("src_gb", x + 26.0f, y + 115.0f);
    auto n_ai = make_node_from_template("app_ai", x + 356.0f, y + 58.0f);
    auto n_osd = make_node_from_template("app_osd", x + 356.0f, y + 235.0f);
    auto n_rtc = make_node_from_template("out_webrtc", x + 686.0f, y + 72.0f);
    auto n_nvr = make_node_from_template("out_record", x + 686.0f, y + 245.0f);
    const std::string s = n_src.id, a = n_ai.id, o = n_osd.id, r = n_rtc.id, v = n_nvr.id;
    nodes.push_back(std::move(n_src));
    nodes.push_back(std::move(n_ai));
    nodes.push_back(std::move(n_osd));
    nodes.push_back(std::move(n_rtc));
    nodes.push_back(std::move(n_nvr));
    connect_ports(s, "out_rtp", a, "in_v");
    connect_ports(a, "out_v", o, "in_v");
    connect_ports(o, "out_v", r, "in_sink");
    connect_ports(o, "out_v", v, "in_sink");
  } else if (fw_key == "fw_live_abr_cdn") {
    frames.push_back({fid, {"直播多码率转码分发框架", "Live ABR & CDN Frame"},
                      {"RTMP -> Transcode + OSD -> HLS & RTMP CDN", "RTMP -> Transcode + OSD -> HLS & RTMP CDN"},
                      "blue", false, x, y, 980.0f, 430.0f});
    auto n_src = make_node_from_template("src_rtmp", x + 26.0f, y + 115.0f);
    auto n_tr = make_node_from_template("app_transcode", x + 356.0f, y + 58.0f);
    auto n_osd = make_node_from_template("app_osd", x + 356.0f, y + 235.0f);
    auto n_hls = make_node_from_template("out_hls", x + 686.0f, y + 72.0f);
    auto n_cdn = make_node_from_template("out_rtmp_cdn", x + 686.0f, y + 245.0f);
    const std::string s = n_src.id, t = n_tr.id, o = n_osd.id, h = n_hls.id, c = n_cdn.id;
    nodes.push_back(std::move(n_src));
    nodes.push_back(std::move(n_tr));
    nodes.push_back(std::move(n_osd));
    nodes.push_back(std::move(n_hls));
    nodes.push_back(std::move(n_cdn));
    connect_ports(s, "out_main", t, "in_v");
    connect_ports(t, "out_v", o, "in_v");
    connect_ports(o, "out_v", h, "in_sink");
    connect_ports(o, "out_v", c, "in_sink");
  } else {
    frames.push_back({fid, {"拉流脱敏归档框架", "RTSP Privacy Archive Frame"},
                      {"RTSP -> ROI Mask + Filter -> Cloud NVR", "RTSP -> ROI Mask + Filter -> Cloud NVR"},
                      "emerald", false, x, y, 980.0f, 340.0f});
    auto n_src = make_node_from_template("src_rtsp", x + 26.0f, y + 92.0f);
    auto n_mask = make_node_from_template("app_privacy", x + 356.0f, y + 48.0f);
    auto n_flt = make_node_from_template("app_filter", x + 356.0f, y + 190.0f);
    auto n_nvr = make_node_from_template("out_record", x + 686.0f, y + 108.0f);
    const std::string s = n_src.id, m = n_mask.id, f = n_flt.id, v = n_nvr.id;
    nodes.push_back(std::move(n_src));
    nodes.push_back(std::move(n_mask));
    nodes.push_back(std::move(n_flt));
    nodes.push_back(std::move(n_nvr));
    connect_ports(s, "out_main", m, "in_v");
    connect_ports(m, "out_v", f, "in_v");
    connect_ports(f, "out_v", v, "in_sink");
  }
  select_frame(fid);
  dirty = true;
  show_toast(lang == Lang::Zh ? "已实例化框架蓝图" : "Instantiated framework blueprint");
  return fid;
}

std::string PipelineState::add_shape_from_template(const std::string &shape_kind, float x, float y) {
  const std::uint64_t uid = next_uid++;
  CanvasShape s;
  s.id = "shp_" + std::to_string(uid);
  s.kind = shape_kind;
  s.x = std::round(x);
  s.y = std::round(y);
  if (shape_kind == "note_sticky") {
    s.w = 240; s.h = 148; s.theme = "amber"; s.front_layer = true;
    s.text = {"运维便签 #" + std::to_string(uid), "Ops Sticky Note #" + std::to_string(uid)};
    s.subtext = {"记录端口策略与调优参数", "Document ports & tuning specs"};
  } else if (shape_kind == "note_callout") {
    s.w = 270; s.h = 112; s.theme = "blue"; s.front_layer = true;
    s.text = {"SLA 指标说明卡", "SLA & Firewall Callout"};
    s.subtext = {"目标端到端延迟 <= 200ms", "Target E2E latency <= 200ms"};
  } else if (shape_kind == "note_text") {
    s.w = 240; s.h = 58; s.theme = "slate"; s.front_layer = true;
    s.text = {"核心媒体分区", "Media Zone Title"};
  } else if (shape_kind == "shape_zone") {
    s.w = 340; s.h = 240; s.theme = "blue"; s.dashed = true; s.front_layer = false;
    s.text = {"网络分区框 (DMZ)", "DMZ / Subnet Zone"};
    s.subtext = {"安全边界与端口隔离", "Network isolation boundary"};
  } else if (shape_kind == "shape_diamond") {
    s.w = 190; s.h = 124; s.theme = "violet"; s.front_layer = false;
    s.text = {"码率判定", "Bitrate Check"};
  } else if (shape_kind == "shape_cylinder") {
    s.w = 180; s.h = 132; s.theme = "emerald"; s.front_layer = false;
    s.text = {"对象存储 / NAS", "MinIO / NAS"};
  } else if (shape_kind == "shape_cloud") {
    s.w = 230; s.h = 132; s.theme = "blue"; s.front_layer = false;
    s.text = {"公有云 CDN", "Cloud CDN Edge"};
  } else if (shape_kind == "shape_pill") {
    s.w = 190; s.h = 72; s.theme = "rose"; s.front_layer = false;
    s.text = {"监控大屏终端", "Client Terminal"};
  } else {
    s.kind = "shape_rect";
    s.w = 210; s.h = 110; s.theme = "teal"; s.front_layer = false;
    s.text = {"外部业务系统", "External Service"};
  }
  const std::string id = s.id;
  shapes.push_back(std::move(s));
  select_shape(id);
  dirty = true;
  show_toast(lang == Lang::Zh ? "已添加形状/注释元素" : "Added shape / annotation");
  return id;
}

bool PipelineState::connect_ports(const std::string &from_node, const std::string &from_port,
                                  const std::string &to_node, const std::string &to_port) {
  const auto *source = find_node(from_node);
  const auto *target = find_node(to_node);
  const auto *output = source ? find_port(source->out_ports, from_port) : nullptr;
  if (!output || from_port == "out_http" || !target || !find_port(target->in_ports, to_port) ||
      reaches_node(edges, to_node, from_node)) return false;

  auto existing = std::find_if(edges.begin(), edges.end(), [&](const FlowEdge &edge) {
    return edge.to_node == to_node && edge.to_port == to_port;
  });
  if (existing == edges.end()) {
    edges.push_back({"e_" + std::to_string(next_uid++), from_node, from_port, to_node, to_port,
                     output->color});
  } else {
    if (existing->from_node == from_node && existing->from_port == from_port) return false;
    existing->from_node = from_node;
    existing->from_port = from_port;
    existing->color = output->color;
  }
  dirty = true;
  return true;
}

bool PipelineState::remove_edge(const std::string &edge_id) {
  const auto before = edges.size();
  edges.erase(std::remove_if(edges.begin(), edges.end(),
                             [&](const FlowEdge &e) { return e.id == edge_id; }),
              edges.end());
  if (edges.size() != before) {
    dirty = true;
    show_toast(lang == Lang::Zh ? "已断开连线" : "Disconnected edge");
    return true;
  }
  return false;
}

StreamContext PipelineState::resolve_stream_context(const std::string &target_node_id) const {
  StreamContext ctx;
  const auto *target = find_node(target_node_id);
  const auto route_error = [&](const char *zh, const char *en) {
    ctx.conflicts.emplace_back(lang == Lang::Zh ? zh : en);
  };

  std::unordered_set<std::string> visited;
  std::vector<const FlowNode *> chain;
  std::string output_port;
  for (const auto *node = target; node;) {
    if (!visited.insert(node->id).second) {
      route_error("媒体路由包含环路", "The stream route contains a cycle");
      return ctx;
    }
    chain.push_back(node);
    if (node->category == NodeCategory::Source) break;

    std::string input_port;
    if (node->category == NodeCategory::Router) {
      if (output_port.empty() && !node->out_ports.empty()) output_port = node->out_ports.front().id;
      const auto route = node->router_routes.find(output_port);
      if (route != node->router_routes.end()) input_port = route->second;
    }

    const FlowEdge *incoming = nullptr;
    for (const auto &edge : edges) {
      if (edge.to_node != node->id || (!input_port.empty() && edge.to_port != input_port)) continue;
      if (incoming) {
        route_error("上游流不明确，请为路由输出选择输入", "Choose an upstream input for the router output");
        return ctx;
      }
      incoming = &edge;
    }
    if (!incoming) break;

    const auto *upstream = find_node(incoming->from_node);
    if (!find_port(node->in_ports, incoming->to_port) || !upstream ||
        !find_port(upstream->out_ports, incoming->from_port) || incoming->from_port == "out_http") {
      route_error("媒体路由包含无效端口", "The stream route contains an invalid port");
      return ctx;
    }
    output_port = incoming->from_port;
    node = upstream;
  }
  if (chain.empty() || chain.back()->category != NodeCategory::Source) {
    route_error("请连接上游视频源", "Connect an upstream video source");
    return ctx;
  }

  const auto &source = *chain.back();
  ctx.base_stream_id = source.params.stream_id.empty() ? source.stream_key : source.params.stream_id;
  if (ctx.base_stream_id.empty()) {
    route_error("请设置视频源流 ID", "Set a stream ID for the source");
    return ctx;
  }
  ctx.fps = source.params.fps;
  ctx.bitrate_kbps = source.params.bitrate_kbps;
  ctx.scene = source.params.scene;
  std::vector<std::string> slugs;
  for (auto it = chain.rbegin(); it != chain.rend(); ++it) {
    const auto *n = *it;
    if (n->category == NodeCategory::App) {
      if (n->bypassed) {
        ctx.bypassed_processors.push_back(n->title.pick(lang));
        continue;
      }
      ctx.active_processors.push_back({n->id, n->badge, n->title.pick(lang), n->accent});
      ctx.latency_ms += n->latency_ms > 0 ? n->latency_ms : 5;

      if (n->subtype == "app_ai") {
        slugs.push_back("ai");
        ctx.has_ai = true;
        ctx.ai_model = n->params.ai_model;
        ctx.ai_conf = n->params.ai_conf;
        ctx.ai_draw_boxes = n->params.ai_draw_boxes;
        ctx.ffmpeg_video_filters.push_back("dnn_detect=model=" + escape_filter_option(ctx.ai_model) +
                                           ":confidence=" + std::to_string(ctx.ai_conf));
      } else if (n->subtype == "app_osd") {
        slugs.push_back("osd");
        ctx.has_osd = true;
        ctx.osd_text = n->params.osd_text;
        ctx.osd_position = n->params.osd_position;
        ctx.osd_timestamp = n->params.osd_timestamp;
        const std::string x = ctx.osd_position == "top-right" ? "w-tw-24" : "24";
        const std::string y = ctx.osd_position == "bottom-left" ? "h-th-24" : "24";
        if (!ctx.osd_text.empty()) {
          ctx.ffmpeg_video_filters.push_back("drawtext=text=" + escape_filter_option(ctx.osd_text) +
                                             ":expansion=none:x=" + x + ":y=" + y +
                                             ":fontsize=24:fontcolor=white");
        }
      } else if (n->subtype == "app_transcode") {
        ctx.codec = n->params.codec;
        ctx.resolution = n->params.resolution;
        ctx.bitrate_kbps = n->params.bitrate_kbps;
        const auto xpos = ctx.resolution.find('x');
        if (xpos != std::string::npos) {
          slugs.push_back(ctx.resolution.substr(xpos + 1) + "p");
          ctx.ffmpeg_video_filters.push_back(
              "scale=" + ctx.resolution.substr(0, xpos) + ":" + ctx.resolution.substr(xpos + 1));
        }
      } else if (n->subtype == "app_filter") {
        slugs.push_back("flt");
        ctx.filter = n->params.filter;
        ctx.zoom_crop = n->params.zoom_crop;
        ctx.audio_gain_db = n->params.audio_gain_db;
        if (ctx.filter == "grayscale") ctx.ffmpeg_video_filters.emplace_back("hue=s=0");
        if (ctx.filter == "contrast") ctx.ffmpeg_video_filters.emplace_back("eq=contrast=1.25:saturation=1.18");
        if (ctx.zoom_crop > 1.02f) {
          char buf[64];
          std::snprintf(buf, sizeof(buf), "crop=iw/%.2f:ih/%.2f",
                        static_cast<double>(ctx.zoom_crop), static_cast<double>(ctx.zoom_crop));
          ctx.ffmpeg_video_filters.emplace_back(buf);
        }
        if (ctx.audio_gain_db != 0) {
          ctx.ffmpeg_audio_filters.push_back("volume=" + std::to_string(ctx.audio_gain_db) + "dB");
        }
      } else if (n->subtype == "app_privacy") {
        slugs.push_back("mask");
        ctx.privacy_masks.push_back(make_privacy_mask(n->params));
        ctx.ffmpeg_video_filters.push_back(privacy_filter(ctx.privacy_masks.back(), ctx.privacy_masks.size()));
      }
    }
  }

  ctx.derived_stream_id = "live/" + ctx.base_stream_id +
                          (slugs.empty() ? "" : "_" + join_strings(slugs, "_") + "_" +
                                                ctx.active_processors.back().id);

  if (target->subtype == "out_webrtc" && ctx.codec == "H.265") {
    ctx.conflicts.push_back(
        lang == Lang::Zh
            ? "WebRTC 终端不支持 H.265 (HEVC) 视频编码，请改为 H.264 或旁路转码节点"
            : "WebRTC sink does not support H.265 (HEVC); switch codec to H.264 or bypass Transcode");
  }
  if (target->subtype == "out_rtmp_cdn" && target->params.cdn_url.empty()) {
    route_error("请设置 CDN 推流地址", "Set a CDN publish URL");
  }
  return ctx;
}

bool PipelineState::edge_has_conflict(const FlowEdge &edge) const {
  return !resolve_stream_context(edge.to_node).conflicts.empty();
}

std::string PipelineState::first_conflict_node_id() const {
  for (const auto &n : nodes) {
    if (n.category == NodeCategory::Output && !resolve_stream_context(n.id).conflicts.empty()) return n.id;
  }
  return {};
}

std::string PipelineState::build_node_uri(const FlowNode &node) const {
  return stream_endpoint(node, resolve_stream_context(node.id));
}

std::string PipelineState::compile_node_cli(const FlowNode &node) const {
  const auto ctx = resolve_stream_context(node.id);
  if (!ctx.conflicts.empty()) return "# " + join_strings(ctx.conflicts, "\n# ");
  std::string command = compile_publish_command(ctx);
  if (node.category == NodeCategory::Output) {
    if (!command.empty()) command += "\n\n";
    command += compile_sink(node, ctx);
  }
  if (command.empty()) command = "# " + stream_endpoint(node, ctx);
  return command;
}

std::string PipelineState::build_node_context_json(const FlowNode &node) const {
  const auto ctx = resolve_stream_context(node.id);
  json applied = json::array();
  for (const auto &p : ctx.active_processors) applied.push_back(p.badge);
  json j = {
      {"nodeId", node.id},
      {"derivedStreamUri", stream_endpoint(node, ctx)},
      {"settings", node_settings(node)},
      {"codec", ctx.codec},
      {"resolution", ctx.resolution},
      {"fps", ctx.fps},
      {"bitrateKbps", ctx.bitrate_kbps},
      {"pipelineLatencyMs", ctx.latency_ms},
      {"appliedProcessors", applied},
      {"bypassedProcessors", ctx.bypassed_processors},
      {"conflicts", ctx.conflicts},
  };
  return j.dump(2);
}

std::string PipelineState::build_global_cli() const {
  std::ostringstream oss;
  oss << "# POSIX shell commands. Run each ffmpeg line in its own process.\n"
      << "# Configure ZLMediaKit playback and recording from the sink settings in the DAG JSON.\n";
  std::unordered_set<std::string> published;
  for (const auto &n : nodes) {
    if (n.category != NodeCategory::Output) continue;
    const auto ctx = resolve_stream_context(n.id);
    oss << "\n# " << n.id << "\n";
    if (!ctx.conflicts.empty()) {
      oss << "# " << join_strings(ctx.conflicts, "\n# ") << '\n';
      continue;
    }
    if (!ctx.active_processors.empty() && published.insert(ctx.derived_stream_id).second) {
      oss << compile_publish_command(ctx) << '\n';
    }
    oss << compile_sink(n, ctx) << '\n';
  }
  return oss.str();
}

std::string PipelineState::build_global_dag_json() const {
  json j_frames = json::array();
  for (const auto &f : frames) {
    json enclosed = json::array();
    for (const auto *n : nodes_inside_frame(f)) enclosed.push_back(n->id);
    j_frames.push_back({{"id", f.id}, {"name", f.title.pick(lang)}, {"theme", f.theme},
                        {"bounds", {{"x", f.x}, {"y", f.y}, {"w", f.w}, {"h", f.h}}},
                        {"enclosedNodeIds", enclosed}, {"lockMembers", f.lock_members}});
  }
  json j_nodes = json::array();
  for (const auto &n : nodes) {
    json entry = {{"id", n.id}, {"type", n.subtype}, {"name", n.title.pick(lang)},
                  {"bypassed", n.bypassed}, {"position", {{"x", n.x}, {"y", n.y}}},
                  {"codec", n.params.codec}, {"resolution", n.params.resolution},
                  {"settings", node_settings(n)}};
    if (n.category == NodeCategory::Output) {
      const auto ctx = resolve_stream_context(n.id);
      entry["sourceStreamId"] = ctx.base_stream_id;
      entry["streamPath"] = ctx.derived_stream_id;
      entry["endpoint"] = stream_endpoint(n, ctx);
      entry["conflicts"] = ctx.conflicts;
    }
    j_nodes.push_back(std::move(entry));
  }
  json j_edges = json::array();
  for (const auto &e : edges) {
    j_edges.push_back({{"id", e.id}, {"source", e.from_node}, {"sourcePort", e.from_port},
                       {"target", e.to_node}, {"targetPort", e.to_port}});
  }
  json root = {{"version", "gowvp-dag/v2.6"},
               {"project", lang == Lang::Zh ? project_name_zh : project_name_en},
               {"frameworks", j_frames},
               {"nodes", j_nodes},
               {"edges", j_edges}};
  return root.dump(2);
}

std::vector<std::string> PipelineState::node_summary_pills(const FlowNode &node) const {
  std::vector<std::string> pills;
  if (node.bypassed) {
    pills.push_back(lang == Lang::Zh ? "旁路直通" : "BYPASSED");
    return pills;
  }
  if (node.category == NodeCategory::Source) {
    pills.push_back(std::to_string(node.params.fps) + " fps");
    pills.push_back(std::to_string(node.params.bitrate_kbps) + "k");
  } else if (node.subtype == "app_ai") {
    pills.push_back(node.params.ai_model);
    char buf[32];
    std::snprintf(buf, sizeof(buf), "conf %.2f", static_cast<double>(node.params.ai_conf));
    pills.emplace_back(buf);
  } else if (node.subtype == "app_osd") {
    pills.push_back(node.params.osd_position);
    if (node.params.osd_timestamp) pills.emplace_back("Clock");
  } else if (node.subtype == "app_transcode") {
    pills.push_back(node.params.codec);
    pills.push_back(node.params.resolution);
  } else if (node.subtype == "app_filter") {
    pills.push_back(node.params.filter);
    pills.push_back((node.params.audio_gain_db >= 0 ? "+" : "") +
                    std::to_string(node.params.audio_gain_db) + " dB");
  } else if (node.subtype == "app_privacy") {
    pills.push_back(node.params.privacy_region);
    pills.push_back("mosaic " + std::to_string(node.params.mosaic_size));
  } else if (node.category == NodeCategory::Output) {
    const auto ctx = resolve_stream_context(node.id);
    pills.push_back(ctx.codec);
    pills.push_back("+" + std::to_string(ctx.latency_ms) + "ms");
  } else if (node.category == NodeCategory::Router) {
    pills.push_back(node.params.gop_cache ? "GOP Cache" : "No Cache");
    pills.emplace_back("Hook :15123");
  }
  return pills;
}

std::vector<FlowNode *> PipelineState::nodes_inside_frame(const GroupFrame &frame) {
  std::vector<FlowNode *> out;
  for (auto &n : nodes) {
    if (frame_contains_node(frame, n)) out.push_back(&n);
  }
  return out;
}

std::vector<const FlowNode *> PipelineState::nodes_inside_frame(const GroupFrame &frame) const {
  std::vector<const FlowNode *> out;
  for (const auto &n : nodes) {
    if (frame_contains_node(frame, n)) out.push_back(&n);
  }
  return out;
}

bool PipelineState::is_member_position_locked(const FlowNode &node) const {
  return std::any_of(frames.begin(), frames.end(), [&](const GroupFrame &frame) {
    return frame.lock_members && frame_contains_node(frame, node);
  });
}

std::vector<CanvasShape *> PipelineState::shapes_inside_frame(const GroupFrame &frame) {
  std::vector<CanvasShape *> out;
  for (auto &s : shapes) {
    const float cx = s.x + s.w * 0.5f;
    const float cy = s.y + s.h * 0.5f;
    if (cx >= frame.x && cx <= frame.x + frame.w && cy >= frame.y && cy <= frame.y + frame.h) {
      out.push_back(&s);
    }
  }
  return out;
}

void PipelineState::select_node(const std::string &id) {
  selected_node_id = id;
  selected_frame_id.clear();
  selected_shape_id.clear();
  multi_nodes.clear();
  multi_shapes.clear();
}

void PipelineState::select_frame(const std::string &id) {
  selected_frame_id = id;
  selected_node_id.clear();
  selected_shape_id.clear();
  multi_nodes.clear();
  multi_shapes.clear();
}

void PipelineState::select_shape(const std::string &id) {
  selected_shape_id = id;
  selected_node_id.clear();
  selected_frame_id.clear();
  multi_nodes.clear();
  multi_shapes.clear();
}

void PipelineState::clear_selection() {
  selected_node_id.clear();
  selected_frame_id.clear();
  selected_shape_id.clear();
  multi_nodes.clear();
  multi_shapes.clear();
}

void PipelineState::toggle_bypass_node(const std::string &id) {
  if (auto *n = find_node(id)) {
    n->bypassed = !n->bypassed;
    dirty = true;
    show_toast(n->bypassed
                   ? (lang == Lang::Zh ? "已开启单节点旁路" : "Node bypassed")
                   : (lang == Lang::Zh ? "已恢复启用节点" : "Node enabled"));
  }
}

void PipelineState::delete_node_with_undo(const std::string &id) {
  auto *n = find_node(id);
  if (!n || n->locked) {
    show_toast(lang == Lang::Zh ? "核心网关节点受保护不可删除" : "Core router node is locked");
    return;
  }
  UndoSnapshot snap;
  snap.nodes.push_back(*n);
  for (const auto &e : edges) {
    if (e.from_node == id || e.to_node == id) snap.edges.push_back(e);
  }
  undo_snapshot = std::move(snap);
  nodes.erase(std::remove_if(nodes.begin(), nodes.end(),
                             [&](const FlowNode &x) { return x.id == id; }),
              nodes.end());
  edges.erase(std::remove_if(edges.begin(), edges.end(),
                             [&](const FlowEdge &e) { return e.from_node == id || e.to_node == id; }),
              edges.end());
  if (selected_node_id == id) selected_node_id.clear();
  dirty = true;
  show_toast(lang == Lang::Zh ? "已删除节点" : "Deleted node", true);
}

void PipelineState::delete_shape_with_undo(const std::string &id) {
  auto *s = find_shape(id);
  if (!s) return;
  UndoSnapshot snap;
  snap.shapes.push_back(*s);
  undo_snapshot = std::move(snap);
  shapes.erase(std::remove_if(shapes.begin(), shapes.end(),
                              [&](const CanvasShape &x) { return x.id == id; }),
               shapes.end());
  if (selected_shape_id == id) selected_shape_id.clear();
  dirty = true;
  show_toast(lang == Lang::Zh ? "已删除形状/注释" : "Deleted shape / note", true);
}

void PipelineState::ungroup_frame_only(const std::string &id) {
  auto *f = find_frame(id);
  if (!f) return;
  UndoSnapshot snap;
  snap.frames.push_back(*f);
  undo_snapshot = std::move(snap);
  frames.erase(std::remove_if(frames.begin(), frames.end(),
                              [&](const GroupFrame &x) { return x.id == id; }),
               frames.end());
  if (selected_frame_id == id) selected_frame_id.clear();
  dirty = true;
  show_toast(lang == Lang::Zh ? "已解散框架（保留内部节点）" : "Ungrouped frame", true);
}

void PipelineState::delete_frame_and_contents(const std::string &id) {
  auto *f = find_frame(id);
  if (!f) return;
  UndoSnapshot snap;
  snap.frames.push_back(*f);
  std::unordered_set<std::string> del_nodes;
  for (auto *n : nodes_inside_frame(*f)) {
    if (!n->locked) {
      snap.nodes.push_back(*n);
      del_nodes.insert(n->id);
    }
  }
  for (const auto &e : edges) {
    if (del_nodes.count(e.from_node) || del_nodes.count(e.to_node)) snap.edges.push_back(e);
  }
  undo_snapshot = std::move(snap);
  nodes.erase(std::remove_if(nodes.begin(), nodes.end(),
                             [&](const FlowNode &x) { return del_nodes.count(x.id) > 0; }),
              nodes.end());
  edges.erase(std::remove_if(edges.begin(), edges.end(),
                             [&](const FlowEdge &e) {
                               return del_nodes.count(e.from_node) || del_nodes.count(e.to_node);
                             }),
              edges.end());
  frames.erase(std::remove_if(frames.begin(), frames.end(),
                              [&](const GroupFrame &x) { return x.id == id; }),
               frames.end());
  selected_frame_id.clear();
  dirty = true;
  show_toast(lang == Lang::Zh ? "已删除框架及内部节点" : "Deleted frame and nodes", true);
}

void PipelineState::batch_bypass_frame_nodes(const std::string &id) {
  auto *f = find_frame(id);
  if (!f) return;
  auto enclosed = nodes_inside_frame(*f);
  bool any_active = false;
  for (auto *n : enclosed) {
    if (n->category == NodeCategory::App && !n->bypassed) any_active = true;
  }
  for (auto *n : enclosed) {
    if (n->category == NodeCategory::App) n->bypassed = any_active;
  }
  dirty = true;
  show_toast(any_active
                 ? (lang == Lang::Zh ? "已批量旁路框架内算子" : "Bypassed all processors in frame")
                 : (lang == Lang::Zh ? "已批量启用框架内算子" : "Enabled all processors in frame"));
}

void PipelineState::duplicate_frame(const std::string &id) {
  auto *orig = find_frame(id);
  if (!orig) return;
  GroupFrame copy = *orig;
  copy.id = "frame_" + std::to_string(next_uid++);
  copy.x += 48.0f;
  copy.y += 48.0f;
  frames.push_back(copy);
  select_frame(copy.id);
  dirty = true;
  show_toast(lang == Lang::Zh ? "已克隆分组框架" : "Duplicated group frame");
}

void PipelineState::duplicate_shape(const std::string &id) {
  auto *orig = find_shape(id);
  if (!orig) return;
  CanvasShape copy = *orig;
  copy.id = "shp_" + std::to_string(next_uid++);
  copy.x += 36.0f;
  copy.y += 36.0f;
  shapes.push_back(copy);
  select_shape(copy.id);
  dirty = true;
  show_toast(lang == Lang::Zh ? "已克隆形状/注释" : "Duplicated shape / note");
}

void PipelineState::group_selected_items() {
  if (multi_nodes.empty() && multi_shapes.empty()) return;
  float min_x = std::numeric_limits<float>::infinity();
  float min_y = std::numeric_limits<float>::infinity();
  float max_x = -std::numeric_limits<float>::infinity();
  float max_y = -std::numeric_limits<float>::infinity();
  for (const auto &nid : multi_nodes) {
    if (const auto *n = find_node(nid)) {
      min_x = std::min(min_x, n->x);
      min_y = std::min(min_y, n->y);
      max_x = std::max(max_x, n->x + kNodeWidth);
      max_y = std::max(max_y, n->y + estimate_node_height(*n));
    }
  }
  for (const auto &sid : multi_shapes) {
    if (const auto *s = find_shape(sid)) {
      min_x = std::min(min_x, s->x);
      min_y = std::min(min_y, s->y);
      max_x = std::max(max_x, s->x + s->w);
      max_y = std::max(max_y, s->y + s->h);
    }
  }
  if (!std::isfinite(min_x)) return;
  const std::string fid = "frame_" + std::to_string(next_uid++);
  frames.push_back({fid, {"新建分组框架", "New Group Frame"},
                    {"框选打包生成的联动分组", "Created from box-selection"},
                    "blue", true, min_x - 28.0f, min_y - 54.0f,
                    (max_x - min_x) + 56.0f, (max_y - min_y) + 82.0f});
  select_frame(fid);
  dirty = true;
  show_toast(lang == Lang::Zh ? "已将所选元素打包成组" : "Grouped selected items into frame");
}

void PipelineState::align_selected_left() {
  float min_x = std::numeric_limits<float>::infinity();
  for (const auto &nid : multi_nodes) if (auto *n = find_node(nid)) min_x = std::min(min_x, n->x);
  for (const auto &sid : multi_shapes) if (auto *s = find_shape(sid)) min_x = std::min(min_x, s->x);
  if (!std::isfinite(min_x)) return;
  for (const auto &nid : multi_nodes) {
    if (auto *n = find_node(nid); n && !is_member_position_locked(*n)) n->x = min_x;
  }
  for (const auto &sid : multi_shapes) if (auto *s = find_shape(sid)) s->x = min_x;
  dirty = true;
  show_toast(lang == Lang::Zh ? "已完成左对齐" : "Aligned left");
}

void PipelineState::align_selected_top() {
  float min_y = std::numeric_limits<float>::infinity();
  for (const auto &nid : multi_nodes) if (auto *n = find_node(nid)) min_y = std::min(min_y, n->y);
  for (const auto &sid : multi_shapes) if (auto *s = find_shape(sid)) min_y = std::min(min_y, s->y);
  if (!std::isfinite(min_y)) return;
  for (const auto &nid : multi_nodes) {
    if (auto *n = find_node(nid); n && !is_member_position_locked(*n)) n->y = min_y;
  }
  for (const auto &sid : multi_shapes) if (auto *s = find_shape(sid)) s->y = min_y;
  dirty = true;
  show_toast(lang == Lang::Zh ? "已完成顶部对齐" : "Aligned top");
}

void PipelineState::duplicate_selected_items() {
  std::set<std::string> next_nodes, next_shapes;
  std::unordered_map<std::string, std::string> id_map;
  for (const auto &nid : multi_nodes) {
    if (const auto *orig = find_node(nid); orig && !orig->locked) {
      FlowNode copy = *orig;
      copy.id = "n_" + std::to_string(next_uid++);
      copy.x += 44.0f; copy.y += 44.0f;
      id_map[orig->id] = copy.id;
      next_nodes.insert(copy.id);
      nodes.push_back(std::move(copy));
    }
  }
  const auto existing_edges = edges;
  for (const auto &e : existing_edges) {
    if (id_map.count(e.from_node) && id_map.count(e.to_node)) {
      connect_ports(id_map[e.from_node], e.from_port, id_map[e.to_node], e.to_port);
    }
  }
  for (const auto &sid : multi_shapes) {
    if (const auto *orig = find_shape(sid)) {
      CanvasShape copy = *orig;
      copy.id = "shp_" + std::to_string(next_uid++);
      copy.x += 44.0f; copy.y += 44.0f;
      next_shapes.insert(copy.id);
      shapes.push_back(std::move(copy));
    }
  }
  multi_nodes = std::move(next_nodes);
  multi_shapes = std::move(next_shapes);
  dirty = true;
  show_toast(lang == Lang::Zh ? "已批量克隆所选元素" : "Duplicated selection");
}

void PipelineState::delete_selected_items() {
  UndoSnapshot snap;
  std::unordered_set<std::string> del_nodes, del_shapes;
  for (const auto &nid : multi_nodes) {
    if (const auto *n = find_node(nid); n && !n->locked) {
      snap.nodes.push_back(*n);
      del_nodes.insert(n->id);
    }
  }
  for (const auto &sid : multi_shapes) {
    if (const auto *s = find_shape(sid)) {
      snap.shapes.push_back(*s);
      del_shapes.insert(s->id);
    }
  }
  if (del_nodes.empty() && del_shapes.empty()) return;
  for (const auto &e : edges) {
    if (del_nodes.count(e.from_node) || del_nodes.count(e.to_node)) snap.edges.push_back(e);
  }
  undo_snapshot = std::move(snap);
  nodes.erase(std::remove_if(nodes.begin(), nodes.end(),
                             [&](const FlowNode &x) { return del_nodes.count(x.id) > 0; }),
              nodes.end());
  edges.erase(std::remove_if(edges.begin(), edges.end(),
                             [&](const FlowEdge &e) {
                               return del_nodes.count(e.from_node) || del_nodes.count(e.to_node);
                             }),
              edges.end());
  shapes.erase(std::remove_if(shapes.begin(), shapes.end(),
                              [&](const CanvasShape &x) { return del_shapes.count(x.id) > 0; }),
               shapes.end());
  clear_selection();
  dirty = true;
  show_toast(lang == Lang::Zh ? "已批量删除所选元素" : "Deleted selected items", true);
}

bool PipelineState::undo_last_delete() {
  if (!undo_snapshot) return false;
  for (auto &f : undo_snapshot->frames) frames.push_back(std::move(f));
  for (auto &n : undo_snapshot->nodes) nodes.push_back(std::move(n));
  for (auto &e : undo_snapshot->edges) {
    const bool input_taken = std::any_of(edges.begin(), edges.end(), [&](const FlowEdge &current) {
      return current.to_node == e.to_node && current.to_port == e.to_port;
    });
    if (!input_taken && find_node(e.from_node) && find_node(e.to_node) &&
        !reaches_node(edges, e.to_node, e.from_node)) {
      edges.push_back(std::move(e));
    }
  }
  for (auto &s : undo_snapshot->shapes) shapes.push_back(std::move(s));
  undo_snapshot.reset();
  dirty = true;
  show_toast(lang == Lang::Zh ? "已撤销删除" : "Restored deleted items");
  return true;
}

void PipelineState::auto_arrange_pipeline() {
  float col_y[4] = {76.0f, 160.0f, 88.0f, 110.0f};
  const float col_x[4] = {46.0f, 392.0f, 762.0f, 1152.0f};
  for (auto &n : nodes) {
    const int idx = static_cast<int>(n.category);
    if (is_member_position_locked(n)) {
      col_y[idx] = std::max(col_y[idx], n.y + estimate_node_height(n) + 46.0f);
      continue;
    }
    n.x = col_x[idx];
    n.y = col_y[idx];
    col_y[idx] += estimate_node_height(n) + 46.0f;
  }
  dirty = true;
  show_toast(lang == Lang::Zh ? "已完成 4 阶段自动排版" : "Auto-arranged 4-stage pipeline");
}

void PipelineState::show_toast(std::string msg, bool with_undo) {
  toast_message = std::move(msg);
  toast_has_undo = with_undo;
  toast_remaining_sec = with_undo ? 6.0 : 3.0;
}

void PipelineState::tick_toast(double dt) {
  if (toast_remaining_sec > 0.0) {
    toast_remaining_sec = std::max(0.0, toast_remaining_sec - dt);
    if (toast_remaining_sec == 0.0) {
      toast_message.clear();
      toast_has_undo = false;
    }
  }
}

} // namespace streamflow
