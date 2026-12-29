#include "core/shollow_bezel.h"

#include <algorithm>
#include <cmath>

namespace ae {

namespace {
constexpr double kTurn = 6.283185307179586;
// Exact however long the game lasts.
float wave(double t, double frames, float ahead) { return float(std::sin(std::fmod(t / frames, 1.0) * kTurn + double(ahead))); }
} // namespace

float ShollowGlow::near_edge(float x, float y, float size) {
    const float w = float(SatansHollow::kScreenWidth), h = float(SatansHollow::kScreenHeight);
    const float in = std::max(0.0f, std::min({x, y, w - x, h - y}) - 16.0f); // half a demon: it touches the edge
    const float left = std::max(0.0f, 1.0f - in / (140.0f * size));
    return left * left;
}

void ShollowGlow::update(const SatansHollow& s, const ShollowMotion& motion, const ShollowFx& fx, const ShollowScene* scene, double t) {
    lamps_.clear();
    const double gone = t - last_;
    const bool follows = last_ >= 0.0 && gone >= 0.0 && gone < 30.0;
    last_ = t;
    flicker_ = 1.0f + 0.10f * wave(t, 13.0, 0.0f) + 0.07f * wave(t, 7.3, 1.0f) + 0.09f * wave(t, 31.0, 2.0f);

    // The lava: seen from the bezel, a bank of embers at the bottom.
    const ShollowScene::View v = ShollowScene::view(s);
    const float breathes = 1.0f + 0.10f * wave(t, 97.0, 0.0f) + 0.06f * wave(t, 41.0, 2.0f);
    const ShollowGlow::Rgb ember{1.0f, 0.33f, 0.05f};
    const auto lamp = [&](float x, float y, const Rgb& colour, float much, float reach) {
        lamps_.push_back({x, y, {colour[0] * much, colour[1] * much, colour[2] * much}, reach});
    };
    if (v.land == ShollowScene::Land::Valley) lamp(430.0f - 30.0f * float(v.river), 470.0f, ember, (1.0f + 0.25f * float(v.river)) * breathes, 380.0f);
    if (v.land == ShollowScene::Land::Satan) lamp(240.0f, 450.0f, ember, 0.55f * breathes, 400.0f);

    // Satan, in his halo of fire, and what he breathes.
    float hot = 0.0f;
    for (const auto& slot : motion.slots())
        if (slot.what == ShollowMotion::Thing::Satan) {
            const auto at = motion.place(slot, t);
            lamp(float(at.x) + 16.0f, float(at.y) + 16.0f, {1.0f, 0.42f, 0.09f}, 0.80f * flicker_, 330.0f);
            hot = 0.25f;
            break;
        }
    if (const auto fire = motion.fire(); fire.on) {
        const float tall = std::clamp((fire.bottom - fire.top) / 200.0f, 0.0f, 1.0f);
        lamp(fire.x, 0.5f * (fire.top + fire.bottom), {1.0f, 0.50f, 0.13f}, (0.6f + 1.2f * tall) * flicker_, 560.0f);
        if (fire.ground) lamp(fire.x, fire.bottom - 12.0f, {1.0f, 0.46f, 0.10f}, 0.9f * flicker_, 480.0f);
        hot = 1.0f;
    }
    // What blows up near an edge, on the reliefs beside it.
    for (const ShollowFx::Shine& e : fx.shines(t))
        if (const float much = near_edge(e.x, e.y, e.size); much > 0.0f) {
            lamp(e.x, e.y, e.light, 5.0f * much * std::sqrt(e.size), 190.0f * e.size);
            lamps_.back().close = true;
        }
    // The corners' flames answer, and calm down slowly.
    const float step = follows ? float(gone) : 0.0f;
    heat_ += (hot - heat_) * (1.0f - std::exp(-step / (hot > heat_ ? 9.0f : 40.0f)));

    dim_ = 0.88f; // the light it had to itself, now it shares it
    if (scene) {
        const auto& storm = scene->storm();
        dim_ *= 1.0f - 0.48f * storm.dark;
        if (storm.flash > 0.0f) lamp(storm.x, storm.y, {0.72f, 0.84f, 1.25f}, 2.1f * storm.flash, 950.0f);
    }
}

ShollowGlow::Light ShollowGlow::at(float x, float y, float floor) const {
    Light out;
    for (const ShollowLamp& l : lamps_) {
        const float dx = l.x - x, dy = l.y - y, far = std::sqrt(dx * dx + dy * dy) + 1.0f, half = l.reach * l.reach / (l.reach * l.reach + far * far);
        const float near = l.close ? half * half : half;
        // It is in front of the glass a little: all sides get some.
        const float side = 0.25f + 0.75f * std::abs(dx) / far, below = 0.15f + 0.85f * std::max(0.0f, dy) / far, above = 0.15f + 0.85f * std::max(0.0f, -dy) / far;
        for (size_t i = 0; i < 3; ++i) {
            const float c = l.light[i] * near;
            out.side[i] += c * side;
            out.below[i] += c * below;
            out.above[i] += c * above;
        }
    }
    // No more than can be shown, its colour kept.
    for (Rgb* c : {&out.side, &out.below, &out.above})
        if (const float most = std::max({(*c)[0], (*c)[1], (*c)[2]}); most > 2.0f)
            for (float& v : *c) v *= 2.0f / most;
    const float glow = floor * flicker_ * (1.0f + 0.5f * heat_);
    out.below[0] += 1.0f * glow;
    out.below[1] += 0.50f * glow;
    out.below[2] += 0.10f * glow;
    return out;
}

} // namespace ae
