/*
 * FlexUI Mode B Showcase — Live System & Telemetry Inspector
 *
 * Demonstrates GPUI-style declarative C++ views (`flexUI::view::ViewNode`,
 * `ViewReconciler`, `ViewMount`) reconciled directly over a single flexUI::Box
 * with keyed widget reuse, deferred re-entrant-safe updates, and external CSS.
 */

#include <flexUI.h>
#include <flexUI/gcanvas_window_host.h>

#include <algorithm>
#include <chrono>
#include <cctype>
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

namespace inspector {
namespace {

using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;
namespace v = flexUI::view;

struct Subsystem {
  std::string id;
  std::string name;
  std::string category;
  float actual_ms = 0.0f;
  float budget_ms = 16.0f;
  float load_pct = 0.0f;
  bool enabled = true;
  std::string alert_level = "warn";
};

enum class Severity { Info = 0, Warn = 1, Error = 2 };

struct TelemetryEvent {
  std::string id;
  std::string subsystem_id;
  std::string category;
  Severity severity = Severity::Info;
  std::string title;
  std::string detail;
  float duration_ms = 0.0f;
  bool pinned = false;
  std::uint64_t seq = 0;
};

std::string lowercase(std::string value) {
  for (char &ch : value) {
    ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
  }
  return value;
}

std::string format_ms(float value) {
  char buf[32];
  std::snprintf(buf, sizeof(buf), "%.1f ms", static_cast<double>(value));
  return buf;
}

const char *severity_label(Severity s) noexcept {
  switch (s) {
  case Severity::Info: return "INFO";
  case Severity::Warn: return "WARN";
  case Severity::Error: return "ERR";
  }
  return "INFO";
}

const char *severity_class(Severity s) noexcept {
  switch (s) {
  case Severity::Info: return "sev-badge sev-info";
  case Severity::Warn: return "sev-badge sev-warn";
  case Severity::Error: return "sev-badge sev-error";
  }
  return "sev-badge sev-info";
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
#if defined(_WIN32)
  const auto *windows = std::getenv("WINDIR");
  if (!windows) return;
  const auto dir = fs::path(windows) / "Fonts";
  if (fs::is_regular_file(dir / "segoeui.ttf")) {
    box.register_font("sans-serif", (dir / "segoeui.ttf").string());
  }
  if (fs::is_regular_file(dir / "segoeuib.ttf")) {
    box.register_font("sans-serif-bold", (dir / "segoeuib.ttf").string());
  }
#elif defined(__APPLE__)
  if (fs::is_regular_file("/System/Library/Fonts/Supplemental/Arial.ttf")) {
    box.register_font("sans-serif", "/System/Library/Fonts/Supplemental/Arial.ttf");
  }
#else
  const fs::path dir("/usr/share/fonts/truetype/dejavu");
  if (fs::is_regular_file(dir / "DejaVuSans.ttf")) {
    box.register_font("sans-serif", (dir / "DejaVuSans.ttf").string());
  }
  if (fs::is_regular_file(dir / "DejaVuSans-Bold.ttf")) {
    box.register_font("sans-serif-bold", (dir / "DejaVuSans-Bold.ttf").string());
  }
#endif
}

struct InspectorApp {
  static constexpr std::size_t kMaxEvents = 20000;
  static constexpr float kEventRowHeight = 58.0f;
  static constexpr float kEventRowGap = 8.0f;

  std::vector<Subsystem> subsystems;
  std::vector<TelemetryEvent> events;
  std::string search_query;
  std::string active_category = "all";
  std::string sort_mode = "newest";
  std::string selected_subsystem_id = "render";
  std::string selected_event_id;
  bool live_stream = false;
  bool warnings_only = false;
  float stream_scroll_y = 0.0f;
  float stream_viewport_h = 560.0f;
  std::uint64_t next_seq = 1;
  std::uint64_t submitted_renames = 0;
  double sim_elapsed = 0.0;
  std::string last_status_note = "Ready";

  flexUI::view::ViewMount *mount = nullptr;

  InspectorApp() { reset(); }

