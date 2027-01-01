#include "core/frogger_night.h"

#include "core/frogger_scene.h"

#include <algorithm>
#include <cmath>

namespace ae {

namespace {

constexpr uint64_t kFar = 120; // frames: more at once is another moment of the game, not its course

struct Gains { // out of 256
    uint32_t r, g, b;
};

// The moon is blue; on the way there the sun is low, and orange.
Gains gains(float dark, float clouds, float r, float g, float b) {
    const float low = 4.0f * dark * (1.0f - dark);
    const auto of = [&](float night, float glow) { return uint32_t(std::lround(256.0f * std::clamp((1.0f + (night - 1.0f) * dark) * (1.0f + glow * low * (1.0f - clouds)), 0.0f, 1.0f))); };
    return {of(r, 0.16f), of(g, -0.02f), of(b, -0.16f)};
}
Gains under(Gains a, float clouds, float r, float g, float b) {
    const auto of = [&](uint32_t v, float left) { return uint32_t(std::lround(float(v) * (1.0f - (1.0f - left) * clouds))); };
    return {of(a.r, r), of(a.g, g), of(a.b, b)};
}
Gains ground(float dark, float clouds) { return under(gains(dark, clouds, 0.24f, 0.31f, 0.46f), clouds, 0.68f, 0.73f, 0.78f); }
Gains thing(float dark, float clouds) { return under(gains(dark, clouds, 0.58f, 0.64f, 0.80f), clouds, 0.84f, 0.87f, 0.91f); }
Gains frog(float dark, float clouds) { return under(gains(dark, clouds, 0.86f, 0.90f, 0.95f), clouds, 0.95f, 0.96f, 0.98f); }

} // namespace

void FroggerNight::update(const Frogger& s) {
    const uint64_t f = s.frame_count(), gone = f > frame_ ? f - frame_ : frame_ - f;
    const bool jumps = !valid_ || gone > kFar;
    frame_ = f;
    valid_ = true;
    const float step = float(gone) / kTurnFrames;
    if (!s.playing()) { // the demo and the pages of text are by day
        if (jumps || !FroggerScene::shows(s)) hours_ = {};
        else for (Hour& h : hours_) h = {std::max(0.0f, h.now - step), false, 0};
        return;
    }
    player_ = s.current_player();
    for (int k = 0; k < 2; ++k) {
        Hour& h = hours_[size_t(k)];
        const int board = s.board_number(k);
        const bool enough = s.homes_filled(k) >= kDuskAt;
        // (Back before the third frog, too, when the player rewinds.)
        if (jumps || board != h.board || gone != 1) h.dusk = enough;
        else h.dusk = h.dusk || enough;
        h.board = board;
        const float to = h.dusk ? 1.0f : 0.0f;
        if (jumps) h.now = to;
        else if (k == player_) h.now = to > h.now ? std::min(to, h.now + step) : std::max(to, h.now - step);
    }
}

float FroggerNight::dark() const {
    const float u = hours_[size_t(player_)].now;
    return u * u * (3.0f - 2.0f * u);
}

void FroggerNight::darken(float dark, float clouds, int k, const std::vector<uint8_t>& light, int lit_from, int lit_end, std::vector<uint32_t>& out) {
    const int w = Frogger::kScreenWidth * k;
    const Gains a = ground(dark, clouds), b = thing(dark, clouds), d = frog(dark, clouds);
    // Full in the lamps: brighter than by day, warm. They are only worth what the day has lost.
    const uint32_t lr = uint32_t(560.0f * dark), lg = uint32_t(510.0f * dark), lb = uint32_t(370.0f * dark);
    for (int y = kTop * k; y < kEnd * k; ++y) {
        uint32_t* to = &out[size_t(y) * size_t(w)];
        const uint8_t* lit = y >= lit_from && y < lit_end ? &light[size_t(y) * size_t(w)] : nullptr;
        if (lit && std::all_of(lit, lit + w, [](uint8_t v) { return !v; })) lit = nullptr;
        if (!lit) {
            for (int x = 0; x < w; ++x) { // simple enough for the compiler to do several at once
                const uint32_t p = to[x], is = p >> 24;
                const uint32_t r = is == 0 ? a.r : is == 1 ? b.r : is == 3 ? d.r : 256u, g = is == 0 ? a.g : is == 1 ? b.g : is == 3 ? d.g : 256u, c = is == 0 ? a.b : is == 1 ? b.b : is == 3 ? d.b : 256u;
                to[x] = ((p >> 16 & 255) * r >> 8) << 16 | ((p >> 8 & 255) * g >> 8) << 8 | (p & 255) * c >> 8;
            }
            continue;
        }
        for (int x = 0; x < w; ++x) {
            const uint32_t p = to[x], is = p >> 24, much = is == 2 ? 0u : lit[x], less = is ? 1u : 0u; // what is in the beam is already clear
            const uint32_t r = (is == 0 ? a.r : is == 1 ? b.r : is == 3 ? d.r : 256u) + ((lr >> less) * much >> 8), g = (is == 0 ? a.g : is == 1 ? b.g : is == 3 ? d.g : 256u) + ((lg >> less) * much >> 8),
                           c = (is == 0 ? a.b : is == 1 ? b.b : is == 3 ? d.b : 256u) + ((lb >> less) * much >> 8);
            to[x] = std::min(255u, (p >> 16 & 255) * r >> 8) << 16 | std::min(255u, (p >> 8 & 255) * g >> 8) << 8 | std::min(255u, (p & 255) * c >> 8);
        }
    }
    // The scores and the time left lose their marks only.
    for (auto [from, end] : {std::pair{0, kTop * k}, std::pair{kEnd * k, Frogger::kScreenHeight * k}})
        for (size_t i = size_t(from) * size_t(w); i < size_t(end) * size_t(w); ++i) out[i] &= 0xFFFFFFu;
}

void FroggerNight::darken_layer(float dark, float clouds, std::vector<uint32_t>& out) {
    const Gains a = ground(dark, clouds);
    for (uint32_t& p : out)
        if (p) p = (p & 0xFF000000u) | ((p >> 16 & 255) * a.r >> 8) << 16 | ((p >> 8 & 255) * a.g >> 8) << 8 | (p & 255) * a.b >> 8;
}

} // namespace ae
