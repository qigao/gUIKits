/*
 * StreamFlow — GOWVP & ZLMediaKit Visual Media Pipeline Canvas (FlexUI Mode B)
 *
 * Native C++ FlexUI port of the StreamFlow visual media pipeline studio:
 *  - Mode B declarative UI (`flexUI::view::ViewMount` + `v::canvas`)
 *  - GPU vector infinite dot-grid canvas with port-to-port Bezier wiring,
 *    animated live packet pulses, group frames, shapes/notes, and marquee box-select
 *  - Live 60fps simulated video preview renderer with YOLOv8 bounding boxes,
 *    ROI mosaic privacy mask, OSD watermark/clock, audio VU meter, and H.265/WebRTC
 *    protocol conflict detection
 *  - Real-time DAG context compiler (Context JSON, FFmpeg CLI, GOWVP DAG v2.6)
 */

#include "canvas_renderer.h"
#include "icons.h"
#include "pipeline.h"

#include <flexUI.h>
#include <flexUI/gcanvas_window_host.h>
#include <flexUI/widgets/textarea_widget.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace streamflow {
namespace {

using Clock = std::chrono::steady_clock;
namespace v = flexUI::view;

std::string lowercase(std::string value) {
  for (char &ch : value) {
    ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
  }
  return value;
}

bool contains_ci(const std::string &haystack, const std::string &needle) {
  if (needle.empty()) return true;
  return lowercase(haystack).find(lowercase(needle)) != std::string::npos;
}

std::string read_text_file(const std::filesystem::path &path) {
  std::ifstream input(path, std::ios::binary);
  if (!input) {
    throw std::runtime_error("Cannot open asset: " + path.string());
  }
  return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
}

void register_fonts(flexUI::Box &box) {
  namespace fs = std::filesystem;
  const auto load = [&](const char *family, const fs::path &path) {
    if (!fs::is_regular_file(path)) return;
    try {
      box.register_font(family, path.string());
    } catch (...) {
    }
  };
#if defined(_WIN32)
  const auto *windows = std::getenv("WINDIR");
  if (!windows) return;
  const auto dir = fs::path(windows) / "Fonts";
  load("sans-serif", dir / "segoeui.ttf");
  load("sans-serif-bold", dir / "segoeuib.ttf");
  load("cjk", dir / "msyh.ttc");
  load("cjk-bold", dir / "msyhbd.ttc");
  load("mono", dir / "consola.ttf");
  load("mono-bold", dir / "consolab.ttf");
#elif defined(__APPLE__)
  load("sans-serif", "/System/Library/Fonts/Supplemental/Arial.ttf");
  load("sans-serif-bold", "/System/Library/Fonts/Supplemental/Arial Bold.ttf");
  load("cjk", "/System/Library/Fonts/PingFang.ttc");
  load("mono", "/System/Library/Fonts/Supplemental/Courier New.ttf");
#else
  const fs::path dir("/usr/share/fonts/truetype/dejavu");
  load("sans-serif", dir / "DejaVuSans.ttf");
  load("sans-serif-bold", dir / "DejaVuSans-Bold.ttf");
  load("mono", dir / "DejaVuSansMono.ttf");
#endif
}

struct StreamFlowApp {
  PipelineState state;
  CanvasController canvas;
  flexUI::Box *box = nullptr;
  v::ViewMount *mount = nullptr;

  bool palette_open = true;
  std::string palette_tab = "nodes"; // "nodes" | "frames" | "shapes"
  std::string palette_search;
  std::string code_tab = "context";  // "context" | "command"
  bool show_dag_modal = false;
  bool show_project_modal = false;
  bool show_more = false;
  std::string pending_preset;
  float previous_width = 1360.0f;
  float previous_height = 820.0f;
  static constexpr float kCompactWidth = 960.0f;

  std::string t(const char *zh, const char *en) const {
    return state.lang == Lang::Zh ? std::string(zh) : std::string(en);
  }

  void notify() {
    if (mount) mount->mark_dirty();
  }

  void edited() {
    state.dirty = true;
    notify();
  }

  float view_width() const { return box ? box->viewport_width() : 1360.0f; }
  float view_height() const { return box ? box->viewport_height() : 820.0f; }
  bool compact() const { return view_width() < kCompactWidth; }

  bool inspector_open() const {
    return state.find_node(state.selected_node_id) != nullptr ||
           state.find_frame(state.selected_frame_id) != nullptr ||
           state.find_shape(state.selected_shape_id) != nullptr;
  }

  void copy_text(const std::string &text, const char *msg_zh, const char *msg_en) {
    if (box && box->clipboard_port().available()) {
      try {
        box->clipboard_port().write_text(text);
      } catch (...) {
      }
    }
    state.show_toast(t(msg_zh, msg_en), false);
    notify();
  }

  void fit_view() {
    const auto area = canvas_area();
    canvas.fit_view(state, area.left, area.top, area.right, area.bottom);
    notify();
  }

  struct CanvasArea {
    float left, top, right, bottom;
  };

  CanvasArea canvas_area() const {
    const float width = view_width();
    const bool narrow = compact();
    const float left = palette_open ? std::min(244.0f, width * 0.72f) + 22.0f : 18.0f;
    const bool show_inspector = inspector_open() && (!narrow || !palette_open);
    const float right = show_inspector ? std::min(392.0f, width * 0.72f) + 24.0f : 18.0f;
    return {left, narrow ? 62.0f : 96.0f, width - right, view_height() - 66.0f};
  }

  void visible_center_world(float &wx, float &wy) const {
    const auto area = canvas_area();
    canvas.screen_to_world((area.left + area.right) * 0.5f, (area.top + area.bottom) * 0.5f, wx, wy);
  }

  void tick(double dt) {
    if (view_width() != previous_width || view_height() != previous_height) {
      if (compact() && previous_width >= kCompactWidth) palette_open = false;
      if (!compact()) show_more = false;
      previous_width = view_width();
      previous_height = view_height();
      fit_view();
    }
    if (state.live) {
      canvas.anim_time += dt;
    }
    const bool had_toast = !state.toast_message.empty();
    state.tick_toast(dt);
    if (had_toast && state.toast_message.empty()) {
      notify();
    }
    if (mount) {
      mount->flush_if_dirty();
    }
    if (box && state.live) {
      if (auto *pc = box->get_by_id("pipeline-canvas")) {
        pc->mark_paint_dirty();
      }
      if (auto *sp = box->get_by_id("stream-preview")) {
        sp->mark_paint_dirty();
      }
    }
  }

  bool handle_global_key(flexUI::Element &target, const flexUI::Event &event) {
    if (event.type != flexUI::EventType::KeyDown) return false;
    const bool editing_text =
        target.widget_as<flexUI::InputWidget>() != nullptr ||
        target.widget_as<flexUI::TextAreaWidget>() != nullptr;

    if (event.key == flexUI::KeyCode::Escape) {
      if (!pending_preset.empty() || show_more) {
        pending_preset.clear();
        show_more = false;
        notify();
        return true;
      }
      if (show_dag_modal || show_project_modal) {
        show_dag_modal = false;
        show_project_modal = false;
        notify();
        return true;
      }
      if (inspector_open() || !state.multi_nodes.empty() || !state.multi_shapes.empty()) {
        state.clear_selection();
        notify();
        return true;
      }
      return false;
    }
    if (editing_text || show_dag_modal || show_project_modal) return false;

    const bool ctrl = (event.mods & static_cast<int>(flexUI::KeyMod::Control)) != 0;
    if (ctrl && event.key == flexUI::KeyCode::Z) {
      if (state.undo_last_delete()) {
        notify();
        return true;
      }
    } else if (ctrl && event.key == flexUI::KeyCode::G) {
      if (!state.multi_nodes.empty() || !state.multi_shapes.empty()) {
        state.group_selected_items();
        notify();
        return true;
      }
    } else if (event.key == flexUI::KeyCode::Delete) {
      if (!state.multi_nodes.empty() || !state.multi_shapes.empty()) {
        state.delete_selected_items();
        notify();
        return true;
      }
      if (!state.selected_node_id.empty()) {
        state.delete_node_with_undo(state.selected_node_id);
        notify();
        return true;
      }
      if (!state.selected_shape_id.empty()) {
        state.delete_shape_with_undo(state.selected_shape_id);
        notify();
        return true;
      }
    }
    return false;
  }

  // ========== Declarative Mode B View Builders ==========

  static v::ViewNode svg_icon(std::string key, std::string svg_data, const char *cls = "sf-icon") {
    flexUI::NativeCanvasWidget::Callbacks cbs;
    cbs.paint = [svg = std::move(svg_data)](const flexUI::Element &elem,
                                            flexUI::RenderCommandList &cmd) {
      const float w = elem.width();
      const float h = elem.height();
      if (w > 0.0f && h > 0.0f) {
        cmd.save();
        cmd.scale(0.5f, 0.5f);
        cmd.draw_svg_data(svg, 0.0f, 0.0f, w * 2.0f, h * 2.0f);
        cmd.restore();
      }
    };
    return v::canvas(std::move(cbs), "canvas").key(std::move(key)).classes(cls);
  }

