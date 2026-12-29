#include <gUIkits/core/presentation.h>
#include <gUIkits/detail/motion_access.h>
#include <gUIkits/detail/motion_effects.h>
#include <gUIkits/core/box.h>
#include <gUIkits/detail/css_render_transform.h>
#include <limits>
#include <gUIkits/event.h>
#include <gUIkits/render_command.h>
#include <gUIkits/core/widget.h>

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

spec("Interactive timelines") {
  it("sequences parallel steps and scrubs percentage translations after resize") {
    using namespace gUIkits;
    Box box(nullptr);
    auto* owner = box.create("div", "group");
    auto* late = box.create("div", "late");
    auto* first = box.create("div", "first");
    auto* longer = box.create("div", "longer");
    auto* tail = box.create("div", "tail");
    // Schedule by style, independently of the child order.
    for (auto* element : {tail, late, first, longer}) owner->append(element);
    box.set_root(owner);
    box.set_viewport(200, 120);
    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("group")}).apply("relative w-full h-full");
      layer.keyframe("read", {
          {"motion-progress", {{0.0f, 0}, {1.0f, 1}}}
      });
      layer.keyframe("slide", {
          {"translateX", {{0.0f, 0}, {1.0f, "100%"}}},
          {"translateY", {{0.0f, "0%"}, {1.0f, "-50%"}}}
      });
      layer.rule({id("first")}).set("animation", "read 80ms linear both");
      layer.rule({id("longer")}).set("animation", "read 100ms linear 20ms both");
      layer.rule({id("late")}).apply("absolute left-0 top-0 w-full h-full").set({
          {"--motion-step", "3"},
          {"animation", "slide 200ms linear both"},
      });
      layer.rule({id("tail")}).set({
          {"--motion-step", "5"},
          {"animation", "read 80ms linear both"},
      });
      layer.rule({id("tail").cls("together")}).set("--motion-step", "3");
      return layer;
    }()));
    owner->set_attribute("data-motion-source", "group");
    auto sample = [&](float progress, float x, float y, float finish) {
      owner->set_motion_input(progress);
      box.update();
      const auto rect = detail::css_render_world_bounds(late);
      check(std::abs(rect.x - x) < .01f && std::abs(rect.y - y) < .01f);
      check(std::abs(motion::progress(*tail) - finish) < .001f);
      check_false(box.needs_animation_frame());
    };
    sample(.2f, 0, 0, 0);
    check(std::abs(motion::progress(*first) - 1) < .001f);
    check(std::abs(motion::progress(*longer) - .6f) < .001f);
    sample(.55f, 100, -30, 0);
    sample(.9f, 200, -60, .5f);
    sample(2, 200, -60, 1);
    sample(.55f, 100, -30, 0);
    box.set_viewport(360, 200);
    sample(.55f, 180, -50, 0);
    tail->add_class("together");
    sample(.5f, 72, -20, .5f);
    sample(-1, 0, 0, 0);
    sample(std::numeric_limits<float>::quiet_NaN(), 0, 0, 0);
    check_false(owner->motion_input().has_value());
    check(box.take_animation_events().empty());
    tail->remove_class("together");
    owner->remove_attribute("data-motion-source");
    owner->set_attribute("data-motion-run", "intro");
    box.update();
    box.update_time(220);
    box.update();
    check(std::abs(detail::css_render_world_bounds(late).x - 180) < .001f);
    check(box.take_animation_events().empty());
    box.update_time(179);
    box.update();
    check(box.take_animation_events().empty());
    box.update_time(1);
    box.update();
    auto events = box.take_animation_events();
    check(events.size() == 1 && events.front().token == "intro" && !events.front().cancelled);
  }

  it("hands the displayed percent position to a pixel exit on a paused clock") {
    using namespace gUIkits;
    Box box(nullptr);
    auto* panel = box.create("div", "panel");
    box.set_root(panel);
    box.set_viewport(360, 200);
    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.keyframe("in", {
          {"translateX", {{0.0f, "100%"}, {1.0f, 0}}}
      });
      layer.keyframe("out", {
          {"translateX", {{1.0f, -40}}}
      });
      layer.rule({id("panel")}).apply("w-full h-full").set("animation", "in 400ms linear both");
      layer.rule({id("panel").cls("exit")}).set("animation", "out 200ms linear both");
      return layer;
    }()));
    panel->set_attribute("data-motion-run", "show");
    panel->set_attribute("data-motion-state", "paused");
    panel->set_attribute("data-motion-seek", "300");
    box.update();
    auto x = [&] { return detail::css_render_world_bounds(panel).x; };
    check(std::abs(x() - 90) < .01f);
    panel->add_class("exit");
    panel->set_attribute("data-motion-run", "hide");
    panel->set_attribute("data-motion-seek", "0");
    box.update();
    check(std::abs(x() - 90) < .01f);
    panel->set_attribute("data-motion-seek", "100");
    box.update();
    check(std::abs(x() - 25) < .01f);
  }

}

