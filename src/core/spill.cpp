#include "core/spill.h"

#include "core/persistence.h"

namespace ae {

void SpillGlow::clear() {
    trail_.clear();
    rest_.clear();
    lit_ = {};
}

bool SpillGlow::apply(std::vector<uint32_t>& light, SpillBox& box, int w, int h, int k, int level, float dt) {
    if (level <= 0) {
        clear();
        return !box.empty();
    }
    const int m = kSpillMargin * k;
    const size_t wide = size_t(w + 2 * m), n = wide * size_t(h + 2 * m);
    if (trail_.size() != n || w != w_) {
        trail_.assign(n, 0);
        rest_.assign(n, 0);
        lit_ = {};
        w_ = w;
    }
    // What is lit now and what still fades.
    SpillBox all = lit_;
    if (!box.empty()) all.add(box.x0, box.y0, box.x1, box.y1);
    if (all.empty()) return false;
    if (all.width() != box.width() || all.height() != box.height()) {
        wider_.assign(size_t(all.width()) * size_t(all.height()), 0);
        for (int y = box.y0; y < box.y1; ++y) {
            const auto from = light.begin() + ptrdiff_t(y - box.y0) * box.width();
            std::copy(from, from + box.width(), wider_.begin() + ptrdiff_t(y - all.y0) * all.width() + (box.x0 - all.x0));
        }
        light.swap(wider_);
    }
    box = all;
    lit_ = {};
    const uint32_t factor = persistence_factor(level, dt);
    for (int y = box.y0; y < box.y1; ++y) {
        uint32_t* const row = light.data() + size_t(y - box.y0) * size_t(box.width());
        const size_t at = size_t(y + m) * wide + size_t(box.x0 + m);
        apply_persistence_range(row, size_t(box.width()), trail_.data() + at, rest_.data() + at, factor);
        if (std::any_of(row, row + box.width(), [](uint32_t c) { return c != 0; })) lit_.add(box.x0, y, box.x1, y + 1);
    }
    if (lit_.empty()) { // all gone
        box = {};
        return false;
    }
    // (one clear row above and below, for the filtering)
    lit_ = {lit_.x0, std::max(box.y0, lit_.y0 - 1), lit_.x1, std::min(box.y1, lit_.y1 + 1)};
    return true;
}

} // namespace ae