  v::ViewNode render_top_bar() {
    const std::string proj_name =
        state.lang == Lang::Zh ? state.project_name_zh : state.project_name_en;
    const std::string conflict_id = state.first_conflict_node_id();
    const std::size_t multi_count = state.multi_nodes.size() + state.multi_shapes.size();

    const bool narrow = compact();
    auto layout_button = [&]() {
      return v::button(t("自动排版", "Auto-Layout"))
          .key("btn-layout")
          .id("btn-layout")
          .classes("nav-btn")
          .on_click([this]() {
            show_more = false;
            state.auto_arrange_pipeline();
            fit_view();
          });
    };
    auto preview_button = [&]() {
      return v::button(state.live ? t("暂停预览", "Pause Preview") : t("播放预览", "Resume Preview"))
          .key("btn-live")
          .id("btn-live")
          .classes(state.live ? "nav-btn live-on" : "nav-btn live-off")
          .on_click([this]() {
            show_more = false;
            state.live = !state.live;
            notify();
          });
    };
    auto language_button = [&]() {
      return v::button(state.lang == Lang::Zh ? "EN" : "中文")
          .key("btn-lang")
          .id("btn-lang")
          .classes("nav-btn lang-btn")
          .on_click([this]() {
            state.lang = (state.lang == Lang::Zh) ? Lang::En : Lang::Zh;
            show_more = false;
            notify();
          });
    };
    auto pill =
        v::div()
            .key("top-pill")
            .id("top-pill")
            .when(!narrow, [&]() { return v::div()
                       .key("brand-pill")
                       .classes("brand-pill")
                       .child(svg_icon("b-svg", icon_brand_graph("#ffffff"), "sf-icon-sm"))
                       .child(v::span().key("b-name").text(t("StreamFlow 编排画布", "StreamFlow"))); })
            .when(!narrow, [&]() { return v::div().key("sep-1").classes("pill-sep"); })
            .child(v::button(narrow ? t("模板", "Templates") : proj_name)
                       .key("btn-projects")
                       .id("btn-projects")
                       .classes("nav-btn proj-btn")
                       .on_click([this]() {
                         show_more = false;
                         show_project_modal = true;
                         notify();
                       }))
            .when(!narrow, [&]() { return v::div().key("sep-2").classes("pill-sep"); })
            .child(v::button(t("组件库", "Palette"))
                       .key("btn-palette")
                       .id("btn-palette")
                       .classes("nav-btn")
                       .on_click([this]() {
                         show_more = false;
                         palette_open = !palette_open;
                         notify();
                       }))
            .child(v::button(narrow ? t("导出", "Export") : "DAG & CLI")
                       .key("btn-dag")
                       .id("btn-dag")
                       .classes("nav-btn")
                       .on_click([this]() {
                         show_more = false;
                         show_dag_modal = true;
                         notify();
                       }))
            .when(!narrow, layout_button)
            .when(!narrow, preview_button)
            .when(narrow, [&]() {
              return v::button(t("更多", "More")).key("btn-more").id("btn-more").classes("nav-btn")
                  .on_click([this]() {
                    show_more = !show_more;
                    notify();
                  });
            })
            .when(!narrow, language_button);

    auto helper =
        v::div()
            .key("helper-strip")
            .id("helper-strip")
            .child(v::span()
                       .key("h-tag")
                       .classes("helper-tag")
                       .text(t("GOWVP / ZLMediaKit", "GOWVP / ZLMediaKit")))
            .child(v::span()
                       .key("h-copy")
                       .classes("helper-copy")
                       .text(narrow ? "" : t("拖拽端口连线 · 滚轮缩放 · 点击节点预览与调参",
                                             "Drag ports to wire · Scroll to zoom · Click node to inspect")))
            .when(!conflict_id.empty(), [&]() {
              return v::button(t("查看路由问题", "View Route Issue"))
                  .key("conflict-chip")
                  .id("conflict-chip")
                  .classes("conflict-chip")
                  .on_click([this, conflict_id]() {
                    if (compact()) palette_open = false;
                    state.select_node(conflict_id);
                    notify();
                  });
            });

    return v::div()
        .key("top-bar-wrap")
        .id("top-bar-wrap")
        .child(std::move(pill))
        .when(!narrow || !conflict_id.empty(), [&]() { return std::move(helper); })
        .when(narrow && show_more, [&]() {
          return v::div().key("more-menu").id("more-menu")
              .child(layout_button()).child(preview_button()).child(language_button());
        })
        .when(multi_count > 0, [&]() {
          return v::div()
              .key("multi-toolbar")
              .id("multi-toolbar")
              .child(v::badge(std::to_string(multi_count) + t(" 项已选", " selected"))
                         .key("multi-count")
                         .classes("multi-count"))
              .child(v::button(t("成组 Frame", "Group"))
                         .key("btn-multi-group")
                         .id("btn-multi-group")
                         .classes("multi-btn emerald")
                         .on_click([this]() {
                           state.group_selected_items();
                           notify();
                         }))
              .child(v::button(t("左对齐", "Align Left"))
                         .key("btn-multi-left")
                         .id("btn-multi-left")
                         .classes("multi-btn")
                         .on_click([this]() {
                           state.align_selected_left();
                           notify();
                         }))
              .child(v::button(t("顶对齐", "Align Top"))
                         .key("btn-multi-top")
                         .id("btn-multi-top")
                         .classes("multi-btn")
                         .on_click([this]() {
                           state.align_selected_top();
                           notify();
                         }))
              .child(v::button(t("复制", "Duplicate"))
                         .key("btn-multi-dup")
                         .id("btn-multi-dup")
                         .classes("multi-btn")
                         .on_click([this]() {
                           state.duplicate_selected_items();
                           notify();
                         }))
              .child(v::button(t("删除", "Delete"))
                         .key("btn-multi-del")
                         .id("btn-multi-del")
                         .classes("multi-btn danger")
                         .on_click([this]() {
                           state.delete_selected_items();
                           notify();
                         }));
        });
  }

  v::ViewNode render_palette() {
    const auto &entries = palette_tab == "frames"
                              ? palette_frameworks()
                              : (palette_tab == "shapes" ? palette_shapes() : palette_nodes());

    auto list = v::div().key("palette-list").id("palette-list").classes("palette-list");
    for (const auto &entry : entries) {
      const std::string title = entry.title.pick(state.lang);
      const std::string desc = entry.desc.pick(state.lang);
      if (!contains_ci(title, palette_search) &&
          !contains_ci(desc, palette_search) &&
          !contains_ci(entry.badge, palette_search) &&
          !contains_ci(entry.key, palette_search)) {
        continue;
      }
      const std::string entry_key = entry.key;
      const std::string tab_copy = palette_tab;
      const std::string icon_hex = color_to_hex(entry.color);
      const std::string icon_svg =
          tab_copy == "frames"   ? icon_layers(icon_hex)
          : tab_copy == "shapes" ? icon_for_shape_kind(entry_key, icon_hex)
                                 : icon_for_node_subtype(entry_key, icon_hex);
      list.child(
          v::pressable()
              .key("pal-" + tab_copy + "-" + entry_key)
              .id("pal-" + entry_key)
              .classes("palette-card")
              .on_click([this, tab_copy, entry_key]() {
                float wx = 0.0f;
                float wy = 0.0f;
                visible_center_world(wx, wy);
                if (tab_copy == "frames") {
                  state.instantiate_framework(entry_key, wx - 220.0f, wy - 140.0f);
                } else if (tab_copy == "shapes") {
                  state.add_shape_from_template(entry_key, wx - 110.0f, wy - 64.0f);
                } else {
                  state.add_node_from_template(entry_key, wx - PipelineState::kNodeWidth * 0.5f,
                                               wy - 70.0f);
                }
                if (compact()) palette_open = false;
                notify();
              })
              .child(v::div()
                         .key("ptop")
                         .classes("pal-card-top")
                         .child(v::div()
                                    .key("pleft")
                                    .classes("pal-card-left")
                                    .child(svg_icon("psvg", icon_svg, "sf-icon-sm"))
                                    .child(v::span().key("ptitle").classes("pal-card-title").text(title)))
                         .child(v::badge(entry.badge).key("pbadge").classes("pal-badge")))
              .child(v::span().key("pdesc").classes("pal-card-desc").text(desc)));
    }

    return v::aside()
        .key("palette-panel")
        .id("palette-panel")
        .child(v::div()
                   .key("pal-hdr")
                   .classes("palette-hdr")
                   .child(v::span()
                              .key("pal-title")
                              .classes("palette-title")
                              .text(t("组件与蓝图库", "Component Palette")))
                   .child(v::button("×")
                              .key("btn-palette-close")
                              .id("btn-palette-close")
                              .classes("icon-sm-btn")
                              .on_click([this]() {
                                palette_open = false;
                                notify();
                              })))
        .child(v::div()
                   .key("pal-search-wrap")
                   .classes("palette-search-wrap")
                   .child(v::input()
                              .key("palette-search")
                              .id("palette-search")
                              .classes("sf-input")
                              .placeholder(t("搜索节点 / 协议 / 蓝图...", "Search nodes / frames..."))
                              .value(palette_search)
                              .on_change([this](const std::string &val) {
                                palette_search = val;
                                notify();
                              })))
        .child(v::div()
                   .key("pal-tabs")
                   .classes("palette-tabs")
                   .child(v::button(t("节点", "Nodes"))
                              .key("pal-tab-nodes")
                              .id("pal-tab-nodes")
                              .classes("seg-btn")
                              .class_if("active", palette_tab == "nodes")
                              .on_click([this]() {
                                palette_tab = "nodes";
                                notify();
                              }))
                   .child(v::button(t("框架", "Frames"))
                              .key("pal-tab-frames")
                              .id("pal-tab-frames")
                              .classes("seg-btn")
                              .class_if("active", palette_tab == "frames")
                              .on_click([this]() {
                                palette_tab = "frames";
                                notify();
                              }))
                   .child(v::button(t("标注", "Shapes"))
                              .key("pal-tab-shapes")
                              .id("pal-tab-shapes")
                              .classes("seg-btn")
                              .class_if("active", palette_tab == "shapes")
                              .on_click([this]() {
                                palette_tab = "shapes";
                                notify();
                              })))
        .child(std::move(list));
  }

