#include <gUIkits/components/pagination_widget.h>
#include <gUIkits/detail/css_render_transform.h>
#include <gUIkits/event.h>
#include <gUIkits/text_layout.h>
#include "components/common/part_style.h"

namespace gUIkits {
namespace {

// The visible window and hit boxes are derived from the current model.
// Generate at most the slots that intersect the host, even for INT_MAX pages.
enum class Slot { Previous, Number, Ellipsis, Next };

struct PageLayout {
    float width, height, gap, top;
    PageLayout(const Element& host, const Element* page) {
        width = detail::part_width(page, detail::part_height(page, 32));
        height = detail::part_height(page, width);
        const auto& style = host.computed_style();
        const auto& column = style.layout.column_gap;
        gap = std::max(0.f, column.kind == CssSizeKind::Length ? column.value :
                             page ? style.gap : 4.f);
        top = (host.height() - height) * .5f;
    }

    template<class Visit>
    void each(const PaginationWidget& pages, float limit, Visit visit) const {
        if (width <= 0 || height <= 0) return;
        const int total = pages.total_pages(), current = pages.current_page();
        float x = 0;
        int index = 0;
        const auto slot = [&](Slot type, int page) {
            if (x >= limit) return false;
            visit(type, index++, page, x);
            x += width + gap;
            return true;
        };
        if (pages.show_prev_next()) slot(Slot::Previous, current > 1 ? current - 1 : 0);
        slot(Slot::Number, 1);
        if (total > 1) {
            const int count = std::min(total - 2, pages.visible_pages());
            const int start = std::clamp(current - count / 2, 2, total - count);
            if (start > 2) slot(Slot::Ellipsis, 0);
            for (int page = start; page < start + count; ++page)
                if (!slot(Slot::Number, page)) return;
            if (start + count < total) slot(Slot::Ellipsis, 0);
            slot(Slot::Number, total);
        }
        if (pages.show_prev_next()) slot(Slot::Next, current < total ? current + 1 : 0);
    }
};

} // namespace

PaginationWidget::PaginationWidget(int total_pages, int current_page)
    : total_pages_(std::max(1, total_pages)),
      current_page_(std::clamp(current_page, 1, total_pages_)) {}

void PaginationWidget::build_semantic_tree() {
    for (const char* name : {"page", "previous", "next", "current", "highlight", "disabled", "ellipsis"})
        detail::virtual_part(create_part("page-part", name));
}

void PaginationWidget::pages_changed() {
    sync_host_semantics();
    hovered_index_ = -1;
    if (auto* host = host_element()) host->mark_paint_dirty();
}

void PaginationWidget::sync_host_semantics() {
    set_host_attribute("role", "navigation");
    set_host_attribute("aria-label", "Pagination");
    set_host_attribute("data-current-page", std::to_string(current_page_));
    set_host_attribute("data-total-pages", std::to_string(total_pages_));
    set_host_attribute("data-visible-pages", std::to_string(visible_pages_));
    set_host_boolean_attribute("data-can-prev", current_page_ > 1);
    set_host_boolean_attribute("data-can-next", current_page_ < total_pages_);
    if (total_pages_ <= 1) {
        set_host_attribute("data-state", "single");
    } else if (current_page_ <= 1) {
        set_host_attribute("data-state", "start");
    } else if (current_page_ >= total_pages_) {
        set_host_attribute("data-state", "end");
    } else {
        set_host_attribute("data-state", "middle");
    }
}

void PaginationWidget::set_total_pages(int pages) {
    total_pages_ = std::max(1, pages);
    current_page_ = std::min(current_page_, total_pages_);
    pages_changed();
}

void PaginationWidget::set_current_page(int page) {
    const int next = std::clamp(page, 1, total_pages_);
    if (next == current_page_) return;
    current_page_ = next;
    pages_changed();
    if (page_change_callback_) page_change_callback_(next);
}

void PaginationWidget::set_visible_pages(int count) {
    visible_pages_ = std::max(1, count);
    pages_changed();
}

void PaginationWidget::set_show_prev_next(bool show) {
    show_prev_next_ = show;
    pages_changed();
}

void PaginationWidget::emit_render_commands(const Element& elem, RenderCommandList& out) {
    const auto* page = part("page");
    const auto& host = elem.computed_style();
    const auto& text = page ? page->computed_style() : host;
    const PageLayout layout(elem, page);
    const auto base = detail::part_fill(page, Color::White);
    const auto ink = detail::part_ink(page, detail::control_ink(host, color_from_u8(55,65,81,255)));
    const auto border = detail::part_border(page, color_from_u8(209,213,219,255));
    const float radius = detail::part_radius(page, 4);
    const float stroke = detail::part_stroke(page, 1);
    layout.each(*this, elem.width(), [&](Slot type, int index, int target, float x) {
        const bool ellipsis = type == Slot::Ellipsis;
        const bool current = type == Slot::Number && target == current_page_;
        const auto* button = type == Slot::Previous ? part("previous") :
                             type == Slot::Next ? part("next") : ellipsis ? part("ellipsis") : nullptr;
        Color fill = detail::part_fill(button, base);
        Color color = detail::part_ink(button, ink);
        const Element* state = nullptr;
        if (!ellipsis && (!target || elem.has_state("disabled"))) {
            state = part("disabled");
            color = color_from_u8(156,163,175,255);
        } else if (current) {
            state = part("current");
            fill = color_from_u8(59,130,246,255);
            color = Color::White;
        } else if (!ellipsis && index == hovered_index_) {
            state = part("highlight");
            fill = color_from_u8(243,244,246,255);
        }
        const auto edge = detail::part_border(state, detail::part_border(button, border));
        const float line = ellipsis ? 0 : detail::part_stroke(state, detail::part_stroke(button, stroke));
        out.draw_rect(x, layout.top, layout.width, layout.height,
                      detail::part_radius(state, detail::part_radius(button, radius)),
                      Paint::solid(detail::part_fill(state, fill)),
                      line > 0 ? Paint::solid(edge) : Paint::none(), line);
        const std::string label = type == Slot::Previous ? "<" : type == Slot::Next ? ">" :
                                  ellipsis ? "..." : std::to_string(target);
        const auto width = approximate_segmented_text_width(&text, label);
        out.draw_text(label, x + (layout.width - width) / 2,
                      layout.top + (layout.height - text.font_size) / 2,
                      text.font_family, text.font_size, text.font_weight >= FontWeight::Bold,
                      detail::part_ink(state, color));
    });
}

bool PaginationWidget::handle_event(const Event& event, Element& elem) {
    if (elem.has_state("disabled")) return false;
    if (event.type == EventType::KeyDown && elem.has_state("focus")) {
        if (event.key == KeyCode::Home) set_current_page(1);
        else if (event.key == KeyCode::End) set_current_page(total_pages_);
        else if (event.key == KeyCode::Left) set_current_page(current_page_ - 1);
        else if (event.key == KeyCode::Right) {
            if (current_page_ < total_pages_) set_current_page(current_page_ + 1);
        } else return false;
        return true;
    }
    const bool press = event.type == EventType::MouseDown && event.button == MouseButton::Left;
    if (!press && event.type != EventType::MouseMove && event.type != EventType::MouseLeave)
        return false;
    const auto local = detail::css_render_to_local(&elem, graphics::Vec2(event.x, event.y));
    const PageLayout layout(elem, part("page"));
    int hit = -1, destination = 0;
    if (event.type != EventType::MouseLeave && local.x >= 0 && local.x < elem.width() &&
        local.y >= std::max(0.f, layout.top) && local.y < std::min(elem.height(), layout.top + layout.height)) {
        layout.each(*this, elem.width(), [&](Slot, int index, int page, float x) {
            if (page && local.x >= x && local.x < x + layout.width) {
                hit = index;
                destination = page;
            }
        });
    }
    if (press) {
        if (destination == 0 || destination == current_page_) return false;
        set_current_page(destination);
        return true;
    }
    if (hovered_index_ != hit) {
        hovered_index_ = hit;
        elem.mark_paint_dirty();
    }
    return false;
}

} // namespace gUIkits
