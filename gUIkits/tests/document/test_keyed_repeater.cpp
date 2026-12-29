#include <gUIkits/core/box.h>
#include <gUIkits/core/element.h>
#include <gUIkits/keyed_repeater.h>

#include <gUIkits/json_value.h>
#include <tinytest.hpp>

#include <stdexcept>
#include <string>
#include <vector>

namespace {

struct Item {
  std::string key;
  std::string label;
};

gUIkits::UiRepeaterResult reconcile_items(gUIkits::UiKeyedRepeater& repeater,
                                         const std::vector<Item>& items) {
  return repeater.reconcile(
      items, [](const Item& item) { return item.key; },
      [](gUIkits::Box& box, const Item& item) {
        return box.create("div", item.key);
      },
      [](gUIkits::Element& element, const Item& item) {
        element.set_text(item.label);
      });
}

}  // namespace

spec("UiKeyedRepeater reconciles rectangle-tree children by stable key") {
  it("creates children in item order and updates item data") {
    gUIkits::Box box(nullptr);
    auto* container = box.create("div", "list");
    box.set_root(container);
    gUIkits::UiKeyedRepeater repeater(box, *container);

    const auto first = reconcile_items(
        repeater, {{"alpha", "Alpha"}, {"beta", "Beta"}});
    check_equal(first.created, 2);
    check_equal(first.reused, 0);
    check_equal(container->child_count(), 2);
    check_equal(container->child_at(0), repeater.find("alpha"));
    check_equal(container->child_at(1), repeater.find("beta"));

    reconcile_items(repeater, {{"alpha", "Updated"}, {"beta", "Beta"}});
    check_equal(repeater.find("alpha")->text(), "Updated");
  }

  it("reorders active keys without replacing element identity") {
    gUIkits::Box box(nullptr);
    auto* container = box.create("div", "list");
    gUIkits::UiKeyedRepeater repeater(box, *container);
    reconcile_items(repeater, {{"alpha", "Alpha"}, {"beta", "Beta"}});
    auto* alpha = repeater.find("alpha");
    auto* beta = repeater.find("beta");

    const auto result =
        reconcile_items(repeater, {{"beta", "Beta 2"}, {"alpha", "Alpha 2"}});
    check_equal(result.created, 0);
    check_equal(result.reused, 2);
    check_equal(result.moved, 2);
    check_equal(container->child_at(0), beta);
    check_equal(container->child_at(1), alpha);
  }

  it("retains removed keys and restores their element state") {
    gUIkits::Box box(nullptr);
    auto* container = box.create("div", "list");
    gUIkits::UiKeyedRepeater repeater(box, *container);
    reconcile_items(repeater, {{"alpha", "Alpha"}});
    auto* alpha = repeater.find("alpha");
    alpha->set_attribute("data-local", "kept");

    const auto removed = reconcile_items(repeater, {});
    check_equal(removed.retired, 1);
    check_equal(repeater.active_count(), 0);
    check_equal(repeater.retained_count(), 1);
    check_null(alpha->parent_elem());

    const auto restored = reconcile_items(repeater, {{"alpha", "Restored"}});
    check_equal(restored.reused, 1);
    check_equal(repeater.find("alpha"), alpha);
    check_equal(*alpha->attribute("data-local"), "kept");
    check_equal(alpha->text(), "Restored");
  }

  it("clears focus capture and interaction state when retiring a subtree") {
    gUIkits::Box box(nullptr);
    auto* container = box.create("div", "list");
    box.set_root(container);
    gUIkits::UiKeyedRepeater repeater(box, *container);
    reconcile_items(repeater, {{"alpha", "Alpha"}});
    auto* alpha = repeater.find("alpha");
    alpha->focusable = true;
    alpha->set_hover(true);
    alpha->set_active(true);
    box.set_focus(alpha);
    box.set_mouse_capture(alpha);

    repeater.clear();
    check_null(box.focused_element());
    check_null(box.capturing_element());
    check_false(alpha->is_focus());
    check_false(alpha->is_hover());
    check_false(alpha->is_active());
  }

  it("keeps Tailwind JIT synchronized with retired and restored subtrees") {
    gUIkits::Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* container = box.create("div", "list");
    root->append(container);
    box.set_root(root);
    box.set_viewport(100.0f, 100.0f);
    box.enable_utility_jit(gUIkits::JsonValue{
        {"tokens",
         {{"rounded-md",
           {{"kind", "decl"},
            {"decls", {{"border-radius", "0.375rem"}}}}}}}});
    gUIkits::UiKeyedRepeater repeater(box, *container);
    const std::vector<Item> items{{"alpha", "Alpha"}};
    const auto reconcile = [&] {
      return repeater.reconcile(
          items, [](const Item& item) { return item.key; },
          [](gUIkits::Box& owner, const Item& item) {
            auto* row = owner.create("div", item.key);
            row->add_class("rounded-md");
            return row;
          },
          [](gUIkits::Element& row, const Item& item) {
            row.set_text(item.label);
          });
    };

    reconcile();
    auto* alpha = repeater.find("alpha");
    box.update();
    check_within(alpha->computed_style().border_radius[0], 6.0f, 0.001f);

    repeater.clear();
    box.update();
    check_null(alpha->parent_elem());

    reconcile();
    box.update();
    check_equal(repeater.find("alpha"), alpha);
    check_within(alpha->computed_style().border_radius[0], 6.0f, 0.001f);
  }
}