  v::ViewNode render_canvas_controls() {
    const int zoom_pct = static_cast<int>(std::round(canvas.scale * 100.0f));
    return v::div()
        .key("canvas-controls")
        .id("canvas-controls")
        .child(v::button(t("漫游", "Pan"))
                   .key("mode-pan")
                   .id("mode-pan")
                   .classes("ctrl-btn")
                   .class_if("active", canvas.pointer_mode == PointerMode::Pan)
                   .on_click([this]() {
                     canvas.pointer_mode = PointerMode::Pan;
                     notify();
                   }))
        .child(v::button(t("框选", "Select"))
                   .key("mode-select")
                   .id("mode-select")
                   .classes("ctrl-btn")
                   .class_if("active", canvas.pointer_mode == PointerMode::Select)
                   .on_click([this]() {
                     canvas.pointer_mode = PointerMode::Select;
                     notify();
                   }))
        .child(v::div().key("csep").classes("pill-sep"))
        .child(v::button("-")
                   .key("btn-zoom-out")
                   .id("btn-zoom-out")
                   .classes("ctrl-btn")
                   .on_click([this]() {
                     const float vw = box ? box->viewport_width() : 1360.0f;
                     const float vh = box ? box->viewport_height() : 820.0f;
                     canvas.zoom_by(-0.12f, vw * 0.5f, vh * 0.5f);
                     notify();
                   }))
        .child(v::span()
                   .key("zoom-label")
                   .id("zoom-label")
                   .classes("zoom-label")
                   .text(std::to_string(zoom_pct) + "%"))
        .child(v::button("+")
                   .key("btn-zoom-in")
                   .id("btn-zoom-in")
                   .classes("ctrl-btn")
                   .on_click([this]() {
                     const float vw = box ? box->viewport_width() : 1360.0f;
                     const float vh = box ? box->viewport_height() : 820.0f;
                     canvas.zoom_by(0.12f, vw * 0.5f, vh * 0.5f);
                     notify();
                   }))
        .child(v::button(t("适配视图", "Fit"))
                   .key("btn-fit")
                   .id("btn-fit")
                   .classes("ctrl-btn")
                   .on_click([this]() { fit_view(); }));
  }

