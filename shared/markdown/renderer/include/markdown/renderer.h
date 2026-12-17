#pragma once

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

struct ImageHint {
  float width = 0;
  float height = 0;
};

// Decorates a gUIkits MarkdownWidget projection. The host chooses which
// assets may be loaded. An empty result keeps the original image label.
class Renderer {
public:
  using LoadImage = std::function<Image(std::string_view)>;
  using ImageHints = std::unordered_map<std::string, ImageHint>;

  Renderer();
  ~Renderer();
  // Detach before replacing the projection. Destroy the renderer when the
  // document's asset root changes, to invalidate all cached paths.
  void detach();
  void rebuild(gUIkits::Element& host, const LoadImage& load = {}, const ImageHints& hints = {});
  void resize(const gUIkits::Element& host);
  void paint(const gUIkits::Element& host, gUIkits::RenderCommandList& commands) const;
  std::size_t loaded_image_count() const;

private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

} // namespace markdown
