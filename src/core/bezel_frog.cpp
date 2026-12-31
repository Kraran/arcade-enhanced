// The bezel frog's behaviour (see bezel_frog.h): gestures chosen by chance when
// the last one ends, each worked out picture by picture, 60 a second.

#include "core/bezel_frog.h"

#include <cmath>

namespace ae {

using namespace spider;

namespace {
constexpr float kStep = 1 / 60.0f;
constexpr float kGround = 0.95f; // height of a foot that stands
constexpr float kMargin = 36;    // mm from its middle to its toes and a bit
// mm past the edge, where nothing of it is in sight: legs stretched, for those that leap.
constexpr float beyond(FrogKind k) { return k == FrogKind::Tree ? 52.0f : 80.0f; }
constexpr float kDry = 7;        // seconds a print takes

float smooth(float a, float b, float v) { return ease(a, b, v); }
Vec along(float yaw) { return {std::cos(yaw), std::sin(yaw), 0}; }
Frame facing(float yaw, float pitch, float roll = 0) { return turn_z(yaw) * turn_y(-pitch) * turn_x(roll); }
Vec hip(const Frame& b, const FrogBuild& f, int s) { return b * Vec{-18.5f, (s ? 1.0f : -1.0f) * 4.6f * f.wide, 0.2f}; }
float turned(float from, float to) { return std::remainder(to - from, 2 * kPi); }
} // namespace

BezelFrog::BezelFrog(uint32_t seed) {
    random_.state = seed;
    time_ = random_() * 300.0f;
    next_blink_ = time_ + 1;
}

void BezelFrog::measure(const Area& a, FrogKind k) {
    const float mm = 1 / frog_build(k).units;
    area_ = {a.left * mm, a.top * mm, a.right * mm, a.bottom * mm, a.hole_left * mm, a.hole_right * mm, a.water};
    for (Spot& w : area_.water) w = {w.x * mm, w.y * mm};
}

BezelFrog::Side BezelFrog::side(bool right) const {
    return {(right ? area_.hole_right : area_.left) + kMargin, (right ? area_.right : area_.hole_left) - kMargin, area_.top + kMargin, area_.bottom - kMargin};
}

// ---------------------------------------------------------------- body

Vec BezelFrog::rest(int foot) const {
    const float s = foot & 1 ? 1.0f : -1.0f;
    const bool hand = foot < 2;
    switch (p_.kind) {
    case FrogKind::Tree: return hand ? Vec{19, s * 12.1f, 0} : Vec{-7, s * 24, 0};
    case FrogKind::Dart: return hand ? Vec{15.5f, s * 10.1f, 0} : Vec{-9, s * 20.6f, 0};
    default: return hand ? Vec{16.5f, s * 11.5f, 0} : Vec{-9.5f, s * 24, 0};
    }
}

float BezelFrog::rest_way(int foot) const { return (foot < 2 ? -0.30f : 0.62f) * (foot & 1 ? 1.0f : -1.0f); }

Vec BezelFrog::placed(Vec l, Vec at, float yaw) const {
    return {at.x + std::cos(yaw) * l.x - std::sin(yaw) * l.y, at.y + std::sin(yaw) * l.x + std::cos(yaw) * l.y, l.z};
}

float BezelFrog::towards(Vec to) const { return p_.yaw + turned(p_.yaw, std::atan2(to.y - p_.at.y, to.x - p_.at.x)); }

// Ankles, knees and elbows, from where the feet are.
void BezelFrog::legs() {
    const FrogBuild& f = build();
    const Frame b = facing(p_.yaw, p_.pitch, p_.roll);
    for (int s = 0; s < 2; ++s) {
        const float sd = s ? 1.0f : -1.0f;
        FrogPose::Foot& foot = p_.foot[size_t(2 + s)];
        // On the ground the heel is behind the toes, inwards; stretched, towards the hip.
        const Vec to_hip = p_.at + hip(b, f, s) - foot.at;
        const Vec flat = unit(along(foot.way) * -0.86f + Vec{std::sin(p_.yaw), -std::cos(p_.yaw), 0} * (0.30f * sd) + Vec{0, 0, 0.10f});
        const float e = std::max(p_.heel[size_t(s)], smooth(f.thigh * 1.05f, f.thigh + f.shank, length(to_hip)));
        Vec& ankle = p_.ankle[size_t(s)];
        ankle = foot.at + unit(mix(flat, unit(to_hip), e)) * f.ankle;
        if (p_.at.z < 16) ankle.z = std::max(ankle.z, 1.2f);
        foot.bend = b * Vec{0.75f, sd, 0.10f};
        p_.foot[size_t(s)].bend = b * Vec{-0.75f, sd * 0.85f, 0.12f};
    }
}

void BezelFrog::step_fly() {
    p_.fly = fly_ != Fly::None;
    if (fly_ == Fly::Caught || fly_ == Fly::None) return;
    const bool leaves = fly_ == Fly::Leaves;
    const float air = leaves ? smooth(0, 0.8f, time_ - fly_left_) : 1 - smooth(fly_lands_ - 1.1f, fly_lands_, time_);
    Vec q = fly_to_ + Vec{wander(time_ * 1.7f, 31) * 75, wander(time_ * 1.9f, 32) * 60, 0} * air +
            Vec{wander(time_ * 6, 33) * 9, wander(time_ * 6.5f, 34) * 9, 0} * air;
    if (leaves) {
        const float t = time_ - fly_left_;
        q = q + along(p_.fly_way) * 0.01f + Vec{(fly_to_.x > p_.at.x ? 160.0f : -160.0f) * t * t, -60 * t * t, 0};
        if (t > 2.2f) fly_ = Fly::None, p_.fly = false;
    }
    q.z = 1.1f + 26 * air;
    const Vec v = q - p_.fly_at;
    if (air > 0.02f && length(v) > 0.01f && length(v) < 30) p_.fly_way = std::atan2(v.y, v.x);
    if (air <= 0.02f && wander(time_ * 3, 35) > 0.35f) p_.fly_way += 0.05f; // cleans itself, turns
    p_.fly_at = q;
    p_.fly_wings = air > 0.02f ? 0.9f + 0.5f * std::sin(time_ * 190) : 0.28f;
}

void BezelFrog::emit(bool free, int deed) {
    time_ += kStep;
    step_fly();
    p_.breath = std::sin(time_ * 2 * kPi * 1.1f) * 0.5f;
    p_.throat = std::max(0.0f, std::sin(time_ * 2 * kPi * 2.3f)) * (0.6f + 0.4f * wander(time_ * 0.4f, 5));
    if (time_ > next_blink_) {
        blinked_ = 0;
        next_blink_ = time_ + 1.6f + 2.8f * random_();
    }
    blinked_ += kStep;
    p_.blink = std::max(shut_, blinked_ < 0.07f ? smooth(0, 0.07f, blinked_) : 1 - smooth(0.13f, 0.26f, blinked_));
    // Whatever cut a gesture short, its sacs empty and its eyes open again.
    p_.sac += std::clamp(puff_ - p_.sac, -0.12f, 0.12f);
    puff_ = 0;
    shut_ = std::max(0.0f, shut_ - 0.15f);
    legs();
    ahead_.push_back({p_, time_, free, cut_, just_wet_, deed});
    cut_ = false;
    just_wet_.fill(0);
}

// A foot comes down: wet from the water drawn there, or still from before.
void BezelFrog::set_down(int foot, float share) {
    const Vec at = p_.foot[size_t(foot)].at;
    for (const Spot& w : area_.water)
        if (w.x != 0 && std::hypot(at.x - w.x, at.y - w.y) < 24) wet_ = 0.9f;
    if (wet_ > 0.03f) just_wet_[size_t(foot)] = wet_ * share;
}

// ---------------------------------------------------------------- gestures

void BezelFrog::sit(float seconds, float head) {
    const float h0 = p_.head, z0 = p_.at.z, p0 = p_.pitch, r0 = p_.roll;
    for (float u = 0; u < seconds; u += kStep) {
        const float e = smooth(0, std::min(0.35f, seconds), u);
        p_.head = mix(h0, head, e);
        p_.at.z = mix(z0, build().stands, e);
        p_.pitch = mix(p0, build().tilt, e);
        p_.roll = mix(r0, 0, e);
        emit(true);
    }
}

// Diagonal feet together, along a curve that ends heading to `yaw`.
void BezelFrog::walk(float seconds, float speed, float yaw, float period, float higher) {
    static constexpr std::array<float, 4> kOrder = {0, 0.5f, 0.55f, 0.05f};
    constexpr float kHeld = 0.70f; // of the time, on the ground
    const float rate = (yaw - p_.yaw) / seconds, z0 = p_.at.z, p0 = p_.pitch;
    const Side s = side(on_right());
    for (float u = 0; u < seconds; u += kStep) {
        const float in = smooth(0, 0.35f, u) * (1 - smooth(seconds - 0.35f, seconds, u));
        const float v = speed * in * (1 + 0.35f * std::sin(gait_ * 4 * kPi + 0.6f)), w = rate * in * seconds / std::max(0.1f, seconds - 0.35f);
        p_.yaw += w * kStep;
        p_.at = p_.at + along(p_.yaw) * (v * kStep);
        // Never over the game, never out unless it leaves, by a side.
        if (!out_) p_.at.x = std::clamp(p_.at.x, std::min(s.x0, p_.at.x + 0.6f), std::max(s.x1, p_.at.x - 0.6f));
        p_.at.y = std::clamp(p_.at.y, std::min(s.y0, p_.at.y + 0.6f), std::max(s.y1, p_.at.y - 0.6f));
        gait_ += kStep / period * (in > 0.12f ? 1.0f : 0.45f);
        const float e = smooth(0, 0.4f, u), beat = std::sin(gait_ * 2 * kPi);
        p_.at.z = mix(z0, build().stands + higher + 0.5f * std::sin(gait_ * 4 * kPi), e);
        p_.pitch = mix(p0, build().tilt * 0.55f, e);
        p_.roll = 0.05f * beat * in;
        p_.head = mix(p_.head, std::clamp(w * 0.35f, -0.25f, 0.25f) - 0.05f * beat * in, 0.1f);
        for (int i = 0; i < 4; ++i) {
            const size_t k = size_t(i);
            FrogPose::Foot& foot = p_.foot[k];
            float q = gait_ + kOrder[k];
            q -= std::floor(q);
            if (q < 1 - kHeld) {
                if (!in_air_[k]) {
                    in_air_[k] = true;
                    lift_[k] = foot.at;
                    lift_way_[k] = foot.way;
                }
                const float t = q / (1 - kHeld), et = smooth(0, 1, t), up = std::sin(kPi * t);
                const float on = kHeld * period * 0.5f + (1 - kHeld) * period * (1 - t), way = p_.yaw + w * on * 0.8f;
                Vec local = rest(i);
                if (i > 1) local.x -= 2;
                Vec to = placed(local, p_.at + along(way) * (speed * in * on), way);
                to.z = kGround;
                foot.at = mix(lift_[k], to, et);
                foot.at.z = kGround + up * (i < 2 ? 5.0f : 3.6f);
                foot.way = mix(lift_way_[k], way + rest_way(i), et);
                foot.spread = 1 - 0.45f * up;
                foot.tip = -0.55f * up * (i < 2 ? 1.0f : 0.7f);
                if (i > 1) p_.heel[k - 2] = 0.35f * up;
            } else if (in_air_[k]) {
                in_air_[k] = false;
                foot.at.z = kGround;
                foot.spread = 1;
                foot.tip = 0;
                if (i > 1) p_.heel[k - 2] = 0;
                set_down(i, 0.8f);
                wet_ *= 0.985f;
            }
        }
        emit(true);
    }
    plant();
}

// Sets down the feet still in the air, in their place.
void BezelFrog::plant() {
    in_air_.fill(false);
    gait_ = 0;
    const FrogPose was = p_;
    bool any = false;
    for (const auto& f : was.foot) any = any || f.at.z > kGround + 0.05f;
    if (!any) return;
    for (int n = 1; n <= 9; ++n) {
        const float e = smooth(0, 1, float(n) / 9);
        for (int i = 0; i < 4; ++i) {
            const FrogPose::Foot& f = was.foot[size_t(i)];
            if (f.at.z <= kGround + 0.05f) continue;
            FrogPose::Foot& foot = p_.foot[size_t(i)];
            Vec to = placed(rest(i), p_.at, p_.yaw);
            to.z = kGround;
            foot.at = mix(f.at, to, e);
            foot.way = mix(f.way, p_.yaw + rest_way(i), e);
            foot.spread = mix(f.spread, 1, e);
            foot.tip = mix(f.tip, 0, e);
        }
        p_.roll = mix(was.roll, 0, e);
        for (size_t i = 0; i < 2; ++i) p_.heel[i] = mix(was.heel[i], 0, e);
        emit(false);
    }
}

// Crouches, pushes on its back feet, flies legs stretched behind, folds them,
// lands on its hands.
void BezelFrog::leap(float distance, float height, float flight, float yaw, float crouch, bool scared) {
    const FrogBuild& f = build();
    const float push = std::min(38.0f, distance * 0.34f), glide = distance - push, big = sat(distance / 150);
    const FrogPose was = p_;
    for (float u = 0; u < crouch; u += kStep) {
        const float e = smooth(0, crouch, u + kStep);
        p_.at = was.at - along(was.yaw) * (2.4f * e * big);
        p_.at.z = mix(was.at.z, f.stands - 2.6f * big, e);
        p_.pitch = mix(was.pitch, f.tilt + 0.06f, e);
        p_.head = mix(was.head, 0, e);
        p_.roll = mix(was.roll, 0, e);
        emit(false, u == 0 ? (scared ? kScare : kLeap) : kNothing);
    }
    // The push: back feet on the ground, the body goes.
    const FrogPose low = p_;
    const float takes = std::max(0.085f, 1.24f * push / (glide / flight)), top = low.at.z + push * 0.34f, up = 0.30f + 0.32f * sat(height / 30);
    for (int i = 2; i < 4; ++i) set_down(i, 0.9f);
    for (float u = 0; u < takes; u += kStep) {
        const float s = sat((u + kStep) / takes), e = mix(s * s, s, 0.12f);
        p_.at = low.at + along(mix(low.yaw, yaw, e)) * (push * e);
        p_.at.z = mix(low.at.z, top, e);
        p_.yaw = mix(low.yaw, yaw, smooth(0, 1, s));
        p_.pitch = mix(f.tilt + 0.06f, up, smooth(0, 0.8f, s));
        for (int i = 0; i < 2; ++i) {
            const float sd = i ? 1.0f : -1.0f, q = smooth(0.12f, 1, s);
            FrogPose::Foot& hand = p_.foot[size_t(i)];
            const FrogPose::Foot& from = low.foot[size_t(i)];
            hand.at = mix(from.at, p_.at + facing(p_.yaw, p_.pitch) * Vec{-4, sd * 13.5f, -5.5f}, q);
            hand.way = mix(from.way, p_.yaw + sd * 0.25f, q);
            hand.spread = mix(1, 0.5f, q);
            hand.tip = -0.9f * q;
            p_.heel[size_t(i)] = smooth(0.05f, 0.75f, s);
            p_.foot[size_t(i + 2)].at.z = kGround + 2.2f * smooth(0.6f, 1, s);
            p_.foot[size_t(i + 2)].tip = -0.35f * smooth(0.5f, 1, s);
        }
        emit(false);
    }
    // In the air.
    const FrogPose off = p_;
    const Frame then = facing(off.yaw, off.pitch);
    const float leg = f.thigh + f.shank + f.ankle, down = f.stands - 0.6f, lean = 0.05f * (random_() - 0.5f) * 2;
    for (float u = 0; u < flight; u += kStep) {
        const float s = sat((u + kStep) / flight);
        p_.at = off.at + along(yaw) * (glide * s);
        p_.at.z = mix(off.at.z, down, s) + 4 * height * s * (1 - s);
        p_.yaw = yaw;
        p_.pitch = mix(up, -0.16f * big, smooth(0.1f, 0.95f, s));
        p_.roll = lean * std::sin(s * kPi);
        const Frame b = facing(p_.yaw, p_.pitch, p_.roll);
        const float fold = smooth(0.42f, 1.04f, s), out = smooth(0, 0.22f, s);
        for (int i = 0; i < 2; ++i) {
            const float sd = i ? 1.0f : -1.0f;
            const size_t h = size_t(i), k = h + 2;
            FrogPose::Foot &foot = p_.foot[k], &hand = p_.foot[h];
            const Vec behind{-18.5f - leg * 0.985f * mix(0.66f, 1, big), sd * 5, -3};
            const Vec under = b.inverse(placed(rest(i + 2) + Vec{-2, sd * 3, 0}, {}, p_.yaw) - Vec{0, 0, std::min(p_.at.z - 1, 9 + 4 * (1 - fold))});
            Vec at = mix(mix(then.inverse(off.foot[k].at - off.at), behind, out), under, fold);
            at.y += sd * 8 * std::sin(kPi * fold);
            foot.at = p_.at + b * at;
            foot.at.z = std::max(kGround, foot.at.z);
            const float way = mix(off.foot[k].way - off.yaw, sd * (kPi - 0.16f), smooth(0, 0.30f, s));
            foot.way = p_.yaw + mix(way, rest_way(i + 2), smooth(0.45f, 1, s));
            foot.spread = mix(0.42f, 1, smooth(0.6f, 1, s));
            foot.tip = -0.3f * (1 - smooth(0.5f, 1, s));
            p_.heel[h] = 1 - smooth(0.45f, 1, s);

            const Vec reach = mix(mix(then.inverse(off.foot[h].at - off.at), Vec{-13, sd * 12.8f, -4}, out), Vec{22, sd * 9.5f, -9}, smooth(0.40f, 0.80f, s));
            Vec land = placed(rest(i) + Vec{5, 0, 0}, off.at + along(yaw) * glide, yaw);
            land.z = kGround;
            hand.at = mix(p_.at + b * reach, land, smooth(0.78f, 1, s));
            hand.at.z = std::max(kGround, hand.at.z);
            hand.way = p_.yaw + mix(sd * 0.25f, rest_way(i), smooth(0.4f, 0.8f, s));
            hand.spread = mix(0.5f, 1.12f, smooth(0.45f, 0.85f, s));
            hand.tip = -0.9f * (1 - smooth(0.35f, 0.9f, s));
        }
        emit(false);
    }
    // Its hands hold, the body sinks and slides, then rises.
    p_.at.z = down;
    for (int i = 0; i < 4; ++i) {
        p_.foot[size_t(i)].at.z = kGround;
        p_.foot[size_t(i)].tip = 0;
        set_down(i, 1);
    }
    wet_ *= 0.80f;
    p_.heel.fill(0);
    const FrogPose hit = p_;
    constexpr float kLand = 0.34f;
    const float slide = 14 * big;
    for (float u = 0; u < kLand; u += kStep) {
        const float s = sat((u + kStep) / kLand);
        p_.at = hit.at + along(yaw) * (slide * (1 - std::pow(1 - s, 3.4f)));
        p_.at.z = mix(down, f.stands, smooth(0.2f, 1, s)) - 3.6f * big * std::sin(kPi * std::pow(s, 0.55f)) * (1 - s);
        p_.pitch = mix(hit.pitch, f.tilt, smooth(0.05f, 0.9f, s));
        p_.roll *= 0.8f;
        for (int i = 0; i < 4; ++i) {
            FrogPose::Foot& foot = p_.foot[size_t(i)];
            if (i > 1) {
                Vec to = placed(rest(i), hit.at + along(yaw) * slide, yaw);
                to.z = kGround;
                const float e = smooth(0, 0.30f, s);
                foot.at = mix(hit.foot[size_t(i)].at, to, e);
                foot.way = mix(hit.foot[size_t(i)].way, yaw + rest_way(i), e);
            }
            foot.spread = 1 + 0.1f * (1 - s);
        }
        emit(false);
    }
    for (auto& foot : p_.foot) foot.spread = 1;
}

void BezelFrog::leap_to(Vec to, float height, float flight, float crouch, bool scared) {
    float yaw = towards(to);
    if (!scared && std::fabs(yaw - p_.yaw) > 0.55f) {
        turn(yaw, 0.35f + 0.42f * std::fabs(yaw - p_.yaw));
        yaw = towards(to);
    }
    const float d = std::hypot(to.x - p_.at.x, to.y - p_.at.y);
    leap(std::max(18.0f, d - 14 * sat(d / 150) + 2), height, flight, yaw, crouch, scared);
}

void BezelFrog::walk_to(Vec to, float speed, float period, float higher) {
    if (std::fabs(towards(to) - p_.yaw) > 1.2f) turn(mix(p_.yaw, towards(to), 0.7f), 0.3f + 0.4f * std::fabs(towards(to) - p_.yaw));
    const float d = std::hypot(to.x - p_.at.x, to.y - p_.at.y);
    walk(d / speed + 0.35f, speed, p_.yaw + (towards(to) - p_.yaw) * 1.6f, period, higher);
}

void BezelFrog::croak(int times) {
    for (int n = 0; n < times; ++n) {
        constexpr float kLasts = 0.85f;
        for (float u = 0; u < kLasts; u += kStep) {
            const float s = u / kLasts;
            puff_ = smooth(0, 0.22f, s) * (1 - smooth(0.72f, 1, s)) * (1 + 0.06f * std::sin(u * 2 * kPi * 17));
            p_.at.z = build().stands + 0.7f * puff_;
            p_.pitch = build().tilt + 0.05f * puff_;
            emit(true, u == 0 ? kCroak : kNothing);
        }
        sit(0.22f);
    }
}

// A hand goes over the eye, which shuts.
void BezelFrog::wipe(int hand, int times) {
    const float sd = hand ? 1.0f : -1.0f;
    FrogPose::Foot& f = p_.foot[size_t(hand)];
    const FrogPose::Foot was = f;
    const float head = p_.head;
    for (int n = 0; n < times; ++n) {
        const bool last = n == times - 1;
        constexpr float kLasts = 0.85f;
        for (float u = 0; u < kLasts; u += kStep) {
            const float s = u / kLasts;
            const float in = (n == 0 ? smooth(0, 0.32f, s) : 1.0f) * (last ? 1 - smooth(0.72f, 1, s) : 1.0f), arc = 4 * in * (1 - in);
            const float over = smooth(0.3f, 0.75f, s) * (last ? 1.0f : 1 - smooth(0.75f, 1, s));
            const Vec at = p_.at + facing(p_.yaw, p_.pitch) * Vec{10 + 11 * over, sd * (10.2f - 0.9f * (1 - std::cos(2 * kPi * s))), 10.4f - 3.2f * smooth(0.45f, 0.8f, s) * (last ? 1.0f : 1 - smooth(0.8f, 1, s))};
            f.at = mix(was.at, at, in) + turn_z(p_.yaw) * Vec{0, sd * 5 * arc, 6 * arc};
            f.way = mix(was.way, p_.yaw - sd * 0.75f, in);
            f.spread = 1 - 0.5f * in;
            f.tip = -0.25f * in;
            p_.head = mix(head, sd * 0.10f, in);
            shut_ = smooth(0.25f, 0.4f, s) * (1 - smooth(0.72f, 0.88f, s));
            p_.roll = -sd * 0.05f * in;
            emit(true, u == 0 && n == 0 ? kWipe : kNothing);
        }
    }
    f = was;
    p_.roll = 0;
}

void BezelFrog::tongue() {
    const Vec fly = p_.fly_at;
    const float tilt = p_.pitch;
    for (int n = 0; n < 14; ++n) {
        const float e = n < 4 ? float(n + 1) / 4 : n < 6 ? 1.0f : 1 - float(n - 5) / 8;
        const Vec mouth = p_.at + facing(p_.yaw, p_.pitch * 0.55f) * Vec{23, 0, -1.4f};
        p_.pitch = tilt - 0.10f * std::sin(kPi * float(n) / 13);
        p_.tongue = n < 13;
        p_.tongue_tip = mix(mouth, fly, e);
        if (n >= 3) {
            fly_ = n < 13 ? Fly::Caught : Fly::None;
            p_.fly_at = p_.tongue_tip;
        }
        emit(false, n == 3 ? kCatch : kNothing);
    }
    p_.tongue = false;
    for (int n = 0; n < 34; ++n) { // swallows, eyes shut
        const float s = float(n) / 33;
        shut_ = std::sin(kPi * sat(s * 1.4f));
        p_.at.z = build().stands - 1.1f * std::sin(kPi * s);
        emit(false);
    }
}

// ---------------------------------------------------------------- choices

// A place on this side, that far.
bool BezelFrog::spot(const Side& s, float least, float most, Vec& to) {
    for (int i = 0; i < 24; ++i) {
        const Vec q{mix(s.x0, s.x1, random_()), mix(s.y0, s.y1, random_()), 0};
        const float d = std::hypot(q.x - p_.at.x, q.y - p_.at.y);
        if (d < least || d > most) continue;
        to = q;
        return true;
    }
    return false;
}

void BezelFrog::plan() {
    if (out_ || !born_) {
        const bool right = born_ ? !on_right() : random_() < 0.5f;
        come_in(right, born_ ? p_.at.y : mix(area_.top, area_.bottom, random_()));
        return;
    }
    const Side s = side(on_right());
    if (wanted_ != p_.kind || (++calm_ > 5 && random_() < 0.12f)) {
        calm_ = 0;
        leave();
        return;
    }
    if (p_.at.x < s.x0 - 12 || p_.at.x > s.x1 + 12 || p_.at.y < s.y0 - 12 || p_.at.y > s.y1 + 12) {
        // The window shows less of the bezel than it did.
        const Vec to{std::clamp(p_.at.x, s.x0, s.x1), std::clamp(p_.at.y, s.y0, s.y1), 0};
        if (std::hypot(to.x - p_.at.x, to.y - p_.at.y) > 170) {
            come_in(on_right(), to.y);
            return;
        }
        leap_to(to, 14, 0.22f, 0.1f);
        sit(0.5f);
        return;
    }
    switch (p_.kind) {
    case FrogKind::Green: plan_green(s); break;
    case FrogKind::Tree: plan_tree(s); break;
    case FrogKind::Dart: plan_dart(s); break;
    }
}

namespace {
float height_of(float d) { return 9 + 0.13f * d; }
float flight_of(float d) { return 0.17f + 0.00085f * d; }
} // namespace

void BezelFrog::plan_green(const Side& s) {
    Vec to;
    const float dice = random_(), still = random_();
    if (dice < 0.62f) {
        for (int n = 1 + int(random_() * 2.4f); n > 0 && spot(s, 70, 185, to); --n) {
            const float d = std::hypot(to.x - p_.at.x, to.y - p_.at.y);
            leap_to(to, height_of(d), flight_of(d), 0.20f);
            sit(0.15f + 0.6f * random_());
        }
    } else if (dice < 0.80f && calm_ > 1) {
        croak(1 + int(random_() * 3));
    } else if (spot(s, 25, 70, to)) {
        walk_to(to, 22, 0.8f);
    }
    sit(1.2f + 8 * still * still, 0.14f * random_.spread());
}

void BezelFrog::plan_tree(const Side& s) {
    Vec to;
    const float dice = random_(), still = random_();
    if (dice < 0.12f && spot(s, 90, 170, to)) {
        const float d = std::hypot(to.x - p_.at.x, to.y - p_.at.y);
        leap_to(to, height_of(d), flight_of(d) + 0.02f, 0.30f);
    } else if (dice < 0.30f && calm_ > 1) {
        wipe(random_() < 0.5f ? 0 : 1, 1 + int(random_() * 2.5f));
    } else if (spot(s, 50, 200, to)) {
        walk_to(to, 30 + 6 * random_(), 0.85f, 1);
    }
    sit(0.8f + 7 * still * still, 0.16f * random_.spread());
}

void BezelFrog::plan_dart(const Side& s) {
    Vec to;
    const float dice = random_(), still = random_();
    if (dice < 0.16f && calm_ > 2 && fly_ == Fly::None) {
        hunt(s);
    } else if (dice < 0.72f) {
        for (int n = 2 + int(random_() * 3.5f); n > 0 && spot(s, 34, 70, to); --n) {
            if (std::fabs(towards(to) - p_.yaw) > 1.4f && random_() < 0.7f) continue; // mostly ahead
            leap_to(to, 10, 0.17f, 0.09f);
            if (random_() < 0.3f) sit(0.1f + 0.3f * random_(), 0.12f * random_.spread());
        }
    } else if (spot(s, 25, 90, to)) {
        walk_to(to, 34, 0.42f);
    }
    sit(0.4f + 5 * still * still, 0.14f * random_.spread());
}

// A fly comes, lands; the frog looks, gets near and catches it.
void BezelFrog::hunt(const Side& s) {
    Vec to;
    if (!spot(s, 75, 150, to)) return;
    calm_ = 0;
    fly_ = Fly::Comes;
    fly_to_ = to;
    fly_lands_ = time_ + 2.2f;
    sit(0.7f, -0.12f);
    turn(mix(p_.yaw, towards(to), 0.6f), 0.9f);
    sit(0.7f);
    const auto left = [&] { return std::hypot(to.x - p_.at.x, to.y - p_.at.y) - 46; };
    for (int n = 0; n < 4 && left() > 62; ++n) {
        leap_to(p_.at + unit(Vec{to.x - p_.at.x, to.y - p_.at.y, 0}) * 50.0f, 9, 0.17f, 0.10f);
        sit(0.1f);
    }
    if (left() > 8) walk_to(p_.at + unit(Vec{to.x - p_.at.x, to.y - p_.at.y, 0}) * left(), 24, 0.42f);
    turn(towards(to), 0.35f);
    sit(0.45f);
    if (std::fabs(left()) < 16) {
        tongue();
    } else {
        fly_ = Fly::Leaves;
        fly_left_ = time_;
    }
    sit(0.7f);
}

void BezelFrog::leave() {
    const bool right = on_right();
    const Side s = side(right);
    const float edge = right ? area_.right + beyond(p_.kind) : area_.left - beyond(p_.kind);
    const float y = std::clamp(p_.at.y + 20 * random_.spread(), s.y0, s.y1);
    out_ = true;
    if (p_.kind == FrogKind::Tree) {
        walk_to({edge, y, 0}, 40, 0.75f, 1);
        // The curve may have led it elsewhere.
        for (int n = 0; n < 6 && (right ? p_.at.x < edge - 4 : p_.at.x > edge + 4); ++n)
            walk_to({edge + (right ? 20.0f : -20.0f), y, 0}, 40, 0.75f, 1);
        return;
    }
    const float most = p_.kind == FrogKind::Dart ? 62.0f : 160.0f;
    for (int n = 0; n < 24 && (right ? p_.at.x < edge - 4 : p_.at.x > edge + 4); ++n) {
        const float d = std::min(most, std::max(40.0f, std::fabs(edge - p_.at.x) + 6));
        const Vec way = unit(Vec{(right ? edge + 10 : edge - 10) - p_.at.x, y - p_.at.y, 0});
        leap_to(p_.at + way * d, height_of(d), flight_of(d), 0.10f);
    }
}

// From beyond an edge, not in sight yet.
void BezelFrog::come_in(bool right, float y) {
    if (p_.kind != wanted_ || !born_) {
        const float grown = frog_build(p_.kind).units / frog_build(wanted_).units;
        for (float* v : {&area_.left, &area_.top, &area_.right, &area_.bottom, &area_.hole_left, &area_.hole_right}) *v *= grown;
        for (Spot& w : area_.water) w = {w.x * grown, w.y * grown};
        y *= grown;
        p_ = {};
        p_.kind = wanted_;
    }
    const Side s = side(right);
    y = std::clamp(y, s.y0, s.y1);
    p_.at = {right ? area_.right + beyond(p_.kind) : area_.left - beyond(p_.kind), y, build().stands};
    p_.yaw = right ? kPi : 0;
    p_.pitch = build().tilt;
    p_.roll = p_.head = 0;
    p_.tongue = false;
    p_.heel.fill(0);
    fly_ = Fly::None;
    in_air_.fill(false);
    gait_ = 0;
    for (int i = 0; i < 4; ++i) {
        Vec at = placed(rest(i), p_.at, p_.yaw);
        at.z = kGround;
        p_.foot[size_t(i)] = {at, p_.yaw + rest_way(i), 0, 1, {}};
    }
    if (random_() < 0.4f) wet_ = 0.8f;
    cut_ = true;
    emit(false, born_ ? kCross : kNothing);
    born_ = true;
    const float in = right ? s.x1 - 0.5f * random_() * (s.x1 - s.x0) : s.x0 + 0.5f * random_() * (s.x1 - s.x0);
    const Vec to{in, std::clamp(y + 20 * random_.spread(), s.y0, s.y1), 0};
    if (p_.kind == FrogKind::Tree) {
        walk_to(to, 40, 0.75f, 1);
    } else {
        const float most = p_.kind == FrogKind::Dart ? 62.0f : 160.0f;
        for (int n = 0; n < 12; ++n) {
            const float d = std::hypot(to.x - p_.at.x, to.y - p_.at.y);
            if (d < 20) break;
            const float hop = std::min(most, d);
            leap_to(p_.at + unit(Vec{to.x - p_.at.x, to.y - p_.at.y, 0}) * hop, height_of(hop), flight_of(hop), 0.08f);
        }
    }
    out_ = false;
    sit(0.4f + 1.5f * random_());
}

// As far from it as it finds.
void BezelFrog::flee() {
    const Side s = side(on_right());
    Vec best = p_.at;
    float most = -1e9f;
    for (int i = 0; i < 16; ++i) {
        const Vec q{mix(s.x0, s.x1, random_()), mix(s.y0, s.y1, random_()), 0};
        const float d = std::hypot(q.x - p_.at.x, q.y - p_.at.y);
        // Rather ahead of it: it does not take the time to turn round.
        const float good = std::hypot(q.x - from_.x, q.y - from_.y) - 40 * std::fabs(turned(p_.yaw, std::atan2(q.y - p_.at.y, q.x - p_.at.x))) - (d < 60 || d > 170 ? 400.0f : 0.0f);
        if (good > most) most = good, best = q;
    }
    if (fly_ == Fly::Comes) {
        fly_ = Fly::Leaves;
        fly_left_ = time_;
    }
    plant();
    const float d = std::hypot(best.x - p_.at.x, best.y - p_.at.y);
    if (d < 25) return;
    const float yaw = towards(best);
    leap(std::max(18.0f, d - 14 * sat(d / 150) + 2), height_of(d), flight_of(d) * 0.92f, yaw, 0.06f, true);
    sit(1.5f + 2.5f * random_());
}

// ---------------------------------------------------------------- time

void BezelFrog::scare(float x, float y) {
    const float mm = 1 / frog_build(shown_.kind).units;
    from_ = {x * mm, y * mm, 0};
    scared_ = 0.6f;
}

// What was planned is dropped: it goes on from the next picture.
void BezelFrog::interrupt() {
    const Moment now = ahead_.front();
    ahead_.clear();
    ahead_.push_back(now);
    p_ = now.pose;
    time_ = now.time;
    if (fly_ != Fly::None && !p_.fly) fly_ = Fly::None;
    in_air_.fill(false);
    next_blink_ = std::min(next_blink_, time_ + 2);
}

void BezelFrog::take(const Moment& m) {
    if (m.cut && m.pose.kind != shown_.kind) prints_.clear(); // another's
    for (size_t i = 0; i < 4; ++i)
        if (m.wet[i] > 0) prints_.push_back({m.pose.foot[i].at, m.pose.foot[i].way, m.wet[i], 0, int(i)});
    if (prints_.size() > 40) prints_.erase(prints_.begin(), prints_.end() - 40);
    deeds_.leaps += m.deed == kLeap;
    deeds_.croaks += m.deed == kCroak;
    deeds_.wipes += m.deed == kWipe;
    deeds_.catches += m.deed == kCatch;
    deeds_.scares += m.deed == kScare;
    deeds_.crossings += m.deed == kCross;
}

void BezelFrog::step(float seconds, const Area& area) {
    measure(area, p_.kind);
    const float need = 2 * kMargin + 40;
    room_ = area_.hole_left - area_.left >= need && area_.right - area_.hole_right >= need && area_.bottom - area_.top >= 2 * need;
    if (!room_) {
        ahead_.clear();
        prints_.clear();
        born_ = false;
        scared_ = 0;
        cheer_ = 0;
        return;
    }
    if (ahead_.empty()) {
        out_ = false;
        plan();
        last_ = shown_ = ahead_.front().pose;
        clock_ = 0;
        return;
    }
    seconds = std::clamp(seconds, 0.0f, 0.1f);
    for (Print& q : prints_) q.age += seconds / kDry;
    std::erase_if(prints_, [](const Print& q) { return q.age >= 1; });
    scared_ = std::max(0.0f, scared_ - seconds);
    clock_ += seconds;
    // One it asked for no longer waits for the end of a long rest.
    if (wanted_ != ahead_.front().pose.kind && ahead_.front().free && !out_ && ahead_.size() > 1) interrupt();
    if (ahead_.front().free && !out_) {
        if (scared_ > 0) {
            interrupt();
            flee();
            scared_ = 0;
            cheer_ = 0;
        } else if (cheer_ > 0 && !ahead_.front().pose.fly) {
            interrupt();
            plant();
            if (p_.kind == FrogKind::Green) {
                sit(0.25f);
                croak(std::min(cheer_, 5));
            } else { // no voice to be heard over the game: hops for joy, on the spot
                for (int n = std::min(cheer_, 3); n > 0; --n) {
                    leap(18, 9, 0.18f, p_.yaw + (n & 1 ? 0.5f : -0.5f), 0.08f);
                    sit(0.12f);
                }
            }
            sit(0.8f);
            cheer_ = 0;
        }
    }
    if (scared_ <= 0 && cheer_ > 0 && out_) cheer_ = 0;
    while (clock_ >= kStep) {
        clock_ -= kStep;
        last_ = ahead_.front().pose;
        take(ahead_.front());
        ahead_.pop_front();
        for (int guard = 0; ahead_.empty() && guard < 8; ++guard) plan();
        if (ahead_.empty()) emit(true);
    }
    // Between two pictures: screens faster than 60 Hz.
    const Moment& next = ahead_.front();
    const float t = clock_ / kStep;
    shown_ = next.pose;
    if (next.cut || last_.kind != next.pose.kind) return;
    const FrogPose &a = last_, &b = next.pose;
    shown_.at = mix(a.at, b.at, t);
    shown_.yaw = mix(a.yaw, b.yaw, t);
    shown_.pitch = mix(a.pitch, b.pitch, t);
    shown_.roll = mix(a.roll, b.roll, t);
    shown_.head = mix(a.head, b.head, t);
    for (size_t i = 0; i < 4; ++i) {
        FrogPose::Foot& f = shown_.foot[i];
        f.at = mix(a.foot[i].at, b.foot[i].at, t);
        f.way = mix(a.foot[i].way, b.foot[i].way, t);
        f.tip = mix(a.foot[i].tip, b.foot[i].tip, t);
        f.spread = mix(a.foot[i].spread, b.foot[i].spread, t);
        f.bend = mix(a.foot[i].bend, b.foot[i].bend, t);
    }
    for (size_t i = 0; i < 2; ++i) shown_.ankle[i] = mix(a.ankle[i], b.ankle[i], t);
    shown_.blink = mix(a.blink, b.blink, t);
    shown_.sac = mix(a.sac, b.sac, t);
    if (a.fly && b.fly) shown_.fly_at = mix(a.fly_at, b.fly_at, t);
    if (a.tongue && b.tongue) shown_.tongue_tip = mix(a.tongue_tip, b.tongue_tip, t);
}

} // namespace ae
