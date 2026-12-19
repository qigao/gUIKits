#pragma once

#include <memory>

namespace gUIkits::tree {
class Group;
}

namespace gUIkits {
class Widget;
}

namespace charts::ui {

class PlotScene;

/**
 * Adapt a shared scene tree into gUIkits's backend-neutral command stream.
 *
 * The widget owns the PlotScene lifetime. The supplied Group must be allocated
 * by that PlotScene and must not already be attached to another Scene.
 * The width and height set the widget's preferred size. The scene dimensions
 * define the logical canvas fitted into that space.
 */
std::unique_ptr<gUIkits::Widget> create_plot_widget(
    std::shared_ptr<PlotScene> instance,
    gUIkits::tree::Group* plot,
    float width,
    float height,
    bool perform_layout = true);

}  // namespace charts::ui
