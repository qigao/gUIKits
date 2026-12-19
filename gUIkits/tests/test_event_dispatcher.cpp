#include <gUIkits/box.h>
#include <gUIkits/motion.h>
#include <gUIkits/navigation.h>
#include <gUIkits/detail/css_render_transform.h>
#include <limits>
#include <gUIkits/event.h>
#include <gUIkits/render_command.h>
#include <gUIkits/widget.h>

#include <tinytest.hpp>

#include <vector>

namespace {

class CaptureProbeWidget final : public gUIkits::Widget {
public:
  explicit CaptureProbeWidget(bool consume) : consume_(consume) {}

  void emit_render_commands(const gUIkits::Element &, gUIkits::RenderCommandList &) override {}

  bool handle_event(const gUIkits::Event &event, gUIkits::Element &) override {
    calls.push_back(event.type);
    if (event.type == gUIkits::EventType::MouseDown) {
      capturing = true;
    } else if (event.type == gUIkits::EventType::MouseUp) {
      capturing = false;
    }
    return consume_;
  }

  const char *type_name() const override { return "CaptureProbeWidget"; }
  bool wants_mouse_capture() const override { return capturing; }

  bool capturing = false;
  std::vector<gUIkits::EventType> calls;

private:
  bool consume_ = false;
};

struct CaptureHarness {
  gUIkits::Box box{nullptr};
  gUIkits::Element *root = nullptr;
  gUIkits::Element *capture = nullptr;
  gUIkits::Element *physical = nullptr;
  CaptureProbeWidget *probe = nullptr;

  explicit CaptureHarness(bool consume) {
    root = box.create("div", "root");
    capture = box.create_widget<CaptureProbeWidget>("div", "capture", consume);
    physical = box.create("div", "physical");
    probe = static_cast<CaptureProbeWidget *>(capture->widget);
    root->append(capture);
    root->append(physical);
    box.set_root(root);

    root->set_layout_bounds(0.0F, 0.0F, 300.0F, 100.0F);
    capture->set_layout_bounds(0.0F, 0.0F, 100.0F, 100.0F);
    physical->set_layout_bounds(150.0F, 0.0F, 100.0F, 100.0F);
  }
};

} // namespace

spec("NavigationStack") {
  it("keeps a root and commits a preview exactly once") {
    gUIkits::NavigationStack<int> pages(1);
    check_false(pages.pop());
    check_false(pages.begin_back());
    pages.push(2);
    pages.push(3);
    pages.replace(4);
    check(pages.size() == 3 && *pages.previous() == 2);
    check(pages.begin_back());
    pages.update_back(2);
    pages.update_back(std::numeric_limits<float>::quiet_NaN());
    check(pages.progress() == 1 && pages.current() == 4);
    pages.update_back(.4f);
    check_false(pages.needs_frame());
    check(pages.release_back(false));
    check_false(pages.advance(.016));
    check(pages.progress() < .4f && pages.progress() > 0);
    check(pages.begin_back());
    check(pages.release_back(true));
    check_false(pages.release_back(true));
    int pops = 0;
    for (int i = 0; i < 120; ++i) pops += pages.advance(1.0 / 120);
    check(pops == 1 && pages.current() == 2 && !pages.busy());
    check(pages.begin_back());
    pages.update_back(-1);
    check(pages.progress() == 0);
    pages.push(5);
    check_false(pages.release_back(true));
    check(pages.current() == 5 && !pages.busy());
    check(pages.begin_back() && pages.release_back(true) && pages.advance(0, true));
    check(pages.pop() && pages.current() == 1 && !pages.previous());
  }
}

