#include "core/spill.h"

#include "core/persistence.h"

namespace ae {

void fade_spilt(std::vector<uint32_t>& light, const SpillBox& box, int w, int h, int margin) {
    const int from = margin - margin / 3, over = margin - 1 - from; // dark on the last pixel
    if (over <= 0 || (box.x0 >= -from && box.y0 >= -from && box.x1 <= w + from && box.y1 <= h + from)) return;
    uint32_t* p = light.data();
    for (int y = box.y0; y < box.y1; ++y) {
        const int up = std::max(-y, y - h + 1);
        for (int x = box.x0; x < box.x1; ++x, ++p) {
            const int far = std::max({up, -x, x - w + 1}) - from;
            if (far <= 0 || !*p) continue;
            const uint32_t left = uint32_t(256 * std::max(0, over - far) / over);
            *p = ((*p >> 8 & 0xFF00FFu) * left & 0xFF00FF00u) | ((*p & 0xFF00FFu) * left >> 8 & 0xFF00FFu);
        }
    }
}


void SpillGlow::clear() {
    trail_.clear();
    rest_.clear();
    hides_.clear();
    hides_rest_.clear();
    lit_ = {};
}

bool SpillGlow::apply(std::vector<uint32_t>& light, SpillBox& box, int w, int h, int m, int level, float dt) {
    if (level <= 0) {
        clear();
        return !box.empty();
    }
    const size_t wide = size_t(w + 2 * m), n = wide * size_t(h + 2 * m);
    if (trail_.size() != n || w != w_) {
        trail_.assign(n, 0);
        rest_.assign(n, 0);
        hides_.clear();
        hides_rest_.clear();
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
    if (hides_.empty() && std::any_of(light.begin(), light.end(), [](uint32_t c) { return c >> 24; })) {
        hides_.assign(n, 0);
        hides_rest_.assign(n, 0);
    }
    const uint32_t factor = persistence_factor(level, dt);
    for (int y = box.y0; y < box.y1; ++y) {
        uint32_t* const row = light.data() + size_t(y - box.y0) * size_t(box.width());
        const size_t at = size_t(y + m) * wide + size_t(box.x0 + m);
        const size_t len = size_t(box.width());
        if (!hides_.empty()) {
            row_.resize(len);
            for (size_t x = 0; x < len; ++x) {
                row_[x] = row[x] >> 24;
                row[x] &= 0xFFFFFFu;
            }
            apply_persistence_range(row_.data(), len, hides_.data() + at, hides_rest_.data() + at, factor);
        }
        apply_persistence_range(row, len, trail_.data() + at, rest_.data() + at, factor);
        if (!hides_.empty())
            for (size_t x = 0; x < len; ++x) row[x] |= row_[x] << 24;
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