spec("Scroll timelines") {
  it("samples native scroll offsets on the paint pass and remaps ranges without a clock tick") {
    using namespace gUIkits;
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* list = box.create("div", "list");
    auto* content = box.create("div", "content");
    auto* header = box.create("div", "header");
    auto* title = box.create("div", "title");
    root->append(list);
    list->append(content);
    root->append(header);
    header->append(title);
    box.set_root(root);
    box.set_viewport(300, 200);
    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).apply("relative w-full h-full");
      layer.rule({id("list")}).apply("absolute left-0 top-0 w-full h-full overflow-auto");
      layer.rule({id("content")}).apply("absolute left-0 top-0 w-[500px] h-[600px]");
      layer.keyframe("progress", {
          {"motion-progress", {{0.0f, 0.1}, {1.0f, 0.9}}}
      });
      layer.rule({id("title")}).set("animation", "progress 1s linear both");
      layer.rule({id("header").cls("window")}).set({
          {"--motion-start", "50px"},
          {"--motion-end", "75%"},
      });
      layer.rule({id("header").cls("reverse")}).set({
          {"--motion-start", "100%"},
          {"--motion-end", "0"},
      });
      layer.rule({id("header").cls("bad")}).set("--motion-end", "10s");
      layer.rule({id("header").cls("zero")}).set("--motion-end", "0px");
      return layer;
    }()));
    header->set_attribute("data-motion-source", "list");
    header->set_attribute("data-motion-axis", "y");
    auto at = [&](float value) {
      box.update();
      check(std::abs(motion::progress(*title) - value) < .001f);
      check_false(box.needs_animation_frame());
      check(box.take_animation_events().empty());
    };
    at(.1f);
    check(list->max_scroll_y() == 400 && list->max_scroll_x() == 200);
    int called = 0;
    list->on_scroll([&](float, float) { ++called; });
    list->set_scroll_offset(50, 200);
    at(.5f);
    check_equal(called, 1);
    header->add_class("window");
    at(.58f);
    list->scroll_by(0, 180);
    at(.9f);
    list->scroll_by(0, -355);
    at(.1f);
    header->remove_class("window");
    header->set_attribute("data-motion-axis", "x");
    at(.3f);
    header->add_class("reverse");
    at(.7f);
    box.set_viewport(400, 200);
    at(.5f);
    box.set_viewport(460, 200);
    at(.1f);
    check_equal(list->scroll_x(), 40.f);
    box.set_viewport(500, 200);
    at(0);
    box.set_viewport(300, 200);
    header->remove_class("reverse");
    header->add_class("bad");
    at(0);
    header->remove_class("bad");
    header->add_class("zero");
    at(0);
    header->remove_class("zero");
    header->set_attribute("data-motion-axis", "z");
    at(0);
    header->set_attribute("data-motion-axis", "y");
    list->set_scroll_offset(0, 300);
    at(.7f);
    motion::set_reduced_motion(box, true);
    at(0);
    list->scroll_by(0, -100);
    motion::set_reduced_motion(box, false);
    at(.5f);
    header->set_attribute("data-motion-source", "missing");
    at(0);
    header->set_attribute("data-motion-source", "list");
    at(.5f);
    header->remove_attribute("data-motion-axis");
    at(0);
  }
}