  void reset() {
    subsystems = {
        {"render", "Vulkan Render Graph", "render", 7.4f, 12.0f, 46.0f, true, "warn"},
        {"layout", "Flexbox & Grid Solver", "layout", 3.2f, 6.0f, 32.0f, true, "warn"},
        {"style", "CSS Cascade Engine", "style", 2.1f, 5.0f, 24.0f, true, "quiet"},
        {"input", "Input & IME Router", "io", 0.9f, 4.0f, 12.0f, true, "quiet"},
        {"audio", "DSP Audio Pipeline", "io", 5.8f, 8.0f, 58.0f, true, "critical"},
    };
    events.clear();
    next_seq = 1;
    search_query.clear();
    active_category = "all";
    sort_mode = "newest";
    selected_subsystem_id = "render";
    warnings_only = false;
    stream_scroll_y = 0.0f;
    last_status_note = "Reset to baseline snapshot";

    push_event("render", "render", Severity::Info,
               "Vulkan swapchain frame presented",
               "2 draw passes · 48 retained quads · zero staging reallocs", 6.8f, false);
    push_event("layout", "layout", Severity::Warn,
               "Grid auto-fit reflow exceeded soft target",
               "Viewport 1280x780 · 142 flex nodes solved in 2 passes", 5.4f, false);
    push_event("style", "style", Severity::Info,
               "Selector specificity cache warmed",
               "19 rules matched · pseudo-state fast path active", 1.9f, false);
    push_event("audio", "io", Severity::Error,
               "Audio jitter buffer high-water mark",
               "48kHz stereo capture · underrun guard triggered", 9.6f, true);
    push_event("render", "render", Severity::Warn,
               "Glyph atlas upload spike",
               "Uploaded 18 new CJK + symbol glyphs to GPU texture", 8.2f, false);
    push_event("input", "io", Severity::Info,
               "IME composition committed cleanly",
               "Focused input preserved across keyed reconciliation", 0.7f, false);

    selected_event_id = events.front().id;
    notify();
  }

  void notify() {
    if (mount) mount->mark_dirty();
  }

  void push_event(std::string subsystem_id, std::string category, Severity severity,
                  std::string title, std::string detail, float duration_ms, bool pinned) {
    TelemetryEvent ev;
    ev.seq = next_seq++;
    ev.id = "ev-" + std::to_string(ev.seq);
    ev.subsystem_id = std::move(subsystem_id);
    ev.category = std::move(category);
    ev.severity = severity;
    ev.title = std::move(title);
    ev.detail = std::move(detail);
    ev.duration_ms = duration_ms;
    ev.pinned = pinned;
    events.insert(events.begin(), std::move(ev));
    if (events.size() > kMaxEvents) {
      events.pop_back();
    }
  }

  void emit_sample_event() {
    const auto idx = static_cast<std::size_t>(next_seq % subsystems.size());
    const auto &sub = subsystems[idx];
    const Severity sev = (next_seq % 4 == 0) ? Severity::Error
                         : (next_seq % 2 == 0) ? Severity::Warn
                                               : Severity::Info;
    const float ms = sub.actual_ms + static_cast<float>(next_seq % 5) * 0.6f;
    push_event(sub.id, sub.category, sev,
               sub.name + " telemetry sample #" + std::to_string(next_seq),
               "Captured on continuous host hook · keyed live stream", ms, false);
    last_status_note = "Emitted sample #" + std::to_string(next_seq - 1);
    notify();
  }

  void load_stress_15k() {
    events.clear();
    events.reserve(15000);
    stream_scroll_y = 0.0f;
    for (std::size_t i = 0; i < 15000; ++i) {
      const auto &sub = subsystems[i % subsystems.size()];
      const Severity sev = (i % 19 == 0) ? Severity::Error
                           : (i % 7 == 0) ? Severity::Warn
                                          : Severity::Info;
      TelemetryEvent ev;
      ev.seq = next_seq++;
      ev.id = "ev-" + std::to_string(ev.seq);
      ev.subsystem_id = sub.id;
      ev.category = sub.category;
      ev.severity = sev;
      ev.title = sub.name + " frame #" + std::to_string(i + 1);
      ev.detail = "Virtualized window stream · constant O(visible) DOM";
      ev.duration_ms = sub.actual_ms + static_cast<float>(i % 9) * 0.3f;
      ev.pinned = false;
      events.push_back(std::move(ev));
    }
    selected_event_id = events.front().id;
    last_status_note = "Loaded 15,000 virtualized telemetry rows";
    notify();
  }

