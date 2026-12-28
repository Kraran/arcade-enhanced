// The bezel spider's behaviour (see bezel_spider.h): a list of small steps
// (walk there, wait, groom, go down a thread...), chosen by chance when it is
// empty, and the body that carries them out.

#include "core/bezel_spider.h"

#include <cmath>

namespace ae {

using namespace spider;

namespace {
constexpr float kDown = kPi / 2; // the heading, y down
constexpr float kStart = 0.15f, kBolt = 0.32f; // the light, over what it is used to, that makes it start, or run
constexpr float kHop = 0.09f;     // seconds
constexpr float kPast = 2.0f;     // mm beyond its feet: hairs and shadow

float turned(float from, float to) { // the short way
    return std::remainder(to - from, 2 * kPi);
}

// Alternating tetrapods, never quite together.
constexpr std::array<float, 8> kGait = {0.0f, 0.5f, 0.06f, 0.56f, 0.5f, 0.0f, 0.56f, 0.06f};
} // namespace

BezelSpider::BezelSpider(uint32_t seed) {
    random_.state = seed;
    time_ = random_() * 500.0f;
    swing_.fill(1.0f);
    back_in_ = 0.5f + random_();
    back_right_ = random_() < 0.5f;
}

// Where its body may be on one side of the game: no leg passes the edges.
BezelSpider::Side BezelSpider::side(bool right) const {
    const float m = build().span();
    return {(right ? area_.hole_right : area_.left) + m, (right ? area_.right : area_.hole_left) - m, area_.top + m, area_.bottom - m};
}

Vec BezelSpider::planted(int leg, float ahead) const {
    const Vec r = turn_z(heading_ + turning_ * ahead) * build().rest(leg);
    return {at_.x + std::cos(heading_) * speed_ * ahead + r.x + 0.8f * wander(time_ * 3 + float(leg) * 9, leg),
            at_.y + std::sin(heading_) * speed_ * ahead + r.y + 0.8f * wander(time_ * 3 + float(leg) * 5, leg + 20), 0.12f};
}

// The box round its feet and its body: left, top, right, bottom.
std::array<float, 4> BezelSpider::reach() const {
    const Vec along{std::cos(heading_), std::sin(heading_), 0};
    const Vec front = at_ + along * build().head_l, tail = at_ - along * (build().head_l * 0.5f + build().belly_l);
    std::array<float, 4> box{std::min(front.x, tail.x), std::min(front.y, tail.y), std::max(front.x, tail.x), std::max(front.y, tail.y)};
    for (const Vec& f : foot_) box = {std::min(box[0], f.x), std::min(box[1], f.y), std::max(box[2], f.x), std::max(box[3], f.y)};
    return box;
}

bool BezelSpider::in_sight() const {
    const auto [x0, y0, x1, y1] = reach();
    return x1 > area_.left - kPast && x0 < area_.right + kPast && y1 > area_.top - kPast && y0 < area_.bottom + kPast;
}

// Puts it, as it stands, just beyond the left or right edge, on its way in.
void BezelSpider::come_in(bool right) {
    const auto box = reach();
    const float by = right ? area_.right + kPast - box[0] : area_.left - kPast - box[2];
    at_.x += by;
    for (size_t i = 0; i < 8; ++i) {
        foot_[i].x += by;
        from_[i].x += by;
    }
    pose_.thread = false;
    leaving_ = false;
    coming_ = true;
    const Side s = side(right);
    const float in = mix(s.x0, s.x1, right ? 0.8f - 0.5f * random_() : 0.2f + 0.5f * random_());
    steps_.clear();
    steps_.push_back({Act::Walk, in, std::clamp(at_.y + 25 * random_.spread(), s.y0, s.y1), build().walk * 1.3f});
    begin_next();
    walk(0); // its pose there, at once
}

// One that was not there.
void BezelSpider::enter(bool right, float y) {
    if (pose_.kind != wanted_) {
        const float grown = build().units / spider_build(wanted_).units;
        for (float* v : {&area_.left, &area_.top, &area_.right, &area_.bottom, &area_.hole_left, &area_.hole_right}) *v *= grown;
        y *= grown;
        pose_.kind = wanted_;
    }
    const Side s = side(right);
    at_ = {0, std::clamp(y, s.y0, s.y1), 0};
    heading_ = right ? kPi : 0;
    speed_ = build().walk;
    turning_ = groom_ = dip_ = free_ = flip_ = 0;
    attached_ = true;
    away_ = false;
    lifted_.fill(false);
    swing_.fill(1.0f);
    for (int l = 0; l < 8; ++l) foot_[size_t(l)] = planted(l, 0);
    come_in(right);
}

void BezelSpider::leave() {
    const bool right = at_.x > (area_.hole_left + area_.hole_right) / 2;
    const Side s = side(right);
    steps_.clear();
    steps_.push_back({Act::Walk, right ? area_.right + build().span() * 2 : area_.left - build().span() * 2,
                      std::clamp(at_.y + 20 * random_.spread(), s.y0, s.y1), build().walk * 1.5f});
    leaving_ = true;
    begin_next();
}

void BezelSpider::plan() {
    const bool right = at_.x > (area_.hole_left + area_.hole_right) / 2;
    const Side s = side(right);
    const float walk = build().walk * (0.8f + 0.5f * random_()) * (1 + restless_);
    const float dice = random_();
    if (++calm_ > 3 && dice < 0.12f) { // the other side, rarely
        calm_ = 0;
        leave();
        return;
    }
    if (calm_ > 2 && dice < 0.42f && restless_ < 0.3f) {
        // Down a thread: from high enough, over a clear drop.
        calm_ = 0;
        const float sway = 3.0f, x = mix(s.x0 + sway, std::max(s.x0 + sway, s.x1 - sway), random_());
        const float y = mix(s.y0, s.y1, 0.02f + 0.25f * random_());
        const float belly = build().belly_l + build().head_l;
        const float room = s.y1 - y - belly, drop = room * (0.45f + 0.5f * random_());
        steps_.push_back({Act::Walk, x, y, walk});
        steps_.push_back({Act::Turn, kDown});
        steps_.push_back({Act::Fasten});
        steps_.push_back({Act::Down, drop, build().walk * 1.35f});
        steps_.push_back({Act::Hang, 1.0f + 5.0f * random_()});
        if (random_() < 0.75f) {
            steps_.push_back({Act::Flip});
            // All the way, or it steps back on the bezel sooner.
            steps_.push_back({Act::Up, random_() < 0.6f ? 10.0f : drop * (0.3f + 0.4f * random_()), build().walk});
        }
        steps_.push_back({Act::Land});
        steps_.push_back({Act::Wait, 0.5f + 1.5f * random_()});
        begin_next();
        return;
    }
    if (restless_ >= 0.3f) { // to and fro, never still for long
        const float far = 35 + 55 * random_();
        const auto near = [&](float at, float a, float b) { return std::clamp(at + far * random_.spread(), a, std::max(a, b)); };
        steps_.push_back({Act::Walk, near(at_.x, s.x0, s.x1), near(at_.y, s.y0, s.y1), walk});
        steps_.push_back({Act::Wait, 0.15f + 0.9f * random_() * (1.2f - restless_)});
        begin_next();
        return;
    }
    steps_.push_back({Act::Walk, mix(s.x0, s.x1, random_()), mix(s.y0, s.y1, random_()), walk});
    if (random_() < 0.35f) steps_.push_back({Act::Groom, 1.6f + 3.0f * random_()});
    // Real ones hardly move most of the time.
    const float still = random_();
    steps_.push_back({Act::Wait, 0.8f + 7.0f * still * still});
    begin_next();
}

void BezelSpider::begin_next() { since_ = 0; }

void BezelSpider::feel(float flash, float from_x, float from_y, float alarm) {
    const float mm = 1 / build().units;
    flash_ = std::max(0.0f, flash);
    if (flash_ > 0) flash_from_ = {from_x * mm, from_y * mm, 0};
    alarm_ = sat(alarm);
}

// It gets used to the light: what counts is how sudden it is.
void BezelSpider::watch(float dt) {
    restless_ += (alarm_ - restless_) * std::min(1.0f, dt * 2);
    calm_in_ = std::max(0.0f, calm_in_ - dt);
    const float over = flash_ - used_to_;
    used_to_ += over * std::min(1.0f, dt * (over > 0 ? 0.9f : 0.25f));
    if (peak_ <= 0 && (over < kStart || calm_in_ > 0)) return;
    peak_ = std::max(peak_, over);
    seen_for_ += dt;
    if (seen_for_ < 0.06f) return; // as long as a real one takes to react
    startle(peak_);
    used_to_ = std::max(used_to_, peak_ * 0.6f);
    peak_ = seen_for_ = 0;
}

void BezelSpider::startle(float surprise) {
    const bool right = at_.x > (area_.hole_left + area_.hole_right) / 2;
    const Side s = side(right);
    if (!attached_) {
        if (free_ < 1 || steps_.empty()) return;
        const Act act = steps_.front().act;
        if (act != Act::Down && act != Act::Hang && act != Act::Up) return;
        calm_in_ = 1.5f;
        ++starts_;
        tuck_ = 1;
        spin_v_ += random_() < 0.5f ? -3.0f : 3.0f;
        steps_.push_front({Act::Hang, 0.8f + 1.2f * random_()});
        if (act != Act::Up) { // lets itself fall, as they do
            const float room = s.y1 - anchor_.y - build().belly_l - build().head_l, to = std::min(room, out_ + 14 + 30 * surprise);
            if (to > out_ + 4) steps_.push_front({Act::Down, to, 150, 1});
        }
        begin_next();
        return;
    }
    if (leaving_ || coming_ || at_.x < s.x0 - 1 || at_.x > s.x1 + 1 || at_.y < s.y0 - 1 || at_.y > s.y1 + 1) return;
    calm_in_ = 1.5f;
    // All its legs at once, drawn in, and a jump back.
    Vec back = at_ - flash_from_;
    back.z = 0;
    kick_ = back * (75 / std::max(1.0f, length(back)));
    hop_ = kHop;
    tuck_ = 1;
    speed_ = turning_ = groom_ = 0;
    for (size_t i = 0; i < 8; ++i) {
        lifted_[i] = true;
        swing_[i] = 0;
        from_[i] = foot_[i];
    }
    if (surprise < kBolt) {
        ++starts_;
        steps_.push_front({Act::Wait, 0.7f + 1.3f * random_()}); // then goes on with what it did
        begin_next();
        return;
    }
    // Runs, as far from it as it finds, and stays there a while.
    ++bolts_;
    float x = at_.x, y = at_.y, best = -1e9f;
    for (int i = 0; i < 10; ++i) {
        const float tx = mix(s.x0, s.x1, random_()), ty = mix(s.y0, s.y1, random_());
        const float gone = std::hypot(tx - at_.x, ty - at_.y);
        const float good = std::hypot(tx - flash_from_.x, ty - flash_from_.y) + 0.5f * std::min(gone, 90.0f) - (gone < 40 ? 200.0f : 0.0f);
        if (good > best) best = good, x = tx, y = ty;
    }
    steps_.clear();
    steps_.push_back({Act::Wait, kHop});
    steps_.push_back({Act::Walk, x, y, build().walk * 5, 1});
    steps_.push_back({Act::Wait, 1.5f + 2.5f * random_()});
    begin_next();
}

// The first step of the list: what it asks from the legs, or the thread's state.
void BezelSpider::follow(float dt, float& speed, float& turn) {
    if (steps_.empty()) return;
    const Step s = steps_.front();
    const auto done = [&] {
        steps_.pop_front();
        begin_next();
    };
    switch (s.act) {
    case Act::Walk: {
        const float dx = s.a - at_.x, dy = s.b - at_.y, d = std::hypot(dx, dy);
        const float off = std::remainder(std::atan2(dy, dx) - heading_ + 0.30f * wander(time_ * 0.55f, 3) * std::min(1.0f, d / 25), 2 * kPi);
        burst_left_ -= dt;
        if (leaving_ || coming_) burst_ = std::max(burst_, 0.8f); // no dawdling at the edge
        const bool runs = s.d > 0;
        if (runs) burst_ = 1;
        if (burst_left_ < 0) {
            if (burst_ > 0 && !leaving_ && !coming_ && random_() < 0.22f + 0.25f * restless_) {
                burst_ = 0; // hesitates
                burst_left_ = 0.12f + 0.5f * random_();
            } else {
                burst_ = 0.65f + 0.75f * random_();
                burst_left_ = (0.5f + 1.4f * random_()) * (1 - 0.6f * restless_);
            }
        }
        speed = s.c * burst_ * sat(1.25f - std::fabs(off) * 1.1f) * sat(d / (runs ? 14.0f : 4.0f + 6.0f * restless_) + (runs ? 0.1f : 0.25f));
        const float quick = runs ? 7.5f : 3.0f + 2.0f * restless_;
        turn = burst_ > 0 ? std::clamp(off * (runs ? 9.0f : 3.2f), -quick, quick) : 0;
        if (d < 2.5f) done();
        break;
    }
    case Act::Turn: {
        const float off = turned(heading_, s.a);
        turn = std::clamp(off * 4, -2.6f, 2.6f);
        if (std::fabs(off) < 0.06f) done();
        break;
    }
    case Act::Wait:
        if (since_ > s.a) done();
        break;
    case Act::Groom:
        groom_ = std::min(1.0f, groom_ + dt * 5);
        if (since_ > s.a) done();
        break;
    case Act::Fasten: // the spinnerets touch the bezel
        dip_ = std::min(1.0f, dip_ + dt * 5);
        if (since_ > 0.55f) {
            const float back = build().head_l * 0.5f + build().belly_l;
            anchor_ = at_ + Vec{-std::cos(heading_) * back, -std::sin(heading_) * back, 0.3f};
            out_ = pay_ = free_ = flip_ = haul_ = spin_ = spin_v_ = 0;
            attached_ = false;
            done();
        }
        break;
    case Act::Down: { // in spurts
        free_ = std::min(1.0f, free_ + dt * 1.1f);
        const bool falls = s.c > 0;
        float r = 0.55f + 0.6f * noise({time_ * 1.6f, 2, 2});
        if (noise({time_ * 0.8f, 8, 8}) < 0.30f) r *= 0.12f;
        if (falls) r = 1;
        pay_ += (s.b * r * sat((s.a - out_) / 5 + 0.05f) * ease(0.35f, 1, free_) - pay_) * std::min(1.0f, dt * (falls ? 14.0f : 6.0f));
        out_ += pay_ * dt;
        if (s.a - out_ < 1 && free_ >= 1) done();
        break;
    }
    case Act::Hang:
        pay_ *= std::exp(-dt * 5);
        out_ += pay_ * dt;
        if (since_ > s.a * (1 - 0.7f * restless_)) done();
        break;
    case Act::Flip:
        flip_ = std::min(1.0f, since_ / 1.25f);
        if (since_ > 1.3f) done();
        break;
    case Act::Up: { // hand over hand
        const bool rests = noise({time_ * 0.7f, 4, 9}) < 0.28f;
        const float pull = std::sin(kPi * (haul_ - std::floor(haul_)));
        haul_ += dt * (rests ? 0.2f : 3.1f * std::min(1.0f, since_ * 2));
        pay_ = s.b * (rests ? 0.03f : 0.25f + 1.5f * pull * pull) * std::min(1.0f, since_ * 2);
        out_ -= pay_ * dt;
        if (out_ < s.a) done();
        break;
    }
    case Act::Land:
        free_ = std::max(0.0f, free_ - dt * 1.3f);
        if (free_ <= 0) {
            attached_ = true;
            heading_ = flip_ > 0.5f ? -kDown : kDown;
            speed_ = turning_ = flip_ = 0;
            lifted_.fill(false);
            done();
        }
        break;
    }
}

void BezelSpider::walk(float dt) {
    const SpiderBuild& b = build();
    heading_ += turning_ * dt;
    at_.x += std::cos(heading_) * speed_ * dt;
    at_.y += std::sin(heading_) * speed_ * dt;
    if (hop_ > 0) { // thrown back, never past where it may be
        const Side s = side(at_.x > (area_.hole_left + area_.hole_right) / 2);
        const float x = at_.x + kick_.x * dt, y = at_.y + kick_.y * dt;
        if (x > s.x0 && x < s.x1) at_.x = x;
        if (y > s.y0 && y < s.y1) at_.y = y;
        hop_ -= dt;
    }
    // However fast, never closer to the game than its legs are long.
    if (at_.x > (area_.hole_left + area_.hole_right) / 2) at_.x = std::max(at_.x, side(true).x0);
    else at_.x = std::min(at_.x, side(false).x1);
    // Each foot stays where it is until its turn comes.
    const float mid = b.leg[1], stride = mid * 0.44f;
    const float rate = 0.62f * std::max(std::fabs(speed_), std::fabs(turning_) * mid * 0.6f) / stride; // steps a second
    gait_ += rate * dt;
    const float cycle = rate > 0.031f ? 1 / rate : 9.0f, air = std::clamp(cycle * 0.38f, 0.07f, 0.24f);
    for (int l = 0; l < 8; ++l) {
        const size_t i = size_t(l);
        float turn = gait_ + kGait[i] + 0.03f * wander(time_ * 1.3f, l);
        turn -= std::floor(turn);
        const Vec home = planted(l, 0);
        const float off = std::hypot(home.x - foot_[i].x, home.y - foot_[i].y);
        if (!lifted_[i]) {
            bool go = off > mid * 0.55f;
            if (rate > 0.0744f) {
                go = go || (turn < 0.38f && off > mid * 0.10f);
            } else if (off > mid * 0.22f) { // stopped badly placed: one or two at a time
                go = go || std::count(lifted_.begin(), lifted_.end(), true) < 2;
            }
            if (go) {
                lifted_[i] = true;
                swing_[i] = 0;
                from_[i] = foot_[i];
            }
        }
        if (!lifted_[i]) continue;
        Vec to = planted(l, std::min(0.5f, air * (1 - swing_[i]) + cycle * 0.31f * sat(rate * 3.2f)));
        if (hop_ > 0) to = {mix(to.x, at_.x, 0.22f), mix(to.y, at_.y, 0.22f), to.z};
        if (at_.x > area_.hole_right) to.x = std::max(to.x, area_.hole_right + 1);
        else if (at_.x < area_.hole_left) to.x = std::min(to.x, area_.hole_left - 1);
        swing_[i] = std::min(1.0f, swing_[i] + dt / (hop_ > 0 ? kHop * 0.8f : air));
        foot_[i] = mix(from_[i], to, ease(0, 1, swing_[i]));
        foot_[i].z = 0.12f + std::sin(kPi * swing_[i]) * b.leg[i % 4] * 0.10f;
        if (swing_[i] >= 1) {
            lifted_[i] = false;
            foot_[i].z = 0.12f;
        }
    }
    // The body rides on them.
    Vec carried{};
    for (int l = 0; l < 8; ++l) carried = carried + (foot_[size_t(l)] - planted(l, 0));
    carried = carried * (0.10f / 8);
    const float beat = gait_ * 2 * kPi, moving = sat(speed_ / 15);
    pose_.at = {at_.x + carried.x, at_.y + carried.y,
                b.stands + 0.12f + 0.06f * std::sin(time_ * 2.1f) + 0.12f * std::sin(beat * 2) * moving - dip_ * 0.3f - b.stands * 0.30f * tuck_ +
                    0.10f * restless_ * std::sin(time_ * 19)};
    pose_.frame = turn_z(heading_ + 0.03f * std::sin(beat) * moving) * turn_x(0.03f * std::sin(beat) * moving) * turn_y(-0.22f * dip_);
    pose_.foot = foot_;
    pose_.bend.fill(0);
    if (groom_ > 0) { // draws a front leg through its fangs, then the other
        const float s = time_ * 0.5f, f = s - std::floor(s), w = groom_ * ease(0, 0.12f, f) * (1 - ease(0.88f, 1, f));
        const size_t l = int(std::floor(s)) & 1 ? 4 : 0;
        const float q = 0.5f - 0.5f * std::cos(time_ * 7);
        const Vec mouth{b.head_l * 0.75f + b.leg[0] * (0.06f + 0.20f * q), (l ? 1.0f : -1.0f) * (0.3f + q), -0.8f + 1.6f * q};
        pose_.foot[l] = mix(pose_.foot[l], pose_.at + pose_.frame * mouth, w);
        pose_.foot[l].z += std::sin(kPi * w) * 2;
        pose_.bend[l] = w;
    }
    for (size_t i = 0; i < 2; ++i) { // restless, its front legs feel the air when it stops
        const size_t l = i * 4;
        const float to = lifted_[l] || groom_ > 0 ? 0 : restless_ * (1 - moving) * (1 - tuck_) * sat(2.5f * wander(time_ * 1.4f, 80 + int(i)));
        feels_[i] += std::clamp(to - feels_[i], -dt * 7, dt * 7);
        const Vec up = pose_.frame * Vec{-b.leg[0] * 0.06f, 0, b.leg[0] * (0.17f + 0.05f * std::sin(time_ * 13 + float(i)))};
        pose_.foot[l] = pose_.foot[l] + up * feels_[i];
    }
    pose_.belly_up = 0.05f + 0.02f * std::sin(time_ * 1.7f) - 0.42f * dip_ + 0.03f * std::sin(beat * 2) * moving;
    pose_.belly_side = -0.07f * turning_ + 0.035f * std::sin(beat + 0.8f) * moving;
}

void BezelSpider::hang(float dt) {
    const SpiderBuild& b = build();
    const float h = ease(0, 1, free_), up = ease(0, 1, flip_), curl = std::sin(kPi * up);
    // A slow pendulum, quicker near its anchor, that also turns round its thread.
    sway_ += dt * std::sqrt(9800 / std::max(6.0f, out_)) * 0.22f;
    const float drift = 0.045f * std::sin(sway_) * (0.6f + 0.4f * wander(time_ * 0.2f, 9)) + 0.02f * wander(time_ * 0.6f, 14);
    // Never far: it stays over the bezel.
    const float swing = std::clamp(drift, -3.0f / std::max(3.0f, out_), 3.0f / std::max(3.0f, out_));
    const float aim = 1.15f * wander(time_ * 0.23f, 21) + 0.35f * wander(time_ * 0.7f, 22);
    spin_v_ += ((aim - spin_) * 1.6f - spin_v_ * 1.4f) * dt;
    spin_ += spin_v_ * dt;

    const float back = b.head_l * 0.5f + b.belly_l;
    const bool landing = !steps_.empty() && steps_.front().act == Act::Land;
    Vec c = anchor_ + Vec{std::sin(swing) * out_ * h, (out_ + back) * std::cos(swing * h), 0};
    c.y += up * (b.leg[0] * 0.30f - back); // head up, it hangs from its front legs
    c.z = mix(b.stands + 0.12f, 15 + 1.5f * std::sin(time_ * 0.9f), h);
    if (!landing && flip_ <= 0) c = mix({at_.x, at_.y, b.stands + 0.12f}, c, h);
    const float down = flip_ > 0 || landing ? kDown : heading_ + turned(heading_, kDown) * h;
    const float s = spin_ * h;
    const Frame round{{std::cos(s), 0, -std::sin(s)}, {0, 1, 0}, {std::sin(s), 0, std::cos(s)}};
    pose_.at = c;
    pose_.frame = round * turn_z(down + kPi * up + swing) * turn_y(-0.12f * h + 0.35f * curl - 0.22f * dip_);
    pose_.belly_up = mix(0.05f, 0.10f + 0.25f * up, h) - 0.42f * dip_;
    pose_.belly_side = 0.04f * wander(time_ * 0.8f, 31) * h;
    pose_.bend.fill(0);

    if (landing) { // feels for the bezel
        at_ = {c.x, c.y, 0};
        heading_ = flip_ > 0.5f ? -kDown : kDown;
        for (int l = 0; l < 8; ++l) foot_[size_t(l)] = planted(l, 0);
    }
    for (int l = 0; l < 8; ++l) {
        const size_t i = size_t(l), k = i % 4;
        const float sd = l < 4 ? -1.0f : 1.0f, wobble = 0.5f * wander(time_ * 0.9f, 60 + l);
        static constexpr std::array<float, 4> kAngle = {20, 52, 104, 150}, kOut = {0.70f, 0.62f, 0.55f, 0.50f};
        const float a = (kAngle[k] + 4 * wander(time_ * 0.5f, 70 + l)) * kPi / 180, r = b.leg[k] * kOut[k] * (1 + 0.05f * wobble);
        const Vec hip = b.hip(l);
        // Going down: the front legs ahead, a back one on the thread.
        Vec down_foot{hip.x + std::cos(a) * r, hip.y + sd * std::sin(a) * r * 0.85f, -b.leg[k] * 0.16f + wobble};
        const bool holds = k == 3 && l >= 4;
        if (holds) down_foot = {-back - 1.6f - 1.2f * (0.5f + 0.5f * std::sin(time_ * 5) * sat(pay_ / 10)), 0, -0.5f};
        // Going up: the first two pairs haul the thread in turn.
        Vec up_foot = down_foot;
        up_foot.y = hip.y + sd * std::sin(a) * r * 0.8f;
        if (holds) up_foot = {down_foot.x * 0.55f, sd * b.leg[3] * 0.32f, -3};
        if (k < 2) {
            float f = haul_ * 0.5f + (l >= 4 ? 0.5f : 0.0f) + (k ? 0.25f : 0.0f);
            f -= std::floor(f);
            const float along = f < 0.65f ? 1 - f / 0.65f : ease(0, 1, (f - 0.65f) / 0.35f), off = f < 0.65f ? 0 : std::sin(kPi * (f - 0.65f) / 0.35f);
            up_foot = {b.head_l * 0.4f + b.leg[k] * mix(k ? 0.22f : 0.36f, k ? 0.50f : 0.70f, along), sd * (0.10f + 1.5f * off), -0.9f + 1.2f * off};
        }
        Vec f = mix(down_foot, up_foot, up);
        if (!holds) f = mix(f, {f.x * 0.55f, f.y * 0.5f, f.z - 1.5f}, tuck_ * 0.7f * (1 - up));
        f = mix(f, {f.x * 0.55f, f.y * 0.5f, f.z - 2.5f}, curl * 0.8f);
        const float w = ease(0, 1, sat((free_ - 0.09f * float((l * 3) % 8)) / 0.36f)); // one leg after the other
        pose_.foot[i] = mix(foot_[i], pose_.at + pose_.frame * f, w);
        pose_.foot[i].z += std::sin(kPi * w) * 1.5f;
    }
    const Vec spinnerets = pose_.at + pose_.frame * Vec{-back - 0.6f, 0, -0.5f}, mouth = pose_.at + pose_.frame * Vec{b.head_l * 0.62f, 0, -0.9f};
    pose_.thread = true;
    pose_.thread_from = anchor_;
    pose_.thread_to = mix(spinnerets, mouth, sat(up * 2));
    pose_.thread_light = 1;
}

void BezelSpider::step(float seconds, const Area& area) {
    const float mm = 1 / build().units;
    area_ = {area.left * mm, area.top * mm, area.right * mm, area.bottom * mm, area.hole_left * mm, area.hole_right * mm};
    const float need = 2 * build().span() + 4;
    room_ = area_.hole_left - area_.left >= need && area_.right - area_.hole_right >= need && area_.bottom - area_.top >= 2 * need;
    if (!room_) {
        away_ = true;
        back_in_ = 0.3f;
        return;
    }
    seconds = std::clamp(seconds, 0.0f, 0.1f);
    if (away_) {
        back_in_ -= seconds;
        if (back_in_ <= 0) enter(back_right_, mix(area_.top, area_.bottom, random_()));
        return;
    }
    while (seconds > 1e-5f && !away_) {
        const float dt = std::min(seconds, 1 / 60.0f);
        seconds -= dt;
        time_ += dt;
        since_ += dt;
        if (attached_) {
            const bool right = at_.x > (area_.hole_left + area_.hole_right) / 2;
            const Side s = side(right);
            if (in_sight()) {
                coming_ = false;
            } else if (!coming_) {
                // Out: at once by the other side, at the same height.
                if (wanted_ == pose_.kind && at_.y > s.y0 && at_.y < s.y1) come_in(!right);
                else enter(!right, at_.y);
                break;
            }
            if (!leaving_) {
                if (wanted_ != pose_.kind && !coming_) {
                    leave();
                } else {
                    // The window shows less of the bezel than it did: back in sight.
                    const bool walks = !steps_.empty() && steps_.front().act == Act::Walk;
                    if (walks && (steps_.front().a < s.x0 - 1 || steps_.front().a > s.x1 + 1 || steps_.front().b < s.y0 - 1 || steps_.front().b > s.y1 + 1))
                        steps_.clear();
                    if (steps_.empty()) plan();
                }
            }
        }
        watch(dt);
        const bool still = !steps_.empty() && (steps_.front().act == Act::Wait || (!attached_ && steps_.front().act != Act::Up));
        tuck_ = std::max(0.0f, tuck_ - dt * (still ? 0.6f : 5.0f));
        float speed = 0, turn = 0;
        groom_ = std::max(0.0f, groom_ - dt * 3);
        dip_ = std::max(0.0f, dip_ - dt * 2);
        follow(dt, speed, turn);
        speed_ += (speed - speed_) * std::min(1.0f, dt * (speed > speed_ ? 7.0f + 5.0f * sat(speed / build().walk - 3) : 12.0f));
        turning_ += (turn - turning_) * std::min(1.0f, dt * (std::fabs(turn) > 5 ? 18.0f : 9.0f));
        for (int i = 0; i < 2; ++i)
            pose_.palp[size_t(i)] = {0.35f * wander(time_ * 3.3f, 40 + i), 0.35f * wander(time_ * 2.7f, 44 + i),
                                     0.55f * wander(time_ * 4.1f, 47 + i) + groom_ * 0.6f * std::sin(time_ * 14 + float(i) * 3)};
        if (attached_) {
            if (pose_.thread) { // let go, it drifts away
                pose_.thread_light -= dt / 1.4f;
                pose_.thread_to = pose_.thread_to + Vec{dt * 2.5f * std::sin(time_ * 2), -dt * 1.5f, 0};
                if (pose_.thread_light <= 0) pose_.thread = false;
            }
            walk(dt);
        } else {
            hang(dt);
        }
    }
}

} // namespace ae