spec("Automatic layout motion") {
  it("retargets from the visible rectangle and keeps the final layout stable") {
    using namespace gUIkits;
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* card = box.create("div", "card");
    root->append(card);
    box.set_root(root);
    box.set_viewport(400, 200);
    box.load_native_styles(R"([
      {"targets":[[{"id":"root"}]],"apply":"relative w-full h-full"},
      {"targets":[[{"id":"card"}]],"apply":"absolute top-0 left-0 w-[80px] h-[60px]"},
      {"targets":[[{"id":"card","class":["moved"]}]],"apply":"left-[160px] w-[160px]"}
    ])");
    card->set_attribute("data-motion-layout", "bounds");
    box.update();
    check_false(box.needs_animation_frame());
    const auto visible = [&] {
      return detail::css_render_rect_bounds(card, 0, 0, card->width(), card->height());
    };
    check(visible().width == 80);
    card->add_class("moved");
    box.update();
    check(card->x() == 160 && card->width() == 160);
    check(visible().x == 0 && visible().width == 80);
    check(box.needs_animation_frame());
    auto move = Event::mouse_move(50, 20);
    box.dispatch_event(move);
    check(box.hovered_element() == card);
    box.update_time(100);
    box.update();
    check(visible().x == 140 && visible().width == 150);
    box.dispatch_event(move);
    check(box.hovered_element() != card);
    card->remove_class("moved");
    box.update();
    check(visible().x == 140 && visible().width == 150);
    check(card->x() == 0 && card->width() == 80);
    card->set_presentation_offset(6, 2);
    check(visible().x == 146 && visible().y == 2);
    box.update_time(201);
    box.update();
    check_false(box.needs_animation_frame());
    check(visible().x == 6 && visible().width == 80);
    card->set_presentation_offset(0, 0);
    card->set_layout_motion(Element::LayoutMotion::Position, 120);
    box.update();
    card->add_class("moved");
    box.update();
    check(visible().x == 0 && visible().width == 160);
    motion::set_reduced_motion(box, true);
    check(visible().x == 160 && !box.needs_animation_frame());
    box.update();
    motion::set_reduced_motion(box, false);
    card->remove_attribute("data-motion-layout");
    card->remove_class("moved");
    box.update();
    check(visible().x == 0 && !box.needs_animation_frame());
  }
}

spec("Animated hit testing") {
  it("moves a gesture target without changing its layout or scheduling a timer") {
    CaptureHarness h(false);
    h.physical->set_presentation_offset(-100, 0);
    auto move = gUIkits::Event::mouse_move(75, 20);
    h.box.dispatch_event(move);
    check(h.box.hovered_element() == h.physical && h.physical->x() == 150);
    check_false(h.box.needs_animation_frame());
    h.physical->set_presentation_offset(0, 0);
    h.box.dispatch_event(move);
    check(h.box.hovered_element() != h.physical);
  }

  it("uses the sampled transform, including while paused, and restores the final bounds") {
    CaptureHarness h(false);
    using namespace gUIkits;
    check(motion::play(*h.physical, detail::StylePropertyId::TransformX, 100,
                       {{0, -100}, {1, 0}}, EasingType::Linear));
    h.box.update_time(50);
    auto move = Event::mouse_move(125, 20);
    h.box.dispatch_event(move);
    check(h.box.hovered_element() == h.physical);
    const auto id = reinterpret_cast<std::uintptr_t>(h.physical);
    h.box.animations().set_play_state(id, AnimationPlayState::Paused, h.box.time());
    check_false(h.box.needs_animation_frame());
    h.box.update_time(100);
    h.box.dispatch_event(move);
    check(h.box.hovered_element() == h.physical);
    h.box.animations().set_play_state(id, AnimationPlayState::Running, h.box.time());
    check(h.box.needs_animation_frame());
    h.box.update_time(51);
    h.box.dispatch_event(move);
    check(h.box.hovered_element() != h.physical);
    check_false(h.box.needs_animation_frame());
  }
}

spec("EventDispatcher routes captured pointer input exactly once") {
  it("retargets to capture while preserving the physical hover target") {
    CaptureHarness harness(false);
    bool clicked = false;
    harness.capture->on_click([&] { clicked = true; });

    auto down = gUIkits::Event::mouse_down(20.0F, 20.0F);
    harness.box.dispatch_event(down);
    check(harness.box.capturing_element() == harness.capture);

    harness.probe->calls.clear();
    auto move = gUIkits::Event::mouse_move(200.0F, 20.0F);
    harness.box.dispatch_event(move);

    check(move.target == harness.capture);
    check(harness.box.hovered_element() == harness.physical);
    check_equal(harness.probe->calls.size(), std::size_t{1});
    check(harness.probe->calls.front() == gUIkits::EventType::MouseMove);

    auto up = gUIkits::Event::mouse_up(200.0F, 20.0F);
    harness.box.dispatch_event(up);

    check(up.target == harness.capture);
    check_false(clicked);
    check(harness.box.capturing_element() == nullptr);
    check_equal(harness.probe->calls.size(), std::size_t{2});
    check(harness.probe->calls.back() == gUIkits::EventType::MouseUp);
  }

  it("reconciles capture after a widget consumes mouse up") {
    CaptureHarness harness(true);

    auto down = gUIkits::Event::mouse_down(20.0F, 20.0F);
    harness.box.dispatch_event(down);
    check_true(down.handled);
    check(harness.box.capturing_element() == harness.capture);

    harness.probe->calls.clear();
    auto up = gUIkits::Event::mouse_up(200.0F, 20.0F);
    harness.box.dispatch_event(up);

    check_true(up.handled);
    check(up.target == harness.capture);
    check(harness.box.capturing_element() == nullptr);
    check_equal(harness.probe->calls.size(), std::size_t{1});
    check(harness.probe->calls.front() == gUIkits::EventType::MouseUp);
  }
}
