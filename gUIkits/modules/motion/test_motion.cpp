#include <gUIkits/motion/drag_velocity.h>
#include <gUIkits/motion/fling.h>
#include <gUIkits/motion/frame_clock.h>
#include <gUIkits/motion/layout.h>
#include <gUIkits/motion/spring.h>
#include <gUIkits/motion/stack.h>
#include <gUIkits/motion/timeline.h>

#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace gUIkits;
using namespace gUIkits::motion;

namespace {
void check(bool ok, const char* message) {
  if (!ok) throw std::runtime_error(message);
}

void check_stack() {
  NotificationSequence s(500, 200, 3000);
  s.start(3);
  check(s.advance(100, false, false).animating && s.progress(0) == .5f, "first item fades in");
  check(!s.advance(100, false, false).animating && s.next_delay(1000, false) == 300, "sleep between items");
  check(s.advance(340, false, false).changed && s.count() == 2, "staggered reveal");
  check(s.advance(0, true, false).changed && s.count() == 3, "reduced motion completes the batch");
  check(!s.advance(4000, false, true).animating && s.count() == 3, "expanded cards remain visible");
  check(s.advance(0, false, false).changed && !s.count(), "expired on collapse");
  s.start(3);
  check(!s.advance(9000, false, false).animating && !s.count(), "no replay after sleep");
  s.start(2);
  s.dismiss();
  check(!s.advance(800, false, false).changed && !s.count(), "cancelled batch stays closed");
  auto card = stack_placement(2, 100, .5f, 6, 4, .5f, 8);
  check(card.inset == 6 && card.top == 52 && card.opacity == .5f, "blend stack positions and entry");
}

void check_animation() {
  auto clock = std::make_shared<Timeline>(500);
  Animation a;
  a.timeline = clock;
  a.delay_ms = 20;
  a.duration_ms = 100;
  a.easing_fn = easing::linear;
  a.iteration_count = 1.5f;
  a.direction = AnimationDirection::Alternate;
  check(!a.progress(510), "no fill during delay");
  a.fill_mode = AnimationFillMode::Both;
  check(a.progress(510) == 0 && a.progress(645) == .75f, "alternate and backwards fill");
  check(clock->control(540, true, 2) && a.progress(950) == .2f, "pause group");
  check(clock->control(950, false, 2) && a.progress(970) == .6f, "rebase rate");
  a.set_paused(true, 970);
  check(a.held() && a.progress(1070) == .6f, "pause track on group clock");
  a.set_paused(false, 1070);
  check(a.progress(1080) == .8f, "resume track");
  check(!clock->finish(a.is_active(1080)), "no early completion");
  check(clock->finish(a.is_active(1200)) && !clock->finish(false), "one completion");
  clock->control(1200, false, 1, 0);
  check(a.progress(1200) == .5f && !a.is_active(1200), "retain fractional final sample");
  check(a.reduce(1200) && a.progress(1200) == .5f, "reduced fill");
  a.infinite = true;
  check(!a.reduce(1200), "drop infinite decoration");
}

void check_schedule() {
  auto clock = std::make_shared<Timeline>(0, true);
  Animation a, b, c;
  a.timeline = b.timeline = c.timeline = clock;
  a.duration_ms = 80;
  b.duration_ms = 100;
  b.delay_ms = 15;
  c.duration_ms = 200;
  c.step = 3;
  c.easing_fn = easing::linear;
  StepSchedule schedule;
  schedule.add(c);
  schedule.add(b);
  schedule.add(a);
  Animation loop;
  loop.duration_ms = 5000;
  loop.infinite = true;
  schedule.add(loop);
  const float span = schedule.compose();
  c.start_time_ms = schedule.start(c.step);
  check(span == 315 && c.start_time_ms == 115, "parallel maximum and sparse sequence");
  check(schedule.compose() == span && schedule.start(c.step) == 115, "repeat composition");
  Animation extra;
  extra.duration_ms = 130;
  schedule.add(extra);
  check(schedule.compose() == 330 && schedule.start(c.step) == 130, "add parallel track");
  check(clock->drive(.5f, span) && c.held() && c.progress(900) == .2125f, "external progress");
  check(!clock->drive(.5f, span) && !clock->control(0, false, 1, 100), "no redundant tick");
  check(clock->drive(std::nullopt, span) && !c.progress(901), "absent input");
  check(clock->drive(2, span) && clock->sample(0) == span, "clamp progress");
  check(c.reduce(0) && !c.progress(0) && clock->drive(.5f, span), "restore driven track");
}

void check_sampling() {
  Transition t;
  t.duration_ms = 80;
  t.delay_ms = 10;
  t.easing_type = EasingType::Linear;
  check(t.progress(9) == 0 && t.progress(30) == .25f && t.is_complete(90), "linear transition");
  t.easing_type = EasingType::EaseIn;
  check(t.progress(30) == .0625f, "change transition easing");
  t.easing_type = EasingType::CubicBezier;
  t.bezier[0] = t.bezier[1] = .25f;
  t.bezier[2] = t.bezier[3] = .75f;
  check(std::abs(t.progress(30) - .25f) < .001f, "custom transition curve");
  const std::vector<Keyframe<float>> points{{0, 2}, {.5f, 6}, {1, 4}};
  auto mix = [](float a, float b, float p) { return a + (b - a) * p; };
  check(sample_keyframes(points, .25f, mix) == 4 && sample_keyframes(points, .75f, mix) == 5,
        "piecewise interpolation");
  struct Rect { float x, y, w, h; };
  SharedElement<Rect> rect{{0, 5, 10, 30}, {20, 15, 30, 10}};
  check(rect.sample(.5f).x == 10 && rect.sample(2).h == 10, "layout interpolation");
}

void check_physics() {
  FrameClock frames;
  check(frames.tick(5) == 0 && frames.tick(6) == 100 && frames.tick(5) == 0, "frame clock");
  for (double damping : {.6, 1., 1.5}) {
    Spring a{1, -2}, b = a;
    a.advance(.2, 0, 22, damping);
    for (int i = 0; i < 24; ++i) b.advance(1. / 120, 0, 22, damping);
    check(std::abs(a.position - b.position) < 1e-8, "frame-rate independent spring");
  }
  DragVelocity velocity;
  velocity.reset(0, 0);
  velocity.move(20, 20);
  check(velocity.release(21) == 1000 && velocity.release(90) == 0, "velocity timeout");
  Fling fling;
  fling.start(velocity.release(21));
  fling.advance(16, [](float distance) { return distance < 0; });
  check(!fling.running(), "stop at boundary");
}
} // namespace

int main() try {
  check_stack();
  check_animation();
  check_schedule();
  check_sampling();
  check_physics();
  return 0;
} catch (const std::exception& e) {
  std::cerr << e.what() << '\n';
  return 1;
}
