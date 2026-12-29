#include <gUIkits/motion/spring.h>

#include <cmath>

namespace gUIkits::motion {

void Spring::advance(double seconds, double target, double frequency, double damping_ratio) {
  if (!(seconds > 0 && frequency > 0 && damping_ratio >= 0) ||
      !std::isfinite(seconds) || !std::isfinite(target) ||
      !std::isfinite(frequency) || !std::isfinite(damping_ratio)) return;
  const double x = position - target;
  const double a = frequency * damping_ratio;
  const double d = frequency * frequency - a * a;
  double c, s;
  if (std::abs(d) < 1e-8) {
    c = std::exp(-a * seconds);
    s = c * seconds;
  } else if (d > 0) {
    const double b = std::sqrt(d);
    const double decay = std::exp(-a * seconds);
    c = decay * std::cos(b * seconds);
    s = decay * std::sin(b * seconds) / b;
  } else {
    const double b = std::sqrt(-d);
    const double slow = std::exp(-frequency * frequency / (a + b) * seconds);
    const double fast = std::exp(-(a + b) * seconds);
    c = (slow + fast) * 0.5;
    s = (slow - fast) / (2 * b);
  }
  position = target + x * c + (velocity + a * x) * s;
  velocity = velocity * c - (a * velocity + frequency * frequency * x) * s;
}

} // namespace gUIkits::motion
