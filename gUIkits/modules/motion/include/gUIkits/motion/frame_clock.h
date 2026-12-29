#pragma once

#include <algorithm>
#include <cmath>
#include <optional>

namespace gUIkits::motion {

// Display timestamps are in seconds. Keep the animation clock independent
// from frame statistics, which discard samples when the display rate changes.
class FrameClock {
public:
  float tick(double timestamp) {
    if (!std::isfinite(timestamp)) {
      reset();
      return 0;
    }
    if (last_ && timestamp <= *last_) return 0;
    const double seconds = last_ ? timestamp - *last_ : 0;
    last_ = timestamp;
    return static_cast<float>(std::min(seconds, 0.1) * 1000);
  }

  void reset() { last_.reset(); }

private:
  std::optional<double> last_;
};

} // namespace gUIkits::motion