  void tick(double dt) {
    if (!live_stream) return;
    sim_elapsed += dt;
    if (sim_elapsed < 0.75) return;
    sim_elapsed = 0.0;
    for (std::size_t i = 0; i < subsystems.size(); ++i) {
      auto &s = subsystems[i];
      if (!s.enabled) continue;
      const float wave = std::sin(static_cast<float>(next_seq + i) * 0.7f);
      s.actual_ms = std::max(0.4f, s.actual_ms + wave * 0.45f);
      s.load_pct = std::clamp((s.actual_ms / std::max(1.0f, s.budget_ms)) * 100.0f, 5.0f, 100.0f);
    }
    emit_sample_event();
  }

  Subsystem *selected_subsystem() {
    for (auto &sub : subsystems) {
      if (sub.id == selected_subsystem_id) return &sub;
    }
    return subsystems.empty() ? nullptr : &subsystems.front();
  }

  std::vector<const TelemetryEvent *> filtered_events() const {
    const std::string needle = lowercase(search_query);
    std::vector<const TelemetryEvent *> out;
    out.reserve(events.size());
    for (const auto &ev : events) {
      if (active_category != "all" && ev.category != active_category) continue;
      if (warnings_only && ev.severity == Severity::Info) continue;
      if (!needle.empty()) {
        const bool match = lowercase(ev.title).find(needle) != std::string::npos ||
                           lowercase(ev.detail).find(needle) != std::string::npos ||
                           lowercase(ev.subsystem_id).find(needle) != std::string::npos;
        if (!match) continue;
      }
      out.push_back(&ev);
    }
    std::stable_sort(out.begin(), out.end(),
                     [&](const TelemetryEvent *a, const TelemetryEvent *b) {
                       if (a->pinned != b->pinned) return a->pinned > b->pinned;
                       if (sort_mode == "duration") return a->duration_ms > b->duration_ms;
                       if (sort_mode == "severity") {
                         if (a->severity != b->severity) {
                           return static_cast<int>(a->severity) > static_cast<int>(b->severity);
                         }
                       }
                       return a->seq > b->seq;
                     });
    return out;
  }

  // ========== Pure Declarative Mode B View Tree ==========

  v::ViewNode render_topbar() {
    return v::header()
        .key("topbar")
        .id("topbar")
        .child(v::div()
                   .key("brand")
                   .classes("brand-group")
                   .child(v::span().key("title").classes("brand-title").text("FlexUI Inspector"))
                   .child(v::badge("MODE B").key("badge").classes("mode-badge")))
        .child(v::div()
                   .key("controls")
                   .classes("toolbar-controls")
                   .child(v::input()
                              .key("search")
                              .id("search-input")
                              .classes("search-input")
                              .placeholder("Filter events or subsystem...")
                              .value(search_query)
                              .on_change([this](const std::string &q) {
                                search_query = q;
                                notify();
                              }))
                   .child(v::dropdown("Sort by")
                              .key("sort-dd")
                              .id("sort-dd")
                              .classes("sort-dropdown")
                              .option("Newest first", "newest")
                              .option("Slowest (ms)", "duration")
                              .option("Highest severity", "severity")
                              .value(sort_mode)
                              .on_change([this](const std::string &mode) {
                                sort_mode = mode;
                                last_status_note = "Sorted by " + mode;
                                notify();
                              }))
                   .child(v::toggle("Live", live_stream)
                              .key("live-toggle")
                              .id("live-toggle")
                              .classes("live-switch")
                              .on_toggle([this](bool on) {
                                live_stream = on;
                                last_status_note = on ? "Live stream running" : "Live stream paused";
                                notify();
                              }))
                   .child(v::button("Emit Sample")
                              .key("emit-btn")
                              .id("emit-btn")
                              .classes("toolbar-btn primary")
                              .on_click([this]() { emit_sample_event(); }))
                   .child(v::button("Load 15k")
                              .key("stress-btn")
                              .id("stress-btn")
                              .classes("toolbar-btn")
                              .on_click([this]() { load_stress_15k(); }))
                   .child(v::button("Reset")
                              .key("reset-btn")
                              .id("reset-btn")
                              .classes("toolbar-btn")
                              .on_click([this]() { reset(); })));
  }