  v::ViewNode render_node_inspector(FlowNode &node) {
    const std::string node_id = node.id;
    const StreamContext ctx = state.resolve_stream_context(node.id);
    const std::string uri = state.build_node_uri(node);
    const std::string code_text =
        code_tab == "command" ? state.compile_node_cli(node) : state.build_node_context_json(node);

    flexUI::NativeCanvasWidget::Callbacks preview_cbs;
    preview_cbs.paint = [this, node_id](const flexUI::Element &elem,
                                        flexUI::RenderCommandList &cmd) {
      if (const auto *n = state.find_node(node_id)) {
        canvas.paint_stream_preview(state, *n, elem, cmd);
      }
    };

    auto chain_row = v::div().key("chain-row").classes("chain-row");
    chain_row.child(v::badge(ctx.codec + " · " + ctx.resolution)
                        .key("ch-spec")
                        .classes("chain-pill"));
    chain_row.child(v::badge(std::to_string(ctx.latency_ms) + "ms")
                        .key("ch-lat")
                        .classes("chain-pill"));
    for (const auto &proc : ctx.active_processors) {
      chain_row.child(v::badge(proc.badge + " " + proc.name)
                          .key("ch-" + proc.id)
                          .classes("chain-pill"));
    }

    auto scroll = v::div().key("insp-scroll").classes("insp-scroll");

    // Node Title
    scroll.child(
        v::div()
            .key("g-title")
            .classes("prop-group")
            .child(v::span().key("l").classes("prop-label").text(t("节点名称", "Node Title")))
            .child(v::input()
                       .key("prop-title-" + node_id)
                       .id("prop-title")
                       .classes("sf-input")
                       .value(node.title.pick(state.lang))
                       .on_change([this, node_id](const std::string &val) {
                         if (auto *n = state.find_node(node_id)) {
                           n->title.set(state.lang, val);
                           notify();
                         }
                       })));

    // Source / Router controls
    if (node.category == NodeCategory::Source) {
      scroll.child(
          v::div()
              .key("g-stream-id")
              .classes("prop-group")
              .child(v::span().key("l").classes("prop-label").text(t("流标识 Stream ID", "Stream ID")))
              .child(v::input()
                         .key("prop-stream-id-" + node_id)
                         .id("prop-stream-id")
                         .classes("sf-input")
                         .value(node.params.stream_id)
                         .on_change([this, node_id](const std::string &val) {
                           if (auto *n = state.find_node(node_id)) {
                             n->params.stream_id = val;
                             notify();
                           }
                         })));

      scroll.child(
          v::div()
              .key("g-scene")
              .classes("prop-group")
              .child(v::span().key("l").classes("prop-label").text(t("模拟视频源场景", "Simulated Scene")))
              .child(v::dropdown()
                         .key("prop-scene-" + node_id)
                         .id("prop-scene")
                         .classes("sf-dropdown")
                         .option(t("园区道路卡口 (Road)", "Campus Road Gate"), "road")
                         .option(t("智能仓储分拣 (Warehouse)", "Smart Warehouse"), "warehouse")
                         .value(node.params.scene)
                         .on_change([this, node_id](const std::string &val) {
                           if (auto *n = state.find_node(node_id)) {
                             n->params.scene = val;
                             notify();
                           }
                         })));
    } else if (node.category == NodeCategory::Router) {
      for (const auto &output : node.out_ports) {
        if (output.id == "out_http") continue;
        auto choices = v::dropdown().key("route-select").classes("sf-dropdown")
            .option(t("自动选择单一输入", "Use the only connected input"), "");
        for (const auto &input : node.in_ports) {
          choices.option(input.label, input.id);
        }
        const auto route = node.router_routes.find(output.id);
        choices.value(route == node.router_routes.end() ? "" : route->second)
            .on_change([this, node_id, output_id = output.id](const std::string &input_id) {
              if (auto *n = state.find_node(node_id)) {
                if (input_id.empty()) n->router_routes.erase(output_id);
                else n->router_routes[output_id] = input_id;
                edited();
              }
            });
        scroll.child(v::div().key("route-" + output.id).classes("prop-group")
            .child(v::span().key("l").classes("prop-label").text(output.label))
            .child(std::move(choices)));
      }
      scroll.child(
          v::div()
              .key("g-hook")
              .classes("prop-group")
              .child(v::span().key("l").classes("prop-label").text("GOWVP Hook URL"))
              .child(v::input()
                         .key("prop-hook-" + node_id)
                         .id("prop-hook-url")
                         .classes("sf-input")
                         .value(node.params.hook_url)
                         .on_change([this, node_id](const std::string &val) {
                           if (auto *n = state.find_node(node_id)) {
                             n->params.hook_url = val;
                             notify();
                           }
                         })));
      scroll.child(
          v::checkbox(t("启用 GOP 首帧秒开缓存", "Enable GOP Instant-Play Cache"),
                      node.params.gop_cache)
              .key("prop-gop-" + node_id)
              .id("prop-gop-cache")
              .classes("sf-check")
              .on_toggle([this, node_id](bool checked) {
                if (auto *n = state.find_node(node_id)) {
                  n->params.gop_cache = checked;
                  notify();
                }
              }));
    } else if (node.subtype == "app_transcode") {
      scroll.child(
          v::div()
              .key("g-codec")
              .classes("prop-group")
              .child(v::span().key("l").classes("prop-label").text(t("目标编码器 Video Codec", "Video Codec")))
              .child(v::dropdown()
                         .key("prop-codec-" + node_id)
                         .id("prop-codec")
                         .classes("sf-dropdown")
                         .option("H.264 (AVC / WebRTC Safe)", "H.264")
                         .option("H.265 (HEVC / High Compression)", "H.265")
                         .value(node.params.codec)
                         .on_change([this, node_id](const std::string &val) {
                           if (auto *n = state.find_node(node_id)) {
                             n->params.codec = val;
                             notify();
                           }
                         })));

      scroll.child(
          v::div()
              .key("g-res")
              .classes("prop-group")
              .child(v::span().key("l").classes("prop-label").text(t("输出分辨率", "Output Resolution")))
              .child(v::dropdown()
                         .key("prop-res-" + node_id)
                         .id("prop-resolution")
                         .classes("sf-dropdown")
                         .option("1920x1080 (1080p)", "1920x1080")
                         .option("1280x720 (720p)", "1280x720")
                         .option("854x480 (480p)", "854x480")
                         .value(node.params.resolution)
                         .on_change([this, node_id](const std::string &val) {
                           if (auto *n = state.find_node(node_id)) {
                             n->params.resolution = val;
                             notify();
                           }
                         })));

      scroll.child(
          v::div()
              .key("g-br")
              .classes("prop-group")
              .child(v::span()
                         .key("l")
                         .classes("prop-label")
                         .text(t("目标码率: ", "Target Bitrate: ") +
                               std::to_string(node.params.bitrate_kbps) + " kbps"))
              .child(v::slider(500.0f, 8000.0f, static_cast<float>(node.params.bitrate_kbps), 100.0f)
                         .key("prop-bitrate-" + node_id)
                         .id("prop-bitrate")
                         .classes("sf-slider")
                         .on_number_change([this, node_id](float val) {
                           if (auto *n = state.find_node(node_id)) {
                             n->params.bitrate_kbps = static_cast<int>(std::round(val));
                             notify();
                           }
                         })));
    } else if (node.subtype == "app_ai") {
      scroll.child(
          v::checkbox(t("绘制 YOLOv8 检测框", "Draw YOLOv8 Detection Boxes"),
                      node.params.ai_draw_boxes)
              .key("prop-ai-boxes-" + node_id)
              .id("prop-ai-boxes")
              .classes("sf-check")
              .on_toggle([this, node_id](bool checked) {
                if (auto *n = state.find_node(node_id)) {
                  n->params.ai_draw_boxes = checked;
                  notify();
                }
              }));
      char conf_buf[32];
      std::snprintf(conf_buf, sizeof(conf_buf), "%.2f", static_cast<double>(node.params.ai_conf));
      scroll.child(
          v::div()
              .key("g-aiconf")
              .classes("prop-group")
              .child(v::span()
                         .key("l")
                         .classes("prop-label")
                         .text(t("置信度阈值: ", "Confidence Threshold: ") + std::string(conf_buf)))
              .child(v::slider(0.15f, 0.90f, node.params.ai_conf, 0.05f)
                         .key("prop-ai-conf-" + node_id)
                         .id("prop-ai-conf")
                         .classes("sf-slider")
                         .on_number_change([this, node_id](float val) {
                           if (auto *n = state.find_node(node_id)) {
                             n->params.ai_conf = val;
                             notify();
                           }
                         })));
    } else if (node.subtype == "app_osd") {
      scroll.child(
          v::div()
              .key("g-osdtext")
              .classes("prop-group")
              .child(v::span().key("l").classes("prop-label").text(t("水印文字", "Watermark Text")))
              .child(v::input()
                         .key("prop-osd-text-" + node_id)
                         .id("prop-osd-text")
                         .classes("sf-input")
                         .value(node.params.osd_text)
                         .on_change([this, node_id](const std::string &val) {
                           if (auto *n = state.find_node(node_id)) {
                             n->params.osd_text = val;
                             notify();
                           }
                         })));
      scroll.child(
          v::div()
              .key("g-osdpos")
              .classes("prop-group")
              .child(v::span().key("l").classes("prop-label").text(t("水印位置", "OSD Position")))
              .child(v::dropdown()
                         .key("prop-osd-pos-" + node_id)
                         .id("prop-osd-pos")
                         .classes("sf-dropdown")
                         .option(t("右上角 (Top-Right)", "Top-Right"), "top-right")
                         .option(t("左上角 (Top-Left)", "Top-Left"), "top-left")
                         .option(t("左下角 (Bottom-Left)", "Bottom-Left"), "bottom-left")
                         .value(node.params.osd_position)
                         .on_change([this, node_id](const std::string &val) {
                           if (auto *n = state.find_node(node_id)) {
                             n->params.osd_position = val;
                             notify();
                           }
                         })));
      scroll.child(
          v::checkbox(t("叠加实时时钟时间戳", "Overlay Live Timestamp"), node.params.osd_timestamp)
              .key("prop-osd-ts-" + node_id)
              .id("prop-osd-ts")
              .classes("sf-check")
              .on_toggle([this, node_id](bool checked) {
                if (auto *n = state.find_node(node_id)) {
                  n->params.osd_timestamp = checked;
                  notify();
                }
              }));
    } else if (node.subtype == "app_privacy") {
      scroll.child(
          v::div()
              .key("g-privreg")
              .classes("prop-group")
              .child(v::span().key("l").classes("prop-label").text(t("脱敏区域 ROI", "Mask Region")))
              .child(v::dropdown()
                         .key("prop-priv-region-" + node_id)
                         .id("prop-priv-region")
                         .classes("sf-dropdown")
                         .option(t("画面中央区域 (Center)", "Center Zone"), "center")
                         .option(t("左侧车道 (Left Lane)", "Left Lane"), "left-lane")
                         .option(t("右侧闸口 (Right Gate)", "Right Gate"), "right-gate")
                         .value(node.params.privacy_region)
                         .on_change([this, node_id](const std::string &val) {
                           if (auto *n = state.find_node(node_id)) {
                             n->params.privacy_region = val;
                             notify();
                           }
                         })));
      scroll.child(
          v::div()
              .key("g-privmos")
              .classes("prop-group")
              .child(v::span()
                         .key("l")
                         .classes("prop-label")
                         .text(t("马赛克块尺寸: ", "Mosaic Block Size: ") +
                               std::to_string(node.params.mosaic_size) + "px"))
              .child(v::slider(6.0f, 28.0f, static_cast<float>(node.params.mosaic_size), 2.0f)
                         .key("prop-priv-mosaic-" + node_id)
                         .id("prop-priv-mosaic")
                         .classes("sf-slider")
                         .on_number_change([this, node_id](float val) {
                           if (auto *n = state.find_node(node_id)) {
                             n->params.mosaic_size = static_cast<int>(std::round(val));
                             notify();
                           }
                         })));
    } else if (node.subtype == "app_filter") {
      scroll.child(
          v::div()
              .key("g-flt")
              .classes("prop-group")
              .child(v::span().key("l").classes("prop-label").text(t("画面滤镜", "Color Filter")))
              .child(v::dropdown()
                         .key("prop-filter-" + node_id)
                         .id("prop-filter")
                         .classes("sf-dropdown")
                         .option(t("原始色彩 (Normal)", "Normal"), "normal")
                         .option(t("高对比度增强 (Contrast)", "High Contrast"), "contrast")
                         .option(t("夜视灰度 (Grayscale)", "Grayscale"), "grayscale")
                         .value(node.params.filter)
                         .on_change([this, node_id](const std::string &val) {
                           if (auto *n = state.find_node(node_id)) {
                             n->params.filter = val;
                             notify();
                           }
                         })));
      scroll.child(
          v::div()
              .key("g-gain")
              .classes("prop-group")
              .child(v::span()
                         .key("l")
                         .classes("prop-label")
                         .text(t("音频增益: ", "Audio Gain: ") +
                               std::to_string(node.params.audio_gain_db) + " dB"))
              .child(v::slider(-12.0f, 12.0f, static_cast<float>(node.params.audio_gain_db), 1.0f)
                         .key("prop-audio-gain-" + node_id)
                         .id("prop-audio-gain")
                         .classes("sf-slider")
                         .on_number_change([this, node_id](float val) {
                           if (auto *n = state.find_node(node_id)) {
                             n->params.audio_gain_db = static_cast<int>(std::round(val));
                             notify();
                           }
                         })));
    } else if (node.subtype == "out_hls") {
      scroll.child(
          v::div()
              .key("g-hls")
              .classes("prop-group")
              .child(v::span()
                         .key("l")
                         .classes("prop-label")
                         .text(t("切片时长: ", "HLS Segment: ") +
                               std::to_string(node.params.hls_segment_sec) + "s"))
              .child(v::slider(1.0f, 10.0f, static_cast<float>(node.params.hls_segment_sec), 1.0f)
                         .key("prop-hls-sec-" + node_id)
                         .id("prop-hls-sec")
                         .classes("sf-slider")
                         .on_number_change([this, node_id](float val) {
                           if (auto *n = state.find_node(node_id)) {
                             n->params.hls_segment_sec = static_cast<int>(std::round(val));
                             notify();
                           }
                         })));
    } else if (node.subtype == "out_record") {
      scroll.child(
          v::div()
              .key("g-recmin")
              .classes("prop-group")
              .child(v::span()
                         .key("l")
                         .classes("prop-label")
                         .text(t("录像分片: ", "Segment Length: ") +
                               std::to_string(node.params.segment_minutes) + " min"))
              .child(v::slider(5.0f, 60.0f, static_cast<float>(node.params.segment_minutes), 5.0f)
                         .key("prop-rec-min-" + node_id)
                         .id("prop-rec-min")
                         .classes("sf-slider")
                         .on_number_change([this, node_id](float val) {
                           if (auto *n = state.find_node(node_id)) {
                             n->params.segment_minutes = static_cast<int>(std::round(val));
                             notify();
                           }
                         })));
    } else if (node.subtype == "out_rtmp_cdn") {
      scroll.child(
          v::div()
              .key("g-cdn")
              .classes("prop-group")
              .child(v::span().key("l").classes("prop-label").text("CDN RTMP Base URL"))
              .child(v::input()
                         .key("prop-cdn-url-" + node_id)
                         .id("prop-cdn-url")
                         .classes("sf-input")
                         .value(node.params.cdn_url)
                         .on_change([this, node_id](const std::string &val) {
                           if (auto *n = state.find_node(node_id)) {
                             n->params.cdn_url = val;
                             notify();
                           }
                         })));
    }

    // Derived URI Readout
    scroll.child(
        v::div()
            .key("g-uri")
            .classes("prop-group")
            .child(v::span().key("l").classes("prop-label").text(t("派生流地址 URI", "Derived Stream URI")))
            .child(v::input()
                       .key("prop-derived-uri")
                       .id("prop-derived-uri")
                       .classes("sf-input")
                       .readonly(true)
                       .value(uri)));

    // Context JSON / FFmpeg CLI Tabs
    scroll.child(
        v::div()
            .key("code-card")
            .classes("code-card")
            .child(v::div()
                       .key("code-tabs")
                       .classes("code-tabs")
                       .child(v::button(t("流上下文 JSON", "Context JSON"))
                                  .key("code-tab-context")
                                  .id("code-tab-context")
                                  .classes("seg-btn")
                                  .class_if("active", code_tab == "context")
                                  .on_click([this]() {
                                    code_tab = "context";
                                    notify();
                                  }))
                       .child(v::button(t("FFmpeg CLI", "FFmpeg CLI"))
                                  .key("code-tab-command")
                                  .id("code-tab-command")
                                  .classes("seg-btn")
                                  .class_if("active", code_tab == "command")
                                  .on_click([this]() {
                                    code_tab = "command";
                                    notify();
                                  })))
            .child(v::textarea()
                       .key("code-output")
                       .id("code-output")
                       .classes("code-box")
                       .readonly(true)
                       .value(code_text)));

    return v::aside()
        .key("inspector-drawer")
        .id("inspector-drawer")
        .child(v::div()
                   .key("insp-hdr")
                   .classes("insp-hdr")
                   .child(v::div()
                              .key("hl")
                              .classes("insp-hdr-left")
                              .child(v::span()
                                         .key("ititle")
                                         .id("insp-title")
                                         .classes("insp-title")
                                         .text(node.title.pick(state.lang)))
                              .child(v::span()
                                         .key("isub")
                                         .classes("insp-sub")
                                         .text(node.badge + " · " + node.subtitle.pick(state.lang))))
                   .child(v::button("×")
                              .key("btn-insp-close")
                              .id("btn-insp-close")
                              .classes("icon-sm-btn")
                              .on_click([this]() {
                                state.clear_selection();
                                notify();
                              })))
        .child(v::div()
                   .key("preview-wrap")
                   .classes("preview-wrap")
                   .child(v::canvas(std::move(preview_cbs), "canvas")
                              .key("stream-preview")
                              .id("stream-preview"))
                   .child(std::move(chain_row)))
        .child(std::move(scroll))
        .child(v::div()
                   .key("insp-footer")
                   .classes("insp-footer")
                   .when(node.category == NodeCategory::App, [&]() {
                     return v::button(node.bypassed ? t("恢复节点", "Resume")
                                                    : t("旁路直通", "Bypass"))
                         .key("btn-bypass")
                         .id("btn-bypass")
                         .classes("foot-btn grow")
                         .class_if("amber", node.bypassed)
                         .on_click([this, node_id]() {
                           state.toggle_bypass_node(node_id);
                           notify();
                         });
                   })
                   .child(v::button(t("复制 URI", "Copy URI"))
                              .key("btn-copy-uri")
                              .id("btn-copy-uri")
                              .classes("foot-btn grow")
                              .on_click([this, uri]() {
                                copy_text(uri, "已复制流地址 URI", "Copied stream URI");
                              }))
                   .child(v::button(t("删除", "Delete"))
                              .key("btn-delete-node")
                              .id("btn-delete-node")
                              .classes("foot-btn danger")
                              .disabled(node.locked)
                              .on_click([this, node_id]() {
                                state.delete_node_with_undo(node_id);
                                notify();
                              })));
  }

