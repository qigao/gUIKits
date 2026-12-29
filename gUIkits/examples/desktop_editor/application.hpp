#pragma once

#include <gUIkits/components/registry.h>
#include "native_timeline_widget.h"
#include <charts/ui/graph_canvas_widget.h>
#include <charts/ui/graph_edit_document.h>

#include <gUIkits/application_toad.h>
#include <gUIkits/presets/daisyui.h>
#include <gUIkits/gcanvas_plugin_window_host.h>
#include <gUIkits/components/dropdown_widget.h>

#include <file/fs.h>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <gUIkits/json_value.h>
#include <new>
#include <memory>
#include <stdexcept>
#include <utility>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#ifndef GUIKITS_DESKTOP_EDITOR_ASSET_DIRECTORY_NAME
  #error GUIKITS_DESKTOP_EDITOR_ASSET_DIRECTORY_NAME must name the editor asset directory
#endif

#ifndef GUIKITS_DESKTOP_EDITOR_PLUGIN_RELATIVE_PATH
  #error GUIKITS_DESKTOP_EDITOR_PLUGIN_RELATIVE_PATH must locate the document service plugin
#endif

namespace {

constexpr std::uint64_t kMaximumAssetBytes = 1024U * 1024U;
constexpr int kWindowWidth = 928;
constexpr int kWindowHeight = 608;
constexpr auto kShutdownTimeout = std::chrono::seconds(1);

struct SourceBundle {
  std::string xml;
  std::string css;
  std::string script;
  std::vector<gUIkits::UiXmlModuleSource> modules;
};

int fail(std::string_view stage, std::string_view message) {
  std::cerr << "gUIkits desktop editor failed during " << stage << ": " << message << '\n';
  return EXIT_FAILURE;
}

bool read_bounded_file(const std::filesystem::path &path, std::string &output, std::string &error) {
  const auto native_path = path.generic_string();
  fs_stat_t metadata{};
  if (fs_stat(native_path.c_str(), &metadata) != 0 || !metadata.is_file) {
    error = "asset is not a readable regular file: " + native_path;
    return false;
  }
  if (metadata.size > kMaximumAssetBytes) {
    error = "asset exceeds the 1 MiB source limit: " + native_path;
    return false;
  }

  fs_buf_t bytes{};
  if (fs_read_file(native_path.c_str(), &bytes) != 0) {
    error = "could not read asset: " + native_path;
    return false;
  }
  if (bytes.len > kMaximumAssetBytes || (bytes.len != 0U && bytes.base == nullptr)) {
    fs_buf_free(&bytes);
    error = "asset changed or became invalid while being read: " + native_path;
    return false;
  }
  try {
    if (bytes.len == 0U) {
      output.clear();
    } else {
      output.assign(bytes.base, bytes.len);
    }
  } catch (const std::bad_alloc &) {
    fs_buf_free(&bytes);
    error = "could not allocate storage for asset: " + native_path;
    return false;
  }
  fs_buf_free(&bytes);
  return true;
}

bool load_sources(const std::filesystem::path &root, bool native_paint,
                  SourceBundle &sources, std::string &error) {
  if (!read_bounded_file(root / (native_paint ? "editor_native_paint.xml" : "editor.xml"), sources.xml, error) ||
      !read_bounded_file(root / "editor.css", sources.css, error) ||
      !read_bounded_file(root / "editor.toad", sources.script, error))
    return false;
  // Ask the ONE XML adapter for the declared import keys. Never scan the
  // directory, parse XML with another library, infer a default module source
  // or silently load an unreferenced file.
  const auto inspected = gUIkits::inspect_ui_xml_imports(sources.xml);
  if (!inspected) {
    error = "editor XML import manifest rejected: " + inspected.error.message;
    return false;
  }
  if (inspected.imports.empty()) return true;
  std::error_code path_error;
  const auto trusted_root = std::filesystem::canonical(root, path_error);
  if (path_error) {
    error = "could not resolve the editor asset root";
    return false;
  }
  std::size_t remaining = gUIkits::UiDocumentLimits{}.max_source_bytes;
  if (sources.xml.size() > remaining) {
    error = "editor source exceeds the combined XML source budget";
    return false;
  }
  remaining -= sources.xml.size();
  for (const auto &entry : inspected.imports) {
    // The scanner already rejects unsafe relative keys, but the resolved
    // on-disk path must ALSO remain beneath the trusted package root.
    const auto file = std::filesystem::canonical(
        trusted_root / std::filesystem::path(entry.source), path_error);
    if (path_error) {
      error = "declared XML module asset missing: " + entry.source;
      return false;
    }
    auto relative = file.lexically_relative(trusted_root);
    if (relative.empty() || relative.is_absolute() ||
        *relative.begin() == "..") {
      error = "declared XML module asset escapes the editor package: " + entry.source;
      return false;
    }
    std::string module_bytes;
    if (!read_bounded_file(file, module_bytes, error))
      return false;
    if (module_bytes.size() > remaining) {
      error = "editor XML module source exceeds combined byte budget: " + entry.source;
      return false;
    }
    remaining -= module_bytes.size();
    sources.modules.push_back({entry.source, std::move(module_bytes)});
  }
  return true;
}

gUIkits::GCanvasWindowHostConfig window_config(bool interactive, bool continuous_frames) {
  gUIkits::GCanvasWindowHostConfig config;
  config.window.title = "gUIkits Desktop Editor";
  config.window.width = kWindowWidth;
  config.window.height = kWindowHeight;
  config.window.visible = interactive;
  config.window.decorated = interactive;
  config.window.resizeable = interactive;
  config.window.vsync = interactive;
  config.window.backend = gcanvas::Backend::Vulkan;
  // Routing completion and native paint transitions need frames without a new OS event.
  config.frame_mode = continuous_frames
      ? gUIkits::GCanvasWindowHostFrameMode::Continuous
      : gUIkits::GCanvasWindowHostFrameMode::EventDriven;
  return config;
}

gUIkits::PluginHostBuildResult build_plugins(const std::filesystem::path &plugin_path) {
  gUIkits::PluginHostBuilder builder;
  const auto loaded = builder.load_plugin(plugin_path);
  if (!loaded) {
    gUIkits::PluginHostBuildResult failed;
    failed.error = loaded.error;
    return failed;
  }
  return builder.build();
}

gUIkits::DesktopApplicationBuilder application_builder(
    SourceBundle sources, std::shared_ptr<guikits_demo::TimelineState> timeline_model,
    std::shared_ptr<charts::ui::GraphEditDocument> graph_model,
    bool async_routing) {
  auto registry = gUIkits::components::standard_registry();
  if (auto error = guikits_demo::register_timeline_widget(registry, std::move(timeline_model))) {
    throw std::runtime_error(error.message);
  }
  if (auto error = charts::ui::register_graph_canvas_widget(
          registry, std::move(graph_model),
          async_routing ? charts::ui::GraphCanvasRoutingMode::AsyncCommit
                        : charts::ui::GraphCanvasRoutingMode::Synchronous)) {
    throw std::runtime_error(error.message);
  }
  gUIkits::ToadControllerOptions script_options;
  script_options.execution_mode = gUIkits::ToadExecutionMode::Jit;

  gUIkits::DesktopApplicationBuilder builder;
  builder.xml_entry(std::move(sources.xml))
      .widget_registry(std::move(registry))
      .style_layer(gUIkits::daisyui_style_layer())
      .css_entry(std::move(sources.css))
      .script(std::move(sources.script),
              gUIkits::make_toad_desktop_module_factory(script_options), "desktop-editor");
  for (auto &module : sources.modules)
    builder.xml_module_source(std::move(module.source), std::move(module.xml));
  // No host SHA-256 engine is registered until a single canonical released
  // Crypto Provider is qualified. Any declared import currently fails
  // closed at the real DesktopApplication compile boundary, never silently
  // accepts a fixed-digest test oracle or a second engine.
  return builder;
}

void bind_graph_actions(gUIkits::Box &box,
                        const std::shared_ptr<charts::ui::GraphEditDocument> &document) {
  const auto bind = [&](const char *id, const char *success, auto operation) {
    if (auto *button = box.get_by_id(id)) {
      button->on_click([&box, document, success, operation] {
        const auto revision = document->snapshot().revision;
        const auto result = operation(*document);
        const bool changed = document->snapshot().revision != revision;
        if (auto *status = box.get_by_id("runtime")) {
          if (result) status->set_text(changed ? success : "Graph is already arranged");
          else status->set_text(result.message);
        }
        if (auto *graph = box.get_by_id("graph")) graph->mark_paint_dirty();
      });
    }
  };
  bind("graph-layout", "Graph arranged · Ctrl+Z on the canvas to undo",
       [](charts::ui::GraphEditDocument &model) { return model.auto_layout(); });
  bind("graph-add-node", "Node added · Press F on the canvas to frame the graph",
       [](charts::ui::GraphEditDocument &model) {
    const auto &snapshot = model.snapshot();
    constexpr double width = 120.0, height = 48.0;
    double x = 48.0;
    for (const auto &node : snapshot.nodes) x = std::max(x, node.x + node.width + 48.0);
    const std::string id = "node-" + std::to_string(snapshot.revision);
    return model.add_node({id, x, 36.0, width, height},
        {{id + "-in", id, glayout::Side::West, 0, height / 2, false},
         {id + "-out", id, glayout::Side::East, width, height / 2, true}});
  });

  auto *control = box.get_by_id("graph-selection-layout");
  auto *menu = control ? dynamic_cast<gUIkits::DropdownWidget *>(control->widget) : nullptr;
  if (!menu) return;
  using Axis = charts::ui::GraphSelectionAxis;
  using Layout = charts::ui::GraphSelectionLayout;
  struct Command { const char *id; Axis axis; Layout layout; };
  static constexpr Command commands[] = {
      {"left", Axis::Horizontal, Layout::AlignStart},
      {"center-x", Axis::Horizontal, Layout::AlignCenter},
      {"right", Axis::Horizontal, Layout::AlignEnd},
      {"top", Axis::Vertical, Layout::AlignStart},
      {"center-y", Axis::Vertical, Layout::AlignCenter},
      {"bottom", Axis::Vertical, Layout::AlignEnd},
      {"distribute-x", Axis::Horizontal, Layout::Distribute},
      {"distribute-y", Axis::Vertical, Layout::Distribute},
  };
  menu->set_change_callback([&box, menu, document](const std::string &id) {
    const auto *command = std::find_if(std::begin(commands), std::end(commands),
        [&](const Command &entry) { return entry.id == id; });
    auto *graph = box.get_by_id("graph");
    if (!graph || command == std::end(commands)) return;
    const auto revision = document->snapshot().revision;
    const auto result = charts::ui::layout_graph_canvas_selection(*graph, command->axis, command->layout);
    const bool changed = document->snapshot().revision != revision;
    if (auto *status = box.get_by_id("runtime")) {
      if (!result) status->set_text(result.message);
      else status->set_text(changed ? "Selection arranged · Ctrl+Z to undo" : "Selection is already arranged");
    }
    menu->set_selected_value("");
    box.set_focus(graph);
  });
}

gUIkits::ApplicationCapabilityManifest capability_manifest() {
  return {{"document.save/1"}, {"document.save/1"}};
}

charts::ui::GraphEditSnapshot default_graph() {
  charts::ui::GraphEditSnapshot initial_graph;
  initial_graph.nodes = {{"beta", 440.0, 36.0, 120.0, 72.0, false},
                         {"alpha", 55.0, 36.0, 125.0, 72.0, false}};
  initial_graph.ports = {
      {"sink", "beta", glayout::Side::West, 0.0, 36.0, false},
      {"source", "alpha", glayout::Side::East, 125.0, 36.0, true}};
  return initial_graph;
}

template<typename Run>
int with_editor(const std::filesystem::path &entry,
                gUIkits::GCanvasWindowHostConfig config,
                charts::ui::GraphEditSnapshot initial_graph,
                bool native_paint, bool async_routing, Run run) {
  std::error_code path_error;
  const auto executable = std::filesystem::absolute(entry, path_error);
  if (path_error || !executable.has_parent_path()) {
    return fail("runtime location", "could not resolve the executable directory");
  }
  const auto runtime_root = executable.parent_path();
  if (native_paint) {
    // This application owns the process and uses deployed relative raster
    // asset names. Resolve them from the executable, even when launched
    // from a different working directory.
    std::filesystem::current_path(runtime_root, path_error);
    if (path_error) {
      return fail("asset location", path_error.message());
    }
  }

  SourceBundle sources;
  std::string source_error;
  if (!load_sources(runtime_root / GUIKITS_DESKTOP_EDITOR_ASSET_DIRECTORY_NAME,
                    native_paint, sources, source_error)) {
    return fail("source loading", source_error);
  }

  auto plugins = build_plugins(runtime_root / GUIKITS_DESKTOP_EDITOR_PLUGIN_RELATIVE_PATH);
  if (!plugins) {
    return fail(plugins.error.stage, plugins.error.message);
  }

  auto timeline_model = std::make_shared<guikits_demo::TimelineState>();
  auto graph_model = std::make_shared<charts::ui::GraphEditDocument>();
  if (const auto status = graph_model->initialize(std::move(initial_graph)); !status) {
    return fail("graph source", status.message);
  }
  auto built = gUIkits::GCanvasPluginWindowHost::create(
      std::move(config),
      application_builder(std::move(sources), timeline_model, graph_model, async_routing),
      std::move(plugins),
      capability_manifest(), kShutdownTimeout);
  if (!built) {
    return fail("runtime composition", built.error.message);
  }
  bind_graph_actions(built.host->application().box(), graph_model);
  return run(*built.host, timeline_model, graph_model);
}

} // namespace