  v::ViewNode render_filterbar(std::size_t visible_count) {
    return v::div()
        .key("filterbar")
        .id("filterbar")
        .child(v::tabs()
                   .key("cat-tabs")
                   .id("cat-tabs")
                   .classes("category-tabs")
                   .tab("all", "All")
                   .tab("render", "Render")
                   .tab("layout", "Layout")
                   .tab("style", "Style")
                   .tab("io", "I/O & Audio")
                   .value(active_category)
                   .on_change([this](const std::string &cat) {
                     active_category = cat;
                     notify();
                   }))
        .child(v::span()
                   .key("filter-count")
                   .id("filter-count")
                   .classes("filter-summary")
                   .text(std::to_string(visible_count) + " of " + std::to_string(events.size()) +
                         " events"));
  }

  v::ViewNode render_sidebar() {
    return v::aside()
        .key("sidebar")
        .id("sidebar")
        .child(v::span().key("sub-hdr").classes("pane-heading").text("SUBSYSTEMS"))
        .child(v::div().key("sub-list").id("sub-list").classes("sub-list").each(
            subsystems, [this](const Subsystem &sub) {
              const std::string sub_id = sub.id;
              const bool is_selected = (sub_id == selected_subsystem_id);
              const bool over_budget = sub.actual_ms > sub.budget_ms;
              return v::pressable()
                  .key("sub-" + sub_id)
                  .id("sub-" + sub_id)
                  .classes("sub-card")
                  .class_if("selected", is_selected)
                  .class_if("disabled", !sub.enabled)
                  .attr("aria-selected", is_selected ? "true" : "false")
                  .on_click([this, sub_id]() {
                    selected_subsystem_id = sub_id;
                    last_status_note = "Inspecting " + sub_id;
                    notify();
                  })
                  .child(v::div()
                             .key("top")
                             .classes("sub-top")
                             .child(v::span()
                                        .key("name")
                                        .id("sub-name-" + sub_id)
                                        .classes("sub-name")
                                        .text(sub.name))
                             .child(v::span()
                                        .key("ms")
                                        .classes("sub-latency")
                                        .class_if("over", over_budget)
                                        .text(format_ms(sub.actual_ms))))
                  .child(v::progress(std::clamp(sub.load_pct / 100.0f, 0.0f, 1.0f))
                             .key("prog")
                             .classes("sub-progress"));
            }));
  }

  v::ViewNode render_stream(const std::vector<const TelemetryEvent *> &visible) {
    return v::section()
        .key("stream-pane")
        .id("stream-pane")
        .child(v::div()
                   .key("stream-hdr")
                   .classes("stream-header")
                   .child(v::span().key("lbl").classes("pane-heading").text("LIVE TELEMETRY STREAM"))
                   .child(v::span()
                              .key("sort-note")
                              .classes("filter-summary")
                              .text("Sort: " + sort_mode)))
        .when(visible.empty(),
              []() {
                return v::div()
                    .key("empty-events")
                    .id("empty-events")
                    .classes("empty-state")
                    .child(v::span().key("t").classes("empty-title").text("No matching telemetry events"))
                    .child(v::span()
                               .key("c")
                               .classes("empty-copy")
                               .text("Clear the search filter or emit a fresh sample."));
              })
        .child(v::virtual_list(
                   "event-list", visible,
                   v::VirtualListConfig{kEventRowHeight, kEventRowGap, 4,
                                        stream_scroll_y, stream_viewport_h},
                   [this](const TelemetryEvent *ev, std::size_t) {
                     const std::string ev_id = ev->id;
                     const std::string sub_id = ev->subsystem_id;
                     const bool is_selected = (ev_id == selected_event_id);
                     return v::pressable()
                         .id(ev_id)
                         .classes("event-row")
                         .class_if("selected", is_selected)
                         .class_if("pinned", ev->pinned)
                         .on_click([this, ev_id, sub_id]() {
                           selected_event_id = ev_id;
                           selected_subsystem_id = sub_id;
                           notify();
                         })
                         .child(v::badge(severity_label(ev->severity))
                                    .key("sev")
                                    .classes(severity_class(ev->severity)))
                         .child(v::div()
                                    .key("body")
                                    .classes("event-body")
                                    .child(v::span()
                                               .key("title")
                                               .classes("event-title")
                                               .text(ev->title))
                                    .child(v::span()
                                               .key("detail")
                                               .classes("event-detail")
                                               .text(ev->detail)))
                         .child(v::span()
                                    .key("ms")
                                    .classes("event-ms")
                                    .text(format_ms(ev->duration_ms)))
                         .child(v::button(ev->pinned ? "Unpin" : "Pin")
                                    .key("pin")
                                    .id("pin-" + ev_id)
                                    .classes("row-action")
                                    .on_click([this, ev_id]() {
                                      for (auto &item : events) {
                                        if (item.id == ev_id) {
                                          item.pinned = !item.pinned;
                                          break;
                                        }
                                      }
                                      notify();
                                    }))
                         .child(v::button("Dismiss")
                                    .key("del")
                                    .id("del-" + ev_id)
                                    .classes("row-action danger")
                                    .on_click([this, ev_id]() {
                                      events.erase(
                                          std::remove_if(events.begin(), events.end(),
                                                         [&](const TelemetryEvent &item) {
                                                           return item.id == ev_id;
                                                         }),
                                          events.end());
                                      if (selected_event_id == ev_id) {
                                        selected_event_id = events.empty() ? "" : events.front().id;
                                      }
                                      last_status_note = "Dismissed " + ev_id;
                                      notify();
                                    }));
                   })
                   .id("event-list")
                   .classes("event-list")
                   .on_scroll([this](float, float y) {
                     stream_scroll_y = y;
                     notify();
                   }));
  }