  v::ViewNode render_frame_inspector(GroupFrame &frame) {
    const std::string frame_id = frame.id;
    const auto members = state.nodes_inside_frame(frame);
    auto theme_row = v::div().key("frame-themes").classes("chain-row");
    for (const auto &tk : frame_theme_keys()) {
      const auto &th = frame_theme(tk);
      theme_row.child(v::button(th.label)
                          .key("ft-" + tk)
                          .classes("ctrl-btn")
                          .class_if("active", frame.theme == tk)
                          .on_click([this, frame_id, tk]() {
                            if (auto *f = state.find_frame(frame_id)) {
                              f->theme = tk;
                              notify();
                            }
                          }));
    }

    return v::aside()
        .key("inspector-drawer")
        .id("inspector-drawer")
        .child(v::div()
                   .key("insp-hdr")
                   .classes("insp-hdr")
                   .child(v::div()
                              .key("hl")
                              .classes("insp-hdr-left")
                              .child(v::span()
                                         .key("ititle")
                                         .id("insp-title")
                                         .classes("insp-title")
                                         .text(frame.title.pick(state.lang)))
                              .child(v::span()
                                         .key("isub")
                                         .classes("insp-sub")
                                         .text(t("逻辑分组框架 · ", "Logic Group Frame · ") +
                                               std::to_string(members.size()) +
                                               t(" 个成员节点", " nodes"))))
                   .child(v::button("×")
                              .key("btn-insp-close")
                              .id("btn-insp-close")
                              .classes("icon-sm-btn")
                              .on_click([this]() {
                                state.clear_selection();
                                notify();
                              })))
        .child(v::div()
                   .key("insp-scroll")
                   .classes("insp-scroll")
                   .child(v::div()
                              .key("g-ftitle")
                              .classes("prop-group")
                              .child(v::span()
                                         .key("l")
                                         .classes("prop-label")
                                         .text(t("框架标题", "Frame Title")))
                              .child(v::input()
                                         .key("prop-frame-title-" + frame_id)
                                         .id("prop-frame-title")
                                         .classes("sf-input")
                                         .value(frame.title.pick(state.lang))
                                         .on_change([this, frame_id](const std::string &val) {
                                           if (auto *f = state.find_frame(frame_id)) {
                                             f->title.set(state.lang, val);
                                             notify();
                                           }
                                         })))
                   .child(v::div()
                              .key("g-ftheme")
                              .classes("prop-group")
                              .child(v::span()
                                         .key("l")
                                         .classes("prop-label")
                                         .text(t("配色主题", "Theme Color")))
                              .child(std::move(theme_row)))
                   .child(v::checkbox(t("锁定成员位置", "Lock Member Positions"),
                                      frame.lock_members)
                              .key("prop-frame-lock-" + frame_id)
                              .id("prop-frame-lock")
                              .classes("sf-check")
                              .on_toggle([this, frame_id](bool checked) {
                                if (auto *f = state.find_frame(frame_id)) {
                                  f->lock_members = checked;
                                  notify();
                                }
                              })))
        .child(v::div()
                   .key("insp-footer")
                   .classes("insp-footer")
                   .child(v::button(t("批量旁路", "Bypass All"))
                              .key("btn-frame-bypass")
                              .id("btn-frame-bypass")
                              .classes("foot-btn")
                              .on_click([this, frame_id]() {
                                state.batch_bypass_frame_nodes(frame_id);
                                notify();
                              }))
                   .child(v::button(t("复制", "Clone"))
                              .key("btn-frame-dup")
                              .id("btn-frame-dup")
                              .classes("foot-btn")
                              .on_click([this, frame_id]() {
                                state.duplicate_frame(frame_id);
                                notify();
                              }))
                   .child(v::button(t("解组", "Ungroup"))
                              .key("btn-frame-ungroup")
                              .id("btn-frame-ungroup")
                              .classes("foot-btn")
                              .on_click([this, frame_id]() {
                                state.ungroup_frame_only(frame_id);
                                notify();
                              }))
                   .child(v::button(t("删除整组", "Delete"))
                              .key("btn-frame-del")
                              .id("btn-frame-del")
                              .classes("foot-btn danger")
                              .on_click([this, frame_id]() {
                                state.delete_frame_and_contents(frame_id);
                                notify();
                              })));
  }

