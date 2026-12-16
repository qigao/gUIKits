#pragma once

#include "gChart/zrender/element.h"

#include <algorithm>
#include <memory>
#include <vector>

namespace gChart::zr {

class Storage {
public:
    Storage() : root_(std::make_shared<Group>()) {
        root_->id = "zr-root";
    }

    Group* root() { return root_.get(); }
    const Group* root() const { return root_.get(); }

    void clear() {
        root_->removeAll();
        displayList_.clear();
        dirty_ = true;
    }

    void addRoot(std::shared_ptr<Element> el) {
        root_->add(std::move(el));
        dirty_ = true;
    }

    void markDirty() { dirty_ = true; }

    const std::vector<Displayable*>& getDisplayList() const {
        if (dirty_) rebuildDisplayList();
        return displayList_;
    }

    // Top-down hit testing (returns topmost non-silent Displayable containing (x, y))
    Displayable* pick(float x, float y) const {
        const auto& list = getDisplayList();
        for (auto it = list.rbegin(); it != list.rend(); ++it) {
            Displayable* d = *it;
            if (!d || d->silent || d->invisible || d->ignore) continue;
            if (d->contain(x, y)) return d;
        }
        return nullptr;
    }

    // Pick topmost Displayable that has datum metadata
    Displayable* pickDatum(float x, float y) const {
        const auto& list = getDisplayList();
        for (auto it = list.rbegin(); it != list.rend(); ++it) {
            Displayable* d = *it;
            if (!d || d->silent || d->invisible || d->ignore) continue;
            if (!d->ecData.hasDatum) continue;
            if (d->contain(x, y)) return d;
        }
        return nullptr;
    }

private:
    struct SortEntry {
        Displayable* el = nullptr;
        int zlevel = 0;
        int z = 0;
        int z2 = 0;
        std::size_t order = 0;
    };

    void collect(Element* el, std::vector<SortEntry>& out) const {
        if (!el || el->ignore) return;
        if (el->isGroup()) {
            auto* g = static_cast<Group*>(el);
            for (const auto& ch : g->children()) {
                collect(ch.get(), out);
            }
        } else {
            auto* d = static_cast<Displayable*>(el);
            if (!d->invisible) {
                out.push_back({d, d->zlevel, d->z, d->z2, out.size()});
            }
        }
    }

    void rebuildDisplayList() const {
        std::vector<SortEntry> entries;
        collect(root_.get(), entries);
        std::stable_sort(entries.begin(), entries.end(),
            [](const SortEntry& a, const SortEntry& b) {
                if (a.zlevel != b.zlevel) return a.zlevel < b.zlevel;
                if (a.z != b.z) return a.z < b.z;
                if (a.z2 != b.z2) return a.z2 < b.z2;
                return a.order < b.order;
            });
        displayList_.clear();
        displayList_.reserve(entries.size());
        for (const auto& e : entries) {
            displayList_.push_back(e.el);
        }
        dirty_ = false;
    }

    std::shared_ptr<Group> root_;
    mutable std::vector<Displayable*> displayList_;
    mutable bool dirty_ = true;
};

} // namespace gChart::zr
