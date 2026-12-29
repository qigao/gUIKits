#include "application.hpp"
#include <gUIkits/components/input_widget.h>
#include <gUIkits/components/textarea_widget.h>
#include <gUIkits/event.h>

namespace streamflow {
namespace {

void require(bool condition, const std::string &message) {
  if (!condition) {
    throw std::runtime_error(message);
  }
}

void verify_interactions(gUIkits::GCanvasWindowHost &host, StreamFlowApp &app, v::ViewMount &mount) {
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
    auto move = gUIkits::Event::mouse_move(cx, cy);
    auto down = gUIkits::Event::mouse_down(cx, cy, gUIkits::MouseButton::Left);
    auto up = gUIkits::Event::mouse_up(cx, cy, gUIkits::MouseButton::Left);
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
    auto down = gUIkits::Event::mouse_down(drag_x, drag_y, gUIkits::MouseButton::Left);
    auto move = gUIkits::Event::mouse_move(drag_x + 24.0f, drag_y);
    auto up = gUIkits::Event::mouse_up(drag_x + 24.0f, drag_y, gUIkits::MouseButton::Left);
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
  auto *uri_input = uri_elem->widget_as<gUIkits::InputWidget>();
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
  auto *cli_ta = box.get_by_id("dag-cli-output")->widget_as<gUIkits::TextAreaWidget>();
  auto *json_ta = box.get_by_id("dag-json-output")->widget_as<gUIkits::TextAreaWidget>();
  require(cli_ta && cli_ta->text().find("ffmpeg") != std::string::npos,
          "Global FFmpeg CLI output missing ffmpeg command");
  require(json_ta != nullptr, "Missing DAG JSON textarea");
  const auto parsed = gUIkits::JsonValue::parse(json_ta->text());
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
  const auto gb_dag = gUIkits::JsonValue::parse(app.state.build_global_dag_json());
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
    const bool compact = argc > 1 && std::string_view(argv[1]) == "compact";
    streamflow::with_application(argv[0], compact ? 320 : 1360, compact ? 680 : 820, false,
      [compact](auto &host, auto &app, auto &mount) {
      verify_interactions(host, app, mount);
      const auto closed = host.request_close();
      const auto pumped = host.pump_once(0);
      if (!closed || !pumped) {
        throw std::runtime_error("StreamFlow shutdown failed");
      }
      std::cout << "gUIkits StreamFlow " << (compact ? "compact layout" : "pipeline") << " checks passed\n";
      });
    return 0;
  } catch (const std::exception &error) {
    std::cerr << "StreamFlow tests: " << error.what() << '\n';
    return 1;
  }
}