  v::ViewNode render_shape_inspector(CanvasShape &shape) {
    const std::string shape_id = shape.id;
    auto theme_row = v::div().key("shape-themes").classes("chain-row");
    for (const auto &tk : shape_theme_keys()) {
      const auto &th = shape_theme(tk);
      theme_row.child(v::button(th.label)
                          .key("st-" + tk)
                          .classes("ctrl-btn")
                          .class_if("active", shape.theme == tk)
                          .on_click([this, shape_id, tk]() {
                            if (auto *s = state.find_shape(shape_id)) {
                              s->theme = tk;
                              edited();
                            }
                          }));
    }

    return v::aside()
        .key("inspector-drawer")
        .id("inspector-drawer")
        .child(v::div()
                   .key("insp-hdr")
                   .classes("insp-hdr")
                   .child(v::div()
                              .key("hl")
                              .classes("insp-hdr-left")
                              .child(v::span()
                                         .key("ititle")
                                         .id("insp-title")
                                         .classes("insp-title")
                                         .text(shape.text.pick(state.lang)))
                              .child(v::span()
                                         .key("isub")
                                         .classes("insp-sub")
                                         .text(t("画布标注与图形", "Canvas Annotation / Shape"))))
                   .child(v::button("×")
                              .key("btn-insp-close")
                              .id("btn-insp-close")
                              .classes("icon-sm-btn")
                              .on_click([this]() {
                                state.clear_selection();
                                notify();
                              })))
        .child(v::div()
                   .key("insp-scroll")
                   .classes("insp-scroll")
                   .child(v::div()
                              .key("g-stext")
                              .classes("prop-group")
                              .child(v::span().key("l").classes("prop-label").text(t("主标题 / 内容", "Main Text")))
                              .child(v::input()
                                         .key("prop-shape-text-" + shape_id)
                                         .id("prop-shape-text")
                                         .classes("sf-input")
                                         .value(shape.text.pick(state.lang))
                                         .on_change([this, shape_id](const std::string &val) {
                                           if (auto *s = state.find_shape(shape_id)) {
                                             s->text.set(state.lang, val);
                                             edited();
                                           }
                                         })))
                   .child(v::div()
                              .key("g-ssub")
                              .classes("prop-group")
                              .child(v::span().key("l").classes("prop-label").text(t("说明文字", "Subtext")))
                              .child(v::input()
                                         .key("prop-shape-sub-" + shape_id)
                                         .id("prop-shape-subtext")
                                         .classes("sf-input")
                                         .value(shape.subtext.pick(state.lang))
                                         .on_change([this, shape_id](const std::string &val) {
                                           if (auto *s = state.find_shape(shape_id)) {
                                             s->subtext.set(state.lang, val);
                                             edited();
                                           }
                                         })))
                   .child(v::div()
                              .key("g-stheme")
                              .classes("prop-group")
                              .child(v::span().key("l").classes("prop-label").text(t("配色主题", "Theme")))
                              .child(std::move(theme_row)))
                   .child(v::checkbox(t("置于节点前景层", "Render Above Nodes"), shape.front_layer)
                              .key("prop-shape-front-" + shape_id)
                              .id("prop-shape-front")
                              .classes("sf-check")
                              .on_toggle([this, shape_id](bool checked) {
                                if (auto *s = state.find_shape(shape_id)) {
                                  s->front_layer = checked;
                                  edited();
                                }
                              })))
        .child(v::div()
                   .key("insp-footer")
                   .classes("insp-footer")
                   .child(v::button(t("复制", "Duplicate"))
                              .key("btn-shape-dup")
                              .id("btn-shape-dup")
                              .classes("foot-btn grow")
                              .on_click([this, shape_id]() {
                                state.duplicate_shape(shape_id);
                                notify();
                              }))
                   .child(v::button(t("删除", "Delete"))
                              .key("btn-shape-del")
                              .id("btn-shape-del")
                              .classes("foot-btn danger")
                              .on_click([this, shape_id]() {
                                state.delete_shape_with_undo(shape_id);
                                notify();
                              })));
  }

  v::ViewNode render_dag_modal() {
    const std::string cli = state.build_global_cli();
    const std::string dag_json = state.build_global_dag_json();
    return v::div()
        .key("dag-modal")
        .id("dag-modal")
        .classes("modal-backdrop")
        .child(v::div()
                   .key("dag-card")
                   .classes("modal-card")
                   .child(v::div()
                              .key("dag-hdr")
                              .classes("modal-hdr")
                              .child(v::span()
                                         .key("t")
                                         .classes("modal-title")
                                         .text(t("全局管线编译 (FFmpeg CLI + GOWVP DAG v2.6)",
                                                 "Global Pipeline Compiler (FFmpeg CLI + GOWVP DAG v2.6)")))
                              .child(v::button("×")
                                         .key("btn-dag-close")
                                         .id("btn-dag-close")
                                         .classes("icon-sm-btn")
                                         .on_click([this]() {
                                           show_dag_modal = false;
                                           notify();
                                         })))
                   .child(v::div()
                              .key("dag-body")
                              .classes("modal-body")
                              .child(v::div()
                                         .key("g-cli")
                                         .classes("prop-group")
                                         .child(v::span()
                                                    .key("l")
                                                    .classes("prop-label")
                                                    .text(t("全局转码与推流命令 (FFmpeg)", "Global FFmpeg CLI")))
                                         .child(v::textarea()
                                                    .key("dag-cli-output")
                                                    .id("dag-cli-output")
                                                    .classes("modal-code")
                                                    .readonly(true)
                                                    .value(cli)))
                              .child(v::div()
                                         .key("g-json")
                                         .classes("prop-group")
                                         .child(v::span()
                                                    .key("l")
                                                    .classes("prop-label")
                                                    .text(t("GOWVP / ZLMediaKit 拓扑配置 JSON", "GOWVP DAG JSON")))
                                         .child(v::textarea()
                                                    .key("dag-json-output")
                                                    .id("dag-json-output")
                                                    .classes("modal-code")
                                                    .readonly(true)
                                                    .value(dag_json))))
                   .child(v::div()
                              .key("dag-foot")
                              .classes("insp-footer")
                              .child(v::button(t("复制 FFmpeg CLI", "Copy FFmpeg CLI"))
                                         .key("btn-copy-cli")
                                         .id("btn-copy-cli")
                                         .classes("foot-btn grow")
                                         .on_click([this, cli]() {
                                           copy_text(cli, "已复制 FFmpeg CLI", "Copied FFmpeg CLI");
                                         }))
                              .child(v::button(t("复制 DAG JSON", "Copy DAG JSON"))
                                         .key("btn-copy-json")
                                         .id("btn-copy-json")
                                         .classes("foot-btn primary grow")
                                         .on_click([this, dag_json]() {
                                           copy_text(dag_json, "已复制 GOWVP DAG JSON",
                                                     "Copied GOWVP DAG JSON");
                                         }))));
  }

  v::ViewNode render_project_modal() {
    struct PresetCard {
      const char *id;
      const char *title_zh;
      const char *title_en;
      const char *desc_zh;
      const char *desc_en;
    };
    static const PresetCard kPresets[] = {
        {"default", "默认多协议流媒体工程", "Default Multi-Protocol Pipeline",
         "RTMP 经 AI/OSD 到 WebRTC，RTSP 经转码到 HLS 和录像",
         "RTMP through AI/OSD to WebRTC, RTSP through transcode to HLS and archive"},
        {"gb_security", "GB28181 安防 AI 脱敏归档模板", "GB28181 Security AI & Privacy Archive",
         "国标监控接入 → YOLOv8 AI 检测 + ROI 隐私马赛克 → WebRTC 值守预览 + MP4 录像",
         "GB28181 ingest -> YOLOv8 AI + ROI Privacy Mask -> WebRTC Watch + MP4 Archive"},
        {"live_abr", "低延迟直播多码率分发模板", "Low-Latency Live ABR CDN",
         "SRT 广电推流 → 水印 OSD + 720p H.264 转码 → HLS + CDN 转推",
         "SRT broadcast ingest -> OSD + 720p H.264 -> HLS and RTMP CDN"},
        {"blank", "空白工程 (仅核心路由)", "Blank Pipeline (Core Router Only)",
         "保留核心 GOWVP & ZLMediaKit 媒体路由引擎，自由从左侧组件库搭建流媒体拓扑",
         "Starts with core GOWVP & ZLMediaKit router; drag or click nodes from palette"},
    };

    auto body = v::div().key("proj-body").classes("modal-body");
    if (!pending_preset.empty()) {
      body.child(v::span().key("replace-message").text(t("切换模板后，当前工程编辑将丢失。",
                                                     "Switching templates discards edits to the current pipeline.")))
          .child(v::div().key("replace-actions").classes("preset-actions")
              .child(v::button(t("取消", "Cancel")).key("btn-preset-cancel").id("btn-preset-cancel")
                  .classes("foot-btn").on_click([this]() {
                    pending_preset.clear();
                    notify();
                  }))
              .child(v::button(t("放弃编辑并切换", "Discard and Switch"))
                  .key("btn-preset-confirm").id("btn-preset-confirm").classes("foot-btn danger")
                  .on_click([this]() { switch_template(pending_preset); })));
    } else {
      for (const auto &p : kPresets) {
        const std::string pid = p.id;
        body.child(
            v::pressable()
                .key("preset-" + pid)
                .id("preset-" + pid)
                .classes("preset-card")
                .on_click([this, pid]() {
                  if (state.dirty) {
                    pending_preset = pid;
                    notify();
                  } else {
                    switch_template(pid);
                  }
                })
                .child(v::span()
                           .key("pt")
                           .classes("pal-card-title")
                           .text(t(p.title_zh, p.title_en)))
                .child(v::span()
                           .key("pd")
                           .classes("pal-card-desc")
                           .text(t(p.desc_zh, p.desc_en))));
      }
    }

    return v::div()
        .key("project-modal")
        .id("project-modal")
        .classes("modal-backdrop")
        .child(v::div()
                   .key("proj-card")
                   .classes("modal-card")
                   .child(v::div()
                              .key("proj-hdr")
                              .classes("modal-hdr")
                              .child(v::span()
                                         .key("t")
                                         .classes("modal-title")
                                         .text(t("切换工程模板", "Switch Pipeline Template")))
                              .child(v::button("×")
                                         .key("btn-proj-close")
                                         .id("btn-proj-close")
                                         .classes("icon-sm-btn")
                                         .on_click([this]() {
                                           pending_preset.clear();
                                           show_project_modal = false;
                                           notify();
                                         })))
                   .child(std::move(body)));
  }

