#pragma once

#include <gUIkits/core/widget.h>

#include <deque>

namespace tango_demo {

class ProgressHistoryWidget final : public gUIkits::Widget {
public:
    const char* type_name() const override { return "ProgressHistory"; }
    void emit_render_commands(const gUIkits::Element& element,
                              gUIkits::RenderCommandList& commands) override;

    void append(int percent);
    void clear();

private:
    std::deque<int> samples_;
};

} // namespace tango_demo
