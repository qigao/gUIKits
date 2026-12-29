#pragma once


namespace gUIkits::motion {

struct SpringConfig {
  double frequency = 26;
  double damping = 1;
};

// Exact solution for a damped unit-mass spring. Frequencies are in radians/s,
// velocities in property units/s. Changing target preserves position and velocity.
struct Spring {
  double position = 0;
  double velocity = 0;

  void advance(double seconds, double target, double frequency = 22, double damping_ratio = 0.74);
};

} // namespace gUIkits::motion