  void switch_template(const std::string &preset) {
    state.load_preset(preset);
    pending_preset.clear();
    show_project_modal = false;
    fit_view();
  }

  v::ViewNode render() {
    flexUI::NativeCanvasWidget::Callbacks canvas_cbs;
    canvas_cbs.paint = [this](const flexUI::Element &elem, flexUI::RenderCommandList &cmd) {
      canvas.paint_pipeline(state, elem, cmd);
    };
    canvas_cbs.input = [this](flexUI::NativeCanvasWidget &widget, const flexUI::Event &event,
                              flexUI::Element &elem) -> bool {
      return canvas.handle_input(state, widget, event, elem, [this]() {
        if (compact() && inspector_open()) palette_open = false;
        show_more = false;
        notify();
      });
    };

    FlowNode *sel_node = state.find_node(state.selected_node_id);
    GroupFrame *sel_frame = sel_node ? nullptr : state.find_frame(state.selected_frame_id);
    CanvasShape *sel_shape =
        (sel_node || sel_frame) ? nullptr : state.find_shape(state.selected_shape_id);
    const bool narrow = compact();
    const bool show_inspector = !narrow || !palette_open;

    auto dock_left = v::div()
                         .key("dock-left")
                         .classes("dock-left")
                         .when(palette_open, [&]() { return render_palette(); })
                         .when(!narrow && !palette_open,
                               [&]() { return v::div().key("dock-spacer").classes("dock-spacer"); })
                         .when(!narrow, [&]() { return render_canvas_controls(); });

    auto dock_right =
        v::div()
            .key("dock-right")
            .classes("dock-right")
            .when(show_inspector && sel_node, [&]() { return render_node_inspector(*sel_node); })
            .when(show_inspector && sel_frame, [&]() { return render_frame_inspector(*sel_frame); })
            .when(show_inspector && sel_shape, [&]() { return render_shape_inspector(*sel_shape); });

    auto dock = v::div().key("dock-overlay").id("dock-overlay");
    if (narrow) {
      dock.child(v::div().key("compact-panels").classes("compact-panels")
                     .when(palette_open, [&]() { return std::move(dock_left); })
                     .when(show_inspector && (sel_node || sel_frame || sel_shape),
                           [&]() { return std::move(dock_right); }))
          .child(render_canvas_controls());
    } else {
      dock.child(std::move(dock_left)).child(std::move(dock_right));
    }

    return v::div()
        .key("sf-shell")
        .id("sf-shell")
        .classes(narrow ? "compact" : "")
        .child(v::canvas(std::move(canvas_cbs), "canvas")
                   .key("pipeline-canvas")
                   .id("pipeline-canvas"))
        .child(render_top_bar())
        .child(std::move(dock))
        .when(show_dag_modal, [&]() { return render_dag_modal(); })
        .when(show_project_modal, [&]() { return render_project_modal(); })
        .when(!state.toast_message.empty(), [&]() {
          return v::div()
              .key("toast-bar")
              .id("toast-bar")
              .child(v::div()
                         .key("toast-pill")
                         .classes("toast-pill")
                         .child(v::span()
                                    .key("toast-msg")
                                    .classes("toast-msg")
                                    .text(state.toast_message))
                         .when(state.toast_has_undo, [&]() {
                           return v::button(t("撤销 Undo", "Undo"))
                               .key("btn-undo")
                               .id("btn-undo")
                               .classes("toast-undo")
                               .on_click([this]() {
                                 state.undo_last_delete();
                                 notify();
                               });
                         }));
        });
  }
};

// ========== Automated End-to-End Smoke Verification ==========

void require(bool condition, const std::string &message) {
  if (!condition) {
    throw std::runtime_error(message);
  }
}

void run_smoke(flexUI::GCanvasWindowHost &host, StreamFlowApp &app, v::ViewMount &mount) {
  auto &box = host.application().box();
  auto flush_and_pump = [&]() {
    mount.flush_if_dirty();
    const auto pumped = host.pump_once(0);
    require(static_cast<bool>(pumped), "pump_once failed: " + pumped.error.message);
  };

  auto click_id = [&](const std::string &id) {
    flush_and_pump();
    auto *elem = box.query_selector("#" + id);
    require(elem != nullptr && elem->parent_elem() != nullptr, "Missing element #" + id);
    const float cx = elem->absolute_x() + elem->width() * 0.5f;
    const float cy = elem->absolute_y() + elem->height() * 0.5f;
    auto move = flexUI::Event::mouse_move(cx, cy);
    auto down = flexUI::Event::mouse_down(cx, cy, flexUI::MouseButton::Left);
    auto up = flexUI::Event::mouse_up(cx, cy, flexUI::MouseButton::Left);
    box.dispatch_event(move);
    box.dispatch_event(down);
    box.dispatch_event(up);
  };

  if (app.compact()) {
    app.tick(0.0);
    flush_and_pump();
    const auto *controls = box.query_selector("#canvas-controls");
    require(controls && controls->absolute_y() > box.viewport_height() - 70 &&
            controls->absolute_x() + controls->width() <= box.viewport_width(),
            "Compact canvas controls should fit along the bottom");
    click_id("btn-more");
    flush_and_pump();
    const auto *language = box.query_selector("#btn-lang");
    require(language && language->absolute_x() >= 0 &&
            language->absolute_x() + language->width() <= box.viewport_width(),
            "Compact overflow clipped the language switch");
    require(box.query_selector("#btn-layout"), "Compact menu omitted Auto-Layout");
    click_id("btn-layout");
    flush_and_pump();
    require(!box.query_selector("#more-menu"), "Compact overflow did not close after using an action");
    app.state.select_node("out_webrtc_1");
    mount.mark_dirty();
    flush_and_pump();
    const auto *inspector = box.query_selector("#inspector-drawer");
    require(inspector && inspector->height() > 100 && !box.query_selector("#palette-panel"),
            "Compact selection should show only the inspector");
    click_id("btn-palette");
    flush_and_pump();
    const auto *palette = box.query_selector("#palette-panel");
    require(palette && palette->height() > 100 && !box.query_selector("#inspector-drawer"),
            "Opening the compact palette should hide the inspector");
    return;
  }

  // 1. Initial mount & default multi-protocol preset integrity.
  flush_and_pump();
  app.fit_view();
  flush_and_pump();
  require(app.state.nodes.size() == 10, "Default preset should have 10 nodes");
  require(app.state.edges.size() == 9, "Default preset should have 9 edges");
  require(app.state.frames.size() == 1, "Default preset should have 1 group frame");
  require(app.state.shapes.size() == 2, "Default preset should have 2 canvas shapes");
  require(box.query_selector("#pipeline-canvas") != nullptr, "Missing #pipeline-canvas");
  require(box.query_selector("#conflict-chip") == nullptr, "Default preset must have 0 conflicts");
  require(app.state.resolve_stream_context("out_webrtc_1").base_stream_id == "cam01" &&
          app.state.resolve_stream_context("out_record_1").base_stream_id == "ipc_east",
          "Default buses did not follow their configured input ports");
  require(!app.state.connect_ports("app_osd_2", "out_v", "app_ai_1", "in_v"),
          "A cyclic rewire was accepted");
  require(app.state.edges.size() == 9 &&
          app.state.resolve_stream_context("out_webrtc_1").active_processors.size() == 2,
          "Rejecting a cyclic rewire changed the existing route");
  auto *frame = app.state.find_frame("frame_default_apps");
  auto *member = app.state.find_node("app_ai_1");
  auto *source = app.state.find_node("src_rtmp_1");
  frame->lock_members = true;
  const float member_x = member->x;
  const float source_x = source->x;
  float drag_x, drag_y;
  app.canvas.world_to_screen(member->x + 90.0f, member->y + 40.0f, drag_x, drag_y);
  auto drag_member = [&]() {
    auto down = flexUI::Event::mouse_down(drag_x, drag_y, flexUI::MouseButton::Left);
    auto move = flexUI::Event::mouse_move(drag_x + 24.0f, drag_y);
    auto up = flexUI::Event::mouse_up(drag_x + 24.0f, drag_y, flexUI::MouseButton::Left);
    box.dispatch_event(down);
    box.dispatch_event(move);
    box.dispatch_event(up);
  };
  drag_member();
  require(member->x == member_x && app.state.selected_node_id == member->id,
          "Locked frame member moved or became unselectable");
  app.state.clear_selection();
  app.state.multi_nodes = {member->id, source->id};
  drag_member();
  require(member->x == member_x && source->x != source_x,
          "Multi-selection drag did not respect locked membership");
  source->x = source_x;
  frame->lock_members = false;

  // 2. Selecting WebRTC sink mounts #inspector-drawer, #stream-preview, and derived URI.
  app.state.select_node("out_webrtc_1");
  mount.mark_dirty();
  flush_and_pump();
  require(box.query_selector("#inspector-drawer") != nullptr, "Inspector drawer did not open");
  require(box.query_selector("#stream-preview") != nullptr, "60fps stream preview canvas missing");
  auto *uri_elem = box.get_by_id("prop-derived-uri");
  require(uri_elem != nullptr, "Missing derived URI input");
  auto *uri_input = uri_elem->widget_as<flexUI::InputWidget>();
  require(uri_input && uri_input->text() == "webrtc://127.0.0.1:8000/live/cam01_ai_osd_app_osd_2",
          "Unexpected derived WebRTC URI: " + (uri_input ? uri_input->text() : "<null>"));

  // 3. H.265 -> WebRTC protocol conflict detection & Bypass resolution.
  auto *transcode = app.state.find_node("app_transcode_1");
  require(transcode != nullptr, "Missing app_transcode_1");
  transcode->params.codec = "H.265";
  require(app.state.connect_ports("app_transcode_1", "out_v", "out_webrtc_1", "in_sink"),
          "Failed to wire app_transcode_1 -> out_webrtc_1");
  mount.mark_dirty();
  flush_and_pump();
  require(box.query_selector("#conflict-chip") != nullptr,
          "H.265 -> WebRTC conflict chip did not appear");
  // Bypassing app_transcode_1 must clear the H.265 conflict!
  app.state.select_node("app_transcode_1");
  mount.mark_dirty();
  flush_and_pump();
  click_id("btn-bypass");
  flush_and_pump();
  require(transcode->bypassed, "Bypass button did not toggle bypassed state");
  require(box.query_selector("#conflict-chip") == nullptr,
          "Bypassing H.265 transcoder did not clear WebRTC conflict");
  require(app.state.connect_ports("app_osd_2", "out_v", "out_webrtc_1", "in_sink") &&
          app.state.edges.size() == 9, "Rewiring should replace the previous input connection");

  // 4. Palette search & placing a new node (`app_privacy`).
  const std::size_t count_before_add = app.state.nodes.size();
  app.palette_search = "Privacy";
  mount.mark_dirty();
  flush_and_pump();
  click_id("pal-app_privacy");
  flush_and_pump();
  require(app.state.nodes.size() == count_before_add + 1,
          "Clicking palette card did not add Privacy Mask node");
  const std::string added_id = app.state.selected_node_id;
  require(!added_id.empty() && app.state.find_node(added_id)->subtype == "app_privacy",
          "Newly added Privacy Mask node was not selected");

  // 5. Deferred node deletion + Undo toast restores node cleanly.
  click_id("btn-delete-node");
  flush_and_pump();
  require(app.state.nodes.size() == count_before_add, "Delete button did not remove node");
  require(box.query_selector("#btn-undo") != nullptr, "Undo toast button did not mount");
  click_id("btn-undo");
  flush_and_pump();
  require(app.state.nodes.size() == count_before_add + 1, "Undo button did not restore node");

  // 6. Global DAG & CLI modal produces valid GOWVP v2.6 JSON and FFmpeg command.
  click_id("btn-dag");
  flush_and_pump();
  require(box.query_selector("#dag-modal") != nullptr, "DAG modal did not open");
  auto *cli_ta = box.get_by_id("dag-cli-output")->widget_as<flexUI::TextAreaWidget>();
  auto *json_ta = box.get_by_id("dag-json-output")->widget_as<flexUI::TextAreaWidget>();
  require(cli_ta && cli_ta->text().find("ffmpeg") != std::string::npos,
          "Global FFmpeg CLI output missing ffmpeg command");
  require(json_ta != nullptr, "Missing DAG JSON textarea");
  const auto parsed = nlohmann::json::parse(json_ta->text());
  require(parsed["version"] == "gowvp-dag/v2.6", "Invalid GOWVP DAG schema version");
  click_id("btn-dag-close");
  flush_and_pump();
  require(box.query_selector("#dag-modal") == nullptr, "DAG modal did not close");

  // 7. Project template switch (`gb_security`), Auto-Layout, and Bilingual toggle.
  click_id("btn-projects");
  flush_and_pump();
  require(box.query_selector("#project-modal") != nullptr, "Project modal did not open");
  click_id("preset-gb_security");
  flush_and_pump();
  require(box.query_selector("#btn-preset-confirm") && app.state.find_node(added_id),
          "Dirty pipeline should be retained until template replacement is confirmed");
  click_id("btn-preset-cancel");
  flush_and_pump();
  require(app.state.find_node(added_id), "Cancelling template replacement discarded edits");
  click_id("preset-gb_security");
  click_id("btn-preset-confirm");
  flush_and_pump();
  require(box.query_selector("#project-modal") == nullptr, "Project modal did not close");
  require(app.state.nodes.size() == 8, "GB28181 security preset should have 8 nodes");
  auto *mask = app.state.find_node("app_mask_1");
  const auto *webrtc = app.state.find_node("out_rtc_1");
  const auto before = app.state.compile_node_cli(*webrtc);
  mask->params.privacy_region = "right-gate";
  mask->params.mosaic_size = 28;
  const auto cli = app.state.build_global_cli();
  const auto publish = cli.find("\nffmpeg ");
  require(before != app.state.compile_node_cli(*webrtc) &&
          cli.find("x=iw*0.620000") != std::string::npos &&
          cli.find("pixelize=w=28:h=28") != std::string::npos,
          "Privacy region and block size did not reach the filtergraph");
  require(publish != std::string::npos && cli.find("\nffmpeg ", publish + 1) == std::string::npos &&
          cli.find("out_record") != std::string::npos && cli.find("out_webrtc") != std::string::npos,
          "Shared branch should publish once while describing both sinks");
  const auto gb_dag = nlohmann::json::parse(app.state.build_global_dag_json());
  require(gb_dag["nodes"][4]["settings"]["mosaicSize"] == 28 &&
          gb_dag["nodes"][7]["settings"]["segmentMinutes"] == 15 &&
          gb_dag["nodes"][6]["streamPath"] == gb_dag["nodes"][7]["streamPath"],
          "DAG export omitted configured settings or shared stream path");
  click_id("btn-layout");
  flush_and_pump();
  const Lang lang_before = app.state.lang;
  click_id("btn-lang");
  flush_and_pump();
  require(app.state.lang != lang_before, "Language toggle did not switch language");
  click_id("btn-lang");
  flush_and_pump();
  require(app.state.lang == lang_before, "Second language toggle did not restore language");
}

} // namespace
} // namespace streamflow

