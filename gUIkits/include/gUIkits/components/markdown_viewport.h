#pragma once

#include <gUIkits/export.h>

#include <gUIkits/core/element.h>
#include <algorithm>
#include <cstddef>
#include <string_view>

namespace gUIkits {

// Block window for MarkdownWidget clients. Supply monotonically increasing
// block tops and a final sentinel at the document height. The caller retains
// the source/index and projects [first, end) on change, so parsers can keep
// complete lists, tables and code fences together. No elements are retained.
class GUIKITS_API MarkdownViewport {
public:
    // Soft limit for an oversized paragraph. The caller supplies plain
    // prose beginning at a grapheme boundary, never a code fence or table.
    static std::size_t prose_chunk_size(std::string_view text, std::size_t target = 512);

    std::size_t first = 0;
    std::size_t end = 0;

    template<class Top>
    bool update_range(Element& host, std::size_t count, Top top) {
        if (pending_bottom_ >= 0) {
            if (host.scroll_y() >= pending_bottom_ - 1)
                host.set_scroll_offset(0, host.max_scroll_y());
            pending_bottom_ = -1;
        }
        const float y = host.scroll_y();
        const bool at_bottom = end && y > 0 && y >= host.max_scroll_y() - 1;
        const bool changed = select_range(y, host.height(), count, top);
        if (changed && at_bottom && count && end == count) pending_bottom_ = y;
        return changed;
    }

    // Keep an overscan margin to avoid remounting on each wheel event.
    // Callers reset the viewport when replacing the source block index.
    template<class Top>
    bool select_range(float y, float height, std::size_t count, Top top) {
        if (!count) {
            const bool changed = end != 0;
            first = end = 0;
            pending_bottom_ = -1;
            return changed;
        }
        const float viewport = height > 0 ? std::max(360.0f, height) : 600.0f;
        if (end && end <= count && (!first || y >= top(first) + viewport * 0.25f) &&
            (end == count || y + viewport * 1.25f <= top(end))) return false;

        auto index = [&](float offset) {
            std::size_t lo = 0, hi = count;
            while (lo + 1 < hi) {
                const auto mid = lo + (hi - lo) / 2;
                if (top(mid) <= offset) lo = mid;
                else hi = mid;
            }
            return lo;
        };
        const auto from = index(std::max(0.0f, y - viewport * 0.65f));
        const auto until = index(y + viewport * 1.65f) + 1;
        if (first == from && end == until) return false;
        first = from;
        end = until;
        return true;
    }

private:
    float pending_bottom_ = -1;
};

} // namespace gUIkits
