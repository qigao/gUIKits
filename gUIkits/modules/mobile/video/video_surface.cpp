#include <gUIkits/mobile/video_surface.h>

#include <gcanvas/context.hpp>
#include <gcanvas/transform.hpp>
#include <algorithm>
#include <cmath>

namespace gUIkits::mobile {

bool VideoSurface::upload(VideoFrames &frames) {
  if (image_ && (image_->get_width() != frames.width() || image_->get_height() != frames.height()))
    return false;
  const auto *frame = frames.take();
  if (!frame) return false;
  if (!image_) {
    image_ = &context_.create_image(frames.width(), frames.height(), 4, frame->rgba.data(),
                                    frame->rgba.size());
  } else {
    image_->update_data(frame->rgba.data(), frame->rgba.size());
  }
  timestamp_ = frame->timestamp_us;
  return true;
}

bool VideoSurface::draw(float x, float y, float width, float height, int degrees, bool mirror) {
  if (!image_ || degrees % 90 || !(width > 0 && height > 0) ||
      !std::isfinite(x) || !std::isfinite(y) || !std::isfinite(width) || !std::isfinite(height))
    return false;
  const int turn = (degrees / 90 % 4 + 4) % 4;
  const float w = static_cast<float>(image_->get_width());
  const float h = static_cast<float>(image_->get_height());
  const float scale = std::min(width / (turn % 2 ? h : w), height / (turn % 2 ? w : h));
  constexpr float cosine[] = {1, 0, -1, 0}, sine[] = {0, 1, 0, -1};
  const float sx = mirror ? -scale : scale;
  const gcanvas::Transform transform{sx * cosine[turn], scale * sine[turn],
                                     -sx * sine[turn], scale * cosine[turn],
                                     x + width * .5f, y + height * .5f};
  context_.draw_image(-w * .5f, -h * .5f, w, h, *image_, transform);
  return true;
}
} // namespace gUIkits::mobile
