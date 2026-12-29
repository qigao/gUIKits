#include <markdown/streaming_widget.h>
#include <gChart/markdown_chart.h>
#include <gUIkits/computed_style.h>
#include <gUIkits/core/element.h>
#include <gUIkits/render_command.h>
#include <gUIkits/core/widget.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <utility>
#include <vector>

namespace markdown {
namespace {
constexpr float chart_height = 280.0f;
constexpr std::size_t chart_bytes = 64 * 1024;

// Pick only delimited items in a top-level series.data array. This is a
// preview boundary scan, not JSON admission. Salts validates each candidate
// and always receives the unmodified source on completion.
std::string preview_option(std::string_view text) {
  enum class Level { Root, SeriesList, Series, Data, Other };
  struct Frame { Level level; char close; };
  std::vector<Frame> stack;
  std::string_view key;
  size_t cut = 0;
  bool series_list = false;
  for (size_t i = 0; i < text.size(); ++i) {
    const auto c = text[i];
    if (c == '"') {
      const size_t begin = ++i;
      for (; i < text.size() && text[i] != '"'; ++i)
        if (text[i] == '\\') ++i;
      if (i >= text.size()) break;
      const auto next = text.find_first_not_of(" \t\r\n", i + 1);
      key = next != text.npos && text[next] == ':' ? text.substr(begin, i - begin) : std::string_view{};
      continue;
    }
    if (c == '{' || c == '[') {
      if (stack.size() >= 128) break;
      auto level = Level::Other;
      if (stack.empty() && c == '{') level = Level::Root;
      else if (!stack.empty()) {
        const auto parent = stack.back().level;
        if (parent == Level::Root && key == "series")
          level = c == '[' ? Level::SeriesList : Level::Series;
        else if (parent == Level::SeriesList && c == '{') level = Level::Series;
        else if (parent == Level::Series && key == "data" && c == '[') level = Level::Data;
      }
      stack.push_back({level, c == '{' ? '}' : ']'});
      key = {};
    } else if (c == ',' || c == ']' || c == '}') {
      if (stack.empty()) break;
      if (stack.back().level == Level::Data && c != '}') {
        cut = i;
        series_list = stack.size() == 4;
      }
      key = {};
      if (c == ',') continue;
      if (c != stack.back().close) break;
      stack.pop_back();
      if (stack.empty()) return std::string(text.substr(0, i + 1));
    }
  }
  if (!cut) return {};
  return std::string(text.substr(0, cut)) + (series_list ? "]}]}" : "]}}");
}

void append_text(const gUIkits::Element& element, std::string& text) {
  text += element.text();
  element.for_each_child([&](const auto* child) { append_text(*child, text); });
}
} // namespace

struct Renderer::Impl {
  struct ChartBlock {
    gUIkits::Element* element;
    std::string language;
    std::string source;
    std::unique_ptr<gUIkits::Widget> plot;
    std::string error;
    bool uses_images = false;
    bool diagram_draft = false;
    std::string state;
    std::string operation;
  };

  struct ImageSlot {
    gUIkits::Element* element;
    std::shared_ptr<const Image> info;
    float hint_w = 0, hint_h = 0;
    float draw_w = 0, draw_h = 0;
    int table_columns = 0;
  };

  std::vector<ChartBlock> charts_;
  std::size_t chart_budget = kMaxCharts;
  std::vector<ImageSlot> images_;
  using Assets = std::unordered_map<std::string, std::shared_ptr<const Image>>;
  Assets assets;
  Assets previous_assets;
  std::shared_ptr<const ImageMap> approved;
  float last_image_layout_width_ = 0;
  const gUIkits::Element* open_fence = nullptr;
  bool incomplete_line = false;
  bool streaming = false;

  std::shared_ptr<const Image> image(std::string_view src, const LoadImage& load) {
    if (src.empty() || (approved ? approved->empty() : !load)) return {};
    const std::string key(src);
    if (approved) {
      const auto it = approved->find(key);
      if (it == approved->end()) return {};
      return std::shared_ptr<const Image>(approved, &it->second);
    }
    if (auto it = assets.find(key); it != assets.end()) return it->second;
    if (assets.size() >= kMaxImages) return {};
    auto& asset = assets[key];
    if (auto old = previous_assets.find(key); old != previous_assets.end() && old->second)
      return asset = old->second;
    auto result = load(src);
    if (result.width > 0 && result.height > 0 && (!result.path.empty() || !result.svg_data.empty()))
      asset = std::make_shared<Image>(std::move(result));
    return asset;
  }