int main(int argc, char **argv) {
  try {
    using namespace streamflow;
    const std::string_view mode = argc > 1 ? argv[1] : "";
    const bool compact_smoke = mode == "--compact-smoke";
    const bool smoke_test = mode == "--smoke" || compact_smoke;
    const auto assets = std::filesystem::absolute(argv[0]).parent_path() / "streamflow_assets";

    flexUI::DesktopApplicationBuilder builder;
    builder.widget_registry(flexUI::WidgetRegistry::builtins())
        .xml_entry(R"(<ui name="StreamFlow"><div id="mount"/></ui>)")
        .stylesheet(read_text_file(assets / "streamflow.css"));

    flexUI::GCanvasWindowHostConfig config;
    config.window.title = "StreamFlow — GOWVP & ZLMediaKit Media Pipeline Canvas";
    config.window.width = compact_smoke ? 320 : 1360;
    config.window.height = compact_smoke ? 680 : 820;
    config.window.visible = !smoke_test;
    config.window.backend = gcanvas::Backend::OpenGL;
    config.frame_mode = flexUI::GCanvasWindowHostFrameMode::Continuous;

    auto built = flexUI::GCanvasWindowHost::create(config, std::move(builder));
    if (!built) {
      throw std::runtime_error(built.error.message + " " + built.error.application_error.message);
    }

    auto &box = built.host->application().box();
    register_fonts(box);
    auto *host_mount = box.get_by_id("mount");
    if (!host_mount) {
      throw std::runtime_error("Missing #mount container");
    }

    StreamFlowApp app;
    app.box = &box;
    v::ViewMount mount(box, *host_mount, [&app]() { return app.render(); });
    app.mount = &mount;
    box.set_event_callback([&app](flexUI::Element &target, const flexUI::Event &event) {
      app.handle_global_key(target, event);
    });

    mount.render_now();
    app.fit_view();
    mount.flush_if_dirty();

    if (smoke_test) {
      run_smoke(*built.host, app, mount);
      const auto closed = built.host->request_close();
      const auto pumped = built.host->pump_once(0);
      if (!closed || !pumped) {
        throw std::runtime_error("StreamFlow shutdown failed");
      }
      std::cout << "FlexUI StreamFlow " << (compact_smoke ? "compact layout" : "pipeline") << " smoke passed\n";
      return 0;
    }

    const auto ran = built.host->run({
        [&](Clock::time_point, double dt) { app.tick(dt); },
        {},
    });
    if (!ran) {
      throw std::runtime_error(ran.error.message);
    }
    return 0;
  } catch (const std::exception &error) {
    std::cerr << "StreamFlow: " << error.what() << '\n';
    return 1;
  }
}
