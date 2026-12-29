#pragma once

#include <markdown/export.h>
#include <cstddef>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>

namespace gUIkits { class Element; class RenderCommandList; }

namespace markdown {

struct Image {
  std::string path;
  std::string svg_data;
  int width = 0;
  int height = 0;
};

using ImageMap = std::unordered_map<std::string, Image>;

struct ImageHint {
  float width = 0;
  float height = 0;
};

// Decorates a gUIkits MarkdownWidget projection. The host chooses which
// assets may be loaded. An empty result keeps the original image label.
class Renderer {
public:
  static constexpr std::size_t kMaxCharts = 24;
  static constexpr std::size_t kMaxImages = 64;
  using LoadImage = std::function<Image(std::string_view)>;
  using ImageHints = std::unordered_map<std::string, ImageHint>;

  GUIKITS_MARKDOWN_API Renderer();
  GUIKITS_MARKDOWN_API ~Renderer();
  // Detach before replacing the projection. Destroy the renderer when the
  // document's asset root changes, to invalidate all cached paths.
  GUIKITS_MARKDOWN_API void detach();
  // Discard all prior message state, including cached plot identities.
  GUIKITS_MARKDOWN_API void reset();
  GUIKITS_MARKDOWN_API void rebuild(gUIkits::Element& host, const LoadImage& load = {}, const ImageHints& hints = {});
  // Call after a successful MarkdownWidget publication. Finish once at EOF
  // even if no more bytes arrived, to validate the last unterminated fence.
  GUIKITS_MARKDOWN_API void rebuild_stream(gUIkits::Element& host, bool finished = false,
                      const LoadImage& load = {}, const ImageHints& hints = {});
  GUIKITS_MARKDOWN_API bool needs_frame_update() const;
  GUIKITS_MARKDOWN_API void update(float delta_ms);
  GUIKITS_MARKDOWN_API void resize(const gUIkits::Element& host);
  GUIKITS_MARKDOWN_API void paint(const gUIkits::Element& host, gUIkits::RenderCommandList& commands) const;
  GUIKITS_MARKDOWN_API std::size_t loaded_image_count() const;

  // Ranges of a document share a chart budget and approved images.
  // For nested text, keep chart and diagram fences literal.
  GUIKITS_MARKDOWN_API void rebuild_range(gUIkits::Element& host, bool finished, std::size_t& remaining,
                     const std::shared_ptr<const ImageMap>& approved, bool nested = false);
  GUIKITS_MARKDOWN_API bool needs_image_resize(const gUIkits::Element& host) const;

private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

} // namespace markdown