  void collect_charts(gUIkits::Element&, const LoadImage&, std::vector<ChartBlock>&);
  void rebuild(gUIkits::Element&, const LoadImage&, const ImageHints&, bool nested = false);
  void collect_images(gUIkits::Element&, int, const LoadImage&, const ImageHints&);
  void layout_images(const gUIkits::Element&);
  void paint(const gUIkits::Element&, gUIkits::RenderCommandList&) const;
};

Renderer::Renderer() : impl_(std::make_unique<Impl>()) {}
Renderer::~Renderer() = default;

void Renderer::detach() {
  impl_->open_fence = nullptr;
  impl_->incomplete_line = false;
  for (auto& chart : impl_->charts_) chart.element = nullptr;
  impl_->images_.clear();
}

void Renderer::reset() { impl_ = std::make_unique<Impl>(); }

void Renderer::rebuild(gUIkits::Element& host, const LoadImage& load, const ImageHints& hints) {
  detach();
  impl_->streaming = false;
  impl_->rebuild(host, load, hints);
}

void Renderer::rebuild_stream(gUIkits::Element& host, bool finished,
                              const LoadImage& load, const ImageHints& hints) {
  detach();
  impl_->streaming = true;
  if (!finished) {
    if (const auto* widget = host.widget_as<gUIkits::MarkdownWidget>()) {
      impl_->open_fence = widget->open_code_fence();
      const auto& source = widget->markdown();
      impl_->incomplete_line = !source.empty() && source.back() != '\n';
    }
  }
  impl_->rebuild(host, load, hints);
}

void Renderer::rebuild_range(gUIkits::Element& host, bool finished, std::size_t& remaining,
                             const std::shared_ptr<const ImageMap>& approved, bool nested) {
  // An empty table identifies a range with no approved assets. A normal
  // standalone renderer uses the caller's loader and has no table.
  static const auto empty = std::make_shared<const ImageMap>();
  const auto& next = approved ? approved : empty;
  if (impl_->approved != next) {
    // Never transition from an old marker after the host revokes a path.
    for (auto& chart : impl_->charts_)
      if (chart.uses_images) chart.plot.reset();
    impl_->approved = next;
  }
  if (nested) {
    // Code in a nested Markdown or code block stays literal, even if it
    // names a chart language. Images still go through the approved map.
    detach();
    impl_->rebuild(host, {}, {}, true);
    return;
  }
  impl_->chart_budget = std::min(remaining, kMaxCharts);
  rebuild_stream(host, finished);
  remaining -= std::min(remaining, impl_->charts_.size());
}

void Renderer::Impl::rebuild(gUIkits::Element& host, const LoadImage& load, const ImageHints& hints, bool nested) {
  previous_assets = std::exchange(assets, {});
  auto previous = std::exchange(charts_, {});
  if (!nested) collect_charts(host, load, previous);
  collect_images(host, 0, load, hints);
  previous_assets.clear();
  layout_images(host);
}

bool Renderer::needs_frame_update() const {
  return std::any_of(impl_->charts_.begin(), impl_->charts_.end(), [](const auto& chart) {
    return chart.element && chart.plot && chart.plot->needs_frame_update(*chart.element);
  });
}

void Renderer::update(float delta_ms) {
  for (auto& chart : impl_->charts_)
    if (chart.element && chart.plot && chart.plot->needs_frame_update(*chart.element))
      chart.plot->update(delta_ms, *chart.element);
}

bool Renderer::needs_image_resize(const gUIkits::Element& host) const {
  return !impl_->images_.empty() && host.width() > 0 &&
         std::fabs(host.width() - impl_->last_image_layout_width_) > 4;
}

void Renderer::resize(const gUIkits::Element& host) {
  if (needs_image_resize(host)) impl_->layout_images(host);
}

void Renderer::paint(const gUIkits::Element& host, gUIkits::RenderCommandList& commands) const {
  impl_->paint(host, commands);
}

std::size_t Renderer::loaded_image_count() const { return impl_->images_.size(); }

void Renderer::Impl::collect_charts(gUIkits::Element& host, const LoadImage& load,
                                     std::vector<ChartBlock>& previous) {
  std::string language;
  if (host.class_names().count("md-code-block")) {
    for (const auto& name : host.class_names()) {
      if (name.compare(0, 5, "lang-") != 0) continue;
      language = name.substr(5);
      for (auto& c : language) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
      break;
    }
  }
  if (language == "info") language = "infographic";
  const bool json_chart = language == "gcharts" || language == "charts" ||
                          language == "gchart" || language == "echarts";
  if (!json_chart && language != "mermaid" && language != "dot" && language != "graphviz" &&
      language != "dotgraph" && language != "infographic") {
    host.for_each_child([&](auto* child) { collect_charts(*child, load, previous); });
    return;
  }

  ChartBlock chart{};
  chart.element = &host;
  chart.language = language;
  const bool open = &host == open_fence;
  bool tentative = false;
  try {
    if (charts_.size() >= chart_budget) throw std::length_error("Only 24 charts fit in one preview");
    std::size_t last_line = 0;
    host.for_each_child([&](const auto* line) {
      last_line = chart.source.size();
      append_text(*line, chart.source);
      chart.source += '\n';
      if (chart.source.size() > chart_bytes) throw std::length_error("Chart source exceeds 64 KiB");
    });
    if (open) {
      tentative = true;
      chart.state = "pending";
      if (json_chart) chart.source = preview_option(chart.source);
      else {
        // The projection adds a newline to every rendered line, even when
        // the transport ended in the middle of a node, label or escape.
        if (incomplete_line) chart.source.resize(last_line);
        chart.diagram_draft = true;
      }
    }
    if (!open || !chart.source.empty()) {
      // Keep identities local to their fence ordinal while a stream grows.
      // A duplicate fence must never consume another slot's active plot.
      const auto index = charts_.size();
      auto* prior = index < previous.size() && previous[index].language == language
                        ? &previous[index] : nullptr;
      if (!streaming) {
        const auto found = std::find_if(previous.begin(), previous.end(), [&](const auto& old) {
          return old.plot && old.language == language && old.source == chart.source;
        });
        prior = found == previous.end() ? nullptr : &*found;
      }
      chart.state = open ? "ready" : "completed";
      chart.operation = "created";
      if (chart.diagram_draft) {
        const bool extends = prior && prior->diagram_draft &&
                             chart.source.compare(0, prior->source.size(), prior->source) == 0;
        if (!extends || chart.source != prior->source)
          chart.plot = gChart::api::preview_markdown_diagram(host, language, chart.source);
        if (chart.plot) {
          if (extends && prior->plot) {
            chart.state = "updating";
            chart.operation = "replaced";
          }
        } else if (extends && prior->plot) {
          chart.plot = std::move(prior->plot);
          chart.state = prior->state;
          chart.operation = "cached";
        } else {
          chart.state = "pending";
          chart.operation.clear();
        }
      } else if (prior && !prior->diagram_draft && prior->plot && !prior->uses_images && prior->source == chart.source) {
        chart.plot = std::move(prior->plot);
        if (open && prior->state == "updating") chart.state = prior->state;
        chart.operation = "cached";
      } else if (json_chart) {
        const auto resolve = [&](std::string_view src) {
          chart.uses_images = true;
          auto asset = image(src, load);
          return asset && asset->svg_data.empty() ? asset->path : std::string{};
        };
        if (streaming) {
          if (prior) chart.plot = std::move(prior->plot);
          using gChart::api::PlotUpdate;
          const auto change = gChart::api::update_markdown_chart(
              chart.plot, chart.source, 640.0f, chart_height, resolve);
          if (change == PlotUpdate::Unchanged) chart.operation = "cached";
          if (change == PlotUpdate::Appended || change == PlotUpdate::Replaced) {
            chart.operation = change == PlotUpdate::Appended ? "appended" : "replaced";
            if (open) chart.state = "updating";
          }
        } else {
          chart.plot = gChart::api::create_markdown_chart(chart.source, 640.0f, chart_height, resolve);
        }
      } else {
        chart.plot = gChart::api::create_markdown_diagram(host, language, chart.source);
      }
    }
  } catch (const std::exception& error) {
    chart.plot.reset();
    chart.operation.clear();
    chart.state = tentative ? "pending" : "error";
    // Older gChart fences started with a chart type such as "bar {".
    // Keep the source visible and explain the format change in the preview.
    const auto first = chart.source.find_first_not_of(" \t\r\n");
    if (tentative) chart.error.clear();
    else if (json_chart && first != std::string::npos && chart.source[first] != '{')
      chart.error = "gCharts · Use an ECharts JSON object with a series array.";
    else
      chart.error = (json_chart ? "gCharts" : language) + " · " + error.what();
  }
  const bool pending = chart.state == "pending";
  host.set_attribute("data-chart-state", chart.state);
  if (!chart.operation.empty()) host.set_attribute("data-chart-update", chart.operation);
  else host.remove_attribute("data-chart-update");
  host.toggle_class("md-chart-pending", pending);
  host.toggle_class("md-chart-error", chart.state == "error");
  host.toggle_class("md-chart-block", pending || chart.plot != nullptr);
  // A Markdown fence owns code lines, so it cannot use the leaf widget's
  // intrinsic layout directly. Expose the recording's aspect and maximum
  // painted height for hosts that opt into responsive diagram styles.
  const bool diagram = !json_chart && (pending || chart.plot);
  host.toggle_class("md-diagram-block", diagram);
  float width = 0, height = 0;
  if (diagram && chart.plot && chart.plot->measure_intrinsic_size(
          host, std::numeric_limits<float>::max(), 0, width, height) &&
      width > 0 && height > 0 && std::isfinite(width) && std::isfinite(height)) {
    host.set_custom_property("--md-diagram-ratio", std::to_string(width) + " / " + std::to_string(height));
    host.set_custom_property("--md-diagram-max-h", std::to_string(height) + "px");
  } else {
    host.remove_custom_property("--md-diagram-ratio");
    host.remove_custom_property("--md-diagram-max-h");
  }
  if (chart.plot || pending) {
    host.remove_attribute("title");
    host.set_attribute("role", pending ? "status" : "img");
    host.set_attribute("aria-label", pending ? "Receiving chart…" :
                       json_chart ? "gCharts plot" : language + " diagram");
  } else {
    host.remove_attribute("role");
    host.set_attribute("title", chart.error);
    host.set_attribute("aria-label", chart.error);
  }
  charts_.push_back(std::move(chart));
}

void Renderer::Impl::collect_images(gUIkits::Element& node, int table_columns,
                                    const LoadImage& load, const ImageHints& hints) {
  if (node.class_names().count("md-code-block") || node.class_names().count("md-code")) return;
  if (node.class_names().count("md-table") && node.child_count())
    table_columns = static_cast<int>(node.child_at(0)->child_count());

  if (node.class_names().count("md-img")) {
    const auto* src_attr = node.attribute("src");
    const std::string src = src_attr ? *src_attr : std::string{};
    auto asset = image(src, load);
    node.toggle_class("md-img-loaded", asset != nullptr);
    node.toggle_class("md-img-badge", !asset);
    if (!src.empty() && !node.attribute("title")) node.set_attribute("title", src);
    if (asset) {
      node.set_attribute("role", "img");
      if (approved) {
        std::string label;
        append_text(node, label);
        node.set_attribute("aria-label", label);
      }
      ImageSlot slot{&node, std::move(asset)};
      slot.table_columns = table_columns;
      if (auto hint = hints.find(src); hint != hints.end()) {
        slot.hint_w = hint->second.width;
        slot.hint_h = hint->second.height;
      }
      images_.push_back(std::move(slot));
    } else {
      node.remove_attribute("role");
      if (approved) {
        node.remove_attribute("aria-label");
        node.remove_custom_property("--md-img-w");
        node.remove_custom_property("--md-img-h");
      }
    }
    return;
  }
  node.for_each_child([&](auto* child) { collect_images(*child, table_columns, load, hints); });
}

void Renderer::Impl::layout_images(const gUIkits::Element& host) {
  const float host_w = host.width() > 0 ? host.width() : 440.0f;
  last_image_layout_width_ = host_w;
  const float inner_w = std::max(16.0f, host_w - 44.0f);

  for (auto& img : images_) {
    if (!img.element || img.info->width <= 0 || img.info->height <= 0) continue;
    float nat_w = static_cast<float>(img.info->width);
    float nat_h = static_cast<float>(img.info->height);
    if (img.hint_w > 0.0f && img.hint_h > 0.0f) {
      nat_w = img.hint_w;
      nat_h = img.hint_h;
    } else if (img.hint_w > 0.0f) {
      nat_h = nat_h * (img.hint_w / nat_w);
      nat_w = img.hint_w;
    } else if (img.hint_h > 0.0f) {
      nat_w = nat_w * (img.hint_h / nat_h);
      nat_h = img.hint_h;
    }

    float max_w = inner_w;
    float max_h = 480.0f;
    if (img.table_columns > 0) {
      max_w = std::max(72.0f, inner_w / static_cast<float>(img.table_columns) - 28.0f);
      max_h = 260.0f;
    }

    const float scale = std::min({1.0f, max_w / nat_w, max_h / nat_h});
    img.draw_w = std::max(16.0f, std::floor(nat_w * scale));
    img.draw_h = std::max(16.0f, std::floor(nat_h * scale));
    img.element->set_custom_property("--md-img-w", std::to_string(static_cast<int>(img.draw_w)) + "px");
    img.element->set_custom_property("--md-img-h", std::to_string(static_cast<int>(img.draw_h)) + "px");
    img.element->mark_style_dirty();
  }
}

void Renderer::Impl::paint(const gUIkits::Element& host, gUIkits::RenderCommandList& commands) const {
  // The Markdown projection owns the fence elements and this widget owns the plots and image slots.
  for (const auto& chart : charts_) {
    if (!chart.element) continue;
    const auto& slot = *chart.element;
    const float x = slot.absolute_x() - host.absolute_x();
    const float y = slot.absolute_y() - host.absolute_y();
    if (slot.width() <= 0 || slot.height() <= 0 || y >= host.height() || y + slot.height() <= 0) continue;
    const float content_x = x + host.scroll_x();
    const float content_y = y + host.scroll_y();
    commands.save();
    commands.translate(content_x, content_y);
    commands.clip_rect(0, 0, slot.width(), slot.height());
    if (chart.plot) {
      commands.push_transform_prefix(gUIkits::graphics::make_translation(content_x, content_y));
      chart.plot->emit_render_commands(slot, commands);
      commands.pop_transform_prefix();
    } else {
      const auto& style = slot.computed_style();
      const auto first_line = chart.state == "pending" ? "Receiving chart…" :
          chart.error.substr(0, chart.error.find('\n'));
      commands.draw_text(first_line, 12, 8, style.font_family, 13, true, style.text_color);
    }
    commands.restore();
  }

  for (const auto& img : images_) {
    if (!img.element || !img.info) continue;
    const auto& slot = *img.element;
    const float x = slot.absolute_x() - host.absolute_x();
    const float y = slot.absolute_y() - host.absolute_y();
    if (slot.width() <= 0 || slot.height() <= 0 || y >= host.height() || y + slot.height() <= 0) continue;
    const float content_x = x + host.scroll_x();
    const float content_y = y + host.scroll_y();
    const float aspect = static_cast<float>(img.info->width) / std::max(1.0f, static_cast<float>(img.info->height));
    float w = slot.width();
    float h = w / aspect;
    if (h > slot.height()) {
      h = slot.height();
      w = h * aspect;
    }
    const float dx = content_x + std::floor((slot.width() - w) * 0.5f);
    const float dy = content_y + std::floor((slot.height() - h) * 0.5f);

    commands.save();
    commands.clip_rect(content_x, content_y, slot.width(), slot.height());
    if (!img.info->svg_data.empty()) {
      commands.draw_svg_data(img.info->svg_data, dx, dy, w, h);
    } else if (!img.info->path.empty()) {
      commands.draw_image(img.info->path, dx, dy, w, h);
    }
    commands.restore();
  }
}

void StreamingWidget::begin_stream() {
  renderer_.reset();
  set_markdown({});
  // Clear the prior message even if the very first chunk of the next one
  // ends inside a UTF-8 scalar and cannot be published yet.
  if (auto* host = host_element()) MarkdownWidget::update(0, *host);
  finished_ = false;
  refresh_ = true;
}

void StreamingWidget::finish_stream() {
  if (!finished_) refresh_ = true;
  finished_ = true;
}

bool StreamingWidget::needs_frame_update(const gUIkits::Element&) const {
  return refresh_ || projection_pending() || rendered_ != projection_generation() ||
         renderer_.needs_frame_update();
}

void StreamingWidget::update(float delta_ms, gUIkits::Element& host) {
  const bool detached = rendered_ != projection_generation() || projection_pending();
  if (detached) renderer_.detach();
  MarkdownWidget::update(delta_ms, host);
  if (refresh_ || detached || rendered_ != projection_generation()) {
    renderer_.rebuild_stream(host, finished_);
    rendered_ = projection_generation();
    refresh_ = false;
    host.mark_paint_dirty();
  }
  if (renderer_.needs_frame_update()) {
    renderer_.update(delta_ms);
    host.mark_paint_dirty();
  }
}

void StreamingWidget::emit_render_commands(const gUIkits::Element& host,
                                            gUIkits::RenderCommandList& commands) {
  if (rendered_ == projection_generation()) renderer_.paint(host, commands);
}

} // namespace markdown
