#pragma once

#include <memory>

namespace stun::tree {
class Group;
}

namespace flexUI {
class Widget;
}

namespace charts::ui {

class PlotScene;

/**
 * Adapt a shared scene tree into flexUI's backend-neutral command stream.
 *
 * The widget owns the PlotScene lifetime. The supplied Group must be allocated
 * by that PlotScene and must not already be attached to another Scene.
 */
std::unique_ptr<flexUI::Widget> create_plot_widget(
    std::shared_ptr<PlotScene> instance,
    stun::tree::Group* plot,
    float width,
    float height,
    bool perform_layout = true);

}  // namespace charts::ui
