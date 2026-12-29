#include "../../src/core/element_style_access.h"
#include <gUIkits/detail/motion_access.h>
#include <tinytest.hpp>
#undef group
#include "../test_support.h"
#include <gUIkits/core/box.h>
#include <gUIkits/detail/css_render_transform.h>
#include <gUIkits/core/element.h>
#include <gUIkits/layout_manager.h>
#include <gUIkits/style_engine.h>
#include <gUIkits/style_property.h>
#include <gUIkits/detail/style_motion.h>
#include <gUIkits/components/accordion_widget.h>
#include <gUIkits/components/button_widget.h>
#include <gUIkits/components/checkbox_widget.h>
#include <gUIkits/components/radio_widget.h>
#include <gUIkits/components/breadcrumb_widget.h>
#include <gUIkits/components/calendar_widget.h>
#include <gUIkits/components/datepicker_widget.h>
#include <gUIkits/components/draggable_widget.h>
#include <gUIkits/components/dropdown_widget.h>
#include <gUIkits/components/colorpicker_widget.h>
#include <gUIkits/components/gradient_editor_widget.h>
#include <gUIkits/components/group_button_widget.h>
#include <gUIkits/components/input_widget.h>
#include <gUIkits/components/label_widget.h>
#include <gUIkits/components/listview_widget.h>
#include <gUIkits/components/modal_widget.h>
#include <gUIkits/components/pagination_widget.h>
#include <gUIkits/components/panel_widget.h>
#include <gUIkits/components/popover_widget.h>
#include <gUIkits/components/progressbar_widget.h>
#include <gUIkits/components/searchbox_widget.h>
#include <gUIkits/components/select_widget.h>
#include <gUIkits/components/slider_widget.h>
#include <gUIkits/components/sidebar_widget.h>
#include <gUIkits/components/stepper_widget.h>
#include <gUIkits/components/splitter_widget.h>
#include <gUIkits/components/switch_widget.h>
#include <gUIkits/components/table_widget.h>
#include <graphics/cmeta_types.h>
#include <gUIkits/components/tabs_widget.h>
#include <gUIkits/components/textarea_widget.h>
#include <gUIkits/components/timepicker_widget.h>
#include <gUIkits/components/toggle_group_widget.h>
#include <gUIkits/components/toolbar_widget.h>
#include <gUIkits/components/toast_widget.h>
#include <gUIkits/components/tree_widget.h>

#include <memory>
#include <variant>

using namespace gUIkits;

namespace {

class CountingWidget final : public Widget {
public:
  void emit_render_commands(const Element&, RenderCommandList&) override {}
  void update(float, Element&) override { ++updates; }
  const char* type_name() const override { return "CountingWidget"; }

  int updates = 0;
};

class OwnedWidget final : public Widget {
public:
  explicit OwnedWidget(int* destructions) : destructions_(destructions) {}
  ~OwnedWidget() override {
    if (destructions_) {
      ++(*destructions_);
    }
  }

  void emit_render_commands(const Element&, RenderCommandList&) override {}
  const char* type_name() const override { return "OwnedWidget"; }

private:
  int* destructions_ = nullptr;
};

void require_color(const Color& color, float r, float g, float b,
                   float a = 1.0f, float tolerance = 0.001f) {
  check(approx_eq(color.r, r, tolerance));
  check(approx_eq(color.g, g, tolerance));
  check(approx_eq(color.b, b, tolerance));
  check(approx_eq(color.a, a, tolerance));
}

const DrawRectCommand* first_rect_at(const RenderCommandList& commands, float x, float y) {
  for (const auto& command : commands.commands()) {
    const auto* rect = std::get_if<DrawRectCommand>(&command);
    if (rect && approx_eq(rect->x, x, 0.001f) &&
        approx_eq(rect->y, y, 0.001f)) {
      return rect;
    }
  }
  return nullptr;
}

} // namespace

spec("Box keeps element id index synchronized") {
  it("updates lookup entries when an element id changes") {
    Box box(nullptr);
    auto* elem = box.create("div", "before");

    check(box.get_by_id("before") == elem);

    elem->set_element_id("after");

    check(box.get_by_id("before") == nullptr);
    check(box.get_by_id("after") == elem);
  }

  it("restores a previous duplicate id owner when the current owner changes") {
    Box box(nullptr);
    auto* first = box.create("div", "shared");
    auto* second = box.create("div", "shared");

    check(box.get_by_id("shared") == second);

    second->set_element_id("unique");

    check(box.get_by_id("shared") == first);
    check(box.get_by_id("unique") == second);
  }
}

spec("Box owns widgets created through create_with_widget") {
  it("destroys unique_ptr widgets exactly once") {
    int destructions = 0;
    {
      Box box(nullptr);
      auto widget = std::make_unique<OwnedWidget>(&destructions);
      auto* elem = box.create_with_widget("div", std::move(widget), "owned");
      check(elem->widget != nullptr);
      check(box.get_by_id("owned") == elem);
      check(destructions == 0);
    }
    check(destructions == 1);
  }
}

spec("StyleEngine applies selector specificity and source order") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* button = box.create("button", "submit");
    button->add_class("btn");
    button->add_class("primary");
    root->append(button);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({tag("*")}).set("color", "#111111");
      layer.rule({tag("button")}).set({
          {"color", "#222222"},
          {"width", "10px"},
      });
      layer.rule({cls("btn")}).set({
          {"color", "#333333"},
          {"width", "20px"},
      });
      layer.rule({cls("btn")}).set("color", "#444444");
      layer.rule({tag("button").cls("primary")}).set("color", "#555555");
      layer.rule({id("submit")}).set({
          {"color", "#666666"},
          {"width", "30px"},
      });
      return layer;
    }()));
    box.update();

    require_color(button->computed_style().text_color, 0x66 / 255.0f, 0x66 / 255.0f,
                  0x66 / 255.0f);
    check(approx_eq(button->computed_style().width, 30.0f, 0.0));
    check(approx_eq(button->layout_width(), 30.0f, 0.0));
  }
}

spec("StyleEngine applies important declarations through the CSS cascade") {
  it("orders important declarations by priority specificity and source order") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* button = box.create("button", "submit");
    button->add_class("btn");
    root->append(button);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("submit")}).set({
          {"color", "#111111"},
          {"width", "10px", true},
          {"height", "20px", true},
      });
      layer.rule({cls("btn")}).set({
          {"color", "#224466", true},
          {"width", "30px"},
          {"height", "40px", true},
      });
      layer.rule({cls("btn")}).set("height", "50px", true);
      return layer;
    }()));
    box.update();

    require_color(button->computed_style().text_color, 0x22 / 255.0f,
                  0x44 / 255.0f, 0x66 / 255.0f);
    check(approx_eq(button->computed_style().width, 10.0f, 0.0f));
    check(approx_eq(button->computed_style().height, 20.0f, 0.0f));
  }
}

spec("Box manages native style layers atomically") {
  it("loads replaces and removes a layer by handle") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    auto loaded = box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set("width", "40px");
      return layer;
    }()));
    check(loaded != 0);
    box.update();
    check(approx_eq(root->computed_style().width, 40.0f, 0.0f));

    const auto replaced = box.load_style_layer(
        ([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set("width", "70px");
      return layer;
    }()), loaded);
    check(replaced == loaded);
    box.update();
    check(approx_eq(root->computed_style().width, 70.0f, 0.0f));

    check_true(box.remove_styles(loaded));
    box.update();
    check(root->computed_style().width_size.kind == CssSizeKind::Auto);
    check_false(box.remove_styles(loaded));
  }

  it("preserves cascade position and rejects stale handles") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    box.set_root(root);
    const auto a = box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set("width", "10px");
      return layer;
    }()));
    const auto b = box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set("width", "20px");
      return layer;
    }()));
    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set("width", "30px");
      return layer;
    }()), a);
    box.update();
    check(root->computed_style().width == 20.0f);
    check(box.remove_styles(b));
    check_throws_as(box.load_style_layer(StyleLayerSpec{}, b), std::invalid_argument);
    box.update();
    check(root->computed_style().width == 30.0f);
  }

  it("keeps the previous layer when replacement fails to compile") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    auto loaded = box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set("width", "40px");
      return layer;
    }()));
    StyleLayerSpec broken;
    broken.rule({style::id("root")}).set("width", "90px");
    broken.rules.push_back(StyleRuleSpec{}); // empty target & declarations
    check_throws_as(box.load_style_layer(broken, loaded), std::invalid_argument);
    box.update();
    check(approx_eq(root->computed_style().width, 40.0f, 0.0f));
  }
}

spec("StyleEngine preserves typed CSS size semantics") {
  it("distinguishes auto zero percentage and expression values") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* zero = box.create("div", "zero");
    auto* percent = box.create("div", "percent");
    auto* expression = box.create("div", "expression");
    auto* variable_expression = box.create("div", "variable-expression");
    root->append(zero);
    root->append(percent);
    root->append(expression);
    root->append(variable_expression);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set("width", "auto");
      layer.rule({id("zero")}).set("width", "0");
      layer.rule({id("percent")}).set("width", "50%");
      layer.rule({id("expression")}).set("width", "calc(20px + 5px)");
      layer.rule({id("variable-expression")}).set({
          {"--gutter", "16px"},
          {"width", "calc(100% - var(--gutter))"},
      });
      return layer;
    }()));
    box.update();

    check(root->computed_style().width_size.kind == CssSizeKind::Auto);
    check(zero->computed_style().width_size.kind == CssSizeKind::Length);
    check(percent->computed_style().width_size.kind == CssSizeKind::Percentage);
    check(expression->computed_style().width_size.kind == CssSizeKind::Expression);
    check(variable_expression->computed_style().width_size.kind == CssSizeKind::Expression);
    check(approx_eq(expression->computed_style().width, 25.0f, 0.0f));
    check(approx_eq(variable_expression->layout_width(), 304.0f, 0.0f));
  }
}

spec("Box delegates CSS view lifecycle to ViewPipeline") {
  it("keeps style layout usable without a backend renderer") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"width", "120px"},
          {"height", "48px"},
      });
      return layer;
    }()));
    box.update();

    check(box.lifecycle_state() == ViewLifecycleState::LaidOut);
    check(approx_eq(root->layout_width(), 120.0f, 0.0f));
    check(approx_eq(root->layout_height(), 48.0f, 0.0f));
  }
}

spec("Box skips time updates for widgets inside hidden subtrees") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* visible = box.create_widget<CountingWidget>("div", "visible");
    auto* hidden_panel = box.create("div", "hidden-panel");
    hidden_panel->add_class("hidden");
    auto* hidden = box.create_widget<CountingWidget>("div", "hidden");
    hidden_panel->append(hidden);
    root->append(visible);
    root->append(hidden_panel);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"display", "flex"},
          {"width", "320px"},
          {"height", "200px"},
      });
      layer.rule({
          {id("visible")},
          {id("hidden")},
          {id("hidden-panel")}
      }).set({
          {"width", "20px"},
          {"height", "20px"},
      });
      layer.rule({cls("hidden")}).set("display", "none");
      return layer;
    }()));
    box.update();
    box.update_time(16.0f);

    check(static_cast<CountingWidget*>(visible->widget)->updates == 1);
    check(static_cast<CountingWidget*>(hidden->widget)->updates == 0);
  }
}

spec("StyleEngine recomputes pseudo-class styles from baseline") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* button = box.create("button", "submit");
    button->add_class("btn");
    root->append(button);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({cls("btn")}).set({
          {"background-color", "#111111"},
          {"width", "40px"},
      });
      layer.rule({cls("btn").state("hover")}).set({
          {"background-color", "#222222"},
          {"width", "80px"},
      });
      return layer;
    }()));
    box.update();

    require_color(button->computed_style().background_color, 0x11 / 255.0f,
                  0x11 / 255.0f, 0x11 / 255.0f);
    check(approx_eq(button->computed_style().width, 40.0f, 0.0));
    check_false(button->is_dirty(gUIkits::layout::DirtyFlags::Content));

    button->set_hover(true);
    check(button->is_dirty(gUIkits::layout::DirtyFlags::Content));
    box.update();

    require_color(button->computed_style().background_color, 0x22 / 255.0f,
                  0x22 / 255.0f, 0x22 / 255.0f);
    check(approx_eq(button->computed_style().width, 80.0f, 0.0));
    check(approx_eq(button->layout_width(), 80.0f, 0.0));
    check_false(button->is_dirty(gUIkits::layout::DirtyFlags::Content));

    button->set_hover(false);
    check(button->is_dirty(gUIkits::layout::DirtyFlags::Content));
    box.update();

    require_color(button->computed_style().background_color, 0x11 / 255.0f,
                  0x11 / 255.0f, 0x11 / 255.0f);
    check(approx_eq(button->computed_style().width, 40.0f, 0.0));
    check(approx_eq(button->layout_width(), 40.0f, 0.0));
    check_false(button->is_dirty(gUIkits::layout::DirtyFlags::Content));
  }
}

spec("StyleEngine keeps selector-independent pseudo changes out of layout") {
  it("marks only widget paint when no selector depends on the state") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* button = box.create_widget<ButtonWidget>("button", "submit");
    button->add_class("btn");
    root->append(button);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({cls("btn")}).set({
          {"width", "40px"},
          {"height", "20px"},
      });
      return layer;
    }()));
    box.update();
    button->clear_dirty();

    button->set_hover(true);

    check_false(button->is_dirty(gUIkits::layout::DirtyFlags::Content));
    check_false(button->is_dirty(gUIkits::layout::DirtyFlags::Layout));
    check(button->is_dirty(gUIkits::layout::DirtyFlags::Visual));
  }

  it("skips paint for static widgets when no selector depends on the state") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* label = box.create_widget<LabelWidget>("label", "caption", "Caption");
    label->add_class("caption");
    root->append(label);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({cls("caption")}).set({
          {"width", "100px"},
          {"height", "20px"},
      });
      return layer;
    }()));
    box.update();
    label->clear_dirty();

    label->set_hover(true);

    check_false(label->is_dirty(gUIkits::layout::DirtyFlags::Content));
    check_false(label->is_dirty(gUIkits::layout::DirtyFlags::Layout));
    check_false(label->is_dirty(gUIkits::layout::DirtyFlags::Visual));
  }
}

spec("EventDispatcher ignores pointer-events none overlays from CSS") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* button = box.create("button", "button");
    auto* overlay = box.create("div", "overlay");
    root->append(button);
    root->append(overlay);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    bool clicked = false;
    button->on_click([&]() { clicked = true; });

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("button")}).set({
          {"width", "100px"},
          {"height", "40px"},
      });
      layer.rule({id("overlay")}).set({
          {"pointer-events", "none"},
          {"position", "absolute"},
          {"left", "0"},
          {"top", "0"},
          {"width", "100px"},
          {"height", "40px"},
      });
      return layer;
    }()));
    box.update();

    Event down = Event::mouse_down(10.0f, 10.0f);
    box.dispatch_event(down);
    Event up = Event::mouse_up(10.0f, 10.0f);
    box.dispatch_event(up);

    check(clicked);
  }
}

spec("EventDispatcher hit tests CSS z-index in paint order") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* front = box.create("button", "front");
    auto* back = box.create("button", "back");
    root->append(front);
    root->append(back);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    bool front_clicked = false;
    bool back_clicked = false;
    front->on_click([&]() { front_clicked = true; });
    back->on_click([&]() { back_clicked = true; });

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"position", "relative"},
          {"width", "160px"},
          {"height", "120px"},
      });
      layer.rule({
          {id("front")},
          {id("back")}
      }).set({
          {"position", "absolute"},
          {"left", "0"},
          {"top", "0"},
          {"width", "100px"},
          {"height", "40px"},
      });
      layer.rule({id("front")}).set("z-index", "10");
      layer.rule({id("back")}).set("z-index", "1");
      return layer;
    }()));
    box.update();

    Event down = Event::mouse_down(10.0f, 10.0f);
    box.dispatch_event(down);
    Event up = Event::mouse_up(10.0f, 10.0f);
    box.dispatch_event(up);

    check(front_clicked);
    check_false(back_clicked);
  }
}

spec("EventDispatcher respects CSS clip-path inset during hit testing") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* back = box.create("button", "back");
    auto* front = box.create("button", "front");
    root->append(back);
    root->append(front);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    int front_clicks = 0;
    int back_clicks = 0;
    front->on_click([&]() { ++front_clicks; });
    back->on_click([&]() { ++back_clicks; });

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"position", "relative"},
          {"width", "160px"},
          {"height", "120px"},
      });
      layer.rule({
          {id("front")},
          {id("back")}
      }).set({
          {"position", "absolute"},
          {"left", "0"},
          {"top", "0"},
          {"width", "100px"},
          {"height", "40px"},
      });
      layer.rule({id("front")}).set({
          {"z-index", "10"},
          {"clip-path", "inset(0 50% 0 0)"},
      });
      layer.rule({id("back")}).set("z-index", "1");
      return layer;
    }()));
    box.update();

    Event front_down = Event::mouse_down(25.0f, 10.0f);
    box.dispatch_event(front_down);
    Event front_up = Event::mouse_up(25.0f, 10.0f);
    box.dispatch_event(front_up);

    check(front_clicks == 1);
    check(back_clicks == 0);

    Event back_down = Event::mouse_down(75.0f, 10.0f);
    box.dispatch_event(back_down);
    Event back_up = Event::mouse_up(75.0f, 10.0f);
    box.dispatch_event(back_up);

    check(front_clicks == 1);
    check(back_clicks == 1);
  }
}

spec("EventDispatcher hit tests CSS transformed elements at rendered positions") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* button = box.create("button", "button");
    root->append(button);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    bool clicked = false;
    button->on_click([&]() { clicked = true; });

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"width", "160px"},
          {"height", "120px"},
      });
      layer.rule({id("button")}).set({
          {"width", "20px"},
          {"height", "20px"},
          {"transform", "translateX(40px)"},
      });
      return layer;
    }()));
    box.update();

    Event down = Event::mouse_down(50.0f, 10.0f);
    box.dispatch_event(down);
    Event up = Event::mouse_up(50.0f, 10.0f);
    box.dispatch_event(up);

    check(clicked);
  }
}

spec("EventDispatcher maps scaled and rotated CSS transform hits to local boxes") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* scaled = box.create("button", "scaled");
    auto* rotated = box.create("button", "rotated");
    root->append(scaled);
    root->append(rotated);
    box.set_root(root);
    box.set_viewport(240.0f, 160.0f);

    int scaled_clicks = 0;
    int rotated_clicks = 0;
    scaled->on_click([&]() { ++scaled_clicks; });
    rotated->on_click([&]() { ++rotated_clicks; });

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"position", "relative"},
          {"width", "160px"},
          {"height", "120px"},
      });
      layer.rule({id("scaled")}).set({
          {"position", "absolute"},
          {"left", "0"},
          {"top", "0"},
          {"width", "20px"},
          {"height", "20px"},
          {"transform-origin", "left top"},
          {"transform", "scale(2)"},
      });
      layer.rule({id("rotated")}).set({
          {"position", "absolute"},
          {"left", "0"},
          {"top", "0"},
          {"width", "40px"},
          {"height", "20px"},
          {"transform-origin", "left top"},
          {"transform", "translateX(80px) rotate(90deg)"},
      });
      return layer;
    }()));
    box.update();

    Event scaled_down = Event::mouse_down(35.0f, 10.0f);
    box.dispatch_event(scaled_down);
    Event scaled_up = Event::mouse_up(35.0f, 10.0f);
    box.dispatch_event(scaled_up);
    check(scaled_clicks == 1);
    check(rotated_clicks == 0);

    Event rotated_down = Event::mouse_down(70.0f, 30.0f);
    box.dispatch_event(rotated_down);
    Event rotated_up = Event::mouse_up(70.0f, 30.0f);
    box.dispatch_event(rotated_up);
    check(scaled_clicks == 1);
    check(rotated_clicks == 1);
  }
}

spec("SliderWidget maps pointer values through CSS transforms") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* slider_elem =
        box.create_widget<SliderWidget>("div", "slider", 0.0f, 100.0f,
                                        0.0f, 0.0f);
    auto* slider = static_cast<SliderWidget*>(slider_elem->widget);
    root->append(slider_elem);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"width", "200px"},
          {"height", "80px"},
      });
      layer.rule({id("slider")}).set({
          {"width", "120px"},
          {"height", "20px"},
          {"transform", "translateX(40px)"},
      });
      return layer;
    }()));
    box.update();

    Event down = Event::mouse_down(100.0f, 10.0f);
    box.dispatch_event(down);
    Event up = Event::mouse_up(100.0f, 10.0f);
    box.dispatch_event(up);

    check(approx_eq(slider->value(), 50.0f, 0.001f));
  }
}

spec("SliderWidget exposes stable semantic parts to CSS") {
  it("matches widget-owned child elements through normal selectors") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* slider_elem = box.create_widget<SliderWidget>(
        "slider", "slider", 0.0f, 100.0f, 50.0f, 1.0f);
    auto* slider = static_cast<SliderWidget*>(slider_elem->widget);
    root->append(slider_elem);
    box.set_root(root);
    box.set_viewport(320.0f, 120.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"width", "240px"},
          {"height", "80px"},
      });
      layer.rule({id("slider")}).set({
          {"width", "120px"},
          {"height", "28px"},
          {"accent-color", "#ff3300"},
      });
      layer.rule({id("slider"), child_tag("track")}).set({
          {"height", "6px"},
          {"background-color", "#112233"},
      });
      layer.rule({id("slider"), child_tag("thumb")}).set({
          {"width", "18px"},
          {"height", "16px"},
          {"border-color", "#778899"},
          {"pointer-events", "auto"},
      });
      return layer;
    }()));
    box.update();

    check(slider_elem->child_count() == 4);
    check(box.query_selector("#slider > track") == slider->track_element());
    check(box.query_selector("[role=slider] > fill") == slider->fill_element());
    check(box.query_selector("#missing, #slider > fill") ==
          slider->fill_element());
    check(box.query_selector_all("#slider > *").size() == 4);
    check(box.query_selector_all("#slider > track, #slider > thumb").size() ==
          2);
    check(slider->track_element()->is_widget_owned());
    check(slider->track_element()->parent_elem() == slider_elem);
    check(*slider->track_element()->attribute("part") == "track");
    require_color(slider->fill_element()->computed_style().accent_color.value(), 1, .2f, 0);
    require_color(slider->track_element()->computed_style().background_color,
                  0x11 / 255.0f, 0x22 / 255.0f, 0x33 / 255.0f);
    require_color(slider->fill_element()->computed_style().background_color,
                  1.0f, 0x33 / 255.0f, 0.0f);
    require_color(slider->thumb_element()->computed_style().border_color,
                  0x77 / 255.0f, 0x88 / 255.0f, 0x99 / 255.0f);
    check(approx_eq(slider->track_element()->height(), 6.0f, 0.001f));
    check(approx_eq(slider->fill_element()->width(), 60.0f, 0.001f));
    check(approx_eq(slider->thumb_element()->width(), 18.0f, 0.001f));
    check(approx_eq(slider->thumb_element()->height(), 16.0f, 0.001f));

    auto* other = box.create("div", "other");
    check(other->append(slider->track_element()) == nullptr);
    check(slider->track_element()->parent_elem() == slider_elem);
    check_false(slider_elem->remove(slider->track_element()));
    check(slider->track_element()->parent_elem() == slider_elem);
    slider_elem->remove_child(slider->fill_element());
    slider_elem->clear_children();
    check(slider_elem->child_count() == 4);
    auto* injected = box.create("span", "injected");
    check(slider->track_element()->append(injected) == nullptr);
    check(injected->parent_elem() == nullptr);

    Event hover_thumb = Event::mouse_move(60.0f, 14.0f);
    box.dispatch_event(hover_thumb);
    check(box.hovered_element() == slider_elem);

    slider_elem->clear_dirty(gUIkits::layout::DirtyFlags::Visual);
    check_false(slider_elem->is_dirty(gUIkits::layout::DirtyFlags::Visual));
    slider->set_value(75.0f);
    check(slider_elem->is_dirty(gUIkits::layout::DirtyFlags::Visual));
    box.update();
    check(approx_eq(slider->fill_element()->width(), 90.0f, 0.001f));

    slider_elem->clear_dirty(gUIkits::layout::DirtyFlags::Visual);
    slider->set_max(150.0f);
    check(slider_elem->is_dirty(gUIkits::layout::DirtyFlags::Visual));
    box.update();
    check(approx_eq(slider->fill_element()->width(), 60.0f, 0.001f));

    slider_elem->clear_dirty(gUIkits::layout::DirtyFlags::Visual);
    slider->set_disabled(true);
    check(slider_elem->is_dirty(gUIkits::layout::DirtyFlags::Visual));
    check(slider_elem->has_attribute("disabled"));
  }
}

spec("ProgressBarWidget exposes semantic track and fill parts") {
  it("styles normal child elements and updates their geometry from state") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* progress_elem = box.create_widget<ProgressBarWidget>(
        "progress", "progress", 25.0f, false);
    auto* progress = static_cast<ProgressBarWidget*>(progress_elem->widget);
    root->append(progress_elem);
    box.set_root(root);
    box.set_viewport(320.0f, 100.0f);
    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"width", "240px"},
          {"height", "80px"},
      });
      layer.rule({id("progress")}).set({
          {"width", "200px"},
          {"height", "24px"},
          {"accent-color", "#22c55e"},
      });
      layer.rule({id("progress"), child_tag("track")}).set({
          {"height", "10px"},
          {"background-color", "#1f2937"},
      });
      layer.rule({id("progress"), child_tag("fill")}).set("height", "6px");
      return layer;
    }()));
    box.update();

    check(progress_elem->child_count() == 2);
    check(box.query_selector("#progress > track") == progress->track_element());
    check(box.query_selector("#progress > fill") == progress->fill_element());
    require_color(progress->track_element()->computed_style().background_color,
                  0x1f / 255.0f, 0x29 / 255.0f, 0x37 / 255.0f);
    require_color(progress->fill_element()->computed_style().background_color,
                  0x22 / 255.0f, 0xc5 / 255.0f, 0x5e / 255.0f);
    check(approx_eq(progress->track_element()->height(), 10.0f, 0.001f));
    check(approx_eq(progress->fill_element()->height(), 6.0f, 0.001f));
    check(approx_eq(progress->fill_element()->width(), 50.0f, 0.001f));

    progress_elem->clear_dirty(gUIkits::layout::DirtyFlags::Visual);
    check_false(progress_elem->is_dirty(gUIkits::layout::DirtyFlags::Visual));
    progress->set_value(60.0f);
    check(progress_elem->is_dirty(gUIkits::layout::DirtyFlags::Visual));
    box.update();
    check(approx_eq(progress->fill_element()->width(), 120.0f, 0.001f));
  }
}

spec("Core controls expose stable semantic parts to CSS") {
  it("styles button checkbox switch input and textarea through child selectors") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* button_elem =
        box.create_widget<ButtonWidget>("button", "parts-button", "Save");
    auto* checkbox_elem = box.create_widget<CheckboxWidget>(
        "checkbox", "parts-checkbox", "Terms", true);
    auto* switch_elem = box.create_widget<SwitchWidget>(
        "switch", "parts-switch", "Power", true);
    auto* input_elem =
        box.create_widget<InputWidget>("input", "parts-input", "Search");
    auto* textarea_elem = box.create_widget<TextAreaWidget>(
        "textarea", "parts-textarea", "Notes", "Write here");
    root->append(button_elem);
    root->append(checkbox_elem);
    root->append(switch_elem);
    root->append(input_elem);
    root->append(textarea_elem);
    box.set_root(root);
    box.set_viewport(480.0f, 360.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"display", "flex"},
          {"flex-direction", "column"},
          {"width", "360px"},
      });
      layer.rule({id("parts-button")}).set({
          {"width", "140px"},
          {"height", "36px"},
      });
      layer.rule({id("parts-button"), child_tag("label")}).set("color", "#123456");
      layer.rule({id("parts-checkbox")}).set({
          {"width", "140px"},
          {"height", "24px"},
      });
      layer.rule({id("parts-checkbox"), child_tag("box")}).set({
          {"width", "18px"},
          {"height", "16px"},
          {"background-color", "#112233"},
      });
      layer.rule({id("parts-checkbox"), child_tag("indicator")}).set("color", "#fefefe");
      layer.rule({id("parts-switch")}).set({
          {"width", "140px"},
          {"height", "28px"},
      });
      layer.rule({id("parts-switch"), child_tag("track")}).set({
          {"width", "46px"},
          {"height", "24px"},
          {"background-color", "#223344"},
      });
      layer.rule({id("parts-switch"), child_tag("thumb")}).set({
          {"width", "18px"},
          {"height", "18px"},
          {"background-color", "#ddeeff"},
      });
      layer.rule({id("parts-input")}).set({
          {"width", "180px"},
          {"height", "36px"},
      });
      layer.rule({id("parts-input"), child_tag("text")}).set("color", "#345678");
      layer.rule({id("parts-input"), child_tag("caret")}).set("background-color", "#abcdef");
      layer.rule({id("parts-textarea")}).set({
          {"width", "180px"},
          {"height", "72px"},
      });
      layer.rule({id("parts-textarea"), child_tag("text")}).set("color", "#456789");
      layer.rule({id("parts-textarea"), child_tag("selection-layer")}).set("background-color", "#334455");
      return layer;
    }()));
    box.update();

    auto* button = static_cast<ButtonWidget*>(button_elem->widget);
    auto* checkbox = static_cast<CheckboxWidget*>(checkbox_elem->widget);
    auto* toggle = static_cast<SwitchWidget*>(switch_elem->widget);
    auto* input = static_cast<InputWidget*>(input_elem->widget);
    auto* textarea = static_cast<TextAreaWidget*>(textarea_elem->widget);

    check(button_elem->child_count() == 4);
    check(box.query_selector("#parts-button > icon") == button->icon_element());
    check(checkbox_elem->child_count() == 3);
    check(switch_elem->child_count() == 3);
    check(input_elem->child_count() == 5);
    check(textarea_elem->child_count() == 5);
    check(box.query_selector("#parts-button > label") == button->label_element());
    check(box.query_selector("#parts-checkbox > box") == checkbox->box_element());
    check(box.query_selector("#parts-switch > thumb") == toggle->thumb_element());
    check(box.query_selector("#parts-input > caret") == input->caret_element());
    check(box.query_selector("#parts-textarea > selection-layer") ==
          textarea->selection_layer_element());
    check(button->label_element()->is_widget_owned());
    check(input->viewport_element()->is_widget_owned());
    require_color(button->label_element()->computed_style().text_color,
                  0x12 / 255.0f, 0x34 / 255.0f, 0x56 / 255.0f);
    require_color(checkbox->box_element()->computed_style().background_color,
                  0x11 / 255.0f, 0x22 / 255.0f, 0x33 / 255.0f);
    require_color(toggle->thumb_element()->computed_style().background_color,
                  0xdd / 255.0f, 0xee / 255.0f, 1.0f);
    require_color(input->caret_element()->computed_style().background_color,
                  0xab / 255.0f, 0xcd / 255.0f, 0xef / 255.0f);
    require_color(textarea->selection_layer_element()->computed_style().background_color,
                  0x33 / 255.0f, 0x44 / 255.0f, 0x55 / 255.0f);
    check(approx_eq(checkbox->box_element()->width(), 18.0f, 0.001f));
    check(approx_eq(toggle->track_element()->width(), 46.0f, 0.001f));
    check(approx_eq(toggle->thumb_element()->width(), 18.0f, 0.001f));
    check(checkbox->label_element()->width() > 0.0f);
    check(toggle->label_element()->width() > 0.0f);
    check(approx_eq(input->viewport_element()->width(), 180.0f, 0.001f));
    check(approx_eq(textarea->text_element()->height(), 72.0f, 0.001f));
  }
}

spec("Composite controls resolve geometry from native parts") {
  it("uses the same part size for intrinsic measurement and layout, including zero") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* check_host = box.create_widget<CheckboxWidget>("checkbox", "check", "", false);
    auto* switch_host = box.create_widget<SwitchWidget>("switch", "toggle", "", false);
    root->append(check_host);
    root->append(switch_host);
    box.set_root(root);
    box.set_viewport(320, 160);
    const auto layer = box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("check"), child_part("box")}).set({
          {"width", "30px"},
          {"height", "26px"},
      });
      layer.rule({id("toggle"), child_part("track")}).set({
          {"width", "62px"},
          {"height", "30px"},
      });
      return layer;
    }()));
    box.update();
    auto* checkbox = check_host->widget_as<CheckboxWidget>();
    auto* toggle = switch_host->widget_as<SwitchWidget>();
    float width = 0, height = 0;
    check(checkbox->measure_intrinsic_size(*check_host, 320, 160, width, height));
    check(width == 30 && height == 26);
    check(checkbox->box_element()->width() == width);
    check(toggle->measure_intrinsic_size(*switch_host, 320, 160, width, height));
    check(width == 62 && height == 30);
    check(toggle->track_element()->width() == width);
    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("check"), child_part("box")}).set("width", "0px");
      return layer;
    }()), layer);
    box.update();
    check(checkbox->measure_intrinsic_size(*check_host, 320, 160, width, height));
    check(width == 0);
    check(checkbox->box_element()->width() == 0);
  }
}

spec("Radio parts follow the checked state and animated dot") {
  it("measures the circle, keeps stable parts and honors a checked part rule") {
    Box box(nullptr);
    auto* root = box.create("div");
    auto* host = box.create_widget<RadioWidget>("button", "choice", "", "a", "group", false);
    auto* radio = host->widget_as<RadioWidget>();
    root->append(host);
    box.set_root(root);
    box.set_viewport(320, 160);
    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("choice")}).set("accent-color", "#ff3300");
      layer.rule({id("choice"), child_part("circle")}).set({
          {"width", "26px"},
          {"height", "26px"},
          {"border-color", "#0000ff"},
      });
      layer.rule({id("choice").state("checked"), child_part("circle")}).set("background-color", "#00ff00");
      layer.rule({id("choice"), child_part("dot")}).set({
          {"width", "10px"},
          {"height", "10px"},
          {"background-color", "#ff0000"},
      });
      return layer;
    }()));
    box.update();
    auto* circle = box.query_selector("#choice > circle");
    auto* dot = box.query_selector("#choice > dot");
    auto* label = box.query_selector("#choice > label");
    check(circle && dot && label && host->child_count() == 3);
    float width = 0, height = 0;
    check(radio->measure_intrinsic_size(*host, 320, 160, width, height));
    check(width == 26 && height == 26 && circle->width() == 26);
    require_color(circle->computed_style().background_color, 1, 1, 1);
    require_color(circle->computed_style().border_color, 0, 0, 1);
    check(!dot->is_visible() && !label->is_visible());

    radio->set_checked(true);
    radio->set_label("Choice");
    box.update();
    box.update_time(100);
    box.update();
    require_color(circle->computed_style().background_color, 0, 1, 0);
    require_color(dot->computed_style().background_color, 1, 0, 0);
    check(dot->is_visible() && dot->width() == 5 && dot->height() == 5);
    check(label->is_visible() && label->width() > 0);
    box.update_time(100);
    box.update();
    check(dot == box.query_selector("#choice > dot") && dot->width() == 10);
    check(!radio->needs_frame_update(*host));
    radio->set_checked(false);
    box.update();
    box.update_time(200);
    box.update();
    check(!dot->is_visible());
    require_color(circle->computed_style().background_color, 1, 1, 1);
  }
}

spec("Composite controls bridge host CSS into semantic parts") {
  it("keeps standard control styling useful while preserving direct part CSS") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* checkbox_elem = box.create_widget<CheckboxWidget>(
        "checkbox", "host-checkbox", "Status", true);
    auto* switch_elem = box.create_widget<SwitchWidget>(
        "switch", "host-switch", "Power", true);
    root->append(checkbox_elem);
    root->append(switch_elem);
    box.set_root(root);
    box.set_viewport(320.0f, 120.0f);
    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"display", "flex"},
          {"width", "300px"},
          {"height", "100px"},
      });
      layer.rule({id("host-checkbox")}).set({
          {"height", "20px"},
          {"background-color", "#2563eb"},
          {"border-color", "#1d4ed8"},
          {"border-width", "1px"},
          {"border-radius", "5px"},
      });
      layer.rule({id("host-switch")}).set({
          {"height", "24px"},
          {"background-color", "#22c55e"},
          {"border-color", "#15803d"},
          {"border-width", "1px"},
      });
      layer.rule({id("host-switch"), child_part("track")}).set({
          {"width", "44px"},
          {"height", "24px"},
      });
      layer.rule({id("host-switch"), child_tag("thumb")}).set("background-color", "#f8fafc");
      return layer;
    }()));
    box.update();

    auto* checkbox = static_cast<CheckboxWidget*>(checkbox_elem->widget);
    auto* toggle = static_cast<SwitchWidget*>(switch_elem->widget);
    check(checkbox_elem->computed_style().get_variable(
              Symbol("--host-control-background")).empty());
    check(checkbox_elem->computed_style().get_variable(
              Symbol("--host-control-border-color")).empty());
    check(switch_elem->computed_style().get_variable(
              Symbol("--host-control-background")).empty());
    check(approx_eq(checkbox->box_element()->computed_style().background_color.r,
                    0x25 / 255.0f, 0.001f));
    check(approx_eq(checkbox->box_element()->computed_style().border_color.r,
                    0x1d / 255.0f, 0.001f));
    check(approx_eq(toggle->track_element()->computed_style().background_color.r,
                    0x22 / 255.0f, 0.001f));
    check(approx_eq(toggle->track_element()->computed_style().border_color.r,
                    0x15 / 255.0f, 0.001f));
    require_color(checkbox->box_element()->computed_style().background_color,
                  0x25 / 255.0f, 0x63 / 255.0f, 0xeb / 255.0f);
    require_color(checkbox->box_element()->computed_style().border_color,
                  0x1d / 255.0f, 0x4e / 255.0f, 0xd8 / 255.0f);
    check(approx_eq(checkbox->box_element()->computed_style().border_width[0],
                    1.0f, 0.001f));
    require_color(toggle->track_element()->computed_style().background_color,
                  0x22 / 255.0f, 0xc5 / 255.0f, 0x5e / 255.0f);
    require_color(toggle->track_element()->computed_style().border_color,
                  0x15 / 255.0f, 0x80 / 255.0f, 0x3d / 255.0f);
    require_color(toggle->thumb_element()->computed_style().background_color,
                  0xf8 / 255.0f, 0xfa / 255.0f, 0xfc / 255.0f);
    check(checkbox->label_element()->width() > 0.0f);
    check(toggle->label_element()->width() > 0.0f);
  }
}

spec("Editable text widgets map pointer positions through CSS transforms") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* input_elem = box.create_widget<InputWidget>("input", "input");
    auto* textarea_elem =
        box.create_widget<TextAreaWidget>("textarea", "textarea");
    auto* input = static_cast<InputWidget*>(input_elem->widget);
    auto* textarea = static_cast<TextAreaWidget*>(textarea_elem->widget);
    input->set_text("abcd");
    textarea->set_text("abcd");
    root->append(input_elem);
    root->append(textarea_elem);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"width", "240px"},
          {"height", "120px"},
      });
      layer.rule({
          {id("input")},
          {id("textarea")}
      }).set({
          {"width", "160px"},
          {"height", "40px"},
          {"font-size", "10px"},
          {"padding", "8px"},
          {"transform", "translateX(40px)"},
      });
      return layer;
    }()));
    box.update();

    float x = 0.0f;
    float y = 0.0f;
    float w = 0.0f;
    float h = 0.0f;

    input->handle_event(Event::focus_in(), *input_elem);
    input->set_cursor_pos(1);
    input->get_caret_rect(*input_elem, x, y, w, h);
    input->set_cursor_pos(4);
    input->handle_event(Event::mouse_down(x + 40.1f, y + h * 0.5f),
                        *input_elem);
    input->handle_event(Event::mouse_up(x + 40.1f, y + h * 0.5f),
                        *input_elem);
    check(input->cursor_pos() == 1);

    textarea->set_cursor_position(1);
    textarea->get_caret_rect(*textarea_elem, x, y, w, h);
    textarea->set_cursor_position(4);
    textarea->handle_event(Event::mouse_down(x + 40.1f, y + h * 0.5f),
                           *textarea_elem);
    textarea->handle_event(Event::mouse_up(x + 40.1f, y + h * 0.5f),
                           *textarea_elem);
    check(textarea->cursor_position() == 1);
  }
}

spec("Segmented choice widgets map pointer positions through CSS transforms") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* tabs_elem = box.create_widget<TabsWidget>("div", "tabs");
    auto* tabs = static_cast<TabsWidget*>(tabs_elem->widget);
    tabs->add_tab("A", "a");
    tabs->add_tab("B", "b");
    tabs->add_tab("C", "c");
    std::vector<ToggleGroupWidget::Option> options{{"a", "A"},
                                                   {"b", "B"},
                                                   {"c", "C"}};
    auto* toggle_elem =
        box.create_widget<ToggleGroupWidget>("div", "toggle", options);
    auto* toggle = static_cast<ToggleGroupWidget*>(toggle_elem->widget);
    root->append(tabs_elem);
    root->append(toggle_elem);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"width", "180px"},
          {"height", "100px"},
      });
      layer.rule({
          {id("tabs")},
          {id("toggle")}
      }).set({
          {"width", "90px"},
          {"height", "30px"},
          {"font-size", "10px"},
          {"transform", "translateX(40px)"},
      });
      return layer;
    }()));
    box.update();

    tabs->handle_event(Event::mouse_down(85.0f, 15.0f), *tabs_elem);
    check(tabs->active_index() == 1);

    toggle->handle_event(Event::mouse_down(85.0f, 45.0f), *toggle_elem);
    check(toggle->selected_index() == 1);
  }
}

spec("TabsWidget projects page selection through CSS state") {
  it("switches visible content on pointer input and keeps it after recompute") {
    Box box(nullptr);
    auto* root = box.create("div", "tabs-root");
    auto* tabs_elem = box.create_widget<TabsWidget>("tabs", "stateful-tabs");
    auto* tabs = static_cast<TabsWidget*>(tabs_elem->widget);
    auto* content = box.create("div", "tabs-content");
    auto* first = box.create("section", "first-page");
    auto* second = box.create("section", "second-page");
    first->add_class("tab-page");
    second->add_class("tab-page");

    tabs->add_tab("A", "first", first);
    tabs->add_tab("B", "second", second);
    content->append(first);
    content->append(second);
    root->append(tabs_elem);
    root->append(content);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("tabs-root")}).set({
          {"width", "300px"},
          {"height", "180px"},
      });
      layer.rule({id("stateful-tabs")}).set({
          {"width", "300px"},
          {"height", "48px"},
      });
      layer.rule({cls("tab-page")}).set({
          {"display", "flex"},
          {"width", "300px"},
          {"height", "100px"},
      });
      layer.rule({cls("tab-page").attr("data-state", "inactive")}).set("display", "none");
      return layer;
    }()));
    box.update();

    check(*first->attribute("data-state") == "active");
    check(*first->attribute("aria-hidden") == "false");
    check_true(first->is_visible());
    check(*second->attribute("data-state") == "inactive");
    check(*second->attribute("aria-hidden") == "true");
    check_false(second->is_visible());

    check_true(tabs->handle_event(Event::mouse_down(50.0f, 24.0f),
                                  *tabs_elem));
    check(tabs->active_index() == 1);
    check_false(first->is_visible());

    box.update();
    box.update();

    check(*first->attribute("data-state") == "inactive");
    check(first->computed_style().display == Display::None);
    check_false(first->is_visible());
    check(*second->attribute("data-state") == "active");
    check(second->computed_style().display == Display::Flex);
    check_true(second->is_visible());
  }

  it("releases projected state when pages are no longer associated") {
    Box box(nullptr);
    auto* tabs_elem = box.create_widget<TabsWidget>("tabs", "tabs");
    auto* tabs = static_cast<TabsWidget*>(tabs_elem->widget);
    auto* first = box.create("section", "first");
    auto* second = box.create("section", "second");

    tabs->add_tab("A", "first", first);
    tabs->add_tab("B", "second", second);
    check_false(second->is_visible());

    tabs->remove_tab("first");
    check_null(first->attribute("data-state"));
    check_null(first->attribute("aria-hidden"));
    check_true(first->is_visible());
    check(*second->attribute("data-state") == "active");

    tabs->clear_tabs();
    check_null(second->attribute("data-state"));
    check_null(second->attribute("aria-hidden"));
    check_true(second->is_visible());
  }
}

spec("Composite navigation widgets map pointer positions through CSS transforms") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* stepper_elem =
        box.create_widget<StepperWidget>("div", "stepper", 1, 0, 3, 1);
    auto* pagination_elem =
        box.create_widget<PaginationWidget>("div", "pagination", 3, 1);
    auto* breadcrumb_elem =
        box.create_widget<BreadcrumbWidget>("div", "breadcrumb");
    auto* stepper = static_cast<StepperWidget*>(stepper_elem->widget);
    auto* pagination =
        static_cast<PaginationWidget*>(pagination_elem->widget);
    auto* breadcrumb =
        static_cast<BreadcrumbWidget*>(breadcrumb_elem->widget);
    breadcrumb->set_items({{"home", "Home"}, {"docs", "Docs"}});
    root->append(stepper_elem);
    root->append(pagination_elem);
    root->append(breadcrumb_elem);
    box.set_root(root);
    box.set_viewport(360.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"width", "220px"},
          {"height", "120px"},
      });
      layer.rule({
          {id("stepper")},
          {id("pagination")},
          {id("breadcrumb")}
      }).set({
          {"width", "140px"},
          {"height", "30px"},
          {"font-size", "10px"},
          {"transform", "translateX(40px)"},
      });
      return layer;
    }()));
    box.update();

    RenderCommandList commands(gUIkits::graphics::RendererCapabilities{});
    pagination->emit_render_commands(*pagination_elem, commands);
    breadcrumb->emit_render_commands(*breadcrumb_elem, commands);

    const float stepper_y = stepper_elem->absolute_y() + 15.0f;
    stepper->handle_event(Event::mouse_move(165.0f, stepper_y),
                          *stepper_elem);
    stepper->handle_event(Event::mouse_down(165.0f, stepper_y),
                          *stepper_elem);
    check(stepper->value() == 2);

    const float pagination_y = pagination_elem->absolute_y() + 15.0f;
    pagination->handle_event(Event::mouse_move(118.0f, pagination_y),
                             *pagination_elem);
    pagination->handle_event(Event::mouse_down(118.0f, pagination_y),
                             *pagination_elem);
    check(pagination->current_page() == 2);

    int clicked_index = -1;
    std::string clicked_id;
    breadcrumb->set_click_callback(
        [&](int index, const std::string& id) {
          clicked_index = index;
          clicked_id = id;
        });
    const float breadcrumb_y = breadcrumb_elem->absolute_y() + 15.0f;
    breadcrumb->handle_event(Event::mouse_move(45.0f, breadcrumb_y),
                             *breadcrumb_elem);
    breadcrumb->handle_event(Event::mouse_down(45.0f, breadcrumb_y),
                             *breadcrumb_elem);
    check(clicked_index == 0);
    check(clicked_id == "home");
  }
}

spec("List widgets map pointer positions through CSS transforms") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* list_elem = box.create_widget<ListViewWidget>("div", "list");
    auto* list = static_cast<ListViewWidget*>(list_elem->widget);
    list->add_item("first", "First");
    list->add_item("second", "Second");
    list->add_item("third", "Third");
    root->append(list_elem);
    box.set_root(root);
    box.set_viewport(240.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"width", "160px"},
          {"height", "120px"},
      });
      layer.rule({id("list")}).set({
          {"width", "100px"},
          {"height", "40px"},
          {"--listview-item-height", "20px"},
          {"transform", "translate(40px, 40px)"},
      });
      return layer;
    }()));
    box.update();

    RenderCommandList commands(gUIkits::graphics::RendererCapabilities{});
    list->emit_render_commands(*list_elem, commands);

    const float y = list_elem->absolute_y() + 70.0f;
    list->handle_event(Event::mouse_down(45.0f, y), *list_elem);

    check_false(list->items()[0].selected);
    check(list->items()[1].selected);
  }
}

spec("Simple composite widgets map pointer positions through CSS transforms") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* button_elem =
        box.create_widget<GroupButtonWidget>("button", "group_button");
    auto* accordion_elem =
        box.create_widget<AccordionWidget>("div", "accordion");
    auto* toast_elem =
        box.create_widget<ToastWidget>("div", "toast", "Saved");
    auto* button = static_cast<GroupButtonWidget*>(button_elem->widget);
    auto* accordion = static_cast<AccordionWidget*>(accordion_elem->widget);
    auto* toast = static_cast<ToastWidget*>(toast_elem->widget);
    accordion->add_section("First", "first", 20.0f);
    accordion->add_section("Second", "second", 20.0f);
    toast->show();
    root->append(button_elem);
    root->append(accordion_elem);
    root->append(toast_elem);
    box.set_root(root);
    box.set_viewport(320.0f, 220.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"width", "180px"},
          {"height", "180px"},
      });
      layer.rule({
          {id("group_button")},
          {id("accordion")},
          {id("toast")}
      }).set({
          {"width", "100px"},
          {"height", "40px"},
          {"transform", "translate(40px, 40px)"},
      });
      return layer;
    }()));
    box.update();

    bool clicked = false;
    button->set_click_callback([&]() { clicked = true; });
    const float button_y = button_elem->absolute_y() + 45.0f;
    button->handle_event(Event::mouse_down(45.0f, button_y), *button_elem);
    button->handle_event(Event::mouse_up(45.0f, button_y), *button_elem);
    check(clicked);

    const float accordion_y = accordion_elem->absolute_y() + 50.0f;
    accordion->handle_event(Event::mouse_down(45.0f, accordion_y),
                            *accordion_elem);
    check(accordion->is_expanded("first"));
    check_false(accordion->is_expanded("second"));

    const float toast_y = toast_elem->absolute_y() + 45.0f;
    // The translated host spans [40, 140). Only the rightmost 44px dismiss it.
    check_false(toast->handle_event(Event::mouse_down(145.0f, toast_y), *toast_elem));
    check(toast->is_visible());
    check(toast->handle_event(Event::mouse_down(135.0f, toast_y), *toast_elem));
    check_false(toast->is_visible());
  }
}

spec("Data entry widgets map pointer positions through CSS transforms") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* picker_elem =
        box.create_widget<ColorPickerWidget>("div", "picker");
    auto* gradient_elem =
        box.create_widget<GradientEditorWidget>("div", "gradient");
    auto* picker = static_cast<ColorPickerWidget*>(picker_elem->widget);
    auto* gradient =
        static_cast<GradientEditorWidget*>(gradient_elem->widget);
    root->append(picker_elem);
    root->append(gradient_elem);
    box.set_root(root);
    box.set_viewport(320.0f, 220.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"width", "180px"},
          {"height", "180px"},
      });
      layer.rule({id("picker")}).set({
          {"width", "140px"},
          {"height", "100px"},
          {"transform", "translate(40px, 40px)"},
      });
      layer.rule({id("gradient")}).set({
          {"width", "100px"},
          {"height", "60px"},
          {"transform", "translate(40px, 40px)"},
      });
      return layer;
    }()));
    box.update();

    picker->handle_event(Event::mouse_down(92.0f, 66.0f), *picker_elem);
    picker->handle_event(Event::mouse_up(92.0f, 66.0f), *picker_elem);
    check(approx_eq(picker->saturation(), 0.5f, 0.001f));
    check(approx_eq(picker->value(), 0.5f, 0.001f));

    gradient->handle_event(Event::mouse_down(90.0f, gradient_elem->absolute_y() + 52.0f),
                           *gradient_elem);
    check(gradient->stop_count() == 3);
    check(approx_eq(gradient->get_stop(1).offset, 0.5f, 0.001f));
  }
}

spec("Structured widgets map pointer positions through CSS transforms") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* calendar_elem =
        box.create_widget<CalendarWidget>("div", "calendar");
    auto* sidebar_elem =
        box.create_widget<SidebarWidget>("div", "sidebar");
    auto* panel_elem =
        box.create_widget<PanelWidget>("div", "panel", "Tools");
    auto* table_elem = box.create_widget<TableWidget>("div", "table");
    auto* calendar = static_cast<CalendarWidget*>(calendar_elem->widget);
    auto* sidebar = static_cast<SidebarWidget*>(sidebar_elem->widget);
    auto* panel = static_cast<PanelWidget*>(panel_elem->widget);
    auto* table = static_cast<TableWidget*>(table_elem->widget);
    calendar->set_view_date({2024, 1, 1});
    sidebar->add_section("Main");
    sidebar->add_item("home", "", "Home");
    table->add_column("Name", 100.0f);
    table->add_row({"One"});
    table->add_row({"Two"});
    root->append(calendar_elem);
    root->append(sidebar_elem);
    root->append(panel_elem);
    root->append(table_elem);
    box.set_root(root);
    box.set_viewport(420.0f, 520.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"width", "220px"},
          {"height", "460px"},
      });
      layer.rule({id("calendar")}).set({
          {"width", "140px"},
          {"height", "140px"},
          {"transform", "translate(40px, 40px)"},
      });
      layer.rule({id("sidebar")}).set({
          {"width", "120px"},
          {"height", "120px"},
          {"transform", "translate(40px, 40px)"},
      });
      layer.rule({id("panel")}).set({
          {"position", "absolute"},
          {"left", "0"},
          {"top", "260px"},
          {"width", "120px"},
          {"height", "60px"},
          {"transform", "translate(40px, 40px)"},
      });
      layer.rule({id("table")}).set({
          {"width", "140px"},
          {"height", "120px"},
          {"transform", "translate(40px, 40px)"},
      });
      return layer;
    }()));
    box.update();

    RenderCommandList commands(gUIkits::graphics::RendererCapabilities{});
    sidebar->emit_render_commands(*sidebar_elem, commands);

    calendar->handle_event(Event::mouse_down(90.0f, 125.0f), *calendar_elem);
    const Date selected = calendar->selected_date();
    check(selected.year == 2024);
    check(selected.month == 1);
    check(selected.day == 2);

    const float sidebar_y = sidebar_elem->absolute_y() + 80.0f;
    sidebar->handle_event(Event::mouse_move(50.0f, sidebar_y), *sidebar_elem);
    sidebar->handle_event(Event::mouse_down(50.0f, sidebar_y), *sidebar_elem);
    check(sidebar->selected() == "home");

    panel->handle_event(Event::mouse_down(50.0f, panel_elem->absolute_y() + 50.0f),
                        *panel_elem);
    panel->handle_event(Event::mouse_move(90.0f, panel_elem->absolute_y() + 80.0f),
                        *panel_elem);
    panel->handle_event(Event::mouse_up(90.0f, panel_elem->absolute_y() + 80.0f),
                        *panel_elem);
    check(approx_eq(panel_elem->computed_style().left, 40.0f, 0.001f));

    table->handle_event(Event::mouse_down(45.0f, table_elem->absolute_y() + 144.0f),
                        *table_elem);
    check(table->selected_row() == 1);
  }
}

spec("Drag resize widgets map movement through parent CSS transforms") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* drag_elem = box.create_widget<DraggableWidget>("div", "drag");
    auto* panel_elem =
        box.create_widget<PanelWidget>("div", "panel", "Tools");
    auto* previous = box.create("div", "previous");
    auto* splitter_elem =
        box.create_widget<SplitterWidget>("div", "splitter");
    auto* next = box.create("div", "next");
    auto* drag = static_cast<DraggableWidget*>(drag_elem->widget);
    auto* panel = static_cast<PanelWidget*>(panel_elem->widget);
    auto* splitter = static_cast<SplitterWidget*>(splitter_elem->widget);
    root->append(drag_elem);
    root->append(panel_elem);
    root->append(previous);
    root->append(splitter_elem);
    root->append(next);
    box.set_root(root);
    box.set_viewport(520.0f, 320.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"position", "relative"},
          {"display", "flex"},
          {"width", "240px"},
          {"height", "160px"},
          {"transform-origin", "left top"},
          {"transform", "translate(40px, 20px) scale(2)"},
      });
      layer.rule({id("drag")}).set({
          {"position", "absolute"},
          {"left", "10px"},
          {"top", "10px"},
          {"width", "20px"},
          {"height", "20px"},
      });
      layer.rule({id("panel")}).set({
          {"position", "absolute"},
          {"left", "40px"},
          {"top", "10px"},
          {"width", "60px"},
          {"height", "40px"},
      });
      layer.rule({id("previous")}).set({
          {"width", "120px"},
          {"height", "40px"},
      });
      layer.rule({id("splitter")}).set({
          {"width", "8px"},
          {"height", "40px"},
      });
      layer.rule({id("next")}).set({
          {"width", "80px"},
          {"height", "40px"},
      });
      return layer;
    }()));
    box.update();

    const auto drag_down =
        detail::css_render_world_transform(drag_elem) * gUIkits::graphics::Vec2(5.0f, 5.0f);
    drag->handle_event(Event::mouse_down(drag_down.x, drag_down.y),
                       *drag_elem);
    const auto drag_move =
        detail::css_render_content_world_transform(root) *
        gUIkits::graphics::Vec2(25.0f, 25.0f);
    drag->handle_event(Event::mouse_move(drag_move.x, drag_move.y),
                       *drag_elem);
    drag->handle_event(Event::mouse_up(drag_move.x, drag_move.y), *drag_elem);
    check(approx_eq(drag_elem->computed_style().left, 20.0f, 0.001f));
    check(approx_eq(drag_elem->computed_style().top, 20.0f, 0.001f));

    const auto panel_down =
        detail::css_render_world_transform(panel_elem) *
        gUIkits::graphics::Vec2(10.0f, 10.0f);
    panel->handle_event(Event::mouse_down(panel_down.x, panel_down.y),
                        *panel_elem);
    const auto panel_move =
        detail::css_render_content_world_transform(root) *
        gUIkits::graphics::Vec2(70.0f, 30.0f);
    panel->handle_event(Event::mouse_move(panel_move.x, panel_move.y),
                        *panel_elem);
    panel->handle_event(Event::mouse_up(panel_move.x, panel_move.y),
                        *panel_elem);
    check(approx_eq(panel_elem->computed_style().left, 60.0f, 0.001f));
    check(approx_eq(panel_elem->computed_style().top, 20.0f, 0.001f));

    const auto split_down =
        detail::css_render_world_transform(splitter_elem) *
        gUIkits::graphics::Vec2(4.0f, 10.0f);
    splitter->handle_event(Event::mouse_down(split_down.x, split_down.y),
                           *splitter_elem);
    const auto split_move =
        detail::css_render_content_world_transform(root) *
        gUIkits::graphics::Vec2(splitter_elem->x() + 24.0f, splitter_elem->y() + 10.0f);
    splitter->handle_event(Event::mouse_move(split_move.x, split_move.y),
                           *splitter_elem);
    splitter->handle_event(Event::mouse_up(split_move.x, split_move.y),
                           *splitter_elem);
    check(approx_eq(previous->computed_style().width, 140.0f, 0.001f));
  }
}

spec("Drag widgets map movement through scrolled parent content coordinates") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* drag_elem = box.create_widget<DraggableWidget>("div", "drag");
    auto* filler = box.create("div", "filler");
    auto* drag = static_cast<DraggableWidget*>(drag_elem->widget);
    root->append(drag_elem);
    root->append(filler);
    box.set_root(root);
    box.set_viewport(240.0f, 180.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"position", "relative"},
          {"overflow-y", "scroll"},
          {"width", "100px"},
          {"height", "80px"},
          {"transform", "translate(40px, 20px)"},
      });
      layer.rule({id("drag")}).set({
          {"position", "absolute"},
          {"left", "10px"},
          {"top", "60px"},
          {"width", "20px"},
          {"height", "20px"},
      });
      layer.rule({id("filler")}).set({
          {"width", "100px"},
          {"height", "200px"},
      });
      return layer;
    }()));
    box.update();
    check(root->set_scroll_offset(0.0f, 40.0f));

    const auto down =
        detail::css_render_world_transform(drag_elem) * gUIkits::graphics::Vec2(5.0f, 5.0f);
    drag->handle_event(Event::mouse_down(down.x, down.y), *drag_elem);
    const auto move =
        detail::css_render_content_world_transform(root) *
        gUIkits::graphics::Vec2(25.0f, 85.0f);
    drag->handle_event(Event::mouse_move(move.x, move.y), *drag_elem);
    drag->handle_event(Event::mouse_up(move.x, move.y), *drag_elem);

    check(approx_eq(drag_elem->computed_style().left, 20.0f, 0.001f));
    check(approx_eq(drag_elem->computed_style().top, 80.0f, 0.001f));
  }
}

spec("Overlay widgets anchor and hit-test through CSS transforms") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* date_elem =
        box.create_widget<DatePickerWidget>("div", "date", Date{2024, 1, 1});
    auto* time_elem =
        box.create_widget<TimePickerWidget>("div", "time", Time{12, 0, 0});
    auto* search_elem =
        box.create_widget<SearchBoxWidget>("div", "search");
    auto* popover_elem =
        box.create_widget<PopoverWidget>("button", "popover", "Details");
    auto* toolbar_elem =
        box.create_widget<ToolbarWidget>("div", "toolbar");
    auto* dropdown_elem =
        box.create_widget<DropdownWidget>("div", "dropdown");
    auto* select_elem =
        box.create_widget<SelectWidget>("div", "select",
                                        std::vector<std::string>{"One", "Two"});
    auto* date = static_cast<DatePickerWidget*>(date_elem->widget);
    auto* time = static_cast<TimePickerWidget*>(time_elem->widget);
    auto* search = static_cast<SearchBoxWidget*>(search_elem->widget);
    auto* popover = static_cast<PopoverWidget*>(popover_elem->widget);
    auto* toolbar = static_cast<ToolbarWidget*>(toolbar_elem->widget);
    auto* dropdown = static_cast<DropdownWidget*>(dropdown_elem->widget);
    auto* select = static_cast<SelectWidget*>(select_elem->widget);
    search->add_suggestion("alpha", "Alpha");
    toolbar->add_dropdown("menu", "M", {{"new", "New"}});
    dropdown->add_option("One", "one");
    dropdown->add_option("Two", "two");
    root->append(date_elem);
    root->append(time_elem);
    root->append(search_elem);
    root->append(popover_elem);
    root->append(toolbar_elem);
    root->append(dropdown_elem);
    root->append(select_elem);
    box.set_root(root);
    box.set_viewport(360.0f, 520.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"width", "180px"},
          {"height", "440px"},
      });
      layer.rule({
          {id("date")},
          {id("time")},
          {id("search")},
          {id("popover")},
          {id("toolbar")},
          {id("dropdown")},
          {id("select")}
      }).set({
          {"width", "120px"},
          {"height", "32px"},
          {"font-size", "12px"},
          {"transform", "translate(40px, 40px)"},
      });
      return layer;
    }()));
    box.update();

    RenderCommandList commands(gUIkits::graphics::RendererCapabilities{});

    date->handle_event(Event::mouse_down(date_elem->absolute_x() + 50.0f,
                                         date_elem->absolute_y() + 50.0f),
                       *date_elem);
    check(date->is_open());
    date->emit_overlay_commands(*date_elem, commands);
    const float date_overlay_x = date_elem->absolute_x() + 40.0f;
    const float date_overlay_y = date_elem->absolute_y() + 40.0f +
                                 date_elem->height() + 4.0f;
    date->handle_event(Event::mouse_down(date_overlay_x + 100.0f,
                                         date_overlay_y + 97.0f),
                       *date_elem);
    const Date picked = date->date();
    check(picked.year == 2024);
    check(picked.month == 1);
    check(picked.day > 1);

    time->handle_event(Event::mouse_down(time_elem->absolute_x() + 50.0f,
                                         time_elem->absolute_y() + 50.0f),
                       *time_elem);
    check(time->has_overlay());
    time->emit_overlay_commands(*time_elem, commands);
    const float time_overlay_x = time_elem->absolute_x() + 40.0f;
    const float time_overlay_y = time_elem->absolute_y() + 40.0f +
                                 time_elem->height() + 4.0f;
    time->handle_event(Event::mouse_down(time_overlay_x + 20.0f,
                                         time_overlay_y + 45.0f),
                       *time_elem);
    check(time->time().hour == 13);

    search->handle_event(Event::mouse_down(search_elem->absolute_x() + 50.0f,
                                           search_elem->absolute_y() + 50.0f),
                         *search_elem);
    check(search->has_overlay());
    search->emit_overlay_commands(*search_elem, commands);
    const float search_overlay_x = search_elem->absolute_x() + 40.0f;
    const float search_overlay_y = search_elem->absolute_y() + 40.0f +
                                   search_elem->height() + 2.0f;
    search->handle_event(Event::mouse_down(search_overlay_x + 20.0f,
                                           search_overlay_y + 12.0f),
                         *search_elem);
    check(search->text() == "Alpha");

    popover->handle_event(Event::mouse_down(popover_elem->absolute_x() + 50.0f,
                                            popover_elem->absolute_y() + 50.0f),
                          *popover_elem);
    check(popover->is_visible());

    toolbar->emit_render_commands(*toolbar_elem, commands);
    toolbar->handle_event(Event::mouse_down(toolbar_elem->absolute_x() + 50.0f,
                                            toolbar_elem->absolute_y() + 50.0f),
                          *toolbar_elem);
    check(toolbar->has_overlay());
    std::string toolbar_id;
    std::string item_id;
    toolbar->on_dropdown_select([&](const std::string& id,
                                    const std::string& item) {
      toolbar_id = id;
      item_id = item;
    });
    toolbar->emit_overlay_commands(*toolbar_elem, commands);
    const float toolbar_overlay_x = toolbar_elem->absolute_x() + 40.0f + 4.0f;
    const float toolbar_overlay_y = toolbar_elem->absolute_y() + 40.0f + 4.0f +
                                    toolbar_elem->height() - 8.0f + 2.0f;
    toolbar->handle_event(Event::mouse_down(toolbar_overlay_x + 20.0f,
                                            toolbar_overlay_y + 12.0f),
                          *toolbar_elem);
    check(toolbar_id == "menu");
    check(item_id == "new");

    dropdown->handle_event(Event::mouse_down(dropdown_elem->absolute_x() + 50.0f,
                                             dropdown_elem->absolute_y() + 50.0f),
                           *dropdown_elem);
    check(dropdown->is_open());
    dropdown->handle_event(Event::mouse_down(dropdown_elem->absolute_x() + 50.0f,
                                             dropdown_elem->absolute_y() + 40.0f +
                                                 dropdown_elem->height() + 4.0f +
                                                 52.0f),
                           *dropdown_elem);
    check(dropdown->selected_index() == 1);

    select->handle_event(Event::mouse_down(select_elem->absolute_x() + 50.0f,
                                           select_elem->absolute_y() + 50.0f),
                         *select_elem);
    check(select->is_expanded());
    select->handle_event(Event::mouse_down(select_elem->absolute_x() + 50.0f,
                                           select_elem->absolute_y() + 40.0f +
                                               32.0f + 48.0f),
                         *select_elem);
    check(select->selected_index() == 1);
  }
}

spec("Overlay widgets anchor to scaled CSS render bounds") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* search_elem = box.create_widget<SearchBoxWidget>("div", "search");
    auto* dropdown_elem = box.create_widget<DropdownWidget>("div", "dropdown");
    auto* select_elem = box.create_widget<SelectWidget>(
        "div", "select", std::vector<std::string>{"One", "Two"});
    auto* search = static_cast<SearchBoxWidget*>(search_elem->widget);
    auto* dropdown = static_cast<DropdownWidget*>(dropdown_elem->widget);
    auto* select = static_cast<SelectWidget*>(select_elem->widget);
    search->add_suggestion("alpha", "Alpha");
    dropdown->add_option("One", "one");
    dropdown->add_option("Two", "two");
    root->append(search_elem);
    root->append(dropdown_elem);
    root->append(select_elem);
    box.set_root(root);
    box.set_viewport(420.0f, 260.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"width", "220px"},
          {"height", "180px"},
      });
      layer.rule({
          {id("search")},
          {id("dropdown")},
          {id("select")}
      }).set({
          {"width", "120px"},
          {"height", "32px"},
          {"font-size", "12px"},
          {"transform-origin", "left top"},
          {"transform", "translate(40px, 20px) scale(1.5, 1.25)"},
      });
      return layer;
    }()));
    box.update();

    RenderCommandList commands(gUIkits::graphics::RendererCapabilities{});

    const auto search_hit =
        detail::css_render_world_transform(search_elem) * gUIkits::graphics::Vec2(50.0f, 16.0f);
    search->handle_event(Event::mouse_down(search_hit.x, search_hit.y), *search_elem);
    check(search->has_overlay());
    search->emit_overlay_commands(*search_elem, commands);
    const auto search_bounds = detail::css_render_world_bounds(search_elem);
    const auto* search_rect = first_rect_at(
        commands, search_bounds.x, search_bounds.y + search_bounds.height + 2.0f);
    check(search_rect != nullptr);
    if (search_rect) {
      check(approx_eq(search_rect->width, search_bounds.width, 0.001f));
    }
    search->handle_event(
        Event::mouse_down(search_bounds.x + 20.0f,
                          search_bounds.y + search_bounds.height + 14.0f),
        *search_elem);
    check(search->text() == "Alpha");

    const auto dropdown_hit =
        detail::css_render_world_transform(dropdown_elem) *
        gUIkits::graphics::Vec2(50.0f, 16.0f);
    dropdown->handle_event(Event::mouse_down(dropdown_hit.x, dropdown_hit.y),
                           *dropdown_elem);
    check(dropdown->is_open());
    const auto dropdown_bounds = detail::css_render_world_bounds(dropdown_elem);
    dropdown->handle_event(
        Event::mouse_down(dropdown_bounds.x + 50.0f,
                          dropdown_bounds.y + dropdown_bounds.height + 56.0f),
        *dropdown_elem);
    check(dropdown->selected_index() == 1);

    const auto select_hit =
        detail::css_render_world_transform(select_elem) * gUIkits::graphics::Vec2(50.0f, 16.0f);
    select->handle_event(Event::mouse_down(select_hit.x, select_hit.y), *select_elem);
    check(select->is_expanded());
    select->update(200.0f, *select_elem);
    const auto select_bounds = detail::css_render_world_bounds(select_elem);
    select->handle_event(
        Event::mouse_down(select_bounds.x + 50.0f,
                          select_bounds.y + select_bounds.height + 48.0f),
        *select_elem);
    check(select->selected_index() == 1);
  }
}

spec("EventDispatcher scrolls overflow containers from CSS mouse wheel") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* scroll = box.create("div", "scroll");
    auto* child = box.create("div", "child");
    root->append(scroll);
    scroll->append(child);
    box.set_root(root);
    box.set_viewport(240.0f, 160.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("scroll")}).set({
          {"overflow-y", "scroll"},
          {"width", "120px"},
          {"height", "60px"},
      });
      layer.rule({id("child")}).set({
          {"width", "120px"},
          {"height", "160px"},
      });
      return layer;
    }()));
    box.update();

    check(scroll->can_scroll_y());
    check(approx_eq(scroll->max_scroll_y(), 100.0f, 0.1f));

    Event wheel = Event::mouse_wheel(10.0f, 10.0f, 0.0f, -1.0f);
    box.dispatch_event(wheel);

    check(wheel.handled);
    check(approx_eq(scroll->scroll_y(), 40.0f, 0.1f));
  }
}

spec("EventDispatcher prefers horizontal overflow scroll and falls back to scrollable ancestors") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* outer = box.create("div", "outer");
    auto* inner = box.create("div", "inner");
    auto* wide = box.create("div", "wide");
    auto* tail = box.create("div", "tail");
    root->append(outer);
    outer->append(inner);
    inner->append(wide);
    outer->append(tail);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("outer")}).set({
          {"overflow-y", "scroll"},
          {"width", "120px"},
          {"height", "60px"},
      });
      layer.rule({id("inner")}).set({
          {"overflow-x", "scroll"},
          {"width", "100px"},
          {"height", "30px"},
      });
      layer.rule({id("wide")}).set({
          {"width", "220px"},
          {"height", "30px"},
      });
      layer.rule({id("tail")}).set({
          {"width", "120px"},
          {"height", "120px"},
      });
      return layer;
    }()));
    box.update();

    check(inner->can_scroll_x());
    check(outer->can_scroll_y());

    Event first_wheel = Event::mouse_wheel(10.0f, 10.0f, 0.0f, -1.0f);
    box.dispatch_event(first_wheel);

    check(first_wheel.handled);
    check(approx_eq(inner->scroll_x(), 40.0f, 0.1f));
    check(approx_eq(outer->scroll_y(), 0.0f, 0.1f));

    check(inner->set_scroll_offset(inner->max_scroll_x(), 0.0f));

    Event second_wheel = Event::mouse_wheel(10.0f, 10.0f, 0.0f, -1.0f);
    box.dispatch_event(second_wheel);

    check(second_wheel.handled);
    check(approx_eq(outer->scroll_y(), 40.0f, 0.1f));
  }
}

spec("EventDispatcher scrolls focused overflow ancestors from keyboard paging keys") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* scroll = box.create("div", "scroll");
    auto* child = box.create("div", "child");
    root->append(scroll);
    scroll->append(child);
    box.set_root(root);
    box.set_viewport(240.0f, 160.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("scroll")}).set({
          {"overflow-y", "scroll"},
          {"width", "120px"},
          {"height", "60px"},
      });
      layer.rule({id("child")}).set({
          {"width", "120px"},
          {"height", "180px"},
      });
      return layer;
    }()));
    box.update();

    check(scroll->can_scroll_y());
    box.set_focus(child);

    Event page_down = Event::key_down(KeyCode::PageDown);
    box.dispatch_event(page_down);

    check(page_down.handled);
    check(approx_eq(scroll->scroll_y(), 60.0f, 0.1f));

    Event end = Event::key_down(KeyCode::End);
    box.dispatch_event(end);

    check(end.handled);
    check(approx_eq(scroll->scroll_y(), scroll->max_scroll_y(), 0.1f));
  }
}

spec("EventDispatcher hit tests children inside scrolled overflow containers") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* scroll = box.create("div", "scroll");
    auto* button = box.create("button", "button");
    root->append(scroll);
    scroll->append(button);
    box.set_root(root);
    box.set_viewport(240.0f, 200.0f);

    bool clicked = false;
    button->on_click([&]() { clicked = true; });

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("scroll")}).set({
          {"overflow-y", "scroll"},
          {"width", "120px"},
          {"height", "60px"},
      });
      layer.rule({id("button")}).set({
          {"width", "120px"},
          {"height", "30px"},
          {"margin-top", "80px"},
      });
      return layer;
    }()));
    box.update();
    check(scroll->can_scroll_y());
    check(scroll->set_scroll_offset(0.0f, 50.0f));

    Event down = Event::mouse_down(10.0f, 40.0f);
    box.dispatch_event(down);
    Event up = Event::mouse_up(10.0f, 40.0f);
    box.dispatch_event(up);

    check(clicked);
  }
}

spec("StyleEngine parses scroll padding and scroll margin properties") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* scroll = box.create("div", "scroll");
    auto* target = box.create("button", "target");
    root->append(scroll);
    scroll->append(target);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("scroll")}).set({
          {"scroll-padding", "8px 12px"},
          {"scroll-padding-inline", "14px 18px"},
          {"scroll-padding-block-end", "20px"},
      });
      layer.rule({id("target")}).set({
          {"scroll-margin", "4px 6px 8px 10px"},
          {"scroll-margin-inline-end", "16px"},
          {"scroll-margin-block", "12px 24px"},
      });
      return layer;
    }()));
    box.update();

    check(scroll->computed_style().scroll_padding[0] == "8px");
    check(scroll->computed_style().scroll_padding[1] == "18px");
    check(scroll->computed_style().scroll_padding[2] == "20px");
    check(scroll->computed_style().scroll_padding[3] == "14px");
    check(scroll->computed_style().get_variable(Symbol("--scroll-padding-top")).empty());

    check(target->computed_style().scroll_margin[0] == "12px");
    check(target->computed_style().scroll_margin[1] == "16px");
    check(target->computed_style().scroll_margin[2] == "24px");
    check(target->computed_style().scroll_margin[3] == "10px");
    check(target->computed_style().get_variable(Symbol("--scroll-margin-top")).empty());
  }
}

spec("EventDispatcher uses scroll padding and scroll margin when focusing targets") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* scroll = box.create("div", "scroll");
    auto* spacer = box.create("div", "spacer");
    auto* target = box.create("button", "target");
    root->append(scroll);
    scroll->append(spacer);
    scroll->append(target);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("scroll")}).set({
          {"overflow-y", "scroll"},
          {"width", "120px"},
          {"height", "60px"},
          {"scroll-padding-top", "10px"},
          {"scroll-padding-bottom", "6px"},
      });
      layer.rule({id("spacer")}).set({
          {"width", "120px"},
          {"height", "100px"},
      });
      layer.rule({id("target")}).set({
          {"width", "120px"},
          {"height", "20px"},
          {"scroll-margin-top", "8px"},
          {"scroll-margin-bottom", "4px"},
      });
      return layer;
    }()));
    box.update();

    check(scroll->can_scroll_y());
    check(approx_eq(scroll->max_scroll_y(), 60.0f, 0.1f));
    check(approx_eq(scroll->scroll_y(), 0.0f, 0.1f));

    box.set_focus(target);

    check(approx_eq(scroll->scroll_y(), 60.0f, 0.1f));
    check(approx_eq(scroll->max_scroll_y(), 60.0f, 0.1f));

    box.set_focus(nullptr);
    check(scroll->set_scroll_offset(0.0f, 0.0f));
    box.set_focus(target);
    check(approx_eq(scroll->scroll_y(), 60.0f, 0.1f));
  }
}

spec("StyleEngine supports selector lists and inherited variables") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* label = box.create("label", "name");
    auto* badge = box.create("span", "badge");
    badge->add_class("pill");
    root->append(label);
    root->append(badge);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({tag("div")}).set({
          {"--brand", "#3366ff"},
          {"color", "#101010"},
          {"font-size", "18px"},
      });
      layer.rule({
          {tag("label")},
          {cls("pill")}
      }).set("background-color", "var(--brand)");
      return layer;
    }()));
    box.update();

    require_color(label->computed_style().text_color, 0x10 / 255.0f, 0x10 / 255.0f,
                  0x10 / 255.0f);
    check(approx_eq(label->computed_style().font_size, 18.0f, 0.0));
    require_color(label->computed_style().background_color, 0x33 / 255.0f,
                  0x66 / 255.0f, 1.0f);
    require_color(badge->computed_style().background_color, 0x33 / 255.0f,
                  0x66 / 255.0f, 1.0f);
  }
}

spec("StyleEngine matches simple selectors and selector lists") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* plain = box.create("section", "plain");
    auto* button = box.create("button", "submit");
    auto* label = box.create("label", "name");
    auto* badge = box.create("span", "badge");
    button->add_class("primary");
    badge->add_class("pill");
    root->append(plain);
    root->append(button);
    root->append(label);
    root->append(badge);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({tag("*")}).set("width", "5px");
      layer.rule({tag("button")}).set("color", "#112233");
      layer.rule({cls("primary")}).set("background-color", "#223344");
      layer.rule({id("submit")}).set("width", "25px");
      layer.rule({
          {tag("label")},
          {cls("pill")}
      }).set("font-size", "18px");
      return layer;
    }()));
    box.update();

    check(approx_eq(plain->computed_style().width, 5.0f, 0.0));
    require_color(button->computed_style().text_color, 0x11 / 255.0f, 0x22 / 255.0f,
                  0x33 / 255.0f);
    require_color(button->computed_style().background_color, 0x22 / 255.0f,
                  0x33 / 255.0f, 0x44 / 255.0f);
    check(approx_eq(button->computed_style().width, 25.0f, 0.0));
    check(approx_eq(label->computed_style().font_size, 18.0f, 0.0));
    check(approx_eq(badge->computed_style().font_size, 18.0f, 0.0));
  }
}

spec("StyleEngine does not inherit projected layout properties") {
  it("keeps custom properties inherited without leaking flex state") {
    Box box(nullptr);
    auto* parent = box.create("div", "parent");
    auto* child = box.create("div", "child");
    parent->append(child);
    box.set_root(parent);
    box.set_viewport(640.0f, 320.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("parent")}).set({
          {"display", "flex"},
          {"flex", "1 1 360px"},
          {"align-self", "center"},
          {"min-width", "240px"},
          {"grid-column", "2"},
          {"--surface-token", "#123456"},
      });
      return layer;
    }()));
    box.update();

    check(parent->computed_style().layout.has_flex_grow);
    check(approx_eq(parent->computed_style().layout.flex_grow, 1.0f, 0.001f));
    check(parent->computed_style().get_variable(Symbol("flex-grow"), "").empty());
    check(!child->computed_style().layout.has_flex_grow);
    check(!child->computed_style().layout.has_flex_shrink);
    check(!child->computed_style().layout.has_flex_basis);
    check(!child->computed_style().layout.has_align_self);
    check(child->computed_style().layout.min_width.kind == CssSizeKind::Auto);
    check(child->computed_style().layout.grid_column.empty());
    check(child->computed_style().get_variable(Symbol("flex-grow"), "").empty());
    check(child->computed_style().get_variable(Symbol("flex-shrink"), "").empty());
    check(child->computed_style().get_variable(Symbol("flex-basis"), "").empty());
    check(child->computed_style().get_variable(Symbol("align-self"), "").empty());
    check(child->computed_style().get_variable(Symbol("min-width"), "").empty());
    check(child->computed_style().get_variable(Symbol("grid-column"), "").empty());
    check(child->computed_style().get_variable(Symbol("--surface-token"), "") ==
          "#123456");
  }
}

spec("StyleEngine honors state layer rules loaded after utilities") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* pane = box.create("div", "pane");
    pane->add_class("flex");
    pane->add_class("hidden");
    root->append(pane);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({cls("hidden")}).set("display", "none");
      return layer;
    }()));
    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({cls("flex")}).set("display", "flex");
      return layer;
    }()));
    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({cls("hidden")}).set("display", "none");
      return layer;
    }()));
    box.update();

    check(pane->computed_style().display == Display::None);
    check_false(pane->is_visible());
  }
}

spec("LayoutManager keeps demo shell columns and hidden panes stable") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* sidebar = box.create("div", "sidebar");
    auto* main = box.create("div", "main");
    auto* container = box.create("div", "container");
    root->append(sidebar);
    root->append(main);
    main->append(container);

    root->add_class("flex");
    root->add_class("flex-row");
    root->add_class("w-root");
    root->add_class("h-root");
    sidebar->add_class("flex");
    sidebar->add_class("flex-col");
    sidebar->add_class("w-sidebar");
    sidebar->add_class("h-root");
    main->add_class("flex");
    main->add_class("flex-col");
    main->add_class("w-main");
    main->add_class("h-root");
    main->add_class("p-main");
    container->add_class("flex");
    container->add_class("relative");
    container->add_class("w-container");
    container->add_class("h-container");

    Element* panes[4] = {};
    for (int i = 0; i < 4; ++i) {
      panes[i] = box.create("div");
      panes[i]->add_class("flex");
      panes[i]->add_class("w-container");
      panes[i]->add_class("h-container");
      if (i > 0) {
        panes[i]->add_class("hidden");
      }
      container->append(panes[i]);
    }

    box.set_root(root);
    box.set_viewport(1200.0f, 900.0f);
    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({tag("*")}).set("box-sizing", "border-box");
      layer.rule({cls("hidden")}).set("display", "none");
      layer.rule({cls("flex")}).set("display", "flex");
      layer.rule({cls("flex-row")}).set("flex-direction", "row");
      layer.rule({cls("flex-col")}).set("flex-direction", "column");
      layer.rule({cls("relative")}).set("position", "relative");
      layer.rule({cls("w-root")}).set("width", "1200px");
      layer.rule({cls("h-root")}).set("height", "900px");
      layer.rule({cls("w-sidebar")}).set("width", "260px");
      layer.rule({cls("w-main")}).set("width", "940px");
      layer.rule({cls("p-main")}).set("padding", "40px");
      layer.rule({cls("w-container")}).set("width", "860px");
      layer.rule({cls("h-container")}).set("height", "800px");
      return layer;
    }()));
    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({cls("hidden")}).set("display", "none");
      return layer;
    }()));
    box.update();

    check(approx_eq(sidebar->computed_style().width, 260.0f, 0.001f));
    check(sidebar->computed_style().box_sizing == BoxSizing::BorderBox);
    check(approx_eq(main->computed_style().width, 940.0f, 0.001f));
    check(main->computed_style().box_sizing == BoxSizing::BorderBox);
    check(approx_eq(sidebar->x(), 0.0f, 0.001f));
    check(approx_eq(sidebar->layout_width(), 260.0f, 0.001f));
    check(approx_eq(main->x(), 260.0f, 0.001f));
    check(approx_eq(main->layout_width(), 940.0f, 0.001f));
    check(approx_eq(container->x(), 40.0f, 0.001f));
    check(approx_eq(container->layout_width(), 860.0f, 0.001f));
    check(panes[0]->is_visible());
    check_false(panes[1]->is_visible());
    check_false(panes[2]->is_visible());
    check_false(panes[3]->is_visible());
  }
}

spec("LayoutManager preserves explicit cross size under flex stretch") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* explicit_child = box.create("div", "explicit");
    auto* auto_child = box.create("div", "auto");
    root->append(explicit_child);
    root->append(auto_child);
    box.set_root(root);
    box.set_viewport(300.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"width", "300px"},
          {"height", "200px"},
          {"display", "flex"},
          {"flex-direction", "column"},
          {"align-items", "stretch"},
      });
      layer.rule({id("explicit")}).set({
          {"width", "120px"},
          {"height", "20px"},
      });
      layer.rule({id("auto")}).set("height", "20px");
      return layer;
    }()));
    box.update();

    check(approx_eq(explicit_child->layout_width(), 120.0f, 0.001f));
    check(approx_eq(auto_child->layout_width(), 300.0f, 0.001f));
  }
}

spec("StyleEngine matches Tailwind escaped utility class selectors") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* button = box.create("button", "save");
    auto* stateful = box.create("div", "stateful");
    auto* marker = box.create("span", "marker");
    auto* sibling = box.create("div", "sibling");
    auto* cell = box.create("td", "cell");
    auto* checkbox = box.create("input", "row-check");
    auto* copy = box.create("div", "copy");
    auto* paragraph = box.create("p", "copy-paragraph");
    auto* alert = box.create("div", "alert");
    auto* icon = box.create("svg", "alert-icon");
    auto* body = box.create("div", "alert-body");

    button->add_class("focus-visible:ring-2");
    stateful->add_class("data-[state=open]:bg-accent");
    stateful->set_attribute("data-state", "open");
    marker->add_class("[&+div]:text-xs");
    cell->add_class("[&:has([role=checkbox])]:pr-0");
    checkbox->set_attribute("role", "checkbox");
    copy->add_class("[&_p]:text-xs");
    alert->add_class("[&>svg+div]:translate-y-[-3px]");

    root->append(button);
    root->append(stateful);
    root->append(marker);
    root->append(sibling);
    root->append(cell);
    root->append(copy);
    root->append(alert);
    cell->append(checkbox);
    copy->append(paragraph);
    alert->append(icon);
    alert->append(body);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({cls("focus-visible:ring-2").state("focus-visible")}).set("ring-width", "2px");
      layer.rule({cls("data-[state=open]:bg-accent").attr("data-state", "open")}).set("background-color", "#f1f5f9");
      layer.rule({cls("[&+div]:text-xs"), tag("div").with_via(StyleRelation::Previous)}).set("font-size", "12px");
      layer.rule({tag("td")}).set("padding-right", "9px");
      layer.rule({cls("[&:has([role=checkbox])]:pr-0").with_has({role("checkbox")}, false)}).set("padding-right", "0px");
      layer.rule({cls("[&_p]:text-xs"), tag("p")}).set("font-size", "12px");
      layer.rule({cls("[&>svg+div]:translate-y-[-3px]"), child_tag("svg"), tag("div").with_via(StyleRelation::Previous)}).set("transform", "translateY(-3px)");
      return layer;
    }()));

    box.update();
    check(approx_eq(button->computed_style().ring_width, 0.0f, 0.0));
    check(approx_eq(cell->computed_style().padding[1], 0.0f, 0.0));

    button->set_focus_visible(true);
    box.update();

    check(approx_eq(button->computed_style().ring_width, 2.0f, 0.0));
    require_color(stateful->computed_style().background_color, 0xf1 / 255.0f,
                  0xf5 / 255.0f, 0xf9 / 255.0f);
    check(approx_eq(sibling->computed_style().font_size, 12.0f, 0.0));
    check(approx_eq(paragraph->computed_style().font_size, 12.0f, 0.0));
    check(approx_eq(body->computed_style().transform_y, -3.0f, 0.0));
  }
}

spec("StyleEngine matches attribute selectors and disabled pseudo") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* button = box.create("button", "submit");
    button->add_class("btn");
    button->set_attribute("data-state", "open");
    button->set_attribute("aria-disabled", "true");
    button->set_attribute("disabled");
    root->append(button);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({cls("btn").attr("data-state", "open")}).set("background-color", "#112233");
      layer.rule({cls("btn").attr("aria-disabled", "true")}).set("color", "#445566");
      layer.rule({cls("btn").has_attr("disabled")}).set("width", "90px");
      layer.rule({cls("btn").state("disabled")}).set("height", "24px");
      return layer;
    }()));
    box.update();

    require_color(button->computed_style().background_color, 0x11 / 255.0f, 0x22 / 255.0f,
                  0x33 / 255.0f);
    require_color(button->computed_style().text_color, 0x44 / 255.0f, 0x55 / 255.0f,
                  0x66 / 255.0f);
    check(approx_eq(button->computed_style().width, 90.0f, 0.0));
    check(approx_eq(button->computed_style().height, 24.0f, 0.0));
  }
}

spec("StyleEngine matches form state pseudo classes") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* required_field = box.create("input", "required-field");
    auto* optional_field = box.create("input", "optional-field");
    required_field->add_class("field");
    optional_field->add_class("field");
    required_field->set_attribute("required");
    required_field->set_attribute("aria-invalid", "true");
    required_field->set_attribute("readonly");
    root->append(required_field);
    root->append(optional_field);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({cls("field").state("required")}).set("width", "11px");
      layer.rule({cls("field").state("optional")}).set("width", "22px");
      layer.rule({cls("field").state("invalid")}).set("height", "13px");
      layer.rule({cls("field").state("valid")}).set("height", "24px");
      layer.rule({cls("field").state("read-only")}).set("padding-top", "5px");
      layer.rule({cls("field").state("read-write")}).set("padding-right", "7px");
      return layer;
    }()));
    box.update();

    check(approx_eq(required_field->computed_style().width, 11.0f, 0.001f));
    check(approx_eq(required_field->computed_style().height, 13.0f, 0.001f));
    check(approx_eq(required_field->computed_style().padding[0], 5.0f, 0.001f));
    check(approx_eq(optional_field->computed_style().width, 22.0f, 0.001f));
    check(approx_eq(optional_field->computed_style().height, 24.0f, 0.001f));
    check(approx_eq(optional_field->computed_style().padding[1], 7.0f, 0.001f));
  }
}

spec("StyleEngine matches checked open selected and modal pseudos") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* checkbox =
        box.create_widget<CheckboxWidget>("button", "checkbox", "Terms", false);
    auto* checkbox_widget = static_cast<CheckboxWidget*>(checkbox->widget);
    auto* switch_elem =
        box.create_widget<SwitchWidget>("button", "switch", "Airplane", false);
    auto* switch_widget = static_cast<SwitchWidget*>(switch_elem->widget);
    std::vector<ToggleGroupWidget::Option> toggle_options{{"left", "Left"},
                                                          {"center", "Center"}};
    auto* toggle =
        box.create_widget<ToggleGroupWidget>("div", "toggle", toggle_options);
    auto* toggle_widget = static_cast<ToggleGroupWidget*>(toggle->widget);
    auto* dropdown_elem = box.create_widget<DropdownWidget>("button", "dropdown");
    auto* dropdown = static_cast<DropdownWidget*>(dropdown_elem->widget);
    auto* modal_elem = box.create_widget<ModalWidget>("div", "modal", "Settings");
    auto* modal = static_cast<ModalWidget*>(modal_elem->widget);

    root->append(checkbox);
    root->append(switch_elem);
    root->append(toggle);
    root->append(dropdown_elem);
    root->append(modal_elem);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    dropdown->add_option("Open", "open");
    dropdown->add_option("Closed", "closed");
    checkbox_widget->set_checked(true);
    switch_widget->set_checked(true);
    toggle_widget->set_selected_index(1);
    dropdown->open();
    modal->open();

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("checkbox").state("checked")}).set("width", "41px");
      layer.rule({id("switch").state("checked")}).set("height", "22px");
      layer.rule({id("toggle").state("selected")}).set("font-size", "19px");
      layer.rule({id("dropdown").state("open")}).set("background-color", "#112233");
      layer.rule({id("modal").state("modal")}).set("color", "#445566");
      return layer;
    }()));
    box.update();

    check(approx_eq(checkbox->computed_style().width, 41.0f, 0.0));
    check(approx_eq(switch_elem->computed_style().height, 22.0f, 0.0));
    check(approx_eq(toggle->computed_style().font_size, 19.0f, 0.0));
    require_color(dropdown_elem->computed_style().background_color, 0x11 / 255.0f,
                  0x22 / 255.0f, 0x33 / 255.0f);
    require_color(modal_elem->computed_style().text_color, 0x44 / 255.0f,
                  0x55 / 255.0f, 0x66 / 255.0f);
  }
}

spec("StyleEngine matches indeterminate pseudo state") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* progress_elem =
        box.create_widget<ProgressBarWidget>("div", "progress", 62.0f, false);
    auto* progress = static_cast<ProgressBarWidget*>(progress_elem->widget);

    root->append(progress_elem);
    box.set_root(root);
    box.set_viewport(320.0f, 80.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("progress").state("indeterminate")}).set("color", "#020617");
      layer.rule({id("progress").attr("data-state", "indeterminate")}).set("border-color", "#020617");
      return layer;
    }()));

    box.update();
    require_color(progress_elem->computed_style().text_color, 0.0f, 0.0f, 0.0f, 1.0f);

    progress->set_indeterminate(true);
    box.update();

    require_color(progress_elem->computed_style().text_color, 0x02 / 255.0f,
                  0x06 / 255.0f, 0x17 / 255.0f);
    require_color(progress_elem->computed_style().border_color, 0x02 / 255.0f,
                  0x06 / 255.0f, 0x17 / 255.0f);
  }
}

spec("StyleEngine matches table and tree host bridge attributes") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* table_elem = box.create_widget<TableWidget>("div", "table");
    auto* table = static_cast<TableWidget*>(table_elem->widget);
    auto* tree_elem = box.create_widget<TreeWidget>("div", "tree");
    auto* tree = static_cast<TreeWidget*>(tree_elem->widget);

    table->add_column("Name", 120.0f);
    table->add_column("Role", 100.0f);
    table->add_row({"Ada", "Admin"});
    table->add_row({"Linus", "Owner"});
    table->set_selected_row(1);

    auto tree_root = tree->add_node("settings", "Settings");
    tree->add_node("display", "Display", tree_root.get());
    tree->expand("settings");
    tree->set_selected("display");

    root->append(table_elem);
    root->append(tree_elem);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("table").attr("data-state", "selected").attr("aria-rowcount", "2").attr("aria-colcount", "2")}).set("width", "210px");
      layer.rule({id("tree").attr("data-state", "selected").attr("aria-activedescendant", "display").attr("data-expanded-count", "1")}).set("color", "#336699");
      return layer;
    }()));
    box.update();

    check(approx_eq(table_elem->computed_style().width, 210.0f, 0.0));
    require_color(tree_elem->computed_style().text_color, 0x33 / 255.0f,
                  0x66 / 255.0f, 0x99 / 255.0f);
  }
}

spec("StyleEngine supports :is :where and :not selector functions") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div");
    auto* open_button = box.create("button", "trigger");
    auto* closed_button = box.create("button", "plain");
    open_button->add_class("btn");
    closed_button->add_class("btn");
    open_button->set_attribute("data-state", "open");
    closed_button->set_attribute("data-state", "closed");
    root->append(open_button);
    root->append(closed_button);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({cls("btn")}).set({
          {"width", "80px"},
          {"color", "#111111"},
      });
      layer.rule({
          {id("trigger")},
          {cls("btn")}
      }).set("color", "#223344");
      layer.rule({cls("btn").with_not({attr("data-state", "open")})}).set("height", "12px");
      layer.rule({cls("btn").attr("data-state", "open")}).set("height", "30px");
      return layer;
    }()));
    StyleEngine selectors;
    check(selectors.matches(open_button, ":is(#trigger, .btn)"));
    check(selectors.matches(closed_button, ":where(.btn)"));
    check(selectors.matches(closed_button, ".btn:not([data-state=open])"));
    check_false(selectors.matches(open_button, ".btn:not([data-state=open])"));
    box.update();

    check(approx_eq(open_button->computed_style().width, 80.0f, 0.0));
    check(approx_eq(closed_button->computed_style().width, 80.0f, 0.0));
    require_color(open_button->computed_style().text_color, 0x22 / 255.0f, 0x33 / 255.0f,
                  0x44 / 255.0f);
    require_color(closed_button->computed_style().text_color, 0x22 / 255.0f, 0x33 / 255.0f,
                  0x44 / 255.0f);
    check(approx_eq(open_button->computed_style().height, 30.0f, 0.0));
    check(approx_eq(closed_button->computed_style().height, 12.0f, 0.0));
  }
}

spec("StyleEngine supports :has selector functions including child combinators") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div");
    auto* direct_card = box.create("section", "direct");
    auto* nested_card = box.create("section", "nested");
    auto* empty_card = box.create("section", "empty");
    auto* direct_icon = box.create("span", "direct-icon");
    auto* nested_body = box.create("div", "nested-body");
    auto* nested_icon = box.create("span", "nested-icon");

    direct_card->add_class("card");
    nested_card->add_class("card");
    empty_card->add_class("card");
    direct_icon->add_class("icon");
    nested_icon->add_class("icon");
    direct_icon->set_attribute("data-slot", "icon");
    nested_icon->set_attribute("data-slot", "icon");

    root->append(direct_card);
    root->append(nested_card);
    root->append(empty_card);
    direct_card->append(direct_icon);
    nested_card->append(nested_body);
    nested_body->append(nested_icon);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({cls("card")}).set({
          {"width", "40px"},
          {"height", "10px"},
          {"color", "#111111"},
      });
      layer.rule({cls("card").with_has({cls("icon")}, false)}).set("width", "80px");
      layer.rule({cls("card").with_has({cls("icon")}, true)}).set("height", "20px");
      layer.rule({cls("card").with_has({attr("data-slot", "icon")}, false)}).set("color", "#224466");
      return layer;
    }()));
    box.update();

    check(approx_eq(direct_card->computed_style().width, 80.0f, 0.0));
    check(approx_eq(nested_card->computed_style().width, 80.0f, 0.0));
    check(approx_eq(empty_card->computed_style().width, 40.0f, 0.0));

    check(approx_eq(direct_card->computed_style().height, 20.0f, 0.0));
    check(approx_eq(nested_card->computed_style().height, 10.0f, 0.0));
    check(approx_eq(empty_card->computed_style().height, 10.0f, 0.0));

    require_color(direct_card->computed_style().text_color, 0x22 / 255.0f,
                  0x44 / 255.0f, 0x66 / 255.0f);
    require_color(nested_card->computed_style().text_color, 0x22 / 255.0f,
                  0x44 / 255.0f, 0x66 / 255.0f);
    require_color(empty_card->computed_style().text_color, 0x11 / 255.0f,
                  0x11 / 255.0f, 0x11 / 255.0f);
  }
}

spec("StyleEngine supports placeholder pseudo element and placeholder-shown") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div");
    auto* input_elem = box.create_widget<InputWidget>("input", "search", "Search");
    auto* textarea_elem =
        box.create_widget<TextAreaWidget>("textarea", "notes", "", "Write here");
    input_elem->add_class("field");
    textarea_elem->add_class("field");
    root->append(input_elem);
    root->append(textarea_elem);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({cls("field")}).set({
          {"width", "40px"},
          {"height", "20px"},
      });
      layer.rule({cls("field").state("placeholder-shown")}).set("width", "90px");
      layer.rule({cls("field").pseudo("placeholder")}).set("color", "#778899");
      return layer;
    }()));
    box.update();

    check(approx_eq(input_elem->computed_style().width, 90.0f, 0.0));
    check(approx_eq(textarea_elem->computed_style().width, 90.0f, 0.0));
    require_color(input_elem->computed_style().placeholder_color.value(),
                  0x77 / 255.f, 0x88 / 255.f, 0x99 / 255.f);
    require_color(textarea_elem->computed_style().placeholder_color.value(),
                  0x77 / 255.f, 0x88 / 255.f, 0x99 / 255.f);
    check(input_elem->computed_style().get_variable(Symbol("--placeholder-color")).empty());

    static_cast<InputWidget*>(input_elem->widget)->set_text("abc");
    static_cast<TextAreaWidget*>(textarea_elem->widget)->set_text("body");
    box.update();

    check(approx_eq(input_elem->computed_style().width, 40.0f, 0.0));
    check(approx_eq(textarea_elem->computed_style().width, 40.0f, 0.0));
  }
}

spec("StyleEngine supports selection pseudo element computed colors") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div");
    auto* input_elem = box.create_widget<InputWidget>("input", "search", "Search");
    auto* textarea_elem =
        box.create_widget<TextAreaWidget>("textarea", "notes", "", "Write here");
    input_elem->add_class("field");
    textarea_elem->add_class("field");
    root->append(input_elem);
    root->append(textarea_elem);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("search")}).set({
          {"--sel-fg", "#f8fafc"},
          {"--sel-bg", "#334455"},
      });
      layer.rule({id("notes")}).set({
          {"--sel-fg", "#f8fafc"},
          {"--sel-bg", "#334455"},
      });
      layer.rule({cls("field").pseudo("selection")}).set({
          {"color", "var(--sel-fg)"},
          {"background-color", "var(--sel-bg)"},
      });
      return layer;
    }()));
    box.update();

    require_color(input_elem->computed_style().selection_color.value(),
                  0xf8 / 255.f, 0xfa / 255.f, 0xfc / 255.f);
    require_color(input_elem->computed_style().selection_background_color.value(),
                  0x33 / 255.f, 0x44 / 255.f, 0x55 / 255.f);
    require_color(textarea_elem->computed_style().selection_color.value(),
                  0xf8 / 255.f, 0xfa / 255.f, 0xfc / 255.f);
    require_color(textarea_elem->computed_style().selection_background_color.value(),
                  0x33 / 255.f, 0x44 / 255.f, 0x55 / 255.f);
    check(input_elem->computed_style().get_variable(Symbol("--selection-color")).empty());
    check(input_elem->computed_style().get_variable(Symbol("--selection-bg")).empty());
  }
}

spec("StyleEngine remaps before and after pseudo elements into host variables") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div");
    auto* badge = box.create("div", "badge");
    badge->add_class("badge");
    auto* label = box.create("span");
    badge->append(label);
    root->append(badge);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({cls("badge")}).set("--theme-accent", "green");
      layer.rule({cls("badge").pseudo("before")}).set({
          {"content", "\"NEW\""},
          {"color", "#ffffff"},
          {"background-color", "#112233"},
          {"border", "2px solid #445566"},
          {"border-radius", "6px"},
          {"opacity", "0.5"},
          {"inset", "2px 8px 4px 4px"},
          {"width", "30px"},
          {"height", "14px"},
          {"left", "4px"},
          {"top", "2px"},
          {"font-size", "10px"},
      });
      layer.rule({cls("badge").pseudo("after")}).set({
          {"content", "\"!\""},
          {"color", "#223344"},
          {"right", "3px"},
          {"bottom", "1px"},
      });
      return layer;
    }()));
    box.update();

    check(badge->computed_style().before_pseudo.has_value());
    check(badge->computed_style().after_pseudo.has_value());
    if (badge->computed_style().before_pseudo) {
      const auto& before = *badge->computed_style().before_pseudo;
      check(before.has_content);
      check(before.content == "NEW");
      check(before.width == "30px");
      check(before.left == "4px");
      check(before.border_width == "2px");
      check(before.border_radius == "6px");
      check(before.opacity == "0.5");
      check(before.inset == "2px 8px 4px 4px");
      check(before.font_size == "10px");
      check(before.background_color.has_value());
      if (before.background_color) {
        require_color(*before.background_color, 0x11 / 255.0f, 0x22 / 255.0f,
                      0x33 / 255.0f);
      }
      check(before.border_color.has_value());
      if (before.border_color) {
        require_color(*before.border_color, 0x44 / 255.0f, 0x55 / 255.0f,
                      0x66 / 255.0f);
      }
    }
    if (badge->computed_style().after_pseudo) {
      const auto& after = *badge->computed_style().after_pseudo;
      check(after.has_content);
      check(after.content == "!");
      check(after.right == "3px");
      check(after.bottom == "1px");
    }
    check(badge->computed_style().get_variable(Symbol("--before-content")).empty());
    check(badge->computed_style().get_variable(Symbol("--after-content")).empty());
    check(!label->computed_style().before_pseudo.has_value());
    check(!label->computed_style().after_pseudo.has_value());
    check(label->computed_style().get_variable(Symbol("--before-content")).empty());
    check(label->computed_style().get_variable(Symbol("--before-background-color")).empty());
    check(label->computed_style().get_variable(Symbol("--after-content")).empty());
    check(label->computed_style().get_variable(Symbol("--theme-accent")) == "green");
  }
}

spec("StyleEngine applies viewport media queries and recomputes on resize") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div");
    auto* panel = box.create("section", "panel");
    panel->add_class("panel");
    root->append(panel);
    box.set_root(root);
    box.set_viewport(480.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({cls("panel")}).set({
          {"width", "40px"},
          {"height", "10px"},
          {"color", "#112233"},
      });
      layer.rule({cls("panel")}).max_width(512.0f).set("height", "18px");
      layer.rule({cls("panel")}).min_width(640.0f).set({
          {"width", "120px"},
          {"color", "#445566"},
      });
      layer.rule({cls("panel")}).min_height(480.0f).set({
          {"width", "120px"},
          {"color", "#445566"},
      });
      return layer;
    }()));
    box.update();

    check(approx_eq(panel->computed_style().width, 40.0f, 0.0));
    check(approx_eq(panel->computed_style().height, 18.0f, 0.0));
    require_color(panel->computed_style().text_color, 0x11 / 255.0f, 0x22 / 255.0f,
                  0x33 / 255.0f);

    box.set_viewport(800.0f, 200.0f);
    box.update();

    check(approx_eq(panel->computed_style().width, 120.0f, 0.0));
    check(approx_eq(panel->computed_style().height, 10.0f, 0.0));
    require_color(panel->computed_style().text_color, 0x44 / 255.0f, 0x55 / 255.0f,
                  0x66 / 255.0f);

    box.set_viewport(480.0f, 200.0f);
    box.update();

    check(approx_eq(panel->computed_style().width, 40.0f, 0.0));
    check(approx_eq(panel->computed_style().height, 18.0f, 0.0));
    require_color(panel->computed_style().text_color, 0x11 / 255.0f, 0x22 / 255.0f,
                  0x33 / 255.0f);
  }
}

spec("StyleEngine applies orientation media queries and recomputes on rotate") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* panel = box.create("section", "panel");
    root->append(panel);
    box.set_root(root);
    box.set_viewport(320.0f, 640.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("panel")}).set({
          {"width", "40px"},
          {"height", "20px"},
      });
      layer.rule({id("panel")}).orientation("portrait").set("width", "80px");
      layer.rule({id("panel")}).orientation("landscape").set("height", "60px");
      return layer;
    }()));
    box.update();

    check(approx_eq(panel->computed_style().width, 80.0f, 0.0));
    check(approx_eq(panel->computed_style().height, 20.0f, 0.0));

    box.set_viewport(640.0f, 320.0f);
    box.update();

    check(approx_eq(panel->computed_style().width, 40.0f, 0.0));
    check(approx_eq(panel->computed_style().height, 60.0f, 0.0));
  }
}

spec("StyleEngine applies aspect-ratio media queries and recomputes on resize") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* panel = box.create("section", "panel");
    root->append(panel);
    box.set_root(root);
    box.set_viewport(300.0f, 300.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("panel")}).set({
          {"width", "40px"},
          {"height", "20px"},
      });
      layer.rule({id("panel")}).min_aspect_ratio(1.3333333333333333f).set("width", "90px");
      layer.rule({id("panel")}).max_aspect_ratio(1.0f).set("height", "70px");
      return layer;
    }()));
    box.update();

    check(approx_eq(panel->computed_style().width, 40.0f, 0.0));
    check(approx_eq(panel->computed_style().height, 70.0f, 0.0));

    box.set_viewport(800.0f, 400.0f);
    box.update();

    check(approx_eq(panel->computed_style().width, 90.0f, 0.0));
    check(approx_eq(panel->computed_style().height, 20.0f, 0.0));
  }
}

spec("StyleEngine applies modern range media queries and recomputes on resize") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div");
    auto* panel = box.create("section", "panel");
    root->append(panel);
    box.set_root(root);
    box.set_viewport(640.0f, 360.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("panel")}).set({
          {"width", "24px"},
          {"height", "18px"},
          {"opacity", "1.0"},
      });
      layer.rule({id("panel")}).min_width(640.0f).set("width", "72px");
      layer.rule({id("panel")}).height_below(400.0f).set("height", "44px");
      layer.rule({id("panel")}).aspect_ratio_above(1.0f).aspect_ratio_below(2.0f).set("opacity", "0.5");
      return layer;
    }()));
    box.update();

    check(approx_eq(panel->computed_style().width, 72.0f, 0.0));
    check(approx_eq(panel->computed_style().height, 44.0f, 0.0));
    check(approx_eq(panel->computed_style().opacity, 0.5f, 0.001f));

    box.set_viewport(500.0f, 500.0f);
    box.update();

    check(approx_eq(panel->computed_style().width, 24.0f, 0.0));
    check(approx_eq(panel->computed_style().height, 18.0f, 0.0));
    check(approx_eq(panel->computed_style().opacity, 1.0f, 0.001f));
  }
}

spec("StyleEngine applies environment media queries using stable defaults") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div");
    auto* panel = box.create("section", "panel");
    root->append(panel);
    box.set_root(root);
    box.set_viewport(640.0f, 360.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("panel")}).set({
          {"width", "40px"},
          {"height", "20px"},
          {"color", "#111111"},
      });
      layer.rule({id("panel")}).reduce_motion(true).set("width", "80px");
      layer.rule({id("panel")}).reduce_motion(false).set("height", "60px");
      layer.rule({id("panel")}).dark(true).set("color", "#222222");
      layer.rule({id("panel")}).dark(false).set("color", "#334455");
      return layer;
    }()));
    box.update();

    check(approx_eq(panel->computed_style().width, 40.0f, 0.0));
    check(approx_eq(panel->computed_style().height, 60.0f, 0.0));
    require_color(panel->computed_style().text_color, 0x33 / 255.0f, 0x44 / 255.0f,
                  0x55 / 255.0f);
  }
}

spec("StyleEngine recomputes hover pointer and accessibility media queries") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div");
    auto* panel = box.create("section", "panel");
    root->append(panel);
    box.set_root(root);
    box.set_viewport(640.0f, 360.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("panel")}).set({
          {"width", "40px"},
          {"height", "20px"},
          {"color", "#111111"},
          {"background-color", "#010203"},
          {"outline-width", "1px"},
      });
      layer.rule({id("panel")}).hover("hover").set("width", "60px");
      layer.rule({id("panel")}).pointer("fine").set("height", "30px");
      layer.rule({id("panel")}).any_hover("hover").set("outline-width", "2px");
      layer.rule({id("panel")}).any_pointer("fine").set("color", "#223344");
      layer.rule({id("panel")}).prefers_contrast("no-preference").set("background-color", "#334455");
      layer.rule({id("panel")}).forced_colors("active").set("background-color", "#778899");
      layer.rule({id("panel")}).hover("none").any_hover("none").pointer("coarse").any_pointer("coarse").prefers_contrast("more").forced_colors("active").set({
          {"width", "72px"},
          {"height", "48px"},
          {"outline-width", "4px"},
          {"color", "#aabbcc"},
          {"background-color", "#8899aa"},
      });
      return layer;
    }()));
    box.update();

    check(approx_eq(panel->computed_style().width, 60.0f, 0.0));
    check(approx_eq(panel->computed_style().height, 30.0f, 0.0));
    check(approx_eq(panel->computed_style().outline_width, 2.0f, 0.0));
    require_color(panel->computed_style().text_color, 0x22 / 255.0f, 0x33 / 255.0f,
                  0x44 / 255.0f);
    require_color(panel->computed_style().background_color, 0x33 / 255.0f,
                  0x44 / 255.0f, 0x55 / 255.0f);

    MediaEnvironment env;
    env.hover_available = false;
    env.any_hover_available = false;
    env.pointer_precision = PointerPrecision::Coarse;
    env.any_pointer_precision = PointerPrecision::Coarse;
    env.contrast_preference = ContrastPreference::More;
    env.forced_colors_active = true;
    box.set_media_environment(env);
    box.update();

    check(approx_eq(panel->computed_style().width, 72.0f, 0.0));
    check(approx_eq(panel->computed_style().height, 48.0f, 0.0));
    check(approx_eq(panel->computed_style().outline_width, 4.0f, 0.0));
    require_color(panel->computed_style().text_color, 0xaa / 255.0f, 0xbb / 255.0f,
                  0xcc / 255.0f);
    require_color(panel->computed_style().background_color, 0x88 / 255.0f,
                  0x99 / 255.0f, 0xaa / 255.0f);
  }
}

spec("Container queries after paint-only updates") {
  it("discovers a new container and follows subsequent width changes") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* host = box.create("section", "host");
    auto* card = box.create("div", "card");
    root->append(host);
    host->append(card);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);
    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("host")}).set("width", "120px");
      layer.rule({id("host").cls("enabled")}).set("container-type", "inline-size");
      layer.rule({id("host").cls("narrow")}).set("width", "60px");
      layer.rule({id("card")}).set({
          {"width", "24px"},
          {"height", "12px"},
      });
      layer.rule({id("card")}).container_min_width(100.0f).set("width", "72px");
      return layer;
    }()));
    box.update();
    box.invalidate();
    box.update();
    check(approx_eq(card->computed_style().width, 24.0f, 0.01f));

    host->add_class("enabled");
    box.update();
    check(approx_eq(card->computed_style().width, 72.0f, 0.01f));
    host->add_class("narrow");
    box.update();
    check(approx_eq(card->computed_style().width, 24.0f, 0.01f));
    host->remove_class("narrow");
    box.update();
    check(approx_eq(card->computed_style().width, 72.0f, 0.01f));
    host->remove_class("enabled");
    box.update();
    check(approx_eq(card->computed_style().width, 24.0f, 0.01f));
  }
}

spec("StyleEngine applies inline-size container min-width queries") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* container = box.create("section", "container");
    auto* card = box.create("div", "card");
    root->append(container);
    container->append(card);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"display", "flex"},
          {"flex-direction", "column"},
          {"align-items", "start"},
      });
      layer.rule({id("container")}).set({
          {"container-type", "inline-size"},
          {"width", "120px"},
      });
      layer.rule({id("card")}).set({
          {"width", "24px"},
          {"height", "12px"},
          {"color", "#111111"},
      });
      layer.rule({id("card")}).container_min_width(100.0f).set({
          {"width", "72px"},
          {"color", "#223344"},
      });
      return layer;
    }()));
    box.update();

    check(approx_eq(container->layout_width(), 120.0f, 0.1f));
    check(approx_eq(card->computed_style().width, 72.0f, 0.0));
    require_color(card->computed_style().text_color, 0x22 / 255.0f, 0x33 / 255.0f,
                  0x44 / 255.0f);
  }
}

spec("StyleEngine applies inline-size container max-width queries") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* container = box.create("section", "container");
    auto* card = box.create("div", "card");
    root->append(container);
    container->append(card);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"display", "flex"},
          {"flex-direction", "column"},
          {"align-items", "start"},
      });
      layer.rule({id("container")}).set({
          {"container-type", "inline-size"},
          {"width", "80px"},
      });
      layer.rule({id("card")}).set({
          {"width", "60px"},
          {"height", "16px"},
          {"background-color", "#111111"},
      });
      layer.rule({id("card")}).container_max_width(90.0f).set({
          {"width", "36px"},
          {"background-color", "#445566"},
      });
      return layer;
    }()));
    box.update();

    check(approx_eq(container->layout_width(), 80.0f, 0.1f));
    check(approx_eq(card->computed_style().width, 36.0f, 0.0));
    require_color(card->computed_style().background_color, 0x44 / 255.0f,
                  0x55 / 255.0f, 0x66 / 255.0f);
  }
}

spec("StyleEngine applies named container queries") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* sidebar = box.create("aside", "sidebar");
    auto* content = box.create("main", "content");
    auto* sidebar_card = box.create("div", "sidebar_card");
    auto* content_card = box.create("div", "content_card");
    sidebar_card->add_class("card");
    content_card->add_class("card");
    root->append(sidebar);
    root->append(content);
    sidebar->append(sidebar_card);
    content->append(content_card);
    box.set_root(root);
    box.set_viewport(480.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"display", "flex"},
          {"flex-direction", "row"},
          {"align-items", "start"},
          {"gap", "20px"},
      });
      layer.rule({id("sidebar")}).set({
          {"container-type", "inline-size"},
          {"container-name", "sidebar"},
          {"width", "140px"},
      });
      layer.rule({id("content")}).set({
          {"container-type", "inline-size"},
          {"container-name", "content"},
          {"width", "140px"},
      });
      layer.rule({cls("card")}).set({
          {"width", "24px"},
          {"color", "#111111"},
      });
      layer.rule({cls("card")}).container_min_width(100.0f, "sidebar").set({
          {"width", "88px"},
          {"color", "#557799"},
      });
      return layer;
    }()));
    box.update();

    check(approx_eq(sidebar_card->computed_style().width, 88.0f, 0.0));
    require_color(sidebar_card->computed_style().text_color, 0x55 / 255.0f,
                  0x77 / 255.0f, 0x99 / 255.0f);
    check(approx_eq(content_card->computed_style().width, 24.0f, 0.0));
    require_color(content_card->computed_style().text_color, 0x11 / 255.0f,
                  0x11 / 255.0f, 0x11 / 255.0f);
  }
}

spec("StyleEngine recomputes container queries after container resize on update") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* container = box.create("section", "container");
    auto* card = box.create("div", "card");
    container->add_class("wide");
    root->append(container);
    container->append(card);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"display", "flex"},
          {"flex-direction", "column"},
          {"align-items", "start"},
      });
      layer.rule({id("container")}).set("container-type", "inline-size");
      layer.rule({id("container").cls("wide")}).set("width", "140px");
      layer.rule({id("container").cls("narrow")}).set("width", "60px");
      layer.rule({id("card")}).set({
          {"width", "20px"},
          {"color", "#111111"},
      });
      layer.rule({id("card")}).container_min_width(100.0f).set({
          {"width", "84px"},
          {"color", "#aa5500"},
      });
      return layer;
    }()));
    box.update();

    check(approx_eq(container->layout_width(), 140.0f, 0.1f));
    check(approx_eq(card->computed_style().width, 84.0f, 0.0));
    require_color(card->computed_style().text_color, 0xaa / 255.0f, 0x55 / 255.0f,
                  0x00 / 255.0f);

    container->remove_class("wide");
    container->add_class("narrow");

    check(approx_eq(card->computed_style().width, 84.0f, 0.0));
    require_color(card->computed_style().text_color, 0xaa / 255.0f, 0x55 / 255.0f,
                  0x00 / 255.0f);

    box.update();

    check(approx_eq(container->layout_width(), 60.0f, 0.1f));
    check(approx_eq(card->computed_style().width, 20.0f, 0.0));
    require_color(card->computed_style().text_color, 0x11 / 255.0f, 0x11 / 255.0f,
                  0x11 / 255.0f);
  }
}

spec("StyleEngine supports descendant and child combinators") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div");
    auto* card = box.create("section", "card");
    auto* icon = box.create("span", "icon");
    auto* body = box.create("div", "body");
    auto* cta = box.create("button", "cta");
    card->add_class("card");
    icon->add_class("icon");
    body->add_class("body");
    cta->add_class("cta");
    root->append(card);
    card->append(icon);
    card->append(body);
    body->append(cta);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({cls("card"), cls("cta")}).set("width", "70px");
      layer.rule({cls("card"), child_cls("icon")}).set("height", "12px");
      layer.rule({cls("card"), child_cls("body"), child_cls("cta")}).set("color", "#112233");
      return layer;
    }()));
    box.update();

    check(approx_eq(cta->computed_style().width, 70.0f, 0.0));
    check(approx_eq(icon->computed_style().height, 12.0f, 0.0));
    require_color(cta->computed_style().text_color, 0x11 / 255.0f, 0x22 / 255.0f,
                  0x33 / 255.0f);
  }
}

spec("selector invalidation follows installed style dependencies") {
  it("keeps ordinary changes local and handles sibling and ancestor predicates") {
    using namespace gUIkits::style;
    const auto content = gUIkits::layout::DirtyFlags::Content;
    Box box(nullptr);
    auto* root = box.create("div");
    auto* branch = box.create("div");
    auto* leaf = box.create("button");
    auto* other = box.create("div");
    root->add_class("page");
    other->add_class("other");
    branch->append(leaf);
    branch->append(other);
    root->append(branch);
    box.set_root(root);
    box.set_viewport(320, 200);
    StyleLayerSpec plain;
    plain.rule({cls("page"), cls("enabled")}).set("width", "51px");
    box.load_style_layer(plain);
    box.update();
    leaf->add_class("enabled");
    check(leaf->is_dirty(content));
    check(!branch->is_dirty(content) && !root->is_dirty(content));
    box.update();
    check(approx_eq(leaf->computed_style().width, 51.f, 0.001f));

    StyleLayerSpec peers;
    peers.rule({cls("enabled"), cls("other").with_via(StyleRelation::Previous)}).set("height", "45px");
    const auto id = box.load_style_layer(peers);
    box.update();
    check(approx_eq(other->computed_style().height, 45.f, 0.001f));
    leaf->remove_class("enabled");
    check(branch->is_dirty(content) && !root->is_dirty(content));
    box.update();
    check(approx_eq(other->computed_style().height, 0.f, 0.001f));

    StyleLayerSpec containers;
    containers.rule({cls("page").with_has({attr("data-status", "done")}, false)}).set("height", "80px");
    box.load_style_layer(containers, id);
    box.update();
    leaf->set_attribute("data-status", "done");
    check(root->is_dirty(content));
    box.update();
    check(approx_eq(root->computed_style().height, 80.f, 0.001f));
    check_true(box.remove_styles(id));
    box.update();
    leaf->remove_attribute("data-status");
    check(!branch->is_dirty(content) && !root->is_dirty(content));
  }
}

spec("StyleEngine supports sibling combinators") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div");
    auto* peer = box.create("button", "peer");
    auto* panel = box.create("div", "panel");
    auto* hint = box.create("div", "hint");
    auto* tail = box.create("div", "tail");
    peer->add_class("peer");
    panel->add_class("panel");
    hint->add_class("hint");
    tail->add_class("tail");
    root->append(peer);
    root->append(panel);
    root->append(hint);
    root->append(tail);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({cls("peer").state("focus"), cls("panel").with_via(StyleRelation::Previous)}).set("background-color", "#223344");
      layer.rule({cls("peer").state("focus"), cls("hint").with_via(StyleRelation::Sibling)}).set("width", "77px");
      layer.rule({cls("peer").state("focus"), cls("tail").with_via(StyleRelation::Sibling)}).set("height", "19px");
      return layer;
    }()));

    box.update();
    check(approx_eq(panel->computed_style().background_color.a, 0.0f, 0.001f));
    check(approx_eq(hint->computed_style().width, 0.0f, 0.0));
    check(approx_eq(tail->computed_style().height, 0.0f, 0.0));

    peer->set_focus(true);
    box.update();

    require_color(panel->computed_style().background_color, 0x22 / 255.0f, 0x33 / 255.0f,
                  0x44 / 255.0f);
    check(approx_eq(hint->computed_style().width, 77.0f, 0.0));
    check(approx_eq(tail->computed_style().height, 19.0f, 0.0));
  }
}

spec("StyleEngine supports structural pseudo classes") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div");
    auto* sequence = box.create("div", "sequence");
    auto* first_div = box.create("div", "first-div");
    auto* first_span = box.create("span", "first-span");
    auto* second_div = box.create("div", "second-div");
    auto* third_div = box.create("div", "third-div");
    auto* second_span = box.create("span", "second-span");
    auto* last_div = box.create("div", "last-div");
    auto* empties = box.create("div", "empties");
    auto* empty_box = box.create("div", "empty-box");
    auto* filled_box = box.create("div", "filled-box");
    auto* only_parent = box.create("div", "only-parent");
    auto* only = box.create("span", "only");

    first_div->add_class("seq-item");
    first_span->add_class("seq-item");
    second_div->add_class("seq-item");
    third_div->add_class("seq-item");
    second_span->add_class("seq-item");
    last_div->add_class("seq-item");
    filled_box->set_text("x");

    sequence->append(first_div);
    sequence->append(first_span);
    sequence->append(second_div);
    sequence->append(third_div);
    sequence->append(second_span);
    sequence->append(last_div);
    empties->append(empty_box);
    empties->append(filled_box);
    only_parent->append(only);

    root->append(sequence);
    root->append(empties);
    root->append(only_parent);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("sequence"), step().with_via(StyleRelation::Parent).state("first-child")}).set("width", "10px");
      layer.rule({id("sequence"), step().with_via(StyleRelation::Parent).state("last-child")}).set("width", "20px");
      layer.rule({id("sequence"), step().with_via(StyleRelation::Parent).with_nth_child("odd")}).set("height", "11px");
      layer.rule({id("sequence"), step().with_via(StyleRelation::Parent).with_nth_child("even")}).set("height", "22px");
      layer.rule({id("sequence"), step().with_via(StyleRelation::Parent).with_nth_child("4")}).set("background-color", "#112233");
      layer.rule({id("sequence"), child_tag("div").with_nth_of_type("odd")}).set("border-width", "3px");
      layer.rule({id("sequence"), child_tag("span").with_nth_of_type("even")}).set("color", "#445566");
      layer.rule({id("sequence"), child_tag("div").with_nth_of_type("2")}).set("width", "40px");
      layer.rule({id("sequence"), child_cls("seq-item").with_not({step().state("first-child")})}).set("opacity", "0.5");
      layer.rule({id("empty-box").state("empty")}).set("width", "13px");
      layer.rule({id("filled-box").state("empty")}).set("width", "99px");
      layer.rule({id("only-parent"), step().with_via(StyleRelation::Parent).state("only-child")}).set("height", "33px");
      return layer;
    }()));
    box.update();

    check(approx_eq(first_div->computed_style().width, 10.0f, 0.0));
    check(approx_eq(last_div->computed_style().width, 20.0f, 0.0));
    check(approx_eq(second_div->computed_style().width, 40.0f, 0.0));

    check(approx_eq(first_div->computed_style().height, 11.0f, 0.0));
    check(approx_eq(first_span->computed_style().height, 22.0f, 0.0));
    check(approx_eq(second_div->computed_style().height, 11.0f, 0.0));
    check(approx_eq(third_div->computed_style().height, 22.0f, 0.0));
    check(approx_eq(second_span->computed_style().height, 11.0f, 0.0));
    check(approx_eq(last_div->computed_style().height, 22.0f, 0.0));

    require_color(third_div->computed_style().background_color, 0x11 / 255.0f,
                  0x22 / 255.0f, 0x33 / 255.0f);
    check(approx_eq(first_div->computed_style().border_width[0], 3.0f, 0.0));
    check(approx_eq(third_div->computed_style().border_width[0], 3.0f, 0.0));
    check(approx_eq(second_div->computed_style().border_width[0], 0.0f, 0.0));
    require_color(second_span->computed_style().text_color, 0x44 / 255.0f, 0x55 / 255.0f,
                  0x66 / 255.0f);

    check(approx_eq(first_div->computed_style().opacity, 1.0f, 0.0));
    check(approx_eq(first_span->computed_style().opacity, 0.5f, 0.0));
    check(approx_eq(last_div->computed_style().opacity, 0.5f, 0.0));

    check(approx_eq(empty_box->computed_style().width, 13.0f, 0.0));
    check(approx_eq(filled_box->computed_style().width, 0.0f, 0.0));
    check(approx_eq(only->computed_style().height, 33.0f, 0.0));
  }
}

spec("StyleEngine honors source order for equal specificity rules") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div");
    auto* card = box.create("div", "card");
    card->add_class("panel");
    root->append(card);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({cls("panel")}).set({
          {"background-color", "#111111"},
          {"width", "10px"},
      });
      layer.rule({cls("panel")}).set({
          {"background-color", "#222222"},
          {"width", "30px"},
      });
      return layer;
    }()));
    box.update();

    require_color(card->computed_style().background_color, 0x22 / 255.0f, 0x22 / 255.0f,
                  0x22 / 255.0f);
    check(approx_eq(card->computed_style().width, 30.0f, 0.0));
    check(approx_eq(card->layout_width(), 30.0f, 0.0));
  }
}

spec("StyleEngine resolves variable fallbacks, nesting, and local overrides") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div");
    auto* card = box.create("div", "card");
    auto* chip = box.create("span", "chip");
    card->add_class("themed");
    chip->add_class("themed");
    chip->add_class("nested");
    root->append(card);
    root->append(chip);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({tag("div")}).set({
          {"--brand", "#112233"},
          {"--size", "12px"},
      });
      layer.rule({cls("themed")}).set({
          {"background-color", "var(--brand, #000000)"},
          {"width", "var(--size, 4px)"},
          {"color", "var(--missing, #445566)"},
      });
      layer.rule({cls("nested")}).set("border-color", "var(--also-missing, var(--brand, #000000))");
      layer.rule({id("card")}).set({
          {"--brand", "#778899"},
          {"--size", "24px"},
      });
      return layer;
    }()));
    box.update();

    require_color(card->computed_style().background_color, 0x77 / 255.0f, 0x88 / 255.0f,
                  0x99 / 255.0f);
    check(approx_eq(card->computed_style().width, 24.0f, 0.0));
    require_color(card->computed_style().text_color, 0x44 / 255.0f, 0x55 / 255.0f,
                  0x66 / 255.0f);

    require_color(chip->computed_style().background_color, 0x11 / 255.0f, 0x22 / 255.0f,
                  0x33 / 255.0f);
    check(approx_eq(chip->computed_style().width, 12.0f, 0.0));
    require_color(chip->computed_style().border_color, 0x11 / 255.0f, 0x22 / 255.0f,
                  0x33 / 255.0f);
  }
}

spec("StyleEngine resolves shadcn-style hsl and modern rgb color functions") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* surface = box.create("div", "surface");
    auto* accent = box.create("div", "accent");
    auto* chip = box.create("div", "chip");
    auto* destructive = box.create("div", "destructive");
    auto* muted = box.create("div", "muted");
    root->append(surface);
    root->append(accent);
    root->append(chip);
    root->append(destructive);
    root->append(muted);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"--background", "0 0% 100%"},
          {"--primary", "222.2 47.4% 11.2%"},
          {"--rgb-token", "10 20 30"},
          {"--destructive", "0.637 0.237 25.331"},
      });
      layer.rule({id("surface")}).set({
          {"background-color", "hsl(var(--background))"},
          {"color", "hsl(var(--primary) / 0.5)"},
      });
      layer.rule({id("accent")}).set("background-color", "hsla(120, 100%, 25%, 75%)");
      layer.rule({id("chip")}).set("color", "rgb(var(--rgb-token) / 50%)");
      layer.rule({id("destructive")}).set("background-color", "oklch(var(--destructive) / 80%)");
      layer.rule({id("muted")}).set("color", "oklch(98.5% 0 0)");
      return layer;
    }()));
    box.update();

    require_color(surface->computed_style().background_color, 1.0f, 1.0f, 1.0f);
    require_color(surface->computed_style().text_color, 0.0589f, 0.0904f, 0.1651f, 0.5f);
    require_color(accent->computed_style().background_color, 0.0f, 0.5f, 0.0f, 0.75f);
    require_color(chip->computed_style().text_color, 10.0f / 255.0f, 20.0f / 255.0f,
                  30.0f / 255.0f, 0.5f);
    require_color(destructive->computed_style().background_color, 0.9827f, 0.1718f,
                  0.2131f, 0.8f);
    require_color(muted->computed_style().text_color, 0.9803f, 0.9803f, 0.9803f);
  }
}

spec("StyleEngine resolves currentColor across shadcn effect properties") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* card = box.create("div", "card");
    root->append(card);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("card")}).set({
          {"border", "2px solid currentColor"},
          {"box-shadow", "0 2px 4px 0 currentColor"},
          {"color", "oklch(0.637 0.237 25.331)"},
          {"outline-color", "currentColor"},
          {"ring", "3px currentColor 1px"},
          {"scrollbar-color", "currentColor transparent"},
      });
      return layer;
    }()));
    box.update();

    require_color(card->computed_style().text_color, 0.9827f, 0.1718f, 0.2131f);
    require_color(card->computed_style().border_color, 0.9827f, 0.1718f, 0.2131f);
    require_color(card->computed_style().outline_color, 0.9827f, 0.1718f, 0.2131f);
    require_color(card->computed_style().ring_color, 0.9827f, 0.1718f, 0.2131f);
    check(card->computed_style().has_shadow);
    require_color(card->computed_style().shadow.color, 0.9827f, 0.1718f, 0.2131f);
    require_color(card->computed_style().scrollbar_thumb_color.value(),
                  0.9827f, 0.1718f, 0.2131f);
    require_color(card->computed_style().scrollbar_track_color.value(),
                  0.0f, 0.0f, 0.0f, 0.0f);
    check(card->computed_style().get_variable(Symbol("--scrollbar-thumb")).empty());
    check(card->computed_style().get_variable(Symbol("--scrollbar-bg")).empty());
  }
}

spec("StyleEngine resolves modern shadcn color functions") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* card = box.create("div", "card");
    root->append(card);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("card")}).set({
          {"background-color", "color-mix(in srgb, #000000 25%, #ffffff)"},
          {"color", "light-dark(#112233, #ffffff)"},
          {"border-color", "color-mix(in oklab, transparent 50%, #336699)"},
      });
      return layer;
    }()));
    box.update();

    require_color(card->computed_style().background_color, 0.75f, 0.75f, 0.75f);
    require_color(card->computed_style().text_color,
                  0x11 / 255.0f,
                  0x22 / 255.0f,
                  0x33 / 255.0f);
    require_color(card->computed_style().border_color,
                  0x33 / 255.0f * 0.5f,
                  0x66 / 255.0f * 0.5f,
                  0x99 / 255.0f * 0.5f,
                  0.5f);
  }
}

spec("ComputedStyle parses raw CSS color custom properties") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* card = box.create("div", "card");
    root->append(card);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("card")}).set({
          {"--brand-surface", "rgba(15, 23, 42, 0.9)"},
          {"--brand-token", "oklch(0.62 0.18 252)"},
          {"color", "oklch(0.62 0.18 252)"},
      });
      return layer;
    }()));
    box.update();

    require_color(card->computed_style().get_variable_color(Symbol("--brand-surface"),
                                                           Color{}),
                  15.0f / 255.0f, 23.0f / 255.0f, 42.0f / 255.0f, 0.9f);
    require_color(card->computed_style().get_variable_color(Symbol("--brand-token"),
                                                           Color{}),
                  card->computed_style().text_color.r,
                  card->computed_style().text_color.g,
                  card->computed_style().text_color.b,
                  card->computed_style().text_color.a);
  }
}

spec("StyleEngine resolves CSS math functions for shadcn radius tokens") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* card = box.create("div", "card");
    root->append(card);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set("--radius", "0.5rem");
      layer.rule({id("card")}).set({
          {"border-radius", "calc(var(--radius) * 0.8)"},
          {"margin", "max(2px, 0.25rem)"},
          {"padding", "clamp(4px, 0.75rem, 20px)"},
          {"width", "min(80px, 10rem)"},
      });
      return layer;
    }()));
    box.update();

    check(approx_eq(card->computed_style().border_radius[0], 6.4f, 0.001f));
    check(approx_eq(card->computed_style().margin[0], 4.0f, 0.001f));
    check(approx_eq(card->computed_style().padding[0], 12.0f, 0.001f));
    check(approx_eq(card->computed_style().width, 80.0f, 0.001f));
  }
}

spec("StyleEngine parses physical and logical corner radius longhands") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* card = box.create("div", "card");
    root->append(card);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("card")}).set({
          {"border-radius", "2px"},
          {"border-top-left-radius", "4px"},
          {"border-top-right-radius", "6px"},
          {"border-end-end-radius", "8px"},
          {"border-end-start-radius", "10px"},
      });
      return layer;
    }()));
    box.update();

    check(approx_eq(card->computed_style().border_radius[0], 4.0f, 0.001f));
    check(approx_eq(card->computed_style().border_radius[1], 6.0f, 0.001f));
    check(approx_eq(card->computed_style().border_radius[2], 8.0f, 0.001f));
    check(approx_eq(card->computed_style().border_radius[3], 10.0f, 0.001f));
  }
}

spec("StyleEngine applies CSS math functions to layout constraints") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* panel = box.create("div", "panel");
    root->append(panel);
    box.set_root(root);
    box.set_viewport(360.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"display", "flex"},
          {"flex-direction", "column"},
          {"width", "320px"},
          {"height", "160px"},
      });
      layer.rule({id("panel")}).set({
          {"width", "300px"},
          {"height", "10px"},
          {"max-width", "calc(50% - 20px)"},
          {"min-height", "max(20px, 2rem)"},
      });
      return layer;
    }()));
    box.update();

    check(approx_eq(panel->layout_width(), 140.0f, 0.001f));
    check(approx_eq(panel->layout_height(), 32.0f, 0.001f));
  }
}

spec("StyleEngine applies CSS math functions to grid tracks and gaps") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* first = box.create("div", "first");
    auto* second = box.create("div", "second");
    root->append(first);
    root->append(second);
    box.set_root(root);
    box.set_viewport(360.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"display", "grid"},
          {"width", "320px"},
          {"height", "120px"},
          {"column-gap", "calc(4px + 6px)"},
          {"grid-template-columns", "minmax(calc(2rem + 8px), 1fr) clamp(60px, 25%, 100px)"},
      });
      layer.rule({
          {id("first")},
          {id("second")}
      }).set("height", "20px");
      return layer;
    }()));
    box.update();

    check(approx_eq(first->x(), 0.0f, 0.001f));
    check(approx_eq(first->layout_width(), 230.0f, 0.001f));
    check(approx_eq(second->x(), 240.0f, 0.001f));
    check(approx_eq(second->layout_width(), 80.0f, 0.001f));
  }
}

spec("StyleEngine resolves viewport units across style and layout") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* panel = box.create("div", "panel");
    root->append(panel);
    box.set_root(root);
    box.set_viewport(400.0f, 300.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"display", "flex"},
          {"flex-direction", "column"},
          {"width", "100vw"},
          {"height", "100dvh"},
          {"padding", "5vw 10vh"},
      });
      layer.rule({id("panel")}).set({
          {"width", "80vw"},
          {"height", "10px"},
          {"max-width", "50dvw"},
          {"min-height", "20svh"},
          {"margin-left", "10vw"},
      });
      return layer;
    }()));
    box.update();

    check(approx_eq(root->computed_style().width, 400.0f, 0.001f));
    check(approx_eq(root->computed_style().height, 300.0f, 0.001f));
    check(approx_eq(root->computed_style().padding[0], 20.0f, 0.001f));
    check(approx_eq(root->computed_style().padding[1], 30.0f, 0.001f));
    check(approx_eq(panel->computed_style().margin[3], 40.0f, 0.001f));
    check(approx_eq(panel->layout_width(), 200.0f, 0.001f));
    check(approx_eq(panel->layout_height(), 60.0f, 0.001f));
  }
}

spec("StyleEngine maps logical spacing and inset properties to physical axes") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* panel = box.create("div", "panel");
    root->append(panel);
    box.set_root(root);
    box.set_viewport(360.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("panel")}).set({
          {"position", "absolute"},
          {"padding-inline", "2px 6px"},
          {"padding-block", "4px 8px"},
          {"margin-inline-start", "10px"},
          {"margin-inline-end", "14px"},
          {"margin-block", "3px 9px"},
          {"inset-inline", "5px 15px"},
          {"inset-block-start", "7px"},
          {"inset-block-end", "11px"},
      });
      return layer;
    }()));
    box.update();

    check(approx_eq(panel->computed_style().padding[0], 4.0f, 0.001f));
    check(approx_eq(panel->computed_style().padding[1], 6.0f, 0.001f));
    check(approx_eq(panel->computed_style().padding[2], 8.0f, 0.001f));
    check(approx_eq(panel->computed_style().padding[3], 2.0f, 0.001f));
    check(approx_eq(panel->computed_style().margin[0], 3.0f, 0.001f));
    check(approx_eq(panel->computed_style().margin[1], 14.0f, 0.001f));
    check(approx_eq(panel->computed_style().margin[2], 9.0f, 0.001f));
    check(approx_eq(panel->computed_style().margin[3], 10.0f, 0.001f));
    check(approx_eq(panel->computed_style().left, 5.0f, 0.001f));
    check(approx_eq(panel->computed_style().right, 15.0f, 0.001f));
    check(approx_eq(panel->computed_style().top, 7.0f, 0.001f));
    check(approx_eq(panel->computed_style().bottom, 11.0f, 0.001f));
  }
}

spec("StyleEngine maps logical properties using rtl direction") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* panel = box.create("div", "panel");
    root->append(panel);
    box.set_root(root);
    box.set_viewport(360.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("panel")}).set({
          {"direction", "rtl"},
          {"position", "absolute"},
          {"padding-inline", "2px 6px"},
          {"margin-inline-start", "10px"},
          {"margin-inline-end", "14px"},
          {"inset-inline", "5px 15px"},
          {"border-inline-start", "3px solid #112233"},
          {"border-inline-end", "7px solid #445566"},
          {"border-start-start-radius", "9px"},
          {"border-end-end-radius", "13px"},
          {"text-align", "start"},
      });
      return layer;
    }()));
    box.update();

    check(panel->computed_style().direction == Direction::Rtl);
    check(panel->computed_style().text_align == TextAlign::Start);
    check(approx_eq(panel->computed_style().padding[1], 2.0f, 0.001f));
    check(approx_eq(panel->computed_style().padding[3], 6.0f, 0.001f));
    check(approx_eq(panel->computed_style().margin[1], 10.0f, 0.001f));
    check(approx_eq(panel->computed_style().margin[3], 14.0f, 0.001f));
    check(approx_eq(panel->computed_style().right, 5.0f, 0.001f));
    check(approx_eq(panel->computed_style().left, 15.0f, 0.001f));
    check(approx_eq(panel->computed_style().border_width[1], 3.0f, 0.001f));
    check(approx_eq(panel->computed_style().border_width[3], 7.0f, 0.001f));
    check(panel->computed_style().border_style[1] == BorderStyle::Solid);
    check(panel->computed_style().border_style[3] == BorderStyle::Solid);
    check(approx_eq(panel->computed_style().border_radius[1], 9.0f, 0.001f));
    check(approx_eq(panel->computed_style().border_radius[3], 13.0f, 0.001f));
  }
}

spec("StyleEngine recomputes pseudo baselines across hover and active") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div");
    auto* button = box.create("button", "submit");
    button->add_class("btn");
    root->append(button);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({cls("btn")}).set({
          {"background-color", "#111111"},
          {"width", "40px"},
          {"height", "20px"},
      });
      layer.rule({cls("btn").state("hover")}).set({
          {"background-color", "#222222"},
          {"width", "80px"},
      });
      layer.rule({cls("btn").state("active")}).set({
          {"background-color", "#333333"},
          {"height", "30px"},
      });
      return layer;
    }()));
    box.update();

    require_color(button->computed_style().background_color, 0x11 / 255.0f,
                  0x11 / 255.0f, 0x11 / 255.0f);
    check(approx_eq(button->computed_style().width, 40.0f, 0.0));
    check(approx_eq(button->computed_style().height, 20.0f, 0.0));

    button->set_hover(true);
    box.update();
    require_color(button->computed_style().background_color, 0x22 / 255.0f,
                  0x22 / 255.0f, 0x22 / 255.0f);
    check(approx_eq(button->computed_style().width, 80.0f, 0.0));
    check(approx_eq(button->computed_style().height, 20.0f, 0.0));

    button->set_active(true);
    box.update();
    require_color(button->computed_style().background_color, 0x33 / 255.0f,
                  0x33 / 255.0f, 0x33 / 255.0f);
    check(approx_eq(button->computed_style().width, 80.0f, 0.0));
    check(approx_eq(button->computed_style().height, 30.0f, 0.0));

    button->set_hover(false);
    box.update();
    require_color(button->computed_style().background_color, 0x33 / 255.0f,
                  0x33 / 255.0f, 0x33 / 255.0f);
    check(approx_eq(button->computed_style().width, 40.0f, 0.0));
    check(approx_eq(button->computed_style().height, 30.0f, 0.0));

    button->set_active(false);
    box.update();
    require_color(button->computed_style().background_color, 0x11 / 255.0f,
                  0x11 / 255.0f, 0x11 / 255.0f);
    check(approx_eq(button->computed_style().width, 40.0f, 0.0));
    check(approx_eq(button->computed_style().height, 20.0f, 0.0));
  }
}

spec("StyleEngine recomputes pseudo baselines across focus") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div");
    auto* input = box.create("input", "search");
    input->add_class("field");
    root->append(input);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({cls("field")}).set({
          {"border-width", "1px"},
          {"width", "120px"},
      });
      layer.rule({cls("field").state("focus")}).set({
          {"border-width", "3px"},
          {"width", "140px"},
      });
      return layer;
    }()));
    box.update();

    check(approx_eq(input->computed_style().border_width[0], 1.0f, 0.0));
    check(approx_eq(input->computed_style().width, 120.0f, 0.0));

    input->set_focus(true);
    box.update();
    check(approx_eq(input->computed_style().border_width[0], 3.0f, 0.0));
    check(approx_eq(input->computed_style().width, 140.0f, 0.0));

    input->set_focus(false);
    box.update();
    check(approx_eq(input->computed_style().border_width[0], 1.0f, 0.0));
    check(approx_eq(input->computed_style().width, 120.0f, 0.0));
  }
}

spec("StyleEngine matches focus-within on focused descendants") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div");
    auto* wrapper = box.create("div", "wrapper");
    auto* input = box.create("input", "search");
    wrapper->add_class("field-wrap");
    input->add_class("field");
    root->append(wrapper);
    wrapper->append(input);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({cls("field-wrap")}).set({
          {"border-width", "1px"},
          {"width", "100px"},
      });
      layer.rule({cls("field-wrap").state("focus-within")}).set({
          {"border-width", "4px"},
          {"width", "140px"},
      });
      return layer;
    }()));
    box.update();

    check(approx_eq(wrapper->computed_style().border_width[0], 1.0f, 0.0));
    check(approx_eq(wrapper->computed_style().width, 100.0f, 0.0));

    box.set_focus(input);
    box.update();
    check(approx_eq(wrapper->computed_style().border_width[0], 4.0f, 0.0));
    check(approx_eq(wrapper->computed_style().width, 140.0f, 0.0));

    box.set_focus(nullptr);
    box.update();
    check(approx_eq(wrapper->computed_style().border_width[0], 1.0f, 0.0));
    check(approx_eq(wrapper->computed_style().width, 100.0f, 0.0));
  }
}

spec("StyleEngine bridges standard text properties into widget variables") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div");
    auto* label = box.create("label", "label");
    auto* textarea = box.create("textarea", "notes");
    label->add_class("copy");
    textarea->add_class("editor");
    root->append(label);
    root->append(textarea);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({cls("copy")}).set({
          {"text-align", "center"},
          {"text-align-last", "right"},
          {"text-decoration", "underline dashed #336699 3px"},
          {"text-decoration-line", "underline line-through overline"},
          {"text-decoration-style", "double"},
          {"text-underline-offset", "4px"},
          {"font-variant-numeric", "tabular-nums"},
          {"vertical-align", "middle"},
          {"white-space", "nowrap"},
          {"text-wrap", "nowrap"},
          {"text-wrap-mode", "nowrap"},
          {"text-overflow", "ellipsis"},
          {"overflow-wrap", "break-word"},
          {"word-break", "break-all"},
          {"line-clamp", "2"},
      });
      layer.rule({cls("editor")}).set({
          {"line-height", "1.8"},
          {"max-lines", "4"},
          {"-webkit-line-clamp", "3"},
      });
      return layer;
    }()));
    box.update();

    check(label->computed_style().text_align == TextAlign::Center);
    check(label->computed_style().text_align_last == TextAlignLast::Right);
    const auto& deco = label->computed_style().text_decoration;
    check((deco.lines & TextDecorationUnderline) != 0);
    check((deco.lines & TextDecorationLineThrough) != 0);
    check((deco.lines & TextDecorationOverline) != 0);
    require_color(deco.color.value(), 51.0f / 255.0f, 102.0f / 255.0f, 153.0f / 255.0f);
    check(deco.style == BorderStyle::Double);
    check(deco.thickness.kind == TextLengthKind::Length &&
          approx_eq(deco.thickness.value, 3.0f, 0.001f));
    check(deco.underline_offset.kind == TextLengthKind::Length &&
          approx_eq(deco.underline_offset.value, 4.0f, 0.001f));
    check(label->computed_style().tabular_nums);
    check(label->computed_style().vertical_align == VerticalAlign::Middle);
    check(label->computed_style().white_space == WhiteSpace::NoWrap);
    check(label->computed_style().text_wrap_mode == TextWrapMode::NoWrap);
    check(label->computed_style().text_overflow == TextOverflow::Ellipsis);
    check(label->computed_style().overflow_wrap == OverflowWrap::BreakWord);
    check(label->computed_style().word_break == WordBreak::BreakAll);
    check(label->computed_style().line_clamp == 2);
    check(label->computed_style().get_variable(Symbol("--text-align")).empty());
    check(label->computed_style().get_variable(Symbol("--text-decoration")).empty());
    check(label->computed_style().get_variable(Symbol("--white-space")).empty());

    check(textarea->computed_style().line_height.kind == LineHeightKind::Number &&
          approx_eq(textarea->computed_style().line_height.value, 1.8f, 0.001f));
    check(textarea->computed_style().line_clamp == 3);
    check(textarea->computed_style().get_variable(Symbol("--line-height")).empty());
    check(textarea->computed_style().get_variable(Symbol("--max-lines")).empty());
    check(textarea->computed_style().get_variable(Symbol("--line-clamp")).empty());
  }
}

spec("StyleEngine stores text transform and letter spacing in computed text state") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div");
    auto* badge = box.create("span", "badge");
    root->append(badge);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("badge")}).set({
          {"text-transform", "uppercase"},
          {"letter-spacing", "0.25rem"},
          {"word-spacing", "0.5rem"},
          {"text-indent", "2rem"},
          {"tab-size", "4"},
      });
      return layer;
    }()));
    box.update();

    check(badge->computed_style().text_transform == TextTransform::Uppercase);
    check(approx_eq(badge->computed_style().letter_spacing, 4.0f, 0.001f));
    check(approx_eq(badge->computed_style().word_spacing, 8.0f, 0.001f));
    check(approx_eq(badge->computed_style().text_indent, 32.0f, 0.001f));
    check(approx_eq(badge->computed_style().tab_size, 4.0f, 0.001f));
    check(badge->computed_style().get_variable(Symbol("--text-transform")).empty());
    check(badge->computed_style().get_variable(Symbol("--letter-spacing")).empty());
    check(badge->computed_style().get_variable(Symbol("--word-spacing")).empty());
    check(badge->computed_style().get_variable(Symbol("--text-indent")).empty());
    check(badge->computed_style().get_variable(Symbol("--tab-size")).empty());
  }
}

spec("StyleEngine parses font-size keyword values") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* medium = box.create("span", "medium");
    auto* large = box.create("span", "large");
    auto* larger = box.create("span", "larger");
    auto* smaller = box.create("span", "smaller");
    auto* bolder = box.create("span", "bolder");
    auto* lighter = box.create("span", "lighter");
    auto* oblique = box.create("span", "oblique");
    auto* family = box.create("span", "family");
    root->append(medium);
    root->append(large);
    root->append(larger);
    root->append(smaller);
    root->append(bolder);
    root->append(lighter);
    root->append(oblique);
    root->append(family);
    box.set_root(root);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"font-size", "20px"},
          {"font-weight", "600"},
      });
      layer.rule({id("medium")}).set("font-size", "medium");
      layer.rule({id("large")}).set("font-size", "x-large");
      layer.rule({id("larger")}).set("font-size", "larger");
      layer.rule({id("smaller")}).set("font-size", "smaller");
      layer.rule({id("bolder")}).set("font-weight", "bolder");
      layer.rule({id("lighter")}).set("font-weight", "lighter");
      layer.rule({id("oblique")}).set("font-style", "oblique 10deg");
      layer.rule({id("family")}).set("font-family", "\"Inter, Variable\", system-ui, sans-serif");
      return layer;
    }()));
    box.update();

    check(approx_eq(medium->computed_style().font_size, 16.0f, 0.0f));
    check(approx_eq(large->computed_style().font_size, 24.0f, 0.0f));
    check(approx_eq(larger->computed_style().font_size, 24.0f, 0.001f));
    check(approx_eq(smaller->computed_style().font_size, 20.0f / 1.2f, 0.001f));
    check(bolder->computed_style().font_weight == FontWeight::Black);
    check(lighter->computed_style().font_weight == FontWeight::Normal);
    check(oblique->computed_style().font_style == FontStyle::Oblique);
    check(family->computed_style().font_family == R"("Inter, Variable", system-ui, sans-serif)");
  }
}

spec("StyleEngine stores object-fit and object-position in computed image state") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div");
    auto* image = box.create("img", "hero");
    root->append(image);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("hero")}).set({
          {"object-fit", "cover"},
          {"object-position", "right bottom"},
      });
      return layer;
    }()));
    box.update();

    check(image->computed_style().object_fit == ObjectFit::Cover);
    check(image->computed_style().object_position.x.edge == ObjectPositionEdge::End);
    check(image->computed_style().object_position.y.edge == ObjectPositionEdge::End);
    check(image->computed_style().get_variable(Symbol("--object-fit")).empty());
    check(image->computed_style().get_variable(Symbol("--object-position")).empty());
  }
}

spec("StyleEngine exposes shared caret and accent colors") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div");
    auto* input = box.create("input", "input");
    auto* checkbox = box.create("button", "checkbox");
    root->append(input);
    root->append(checkbox);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("input")}).set("caret-color", "#123456");
      layer.rule({id("checkbox")}).set("accent-color", "#ff3300");
      return layer;
    }()));
    box.update();

    require_color(input->computed_style().caret_color.value(),
                  18.0f / 255.0f, 52.0f / 255.0f, 86.0f / 255.0f);
    check(input->computed_style().get_variable(Symbol("--caret-color")).empty());
    require_color(checkbox->computed_style().accent_color.value(), 1, .2f, 0);
  }
}

spec("StyleEngine parses filter blur into internal effect variables") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div");
    auto* card = box.create("div", "card");
    root->append(card);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("card")}).set("filter", "blur(6px)");
      return layer;
    }()));
    box.update();

    check(card->computed_style().filter_blur == "6px");
    check(card->computed_style().get_variable(Symbol("--filter-blur")).empty());
  }
}

spec("StyleEngine parses filter drop-shadow and blur into computed effect fields") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div");
    auto* card = box.create("div", "card");
    root->append(card);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("card")}).set("filter", "blur(6px) drop-shadow(2px 4px 3px rgba(10, 20, 30, 0.5))");
      return layer;
    }()));
    box.update();

    check(card->computed_style().filter_blur == "6px");
    check(card->computed_style().filter_drop_shadow.enabled);
    check(card->computed_style().filter_drop_shadow.offset_x == "2px");
    check(card->computed_style().filter_drop_shadow.offset_y == "4px");
    check(card->computed_style().filter_drop_shadow.blur_radius == "3px");
    require_color(
        card->computed_style().filter_drop_shadow.color,
        10.0f / 255.0f, 20.0f / 255.0f, 30.0f / 255.0f, 0.5f);
  }
}

spec("StyleEngine parses filter opacity and none resets computed effect fields") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div");
    auto* percent = box.create("div", "percent");
    auto* number = box.create("div", "number");
    auto* reset = box.create("div", "reset");
    percent->add_class("filtered");
    number->add_class("filtered");
    reset->add_class("filtered");
    reset->add_class("plain");
    root->append(percent);
    root->append(number);
    root->append(reset);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({cls("filtered")}).set("filter", "blur(6px) opacity(50%) drop-shadow(2px 4px 3px rgba(10, 20, 30, 0.5))");
      layer.rule({id("number")}).set("filter", "opacity(0.25)");
      layer.rule({cls("plain")}).set("filter", "none");
      return layer;
    }()));
    box.update();

    check(percent->computed_style().filter_blur == "6px");
    check(percent->computed_style().has_filter_opacity);
    check(approx_eq(percent->computed_style().filter_opacity, 0.5f, 0.001f));
    check(percent->computed_style().filter_drop_shadow.enabled);
    check(percent->computed_style().filter_drop_shadow.offset_x == "2px");

    check(number->computed_style().has_filter_opacity);
    check(approx_eq(number->computed_style().filter_opacity, 0.25f, 0.001f));
    check(number->computed_style().filter_blur.empty());
    check_false(number->computed_style().filter_drop_shadow.enabled);

    check_false(reset->computed_style().has_filter_opacity);
    check(reset->computed_style().filter_blur.empty());
    check_false(reset->computed_style().filter_drop_shadow.enabled);
  }
}

spec("StyleEngine parses backdrop-filter blur into computed effect fields") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div");
    auto* card = box.create("div", "card");
    root->append(card);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("card")}).set("backdrop-filter", "blur(8px)");
      return layer;
    }()));
    box.update();

    check(card->computed_style().backdrop_blur == "8px");
    check(card->computed_style().get_variable(Symbol("--backdrop-blur")).empty());
  }
}

spec("StyleEngine resets backdrop-filter none") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div");
    auto* card = box.create("div", "card");
    card->add_class("glass");
    card->add_class("plain");
    root->append(card);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({cls("glass")}).set("backdrop-filter", "blur(8px)");
      layer.rule({cls("plain")}).set("backdrop-filter", "none");
      return layer;
    }()));
    box.update();

    check(card->computed_style().backdrop_blur.empty());
  }
}

spec("StyleEngine accepts webkit-prefixed backdrop-filter and user-select aliases") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div");
    auto* card = box.create("div", "card");
    root->append(card);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("card")}).set({
          {"-webkit-backdrop-filter", "blur(10px)"},
          {"-webkit-user-select", "none"},
      });
      return layer;
    }()));
    box.update();

    check(card->computed_style().backdrop_blur == "10px");
    check(card->computed_style().user_select == "none");
  }
}

spec("StyleEngine applies native backdrop declarations in source order") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div");
    auto* card = box.create("div", "card");
    root->append(card);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("card")}).set("color", "#111111");
      layer.rule({id("card")}).set({
          {"color", "#223344"},
          {"backdrop-filter", "blur(4px)"},
      });
      return layer;
    }()));
    box.update();

    require_color(card->computed_style().text_color, 0x22 / 255.0f,
                  0x33 / 255.0f, 0x44 / 255.0f);
    check(card->computed_style().backdrop_blur == "4px");
  }
}

spec("StyleEngine only accepts valid typed style layers") {
  it("rejects empty rules, empty targets, and invalid media variants") {
    StyleEngine engine;
    StyleLayerSpec empty_rule;
    empty_rule.rule({style::id("card")});
    check_throws_as(engine.load_style_layer(empty_rule), std::invalid_argument);

    StyleLayerSpec no_target;
    no_target.rules.push_back(StyleRuleSpec{{}, {}, {{"width", "10px", false}}, {}, std::nullopt});
    check_throws_as(engine.load_style_layer(no_target), std::invalid_argument);

    StyleLayerSpec bad_media;
    bad_media.rule({style::id("card")}).orientation("diagonal").set("width", "10px");
    check_throws_as(engine.load_style_layer(bad_media), std::invalid_argument);
  }
}

spec("StyleEngine stores cursor and user-select interaction fields") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div");
    auto* card = box.create("div", "card");
    root->append(card);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("card")}).set({
          {"cursor", "pointer"},
          {"user-select", "none"},
      });
      return layer;
    }()));
    box.update();

    check(card->computed_style().cursor == "pointer");
    check(card->computed_style().user_select == "none");
    check(card->computed_style().get_variable(Symbol("--cursor")).empty());
    check(card->computed_style().get_variable(Symbol("--user-select")).empty());
  }
}

spec("StyleEngine stores touch-action interaction field") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div");
    auto* slider = box.create("div", "slider");
    root->append(slider);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("slider")}).set("touch-action", "none");
      return layer;
    }()));
    box.update();

    check(slider->computed_style().touch_action == "none");
    check(slider->computed_style().get_variable(Symbol("--touch-action")).empty());
  }
}

spec("StyleEngine stores appearance interaction fields") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div");
    auto* card = box.create("div", "card");
    auto* input = box.create("input", "input");
    root->append(card);
    root->append(input);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("card")}).set("appearance", "none");
      layer.rule({id("input")}).set("-webkit-appearance", "textfield");
      return layer;
    }()));
    box.update();

    check(card->computed_style().appearance == "none");
    check(input->computed_style().appearance == "textfield");
    check(card->computed_style().get_variable(Symbol("--appearance")).empty());
  }
}

spec("StyleEngine stores color-scheme interaction fields") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div");
    auto* card = box.create("div", "card");
    auto* input = box.create("input", "input");
    root->append(card);
    root->append(input);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("card")}).set("color-scheme", "dark");
      layer.rule({id("input")}).set("-webkit-color-scheme", "light dark");
      return layer;
    }()));
    box.update();

    check(card->computed_style().color_scheme == "dark");
    check(input->computed_style().color_scheme == "light dark");
    check(card->computed_style().get_variable(Symbol("--color-scheme")).empty());
  }
}

spec("StyleEngine stores standard scrollbar properties in computed style") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div");
    auto* scroll = box.create("div", "scroll");
    root->append(scroll);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("scroll")}).set({
          {"scrollbar-width", "thin"},
          {"scrollbar-color", "#336699 #111111"},
      });
      return layer;
    }()));
    box.update();

    check(approx_eq(scroll->computed_style().scrollbar_width.value(), 6.0f, 0.001f));
    require_color(scroll->computed_style().scrollbar_thumb_color.value(),
                  51.0f / 255.0f, 102.0f / 255.0f, 153.0f / 255.0f);
    require_color(scroll->computed_style().scrollbar_track_color.value(),
                  17.0f / 255.0f, 17.0f / 255.0f, 17.0f / 255.0f);
    check(scroll->computed_style().get_variable(Symbol("--scrollbar-width")).empty());
    check(scroll->computed_style().get_variable(Symbol("--listview-scrollbar-width")).empty());
    check(scroll->computed_style().get_variable(Symbol("--scrollbar-thumb")).empty());
    check(scroll->computed_style().get_variable(Symbol("--scrollbar-bg")).empty());
  }
}

spec("StyleEngine maps scrollbar-width none to hidden widget scrollbars") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div");
    auto* scroll = box.create("div", "scroll");
    root->append(scroll);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("scroll")}).set("scrollbar-width", "none");
      return layer;
    }()));
    box.update();

    check(approx_eq(scroll->computed_style().scrollbar_width.value(), 0.0f, 0.001f));
    check(scroll->computed_style().get_variable(Symbol("--scrollbar-width")).empty());
    check(scroll->computed_style().get_variable(Symbol("--listview-scrollbar-width")).empty());
  }
}

spec("StyleEngine recomputes variable-backed styles across pseudo states") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div");
    auto* button = box.create("button", "cta");
    button->add_class("btn");
    root->append(button);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({cls("btn")}).set({
          {"--tone", "#112233"},
          {"background-color", "var(--tone, #000000)"},
      });
      layer.rule({cls("btn").state("hover")}).set("--tone", "#445566");
      layer.rule({cls("btn").state("focus")}).set("--tone", "#778899");
      return layer;
    }()));
    box.update();

    require_color(button->computed_style().background_color, 0x11 / 255.0f,
                  0x22 / 255.0f, 0x33 / 255.0f);

    button->set_hover(true);
    box.update();
    require_color(button->computed_style().background_color, 0x44 / 255.0f,
                  0x55 / 255.0f, 0x66 / 255.0f);

    button->set_focus(true);
    box.update();
    require_color(button->computed_style().background_color, 0x77 / 255.0f,
                  0x88 / 255.0f, 0x99 / 255.0f);

    button->set_hover(false);
    box.update();
    require_color(button->computed_style().background_color, 0x77 / 255.0f,
                  0x88 / 255.0f, 0x99 / 255.0f);

    button->set_focus(false);
    box.update();
    require_color(button->computed_style().background_color, 0x11 / 255.0f,
                  0x22 / 255.0f, 0x33 / 255.0f);
  }
}

spec("StyleEngine parses transform utilities and focus-visible outlines") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div");
    auto* panel = box.create("div", "panel");
    auto* advanced = box.create("div", "advanced");
    auto* individual = box.create("div", "individual");
    auto* affine = box.create("div", "affine");
    auto* skewed = box.create("div", "skewed");
    auto* field = box.create("input", "field");
    panel->add_class("card");
    advanced->add_class("advanced");
    individual->add_class("individual");
    affine->add_class("affine");
    skewed->add_class("skewed");
    field->add_class("field");
    root->append(panel);
    root->append(advanced);
    root->append(individual);
    root->append(affine);
    root->append(skewed);
    root->append(field);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({cls("card")}).set({
          {"transform", "translateX(12px) translateY(34px) scaleX(1.5) scaleY(0.75) rotate(45deg)"},
          {"opacity", "0.25"},
          {"overflow", "hidden"},
      });
      layer.rule({cls("advanced")}).set("transform", "translate(12px) translate3d(4px, 5px, 0)\n                   scale3d(2, 3, 1) rotateZ(0.25turn)");
      layer.rule({cls("individual")}).set({
          {"translate", "8px 13px"},
          {"scale", "1.25 0.5"},
          {"rotate", "0.5turn"},
      });
      layer.rule({cls("affine")}).set("transform", "matrix(1, 0.5, 0.25, 1, 7px, 9px)");
      layer.rule({cls("skewed")}).set("transform", "skewX(45deg)");
      layer.rule({cls("field")}).set({
          {"outline", "none"},
          {"ring", "none"},
      });
      layer.rule({cls("field").state("focus-visible")}).set({
          {"outline", "2px solid #3366ff"},
          {"outline-offset", "3px"},
          {"ring", "4px rgba(16,32,48,0.5) 1px"},
          {"ring-offset-color", "#f8fafc"},
      });
      return layer;
    }()));
    box.update();

    check(approx_eq(panel->computed_style().transform_x, 12.0f, 0.0));
    check(approx_eq(panel->computed_style().transform_y, 34.0f, 0.0));
    check(approx_eq(panel->computed_style().transform_scale_x, 1.5f, 0.0));
    check(approx_eq(panel->computed_style().transform_scale_y, 0.75f, 0.0));
    check(approx_eq(panel->computed_style().transform_rotate, 45.0f, 0.0));
    check(approx_eq(panel->computed_style().transform_origin_x, 0.5f, 0.0));
    check(approx_eq(panel->computed_style().transform_origin_y, 0.5f, 0.0));
    check(panel->computed_style().transform_origin_x_percent);
    check(panel->computed_style().transform_origin_y_percent);
    check(approx_eq(panel->computed_style().opacity, 0.25f, 0.0));
    check(panel->computed_style().overflow_x == Overflow::Hidden);
    check(panel->computed_style().overflow_y == Overflow::Hidden);

    check(approx_eq(advanced->computed_style().transform_x, 4.0f, 0.0));
    check(approx_eq(advanced->computed_style().transform_y, 5.0f, 0.0));
    check(approx_eq(advanced->computed_style().transform_scale_x, 2.0f, 0.0));
    check(approx_eq(advanced->computed_style().transform_scale_y, 3.0f, 0.0));
    check(approx_eq(advanced->computed_style().transform_rotate, 90.0f, 0.001f));

    check(approx_eq(individual->computed_style().transform_x, 8.0f, 0.0));
    check(approx_eq(individual->computed_style().transform_y, 13.0f, 0.0));
    check(approx_eq(individual->computed_style().transform_scale_x, 1.25f, 0.0));
    check(approx_eq(individual->computed_style().transform_scale_y, 0.5f, 0.0));
    check(approx_eq(individual->computed_style().transform_rotate, 180.0f, 0.001f));

    check(affine->computed_style().has_transform_matrix);
    check(approx_eq(affine->computed_style().transform_matrix.data[0], 1.0f, 0.0f));
    check(approx_eq(affine->computed_style().transform_matrix.data[1], 0.25f, 0.0f));
    check(approx_eq(affine->computed_style().transform_matrix.data[2], 7.0f, 0.0f));
    check(approx_eq(affine->computed_style().transform_matrix.data[3], 0.5f, 0.0f));
    check(approx_eq(affine->computed_style().transform_matrix.data[4], 1.0f, 0.0f));
    check(approx_eq(affine->computed_style().transform_matrix.data[5], 9.0f, 0.0f));

    check(skewed->computed_style().has_transform_matrix);
    check(approx_eq(skewed->computed_style().transform_matrix.data[1], 1.0f, 0.001f));
    check(approx_eq(skewed->computed_style().transform_matrix.data[3], 0.0f, 0.001f));

    check(approx_eq(field->computed_style().outline_width, 0.0f, 0.0));
    check(approx_eq(field->computed_style().ring_width, 0.0f, 0.0));

    field->set_focus_visible(true);
    box.update();
    check(approx_eq(field->computed_style().outline_width, 2.0f, 0.0));
    check(approx_eq(field->computed_style().outline_offset, 3.0f, 0.0));
    require_color(field->computed_style().outline_color, 0x33 / 255.0f,
                  0x66 / 255.0f, 1.0f);
    check(approx_eq(field->computed_style().ring_width, 4.0f, 0.0));
    check(approx_eq(field->computed_style().ring_offset, 1.0f, 0.0));
    require_color(field->computed_style().ring_color, 16.0f / 255.0f, 32.0f / 255.0f,
                  48.0f / 255.0f, 0.5f);
    require_color(field->computed_style().ring_offset_color, 0xf8 / 255.0f,
                  0xfa / 255.0f, 0xfc / 255.0f);

    field->set_focus_visible(false);
    box.update();
    check(approx_eq(field->computed_style().outline_width, 0.0f, 0.0));
    check(approx_eq(field->computed_style().ring_width, 0.0f, 0.0));
  }
}

spec("StyleEngine parses transform-origin from CSS") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div");
    auto* panel = box.create("div", "panel");
    auto* badge = box.create("div", "badge");
    auto* tooltip = box.create("div", "tooltip");
    root->append(panel);
    root->append(badge);
    root->append(tooltip);
    box.set_root(root);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("panel")}).set("transform-origin", "left top");
      layer.rule({id("badge")}).set("transform-origin", "25% 30px");
      layer.rule({id("tooltip")}).set({
          {"--radix-tooltip-content-transform-origin", "right bottom"},
          {"transform-origin", "var(--radix-tooltip-content-transform-origin)"},
      });
      return layer;
    }()));
    box.update();

    check(approx_eq(panel->computed_style().transform_origin_x, 0.0f, 0.0));
    check(approx_eq(panel->computed_style().transform_origin_y, 0.0f, 0.0));
    check(panel->computed_style().transform_origin_x_percent);
    check(panel->computed_style().transform_origin_y_percent);

    check(approx_eq(badge->computed_style().transform_origin_x, 0.25f, 0.0));
    check(approx_eq(badge->computed_style().transform_origin_y, 30.0f, 0.0));
    check(badge->computed_style().transform_origin_x_percent);
    check_false(badge->computed_style().transform_origin_y_percent);

    check(approx_eq(tooltip->computed_style().transform_origin_x, 1.0f, 0.0));
    check(approx_eq(tooltip->computed_style().transform_origin_y, 1.0f, 0.0));
    check(tooltip->computed_style().transform_origin_x_percent);
    check(tooltip->computed_style().transform_origin_y_percent);
  }
}

spec("StyleEngine parses basic box-shadow subsets and none resets") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div");
    auto* shadowed = box.create("div", "shadowed");
    auto* cleared = box.create("div", "cleared");
    auto* inset = box.create("div", "inset");
    shadowed->add_class("shadowed");
    cleared->add_class("shadowed");
    cleared->add_class("plain");
    inset->add_class("inset");
    root->append(shadowed);
    root->append(cleared);
    root->append(inset);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({cls("shadowed")}).set("box-shadow", "2px 4px 6px 8px rgba(10,20,30,0.25)");
      layer.rule({cls("plain")}).set("box-shadow", "none");
      layer.rule({cls("inset")}).set("box-shadow", "inset 1px 2px 3px 0 rgba(40,50,60,0.5)");
      return layer;
    }()));
    box.update();

    check(shadowed->computed_style().has_shadow);
    check(approx_eq(shadowed->computed_style().shadow.offset_x, 2.0f, 0.0));
    check(approx_eq(shadowed->computed_style().shadow.offset_y, 4.0f, 0.0));
    check(approx_eq(shadowed->computed_style().shadow.blur_radius, 6.0f, 0.0));
    check(approx_eq(shadowed->computed_style().shadow.spread_radius, 8.0f, 0.0));
    require_color(shadowed->computed_style().shadow.color, 10.0f / 255.0f, 20.0f / 255.0f,
                  30.0f / 255.0f, 0.25f);
    check_false(shadowed->computed_style().shadow.inset);

    check_false(cleared->computed_style().has_shadow);

    check(inset->computed_style().has_shadow);
    check(inset->computed_style().shadow.inset);
    check(approx_eq(inset->computed_style().shadow.offset_x, 1.0f, 0.0));
    check(approx_eq(inset->computed_style().shadow.offset_y, 2.0f, 0.0));
    check(approx_eq(inset->computed_style().shadow.blur_radius, 3.0f, 0.0));
    check(approx_eq(inset->computed_style().shadow.spread_radius, 0.0f, 0.0));
    require_color(inset->computed_style().shadow.color, 40.0f / 255.0f, 50.0f / 255.0f,
                  60.0f / 255.0f, 0.5f);
  }
}

spec("StyleEngine applies outline-style none as an explicit outline reset") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div");
    auto* field = box.create("input", "field");
    root->append(field);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("field")}).set({
          {"outline", "2px solid #3366ff"},
          {"outline-offset", "3px"},
          {"outline-style", "none"},
      });
      return layer;
    }()));
    box.update();

    check(approx_eq(field->computed_style().outline_width, 0.0f, 0.0));
    check(approx_eq(field->computed_style().outline_offset, 0.0f, 0.0));
    require_color(field->computed_style().outline_color, 0.0f, 0.0f, 0.0f, 0.0f);
  }
}

spec("StyleEngine parses outline style tokens into computed outline state") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div");
    auto* field = box.create("div", "field");
    auto* shorthand = box.create("div", "shorthand");
    auto* relief = box.create("div", "relief");
    auto* keyword = box.create("div", "keyword");
    auto* keyword_shorthand = box.create("div", "keyword-shorthand");
    root->append(field);
    root->append(shorthand);
    root->append(relief);
    root->append(keyword);
    root->append(keyword_shorthand);
    box.set_root(root);
    box.set_viewport(200.0f, 120.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("field")}).set("outline", "2px dashed #3366ff");
      layer.rule({id("field").state("hover")}).set("outline-style", "double");
      layer.rule({id("shorthand")}).set("outline", "3px double #112233");
      layer.rule({id("relief")}).set("outline", "4px outset #445566");
      layer.rule({id("keyword")}).set({
          {"outline", "thick solid #778899"},
          {"outline-width", "thin"},
      });
      layer.rule({id("keyword-shorthand")}).set("outline", "thick solid #99aabb");
      return layer;
    }()));
    box.update();

    check(field->computed_style().outline_style == BorderStyle::Dashed);
    check(approx_eq(field->computed_style().outline_width, 2.0f, 0.0f));
    require_color(field->computed_style().outline_color, 0x33 / 255.0f, 0x66 / 255.0f,
                  1.0f, 1.0f);

    field->set_hover(true);
    box.update();

    check(field->computed_style().outline_style == BorderStyle::Double);
    check(approx_eq(field->computed_style().outline_width, 2.0f, 0.0f));

    check(shorthand->computed_style().outline_style == BorderStyle::Double);
    check(approx_eq(shorthand->computed_style().outline_width, 3.0f, 0.0f));
    require_color(shorthand->computed_style().outline_color, 0x11 / 255.0f,
                  0x22 / 255.0f, 0x33 / 255.0f, 1.0f);

    check(relief->computed_style().outline_style == BorderStyle::Outset);
    check(approx_eq(relief->computed_style().outline_width, 4.0f, 0.0f));
    require_color(relief->computed_style().outline_color, 0x44 / 255.0f,
                  0x55 / 255.0f, 0x66 / 255.0f, 1.0f);

    check(keyword->computed_style().outline_style == BorderStyle::Solid);
    check(approx_eq(keyword->computed_style().outline_width, 1.0f, 0.0f));
    require_color(keyword->computed_style().outline_color, 0x77 / 255.0f,
                  0x88 / 255.0f, 0x99 / 255.0f, 1.0f);

    check(keyword_shorthand->computed_style().outline_style == BorderStyle::Solid);
    check(approx_eq(keyword_shorthand->computed_style().outline_width, 5.0f, 0.0f));
    require_color(keyword_shorthand->computed_style().outline_color, 0x99 / 255.0f,
                  0xaa / 255.0f, 0xbb / 255.0f, 1.0f);
  }
}

spec("StyleEngine parses layered box-shadow lists and preserves first layer compatibility") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div");
    auto* layered = box.create("div", "layered");
    root->append(layered);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("layered")}).set("box-shadow", "#112233 1px 2px 3px 4px, inset rgba(40,50,60,0.5) 0 1px 2px 0, 5px 6px 0 0 #778899");
      return layer;
    }()));
    box.update();

    check(layered->computed_style().has_shadow);
    check(layered->computed_style().shadows.size() == 3);
    if (layered->computed_style().shadows.size() != 3) {
      return;
    }

    check(approx_eq(layered->computed_style().shadow.offset_x, 1.0f, 0.0));
    check(approx_eq(layered->computed_style().shadow.offset_y, 2.0f, 0.0));
    check(approx_eq(layered->computed_style().shadow.blur_radius, 3.0f, 0.0));
    check(approx_eq(layered->computed_style().shadow.spread_radius, 4.0f, 0.0));
    check_false(layered->computed_style().shadow.inset);
    require_color(layered->computed_style().shadow.color, 0x11 / 255.0f, 0x22 / 255.0f,
                  0x33 / 255.0f, 1.0f);

    check(layered->computed_style().shadows[1].inset);
    check(approx_eq(layered->computed_style().shadows[1].offset_x, 0.0f, 0.0));
    check(approx_eq(layered->computed_style().shadows[1].offset_y, 1.0f, 0.0));
    check(approx_eq(layered->computed_style().shadows[1].blur_radius, 2.0f, 0.0));
    require_color(layered->computed_style().shadows[1].color, 40.0f / 255.0f,
                  50.0f / 255.0f, 60.0f / 255.0f, 0.5f);

    check_false(layered->computed_style().shadows[2].inset);
    check(approx_eq(layered->computed_style().shadows[2].offset_x, 5.0f, 0.0));
    check(approx_eq(layered->computed_style().shadows[2].offset_y, 6.0f, 0.0));
    check(approx_eq(layered->computed_style().shadows[2].blur_radius, 0.0f, 0.0));
    check(approx_eq(layered->computed_style().shadows[2].spread_radius, 0.0f, 0.0));
    require_color(layered->computed_style().shadows[2].color, 0x77 / 255.0f, 0x88 / 255.0f,
                  0x99 / 255.0f, 1.0f);
  }
}

spec("StyleEngine parses text-shadow layers and none resets") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div");
    auto* shadowed = box.create("label", "shadowed");
    auto* color_first = box.create("label", "color-first");
    auto* cleared = box.create("label", "cleared");
    shadowed->add_class("shadowed");
    color_first->add_class("color-first");
    cleared->add_class("shadowed");
    cleared->add_class("plain");
    root->append(shadowed);
    root->append(color_first);
    root->append(cleared);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({cls("shadowed")}).set("text-shadow", "1px 2px 3px rgba(10,20,30,0.5), #445566 4px 5px");
      layer.rule({cls("color-first")}).set("text-shadow", "#112233 1px 2px");
      layer.rule({cls("plain")}).set("text-shadow", "none");
      return layer;
    }()));
    box.update();

    check(shadowed->computed_style().has_text_shadow);
    check(shadowed->computed_style().text_shadows.size() == 2);
    if (shadowed->computed_style().text_shadows.size() != 2) {
      return;
    }

    check(approx_eq(shadowed->computed_style().text_shadow.offset_x, 1.0f, 0.0f));
    check(approx_eq(shadowed->computed_style().text_shadow.offset_y, 2.0f, 0.0f));
    check(approx_eq(shadowed->computed_style().text_shadow.blur_radius, 3.0f, 0.0f));
    require_color(shadowed->computed_style().text_shadow.color, 10.0f / 255.0f,
                  20.0f / 255.0f, 30.0f / 255.0f, 0.5f);

    check(approx_eq(shadowed->computed_style().text_shadows[1].offset_x, 4.0f, 0.0f));
    check(approx_eq(shadowed->computed_style().text_shadows[1].offset_y, 5.0f, 0.0f));
    check(approx_eq(shadowed->computed_style().text_shadows[1].blur_radius, 0.0f, 0.0f));
    require_color(shadowed->computed_style().text_shadows[1].color, 0x44 / 255.0f,
                  0x55 / 255.0f, 0x66 / 255.0f, 1.0f);

    check(color_first->computed_style().has_text_shadow);
    check(approx_eq(color_first->computed_style().text_shadow.offset_x, 1.0f, 0.0f));
    check(approx_eq(color_first->computed_style().text_shadow.offset_y, 2.0f, 0.0f));
    check(approx_eq(color_first->computed_style().text_shadow.blur_radius, 0.0f, 0.0f));
    require_color(color_first->computed_style().text_shadow.color, 0x11 / 255.0f,
                  0x22 / 255.0f, 0x33 / 255.0f, 1.0f);

    check_false(cleared->computed_style().has_text_shadow);
    check(cleared->computed_style().text_shadows.empty());
  }
}

spec("StyleEngine parses border shorthand and side border shorthands") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div");
    auto* frame = box.create("div", "frame");
    auto* sides = box.create("div", "sides");
    auto* relief = box.create("div", "relief");
    auto* width_keywords = box.create("div", "width-keywords");
    root->append(frame);
    root->append(sides);
    root->append(relief);
    root->append(width_keywords);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("frame")}).set({
          {"border", "3px solid #112233"},
          {"border-style", "solid dashed none dotted"},
      });
      layer.rule({id("sides")}).set({
          {"border-top", "4px solid #334455"},
          {"border-right", "none"},
          {"border-bottom", "6px dashed #334455"},
          {"border-left", "1px dotted #334455"},
      });
      layer.rule({id("relief")}).set("border-style", "inset outset groove ridge");
      layer.rule({id("width-keywords")}).set({
          {"border-width", "thin medium thick 7px"},
          {"border-style", "solid"},
      });
      return layer;
    }()));
    box.update();

    check(approx_eq(frame->computed_style().border_width[0], 3.0f, 0.0));
    check(approx_eq(frame->computed_style().border_width[1], 3.0f, 0.0));
    check(approx_eq(frame->computed_style().border_width[2], 0.0f, 0.0));
    check(approx_eq(frame->computed_style().border_width[3], 3.0f, 0.0));
    require_color(frame->computed_style().border_color, 0x11 / 255.0f, 0x22 / 255.0f,
                  0x33 / 255.0f);

    check(approx_eq(sides->computed_style().border_width[0], 4.0f, 0.0));
    check(approx_eq(sides->computed_style().border_width[1], 0.0f, 0.0));
    check(approx_eq(sides->computed_style().border_width[2], 6.0f, 0.0));
    check(approx_eq(sides->computed_style().border_width[3], 1.0f, 0.0));
    require_color(sides->computed_style().border_color, 0x33 / 255.0f, 0x44 / 255.0f,
                  0x55 / 255.0f);
    check(frame->computed_style().border_style[0] == BorderStyle::Solid);
    check(frame->computed_style().border_style[1] == BorderStyle::Dashed);
    check(frame->computed_style().border_style[2] == BorderStyle::None);
    check(frame->computed_style().border_style[3] == BorderStyle::Dotted);
    check(sides->computed_style().border_style[0] == BorderStyle::Solid);
    check(sides->computed_style().border_style[1] == BorderStyle::None);
    check(sides->computed_style().border_style[2] == BorderStyle::Dashed);
    check(sides->computed_style().border_style[3] == BorderStyle::Dotted);
    check(relief->computed_style().border_style[0] == BorderStyle::Inset);
    check(relief->computed_style().border_style[1] == BorderStyle::Outset);
    check(relief->computed_style().border_style[2] == BorderStyle::Groove);
    check(relief->computed_style().border_style[3] == BorderStyle::Ridge);
    check(approx_eq(width_keywords->computed_style().border_width[0], 1.0f, 0.0));
    check(approx_eq(width_keywords->computed_style().border_width[1], 3.0f, 0.0));
    check(approx_eq(width_keywords->computed_style().border_width[2], 5.0f, 0.0));
    check(approx_eq(width_keywords->computed_style().border_width[3], 7.0f, 0.0));
  }
}

spec("StyleEngine parses side border longhands and logical border shorthands") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div");
    auto* physical = box.create("div", "physical");
    auto* logical = box.create("div", "logical");
    auto* logical_longhand = box.create("div", "logical-longhand");
    auto* logical_rtl = box.create("div", "logical-rtl");
    root->append(physical);
    root->append(logical);
    root->append(logical_longhand);
    root->append(logical_rtl);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("physical")}).set({
          {"border-top-width", "2px"},
          {"border-right-width", "4px"},
          {"border-bottom-width", "6px"},
          {"border-left-width", "8px"},
          {"border-top-style", "solid"},
          {"border-right-style", "dashed"},
          {"border-bottom-style", "none"},
          {"border-left-style", "dotted"},
          {"border-top-color", "#556677"},
      });
      layer.rule({id("logical")}).set({
          {"border-inline", "3px solid #112233"},
          {"border-block-start", "5px dashed #112233"},
          {"border-block-end", "none"},
      });
      layer.rule({id("logical-longhand")}).set({
          {"border-inline-width", "thin thick"},
          {"border-inline-style", "dotted dashed"},
          {"border-inline-color", "#112233 #445566"},
          {"border-block-width", "medium 7px"},
          {"border-block-style", "solid hidden"},
          {"border-block-color", "#778899 #aabbcc"},
      });
      layer.rule({id("logical-rtl")}).set({
          {"direction", "rtl"},
          {"border-inline-start-width", "4px"},
          {"border-inline-end-width", "6px"},
          {"border-inline-start-style", "groove"},
          {"border-inline-end-style", "ridge"},
          {"border-inline-start-color", "#102030"},
          {"border-inline-end-color", "#405060"},
      });
      return layer;
    }()));
    box.update();

    check(approx_eq(physical->computed_style().border_width[0], 2.0f, 0.0));
    check(approx_eq(physical->computed_style().border_width[1], 4.0f, 0.0));
    check(approx_eq(physical->computed_style().border_width[2], 6.0f, 0.0));
    check(approx_eq(physical->computed_style().border_width[3], 8.0f, 0.0));
    check(physical->computed_style().border_style[0] == BorderStyle::Solid);
    check(physical->computed_style().border_style[1] == BorderStyle::Dashed);
    check(physical->computed_style().border_style[2] == BorderStyle::None);
    check(physical->computed_style().border_style[3] == BorderStyle::Dotted);
    require_color(physical->computed_style().border_color, 0x55 / 255.0f, 0x66 / 255.0f,
                  0x77 / 255.0f);
    require_color(physical->computed_style().border_colors[0], 0x55 / 255.0f,
                  0x66 / 255.0f, 0x77 / 255.0f);

    check(approx_eq(logical->computed_style().border_width[0], 5.0f, 0.0));
    check(approx_eq(logical->computed_style().border_width[1], 3.0f, 0.0));
    check(approx_eq(logical->computed_style().border_width[2], 0.0f, 0.0));
    check(approx_eq(logical->computed_style().border_width[3], 3.0f, 0.0));
    check(logical->computed_style().border_style[0] == BorderStyle::Dashed);
    check(logical->computed_style().border_style[1] == BorderStyle::Solid);
    check(logical->computed_style().border_style[2] == BorderStyle::None);
    check(logical->computed_style().border_style[3] == BorderStyle::Solid);
    require_color(logical->computed_style().border_color, 0x11 / 255.0f, 0x22 / 255.0f,
                  0x33 / 255.0f);
    require_color(logical->computed_style().border_colors[0], 0x11 / 255.0f,
                  0x22 / 255.0f, 0x33 / 255.0f);
    require_color(logical->computed_style().border_colors[1], 0x11 / 255.0f,
                  0x22 / 255.0f, 0x33 / 255.0f);
    require_color(logical->computed_style().border_colors[3], 0x11 / 255.0f,
                  0x22 / 255.0f, 0x33 / 255.0f);

    check(approx_eq(logical_longhand->computed_style().border_width[0], 3.0f, 0.0));
    check(approx_eq(logical_longhand->computed_style().border_width[1], 5.0f, 0.0));
    check(approx_eq(logical_longhand->computed_style().border_width[2], 0.0f, 0.0));
    check(approx_eq(logical_longhand->computed_style().border_width[3], 1.0f, 0.0));
    check(logical_longhand->computed_style().border_style[0] == BorderStyle::Solid);
    check(logical_longhand->computed_style().border_style[1] == BorderStyle::Dashed);
    check(logical_longhand->computed_style().border_style[2] == BorderStyle::None);
    check(logical_longhand->computed_style().border_style[3] == BorderStyle::Dotted);
    require_color(logical_longhand->computed_style().border_colors[0], 0x77 / 255.0f,
                  0x88 / 255.0f, 0x99 / 255.0f);
    require_color(logical_longhand->computed_style().border_colors[1], 0x44 / 255.0f,
                  0x55 / 255.0f, 0x66 / 255.0f);
    require_color(logical_longhand->computed_style().border_colors[2], 0xaa / 255.0f,
                  0xbb / 255.0f, 0xcc / 255.0f);
    require_color(logical_longhand->computed_style().border_colors[3], 0x11 / 255.0f,
                  0x22 / 255.0f, 0x33 / 255.0f);

    check(approx_eq(logical_rtl->computed_style().border_width[1], 4.0f, 0.0));
    check(approx_eq(logical_rtl->computed_style().border_width[3], 6.0f, 0.0));
    check(logical_rtl->computed_style().border_style[1] == BorderStyle::Groove);
    check(logical_rtl->computed_style().border_style[3] == BorderStyle::Ridge);
    require_color(logical_rtl->computed_style().border_colors[1], 0x10 / 255.0f,
                  0x20 / 255.0f, 0x30 / 255.0f);
    require_color(logical_rtl->computed_style().border_colors[3], 0x40 / 255.0f,
                  0x50 / 255.0f, 0x60 / 255.0f);
  }
}

spec("StyleEngine expands border-color values per side") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div");
    auto* one = box.create("div", "one");
    auto* two = box.create("div", "two");
    auto* three = box.create("div", "three");
    auto* four = box.create("div", "four");
    auto* cascade = box.create("div", "cascade");
    root->append(one);
    root->append(two);
    root->append(three);
    root->append(four);
    root->append(cascade);
    box.set_root(root);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("one")}).set("border-color", "#111111");
      layer.rule({id("two")}).set("border-color", "#111111 #222222");
      layer.rule({id("three")}).set("border-color", "#111111 #222222 #333333");
      layer.rule({id("four")}).set("border-color", "#111111 #222222 #333333 #444444");
      layer.rule({id("cascade")}).set({
          {"border-color", "#111111"},
          {"border-left-color", "#556677"},
      });
      return layer;
    }()));
    box.update();

    require_color(one->computed_style().border_colors[0], 0x11 / 255.0f,
                  0x11 / 255.0f, 0x11 / 255.0f);
    require_color(one->computed_style().border_colors[3], 0x11 / 255.0f,
                  0x11 / 255.0f, 0x11 / 255.0f);

    require_color(two->computed_style().border_colors[0], 0x11 / 255.0f,
                  0x11 / 255.0f, 0x11 / 255.0f);
    require_color(two->computed_style().border_colors[1], 0x22 / 255.0f,
                  0x22 / 255.0f, 0x22 / 255.0f);
    require_color(two->computed_style().border_colors[2], 0x11 / 255.0f,
                  0x11 / 255.0f, 0x11 / 255.0f);
    require_color(two->computed_style().border_colors[3], 0x22 / 255.0f,
                  0x22 / 255.0f, 0x22 / 255.0f);

    require_color(three->computed_style().border_colors[0], 0x11 / 255.0f,
                  0x11 / 255.0f, 0x11 / 255.0f);
    require_color(three->computed_style().border_colors[1], 0x22 / 255.0f,
                  0x22 / 255.0f, 0x22 / 255.0f);
    require_color(three->computed_style().border_colors[2], 0x33 / 255.0f,
                  0x33 / 255.0f, 0x33 / 255.0f);
    require_color(three->computed_style().border_colors[3], 0x22 / 255.0f,
                  0x22 / 255.0f, 0x22 / 255.0f);

    require_color(four->computed_style().border_colors[0], 0x11 / 255.0f,
                  0x11 / 255.0f, 0x11 / 255.0f);
    require_color(four->computed_style().border_colors[1], 0x22 / 255.0f,
                  0x22 / 255.0f, 0x22 / 255.0f);
    require_color(four->computed_style().border_colors[2], 0x33 / 255.0f,
                  0x33 / 255.0f, 0x33 / 255.0f);
    require_color(four->computed_style().border_colors[3], 0x44 / 255.0f,
                  0x44 / 255.0f, 0x44 / 255.0f);

    require_color(cascade->computed_style().border_colors[0], 0x11 / 255.0f,
                  0x11 / 255.0f, 0x11 / 255.0f);
    require_color(cascade->computed_style().border_colors[3], 0x55 / 255.0f,
                  0x66 / 255.0f, 0x77 / 255.0f);
    require_color(cascade->computed_style().border_color, 0x55 / 255.0f,
                  0x66 / 255.0f, 0x77 / 255.0f);
  }
}

spec("LayoutManager clamps layout sizes against min and max constraints") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div");
    auto* explicit_box = box.create("div", "explicit");
    auto* auto_text = box.create("div", "auto-text");
    auto* wrap = box.create("div", "wrap");
    auto* inner = box.create("div", "inner");
    auto_text->set_text("Hi");
    wrap->append(inner);
    root->append(explicit_box);
    root->append(auto_text);
    root->append(wrap);
    box.set_root(root);
    box.set_viewport(480.0f, 320.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"width", "400px"},
          {"height", "300px"},
      });
      layer.rule({id("explicit")}).set({
          {"width", "50px"},
          {"min-width", "120px"},
          {"height", "200px"},
          {"max-height", "80px"},
      });
      layer.rule({id("auto-text")}).set({
          {"min-width", "100px"},
          {"min-height", "40px"},
      });
      layer.rule({id("wrap")}).set("max-width", "180px");
      layer.rule({id("inner")}).set({
          {"width", "260px"},
          {"height", "20px"},
      });
      return layer;
    }()));
    box.update();

    check(approx_eq(explicit_box->layout_width(), 120.0f, 0.0));
    check(approx_eq(explicit_box->layout_height(), 80.0f, 0.0));
    check(approx_eq(auto_text->layout_width(), 100.0f, 0.0));
    check(approx_eq(auto_text->layout_height(), 40.0f, 0.0));
    check(approx_eq(wrap->layout_width(), 180.0f, 0.0));
  }
}

spec("StyleEngine applies percentage sizes from CSS") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* child = box.create("div", "child");
    root->append(child);
    box.set_root(root);
    box.set_viewport(480.0f, 240.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"width", "400px"},
          {"height", "200px"},
      });
      layer.rule({id("child")}).set({
          {"width", "50%"},
          {"height", "25%"},
      });
      return layer;
    }()));
    box.update();

    check(child->computed_style().width_is_percent);
    check(child->computed_style().height_is_percent);
    check(approx_eq(child->layout_width(), 200.0f, 0.1f));
    check(approx_eq(child->layout_height(), 50.0f, 0.1f));
  }
}

spec("StyleEngine maps logical size properties to physical layout axes") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* child = box.create("div", "child");
    root->append(child);
    box.set_root(root);
    box.set_viewport(480.0f, 240.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"width", "400px"},
          {"height", "200px"},
      });
      layer.rule({id("child")}).set({
          {"inline-size", "50%"},
          {"block-size", "25%"},
          {"min-inline-size", "230px"},
          {"max-block-size", "40px"},
      });
      return layer;
    }()));
    box.update();

    check(child->computed_style().width_is_percent);
    check(child->computed_style().height_is_percent);
    check(approx_eq(child->layout_width(), 230.0f, 0.1f));
    check(approx_eq(child->layout_height(), 40.0f, 0.1f));
  }
}

spec("StyleEngine applies aspect-ratio from CSS") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div");
    auto* hero = box.create("div", "hero");
    auto* poster = box.create("div", "poster");
    root->append(hero);
    root->append(poster);
    box.set_root(root);
    box.set_viewport(400.0f, 300.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("hero")}).set({
          {"width", "160px"},
          {"aspect-ratio", "16 / 9"},
      });
      layer.rule({id("poster")}).set({
          {"height", "120px"},
          {"aspect-ratio", "4 / 3"},
      });
      return layer;
    }()));
    box.update();

    check(approx_eq(hero->layout_width(), 160.0f, 0.1f));
    check(approx_eq(hero->layout_height(), 90.0f, 0.1f));
    check(approx_eq(poster->layout_width(), 160.0f, 0.1f));
    check(approx_eq(poster->layout_height(), 120.0f, 0.1f));
  }
}

spec("LayoutManager applies line-height to plain text auto height") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div");
    auto* copy = box.create("div", "copy");
    copy->set_text("Hello");
    root->append(copy);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("copy")}).set({
          {"font-size", "10px"},
          {"line-height", "2"},
      });
      return layer;
    }()));
    box.update();

    check(approx_eq(copy->layout_height(), 20.0f, 0.1f));
  }
}

spec("LayoutManager applies multiline pre-wrap text height to plain text auto height") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div");
    auto* copy = box.create("div", "copy");
    copy->set_text("One\nTwo\nThree");
    root->append(copy);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("copy")}).set({
          {"width", "120px"},
          {"font-size", "10px"},
          {"line-height", "2"},
          {"white-space", "pre-wrap"},
      });
      return layer;
    }()));
    box.update();

    check(approx_eq(copy->layout_height(), 60.0f, 0.1f));
  }
}

spec("StyleEngine applies absolute and fixed positioning from CSS") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* absolute = box.create("div", "absolute");
    auto* fixed = box.create("div", "fixed");
    root->append(absolute);
    root->append(fixed);
    box.set_root(root);
    box.set_viewport(500.0f, 400.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"width", "300px"},
          {"height", "200px"},
      });
      layer.rule({id("absolute")}).set({
          {"position", "absolute"},
          {"left", "15px"},
          {"top", "10px"},
          {"width", "40px"},
          {"height", "30px"},
      });
      layer.rule({id("fixed")}).set({
          {"position", "fixed"},
          {"right", "10px"},
          {"bottom", "20px"},
          {"width", "50px"},
          {"height", "30px"},
      });
      return layer;
    }()));
    box.update();

    check(absolute->position_mode() == gUIkits::layout::PositionMode::Absolute);
    check(approx_eq(absolute->x(), 15.0f, 0.1f));
    check(approx_eq(absolute->y(), 10.0f, 0.1f));
    check(fixed->position_mode() == gUIkits::layout::PositionMode::Fixed);
    check(approx_eq(fixed->x(), 440.0f, 0.1f));
    check(approx_eq(fixed->y(), 350.0f, 0.1f));
  }
}

spec("StyleEngine applies inset shorthand to positioned elements") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* absolute = box.create("div", "absolute");
    auto* fixed = box.create("div", "fixed");
    root->append(absolute);
    root->append(fixed);
    box.set_root(root);
    box.set_viewport(500.0f, 400.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"width", "300px"},
          {"height", "200px"},
      });
      layer.rule({id("absolute")}).set({
          {"position", "absolute"},
          {"inset", "10px 20px 30px 40px"},
          {"width", "40px"},
          {"height", "30px"},
      });
      layer.rule({id("fixed")}).set({
          {"position", "fixed"},
          {"inset", "15px"},
          {"width", "50px"},
          {"height", "30px"},
      });
      return layer;
    }()));
    box.update();

    check(approx_eq(absolute->x(), 40.0f, 0.1f));
    check(approx_eq(absolute->y(), 10.0f, 0.1f));
    check(approx_eq(absolute->computed_style().right, 20.0f, 0.1f));
    check(approx_eq(absolute->computed_style().bottom, 30.0f, 0.1f));

    check(approx_eq(fixed->x(), 15.0f, 0.1f));
    check(approx_eq(fixed->y(), 15.0f, 0.1f));
    check(approx_eq(fixed->computed_style().top, 15.0f, 0.1f));
    check(approx_eq(fixed->computed_style().left, 15.0f, 0.1f));
  }
}

spec("StyleEngine applies inset-x and inset-y shorthands to positioned elements") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* absolute = box.create("div", "absolute");
    auto* fixed = box.create("div", "fixed");
    root->append(absolute);
    root->append(fixed);
    box.set_root(root);
    box.set_viewport(500.0f, 400.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"width", "300px"},
          {"height", "200px"},
      });
      layer.rule({id("absolute")}).set({
          {"position", "absolute"},
          {"inset-x", "40px 20px"},
          {"inset-y", "10px 30px"},
          {"width", "50px"},
          {"height", "40px"},
      });
      layer.rule({id("fixed")}).set({
          {"position", "fixed"},
          {"inset-x", "25px"},
          {"inset-y", "15px 35px"},
          {"width", "60px"},
          {"height", "20px"},
      });
      return layer;
    }()));
    box.update();

    check(approx_eq(absolute->x(), 40.0f, 0.1f));
    check(approx_eq(absolute->y(), 10.0f, 0.1f));
    check(approx_eq(absolute->computed_style().right, 20.0f, 0.1f));
    check(approx_eq(absolute->computed_style().bottom, 30.0f, 0.1f));

    check(approx_eq(fixed->x(), 25.0f, 0.1f));
    check(approx_eq(fixed->y(), 15.0f, 0.1f));
    check(approx_eq(fixed->computed_style().left, 25.0f, 0.1f));
    check(approx_eq(fixed->computed_style().right, 25.0f, 0.1f));
    check(approx_eq(fixed->computed_style().top, 15.0f, 0.1f));
    check(approx_eq(fixed->computed_style().bottom, 35.0f, 0.1f));
  }
}

spec("StyleEngine parses linear-gradient backgrounds into computed style") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div");
    auto* gradient = box.create("div", "gradient");
    root->append(gradient);
    box.set_root(root);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("gradient")}).set("background", "linear-gradient(to right, #ff0000 0%, #0000ff 100%)");
      return layer;
    }()));
    box.update();

    check(gradient->computed_style().has_gradient);
    check(gradient->computed_style().gradient.stop_count == 2);
    check(approx_eq(gradient->computed_style().gradient.angle, 90.0f, 0.001f));
    check(approx_eq(gradient->computed_style().gradient.stops[0].offset, 0.0f, 0.001f));
    check(approx_eq(gradient->computed_style().gradient.stops[1].offset, 1.0f, 0.001f));
    check(approx_eq(gradient->computed_style().gradient.stops[0].color.r, 1.0f, 0.001f));
    check(approx_eq(gradient->computed_style().gradient.stops[1].color.b, 1.0f, 0.001f));
    check(gradient->computed_style().background.gradient_type == "linear");
  }
}

spec("StyleEngine parses radial-gradient background images and background tiling") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div");
    auto* gradient = box.create("div", "gradient");
    root->append(gradient);
    box.set_root(root);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("gradient")}).set({
          {"background-color", "#112233"},
          {"background-image", "radial-gradient(circle at right top, #ff0000 0%, transparent 70%)"},
          {"background-position", "center"},
          {"background-size", "40px 20px"},
          {"background-repeat", "no-repeat"},
      });
      return layer;
    }()));
    box.update();

    check(gradient->computed_style().has_gradient);
    check(gradient->computed_style().gradient.stop_count == 2);
    check(approx_eq(gradient->computed_style().gradient.stops[0].offset, 0.0f, 0.001f));
    check(approx_eq(gradient->computed_style().gradient.stops[1].offset, 0.7f, 0.001f));
    check(gradient->computed_style().background.gradient_type == "radial");
    check(gradient->computed_style().background.radial_position == "right top");
    check(gradient->computed_style().background.radial_size == "farthest-corner");
    check(gradient->computed_style().background.position == "center");
    check(gradient->computed_style().background.size == "40px 20px");
    check(gradient->computed_style().background.repeat == "no-repeat");
    require_color(gradient->computed_style().background_color, 0x11 / 255.0f,
                  0x22 / 255.0f, 0x33 / 255.0f);
  }
}

spec("StyleEngine parses layered gradient background images and per-layer metadata") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div");
    auto* gradient = box.create("div", "gradient");
    root->append(gradient);
    box.set_root(root);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("gradient")}).set({
          {"background-image", "linear-gradient(90deg, #ff0000 0%, #0000ff 100%),\n          radial-gradient(circle at right top, #00ff00 0%, transparent 70%)"},
          {"background-position", "left top, center"},
          {"background-size", "100% 100%, 40px 20px"},
          {"background-repeat", "space, round"},
      });
      return layer;
    }()));
    box.update();

    check(gradient->computed_style().background_layers.size() == 2);
    if (gradient->computed_style().background_layers.size() != 2) {
      return;
    }

    check(gradient->computed_style().has_gradient);
    check(gradient->computed_style().gradient.stop_count == 2);
    check(approx_eq(gradient->computed_style().gradient.angle, 90.0f, 0.001f));
    check(gradient->computed_style().background.position == "left top");
    check(gradient->computed_style().background.size == "100% 100%");
    check(gradient->computed_style().background.repeat == "space");

    const auto& first = gradient->computed_style().background_layers[0];
    check(first.gradient_type == "linear");
    check(first.position == "left top");
    check(first.size == "100% 100%");
    check(first.repeat == "space");
    check(approx_eq(first.gradient.angle, 90.0f, 0.001f));

    const auto& second = gradient->computed_style().background_layers[1];
    check(second.gradient_type == "radial");
    check(second.position == "center");
    check(second.size == "40px 20px");
    check(second.repeat == "round");
    check(second.radial_position == "right top");
    check(second.radial_size == "farthest-corner");
    check(approx_eq(second.gradient.stops[1].offset, 0.7f, 0.001f));
  }
}

spec("StyleEngine merges background-position-x and background-position-y") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div");
    auto* panel = box.create("div", "panel");
    auto* layered = box.create("div", "layered");
    root->append(panel);
    root->append(layered);
    box.set_root(root);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("panel")}).set({
          {"background-position-x", "right 10px"},
          {"background-position-y", "bottom 20px"},
      });
      layer.rule({id("layered")}).set({
          {"background-image", "url(\"hero.png\"),\n          linear-gradient(90deg, #ff0000 0%, #0000ff 100%)"},
          {"background-position-x", "right 10px, left"},
          {"background-position-y", "bottom 20px, top"},
      });
      return layer;
    }()));
    box.update();

    check(panel->computed_style().background.position ==
          "right 10px bottom 20px");
    check(panel->computed_style().background.position_x == "right 10px");
    check(panel->computed_style().background.position_y == "bottom 20px");

    check(layered->computed_style().background_layers.size() == 2);
    if (layered->computed_style().background_layers.size() != 2) {
      return;
    }
    check(layered->computed_style().background_layers[0].position ==
          "right 10px bottom 20px");
    check(layered->computed_style().background_layers[1].position ==
          "left top");
    check(layered->computed_style().background.position ==
          "right 10px bottom 20px");
  }
}

spec("StyleEngine parses url background images into layered metadata") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div");
    auto* panel = box.create("div", "panel");
    root->append(panel);
    box.set_root(root);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("panel")}).set({
          {"background-image", "url(\"hero.png\"), linear-gradient(90deg, #ff0000 0%, #0000ff 100%)"},
          {"background-position", "center, left top"},
          {"background-size", "24px 12px, 100% 100%"},
          {"background-repeat", "repeat-x, no-repeat"},
      });
      return layer;
    }()));
    box.update();

    check(panel->computed_style().background_layers.size() == 2);
    if (panel->computed_style().background_layers.size() != 2) {
      return;
    }

    const auto& first = panel->computed_style().background_layers[0];
    check_false(first.has_gradient);
    check(first.has_image_url);
    check(first.image_url == "hero.png");
    check(first.position == "center");
    check(first.size == "24px 12px");
    check(first.repeat == "repeat-x");

    const auto& second = panel->computed_style().background_layers[1];
    check(second.has_gradient);
    check_false(second.has_image_url);
    check(second.position == "left top");
    check(second.size == "100% 100%");
    check(second.repeat == "no-repeat");
  }
}

spec("StyleEngine preserves cover and contain background-size keywords in layered metadata") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div");
    auto* panel = box.create("div", "panel");
    root->append(panel);
    box.set_root(root);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("panel")}).set({
          {"background-image", "url(\"hero.png\"),\n          linear-gradient(90deg, #ff0000 0%, #0000ff 100%)"},
          {"background-position", "center, center"},
          {"background-size", "cover, contain"},
          {"background-repeat", "no-repeat, no-repeat"},
      });
      return layer;
    }()));
    box.update();

    check(panel->computed_style().background_layers.size() == 2);
    if (panel->computed_style().background_layers.size() != 2) {
      return;
    }

    const auto& image = panel->computed_style().background_layers[0];
    check(image.has_image_url);
    check(image.size == "cover");
    check(image.position == "center");
    check(image.repeat == "no-repeat");

    const auto& gradient = panel->computed_style().background_layers[1];
    check(gradient.has_gradient);
    check(gradient.size == "contain");
    check(gradient.position == "center");
    check(gradient.repeat == "no-repeat");
  }
}

spec("StyleEngine parses background shorthand with gradient tiling metadata") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div");
    auto* gradient = box.create("div", "gradient");
    root->append(gradient);
    box.set_root(root);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("gradient")}).set("background", "radial-gradient(circle at right top, #ff0000 0%, transparent 70%)\n                    center / 40px 20px repeat no-repeat #112233");
      return layer;
    }()));
    box.update();

    check(gradient->computed_style().has_gradient);
    check(gradient->computed_style().background.gradient_type == "radial");
    check(gradient->computed_style().background.radial_position == "right top");
    check(gradient->computed_style().background.position == "center");
    check(gradient->computed_style().background.size == "40px 20px");
    check(gradient->computed_style().background.repeat == "repeat no-repeat");
    require_color(gradient->computed_style().background_color, 0x11 / 255.0f,
                  0x22 / 255.0f, 0x33 / 255.0f);
  }
}

spec("StyleEngine parses layered background shorthand gradients and color") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div");
    auto* gradient = box.create("div", "gradient");
    root->append(gradient);
    box.set_root(root);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("gradient")}).set("background", "linear-gradient(90deg, #ff0000 0%, #0000ff 100%) left top / 100% 100% no-repeat,\n          radial-gradient(circle at right top, #00ff00 0%, transparent 70%) center / 40px 20px repeat-x,\n          #112233");
      return layer;
    }()));
    box.update();

    check(gradient->computed_style().background_layers.size() == 2);
    if (gradient->computed_style().background_layers.size() != 2) {
      return;
    }

    const auto& first = gradient->computed_style().background_layers[0];
    check(first.gradient_type == "linear");
    check(first.position == "left top");
    check(first.size == "100% 100%");
    check(first.repeat == "no-repeat");

    const auto& second = gradient->computed_style().background_layers[1];
    check(second.gradient_type == "radial");
    check(second.position == "center");
    check(second.size == "40px 20px");
    check(second.repeat == "repeat-x");
    check(second.radial_position == "right top");

    require_color(gradient->computed_style().background_color, 0x11 / 255.0f,
                  0x22 / 255.0f, 0x33 / 255.0f);
  }
}

spec("StyleEngine parses layered background shorthand with url image and color") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div");
    auto* panel = box.create("div", "panel");
    root->append(panel);
    box.set_root(root);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("panel")}).set("background", "url(\"hero.png\") center / 24px 12px repeat-x,\n          linear-gradient(90deg, #ff0000 0%, #0000ff 100%) left top / 100% 100% no-repeat,\n          #112233");
      return layer;
    }()));
    box.update();

    check(panel->computed_style().background_layers.size() == 2);
    if (panel->computed_style().background_layers.size() != 2) {
      return;
    }

    const auto& first = panel->computed_style().background_layers[0];
    check(first.has_image_url);
    check(first.image_url == "hero.png");
    check(first.position == "center");
    check(first.size == "24px 12px");
    check(first.repeat == "repeat-x");

    const auto& second = panel->computed_style().background_layers[1];
    check(second.has_gradient);
    check(second.gradient_type == "linear");

    require_color(panel->computed_style().background_color, 0x11 / 255.0f,
                  0x22 / 255.0f, 0x33 / 255.0f);
  }
}

spec("StyleEngine background shorthand resets prior image tiling metadata") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div");
    auto* gradient = box.create("div", "gradient");
    gradient->add_class("reset");
    root->append(gradient);
    box.set_root(root);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("gradient")}).set({
          {"background-image", "radial-gradient(circle at right top, #ff0000 0%, transparent 70%)"},
          {"background-position", "center"},
          {"background-size", "40px 20px"},
          {"background-repeat", "no-repeat"},
          {"background-color", "#112233"},
      });
      layer.rule({id("gradient").cls("reset")}).set("background", "red");
      return layer;
    }()));
    box.update();

    check_false(gradient->computed_style().has_gradient);
    check(gradient->computed_style().background.gradient_type == "linear");
    check(gradient->computed_style().background.position.empty());
    check(gradient->computed_style().background.size.empty());
    check(gradient->computed_style().background.repeat.empty());
    require_color(gradient->computed_style().background_color, 1.0f, 0.0f, 0.0f);
  }
}

spec("StyleEngine parses background-clip boxes into computed style") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div");
    auto* panel = box.create("div", "panel");
    root->append(panel);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("panel")}).set("background-clip", "border-box");
      layer.rule({id("panel").cls("padding")}).set("background-clip", "padding-box");
      layer.rule({id("panel").cls("content")}).set("background-clip", "content-box");
      return layer;
    }()));
    box.update();

    check(panel->computed_style().background_clip == BackgroundClip::BorderBox);
    check(panel->computed_style().background.clip == "border-box");
    check(panel->computed_style().get_variable(Symbol("--background-clip")).empty());

    panel->add_class("padding");
    box.update();

    check(panel->computed_style().background_clip == BackgroundClip::PaddingBox);
    check(panel->computed_style().background.clip == "padding-box");

    panel->remove_class("padding");
    panel->add_class("content");
    box.update();

    check(panel->computed_style().background_clip == BackgroundClip::ContentBox);
    check(panel->computed_style().background.clip == "content-box");
  }
}

spec("StyleEngine parses background-origin boxes into computed style") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div");
    auto* panel = box.create("div", "panel");
    auto* layered = box.create("div", "layered");
    auto* shorthand = box.create("div", "shorthand");
    auto* reset = box.create("div", "reset");
    root->append(panel);
    root->append(layered);
    root->append(shorthand);
    root->append(reset);
    box.set_root(root);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("panel")}).set("background-origin", "content-box");
      layer.rule({id("layered")}).set({
          {"background-image", "url(hero.png), linear-gradient(90deg, red, blue)"},
          {"background-origin", "content-box, border-box"},
          {"background-clip", "padding-box, content-box"},
      });
      layer.rule({id("shorthand")}).set("background", "linear-gradient(90deg, red, blue) content-box border-box no-repeat");
      layer.rule({id("reset")}).set({
          {"background-origin", "content-box"},
          {"background", "red"},
      });
      return layer;
    }()));
    box.update();

    check(panel->computed_style().background_origin ==
          BackgroundClip::ContentBox);
    check(panel->computed_style().background.origin == "content-box");

    check(layered->computed_style().background_layers.size() == 2);
    if (layered->computed_style().background_layers.size() == 2) {
      check(layered->computed_style().background_layers[0].origin ==
            "content-box");
      check(layered->computed_style().background_layers[1].origin ==
            "border-box");
      check(layered->computed_style().background_layers[0].clip ==
            "padding-box");
      check(layered->computed_style().background_layers[1].clip ==
            "content-box");
    }
    check(layered->computed_style().background_origin ==
          BackgroundClip::ContentBox);
    check(layered->computed_style().background_clip ==
          BackgroundClip::PaddingBox);

    check(shorthand->computed_style().background_layers.size() == 1);
    if (shorthand->computed_style().background_layers.size() == 1) {
      check(shorthand->computed_style().background_layers[0].origin ==
            "content-box");
      check(shorthand->computed_style().background_layers[0].clip ==
            "border-box");
    }
    check(shorthand->computed_style().background_origin ==
          BackgroundClip::ContentBox);
    check(shorthand->computed_style().background_clip ==
          BackgroundClip::BorderBox);

    check(reset->computed_style().background_origin ==
          BackgroundClip::PaddingBox);
    check(reset->computed_style().background_clip ==
          BackgroundClip::BorderBox);
    check(reset->computed_style().background.origin.empty());
  }
}

spec("StyleEngine distributes omitted linear-gradient stop offsets") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div");
    auto* gradient = box.create("div", "gradient");
    root->append(gradient);
    box.set_root(root);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("gradient")}).set("background", "linear-gradient(90deg, red, blue 75%)");
      return layer;
    }()));
    box.update();

    check(gradient->computed_style().has_gradient);
    check(gradient->computed_style().gradient.stop_count == 2);
    check(approx_eq(gradient->computed_style().gradient.angle, 90.0f, 0.001f));
    check(approx_eq(gradient->computed_style().gradient.stops[0].offset, 0.0f, 0.001f));
    check(approx_eq(gradient->computed_style().gradient.stops[1].offset, 0.75f, 0.001f));
  }
}

spec("StyleEngine resolves fixed percentage sizes against viewport") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div");
    auto* fixed = box.create("div", "fixed");
    root->append(fixed);
    box.set_root(root);
    box.set_viewport(500.0f, 400.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"width", "300px"},
          {"height", "200px"},
      });
      layer.rule({id("fixed")}).set({
          {"position", "fixed"},
          {"right", "10px"},
          {"bottom", "20px"},
          {"width", "50%"},
          {"height", "25%"},
      });
      return layer;
    }()));
    box.update();

    check(approx_eq(fixed->layout_width(), 250.0f, 0.1f));
    check(approx_eq(fixed->layout_height(), 100.0f, 0.1f));
    check(approx_eq(fixed->x(), 240.0f, 0.1f));
    check(approx_eq(fixed->y(), 280.0f, 0.1f));
  }
}

spec("StyleEngine stretches auto-sized fixed elements across opposing insets") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div");
    auto* fixed = box.create("div", "fixed");
    root->append(fixed);
    box.set_root(root);
    box.set_viewport(500.0f, 400.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"width", "300px"},
          {"height", "200px"},
      });
      layer.rule({id("fixed")}).set({
          {"position", "fixed"},
          {"left", "10px"},
          {"right", "20px"},
          {"top", "15px"},
          {"bottom", "25px"},
      });
      return layer;
    }()));
    box.update();

    check(approx_eq(fixed->layout_width(), 470.0f, 0.1f));
    check(approx_eq(fixed->layout_height(), 360.0f, 0.1f));
    check(approx_eq(fixed->x(), 10.0f, 0.1f));
    check(approx_eq(fixed->y(), 15.0f, 0.1f));
  }
}

spec("StyleEngine applies sticky top positioning inside scroll containers") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div");
    auto* scroll = box.create("div", "scroll");
    auto* intro = box.create("div", "intro");
    auto* header = box.create("div", "header");
    auto* body = box.create("div", "body");
    root->append(scroll);
    scroll->append(intro);
    scroll->append(header);
    scroll->append(body);
    box.set_root(root);
    box.set_viewport(160.0f, 120.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("scroll")}).set({
          {"width", "120px"},
          {"height", "60px"},
          {"overflow", "auto"},
      });
      layer.rule({id("intro")}).set({
          {"width", "120px"},
          {"height", "30px"},
      });
      layer.rule({id("header")}).set({
          {"width", "120px"},
          {"height", "20px"},
          {"position", "sticky"},
          {"top", "0"},
      });
      layer.rule({id("body")}).set({
          {"width", "120px"},
          {"height", "120px"},
      });
      return layer;
    }()));
    box.update();

    check(header->computed_style().position == Position::Sticky);
    check(approx_eq(header->absolute_y(), 30.0f, 0.001f));

    check(scroll->set_scroll_offset(0.0f, 40.0f));
    box.update();

    check(approx_eq(header->absolute_y(), 0.0f, 0.001f));
    check(scroll->set_scroll_offset(0.0f, 10.0f));
    box.update();
    check(approx_eq(header->absolute_y(), 20.0f, 0.001f));
    check(scroll->set_scroll_offset(0.0f, 0.0f));
    box.update();
    check(approx_eq(header->absolute_y(), 30.0f, 0.001f));
  }
}

spec("StyleEngine applies visibility and z-index from CSS") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div");
    auto* elem = box.create("div", "elem");
    auto* collapsed = box.create("div", "collapsed");
    root->append(elem);
    root->append(collapsed);
    box.set_root(root);
    box.set_viewport(320.0f, 120.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("elem")}).set({
          {"visibility", "hidden"},
          {"z-index", "7"},
          {"width", "40px"},
          {"height", "20px"},
      });
      layer.rule({id("collapsed")}).set("visibility", "collapse");
      return layer;
    }()));
    box.update();

    check(elem->computed_style().visibility == Visibility::Hidden);
    check_false(elem->is_visible());
    check(elem->z_index() == 7);
    check(collapsed->computed_style().visibility == Visibility::Collapse);
    check_false(collapsed->is_visible());
  }
}

spec("StyleEngine stores transition shorthand from CSS") {
  it("runs") {
    Box box(nullptr);
    auto* elem = box.create("div", "elem");
    box.set_root(elem);
    box.set_viewport(320.0f, 120.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("elem")}).set("transition", "opacity 0.2s ease-in 50ms");
      return layer;
    }()));
    box.update();

    check(elem->computed_style().transition == "opacity 0.2s ease-in 50ms");
  }
}

spec("StyleEngine stores transition list shorthand from CSS") {
  it("runs") {
    Box box(nullptr);
    auto* elem = box.create("div", "elem");
    box.set_root(elem);
    box.set_viewport(320.0f, 120.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("elem")}).set("transition", "opacity 0.1s linear, transform 0.2s ease-out 50ms");
      return layer;
    }()));
    box.update();

    check(elem->computed_style().transition ==
            "opacity 0.1s linear, transform 0.2s ease-out 50ms");
  }
}

spec("StyleEngine synthesizes transition longhands into shorthand") {
  it("runs") {
    Box box(nullptr);
    auto* elem = box.create("div", "elem");
    box.set_root(elem);
    box.set_viewport(320.0f, 120.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("elem")}).set({
          {"transition-property", "opacity, transform"},
          {"transition-duration", "0.1s, 0.2s"},
          {"transition-timing-function", "linear, ease-out"},
          {"transition-delay", "0ms, 50ms"},
      });
      return layer;
    }()));
    box.update();

    check(elem->computed_style().transition ==
            "opacity 0.1s linear 0ms, transform 0.2s ease-out 50ms");
  }
}

spec("Native motion progress declarations") {
  it("applies numeric literals and inherited tokens within the unit interval") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* target = box.create("div", "target");
    root->append(target);
    box.set_root(root);
    box.set_viewport(320, 160);
    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set("--phase", "0.75");
      layer.rule({id("target")}).set("motion-progress", "0.25");
      layer.rule({id("target").cls("late")}).set("motion-progress", "var(--phase)");
      layer.rule({id("target").cls("invalid")}).set("motion-progress", "1.5");
      return layer;
    }()));
    box.update();
    check_equal(target->computed_style().motion_progress, .25f);
    target->add_class("late");
    box.update();
    check_equal(target->computed_style().motion_progress, .75f);
    target->add_class("invalid");
    box.update();
    check_equal(target->computed_style().motion_progress, .75f);
  }
}

spec("parse_transition handles duration delay and easing") {
  it("distinguishes property names ending in s from seconds") {
    const auto defs = parse_transition_list("motion-progress 200ms linear 25ms, border-radius .5s ease-out -20ms");
    check(defs.size() == 2);
    check(defs[0].property == "motion-progress" && defs[0].duration_ms == 200 && defs[0].delay_ms == 25);
    check(defs[1].property == "border-radius" && defs[1].duration_ms == 500 && defs[1].delay_ms == -20);
  }

  it("runs") {
    const auto def = parse_transition("opacity 0.2s ease-in 50ms");
    check(def.property == "opacity");
    check(approx_eq(def.duration_ms, 200.0f, 0.1f));
    check(approx_eq(def.delay_ms, 50.0f, 0.1f));
    check(def.easing == EasingType::EaseIn);
  }
}

spec("parse_transition defaults property to all when omitted") {
  it("runs") {
    const auto def = parse_transition("150ms linear");
    check(def.property == "all");
    check(approx_eq(def.duration_ms, 150.0f, 0.1f));
    check(approx_eq(def.delay_ms, 0.0f, 0.1f));
    check(def.easing == EasingType::Linear);
  }
}

spec("Native keyframes validate track names, typed values and offsets at load time") {
  it("rejects malformed native recipes with the name of the animation") {
    const std::vector<std::vector<KeyframeTrackSpec>> bad_tracks = {
        {{"scale", {{0.0f, "1px"}}}},
        {{"motion-progress", {{1.0f, 1.000000001}}}},
        {{"translateX", {{0.0f, 4}, {1.0f, "100%"}}}},
        {{"translateY", {{0.0f, 0}, {1.0f, "15px"}}}},
        {{"translateX", {{1.0f, "100%"}}}},
        {{"translateY", {{0.0f, "-30%"}, {0.9f, 0}}}},
        {{"translateX", {{0.0f, 0}, {1.0f, "inf%"}}}},
        {{"opacity", {{0.0f, -0.5}}}},
        {{"rotate", {{0.5f, 1}, {0.5f, 2}}}},
        {{"border-color", {{0.0f, "invalid-color"}}}},
        {{"background-color", {{0.0f, 123}}}},
        {{"scale", {{0.0f, 1}}}, {"scaleX", {{0.0f, 1}}}},
        {{"typo", {{1.0f, 1}}}},
    };
    for (const auto& tracks : bad_tracks) {
      StyleEngine engine;
      StyleLayerSpec layer;
      layer.keyframes.push_back({"flight", tracks});
      bool rejected = false;
      try {
        engine.load_style_layer(layer);
      } catch (const std::invalid_argument& error) {
        rejected = std::string(error.what()).find("flight") != std::string::npos;
      }
      check(rejected);
      check(engine.keyframes("flight") == nullptr);
    }
  }
}

spec("StyleEngine compiles native keyframe tracks") {
  it("runs") {
    StyleEngine engine;
    engine.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.keyframe("fade-in", {
          {"opacity", {{0.0f, 0}, {0.5f, 0.4}, {1.0f, 1}}},
          {"translateX", {{0.0f, 0}, {1.0f, 20}}}
      });
      return layer;
    }()));

    const auto* program = engine.keyframes("fade-in");
    check_not_null(program);
    if (!program) {
      return;
    }
    const auto* opacity =
        program->find(detail::StylePropertyId::Opacity);
    const auto* transform_x =
        program->find(detail::StylePropertyId::TransformX);
    check_not_null(opacity);
    check_not_null(transform_x);
    if (!opacity || !transform_x) {
      return;
    }
    check(opacity->property == detail::style_property_find("opacity"));
    check(opacity->keyframes.size() == 3);
    check(transform_x->keyframes.size() == 2);
    check(approx_eq(opacity->keyframes[0].offset, 0.0f, 0.001f));
    check(approx_eq(opacity->keyframes[1].offset, 0.5f, 0.001f));
    check(approx_eq(opacity->keyframes[2].offset, 1.0f, 0.001f));
    const auto* initial_opacity =
        std::get_if<float>(&opacity->keyframes[0].value.value);
    const auto* final_transform =
        std::get_if<float>(&transform_x->keyframes[1].value.value);
    check_not_null(initial_opacity);
    check_not_null(final_transform);
    if (initial_opacity) {
      check(approx_eq(*initial_opacity, 0.0f, 0.001f));
    }
    if (final_transform) {
      check(approx_eq(*final_transform, 20.0f, 0.001f));
    }

    Box box(nullptr);
    auto* elem = box.create("div", "elem");
    box.set_root(elem);
    box.set_viewport(320.0f, 120.0f);
    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.keyframe("fade-in", {
          {"opacity", {{0.0f, 0}, {1.0f, 1}}}
      });
      layer.rule({id("elem")}).set({
          {"animation", "fade-in 0.2s linear 50ms infinite both reverse paused"},
          {"width", "40px"},
          {"height", "20px"},
      });
      return layer;
    }()));
    box.update();

    check(elem->computed_style().animation_name == "fade-in");
    check(approx_eq(elem->computed_style().animation_duration_ms, 200.0f, 0.1f));
    check(approx_eq(elem->computed_style().animation_delay_ms, 50.0f, 0.1f));
    check(elem->computed_style().animation_timing == EasingType::Linear);
    check(elem->computed_style().animation_infinite);
    check(elem->computed_style().animation_fill_mode == AnimationFillMode::Both);
    check(elem->computed_style().animation_direction ==
            AnimationDirection::Reverse);
    check(elem->computed_style().animation_play_state ==
            AnimationPlayState::Paused);
    check(elem->computed_style().animations.size() == 1);
    if (elem->computed_style().animations.size() != 1) {
      return;
    }
  }
}

spec("StyleEngine rejects invalid typed keyframe values during native style load") {
  it("runs") {
    const std::vector<std::pair<std::string, std::string>> invalid_values = {
        {"opacity", "red"},
        {"translateX", "red"},
        {"background-color", "12px"},
    };
    for (const auto& [property, value] : invalid_values) {
      StyleEngine engine;
      StyleLayerSpec layer;
      layer.keyframe("invalid", {{property, {{0.0f, value}}}});
      try {
        engine.load_style_layer(layer);
        check(false);
      } catch (const std::invalid_argument& error) {
        check(std::string(error.what()).find(property) != std::string::npos);
      }
      check_null(engine.keyframes("invalid"));
    }
  }
}

spec("StyleEngine compiles color and shadow keyframes into typed tracks") {
  it("runs") {
    StyleEngine engine;
    engine.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.keyframe("effects", {
          {"background-color", {{0.0f, "#102030"}, {1.0f, "#405060"}}},
          {"box-shadow-offset-x", {{0.0f, 1}, {1.0f, 5}}},
          {"box-shadow-offset-y", {{0.0f, 2}, {1.0f, 6}}},
          {"box-shadow-blur", {{0.0f, 3}, {1.0f, 7}}},
          {"box-shadow-spread", {{0.0f, 4}, {1.0f, 8}}},
          {"box-shadow-color", {{0.0f, "rgba(10, 20, 30, 0.25)"}, {1.0f, "rgba(40, 50, 60, 0.75)"}}}
      });
      return layer;
    }()));

    const auto* program = engine.keyframes("effects");
    check_not_null(program);
    if (!program) {
      return;
    }
    const auto* background =
        program->find(detail::StylePropertyId::BackgroundColor);
    const auto* blur =
        program->find(detail::StylePropertyId::BoxShadowBlur);
    const auto* shadow_color =
        program->find(detail::StylePropertyId::BoxShadowColor);
    check_not_null(background);
    check_not_null(blur);
    check_not_null(shadow_color);
    if (!background || !blur || !shadow_color) {
      return;
    }
    check(cmeta_type_equal(background->property->type,
                           &gUIkits::graphics::cmeta_type_color));
    check(cmeta_type_equal(blur->property->type, &cmeta_type_float));
    check(cmeta_type_equal(shadow_color->property->type,
                           &gUIkits::graphics::cmeta_type_color));
    check(background->keyframes.size() == 2);
    check(blur->keyframes.size() == 2);
    check(shadow_color->keyframes.size() == 2);
    const auto* final_blur =
        std::get_if<float>(&blur->keyframes.back().value.value);
    const auto* final_background =
        std::get_if<Color>(&background->keyframes.back().value.value);
    check_not_null(final_blur);
    check_not_null(final_background);
    if (final_blur) {
      check(approx_eq(*final_blur, 7.0f, 0.001f));
    }
    if (final_background) {
      require_color(*final_background, 0x40 / 255.0f, 0x50 / 255.0f,
                    0x60 / 255.0f, 1.0f);
    }
  }
}

spec("StyleEngine parses multi animation shorthand lists from CSS") {
  it("runs") {
    Box box(nullptr);
    auto* elem = box.create("div", "elem");
    box.set_root(elem);
    box.set_viewport(320.0f, 120.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("elem")}).set({
          {"animation", "fade-in 0.2s linear forwards,\n          slide-in 0.4s ease-in 50ms 2 alternate paused"},
          {"width", "40px"},
          {"height", "20px"},
      });
      return layer;
    }()));
    box.update();

    check(elem->computed_style().animations.size() == 2);
    if (elem->computed_style().animations.size() != 2) {
      return;
    }
    check(elem->computed_style().animations[0].name == "fade-in");
    check(approx_eq(elem->computed_style().animations[0].duration_ms, 200.0f, 0.1f));
    check(elem->computed_style().animations[0].timing == EasingType::Linear);
    check(elem->computed_style().animations[0].fill_mode ==
            AnimationFillMode::Forwards);
    check(elem->computed_style().animations[1].name == "slide-in");
    check(approx_eq(elem->computed_style().animations[1].duration_ms, 400.0f, 0.1f));
    check(approx_eq(elem->computed_style().animations[1].delay_ms, 50.0f, 0.1f));
    check(approx_eq(elem->computed_style().animations[1].iteration_count, 2.0f, 0.001f));
    check(elem->computed_style().animations[1].direction ==
            AnimationDirection::Alternate);
    check(elem->computed_style().animations[1].play_state ==
            AnimationPlayState::Paused);
  }
}

spec("StyleEngine parses multi animation longhand lists from CSS") {
  it("runs") {
    Box box(nullptr);
    auto* elem = box.create("div", "elem");
    box.set_root(elem);
    box.set_viewport(320.0f, 120.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("elem")}).set({
          {"animation-name", "fade-in, slide-in"},
          {"animation-duration", "0.2s, 0.4s"},
          {"animation-delay", "0s, 50ms"},
          {"animation-timing-function", "linear, ease-in"},
          {"animation-iteration-count", "1, 2"},
          {"animation-fill-mode", "forwards, both"},
          {"animation-direction", "normal, alternate"},
          {"animation-play-state", "running, paused"},
          {"width", "40px"},
          {"height", "20px"},
      });
      return layer;
    }()));
    box.update();

    check(elem->computed_style().animations.size() == 2);
    if (elem->computed_style().animations.size() != 2) {
      return;
    }
    check(elem->computed_style().animations[0].name == "fade-in");
    check(approx_eq(elem->computed_style().animations[0].duration_ms, 200.0f, 0.1f));
    check(elem->computed_style().animations[0].timing == EasingType::Linear);
    check(elem->computed_style().animations[0].fill_mode ==
            AnimationFillMode::Forwards);
    check(elem->computed_style().animations[0].play_state ==
            AnimationPlayState::Running);

    check(elem->computed_style().animations[1].name == "slide-in");
    check(approx_eq(elem->computed_style().animations[1].duration_ms, 400.0f, 0.1f));
    check(approx_eq(elem->computed_style().animations[1].delay_ms, 50.0f, 0.1f));
    check(elem->computed_style().animations[1].timing == EasingType::EaseIn);
    check(approx_eq(elem->computed_style().animations[1].iteration_count, 2.0f, 0.001f));
    check(elem->computed_style().animations[1].fill_mode ==
            AnimationFillMode::Both);
    check(elem->computed_style().animations[1].direction ==
            AnimationDirection::Alternate);
    check(elem->computed_style().animations[1].play_state ==
            AnimationPlayState::Paused);
  }
}

spec("Box registers and samples CSS animations at runtime") {
  it("runs") {
    Box box(nullptr);
    auto* elem = box.create("div", "anim");
    box.set_root(elem);
    box.set_viewport(320.0f, 120.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.keyframe("fade-in", {
          {"opacity", {{0.0f, 0}, {1.0f, 1}}}
      });
      layer.rule({id("anim")}).set({
          {"opacity", "0.2"},
          {"animation", "fade-in 0.2s linear forwards"},
          {"width", "40px"},
          {"height", "20px"},
      });
      return layer;
    }()));
    box.update();

    const auto element_id = reinterpret_cast<std::uintptr_t>(elem);
    check(gUIkits::detail::MotionAccess::animations(box).has_active(element_id, box.time()));
    check(approx_eq(gUIkits::detail::MotionAccess::animations(box).get_float(
        element_id, *detail::style_property_descriptor(detail::StylePropertyId::Opacity), elem->computed_style().opacity, box.time()), 0.0f, 0.001f));

    box.update_time(100.0f);
    check(approx_eq(gUIkits::detail::MotionAccess::animations(box).get_float(
        element_id, *detail::style_property_descriptor(detail::StylePropertyId::Opacity), elem->computed_style().opacity, box.time()), 0.5f, 0.02f));

    box.update_time(100.0f);
    check_false(gUIkits::detail::MotionAccess::animations(box).has_active(element_id, box.time()));
    check(approx_eq(gUIkits::detail::MotionAccess::animations(box).get_float(
        element_id, *detail::style_property_descriptor(detail::StylePropertyId::Opacity), elem->computed_style().opacity, box.time()), 1.0f, 0.001f));
  }
}

spec("Box samples reverse and alternate CSS animations at runtime") {
  it("runs") {
    Box reverse_box(nullptr);
    auto* reverse_elem = reverse_box.create("div", "reverse");
    reverse_box.set_root(reverse_elem);
    reverse_box.set_viewport(320.0f, 120.0f);

    reverse_box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.keyframe("fade", {
          {"opacity", {{0.0f, 0}, {1.0f, 1}}}
      });
      layer.rule({id("reverse")}).set({
          {"animation", "fade 0.2s linear reverse forwards"},
          {"width", "40px"},
          {"height", "20px"},
      });
      return layer;
    }()));
    reverse_box.update();

    const auto reverse_id = reinterpret_cast<std::uintptr_t>(reverse_elem);
    check(approx_eq(gUIkits::detail::MotionAccess::animations(reverse_box).get_float(
        reverse_id, *detail::style_property_descriptor(detail::StylePropertyId::Opacity), reverse_elem->computed_style().opacity, reverse_box.time()), 1.0f, 0.001f));

    reverse_box.update_time(100.0f);
    check(approx_eq(gUIkits::detail::MotionAccess::animations(reverse_box).get_float(
        reverse_id, *detail::style_property_descriptor(detail::StylePropertyId::Opacity), reverse_elem->computed_style().opacity, reverse_box.time()), 0.5f, 0.02f));

    reverse_box.update_time(100.0f);
    check(approx_eq(gUIkits::detail::MotionAccess::animations(reverse_box).get_float(
        reverse_id, *detail::style_property_descriptor(detail::StylePropertyId::Opacity), reverse_elem->computed_style().opacity, reverse_box.time()), 0.0f, 0.001f));

    Box alternate_box(nullptr);
    auto* alternate_elem = alternate_box.create("div", "alternate");
    alternate_box.set_root(alternate_elem);
    alternate_box.set_viewport(320.0f, 120.0f);

    alternate_box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.keyframe("fade", {
          {"opacity", {{0.0f, 0}, {1.0f, 1}}}
      });
      layer.rule({id("alternate")}).set({
          {"animation", "fade 0.2s linear 2 alternate forwards"},
          {"width", "40px"},
          {"height", "20px"},
      });
      return layer;
    }()));
    alternate_box.update();

    const auto alternate_id = reinterpret_cast<std::uintptr_t>(alternate_elem);
    alternate_box.update_time(250.0f);
    check(approx_eq(gUIkits::detail::MotionAccess::animations(alternate_box).get_float(
        alternate_id, *detail::style_property_descriptor(detail::StylePropertyId::Opacity), alternate_elem->computed_style().opacity, alternate_box.time()), 0.75f, 0.02f));

    alternate_box.update_time(150.0f);
    check_false(gUIkits::detail::MotionAccess::animations(alternate_box).has_active(alternate_id,
                                                        alternate_box.time()));
    check(approx_eq(gUIkits::detail::MotionAccess::animations(alternate_box).get_float(
        alternate_id, *detail::style_property_descriptor(detail::StylePropertyId::Opacity), alternate_elem->computed_style().opacity, alternate_box.time()), 0.0f, 0.001f));
  }
}

spec("Box pauses and resumes CSS animations at runtime") {
  it("runs") {
    Box box(nullptr);
    auto* elem = box.create("div", "anim");
    elem->add_class("paused");
    box.set_root(elem);
    box.set_viewport(320.0f, 120.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.keyframe("fade-in", {
          {"opacity", {{0.0f, 0}, {1.0f, 1}}}
      });
      layer.rule({id("anim")}).set({
          {"opacity", "0.2"},
          {"animation", "fade-in 0.2s linear forwards"},
          {"width", "40px"},
          {"height", "20px"},
      });
      layer.rule({id("anim").cls("paused")}).set("animation-play-state", "paused");
      return layer;
    }()));
    box.update();

    const auto element_id = reinterpret_cast<std::uintptr_t>(elem);
    check(approx_eq(gUIkits::detail::MotionAccess::animations(box).get_float(
        element_id, *detail::style_property_descriptor(detail::StylePropertyId::Opacity), elem->computed_style().opacity, box.time()), 0.0f, 0.001f));

    box.update_time(100.0f);
    check(approx_eq(gUIkits::detail::MotionAccess::animations(box).get_float(
        element_id, *detail::style_property_descriptor(detail::StylePropertyId::Opacity), elem->computed_style().opacity, box.time()), 0.0f, 0.001f));

    elem->remove_class("paused");
    box.update();
    box.update_time(100.0f);
    check(approx_eq(gUIkits::detail::MotionAccess::animations(box).get_float(
        element_id, *detail::style_property_descriptor(detail::StylePropertyId::Opacity), elem->computed_style().opacity, box.time()), 0.5f, 0.02f));

    elem->add_class("paused");
    box.update();
    box.update_time(100.0f);
    check(approx_eq(gUIkits::detail::MotionAccess::animations(box).get_float(
        element_id, *detail::style_property_descriptor(detail::StylePropertyId::Opacity), elem->computed_style().opacity, box.time()), 0.5f, 0.02f));

    elem->remove_class("paused");
    box.update();
    box.update_time(100.0f);
    check_false(gUIkits::detail::MotionAccess::animations(box).has_active(element_id, box.time()));
    check(approx_eq(gUIkits::detail::MotionAccess::animations(box).get_float(
        element_id, *detail::style_property_descriptor(detail::StylePropertyId::Opacity), elem->computed_style().opacity, box.time()), 1.0f, 0.001f));
  }
}

spec("Box runs multiple CSS animations from shorthand lists at runtime") {
  it("runs") {
    Box box(nullptr);
    auto* elem = box.create("div", "anim");
    box.set_root(elem);
    box.set_viewport(320.0f, 120.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.keyframe("fade-in", {
          {"opacity", {{0.0f, 0}, {1.0f, 1}}}
      });
      layer.keyframe("slide-in", {
          {"translateX", {{0.0f, 0}, {1.0f, 20}}}
      });
      layer.rule({id("anim")}).set({
          {"opacity", "0.2"},
          {"animation", "fade-in 0.2s linear forwards,\n                   slide-in 0.2s linear forwards"},
          {"width", "40px"},
          {"height", "20px"},
      });
      return layer;
    }()));
    box.update();

    const auto element_id = reinterpret_cast<std::uintptr_t>(elem);
    check(gUIkits::detail::MotionAccess::animations(box).has_active(element_id, box.time()));

    box.update_time(100.0f);
    check(approx_eq(gUIkits::detail::MotionAccess::animations(box).get_float(
        element_id, *detail::style_property_descriptor(detail::StylePropertyId::Opacity), elem->computed_style().opacity, box.time()), 0.5f, 0.02f));
    check(approx_eq(gUIkits::detail::MotionAccess::animations(box).get_float(
        element_id, *detail::style_property_descriptor(detail::StylePropertyId::TransformX), elem->computed_style().transform_x, box.time()), 10.0f, 0.02f));
  }
}

spec("Box runs multiple CSS animations from longhand lists at runtime") {
  it("runs") {
    Box box(nullptr);
    auto* elem = box.create("div", "anim");
    box.set_root(elem);
    box.set_viewport(320.0f, 120.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.keyframe("fade-in", {
          {"opacity", {{0.0f, 0}, {1.0f, 1}}}
      });
      layer.keyframe("slide-in", {
          {"translateX", {{0.0f, 0}, {1.0f, 20}}}
      });
      layer.rule({id("anim")}).set({
          {"opacity", "0.2"},
          {"animation-name", "fade-in, slide-in"},
          {"animation-duration", "0.2s, 0.2s"},
          {"animation-timing-function", "linear, linear"},
          {"animation-fill-mode", "forwards, forwards"},
          {"width", "40px"},
          {"height", "20px"},
      });
      return layer;
    }()));
    box.update();

    const auto element_id = reinterpret_cast<std::uintptr_t>(elem);
    check(gUIkits::detail::MotionAccess::animations(box).has_active(element_id, box.time()));

    box.update_time(100.0f);
    check(approx_eq(gUIkits::detail::MotionAccess::animations(box).get_float(
        element_id, *detail::style_property_descriptor(detail::StylePropertyId::Opacity), elem->computed_style().opacity, box.time()), 0.5f, 0.02f));
    check(approx_eq(gUIkits::detail::MotionAccess::animations(box).get_float(
        element_id, *detail::style_property_descriptor(detail::StylePropertyId::TransformX), elem->computed_style().transform_x, box.time()), 10.0f, 0.02f));
  }
}

spec("Box starts opacity transitions on pseudo state changes") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* button = box.create("button", "cta");
    button->add_class("btn");
    root->append(button);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({cls("btn")}).set({
          {"opacity", "1"},
          {"transition", "opacity 0.2s linear"},
      });
      layer.rule({cls("btn").state("hover")}).set("opacity", "0.2");
      return layer;
    }()));
    box.update();

    const auto element_id = reinterpret_cast<std::uintptr_t>(button);
    button->set_hover(true);
    box.update();

    check(gUIkits::detail::MotionAccess::transitions(box).has_active(element_id, box.time()));
    check(approx_eq(gUIkits::detail::MotionAccess::transitions(box).get(element_id, "opacity", button->computed_style().opacity, box.time()), 1.0f, 0.001f));

    box.update_time(100.0f);
    check(approx_eq(gUIkits::detail::MotionAccess::transitions(box).get(element_id, "opacity", button->computed_style().opacity, box.time()), 0.6f, 0.01f));

    box.update_time(100.0f);
    check_false(gUIkits::detail::MotionAccess::transitions(box).has_active(element_id, box.time()));
    check(approx_eq(gUIkits::detail::MotionAccess::transitions(box).get(element_id, "opacity", button->computed_style().opacity, box.time()), 0.2f, 0.001f));
  }
}

spec("Box starts transform transitions on pseudo state changes") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* button = box.create("button", "cta");
    button->add_class("btn");
    root->append(button);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({cls("btn")}).set({
          {"transform", "translate(0, 0) scale(1)"},
          {"transition", "transform 0.2s linear"},
      });
      layer.rule({cls("btn").state("hover")}).set("transform", "translate(20, 10) scale(1.5)");
      return layer;
    }()));
    box.update();

    const auto element_id = reinterpret_cast<std::uintptr_t>(button);
    button->set_hover(true);
    box.update();

    check(gUIkits::detail::MotionAccess::transitions(box).has_active(element_id, box.time()));
    check(approx_eq(gUIkits::detail::MotionAccess::transitions(box).get(element_id, "transform-x", button->computed_style().transform_x, box.time()), 0.0f, 0.001f));
    check(approx_eq(gUIkits::detail::MotionAccess::transitions(box).get(element_id, "transform-scale", button->computed_style().transform_scale, box.time()), 1.0f, 0.001f));

    box.update_time(100.0f);
    check(approx_eq(gUIkits::detail::MotionAccess::transitions(box).get(element_id, "transform-x", button->computed_style().transform_x, box.time()), 10.0f, 0.02f));
    check(approx_eq(gUIkits::detail::MotionAccess::transitions(box).get(element_id, "transform-y", button->computed_style().transform_y, box.time()), 5.0f, 0.02f));
    check(approx_eq(gUIkits::detail::MotionAccess::transitions(box).get(element_id, "transform-scale", button->computed_style().transform_scale, box.time()), 1.25f, 0.02f));

    box.update_time(100.0f);
    check_false(gUIkits::detail::MotionAccess::transitions(box).has_active(element_id, box.time()));
    check(approx_eq(gUIkits::detail::MotionAccess::transitions(box).get(element_id, "transform-x", button->computed_style().transform_x, box.time()), 20.0f, 0.001f));
    check(approx_eq(gUIkits::detail::MotionAccess::transitions(box).get(element_id, "transform-scale", button->computed_style().transform_scale, box.time()), 1.5f, 0.001f));
  }
}

spec("Box applies transition lists with per-property durations") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* button = box.create("button", "cta");
    button->add_class("btn");
    root->append(button);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({cls("btn")}).set({
          {"opacity", "1"},
          {"transform", "translate(0, 0) scale(1)"},
          {"transition", "opacity 0.1s linear, transform 0.2s linear"},
      });
      layer.rule({cls("btn").state("hover")}).set({
          {"opacity", "0.2"},
          {"transform", "translate(20, 10) scale(1.5)"},
      });
      return layer;
    }()));
    box.update();

    const auto element_id = reinterpret_cast<std::uintptr_t>(button);
    button->set_hover(true);
    box.update();

    check(gUIkits::detail::MotionAccess::transitions(box).has_active(element_id, box.time()));

    box.update_time(100.0f);
    check(approx_eq(gUIkits::detail::MotionAccess::transitions(box).get(element_id, "opacity", button->computed_style().opacity, box.time()), 0.2f, 0.001f));
    check(approx_eq(gUIkits::detail::MotionAccess::transitions(box).get(element_id, "transform-x", button->computed_style().transform_x, box.time()), 10.0f, 0.02f));
    check(approx_eq(gUIkits::detail::MotionAccess::transitions(box).get(element_id, "transform-y", button->computed_style().transform_y, box.time()), 5.0f, 0.02f));
    check(approx_eq(gUIkits::detail::MotionAccess::transitions(box).get(element_id, "transform-scale", button->computed_style().transform_scale, box.time()), 1.25f, 0.02f));
    check(gUIkits::detail::MotionAccess::transitions(box).has_active(element_id, box.time()));

    box.update_time(100.0f);
    check_false(gUIkits::detail::MotionAccess::transitions(box).has_active(element_id, box.time()));
    check(approx_eq(gUIkits::detail::MotionAccess::transitions(box).get(element_id, "transform-x", button->computed_style().transform_x, box.time()), 20.0f, 0.001f));
    check(approx_eq(gUIkits::detail::MotionAccess::transitions(box).get(element_id, "transform-scale", button->computed_style().transform_scale, box.time()), 1.5f, 0.001f));
  }
}

spec("Box applies transition longhands with per-property delays") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* button = box.create("button", "cta");
    button->add_class("btn");
    root->append(button);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({cls("btn")}).set({
          {"opacity", "1"},
          {"transform", "translate(0, 0) scale(1)"},
          {"transition-property", "opacity, transform"},
          {"transition-duration", "0.1s, 0.2s"},
          {"transition-timing-function", "linear, linear"},
          {"transition-delay", "0ms, 50ms"},
      });
      layer.rule({cls("btn").state("hover")}).set({
          {"opacity", "0.2"},
          {"transform", "translate(20, 10) scale(1.5)"},
      });
      return layer;
    }()));
    box.update();

    const auto element_id = reinterpret_cast<std::uintptr_t>(button);
    button->set_hover(true);
    box.update();

    check(gUIkits::detail::MotionAccess::transitions(box).has_active(element_id, box.time()));

    box.update_time(100.0f);
    check(approx_eq(gUIkits::detail::MotionAccess::transitions(box).get(element_id, "opacity", button->computed_style().opacity, box.time()), 0.2f, 0.001f));
    check(approx_eq(gUIkits::detail::MotionAccess::transitions(box).get(element_id, "transform-x", button->computed_style().transform_x, box.time()), 5.0f, 0.03f));
    check(approx_eq(gUIkits::detail::MotionAccess::transitions(box).get(element_id, "transform-y", button->computed_style().transform_y, box.time()), 2.5f, 0.03f));
    check(approx_eq(gUIkits::detail::MotionAccess::transitions(box).get(element_id, "transform-scale", button->computed_style().transform_scale, box.time()), 1.125f, 0.03f));
    check(gUIkits::detail::MotionAccess::transitions(box).has_active(element_id, box.time()));

    box.update_time(150.0f);
    check_false(gUIkits::detail::MotionAccess::transitions(box).has_active(element_id, box.time()));
    check(approx_eq(gUIkits::detail::MotionAccess::transitions(box).get(element_id, "transform-x", button->computed_style().transform_x, box.time()), 20.0f, 0.001f));
    check(approx_eq(gUIkits::detail::MotionAccess::transitions(box).get(element_id, "transform-scale", button->computed_style().transform_scale, box.time()), 1.5f, 0.001f));
  }
}

spec("Box starts background-color transitions on pseudo state changes") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* button = box.create("button", "cta");
    button->add_class("btn");
    root->append(button);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({cls("btn")}).set({
          {"background-color", "#336699"},
          {"transition", "background-color 0.2s linear"},
      });
      layer.rule({cls("btn").state("hover")}).set("background-color", "#99cc33");
      return layer;
    }()));
    box.update();

    const auto element_id = reinterpret_cast<std::uintptr_t>(button);
    const auto* property = detail::style_property_descriptor(
        detail::StylePropertyId::BackgroundColor);
    check_not_null(property);
    if (!property) return;

    button->set_hover(true);
    box.update();

    check(gUIkits::detail::MotionAccess::transitions(box).has_active(element_id, box.time()));
    require_color(
        gUIkits::detail::MotionAccess::transitions(box).get_color(
            element_id, *property, button->computed_style().background_color,
            box.time()),
        0x33 / 255.0f, 0x66 / 255.0f, 0x99 / 255.0f);

    box.update_time(100.0f);
    require_color(
        gUIkits::detail::MotionAccess::transitions(box).get_color(
            element_id, *property, button->computed_style().background_color,
            box.time()),
        0.4f, 0.6f, 0.4f, 1.0f, 0.02f);

    box.update_time(100.0f);
    check_false(gUIkits::detail::MotionAccess::transitions(box).has_active(element_id, box.time()));
    require_color(
        gUIkits::detail::MotionAccess::transitions(box).get_color(
            element_id, *property, button->computed_style().background_color,
            box.time()),
        0x99 / 255.0f, 0xcc / 255.0f, 0x33 / 255.0f);
  }
}

spec("Box starts border-color transitions on pseudo state changes") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* button = box.create("button", "cta");
    button->add_class("btn");
    root->append(button);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({cls("btn")}).set({
          {"border-width", "1px"},
          {"border-color", "#224466"},
          {"transition", "border-color 0.2s linear"},
      });
      layer.rule({cls("btn").state("hover")}).set("border-color", "#88aa22");
      return layer;
    }()));
    box.update();

    const auto element_id = reinterpret_cast<std::uintptr_t>(button);
    const auto* property = detail::style_property_descriptor(
        detail::StylePropertyId::BorderColor);
    check_not_null(property);
    if (!property) return;

    button->set_hover(true);
    box.update();

    check(gUIkits::detail::MotionAccess::transitions(box).has_active(element_id, box.time()));
    require_color(
        gUIkits::detail::MotionAccess::transitions(box).get_color(
            element_id, *property, button->computed_style().border_color,
            box.time()),
        0x22 / 255.0f, 0x44 / 255.0f, 0x66 / 255.0f);

    box.update_time(100.0f);
    require_color(
        gUIkits::detail::MotionAccess::transitions(box).get_color(
            element_id, *property, button->computed_style().border_color,
            box.time()),
        85.0f / 255.0f, 119.0f / 255.0f, 68.0f / 255.0f, 1.0f,
        0.02f);

    box.update_time(100.0f);
    check_false(gUIkits::detail::MotionAccess::transitions(box).has_active(element_id, box.time()));
    require_color(
        gUIkits::detail::MotionAccess::transitions(box).get_color(
            element_id, *property, button->computed_style().border_color,
            box.time()),
        0x88 / 255.0f, 0xaa / 255.0f, 0x22 / 255.0f);
  }
}

spec("Box starts outline and ring transitions on focus-visible changes") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* field = box.create("input", "field");
    field->add_class("field");
    root->append(field);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({cls("field")}).set({
          {"outline", "none"},
          {"ring", "none"},
          {"transition", "outline-width 0.2s linear,\n          outline-offset 0.2s linear,\n          outline-color 0.2s linear,\n          ring-width 0.2s linear,\n          ring-offset 0.2s linear,\n          ring-color 0.2s linear,\n          ring-offset-color 0.2s linear"},
      });
      layer.rule({cls("field").state("focus-visible")}).set({
          {"outline", "2px solid #3366ff"},
          {"outline-offset", "4px"},
          {"ring", "6px rgba(16,32,48,0.5) 2px"},
          {"ring-offset-color", "#f8fafc"},
      });
      return layer;
    }()));
    box.update();

    const auto element_id = reinterpret_cast<std::uintptr_t>(field);
    const auto* outline_color = detail::style_property_descriptor(
        detail::StylePropertyId::OutlineColor);
    const auto* ring_color = detail::style_property_descriptor(
        detail::StylePropertyId::RingColor);
    const auto* ring_offset_color = detail::style_property_descriptor(
        detail::StylePropertyId::RingOffsetColor);
    check_not_null(outline_color);
    check_not_null(ring_color);
    check_not_null(ring_offset_color);
    if (!outline_color || !ring_color || !ring_offset_color) return;

    field->set_focus_visible(true);
    box.update();

    check(gUIkits::detail::MotionAccess::transitions(box).has_active(element_id, box.time()));
    check(approx_eq(gUIkits::detail::MotionAccess::transitions(box).get(
                        element_id, "outline-width",
                        field->computed_style().outline_width, box.time()),
                    0.0f, 0.001f));
    check(approx_eq(gUIkits::detail::MotionAccess::transitions(box).get(
                        element_id, "ring-width",
                        field->computed_style().ring_width, box.time()),
                    0.0f, 0.001f));

    box.update_time(100.0f);
    check(approx_eq(gUIkits::detail::MotionAccess::transitions(box).get(
                        element_id, "outline-width",
                        field->computed_style().outline_width, box.time()),
                    1.0f, 0.02f));
    check(approx_eq(gUIkits::detail::MotionAccess::transitions(box).get(
                        element_id, "outline-offset",
                        field->computed_style().outline_offset, box.time()),
                    2.0f, 0.02f));
    require_color(
        gUIkits::detail::MotionAccess::transitions(box).get_color(
            element_id, *outline_color, field->computed_style().outline_color,
            box.time()),
        (0x33 / 255.0f) * 0.5f, (0x66 / 255.0f) * 0.5f, 0.5f, 0.5f,
        0.02f);
    check(approx_eq(gUIkits::detail::MotionAccess::transitions(box).get(
                        element_id, "ring-width",
                        field->computed_style().ring_width, box.time()),
                    3.0f, 0.02f));
    check(approx_eq(gUIkits::detail::MotionAccess::transitions(box).get(
                        element_id, "ring-offset",
                        field->computed_style().ring_offset, box.time()),
                    1.0f, 0.02f));
    require_color(
        gUIkits::detail::MotionAccess::transitions(box).get_color(
            element_id, *ring_color, field->computed_style().ring_color,
            box.time()),
        8.0f / 255.0f, 16.0f / 255.0f, 24.0f / 255.0f, 0.25f,
        0.02f);
    require_color(
        gUIkits::detail::MotionAccess::transitions(box).get_color(
            element_id, *ring_offset_color,
            field->computed_style().ring_offset_color, box.time()),
        (0xf8 / 255.0f) * 0.5f, (0xfa / 255.0f) * 0.5f,
        (0xfc / 255.0f) * 0.5f, 0.5f, 0.02f);

    box.update_time(100.0f);
    check_false(gUIkits::detail::MotionAccess::transitions(box).has_active(element_id, box.time()));
    check(approx_eq(gUIkits::detail::MotionAccess::transitions(box).get(
                        element_id, "outline-width",
                        field->computed_style().outline_width, box.time()),
                    2.0f, 0.001f));
    check(approx_eq(gUIkits::detail::MotionAccess::transitions(box).get(
                        element_id, "outline-offset",
                        field->computed_style().outline_offset, box.time()),
                    4.0f, 0.001f));
    require_color(
        gUIkits::detail::MotionAccess::transitions(box).get_color(
            element_id, *outline_color, field->computed_style().outline_color,
            box.time()),
        0x33 / 255.0f, 0x66 / 255.0f, 1.0f, 1.0f);
    check(approx_eq(gUIkits::detail::MotionAccess::transitions(box).get(
                        element_id, "ring-width",
                        field->computed_style().ring_width, box.time()),
                    6.0f, 0.001f));
    check(approx_eq(gUIkits::detail::MotionAccess::transitions(box).get(
                        element_id, "ring-offset",
                        field->computed_style().ring_offset, box.time()),
                    2.0f, 0.001f));
    require_color(
        gUIkits::detail::MotionAccess::transitions(box).get_color(
            element_id, *ring_color, field->computed_style().ring_color,
            box.time()),
        16.0f / 255.0f, 32.0f / 255.0f, 48.0f / 255.0f, 0.5f);
    require_color(
        gUIkits::detail::MotionAccess::transitions(box).get_color(
            element_id, *ring_offset_color,
            field->computed_style().ring_offset_color, box.time()),
        0xf8 / 255.0f, 0xfa / 255.0f, 0xfc / 255.0f, 1.0f);
  }
}

spec("Box registers and samples CSS box-shadow animations at runtime") {
  it("runs") {
    const auto* shadow_color = detail::style_property_descriptor(
        detail::StylePropertyId::BoxShadowColor);
    check(shadow_color != nullptr);
    Box box(nullptr);
    auto* elem = box.create("div", "anim");
    box.set_root(elem);
    box.set_viewport(320.0f, 120.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.keyframe("shadow-in", {
          {"box-shadow-offset-x", {{0.0f, 0}, {1.0f, 0}}},
          {"box-shadow-offset-y", {{0.0f, 1}, {1.0f, 5}}},
          {"box-shadow-blur", {{0.0f, 2}, {1.0f, 10}}},
          {"box-shadow-spread", {{0.0f, 0}, {1.0f, 2}}},
          {"box-shadow-color", {{0.0f, "rgba(10, 20, 30, 0.2)"}, {1.0f, "rgba(110, 120, 130, 0.8)"}}}
      });
      layer.rule({id("anim")}).set({
          {"box-shadow", "0 1px 2px 0 rgba(10, 20, 30, 0.2)"},
          {"animation", "shadow-in 0.2s linear forwards"},
          {"width", "40px"},
          {"height", "20px"},
      });
      return layer;
    }()));
    box.update();

    const auto element_id = reinterpret_cast<std::uintptr_t>(elem);
    check(gUIkits::detail::MotionAccess::animations(box).has_active(element_id, box.time()));
    check(approx_eq(gUIkits::detail::MotionAccess::animations(box).get_float(
        element_id, *detail::style_property_descriptor(detail::StylePropertyId::BoxShadowOffsetY),
                                         elem->computed_style().shadow.offset_y,
                                         box.time()),
                    1.0f, 0.001f));
    check(approx_eq(gUIkits::detail::MotionAccess::animations(box).get_float(
        element_id, *detail::style_property_descriptor(detail::StylePropertyId::BoxShadowBlur),
                                         elem->computed_style().shadow.blur_radius,
                                         box.time()),
                    2.0f, 0.001f));

    box.update_time(100.0f);
    check(approx_eq(gUIkits::detail::MotionAccess::animations(box).get_float(
        element_id, *detail::style_property_descriptor(detail::StylePropertyId::BoxShadowOffsetY),
                                         elem->computed_style().shadow.offset_y,
                                         box.time()),
                    3.0f, 0.02f));
    check(approx_eq(gUIkits::detail::MotionAccess::animations(box).get_float(
        element_id, *detail::style_property_descriptor(detail::StylePropertyId::BoxShadowBlur),
                                         elem->computed_style().shadow.blur_radius,
                                         box.time()),
                    6.0f, 0.02f));
    check(approx_eq(gUIkits::detail::MotionAccess::animations(box).get_float(
        element_id, *detail::style_property_descriptor(detail::StylePropertyId::BoxShadowSpread),
                                         elem->computed_style().shadow.spread_radius,
                                         box.time()),
                    1.0f, 0.02f));
    require_color(
        gUIkits::detail::MotionAccess::animations(box).get_color(element_id, *shadow_color,
                                   elem->computed_style().shadow.color,
                                   box.time()),
        60.0f / 255.0f, 70.0f / 255.0f, 80.0f / 255.0f, 0.5f, 0.02f);
  }
}

spec("Box starts box-shadow transitions on pseudo state changes") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div");
    auto* card = box.create("div", "card");
    root->append(card);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("card")}).set({
          {"box-shadow", "0 1px 2px 0 rgba(10, 20, 30, 0.2)"},
          {"transition", "box-shadow 0.2s linear"},
      });
      layer.rule({id("card").state("hover")}).set("box-shadow", "0 5px 10px 2px rgba(110, 120, 130, 0.8)");
      return layer;
    }()));
    box.update();

    const auto element_id = reinterpret_cast<std::uintptr_t>(card);
    const auto* shadow_color = detail::style_property_descriptor(
        detail::StylePropertyId::BoxShadowColor);
    check_not_null(shadow_color);
    if (!shadow_color) return;

    card->set_hover(true);
    box.update();

    check(gUIkits::detail::MotionAccess::transitions(box).has_active(element_id, box.time()));
    check(approx_eq(gUIkits::detail::MotionAccess::transitions(box).get(
                        element_id, "box-shadow-offset-y",
                        card->computed_style().shadow.offset_y, box.time()),
                    1.0f, 0.001f));
    check(approx_eq(gUIkits::detail::MotionAccess::transitions(box).get(
                        element_id, "box-shadow-blur",
                        card->computed_style().shadow.blur_radius, box.time()),
                    2.0f, 0.001f));
    require_color(
        gUIkits::detail::MotionAccess::transitions(box).get_color(
            element_id, *shadow_color, card->computed_style().shadow.color,
            box.time()),
        10.0f / 255.0f, 20.0f / 255.0f, 30.0f / 255.0f, 0.2f);

    box.update_time(100.0f);
    check(approx_eq(gUIkits::detail::MotionAccess::transitions(box).get(
                        element_id, "box-shadow-offset-y",
                        card->computed_style().shadow.offset_y, box.time()),
                    3.0f, 0.02f));
    check(approx_eq(gUIkits::detail::MotionAccess::transitions(box).get(
                        element_id, "box-shadow-blur",
                        card->computed_style().shadow.blur_radius, box.time()),
                    6.0f, 0.02f));
    check(approx_eq(gUIkits::detail::MotionAccess::transitions(box).get(
                        element_id, "box-shadow-spread",
                        card->computed_style().shadow.spread_radius, box.time()),
                    1.0f, 0.02f));
    require_color(
        gUIkits::detail::MotionAccess::transitions(box).get_color(
            element_id, *shadow_color, card->computed_style().shadow.color,
            box.time()),
        60.0f / 255.0f, 70.0f / 255.0f, 80.0f / 255.0f, 0.5f,
        0.02f);

    box.update_time(100.0f);
    check_false(gUIkits::detail::MotionAccess::transitions(box).has_active(element_id, box.time()));
    check(approx_eq(gUIkits::detail::MotionAccess::transitions(box).get(
                        element_id, "box-shadow-offset-y",
                        card->computed_style().shadow.offset_y, box.time()),
                    5.0f, 0.001f));
    check(approx_eq(gUIkits::detail::MotionAccess::transitions(box).get(
                        element_id, "box-shadow-blur",
                        card->computed_style().shadow.blur_radius, box.time()),
                    10.0f, 0.001f));
    check(approx_eq(gUIkits::detail::MotionAccess::transitions(box).get(
                        element_id, "box-shadow-spread",
                        card->computed_style().shadow.spread_radius, box.time()),
                    2.0f, 0.001f));
    require_color(
        gUIkits::detail::MotionAccess::transitions(box).get_color(
            element_id, *shadow_color, card->computed_style().shadow.color,
            box.time()),
        110.0f / 255.0f, 120.0f / 255.0f, 130.0f / 255.0f, 0.8f);
  }
}

spec("StyleEngine applies overflow clipping from CSS") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div");
    auto* hidden = box.create("div", "hidden");
    auto* clipped = box.create("div", "clipped");
    auto* visible = box.create("div", "visible");
    root->append(hidden);
    root->append(clipped);
    root->append(visible);
    box.set_root(root);
    box.set_viewport(320.0f, 160.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"width", "300px"},
          {"height", "120px"},
      });
      layer.rule({id("hidden")}).set({
          {"overflow", "hidden"},
          {"clip-path", "inset(10px 20% 5px 4px round 8px)"},
          {"width", "100px"},
          {"height", "40px"},
      });
      layer.rule({id("clipped")}).set({
          {"overflow-x", "clip"},
          {"overflow-y", "clip"},
          {"width", "100px"},
          {"height", "40px"},
      });
      layer.rule({id("visible")}).set({
          {"overflow-x", "visible"},
          {"overflow-y", "visible"},
          {"width", "100px"},
          {"height", "40px"},
      });
      return layer;
    }()));
    box.update();

    check(hidden->computed_style().overflow_x == Overflow::Hidden);
    check(hidden->computed_style().overflow_y == Overflow::Hidden);
    check(hidden->computed_style().clip_path ==
          "inset(10px 20% 5px 4px round 8px)");
    check(hidden->computed_style().get_variable(Symbol("--clip-path")).empty());
    check(hidden->clip());
    check(approx_eq(hidden->clip_width(), 100.0f, 0.1f));
    check(approx_eq(hidden->clip_height(), 40.0f, 0.1f));

    check(clipped->computed_style().overflow_x == Overflow::Hidden);
    check(clipped->computed_style().overflow_y == Overflow::Hidden);
    check(clipped->clip());

    check(visible->computed_style().overflow_x == Overflow::Visible);
    check(visible->computed_style().overflow_y == Overflow::Visible);
    check_false(visible->clip());
  }
}

spec("StyleEngine applies box-sizing from CSS") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div");
    auto* border = box.create("div", "border");
    auto* content = box.create("div", "content");
    root->append(border);
    root->append(content);
    box.set_root(root);
    box.set_viewport(320.0f, 160.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("border")}).set({
          {"box-sizing", "border-box"},
          {"width", "100px"},
          {"height", "40px"},
      });
      layer.rule({id("content")}).set({
          {"box-sizing", "content-box"},
          {"width", "100px"},
          {"height", "40px"},
      });
      return layer;
    }()));
    box.update();

    check(border->computed_style().box_sizing == BoxSizing::BorderBox);
    check(content->computed_style().box_sizing == BoxSizing::ContentBox);
    check(border->box_sizing() == gUIkits::layout::BoxSizing::BorderBox);
    check(content->box_sizing() == gUIkits::layout::BoxSizing::ContentBox);
  }
}

spec("StyleEngine applies box-sizing to explicit dimensions") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div");
    auto* border = box.create("div", "border");
    auto* content = box.create("div", "content");
    root->append(border);
    root->append(content);
    box.set_root(root);
    box.set_viewport(360.0f, 240.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"display", "flex"},
          {"flex-direction", "column"},
          {"align-items", "start"},
          {"gap", "10px"},
          {"width", "320px"},
          {"height", "200px"},
      });
      layer.rule({
          {id("border")},
          {id("content")}
      }).set({
          {"width", "100px"},
          {"height", "50px"},
          {"padding", "10px 20px"},
          {"border-width", "5px"},
      });
      layer.rule({id("border")}).set("box-sizing", "border-box");
      layer.rule({id("content")}).set("box-sizing", "content-box");
      return layer;
    }()));
    box.update();

    check(approx_eq(border->layout_width(), 100.0f, 0.1f));
    check(approx_eq(border->layout_height(), 50.0f, 0.1f));
    check(approx_eq(content->layout_width(), 150.0f, 0.1f));
    check(approx_eq(content->layout_height(), 80.0f, 0.1f));
  }
}

spec("StyleEngine applies flex row and gap layout from CSS") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* a = box.create("div", "a");
    auto* b = box.create("div", "b");
    auto* c = box.create("div", "c");
    root->append(a);
    root->append(b);
    root->append(c);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"display", "flex"},
          {"flex-direction", "row"},
          {"gap", "10px"},
          {"width", "200px"},
          {"height", "60px"},
      });
      layer.rule({id("a")}).set({
          {"width", "30px"},
          {"height", "20px"},
      });
      layer.rule({id("b")}).set({
          {"width", "40px"},
          {"height", "20px"},
      });
      layer.rule({id("c")}).set({
          {"width", "50px"},
          {"height", "20px"},
      });
      return layer;
    }()));
    box.update();

    check(approx_eq(a->x(), 0.0f, 0.0));
    check(approx_eq(b->x(), 40.0f, 0.0));
    check(approx_eq(c->x(), 90.0f, 0.0));
    check(approx_eq(a->y(), 0.0f, 0.0));
    check(approx_eq(b->y(), 0.0f, 0.0));
    check(approx_eq(c->y(), 0.0f, 0.0));
    check(root->computed_style().display == Display::Flex);
    check(approx_eq(root->computed_style().gap, 10.0f, 0.0));
  }
}

spec("StyleEngine applies flex column layout from CSS") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* a = box.create("div", "a");
    auto* b = box.create("div", "b");
    auto* c = box.create("div", "c");
    root->append(a);
    root->append(b);
    root->append(c);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"display", "flex"},
          {"flex-direction", "column"},
          {"gap", "5px"},
          {"width", "120px"},
          {"height", "120px"},
      });
      layer.rule({id("a")}).set({
          {"width", "20px"},
          {"height", "20px"},
      });
      layer.rule({id("b")}).set({
          {"width", "30px"},
          {"height", "30px"},
      });
      layer.rule({id("c")}).set({
          {"width", "40px"},
          {"height", "40px"},
      });
      return layer;
    }()));
    box.update();

    check(approx_eq(a->x(), 0.0f, 0.0));
    check(approx_eq(b->x(), 0.0f, 0.0));
    check(approx_eq(c->x(), 0.0f, 0.0));
    check(approx_eq(a->y(), 0.0f, 0.0));
    check(approx_eq(b->y(), 25.0f, 0.0));
    check(approx_eq(c->y(), 60.0f, 0.0));
  }
}

spec("StyleEngine applies flex-wrap from CSS") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* a = box.create("div", "a");
    auto* b = box.create("div", "b");
    auto* c = box.create("div", "c");
    root->append(a);
    root->append(b);
    root->append(c);
    box.set_root(root);
    box.set_viewport(320.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"display", "flex"},
          {"flex-direction", "row"},
          {"flex-wrap", "wrap"},
          {"width", "100px"},
          {"height", "80px"},
      });
      layer.rule({
          {id("a")},
          {id("b")},
          {id("c")}
      }).set({
          {"width", "40px"},
          {"height", "20px"},
      });
      return layer;
    }()));
    box.update();

    check(approx_eq(a->x(), 0.0f, 0.1f));
    check(approx_eq(a->y(), 0.0f, 0.1f));
    check(approx_eq(b->x(), 40.0f, 0.1f));
    check(approx_eq(b->y(), 0.0f, 0.1f));
    check(approx_eq(c->x(), 0.0f, 0.1f));
    check(approx_eq(c->y(), 20.0f, 0.1f));
  }
}

spec("LayoutManager grows auto height for wrapped flex rows") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* a = box.create("div", "a");
    auto* b = box.create("div", "b");
    auto* c = box.create("div", "c");
    auto* after = box.create("div", "after");
    root->append(a);
    root->append(b);
    root->append(c);
    root->append(after);
    box.set_root(root);
    box.set_viewport(640.0f, 260.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"display", "flex"},
          {"flex-wrap", "wrap"},
          {"gap", "10px"},
          {"width", "220px"},
      });
      layer.rule({
          {id("a")},
          {id("b")},
          {id("c")}
      }).set({
          {"width", "100px"},
          {"height", "30px"},
      });
      layer.rule({id("after")}).set({
          {"width", "100px"},
          {"height", "20px"},
      });
      return layer;
    }()));
    box.update();

    check(approx_eq(a->y(), 0.0f, 0.1f));
    check(approx_eq(b->y(), 0.0f, 0.1f));
    check(approx_eq(c->y(), 40.0f, 0.1f));
    check(approx_eq(after->y(), 40.0f, 0.1f));
    check(approx_eq(root->layout_height(), 70.0f, 0.1f));
  }
}

spec("LayoutManager propagates the height of reflowed cards to following siblings") {
  it("relayouts nested columns after final flex widths wrap a label") {
    Box box(nullptr);
    auto* root = box.create("div", "report");
    auto* group = box.create("div", "group");
    auto* row = box.create("div", "metrics");
    auto* first = box.create("div", "first");
    auto* second = box.create("div", "second");
    auto* copy = box.create("div", "value");
    auto* next = box.create("div", "next");
    auto* after = box.create("div", "after");
    copy->set_text("alpha beta gamma delta");
    first->append(copy);
    row->append(first);
    row->append(second);
    group->append(row);
    group->append(next);
    root->append(group);
    root->append(after);
    box.set_root(root);
    box.set_viewport(220, 400);
    using namespace gUIkits::style;
    StyleLayerSpec layer;
    layer.rule({id("report")}).apply("flex flex-col w-full h-full gap-[8px]");
    layer.rule({id("group")}).apply("flex flex-col w-full gap-[6px] shrink-0");
    layer.rule({id("metrics")}).apply("flex flex-row w-full items-start gap-[8px] shrink-0");
    layer.rule({{id("first")},{id("second")}}).apply("flex flex-col w-full min-w-[0]").set("flex","1 1 0px");
    layer.rule({id("value")}).apply("text-[14px] shrink-0").set("line-height","1.5");
    layer.rule({{id("next")},{id("after")}}).apply("h-[20px] shrink-0");
    box.load_style_layer(std::move(layer));
    box.update();
    check(first->height() > 30);
    check(approx_eq(next->y(), row->height() + 6, .1f));
    check(approx_eq(after->y(), row->height() + 6 + 20 + 8, .1f));
    box.set_viewport(640, 400);
    box.update();
    check(first->height() < 30);
    check(approx_eq(after->y(), row->height() + 6 + 20 + 8, .1f));
  }
}

spec("LayoutManager reflows nested percentages after flex allocation") {
  it("uses the parent's final flex item width for descendants") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* rail = box.create("div", "rail");
    auto* workspace = box.create("div", "workspace");
    auto* panel = box.create("div", "panel");
    auto* grid = box.create("div", "grid");
    auto* first = box.create("div", "first");
    auto* second = box.create("div", "second");
    auto* host = box.create("div", "host");

    root->append(rail);
    root->append(workspace);
    workspace->append(panel);
    panel->append(grid);
    grid->append(first);
    grid->append(second);
    first->append(host);
    box.set_root(root);
    box.set_viewport(800.0f, 400.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"display", "flex"},
          {"flex-direction", "row"},
          {"align-items", "stretch"},
          {"width", "800px"},
          {"height", "400px"},
          {"gap", "20px"},
      });
      layer.rule({id("rail")}).set("width", "200px");
      layer.rule({id("workspace")}).set({
          {"display", "flex"},
          {"flex-direction", "column"},
          {"flex", "1"},
          {"min-width", "100px"},
          {"min-height", "0"},
      });
      layer.rule({
          {id("panel")},
          {id("grid")},
          {id("host")}
      }).set("width", "100%");
      layer.rule({id("grid")}).set({
          {"display", "flex"},
          {"flex-direction", "row"},
          {"flex-wrap", "wrap"},
          {"gap", "16px"},
      });
      layer.rule({
          {id("first")},
          {id("second")}
      }).set({
          {"display", "flex"},
          {"flex-direction", "column"},
          {"flex", "1 1 260px"},
          {"min-width", "0"},
      });
      layer.rule({id("host")}).set("min-height", "52px");
      return layer;
    }()));
    box.update();

    check(approx_eq(workspace->layout_width(), 580.0f, 0.1f));
    check(approx_eq(panel->layout_width(), 580.0f, 0.1f));
    check(approx_eq(grid->layout_width(), 580.0f, 0.1f));
    check(approx_eq(first->layout_width(), 282.0f, 0.1f));
    check(approx_eq(second->layout_width(), 282.0f, 0.1f));
    check(approx_eq(second->x(), 298.0f, 0.1f));
    check(approx_eq(host->layout_width(), 282.0f, 0.1f));
  }
}

spec("LayoutManager applies intrinsic size for auto-sized widget leaves") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* button = box.create_widget<ButtonWidget>("button", "button", "Save");
    root->append(button);
    box.set_root(root);
    box.set_viewport(640.0f, 240.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"display", "flex"},
          {"flex-direction", "column"},
          {"align-items", "start"},
          {"width", "320px"},
      });
      layer.rule({id("button")}).set("font-size", "14px");
      return layer;
    }()));
    box.update();

    check(button->layout_width() > 60.0f);
    check(button->layout_width() < 180.0f);
    check(button->layout_height() >= 30.0f);
  }
}

spec("StyleEngine applies row-gap and column-gap to flex main axis") {
  it("runs") {
    Box box(nullptr);

    auto* row = box.create("div", "row");
    auto* row_a = box.create("div", "row-a");
    auto* row_b = box.create("div", "row-b");
    row->append(row_a);
    row->append(row_b);

    auto* column = box.create("div", "column");
    auto* col_a = box.create("div", "col-a");
    auto* col_b = box.create("div", "col-b");
    column->append(col_a);
    column->append(col_b);

    auto* root = box.create("div", "root");
    root->append(row);
    root->append(column);
    box.set_root(root);
    box.set_viewport(400.0f, 220.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"display", "flex"},
          {"flex-direction", "column"},
          {"row-gap", "20px"},
          {"width", "400px"},
          {"height", "220px"},
      });
      layer.rule({id("row")}).set({
          {"display", "flex"},
          {"flex-direction", "row"},
          {"column-gap", "12px"},
          {"width", "200px"},
          {"height", "40px"},
      });
      layer.rule({id("column")}).set({
          {"display", "flex"},
          {"flex-direction", "column"},
          {"row-gap", "7px"},
          {"width", "120px"},
          {"height", "80px"},
      });
      layer.rule({
          {id("row-a")},
          {id("row-b")},
          {id("col-a")},
          {id("col-b")}
      }).set({
          {"width", "30px"},
          {"height", "20px"},
      });
      return layer;
    }()));
    box.update();

    check(approx_eq(row_b->x(), 42.0f, 0.1f));
    check(approx_eq(col_b->y(), 27.0f, 0.1f));
    check(approx_eq(column->y(), 60.0f, 0.1f));
  }
}

spec("StyleEngine applies basic grid columns and auto placement from CSS") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* a = box.create("div", "a");
    auto* b = box.create("div", "b");
    auto* c = box.create("div", "c");
    root->append(a);
    root->append(b);
    root->append(c);
    box.set_root(root);
    box.set_viewport(360.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"display", "grid"},
          {"grid-template-columns", "repeat(2, minmax(0, 1fr))"},
          {"gap", "10px"},
          {"width", "210px"},
          {"height", "120px"},
      });
      layer.rule({
          {id("a")},
          {id("b")},
          {id("c")}
      }).set("height", "20px");
      return layer;
    }()));
    box.update();

    check(approx_eq(a->x(), 0.0f, 0.1f));
    check(approx_eq(a->y(), 0.0f, 0.1f));
    check(approx_eq(a->layout_width(), 100.0f, 0.1f));

    check(approx_eq(b->x(), 110.0f, 0.1f));
    check(approx_eq(b->y(), 0.0f, 0.1f));
    check(approx_eq(b->layout_width(), 100.0f, 0.1f));

    check(approx_eq(c->x(), 0.0f, 0.1f));
    check(approx_eq(c->y(), 30.0f, 0.1f));
    check(approx_eq(c->layout_width(), 100.0f, 0.1f));
  }
}

spec("StyleEngine applies grid column spans from CSS") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* lead = box.create("div", "lead");
    auto* side = box.create("div", "side");
    auto* body = box.create("div", "body");
    root->append(lead);
    root->append(side);
    root->append(body);
    box.set_root(root);
    box.set_viewport(400.0f, 240.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"display", "grid"},
          {"grid-template-columns", "100px 100px 100px"},
          {"column-gap", "10px"},
          {"row-gap", "8px"},
          {"width", "320px"},
          {"height", "160px"},
      });
      layer.rule({id("lead")}).set({
          {"grid-column", "span 2"},
          {"height", "24px"},
      });
      layer.rule({
          {id("side")},
          {id("body")}
      }).set("height", "24px");
      return layer;
    }()));
    box.update();

    check(approx_eq(lead->x(), 0.0f, 0.1f));
    check(approx_eq(lead->y(), 0.0f, 0.1f));
    check(approx_eq(lead->layout_width(), 210.0f, 0.1f));

    check(approx_eq(side->x(), 220.0f, 0.1f));
    check(approx_eq(side->y(), 0.0f, 0.1f));
    check(approx_eq(side->layout_width(), 100.0f, 0.1f));

    check(approx_eq(body->x(), 0.0f, 0.1f));
    check(approx_eq(body->y(), 32.0f, 0.1f));
  }
}

spec("StyleEngine applies grid rows and explicit cell placement from CSS") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* top = box.create("div", "top");
    auto* middle = box.create("div", "middle");
    auto* pinned = box.create("div", "pinned");
    root->append(top);
    root->append(middle);
    root->append(pinned);
    box.set_root(root);
    box.set_viewport(400.0f, 260.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"display", "grid"},
          {"grid-template-columns", "repeat(2, 100px)"},
          {"grid-template-rows", "30px 40px"},
          {"row-gap", "10px"},
          {"column-gap", "12px"},
          {"width", "212px"},
          {"height", "120px"},
      });
      layer.rule({id("top")}).set("height", "20px");
      layer.rule({id("middle")}).set({
          {"grid-row", "2"},
          {"height", "20px"},
      });
      layer.rule({id("pinned")}).set({
          {"grid-column", "2"},
          {"grid-row", "2"},
          {"height", "20px"},
      });
      return layer;
    }()));
    box.update();

    check(approx_eq(top->x(), 0.0f, 0.1f));
    check(approx_eq(top->y(), 0.0f, 0.1f));
    check(approx_eq(top->layout_width(), 100.0f, 0.1f));

    check(approx_eq(middle->x(), 0.0f, 0.1f));
    check(approx_eq(middle->y(), 40.0f, 0.1f));

    check(approx_eq(pinned->x(), 112.0f, 0.1f));
    check(approx_eq(pinned->y(), 40.0f, 0.1f));
  }
}

spec("StyleEngine applies grid auto flow columns and implicit tracks from CSS") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* a = box.create("div", "a");
    auto* b = box.create("div", "b");
    auto* c = box.create("div", "c");
    root->append(a);
    root->append(b);
    root->append(c);
    box.set_root(root);
    box.set_viewport(400.0f, 240.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"display", "grid"},
          {"grid-template-rows", "20px 20px"},
          {"grid-auto-flow", "column"},
          {"grid-auto-columns", "60px"},
          {"row-gap", "5px"},
          {"column-gap", "10px"},
          {"width", "200px"},
          {"height", "80px"},
      });
      layer.rule({
          {id("a")},
          {id("b")},
          {id("c")}
      }).set("height", "20px");
      return layer;
    }()));
    box.update();

    check(approx_eq(a->x(), 0.0f, 0.1f));
    check(approx_eq(a->y(), 0.0f, 0.1f));
    check(approx_eq(a->layout_width(), 60.0f, 0.1f));

    check(approx_eq(b->x(), 0.0f, 0.1f));
    check(approx_eq(b->y(), 25.0f, 0.1f));
    check(approx_eq(b->layout_width(), 60.0f, 0.1f));

    check(approx_eq(c->x(), 70.0f, 0.1f));
    check(approx_eq(c->y(), 0.0f, 0.1f));
    check(approx_eq(c->layout_width(), 60.0f, 0.1f));
  }
}

spec("StyleEngine applies grid auto rows from CSS") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* first = box.create("div", "first");
    auto* second = box.create("div", "second");
    root->append(first);
    root->append(second);
    box.set_root(root);
    box.set_viewport(320.0f, 240.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"display", "grid"},
          {"grid-template-columns", "100px"},
          {"grid-auto-rows", "30px"},
          {"row-gap", "5px"},
          {"width", "100px"},
          {"height", "100px"},
      });
      layer.rule({
          {id("first")},
          {id("second")}
      }).set("height", "20px");
      return layer;
    }()));
    box.update();

    check(approx_eq(first->y(), 0.0f, 0.1f));
    check(approx_eq(second->y(), 35.0f, 0.1f));
  }
}

spec("StyleEngine maps inline display keywords to existing layout modes") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* inline_block = box.create("div", "inline-block");
    auto* inline_flex = box.create("div", "inline-flex");
    auto* inline_grid = box.create("div", "inline-grid");
    root->append(inline_block);
    root->append(inline_flex);
    root->append(inline_grid);
    box.set_root(root);
    box.set_viewport(320.0f, 120.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("inline-block")}).set("display", "inline-block");
      layer.rule({id("inline-flex")}).set("display", "inline-flex");
      layer.rule({id("inline-grid")}).set("display", "inline-grid");
      return layer;
    }()));
    box.update();

    check(inline_block->computed_style().display == Display::Block);
    check(inline_flex->computed_style().display == Display::Flex);
    check(inline_grid->computed_style().display == Display::Grid);
  }
}

spec("StyleEngine applies grid auto-fit tracks from CSS") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* first = box.create("div", "first");
    auto* second = box.create("div", "second");
    root->append(first);
    root->append(second);
    box.set_root(root);
    box.set_viewport(480.0f, 240.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"display", "grid"},
          {"grid-template-columns", "repeat(auto-fit, minmax(120px, 1fr))"},
          {"column-gap", "10px"},
          {"row-gap", "8px"},
          {"width", "400px"},
          {"height", "120px"},
      });
      layer.rule({
          {id("first")},
          {id("second")}
      }).set("height", "20px");
      return layer;
    }()));
    box.update();

    check(approx_eq(first->x(), 0.0f, 0.1f));
    check(approx_eq(first->layout_width(), 195.0f, 0.1f));
    check(approx_eq(second->x(), 205.0f, 0.1f));
    check(approx_eq(second->layout_width(), 195.0f, 0.1f));
  }
}

spec("StyleEngine applies grid auto-fill tracks from CSS") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* first = box.create("div", "first");
    auto* second = box.create("div", "second");
    root->append(first);
    root->append(second);
    box.set_root(root);
    box.set_viewport(480.0f, 240.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"display", "grid"},
          {"grid-template-columns", "repeat(auto-fill, minmax(120px, 1fr))"},
          {"column-gap", "10px"},
          {"row-gap", "8px"},
          {"width", "400px"},
          {"height", "120px"},
      });
      layer.rule({
          {id("first")},
          {id("second")}
      }).set("height", "20px");
      return layer;
    }()));
    box.update();

    check(approx_eq(first->x(), 0.0f, 0.1f));
    check(approx_eq(first->layout_width(), 126.67f, 0.2f));
    check(approx_eq(second->x(), 136.67f, 0.2f));
    check(approx_eq(second->layout_width(), 126.67f, 0.2f));
  }
}

spec("StyleEngine applies named grid template areas from CSS") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* header = box.create("div", "header");
    auto* sidebar = box.create("div", "sidebar");
    auto* content = box.create("div", "content");
    root->append(header);
    root->append(sidebar);
    root->append(content);
    box.set_root(root);
    box.set_viewport(520.0f, 280.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"display", "grid"},
          {"grid-template-columns", "120px 1fr"},
          {"grid-template-rows", "40px 60px"},
          {"grid-template-areas", "\"header header\"\n          \"sidebar content\""},
          {"column-gap", "10px"},
          {"row-gap", "8px"},
          {"width", "330px"},
          {"height", "120px"},
      });
      layer.rule({id("header")}).set({
          {"grid-area", "header"},
          {"height", "20px"},
      });
      layer.rule({id("sidebar")}).set({
          {"grid-area", "sidebar"},
          {"height", "30px"},
      });
      layer.rule({id("content")}).set({
          {"grid-area", "content"},
          {"height", "30px"},
      });
      return layer;
    }()));
    box.update();

    check(approx_eq(header->x(), 0.0f, 0.1f));
    check(approx_eq(header->y(), 0.0f, 0.1f));
    check(approx_eq(header->layout_width(), 330.0f, 0.1f));

    check(approx_eq(sidebar->x(), 0.0f, 0.1f));
    check(approx_eq(sidebar->y(), 48.0f, 0.1f));
    check(approx_eq(sidebar->layout_width(), 120.0f, 0.1f));

    check(approx_eq(content->x(), 130.0f, 0.1f));
    check(approx_eq(content->y(), 48.0f, 0.1f));
    check(approx_eq(content->layout_width(), 200.0f, 0.1f));
  }
}

spec("StyleEngine applies grid-area shorthand placement from CSS") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* card = box.create("div", "card");
    root->append(card);
    box.set_root(root);
    box.set_viewport(520.0f, 280.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"display", "grid"},
          {"grid-template-columns", "100px 100px 100px"},
          {"grid-template-rows", "30px 40px"},
          {"column-gap", "10px"},
          {"row-gap", "8px"},
          {"width", "320px"},
          {"height", "120px"},
      });
      layer.rule({id("card")}).set("grid-area", "1 / 2 / 3 / 4");
      return layer;
    }()));
    box.update();

    check(approx_eq(card->x(), 110.0f, 0.1f));
    check(approx_eq(card->y(), 0.0f, 0.1f));
    check(approx_eq(card->layout_width(), 210.0f, 0.1f));
    check(approx_eq(card->layout_height(), 78.0f, 0.1f));
  }
}

spec("StyleEngine distinguishes sparse and dense grid auto flow") {
  it("runs") {
    Box sparse_box(nullptr);
    auto* sparse_root = sparse_box.create("div", "root");
    auto* sparse_a = sparse_box.create("div", "a");
    auto* sparse_b = sparse_box.create("div", "b");
    auto* sparse_c = sparse_box.create("div", "c");
    sparse_root->append(sparse_a);
    sparse_root->append(sparse_b);
    sparse_root->append(sparse_c);
    sparse_box.set_root(sparse_root);
    sparse_box.set_viewport(420.0f, 180.0f);

    sparse_box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"display", "grid"},
          {"grid-template-columns", "100px 100px 100px"},
          {"grid-auto-rows", "20px"},
          {"grid-auto-flow", "row"},
          {"width", "300px"},
          {"height", "80px"},
      });
      layer.rule({
          {id("a")},
          {id("b")}
      }).set({
          {"grid-column", "span 2"},
          {"height", "20px"},
      });
      layer.rule({id("c")}).set("height", "20px");
      return layer;
    }()));
    sparse_box.update();

    check(approx_eq(sparse_a->x(), 0.0f, 0.1f));
    check(approx_eq(sparse_a->y(), 0.0f, 0.1f));
    check(approx_eq(sparse_b->x(), 0.0f, 0.1f));
    check(approx_eq(sparse_b->y(), 20.0f, 0.1f));
    check(approx_eq(sparse_c->x(), 200.0f, 0.1f));
    check(approx_eq(sparse_c->y(), 20.0f, 0.1f));

    Box dense_box(nullptr);
    auto* dense_root = dense_box.create("div", "root");
    auto* dense_a = dense_box.create("div", "a");
    auto* dense_b = dense_box.create("div", "b");
    auto* dense_c = dense_box.create("div", "c");
    dense_root->append(dense_a);
    dense_root->append(dense_b);
    dense_root->append(dense_c);
    dense_box.set_root(dense_root);
    dense_box.set_viewport(420.0f, 180.0f);

    dense_box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"display", "grid"},
          {"grid-template-columns", "100px 100px 100px"},
          {"grid-auto-rows", "20px"},
          {"grid-auto-flow", "row dense"},
          {"width", "300px"},
          {"height", "80px"},
      });
      layer.rule({
          {id("a")},
          {id("b")}
      }).set({
          {"grid-column", "span 2"},
          {"height", "20px"},
      });
      layer.rule({id("c")}).set("height", "20px");
      return layer;
    }()));
    dense_box.update();

    check(approx_eq(dense_a->x(), 0.0f, 0.1f));
    check(approx_eq(dense_a->y(), 0.0f, 0.1f));
    check(approx_eq(dense_b->x(), 0.0f, 0.1f));
    check(approx_eq(dense_b->y(), 20.0f, 0.1f));
    check(approx_eq(dense_c->x(), 200.0f, 0.1f));
    check(approx_eq(dense_c->y(), 0.0f, 0.1f));
  }
}

spec("StyleEngine applies grid self alignment and place-items from CSS") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* inherited = box.create("div", "inherited");
    auto* explicit_self = box.create("div", "explicit-self");
    root->append(inherited);
    root->append(explicit_self);
    box.set_root(root);
    box.set_viewport(400.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"place-items", "center end"},
          {"display", "grid"},
          {"grid-template-columns", "repeat(2, 100px)"},
          {"grid-template-rows", "40px"},
          {"column-gap", "12px"},
          {"width", "212px"},
          {"height", "40px"},
      });
      layer.rule({
          {id("inherited")},
          {id("explicit-self")}
      }).set({
          {"width", "40px"},
          {"height", "20px"},
      });
      layer.rule({id("explicit-self")}).set("place-self", "end center");
      return layer;
    }()));
    box.update();

    check(approx_eq(inherited->x(), 60.0f, 0.1f));
    check(approx_eq(inherited->y(), 10.0f, 0.1f));
    check(approx_eq(explicit_self->x(), 142.0f, 0.1f));
    check(approx_eq(explicit_self->y(), 20.0f, 0.1f));
  }
}

spec("StyleEngine applies place-content to grid track distribution from CSS") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* top = box.create("div", "top");
    auto* bottom = box.create("div", "bottom");
    root->append(top);
    root->append(bottom);
    box.set_root(root);
    box.set_viewport(400.0f, 240.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"place-content", "end center"},
          {"display", "grid"},
          {"grid-template-columns", "80px"},
          {"grid-template-rows", "20px 20px"},
          {"width", "240px"},
          {"height", "100px"},
      });
      layer.rule({
          {id("top")},
          {id("bottom")}
      }).set({
          {"width", "80px"},
          {"height", "20px"},
      });
      return layer;
    }()));
    box.update();

    check(approx_eq(top->x(), 80.0f, 0.1f));
    check(approx_eq(top->y(), 60.0f, 0.1f));
    check(approx_eq(bottom->x(), 80.0f, 0.1f));
    check(approx_eq(bottom->y(), 80.0f, 0.1f));
  }
}

spec("StyleEngine applies justify-content and align-items from CSS") {
  it("runs") {
    Box box(nullptr);
    auto* centered = box.create("div", "centered");
    auto* left = box.create("div", "left");
    auto* right = box.create("div", "right");
    centered->append(left);
    centered->append(right);

    auto* spaced = box.create("div", "spaced");
    auto* first = box.create("div", "first");
    auto* second = box.create("div", "second");
    auto* third = box.create("div", "third");
    spaced->append(first);
    spaced->append(second);
    spaced->append(third);

    auto* root = box.create("div", "root");
    root->append(centered);
    root->append(spaced);
    box.set_root(root);
    box.set_viewport(640.0f, 240.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"display", "flex"},
          {"flex-direction", "column"},
          {"align-items", "start"},
          {"gap", "20px"},
          {"width", "640px"},
          {"height", "240px"},
      });
      layer.rule({id("centered")}).set({
          {"display", "flex"},
          {"justify-content", "center"},
          {"align-items", "center"},
          {"width", "300px"},
          {"height", "100px"},
      });
      layer.rule({
          {id("left")},
          {id("right")}
      }).set("width", "50px");
      layer.rule({id("left")}).set("height", "20px");
      layer.rule({id("right")}).set("height", "40px");
      layer.rule({id("spaced")}).set({
          {"display", "flex"},
          {"justify-content", "space-between"},
          {"align-items", "end"},
          {"width", "300px"},
          {"height", "100px"},
      });
      layer.rule({
          {id("first")},
          {id("second")},
          {id("third")}
      }).set("width", "50px");
      layer.rule({id("first")}).set("height", "20px");
      layer.rule({id("second")}).set("height", "40px");
      layer.rule({id("third")}).set("height", "60px");
      return layer;
    }()));
    box.update();

    check(approx_eq(left->x(), 100.0f, 0.1f));
    check(approx_eq(right->x(), 150.0f, 0.1f));
    check(approx_eq(left->y(), 40.0f, 0.1f));
    check(approx_eq(right->y(), 30.0f, 0.1f));

    check(approx_eq(first->x(), 0.0f, 0.1f));
    check(approx_eq(second->x(), 125.0f, 0.1f));
    check(approx_eq(third->x(), 250.0f, 0.1f));
    check(approx_eq(first->y(), 80.0f, 0.1f));
    check(approx_eq(second->y(), 60.0f, 0.1f));
    check(approx_eq(third->y(), 40.0f, 0.1f));
  }
}

spec("StyleEngine accepts flex-start aliases for flex alignment") {
  it("runs") {
    Box box(nullptr);
    auto* row = box.create("div", "row");
    auto* a = box.create("div", "a");
    auto* b = box.create("div", "b");
    row->append(a);
    row->append(b);
    box.set_root(row);
    box.set_viewport(320.0f, 120.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("row")}).set({
          {"display", "flex"},
          {"justify-content", "flex-start"},
          {"align-items", "flex-start"},
          {"width", "300px"},
          {"height", "100px"},
      });
      layer.rule({id("a")}).set({
          {"width", "60px"},
          {"height", "20px"},
      });
      layer.rule({id("b")}).set({
          {"width", "40px"},
          {"height", "30px"},
      });
      return layer;
    }()));
    box.update();

    check(row->computed_style().justify_content == JustifyContent::Start);
    check(row->computed_style().align_items == AlignItems::Start);
    check(approx_eq(a->x(), 0.0f, 0.1f));
    check(approx_eq(b->x(), 60.0f, 0.1f));
    check(approx_eq(a->y(), 0.0f, 0.1f));
    check(approx_eq(b->y(), 0.0f, 0.1f));
  }
}

spec("StyleEngine applies flex grow shrink and basis from CSS") {
  it("runs") {
    Box box(nullptr);

    auto* grow = box.create("div", "grow");
    auto* grow_a = box.create("div", "grow-a");
    auto* grow_b = box.create("div", "grow-b");
    grow->append(grow_a);
    grow->append(grow_b);

    auto* shrink = box.create("div", "shrink");
    auto* shrink_a = box.create("div", "shrink-a");
    auto* shrink_b = box.create("div", "shrink-b");
    auto* shrink_c = box.create("div", "shrink-c");
    shrink->append(shrink_a);
    shrink->append(shrink_b);
    shrink->append(shrink_c);

    auto* basis = box.create("div", "basis");
    auto* basis_a = box.create("div", "basis-a");
    auto* basis_b = box.create("div", "basis-b");
    basis->append(basis_a);
    basis->append(basis_b);

    auto* root = box.create("div", "root");
    root->append(grow);
    root->append(shrink);
    root->append(basis);
    box.set_root(root);
    box.set_viewport(640.0f, 320.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"display", "flex"},
          {"flex-direction", "column"},
          {"align-items", "start"},
          {"gap", "20px"},
          {"width", "640px"},
          {"height", "320px"},
      });
      layer.rule({
          {id("grow")},
          {id("shrink")},
          {id("basis")}
      }).set({
          {"display", "flex"},
          {"flex-direction", "row"},
          {"height", "60px"},
      });
      layer.rule({id("grow")}).set("width", "300px");
      layer.rule({id("grow-a")}).set({
          {"width", "50px"},
          {"height", "20px"},
          {"flex-grow", "1"},
      });
      layer.rule({id("grow-b")}).set({
          {"width", "50px"},
          {"height", "20px"},
          {"flex-grow", "2"},
      });
      layer.rule({id("shrink")}).set("width", "100px");
      layer.rule({
          {id("shrink-a")},
          {id("shrink-b")},
          {id("shrink-c")}
      }).set({
          {"width", "50px"},
          {"height", "20px"},
          {"flex-shrink", "1"},
      });
      layer.rule({id("basis")}).set("width", "300px");
      layer.rule({id("basis-a")}).set({
          {"width", "50px"},
          {"height", "20px"},
          {"flex-basis", "100px"},
      });
      layer.rule({id("basis-b")}).set({
          {"width", "50px"},
          {"height", "20px"},
      });
      return layer;
    }()));
    box.update();

    check(approx_eq(grow_a->layout_width(), 116.666f, 1.0f));
    check(approx_eq(grow_b->layout_width(), 183.333f, 1.0f));
    check(approx_eq(grow_b->x(), 116.666f, 1.0f));

    check(approx_eq(shrink_a->layout_width(), 33.333f, 1.0f));
    check(approx_eq(shrink_b->layout_width(), 33.333f, 1.0f));
    check(approx_eq(shrink_c->layout_width(), 33.333f, 1.0f));
    check(approx_eq(shrink_b->x(), 33.333f, 1.0f));
    check(approx_eq(shrink_c->x(), 66.666f, 1.0f));

    check(approx_eq(basis_a->layout_width(), 100.0f, 0.1f));
    check(approx_eq(basis_b->x(), 100.0f, 0.1f));
  }
}

spec("StyleEngine applies space-around and space-evenly from CSS") {
  it("runs") {
    Box box(nullptr);

    auto* around = box.create("div", "around");
    auto* around_a = box.create("div", "around-a");
    auto* around_b = box.create("div", "around-b");
    around->append(around_a);
    around->append(around_b);

    auto* evenly = box.create("div", "evenly");
    auto* evenly_a = box.create("div", "evenly-a");
    auto* evenly_b = box.create("div", "evenly-b");
    evenly->append(evenly_a);
    evenly->append(evenly_b);

    auto* root = box.create("div", "root");
    root->append(around);
    root->append(evenly);
    box.set_root(root);
    box.set_viewport(640.0f, 240.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"display", "flex"},
          {"flex-direction", "column"},
          {"align-items", "start"},
          {"gap", "20px"},
          {"width", "640px"},
          {"height", "240px"},
      });
      layer.rule({
          {id("around")},
          {id("evenly")}
      }).set({
          {"display", "flex"},
          {"width", "300px"},
          {"height", "60px"},
      });
      layer.rule({id("around")}).set("justify-content", "space-around");
      layer.rule({id("evenly")}).set("justify-content", "space-evenly");
      layer.rule({
          {id("around-a")},
          {id("around-b")},
          {id("evenly-a")},
          {id("evenly-b")}
      }).set({
          {"width", "50px"},
          {"height", "20px"},
      });
      return layer;
    }()));
    box.update();

    check(approx_eq(around_a->x(), 50.0f, 0.1f));
    check(approx_eq(around_b->x(), 200.0f, 0.1f));
    check(approx_eq(evenly_a->x(), 66.666f, 1.0f));
    check(approx_eq(evenly_b->x(), 183.333f, 1.0f));
  }
}

spec("StyleEngine applies flex-end alignment from CSS") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* a = box.create("div", "a");
    auto* b = box.create("div", "b");
    root->append(a);
    root->append(b);
    box.set_root(root);
    box.set_viewport(400.0f, 120.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"display", "flex"},
          {"justify-content", "end"},
          {"width", "300px"},
          {"height", "60px"},
      });
      layer.rule({
          {id("a")},
          {id("b")}
      }).set({
          {"width", "50px"},
          {"height", "20px"},
      });
      return layer;
    }()));
    box.update();

    check(approx_eq(a->x(), 200.0f, 0.1f));
    check(approx_eq(b->x(), 250.0f, 0.1f));
  }
}

spec("StyleEngine accepts flex-end aliases for flex alignment") {
  it("runs") {
    Box box(nullptr);
    auto* row = box.create("div", "row");
    auto* a = box.create("div", "a");
    auto* b = box.create("div", "b");
    row->append(a);
    row->append(b);
    box.set_root(row);
    box.set_viewport(340.0f, 140.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("row")}).set({
          {"display", "flex"},
          {"justify-content", "flex-end"},
          {"align-items", "flex-end"},
          {"width", "300px"},
          {"height", "100px"},
      });
      layer.rule({id("a")}).set({
          {"width", "60px"},
          {"height", "20px"},
      });
      layer.rule({id("b")}).set({
          {"width", "40px"},
          {"height", "30px"},
      });
      return layer;
    }()));
    box.update();

    check(row->computed_style().justify_content == JustifyContent::End);
    check(row->computed_style().align_items == AlignItems::End);
    check(approx_eq(a->x(), 200.0f, 0.1f));
    check(approx_eq(b->x(), 260.0f, 0.1f));
    check(approx_eq(a->y(), 80.0f, 0.1f));
    check(approx_eq(b->y(), 70.0f, 0.1f));
  }
}

spec("StyleEngine applies align-self overrides from CSS") {
  it("runs") {
    Box box(nullptr);
    auto* row = box.create("div", "row");
    auto* auto_item = box.create("div", "auto");
    auto* end_item = box.create("div", "end");
    auto* center_item = box.create("div", "center");
    row->append(auto_item);
    row->append(end_item);
    row->append(center_item);
    box.set_root(row);
    box.set_viewport(360.0f, 140.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("row")}).set({
          {"display", "flex"},
          {"align-items", "flex-start"},
          {"width", "320px"},
          {"height", "100px"},
      });
      layer.rule({
          {id("auto")},
          {id("end")},
          {id("center")}
      }).set({
          {"width", "40px"},
          {"height", "20px"},
      });
      layer.rule({id("end")}).set("align-self", "flex-end");
      layer.rule({id("center")}).set("align-self", "center");
      return layer;
    }()));
    box.update();

    check(auto_item->align_self() == AlignSelf::Auto);
    check(end_item->align_self() == AlignSelf::End);
    check(center_item->align_self() == AlignSelf::Center);
    check(approx_eq(auto_item->y(), 0.0f, 0.1f));
    check(approx_eq(end_item->y(), 80.0f, 0.1f));
    check(approx_eq(center_item->y(), 40.0f, 0.1f));
  }
}

spec("StyleEngine applies align-self stretch from CSS") {
  it("runs") {
    Box box(nullptr);
    auto* row = box.create("div", "row");
    auto* a = box.create("div", "a");
    auto* b = box.create("div", "b");
    row->append(a);
    row->append(b);
    box.set_root(row);
    box.set_viewport(360.0f, 140.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("row")}).set({
          {"display", "flex"},
          {"align-items", "flex-start"},
          {"width", "320px"},
          {"height", "100px"},
      });
      layer.rule({id("a")}).set({
          {"width", "40px"},
          {"height", "20px"},
      });
      layer.rule({id("b")}).set({
          {"width", "40px"},
          {"height", "20px"},
          {"align-self", "stretch"},
      });
      return layer;
    }()));
    box.update();

    check(b->align_self() == AlignSelf::Stretch);
    check(approx_eq(a->layout_height(), 20.0f, 0.1f));
    check(approx_eq(b->layout_height(), 100.0f, 0.1f));
  }
}

spec("StyleEngine applies reverse flex directions from CSS") {
  it("runs") {
    Box box(nullptr);

    auto* row = box.create("div", "row");
    auto* row_a = box.create("div", "row-a");
    auto* row_b = box.create("div", "row-b");
    auto* row_c = box.create("div", "row-c");
    row->append(row_a);
    row->append(row_b);
    row->append(row_c);

    auto* column = box.create("div", "column");
    auto* column_a = box.create("div", "column-a");
    auto* column_b = box.create("div", "column-b");
    auto* column_c = box.create("div", "column-c");
    column->append(column_a);
    column->append(column_b);
    column->append(column_c);

    auto* root = box.create("div", "root");
    root->append(row);
    root->append(column);
    box.set_root(root);
    box.set_viewport(400.0f, 220.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"display", "flex"},
          {"flex-direction", "column"},
          {"align-items", "start"},
          {"gap", "20px"},
          {"width", "400px"},
          {"height", "220px"},
      });
      layer.rule({id("row")}).set({
          {"display", "flex"},
          {"flex-direction", "row-reverse"},
          {"gap", "10px"},
          {"width", "200px"},
          {"height", "60px"},
      });
      layer.rule({id("column")}).set({
          {"display", "flex"},
          {"flex-direction", "column-reverse"},
          {"gap", "5px"},
          {"width", "120px"},
          {"height", "120px"},
      });
      layer.rule({
          {id("row-a")},
          {id("row-b")},
          {id("row-c")}
      }).set({
          {"width", "30px"},
          {"height", "20px"},
      });
      layer.rule({
          {id("column-a")},
          {id("column-b")},
          {id("column-c")}
      }).set({
          {"width", "20px"},
          {"height", "20px"},
      });
      return layer;
    }()));
    box.update();

    check(approx_eq(row_a->x(), 170.0f, 0.1f));
    check(approx_eq(row_b->x(), 130.0f, 0.1f));
    check(approx_eq(row_c->x(), 90.0f, 0.1f));

    check(approx_eq(column_a->y(), 100.0f, 0.1f));
    check(approx_eq(column_b->y(), 75.0f, 0.1f));
    check(approx_eq(column_c->y(), 50.0f, 0.1f));
  }
}

spec("StyleEngine applies rtl direction to flex row semantics") {
  it("runs") {
    Box box(nullptr);

    auto* rtl_row = box.create("div", "rtl-row");
    auto* rtl_a = box.create("div", "rtl-a");
    auto* rtl_b = box.create("div", "rtl-b");
    auto* rtl_c = box.create("div", "rtl-c");
    rtl_row->append(rtl_a);
    rtl_row->append(rtl_b);
    rtl_row->append(rtl_c);

    auto* rtl_row_reverse = box.create("div", "rtl-row-reverse");
    auto* rev_a = box.create("div", "rev-a");
    auto* rev_b = box.create("div", "rev-b");
    auto* rev_c = box.create("div", "rev-c");
    rtl_row_reverse->append(rev_a);
    rtl_row_reverse->append(rev_b);
    rtl_row_reverse->append(rev_c);

    auto* root = box.create("div", "root");
    root->append(rtl_row);
    root->append(rtl_row_reverse);
    box.set_root(root);
    box.set_viewport(400.0f, 180.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"display", "flex"},
          {"flex-direction", "column"},
          {"align-items", "start"},
          {"gap", "20px"},
          {"width", "400px"},
          {"height", "180px"},
      });
      layer.rule({
          {id("rtl-row")},
          {id("rtl-row-reverse")}
      }).set({
          {"display", "flex"},
          {"direction", "rtl"},
          {"gap", "10px"},
          {"width", "200px"},
          {"height", "40px"},
      });
      layer.rule({id("rtl-row")}).set("flex-direction", "row");
      layer.rule({id("rtl-row-reverse")}).set("flex-direction", "row-reverse");
      layer.rule({
          {id("rtl-a")},
          {id("rtl-b")},
          {id("rtl-c")},
          {id("rev-a")},
          {id("rev-b")},
          {id("rev-c")}
      }).set({
          {"width", "30px"},
          {"height", "20px"},
      });
      return layer;
    }()));
    box.update();

    check(approx_eq(rtl_a->x(), 170.0f, 0.1f));
    check(approx_eq(rtl_b->x(), 130.0f, 0.1f));
    check(approx_eq(rtl_c->x(), 90.0f, 0.1f));

    check(approx_eq(rev_a->x(), 0.0f, 0.1f));
    check(approx_eq(rev_b->x(), 40.0f, 0.1f));
    check(approx_eq(rev_c->x(), 80.0f, 0.1f));
  }
}

spec("StyleEngine preserves margins in reverse flex layout") {
  it("runs") {
    Box box(nullptr);
    auto* row = box.create("div", "row");
    auto* a = box.create("div", "a");
    auto* b = box.create("div", "b");
    row->append(a);
    row->append(b);
    box.set_root(row);
    box.set_viewport(260.0f, 120.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("row")}).set({
          {"display", "flex"},
          {"flex-direction", "row-reverse"},
          {"width", "200px"},
          {"height", "60px"},
      });
      layer.rule({id("a")}).set({
          {"width", "30px"},
          {"height", "20px"},
          {"margin-left", "10px"},
          {"margin-right", "5px"},
      });
      layer.rule({id("b")}).set({
          {"width", "20px"},
          {"height", "20px"},
          {"margin-left", "4px"},
      });
      return layer;
    }()));
    box.update();

    check(approx_eq(a->x(), 160.0f, 0.1f));
    check(approx_eq(b->x(), 131.0f, 0.1f));
  }
}

spec("StyleEngine applies stretch alignment from CSS") {
  it("runs") {
    Box box(nullptr);

    auto* row = box.create("div", "row");
    auto* row_a = box.create("div", "row-a");
    auto* row_b = box.create("div", "row-b");
    row->append(row_a);
    row->append(row_b);

    auto* column = box.create("div", "column");
    auto* column_a = box.create("div", "column-a");
    auto* column_b = box.create("div", "column-b");
    column->append(column_a);
    column->append(column_b);

    auto* root = box.create("div", "root");
    root->append(row);
    root->append(column);
    box.set_root(root);
    box.set_viewport(640.0f, 260.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"display", "flex"},
          {"flex-direction", "column"},
          {"align-items", "start"},
          {"gap", "20px"},
          {"width", "640px"},
          {"height", "260px"},
      });
      layer.rule({id("row")}).set({
          {"display", "flex"},
          {"align-items", "stretch"},
          {"width", "300px"},
          {"height", "80px"},
      });
      layer.rule({id("column")}).set({
          {"display", "flex"},
          {"flex-direction", "column"},
          {"align-items", "stretch"},
          {"width", "120px"},
          {"height", "100px"},
      });
      layer.rule({
          {id("row-a")},
          {id("row-b")}
      }).set({
          {"width", "50px"},
          {"height", "10px"},
          {"align-self", "stretch"},
      });
      layer.rule({
          {id("column-a")},
          {id("column-b")}
      }).set({
          {"width", "20px"},
          {"height", "20px"},
          {"align-self", "stretch"},
      });
      return layer;
    }()));
    box.update();

    check(approx_eq(row_a->layout_height(), 80.0f, 0.1f));
    check(approx_eq(row_b->layout_height(), 80.0f, 0.1f));
    check(approx_eq(column_a->layout_width(), 120.0f, 0.1f));
    check(approx_eq(column_b->layout_width(), 120.0f, 0.1f));
  }
}

spec("StyleEngine applies padding and margin offsets in flex layout") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* a = box.create("div", "a");
    auto* b = box.create("div", "b");
    root->append(a);
    root->append(b);
    box.set_root(root);
    box.set_viewport(400.0f, 160.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"display", "flex"},
          {"align-items", "start"},
          {"padding", "10px 20px 30px 40px"},
          {"width", "300px"},
          {"height", "120px"},
      });
      layer.rule({id("a")}).set({
          {"width", "50px"},
          {"height", "20px"},
          {"margin", "5px 6px 7px 8px"},
      });
      layer.rule({id("b")}).set({
          {"width", "60px"},
          {"height", "20px"},
          {"margin-left", "4px"},
          {"margin-top", "3px"},
      });
      return layer;
    }()));
    box.update();

    check(approx_eq(a->x(), 48.0f, 0.1f));
    check(approx_eq(a->y(), 15.0f, 0.1f));
    check(approx_eq(b->x(), 108.0f, 0.1f));
    check(approx_eq(b->y(), 13.0f, 0.1f));
  }
}

spec("StyleEngine composes padding and gap in flex layout") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* a = box.create("div", "a");
    auto* b = box.create("div", "b");
    auto* c = box.create("div", "c");
    root->append(a);
    root->append(b);
    root->append(c);
    box.set_root(root);
    box.set_viewport(360.0f, 160.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"display", "flex"},
          {"align-items", "start"},
          {"gap", "15px"},
          {"padding", "10px 20px 30px 40px"},
          {"width", "320px"},
          {"height", "120px"},
      });
      layer.rule({
          {id("a")},
          {id("b")},
          {id("c")}
      }).set({
          {"width", "50px"},
          {"height", "20px"},
      });
      return layer;
    }()));
    box.update();

    check(approx_eq(root->computed_style().gap, 15.0f, 0.0));
    check(approx_eq(a->x(), 40.0f, 0.1f));
    check(approx_eq(b->x(), 105.0f, 0.1f));
    check(approx_eq(c->x(), 170.0f, 0.1f));
    check(approx_eq(a->y(), 10.0f, 0.1f));
    check(approx_eq(b->y(), 10.0f, 0.1f));
    check(approx_eq(c->y(), 10.0f, 0.1f));
  }
}

spec("StyleEngine composes column padding and gap in flex layout") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* a = box.create("div", "a");
    auto* b = box.create("div", "b");
    auto* c = box.create("div", "c");
    root->append(a);
    root->append(b);
    root->append(c);
    box.set_root(root);
    box.set_viewport(240.0f, 240.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"display", "flex"},
          {"flex-direction", "column"},
          {"align-items", "start"},
          {"gap", "12px"},
          {"padding", "10px 20px 30px 40px"},
          {"width", "200px"},
          {"height", "200px"},
      });
      layer.rule({
          {id("a")},
          {id("b")},
          {id("c")}
      }).set({
          {"width", "50px"},
          {"height", "20px"},
      });
      return layer;
    }()));
    box.update();

    check(approx_eq(root->computed_style().gap, 12.0f, 0.0));
    check(approx_eq(a->x(), 40.0f, 0.1f));
    check(approx_eq(b->x(), 40.0f, 0.1f));
    check(approx_eq(c->x(), 40.0f, 0.1f));
    check(approx_eq(a->y(), 10.0f, 0.1f));
    check(approx_eq(b->y(), 42.0f, 0.1f));
    check(approx_eq(c->y(), 74.0f, 0.1f));
  }
}

spec("StyleEngine applies supported flex shorthand forms from CSS") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* none = box.create("div", "none");
    auto* one = box.create("div", "one");
    auto* two = box.create("div", "two");
    auto* auto_item = box.create("div", "auto_item");
    auto* basis_item = box.create("div", "basis_item");
    root->append(none);
    root->append(one);
    root->append(two);
    root->append(auto_item);
    root->append(basis_item);
    box.set_root(root);
    box.set_viewport(800.0f, 120.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"display", "flex"},
          {"flex-direction", "row"},
          {"width", "700px"},
          {"height", "60px"},
      });
      layer.rule({id("none")}).set({
          {"width", "50px"},
          {"height", "20px"},
          {"flex", "none"},
      });
      layer.rule({id("one")}).set({
          {"height", "20px"},
          {"flex", "1"},
      });
      layer.rule({id("two")}).set({
          {"height", "20px"},
          {"flex", "2 0 0"},
      });
      layer.rule({id("auto_item")}).set({
          {"width", "50px"},
          {"height", "20px"},
          {"flex", "auto"},
      });
      layer.rule({id("basis_item")}).set({
          {"height", "20px"},
          {"flex", "1 1 50px"},
      });
      return layer;
    }()));
    box.update();

    check(none->computed_style().layout.has_flex_grow);
    check(approx_eq(none->computed_style().layout.flex_grow, 0.0f, 0.0));
    check(none->computed_style().layout.has_flex_shrink);
    check(approx_eq(none->computed_style().layout.flex_shrink, 0.0f, 0.0));
    check(none->computed_style().get_variable(Symbol("flex-grow"), "").empty());
    check(none->computed_style().get_variable(Symbol("flex-shrink"), "").empty());
    check(approx_eq(none->layout_width(), 50.0f, 0.1f));

    check(one->computed_style().layout.has_flex_grow);
    check(approx_eq(one->computed_style().layout.flex_grow, 1.0f, 0.0));
    check(one->computed_style().layout.has_flex_basis);
    check(!one->computed_style().layout.flex_basis_auto);
    check(approx_eq(one->computed_style().layout.flex_basis, 0.0f, 0.0));
    check(one->computed_style().get_variable(Symbol("flex-basis"), "").empty());
    check_false(one->flex_basis_auto());
    check(approx_eq(one->layout_width(), 110.0f, 1.0f));

    check(two->computed_style().layout.has_flex_grow);
    check(approx_eq(two->computed_style().layout.flex_grow, 2.0f, 0.0));
    check(two->computed_style().layout.has_flex_shrink);
    check(approx_eq(two->computed_style().layout.flex_shrink, 0.0f, 0.0));
    check(two->computed_style().layout.has_flex_basis);
    check(!two->computed_style().layout.flex_basis_auto);
    check(approx_eq(two->computed_style().layout.flex_basis, 0.0f, 0.0));
    check(approx_eq(two->layout_width(), 220.0f, 1.0f));

    check(auto_item->computed_style().layout.has_flex_grow);
    check(approx_eq(auto_item->computed_style().layout.flex_grow, 1.0f, 0.0));
    check(auto_item->computed_style().layout.has_flex_shrink);
    check(approx_eq(auto_item->computed_style().layout.flex_shrink, 1.0f, 0.0));
    check(approx_eq(auto_item->layout_width(), 160.0f, 1.0f));

    check(basis_item->computed_style().layout.has_flex_grow);
    check(approx_eq(basis_item->computed_style().layout.flex_grow, 1.0f, 0.0));
    check(basis_item->computed_style().layout.has_flex_shrink);
    check(approx_eq(basis_item->computed_style().layout.flex_shrink, 1.0f, 0.0));
    check(basis_item->computed_style().layout.has_flex_basis);
    check(!basis_item->computed_style().layout.flex_basis_auto);
    check(approx_eq(basis_item->computed_style().layout.flex_basis, 50.0f, 0.0));
    check(approx_eq(basis_item->layout_width(), 160.0f, 1.0f));

    check(approx_eq(none->x(), 0.0f, 0.1f));
    check(approx_eq(one->x(), 50.0f, 1.0f));
    check(approx_eq(two->x(), 160.0f, 1.0f));
    check(approx_eq(auto_item->x(), 380.0f, 1.0f));
    check(approx_eq(basis_item->x(), 540.0f, 1.0f));
  }
}

spec("Box resolves transition property aliases through the style registry") {
  it("runs") {
    Box box(nullptr);
    auto* elem = box.create("div", "target");
    box.set_root(elem);
    box.set_viewport(320.0f, 120.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("target")}).set({
          {"transform", "translate(0, 0)"},
          {"transition", "transformX 0.2s linear"},
      });
      layer.rule({id("target").state("hover")}).set("transform", "translate(20px, 10px)");
      return layer;
    }()));
    box.update();

    const auto* transform_x = detail::style_property_find("transform-x");
    check_not_null(transform_x);
    if (!transform_x) return;

    const auto element_id = reinterpret_cast<std::uintptr_t>(elem);
    elem->set_hover(true);
    box.update();
    box.update_time(100.0f);

    check(approx_eq(gUIkits::detail::MotionAccess::transitions(box).get_float(
                        element_id, *transform_x,
                        elem->computed_style().transform_x, box.time()),
                    10.0f, 0.02f));
    check(approx_eq(gUIkits::detail::MotionAccess::transitions(box).get(
                        element_id, "transform-y",
                        elem->computed_style().transform_y, box.time()),
                    10.0f, 0.001f));
  }
}

spec("Box derives transition all eligibility from registry metadata") {
  it("runs") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* elem = box.create("div", "target");
    auto* discrete = box.create("div", "discrete");
    root->append(elem);
    root->append(discrete);
    box.set_root(root);
    box.set_viewport(320.0f, 120.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("target")}).set({
          {"color", "rgba(20, 40, 60, 1)"},
          {"font-size", "10px"},
          {"transition", "all 0.2s linear"},
      });
      layer.rule({id("target").state("hover")}).set({
          {"color", "rgba(120, 140, 160, 0.5)"},
          {"font-size", "20px"},
      });
      layer.rule({id("discrete")}).set({
          {"visibility", "visible"},
          {"transition", "all 0.2s linear"},
      });
      layer.rule({id("discrete").state("hover")}).set("visibility", "hidden");
      return layer;
    }()));
    box.update();

    const auto* color = detail::style_property_find("color");
    const auto* font_size = detail::style_property_find("font-size");
    check_not_null(color);
    check_not_null(font_size);
    if (!color || !font_size) return;

    const auto element_id = reinterpret_cast<std::uintptr_t>(elem);
    const auto discrete_id = reinterpret_cast<std::uintptr_t>(discrete);
    elem->set_hover(true);
    discrete->set_hover(true);
    box.update();

    check(gUIkits::detail::MotionAccess::transitions(box).has_active(element_id, box.time()));
    check_false(gUIkits::detail::MotionAccess::transitions(box).has_active(discrete_id, box.time()));

    box.update_time(100.0f);
    check(approx_eq(gUIkits::detail::MotionAccess::transitions(box).get_float(
                        element_id, *font_size,
                        elem->computed_style().font_size, box.time()),
                    15.0f, 0.02f));
    const Color mid = gUIkits::detail::MotionAccess::transitions(box).get_color(
        element_id, *color, elem->computed_style().text_color, box.time());
    require_color(mid, 70.0f / 255.0f, 90.0f / 255.0f,
                  110.0f / 255.0f, 0.75f, 0.02f);
  }
}

spec("Box starts each reflected property once with its last matching definition") {
  it("runs") {
    Box box(nullptr);
    auto* elem = box.create("div", "target");
    box.set_root(elem);
    box.set_viewport(320.0f, 120.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("target")}).set({
          {"opacity", "1"},
          {"transition", "all 1s linear, opacity 0.1s linear"},
      });
      layer.rule({id("target").state("hover")}).set("opacity", "0.2");
      return layer;
    }()));
    box.update();

    const auto element_id = reinterpret_cast<std::uintptr_t>(elem);
    elem->set_hover(true);
    box.update();
    box.update_time(100.0f);

    check_false(gUIkits::detail::MotionAccess::transitions(box).has_active(element_id, box.time()));
    check(approx_eq(gUIkits::detail::MotionAccess::transitions(box).get(
                        element_id, "opacity",
                        elem->computed_style().opacity, box.time()),
                    0.2f, 0.001f));
  }
}

spec("Box preserves resolved custom background values for transitions") {
  it("runs") {
    Box box(nullptr);
    auto* elem = box.create("div", "target");
    box.set_root(elem);
    box.set_viewport(320.0f, 120.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("target")}).set({
          {"--surface-bg", "rgba(20, 40, 60, 1)"},
          {"background-color", "var(--surface-bg)"},
          {"transition", "background-color 0.2s linear"},
      });
      layer.rule({id("target").state("hover")}).set("--surface-bg", "rgba(120, 140, 160, 0.5)");
      return layer;
    }()));
    box.update();

    const auto* background = detail::style_property_find("background-color");
    check_not_null(background);
    if (!background) return;

    const auto element_id = reinterpret_cast<std::uintptr_t>(elem);
    elem->set_hover(true);
    box.update();
    box.update_time(100.0f);

    const Color mid = gUIkits::detail::MotionAccess::transitions(box).get_color(
        element_id, *background, elem->computed_style().background_color,
        box.time());
    require_color(mid, 70.0f / 255.0f, 90.0f / 255.0f,
                  110.0f / 255.0f, 0.75f, 0.02f);
  }
}

spec("StylePropertyRegistry exposes one canonical read-only catalog") {
  it("enumerates the same descriptors used by lookup aliases") {
    check(registered_style_property_count() > 0);
    for (std::size_t index = 0;
         index < registered_style_property_count(); ++index) {
      const auto* property = registered_style_property_at(index);
      check_not_null(property);
      if (!property) continue;
      check(property->id != RegisteredStylePropertyId::Unknown);
      check_not_null(property->css_name);
      check(find_registered_style_property(property->css_name) == property);
    }

    check(find_registered_style_property("color") ==
          find_registered_style_property("text-color"));
    check_null(find_registered_style_property("not-a-style-property"));
  }
}

spec("ComputedStyle stores typed LayoutStyle fields for LayoutManager") {
  it("populates typed flex and constraint fields and lays out without variable side channels") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* item = box.create("div", "item");
    root->add_child(item);
    box.set_root(root);
    box.set_viewport(400.0f, 300.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"display", "flex"},
          {"flex-wrap", "wrap"},
          {"row-gap", "12px"},
          {"column-gap", "16px"},
          {"width", "400px"},
          {"height", "300px"},
      });
      layer.rule({id("item")}).set({
          {"flex-grow", "2"},
          {"flex-shrink", "0.5"},
          {"flex-basis", "120px"},
          {"align-self", "center"},
          {"min-width", "140px"},
          {"max-width", "240px"},
          {"min-height", "40px"},
          {"max-height", "180px"},
          {"aspect-ratio", "2 / 1"},
      });
      return layer;
    }()));
    box.update();

    check_not_null(root);
    check_not_null(item);
    if (!root || !item) return;

    const auto& root_layout = root->computed_style().layout;
    check(root_layout.has_flex_wrap);
    check(root_layout.flex_wrap == FlexWrap::Wrap);
    check(root_layout.row_gap.kind == CssSizeKind::Length);
    check(approx_eq(root_layout.row_gap.value, 12.0f, 0.01f));
    check(root_layout.column_gap.kind == CssSizeKind::Length);
    check(approx_eq(root_layout.column_gap.value, 16.0f, 0.01f));

    const auto& item_layout = item->computed_style().layout;
    check(item_layout.has_flex_grow);
    check(approx_eq(item_layout.flex_grow, 2.0f, 0.01f));
    check(item_layout.has_flex_shrink);
    check(approx_eq(item_layout.flex_shrink, 0.5f, 0.01f));
    check(item_layout.has_flex_basis);
    check(!item_layout.flex_basis_auto);
    check(approx_eq(item_layout.flex_basis, 120.0f, 0.01f));
    check(item_layout.has_align_self);
    check(item_layout.align_self == AlignSelf::Center);
    check(approx_eq(item_layout.min_width.value, 140.0f, 0.01f));
    check(approx_eq(item_layout.max_width.value, 240.0f, 0.01f));
    check(approx_eq(item_layout.min_height.value, 40.0f, 0.01f));
    check(approx_eq(item_layout.max_height.value, 180.0f, 0.01f));
    check(item_layout.has_aspect_ratio);
    check(approx_eq(item_layout.aspect_ratio, 2.0f, 0.01f));

    // Clearing variables must not break layout constraints driven by typed LayoutStyle.
    gUIkits::detail::ElementStyleAccess::edit(*root).variables.clear();
    gUIkits::detail::ElementStyleAccess::edit(*item).variables.clear();
    LayoutManager::sync_to_flex(root, 400.0f, 300.0f);
    LayoutManager::perform_layout(root);
    check(item->layout_width() >= 140.0f - 0.5f);
    check(item->layout_width() <= 240.0f + 0.5f);
    check(approx_eq(item->layout_height(), item->layout_width() * 0.5f, 1.0f));
  }

  it("populates typed grid, container, and pointer-events fields without writing standard properties to variables") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* child = box.create("div", "child");
    auto* grandchild = box.create("div", "grandchild");
    child->add_child(grandchild);
    root->add_child(child);
    box.set_root(root);
    box.set_viewport(400.0f, 300.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"display", "grid"},
          {"grid-template-columns", "1fr 2fr"},
          {"grid-template-rows", "40px auto"},
          {"grid-template-areas", "\"nav main\""},
          {"grid-auto-flow", "column dense"},
          {"grid-auto-columns", "80px"},
          {"grid-auto-rows", "32px"},
          {"place-content", "space-between center"},
          {"place-items", "center end"},
          {"container-type", "inline-size"},
          {"container-name", "shell primary"},
          {"pointer-events", "none"},
      });
      layer.rule({id("child")}).set({
          {"grid-column", "1 / span 2"},
          {"grid-row", "2"},
          {"grid-area", "main"},
          {"place-self", "end start"},
      });
      layer.rule({id("grandchild")}).set("pointer-events", "auto");
      return layer;
    }()));
    box.update();

    const auto& root_style = root->computed_style();
    check(root_style.layout.grid_template_columns == "1fr 2fr");
    check(root_style.layout.grid_template_rows == "40px auto");
    check(root_style.layout.grid_template_areas == "\"nav main\"");
    check(root_style.layout.grid_auto_flow == GridAutoFlow::ColumnDense);
    check(root_style.layout.grid_auto_columns == "80px");
    check(root_style.layout.grid_auto_rows == "32px");
    check(root_style.layout.align_content == JustifyContent::SpaceBetween);
    check(root_style.justify_content == JustifyContent::Center);
    check(root_style.align_items == AlignItems::Center);
    check(root_style.layout.justify_items == AlignItems::End);
    check(root_style.container_type == ContainerType::InlineSize);
    check(root_style.container_names.size() == 2);
    check(root_style.container_names[0] == "shell");
    check(root_style.container_names[1] == "primary");
    check(root_style.pointer_events == PointerEvents::None);
    for (const char* standard_prop : {
             "grid-template-columns", "grid-template-rows",
             "grid-template-areas", "grid-auto-flow",
             "grid-auto-columns", "grid-auto-rows",
             "align-content", "justify-content",
             "align-items", "justify-items",
             "container-type", "container-name",
             "pointer-events"}) {
      check(root_style.get_variable(Symbol(standard_prop)).empty());
    }

    const auto& child_style = child->computed_style();
    check(child_style.layout.grid_column == "1 / span 2");
    check(child_style.layout.grid_row == "2");
    check(child_style.layout.grid_area == "main");
    check(child_style.layout.has_align_self);
    check(child_style.layout.align_self == AlignSelf::End);
    check(child_style.layout.has_justify_self);
    check(child_style.layout.justify_self == AlignSelf::Start);
    check(child_style.container_type == ContainerType::None);
    check(child_style.container_names.empty());
    check(child_style.pointer_events == PointerEvents::None);
    for (const char* standard_prop : {
             "grid-column", "grid-row", "grid-area",
             "align-self", "justify-self", "pointer-events"}) {
      check(child_style.get_variable(Symbol(standard_prop)).empty());
    }

    const auto& grandchild_style = grandchild->computed_style();
    check(grandchild_style.pointer_events == PointerEvents::Auto);
    check(grandchild_style.get_variable(Symbol("pointer-events")).empty());
  }
}

spec("LayoutManager avoids row-flex cross-axis inflation and tracks effective visibility") {
  it("keeps nested text wrappers inside row-flex headers compact across two-pass layout") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* header = box.create("header", "hdr");
    auto* heading = box.create("div", "heading");
    auto* title = box.create("h2", "title");
    title->set_text("3D Earth globe + Flights (ECharts-GL)");
    auto* sub = box.create("p", "sub");
    sub->set_text("Maps & Geo · Focused view");
    auto* btn = box.create("button", "action");
    btn->set_text("Back");
    heading->append(title);
    heading->append(sub);
    header->append(heading);
    header->append(btn);
    root->append(header);
    box.set_root(root);
    box.set_viewport(900.0f, 600.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"display", "flex"},
          {"flex-direction", "column"},
          {"width", "100%"},
          {"height", "100%"},
      });
      layer.rule({id("hdr")}).set({
          {"display", "flex"},
          {"flex-direction", "row"},
          {"align-items", "center"},
          {"justify-content", "space-between"},
          {"gap", "10px"},
      });
      layer.rule({id("heading")}).set({
          {"display", "flex"},
          {"flex-direction", "column"},
          {"flex", "1 1 auto"},
          {"gap", "2px"},
          {"min-width", "0"},
      });
      layer.rule({id("title")}).set("font-size", "18px");
      layer.rule({id("sub")}).set("font-size", "13px");
      layer.rule({id("action")}).set({
          {"width", "80px"},
          {"height", "32px"},
          {"flex-shrink", "0"},
      });
      return layer;
    }()));
    box.update();

    check(header->layout_height() > 24.0f);
    check(header->layout_height() < 76.0f);
    check(heading->layout_height() < 76.0f);
  }

  it("reports ancestor display:none and hidden via is_effectively_visible") {
    Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* parent = box.create("section", "parent");
    auto* child = box.create("div", "child");
    parent->append(child);
    root->append(parent);
    box.set_root(root);
    box.set_viewport(400.0f, 200.0f);

    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("parent").cls("hidden-cls")}).set("display", "none");
      layer.rule({id("child")}).set({
          {"display", "block"},
          {"width", "40px"},
          {"height", "20px"},
      });
      return layer;
    }()));
    box.update();
    check_true(child->is_visible());
    check_true(child->is_effectively_visible());

    parent->add_class("hidden-cls");
    box.update();
    check_true(child->is_visible());
    check_false(child->is_effectively_visible());

    parent->remove_class("hidden-cls");
    parent->set_attribute("hidden", "true");
    box.update();
    check_false(child->is_effectively_visible());
  }
}