  v::ViewNode render_inspector() {
    auto *sub = selected_subsystem();
    if (!sub) {
      return v::aside().key("inspector-pane").id("inspector-pane");
    }
    const std::string sub_id = sub->id;
    const bool over_budget = sub->actual_ms > sub->budget_ms;

    return v::aside()
        .key("inspector-pane")
        .id("inspector-pane")
        .child(v::span().key("hdr").classes("pane-heading").text("PROPERTY INSPECTOR"))
        .child(v::div()
                   .key("card")
                   .classes("inspector-card")
                   .child(v::span()
                              .key("title")
                              .id("inspector-title")
                              .classes("inspector-title")
                              .text(sub->name))
                   .child(v::div()
                              .key("name-field")
                              .classes("field-group")
                              .child(v::span().key("lbl").classes("field-label").text("Display name"))
                              .child(v::input()
                                         .key("prop-name")
                                         .id("prop-name")
                                         .classes("prop-input")
                                         .placeholder("Subsystem display name")
                                         .value(sub->name)
                                         .on_change([this, sub_id](const std::string &val) {
                                           for (auto &s : subsystems) {
                                             if (s.id == sub_id) {
                                               s.name = val;
                                               break;
                                             }
                                           }
                                           notify();
                                         })
                                         .on_submit([this](const std::string &val) {
                                           ++submitted_renames;
                                           last_status_note = "Committed rename: " + val;
                                           notify();
                                         })))
                   .child(v::div()
                              .key("budget-field")
                              .classes("field-group")
                              .child(v::span()
                                         .key("lbl")
                                         .id("prop-budget-label")
                                         .classes("field-label")
                                         .text("Frame budget: " + format_ms(sub->budget_ms) +
                                               " (actual " + format_ms(sub->actual_ms) + ")"))
                              .child(v::slider(2.0f, 32.0f, sub->budget_ms, 0.5f)
                                         .key("prop-budget")
                                         .id("prop-budget")
                                         .classes("prop-slider")
                                         .on_number_change([this, sub_id](float val) {
                                           for (auto &s : subsystems) {
                                             if (s.id == sub_id) {
                                               s.budget_ms = val;
                                               s.load_pct = std::clamp(
                                                   (s.actual_ms / std::max(1.0f, s.budget_ms)) * 100.0f,
                                                   0.0f, 100.0f);
                                               break;
                                             }
                                           }
                                           notify();
                                         })))
                   .when(over_budget,
                         [&]() {
                           return v::div()
                               .key("budget-warning")
                               .id("budget-warning")
                               .classes("warning-banner")
                               .child(v::span()
                                          .key("wt")
                                          .classes("warning-title")
                                          .text("Frame budget exceeded"))
                               .child(v::span()
                                          .key("wc")
                                          .classes("warning-copy")
                                          .text(format_ms(sub->actual_ms) + " exceeds " +
                                                format_ms(sub->budget_ms) + " target"));
                         })
                   .child(v::checkbox("Subsystem active", sub->enabled)
                              .key("prop-enabled")
                              .id("prop-enabled")
                              .classes("prop-check")
                              .on_toggle([this, sub_id](bool checked) {
                                for (auto &s : subsystems) {
                                  if (s.id == sub_id) {
                                    s.enabled = checked;
                                    break;
                                  }
                                }
                                last_status_note = checked ? "Subsystem enabled" : "Subsystem muted";
                                notify();
                              }))
                   .child(v::checkbox("Warnings & errors only", warnings_only)
                              .key("prop-warn-only")
                              .id("prop-warn-only")
                              .classes("prop-check")
                              .on_toggle([this](bool checked) {
                                warnings_only = checked;
                                notify();
                              }))
                   .child(v::div()
                              .key("alert-field")
                              .classes("field-group")
                              .child(v::span().key("lbl").classes("field-label").text("Alert routing"))
                              .child(v::dropdown("Alert level")
                                         .key("prop-alert")
                                         .id("prop-alert")
                                         .classes("prop-dropdown")
                                         .option("Quiet (log only)", "quiet")
                                         .option("Warn banner", "warn")
                                         .option("Critical escalation", "critical")
                                         .value(sub->alert_level)
                                         .on_change([this, sub_id](const std::string &level) {
                                           for (auto &s : subsystems) {
                                             if (s.id == sub_id) {
                                               s.alert_level = level;
                                               break;
                                             }
                                           }
                                           last_status_note = "Alert routing -> " + level;
                                           notify();
                                         }))));
  }