spec("Automatic layout motion") {
  it("transfers a shared rectangle through transformed and scrolled parents and reverses in flight") {
    using namespace gUIkits;
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* list = box.create("div", "list");
    auto* card = box.create("div", "card");
    auto* page = box.create("div", "page");
    auto* photo = box.create("div", "photo");
    root->append(list);
    root->append(page);
    list->append(card);
    page->append(photo);
    box.set_root(root);
    box.set_viewport(480, 640);
    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).apply("relative w-full h-full");
      layer.rule({id("list")}).apply("absolute left-[30px] top-[20px] w-[250px] h-[180px] overflow-y-auto");
      layer.rule({id("card")}).apply("absolute left-[15px] top-[130px] w-[80px] h-[96px]");
      layer.rule({id("page")}).apply("absolute left-[140px] top-[60px] w-[280px] h-[320px]").set("transform", "scale(0.8)");
      layer.rule({id("photo")}).apply("absolute top-[20px] left-[30px] w-[220px] h-[260px]").set("transform", "scale(1.1)");
      layer.rule({
          {id("card")},
          {id("photo")}
      }).set({
          {"--layout-duration", "0.4s"},
          {"--layout-easing", "linear"},
      });
      layer.rule({cls("gone")}).apply("hidden");
      return layer;
    }()));
    for (auto* item : {card, photo}) {
      item->set_attribute("data-motion-layout", "bounds");
      item->set_attribute("data-motion-key", "image");
    }
    page->add_class("gone");
    box.update();
    check_false(box.needs_animation_frame());
    list->set_scroll_offset(0, 32);
    box.update();
    check(list->scroll_y() > 0);
    auto rect = [](Element* item) { return detail::css_render_world_bounds(item); };
    auto close_enough = [](float a, float b) { return std::abs(a - b) < .05f; };
    auto same = [&](const auto& a, const auto& b) {
      return close_enough(a.x, b.x) && close_enough(a.y, b.y) &&
             close_enough(a.width, b.width) && close_enough(a.height, b.height);
    };
    const auto before = rect(card);
    auto show = [&](bool open) {
      list->toggle_class("gone", open);
      page->toggle_class("gone", !open);
      box.update();
    };
    show(true);
    check(same(before, rect(photo)));
    check(box.needs_animation_frame());
    auto event = Event::mouse_move(before.x + 5, before.y + 5);
    box.dispatch_event(event);
    check(box.hovered_element() == photo);
    page->set_attribute("inert");
    box.dispatch_event(event);
    check(box.hovered_element() != photo);
    page->remove_attribute("inert");
    box.update_time(200);
    box.update();
    const auto middle = rect(photo);
    check(middle.width > before.width);
    show(false);
    check(same(middle, rect(card)));
    box.update_time(400);
    box.update();
    check_false(box.needs_animation_frame());
    const auto start = rect(card);
    show(true);
    box.update_time(200);
    box.update();
    const auto half = rect(photo);
    box.update_time(200);
    box.update();
    const auto end = rect(photo);
    check(close_enough(half.x, (start.x + end.x) / 2));
    check(close_enough(half.height, (start.height + end.height) / 2));
    check_false(box.needs_animation_frame());
    show(false);
    motion::set_reduced_motion(box, true);
    box.update();
    check_false(box.needs_animation_frame());
    show(true);
    check(same(end, rect(photo)));
    check_false(box.needs_animation_frame());
  }

  it("skips ambiguous keys, missing frames and zero-duration layout motion") {
    using namespace gUIkits;
    Box box(nullptr);
    auto *root = box.create("div", "root");
    auto *a = box.create("div", "a");
    auto *b = box.create("div", "b");
    auto *extra = box.create("div", "extra");
    for (auto* item : {a, b, extra}) {
      root->append(item);
      item->set_attribute("data-motion-layout", "position");
      item->set_attribute("data-motion-key", "title");
    }
    box.set_root(root);
    box.set_viewport(320, 640);
    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).apply("relative w-full h-full");
      layer.rule({
          {id("a")},
          {id("extra")}
      }).apply("absolute w-[80px] h-[40px] left-0 top-0");
      layer.rule({id("b")}).apply("absolute w-[120px] h-[60px] left-[100px] top-0");
      layer.rule({cls("gone")}).apply("hidden");
      return layer;
    }()));
    b->add_class("gone");
    box.update();
    a->add_class("gone");
    extra->add_class("gone");
    b->remove_class("gone");
    box.update();
    check_false(box.needs_animation_frame());
    b->add_class("gone");
    box.update();
    a->remove_class("gone");
    box.update();
    check_false(box.needs_animation_frame());
    b->set_custom_property("--layout-duration", "0ms");
    a->add_class("gone");
    b->remove_class("gone");
    box.update();
    check_false(box.needs_animation_frame());
    a->remove_class("gone");
    b->add_class("gone");
    box.update();
    const auto visible = detail::css_render_world_bounds(a);
    check(visible.x == 100 && visible.width == 80);
    check(box.needs_animation_frame());
  }

  it("retargets from the visible rectangle and keeps the final layout stable") {
    using namespace gUIkits;
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* card = box.create("div", "card");
    root->append(card);
    box.set_root(root);
    box.set_viewport(400, 200);
    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).apply("relative w-full h-full");
      layer.rule({id("card")}).apply("absolute top-0 left-0 w-[80px] h-[60px]");
      layer.rule({id("card").cls("moved")}).apply("left-[160px] w-[160px]");
      return layer;
    }()));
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
    detail::MotionAccess::animations(h.box).set_play_state(id, AnimationPlayState::Paused, h.box.time());
    check_false(h.box.needs_animation_frame());
    h.box.update_time(100);
    h.box.dispatch_event(move);
    check(h.box.hovered_element() == h.physical);
    detail::MotionAccess::animations(h.box).set_play_state(id, AnimationPlayState::Running, h.box.time());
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