spec("UiKeyedRepeater fails fast without corrupting managed structure") {
  it("rejects empty and duplicate keys before invoking callbacks") {
    gUIkits::Box box(nullptr);
    auto* container = box.create("div", "list");
    gUIkits::UiKeyedRepeater repeater(box, *container);
    int creates = 0;
    const auto run = [&](const std::vector<Item>& items) {
      return repeater.reconcile(
          items, [](const Item& item) { return item.key; },
          [&](gUIkits::Box& owner, const Item&) {
            ++creates;
            return owner.create("div");
          },
          [](gUIkits::Element&, const Item&) {});
    };

    check_throws_as(run({{"", "Empty"}}), std::invalid_argument);
    check_throws_as(run({{"same", "One"}, {"same", "Two"}}),
                    std::invalid_argument);
    check_equal(creates, 0);
    check_equal(container->child_count(), 0);
  }

  it("rejects capacity overflow before changing the current children") {
    gUIkits::Box box(nullptr);
    auto* container = box.create("div", "list");
    gUIkits::UiKeyedRepeater repeater(box, *container, 1);
    reconcile_items(repeater, {{"alpha", "Alpha"}});
    auto* alpha = repeater.find("alpha");

    check_throws_as(
        reconcile_items(repeater, {{"alpha", "Alpha"}, {"beta", "Beta"}}),
        std::length_error);
    check_equal(container->child_count(), 1);
    check_equal(container->child_at(0), alpha);
  }

  it("rejects invalid create results and non-Box containers") {
    gUIkits::Box box(nullptr);
    auto* container = box.create("div", "list");
    gUIkits::UiKeyedRepeater repeater(box, *container);
    const std::vector<Item> items{{"alpha", "Alpha"}};
    check_throws_as(
        repeater.reconcile(
            items, [](const Item& item) { return item.key; },
            [](gUIkits::Box&, const Item&) -> gUIkits::Element* { return nullptr; },
            [](gUIkits::Element&, const Item&) {}),
        std::invalid_argument);
    check_equal(container->child_count(), 0);

    gUIkits::Element unowned;
    check_throws_as(gUIkits::UiKeyedRepeater(box, unowned),
                    std::invalid_argument);
  }

  it("rejects container and retained elements under a different key") {
    gUIkits::Box box(nullptr);
    auto* container = box.create("div", "list");
    gUIkits::UiKeyedRepeater repeater(box, *container);
    reconcile_items(repeater, {{"alpha", "Alpha"}});
    auto* alpha = repeater.find("alpha");
    repeater.clear();
    const std::vector<Item> items{{"beta", "Beta"}};

    check_throws_as(
        repeater.reconcile(
            items, [](const Item& item) { return item.key; },
            [&](gUIkits::Box&, const Item&) { return alpha; },
            [](gUIkits::Element&, const Item&) {}),
        std::invalid_argument);
    check_throws_as(
        repeater.reconcile(
            items, [](const Item& item) { return item.key; },
            [&](gUIkits::Box&, const Item&) { return container; },
            [](gUIkits::Element&, const Item&) {}),
        std::invalid_argument);
    check_equal(repeater.active_count(), 0);
    check_equal(repeater.retained_count(), 1);
    check_equal(container->child_count(), 0);
  }

  it("rejects an initially non-empty container") {
    gUIkits::Box box(nullptr);
    auto* container = box.create("div", "list");
    container->append(box.create("div", "existing"));
    check_throws_as(gUIkits::UiKeyedRepeater(box, *container),
                    std::invalid_argument);
  }

  it("detects external direct-child changes before reconciliation") {
    gUIkits::Box box(nullptr);
    auto* container = box.create("div", "list");
    gUIkits::UiKeyedRepeater repeater(box, *container);
    reconcile_items(repeater, {{"alpha", "Alpha"}});
    auto* external = box.create("aside", "external");
    container->append(external);

    check_throws_as(reconcile_items(repeater, {{"alpha", "Alpha 2"}}),
                    std::logic_error);
    check_equal(container->child_count(), 2);
    check_equal(container->child_at(1), external);
  }

  it("detects direct-child changes made by callbacks before tree commit") {
    gUIkits::Box box(nullptr);
    auto* container = box.create("div", "list");
    gUIkits::UiKeyedRepeater repeater(box, *container);
    reconcile_items(repeater, {{"alpha", "Alpha"}});
    auto* alpha = repeater.find("alpha");
    const std::vector<Item> items{{"alpha", "Alpha"}, {"beta", "Beta"}};

    check_throws_as(
        repeater.reconcile(
            items, [](const Item& item) { return item.key; },
            [](gUIkits::Box& owner, const Item& item) {
              return owner.create("div", item.key);
            },
            [&](gUIkits::Element&, const Item& item) {
              if (item.key == "beta") {
                container->append(box.create("aside", "external"));
              }
            }),
        std::logic_error);
    check_equal(repeater.find("alpha"), alpha);
    check_equal(repeater.active_count(), 1);
    check_equal(repeater.retained_count(), 1);
    check_equal(container->child_count(), 2);
  }

  it("keeps the old child structure when an update callback throws") {
    gUIkits::Box box(nullptr);
    auto* container = box.create("div", "list");
    gUIkits::UiKeyedRepeater repeater(box, *container);
    reconcile_items(repeater, {{"alpha", "Alpha"}});
    auto* alpha = repeater.find("alpha");
    const std::vector<Item> items{{"alpha", "Mutated"}, {"beta", "Beta"}};

    check_throws_as(
        repeater.reconcile(
            items, [](const Item& item) { return item.key; },
            [](gUIkits::Box& owner, const Item& item) {
              return owner.create("div", item.key);
            },
            [](gUIkits::Element& element, const Item& item) {
              element.set_text(item.label);
              if (item.key == "beta") {
                throw std::runtime_error("update failed");
              }
            }),
        std::runtime_error);
    check_equal(container->child_count(), 1);
    check_equal(container->child_at(0), alpha);
    check_equal(alpha->text(), "Mutated");
    check_equal(repeater.active_count(), 1);
    check_equal(repeater.retained_count(), 1);
  }

  it("clear retires all active nodes") {
    gUIkits::Box box(nullptr);
    auto* container = box.create("div", "list");
    gUIkits::UiKeyedRepeater repeater(box, *container);
    reconcile_items(repeater, {{"alpha", "Alpha"}, {"beta", "Beta"}});

    const auto result = repeater.clear();
    check_equal(result.retired, 2);
    check_equal(result.active, 0);
    check_equal(result.retained, 2);
    check_equal(container->child_count(), 0);
  }

  it("destructor detaches managed children and preserves external children") {
    gUIkits::Box box(nullptr);
    auto* container = box.create("div", "list");
    auto* external = box.create("aside", "external");
    gUIkits::Element* alpha = nullptr;
    {
      gUIkits::UiKeyedRepeater repeater(box, *container);
      reconcile_items(repeater, {{"alpha", "Alpha"}});
      alpha = repeater.find("alpha");
      container->append(external);
    }

    check_null(alpha->parent_elem());
    check_equal(container->child_count(), 1);
    check_equal(container->child_at(0), external);
  }
}
