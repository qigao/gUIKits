#include <markdown/renderer.h>
#include <gChart/markdown_chart.h>
#include <gUIkits/computed_style.h>
#include <gUIkits/element.h>
#include <gUIkits/render_command.h>
#include <gUIkits/widget.h>

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>
#include <vector>

namespace markdown {
namespace {
constexpr float chart_height = 280.0f;
constexpr std::size_t chart_limit = 24;
constexpr std::size_t image_limit = 64;

void append_text(const gUIkits::Element& element, std::string& text) {
  text += element.text();
  element.for_each_child([&](const auto* child) { append_text(*child, text); });
}
} // namespace

struct Renderer::Impl {
  struct ChartBlock {
    const gUIkits::Element* element;
    std::string language;
    std::string source;
    std::unique_ptr<gUIkits::Widget> plot;
    std::string error;
  };

  struct ImageSlot {
    gUIkits::Element* element;
    std::shared_ptr<const Image> info;
    float hint_w = 0, hint_h = 0;
    float draw_w = 0, draw_h = 0;
    int table_columns = 0;
  };

  std::vector<ChartBlock> charts_;
  std::vector<ImageSlot> images_;
  using Assets = std::unordered_map<std::string, std::shared_ptr<const Image>>;
  Assets assets;
  Assets previous_assets;
  float last_image_layout_width_ = 0;

  std::shared_ptr<const Image> image(std::string_view src, const LoadImage& load) {
    if (!load || src.empty()) return {};
    const std::string key(src);
    if (auto it = assets.find(key); it != assets.end()) return it->second;
    if (assets.size() >= image_limit) return {};
    auto& asset = assets[key];
    if (auto old = previous_assets.find(key); old != previous_assets.end() && old->second)
      return asset = old->second;
    auto result = load(src);
    if (result.width > 0 && result.height > 0 && (!result.path.empty() || !result.svg_data.empty()))
      asset = std::make_shared<Image>(std::move(result));
    return asset;
  }

  void collect_charts(gUIkits::Element&, const LoadImage&, std::vector<ChartBlock>&);
  void collect_images(gUIkits::Element&, int, const LoadImage&, const ImageHints&);
  void layout_images(const gUIkits::Element&);
  void paint(const gUIkits::Element&, gUIkits::RenderCommandList&) const;
};

Renderer::Renderer() : impl_(std::make_unique<Impl>()) {}
Renderer::~Renderer() = default;

void Renderer::detach() {
  for (auto& chart : impl_->charts_) chart.element = nullptr;
  impl_->images_.clear();
}

void Renderer::rebuild(gUIkits::Element& host, const LoadImage& load, const ImageHints& hints) {
  detach();
  impl_->previous_assets = std::exchange(impl_->assets, {});
  auto previous = std::exchange(impl_->charts_, {});
  impl_->collect_charts(host, load, previous);
  impl_->collect_images(host, 0, load, hints);
  impl_->previous_assets.clear();
  impl_->layout_images(host);
}

void Renderer::resize(const gUIkits::Element& host) {
  if (!impl_->images_.empty() && host.width() > 40 &&
      std::fabs(host.width() - impl_->last_image_layout_width_) > 4) {
    impl_->layout_images(host);
  }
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

  ChartBlock chart{&host, language, {}, {}, {}};
  try {
    if (charts_.size() >= chart_limit) throw std::length_error("Only 24 charts fit in one preview");
    host.for_each_child([&](const auto* line) {
      append_text(*line, chart.source);
      chart.source += '\n';
    });
    const auto cached = std::find_if(previous.begin(), previous.end(), [&](const auto& old) {
      return old.language == language && !old.source.empty() && old.source == chart.source;
    });
    if (cached != previous.end() && cached->plot) {
      chart.plot = std::move(cached->plot);
      cached->source.clear();
    } else if (json_chart) {
      chart.plot = gChart::api::create_markdown_chart(chart.source, 640.0f, chart_height,
          [&](std::string_view src) {
            auto asset = image(src, load);
            return asset && asset->svg_data.empty() ? asset->path : std::string{};
          });
    } else {
      chart.plot = gChart::api::create_markdown_diagram(host, language, chart.source);
    }
  } catch (const std::exception& error) {
    // Older gChart fences started with a chart type such as "bar {".
    // Keep the source visible and explain the format change in the preview.
    const auto first = chart.source.find_first_not_of(" \t\r\n");
    if (json_chart && first != std::string::npos && chart.source[first] != '{')
      chart.error = "gCharts · Use an ECharts JSON object with a series array.";
    else
      chart.error = (json_chart ? "gCharts" : language) + " · " + error.what();
  }
  if (chart.plot) {
    if (host.class_names().count("md-chart-error")) {
      host.remove_class("md-chart-error");
      host.remove_attribute("title");
    }
    host.set_attribute("role", "img");
    host.set_attribute("aria-label", json_chart ? "gCharts plot" : language + " diagram");
    host.add_class("md-chart-block");
  } else {
    host.remove_class("md-chart-block");
    host.set_attribute("title", chart.error);
    host.set_attribute("aria-label", chart.error);
    host.add_class("md-chart-error");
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
    auto asset = images_.size() < image_limit ? image(src, load) : nullptr;
    node.toggle_class("md-img-loaded", asset != nullptr);
    node.toggle_class("md-img-badge", !asset);
    if (!src.empty() && !node.attribute("title")) node.set_attribute("title", src);
    if (asset) {
      node.set_attribute("role", "img");
      ImageSlot slot{&node, std::move(asset)};
      slot.table_columns = table_columns;
      if (auto hint = hints.find(src); hint != hints.end()) {
        slot.hint_w = hint->second.width;
        slot.hint_h = hint->second.height;
      }
      images_.push_back(std::move(slot));
    }
    return;
  }
  node.for_each_child([&](auto* child) { collect_images(*child, table_columns, load, hints); });
}

void Renderer::Impl::layout_images(const gUIkits::Element& host) {
  const float host_w = host.width() > 60.0f ? host.width() : 440.0f;
  last_image_layout_width_ = host_w;
  const float inner_w = std::max(120.0f, host_w - 44.0f);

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
    } else if (const auto* style = slot.computed_style) {
      const auto first_line = chart.error.substr(0, chart.error.find('\n'));
      commands.draw_text(first_line, 12, 8, style->font_family, 13, true, style->text_color);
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

} // namespace markdown