  v::ViewNode render_statusbar() {
    std::string reconcile_summary = "Reconciler: initial mount";
    if (mount && mount->render_count() > 0) {
      const auto &st = mount->last_stats();
      reconcile_summary = "Pass #" + std::to_string(mount->render_count()) +
                          " · created=" + std::to_string(st.created) +
                          " reused=" + std::to_string(st.reused) +
                          " updated=" + std::to_string(st.updated) +
                          " retired=" + std::to_string(st.retired) +
                          " moved=" + std::to_string(st.moved);
    }
    return v::footer()
        .key("statusbar")
        .id("statusbar")
        .child(v::span().key("note").id("status-note").classes("status-text").text(last_status_note))
        .child(v::span()
                   .key("stats")
                   .id("status-stats")
                   .classes("status-accent")
                   .text(reconcile_summary));
  }

  v::ViewNode render() {
    const auto visible = filtered_events();
    return v::div()
        .key("shell")
        .id("shell")
        .child(render_topbar())
        .child(render_filterbar(visible.size()))
        .child(v::main_view()
                   .key("workspace")
                   .id("workspace")
                   .child(render_sidebar())
                   .child(render_stream(visible))
                   .child(render_inspector()))
        .child(render_statusbar());
  }
};

void run_smoke(flexUI::GCanvasWindowHost &host, InspectorApp &app, v::ViewMount &mount) {
  using flexUI::Event;
  using flexUI::KeyCode;
  auto &box = host.application().box();

  const auto require = [](bool cond, const char *msg) {
    if (!cond) throw std::runtime_error(msg);
  };
  const auto flush_and_pump = [&]() {
    mount.flush_if_dirty();
    require(static_cast<bool>(host.pump_once(0)), "FlexUI frame failed");
  };
  const auto send = [&](Event ev) {
    require(static_cast<bool>(host.application().dispatch_event(ev)), "Event dispatch failed");
  };
  const auto click_id = [&](const std::string &id) {
    flush_and_pump();
    auto *elem = box.get_by_id(id);
    require(elem != nullptr, ("Missing element: " + id).c_str());
    const float x = elem->absolute_x() + elem->width() * 0.5f;
    const float y = elem->absolute_y() + elem->height() * 0.5f;
    send(Event::mouse_move(x, y));
    send(Event::mouse_down(x, y));
    send(Event::mouse_up(x, y));
  };

  const auto event_window_count = [&]() -> std::size_t {
    auto *list = box.get_by_id("event-list");
    require(list != nullptr && list->child_count() == 3,
            "Virtualized event-list must contain [top_spacer, window, bottom_spacer]");
    return list->child_at(1)->child_count();
  };

  // 1. Initial mount & viewport geometry verification.
  flush_and_pump();
  auto *sidebar = box.get_by_id("sidebar");
  auto *stream = box.get_by_id("stream-pane");
  auto *inspector = box.get_by_id("inspector-pane");
  require(sidebar && stream && inspector, "3-pane Mode B workspace did not mount");
  require(inspector->absolute_x() + inspector->width() <= box.viewport_width() + 1.0f,
          "Inspector pane extended past viewport right edge");
  require(event_window_count() == 6,
          "Expected 6 initial keyed telemetry events");

  // 2. Live search filtering preserves #search-input pointer, focus, and caret!
  auto *search_before = box.get_by_id("search-input");
  require(search_before != nullptr, "Missing search input");
  click_id("search-input");
  send(Event::text_input("Vulkan"));
  const auto filter_stats = mount.flush_if_dirty();
  require(filter_stats.has_value() && filter_stats->created == 0 && filter_stats->reused > 0,
          "Search filter should reuse existing nodes with zero creations");
  require(box.get_by_id("search-input") == search_before,
          "Search input Element identity was not preserved across reconcile");
  require(box.focused_element() == search_before,
          "Search input lost focus across Mode B reconciliation");
  auto *search_widget = search_before->widget_as<flexUI::InputWidget>();
  require(search_widget && search_widget->cursor_pos() == 6,
          "Search input caret position was not preserved");
  require(event_window_count() == 1,
          "Expected 1 event matching 'Vulkan'");

  // 3. Clear search and sort by duration -> keyed reorder with zero creations.
  search_widget->set_text("");
  app.search_query.clear();
  mount.mark_dirty();
  flush_and_pump();
  require(event_window_count() == 6,
          "Clearing search did not restore all 6 events");

  auto *sort_dd = box.get_by_id("sort-dd")->widget_as<flexUI::DropdownWidget>();
  require(sort_dd != nullptr, "Missing sort dropdown");
  app.sort_mode = "duration";
  mount.mark_dirty();
  const auto sort_stats = mount.flush_if_dirty();
  require(sort_stats.has_value() && sort_stats->created == 0 && sort_stats->reused >= 6,
          "Re-sorting events should reuse all keyed rows");
  require(sort_dd->selected_value() == "duration", "Sort dropdown did not sync reconciled value");

  // 4. Re-entrant-safe deferred dismissal from inside a row button click.
  const std::string target_dismiss = app.events.back().id;
  click_id("del-" + target_dismiss);
  require(mount.is_dirty(), "Dismiss click did not schedule deferred reconcile");
  const auto dismiss_stats = mount.flush_if_dirty();
  require(dismiss_stats.has_value() && dismiss_stats->retired == 1,
          "Dismiss flush did not retire exactly 1 keyed row");
  require(event_window_count() == 5,
          "Event count did not drop to 5 after dismissal");

  // 5. Conditional `.when(over_budget, ...)` warning banner mounts & unmounts cleanly.
  require(box.query_selector("#budget-warning") == nullptr,
          "Budget warning should not be mounted while within budget");
  auto *slider = box.get_by_id("prop-budget")->widget_as<flexUI::SliderWidget>();
  require(slider != nullptr, "Missing budget slider");
  app.subsystems[0].budget_ms = 5.0f; // below actual_ms 7.4f
  mount.mark_dirty();
  flush_and_pump();
  auto *warn_elem = box.query_selector("#budget-warning");
  require(warn_elem != nullptr && warn_elem->parent_elem() != nullptr,
          "Conditional budget warning banner did not mount when over budget");
  app.subsystems[0].budget_ms = 14.0f;
  mount.mark_dirty();
  flush_and_pump();
  require(box.query_selector("#budget-warning") == nullptr && warn_elem->parent_elem() == nullptr,
          "Conditional budget warning banner did not retire when back in budget");

  // 6. Checkbox toggle + property input rename & submit.
  click_id("prop-enabled");
  flush_and_pump();
  require(!app.subsystems[0].enabled && box.get_by_id("sub-render")->has_class("disabled"),
          "Checkbox toggle did not update subsystem disabled class");

  click_id("prop-name");
  send(Event::key_down(KeyCode::A, static_cast<int>(flexUI::KeyMod::Control)));
  send(Event::text_input("Vulkan Frame Graph v2"));
  send(Event::key_down(KeyCode::Enter));
  flush_and_pump();
  require(app.submitted_renames == 1, "Property input Enter did not trigger Mode B on_submit");
  require(box.get_by_id("sub-name-render")->text() == "Vulkan Frame Graph v2",
          "Subsystem rename did not propagate to sidebar");

  // 7. Emit Sample recycles the retained slot back into the virtual window cleanly!
  click_id("emit-btn");
  const auto emit_stats = mount.flush_if_dirty();
  require(emit_stats.has_value() && emit_stats->created == 0 && emit_stats->reused > 0,
          "Emit Sample should recycle the previously retired virtual slot with 0 creations");
  require(event_window_count() == 6,
          "Event list did not grow to 6 after emitting sample");

  // 8. 15,000-row virtualization stress test: bounded O(window) DOM + zero allocs on scroll!
  click_id("stress-btn");
  flush_and_pump();
  require(app.events.size() == 15000, "Load 15k did not populate 15,000 events");
  const std::size_t window_rows = event_window_count();
  require(window_rows >= 8 && window_rows <= 24,
          "Virtualized 15k list did not bound mounted row count to visible window");
  auto *event_scroll = box.get_by_id("event-list");
  require(event_scroll->max_scroll_y() > 900000.0f,
          "Virtualized 15k list did not compute full 15k scroll content height");

  // Scroll deep into the 15,000-row stream (offset 400,000px ~ row 6,060)
  // First warm the full overscan pool once, then verify deep scrolling creates 0 elements!
  require(event_scroll->set_scroll_offset(0.0f, 200000.0f), "First deep scroll failed");
  require(mount.is_dirty(), "on_scroll did not schedule virtual window update");
  flush_and_pump();
  const std::size_t owned_after_warm = box.owned_element_count();

  require(event_scroll->set_scroll_offset(0.0f, 400000.0f), "Second deep scroll failed");
  const auto scroll_stats = mount.flush_if_dirty();
  require(scroll_stats.has_value() && scroll_stats->created == 0,
          "Deep scroll through 15k rows should recycle existing slot elements with 0 creations");
  flush_and_pump();
  require(box.owned_element_count() == owned_after_warm,
          "Deep scroll grew Box owned element count instead of recycling virtual slots");
  require(event_scroll->child_at(0)->height() > 390000.0f,
          "Leading virtual spacer did not track 400,000px scroll offset");
}

} // namespace
} // namespace inspector

int main(int argc, char **argv) {
  try {
    using namespace inspector;
    const std::string_view mode = argc > 1 ? argv[1] : "";
    const bool smoke_test = (mode == "--smoke");
    const auto assets = std::filesystem::absolute(argv[0]).parent_path() / "inspector_assets";

    flexUI::DesktopApplicationBuilder builder;
    builder.widget_registry(flexUI::WidgetRegistry::builtins())
        .xml_entry(R"(<ui name="FlexInspector"><div id="mount"/></ui>)")
        .stylesheet(read_text_file(assets / "inspector.css"));

    flexUI::GCanvasWindowHostConfig config;
    config.window.title = "FlexUI Mode B Inspector";
    config.window.width = 1240;
    config.window.height = 760;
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

    InspectorApp app;
    v::ViewMount mount(box, *host_mount, [&app]() { return app.render(); });
    app.mount = &mount;
    mount.render_now();

    if (smoke_test) {
      run_smoke(*built.host, app, mount);
      const auto closed = built.host->request_close();
      const auto pumped = built.host->pump_once(0);
      if (!closed || !pumped) {
        throw std::runtime_error("FlexUI inspector shutdown failed");
      }
      std::cout << "FlexUI Mode B inspector keyed reconciliation, focus preservation, deferred dismissal, and conditional views passed\n";
      return 0;
    }

    const auto ran = built.host->run({
        [&](Clock::time_point, double dt) {
          app.tick(dt);
          mount.flush_if_dirty();
        },
        {},
    });
    if (!ran) {
      throw std::runtime_error(ran.error.message);
    }
    return 0;
  } catch (const std::exception &error) {
    std::cerr << "FlexUI Inspector: " << error.what() << '\n';
    return 1;
  }
}
