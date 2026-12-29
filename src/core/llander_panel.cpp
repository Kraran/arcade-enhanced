#include "core/llander_panel.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace ae {

namespace {

using P = LanderPanel;
constexpr float kPi = 3.14159265f;
constexpr double kNever = -1.0e6;
constexpr double kTest = 46.0;       // frames the lights are all on as a mission starts
constexpr double kCall = 82.0;       // ... the program alarm is shown
constexpr int kRefresh = 12;         // the computer's numbers change that often

int bcd(uint8_t v) { return std::min(9, v >> 4) * 10 + std::min(9, v & 15); }
int bcd2(const LunarLander& g, uint16_t at) { return bcd(g.peek(uint16_t(at + 1))) * 100 + bcd(g.peek(at)); }
float ramp(double t, double from, double to) { return float(std::clamp((t - from) / (to - from), 0.0, 1.0)); }
float smooth(float u) { return u * u * (3.0f - 2.0f * u); }
float wave(double t, double period, double phase) { return float(std::sin(6.283185307 * (t / period + phase))); }
// 0 to 1, the same for the same number.
float chance(uint32_t n) {
    n = (n ^ 61u) ^ (n >> 16);
    n *= 9u;
    n ^= n >> 4;
    n *= 0x27d4eb2du;
    n ^= n >> 15;
    return float(n & 0xFFFFFFu) / float(0x1000000);
}
std::array<char, 2> two(int v) { return {char('0' + v / 10 % 10), char('0' + v % 10)}; }
std::array<char, 6> five(int v) {
    char s[16];
    std::snprintf(s, sizeof s, "%c%05d", v < 0 ? '-' : '+', std::min(std::abs(v), 99999));
    return {s[0], s[1], s[2], s[3], s[4], s[5]};
}

} // namespace

void LanderPanel::reset() {
    *this = LanderPanel(0);
}

LanderPanel::LanderPanel(int) : began_(kNever), crashed_(kNever), landed_(kNever), called_(kNever) {
    constexpr float kRest[kNeedles] = {0.0f, 0.0f, 0.30f, 0.28f, 0.72f, 0.75f, 0.9f, 0.92f, 0.95f, 0.93f, 0.45f, 0.60f, 0.88f, 0.96f, 0.0f};
    for (int i = 0; i < kNeedles; ++i) needles_[size_t(i)].jump(kRest[i]);
    power_.jump(1.0f);
}

void LanderPanel::update(const LunarLander& g) {
    const uint64_t frame = g.frame_count();
    const double t = double(frame);
    const LanderWatcher::Events ev = watch_.update(g);
    const uint8_t phase = g.booting() ? 0 : g.peek(LunarLander::kPhase);
    const State state = phase & 0x40 ? Flying : phase & 0x80 ? (ev.crash || state_ == Crashed ? Crashed : Landed) : phase & 0x20 ? Choosing : Waiting;
    const bool first = !valid_ || frame != frame_ + 1; // elsewhere in time: nothing glides
    frame_ = frame;
    valid_ = true;

    fuel_ = g.fuel();
    if (state == Flying && state_ != Flying) {
        if (state_ != Landed && !first) began_ = t;
        if (state_ == Waiting || state_ == Choosing) tank_ = 0;
        flight_ = 0;
        used_a_ = used_b_ = 0.0f;
        place_x_ = -1;
        // Once in a while, the alarm of Apollo 11 on the way down.
        alarm_due_ = chance(uint32_t(frame)) < 0.34f;
        called_ = crashed_ = landed_ = kNever;
    }
    if (ev.crash) crashed_ = t;
    if (ev.landed) landed_ = t;
    if (state != Crashed && state != Flying) crashed_ = std::min(crashed_, t - 400.0);
    if (state != Landed) landed_ = kNever;
    state_ = state;
    const bool flying = state == Flying, out = state == Crashed;
    if (flying) ++flight_;
    tank_ = std::max(tank_, fuel_);

    // What the game shows. Its speeds have no sign: the way it moves gives it.
    const float height = float(bcd2(g, LunarLander::kAltitude));
    const float across = float(bcd2(g, LunarLander::kDriftSpeed)), down = float(bcd2(g, LunarLander::kSinkSpeed));
    const auto [px, py] = g.lander_place();
    if (flying && place_x_ >= 0) {
        // (Not the altitude's change: it is over the ground, which goes down too.)
        const int moved = px - place_x_, rose = py - place_y_;
        if (std::abs(moved) < 64 * 24 && std::abs(rose) < 64 * 24) { // else another view
            if (moved != 0) side_ = moved > 0 ? 1.0f : -1.0f;
            if (rose != 0) up_ = rose > 0 ? 1.0f : -1.0f;
        }
    }
    place_x_ = px;
    place_y_ = py;
    const bool shown = flying || state == Landed || out;
    const float gone = first ? 1.0f : 0.35f;
    altitude_.follow(shown ? height : 0.0f, first ? 1.0f : flying ? 0.5f : 0.08f);
    climb_.follow(flying ? up_ * down : 0.0f, gone * 0.5f);
    drift_.follow(flying ? side_ * across : 0.0f, gone * 0.5f);
    if (first || frame % kRefresh == 0 || !flying) {
        shown_altitude_ = int(height);
        shown_climb_ = int(up_ * down);
        shown_drift_ = int(side_ * across);
    }
    if (shown) clock_ = {bcd(g.peek(LunarLander::kMinutes)), bcd(g.peek(LunarLander::kSeconds))};
    else if (state == Choosing) clock_ = {0, 0};

    // The lander's angle as it is drawn; the world turns the other way.
    const float angle = shown ? float((g.peek(LunarLander::kHeading) & 31) - 8) * 2.0f * kPi / 32.0f - g.lander_turn() : 0.0f;
    // The short way round.
    const float target = lean_.now + std::remainder(angle - lean_.now, 2.0f * kPi);
    lean_.follow(target, first ? 1.0f : shown ? 0.6f : 0.05f);
    along_.was = along_.now;
    along_.now += drift_.now * 0.016f + (shown ? 0.0f : 0.25f);
    if (along_.now > 1.0e5f || along_.now < -1.0e5f) along_.jump(0.0f);
    dust_.follow(flying ? std::min(1.0f, float(g.dust_particles()) / 45.0f) : 0.0f, 0.06f);

    // The flame, and where the lander is in the picture.
    const float lever = flying && fuel_ > 0 ? float(g.lever()) / 254.0f : 0.0f;
    level_.follow(flying && g.flame_shown() ? std::max(lever, 0.12f) : 0.0f, 0.4f);
    x_.jump(float(px) / 64.0f - float(LunarLander::kLeftX));
    y_.jump(float(LunarLander::kTopY) - float(py) / 64.0f);

    // The needles.
    const auto to = [&](Needle n, float v, float share) { needles_[size_t(n)].follow(std::clamp(v, 0.0f, 1.0f), first ? 1.0f : share); };
    const float shiver = level_.now * 0.018f;
    const auto trembling = [&](uint32_t n) { return shiver * (chance(uint32_t(frame) * 7u + n) - 0.5f) * 2.0f; };
    const float asked = flying ? float(g.thrust) / 254.0f : 0.0f;
    const float left = !shown ? 0.92f : tank_ > 0 ? float(fuel_) / float(tank_) : 0.0f;
    heat_ += ((level_.now > 0.02f ? 0.45f + 0.50f * level_.now : 0.0f) - heat_) * 0.006f;
    if (flying && g.inputs.p1_left) used_a_ = std::min(0.8f, used_a_ + 0.0009f);
    if (flying && g.inputs.p1_right) used_b_ = std::min(0.8f, used_b_ + 0.0009f);
    const auto sag = [&](float v) { return out ? v * 0.12f : v; };
    to(ThrustAsked, asked, 0.45f);
    to(ThrustGiven, level_.now + trembling(1), 0.30f);
    to(TempFuel, 0.30f + 0.62f * heat_ + trembling(2), 0.12f);
    to(TempOx, 0.28f + 0.55f * heat_ + trembling(3), 0.12f);
    to(PressFuel, sag(0.30f + 0.45f * left - 0.10f * level_.now + trembling(4)), 0.15f);
    to(PressOx, sag(0.32f + 0.45f * left - 0.09f * level_.now + trembling(5)), 0.15f);
    to(Ox, sag(left * 0.985f), 0.08f);
    to(Fuel, sag(left), 0.08f);
    to(RcsA, sag(0.95f - used_a_), 0.10f);
    to(RcsB, sag(0.93f - used_b_), 0.10f);
    to(GlycolTemp, 0.45f + 0.20f * heat_ + 0.02f * wave(t, 700.0, 0.0), 0.05f);
    to(GlycolPress, sag(0.60f + 0.02f * wave(t, 530.0, 0.3)), 0.05f);
    to(OxygenDescent, sag(0.88f - 0.25f * float(clock_.minutes * 60 + clock_.seconds) / 600.0f), 0.05f);
    to(OxygenAscent, sag(0.96f), 0.05f);
    to(Weight, level_.now * 0.62f + trembling(6), 0.25f);

    // What is wrong.
    low_.follow(g.fuel_low() || (flying && fuel_ == 0) ? 1.0f : 0.0f, 0.2f);
    const float safe = 15.0f + 0.16f * height;
    danger_.follow(flying && height < 450.0f && up_ < 0.0f && down > safe ? 1.0f : 0.0f, 0.2f);
    tilted_.follow(flying ? std::fabs(std::remainder(angle, 2.0f * kPi)) : 0.0f, 0.5f);
    abort_.follow(flying && (g.inputs.p1_button3 || g.inputs.p2_button3) ? 1.0f : 0.0f, 0.3f);
    if (flying && alarm_due_ && flight_ > 82 && height < 1100.0f && height > 500.0f) {
        called_ = t;
        alarm_due_ = false;
    }
    // The power: gone a moment after a crash, back for the next lander.
    power_.follow(out && t - crashed_ > 26.0 ? 0.0f : 1.0f, first ? 1.0f : out ? 0.10f : 0.06f);
}

float LanderPanel::between(double t) const { return float(std::clamp(t - double(frame_) + 1.0, 0.0, 1.0)); }

float LanderPanel::beat(double t) const { return smooth(0.5f + 0.5f * std::clamp(1.6f * wave(t, 29.0, 0.0), -1.0f, 1.0f)); }

float LanderPanel::testing(double t) const {
    const double age = t - began_;
    return age < 0.0 || age > kTest + 8.0 ? 0.0f : ramp(age, 0.0, 4.0) * (1.0f - ramp(age, kTest, kTest + 8.0));
}

bool LanderPanel::program_alarm(double t) const { return t >= called_ && t < called_ + kCall && state_ == Flying; }

float LanderPanel::needle(int which, double t) const { return std::clamp(needles_[size_t(which)].at(between(t)), 0.0f, 1.0f); }

LanderPanel::Attitude LanderPanel::attitude(double t) const {
    const float u = between(t);
    return {lean_.at(u), std::clamp(climb_.at(u) / 200.0f, -1.0f, 1.0f) * 0.45f - 0.05f, 0.5f + along_.at(u) * 0.004f};
}

LanderPanel::Outside LanderPanel::outside(double t) const {
    const float u = between(t), high = state_ == Waiting || state_ == Choosing ? 1500.0f : std::max(0.0f, altitude_.at(u));
    // Twice nearer on the ground.
    return {1.0f + 1.0f / (1.0f + high / 260.0f), along_.at(u) * 6.0f, dust_.at(u)};
}

float LanderPanel::power(double t) const {
    const float p = power_.at(between(t));
    const double age = t - crashed_;
    // It wavers before it goes.
    const float waver = state_ == Crashed && age >= 0.0 && age < 60.0 ? 1.0f - 0.35f * ramp(age, 0.0, 8.0) * (0.5f + 0.5f * wave(age, 17.0, -0.25)) : 1.0f;
    return p * waver;
}

float LanderPanel::alarm(double t) const {
    const double age = t - crashed_;
    float red = 0.0f;
    if (state_ == Crashed && age >= 0.0) red = ramp(age, 6.0, 20.0) * (1.0f - ramp(age, 170.0, 260.0)) * (0.25f + 0.75f * beat(t));
    return std::max(red, 0.30f * low_.at(between(t)) * beat(t));
}

float LanderPanel::contact(double t) const {
    const float low = state_ == Flying && altitude_.at(between(t)) < 6.0f && flight_ > 60 ? 1.0f : 0.0f;
    const float down = state_ == Landed ? 1.0f : 0.0f;
    return std::max({low, down, testing(t)});
}

float LanderPanel::abort(double t) const { return std::max(testing(t), abort_.at(between(t))); }

float LanderPanel::tile(int i, double t) const {
    const float test = testing(t), u = between(t), b = 0.25f + 0.75f * beat(t);
    if (state_ == Crashed) {
        // One after the other, then those that stay beat until the power is gone.
        const double age = t - crashed_, at = 3.0 + 26.0 * double(chance(uint32_t(i) * 31u + 5u));
        const bool stays = chance(uint32_t(i) * 17u + 3u) < 0.6f;
        const float on = ramp(age, at, at + 3.0) * (stays ? b : 1.0f - ramp(age, at + 14.0, at + 20.0));
        return std::max(on * (1.0f - 0.55f * ramp(age, 170.0, 260.0)), test);
    }
    const float low = low_.at(u), sink = danger_.at(u), tilt = tilted_.at(u), engine = level_.at(u);
    float on = 0.0f;
    switch (i) {
    case 2: on = std::max(low, sink); break;                                               // CWEA
    case 4: on = state_ == Flying && fuel_ == 0 ? 1.0f : 0.0f; break;                      // DES REG
    case 5: on = low * b; break;                                                           // DES QTY
    case 6: on = std::clamp((tilt - 1.0f) * 6.0f, 0.0f, 1.0f) * std::min(1.0f, engine * 6.0f); break; // ENG GMBL
    case 8: on = sink * b; break;                                                          // ALT
    case 11: on = abort_.at(u); break;                                                     // AGS
    case 12: on = program_alarm(t) ? 1.0f : 0.0f; break;                                   // LGC
    case 15: on = needles_[RcsA].at(u) < 0.45f ? 1.0f : 0.0f; break;                       // RCS A REG
    case 19: on = std::clamp((tilt - 0.8f) * 6.0f, 0.0f, 1.0f); break;                     // LDG RDR: it no longer sees the ground
    default: break;
    }
    return std::max(on, test);
}

float LanderPanel::legend(int i, double t) const {
    const float test = testing(t), u = between(t), b = 0.25f + 0.75f * beat(t), power = this->power(t);
    const double call = t - 370.0 * std::floor(t / 370.0);
    float on = 0.0f;
    switch (i) {
    case 0: on = state_ == Flying && call > 40.0 && call < 62.0 ? 1.0f : 0.0f; break; // UPLINK ACTY
    case 1: on = state_ == Waiting ? 0.9f : 0.0f; break;                              // NO ATT
    case 2: on = state_ == Waiting ? 0.9f : 0.0f; break;                              // STBY
    case 3: on = state_ == Choosing ? b : 0.0f; break;                                // KEY REL
    case 4: on = state_ == Crashed ? b : 0.0f; break;                                 // OPR ERR
    case 6: on = abort_.at(u); break;                                                 // NO DAP
    case 7: on = needles_[TempFuel].at(u) > 0.80f ? 1.0f : 0.0f; break;               // TEMP
    case 8: on = std::clamp((tilted_.at(u) - 1.2f) * 6.0f, 0.0f, 1.0f); break;        // GIMBAL LOCK
    case 9: on = program_alarm(t) || state_ == Crashed ? 1.0f : 0.0f; break;          // PROG
    case 10: on = state_ == Crashed ? 1.0f : 0.0f; break;                             // RESTART
    case 12: on = std::clamp((tilted_.at(u) - 0.8f) * 6.0f, 0.0f, 1.0f); break;       // ALT: no radar
    case 13: on = danger_.at(u) * b; break;                                           // VEL
    default: break;
    }
    return std::max(on, test) * power;
}

LanderPanel::Display LanderPanel::display(double t) const {
    Display d;
    constexpr std::array<char, 6> kBlank = {' ', ' ', ' ', ' ', ' ', ' '};
    constexpr std::array<char, 2> kNone = {' ', ' '};
    d.program = d.verb = d.noun = kNone;
    d.lines = {kBlank, kBlank, kBlank};
    // It thinks now and then, more in flight.
    d.working = chance(uint32_t(std::floor(t / 14.0))) < (state_ == Flying ? 0.45f : 0.08f);
    if (testing(t) > 0.5f) {
        d.program = d.verb = d.noun = {'8', '8'};
        d.lines.fill({'+', '8', '8', '8', '8', '8'});
        d.working = true;
        return d;
    }
    switch (state_) {
    case Waiting: d.program = two(0); break;
    case Choosing: // another program is asked for
        d.program = two(0);
        if (beat(t) > 0.5f) d.verb = two(37);
        break;
    case Flying:
        if (program_alarm(t)) {
            d.program = two(63);
            d.verb = two(5);
            d.noun = two(9);
            d.lines[0] = {' ', '0', '1', '2', '0', '2'};
            break;
        }
        d.program = two(abort_.now > 0.5f ? 70 : shown_altitude_ > 1000 ? 63 : shown_altitude_ > 350 ? 64 : 66);
        d.verb = two(6);
        d.noun = two(60);
        d.lines = {five(shown_drift_), five(shown_climb_), five(shown_altitude_)};
        break;
    case Landed: // where Apollo 11 is: 0.67 north, 23.47 east
        d.program = two(68);
        d.verb = two(6);
        d.noun = two(43);
        d.lines = {five(67), five(2347), five(shown_altitude_)};
        break;
    case Crashed: // the last numbers, frozen
        d.program = two(shown_altitude_ > 350 ? 64 : 66);
        d.verb = two(5);
        d.noun = two(9);
        d.lines = {five(shown_drift_), five(shown_climb_), five(shown_altitude_)};
        break;
    }
    return d;
}

std::vector<BezelLamp> LanderPanel::lamps(double t) const {
    std::vector<BezelLamp> out;
    const float u = between(t), x = x_.at(u), y = y_.at(u);
    if (const float level = level_.at(u); level > 0.02f) {
        const float flicker = 1.0f + 0.07f * wave(t, 9.0, 0.0) + 0.05f * wave(t, 5.3, 0.4);
        const float s = (0.35f + 0.95f * level) * flicker;
        // Larger and lower in the close view, near the ground.
        const float near = altitude_.at(u) < 400.0f ? 1.35f : 1.0f;
        out.push_back({x, y + 14.0f, {1.00f * s * near, 0.60f * s * near, 0.27f * s * near}, 330.0f, false});
    }
    if (const double age = t - crashed_; state_ == Crashed && age >= 0.0 && age < 190.0) {
        const float flash = ramp(age, 0.0, 2.0) * (1.0f - smooth(ramp(age, 2.0, 34.0))), fire = ramp(age, 0.0, 4.0) * (1.0f - smooth(ramp(age, 20.0, 190.0)));
        const float s = fire * (0.9f + 0.1f * wave(t, 11.0, 0.2));
        out.push_back({x, y, {2.6f * flash + 1.5f * s, 2.1f * flash + 0.62f * s, 1.5f * flash + 0.16f * s}, 520.0f, false});
    }
    if (const double age = t - landed_; state_ == Landed && age >= 0.0 && age < 110.0) {
        const float s = smooth(ramp(age, 0.0, 14.0)) * (1.0f - smooth(ramp(age, 40.0, 110.0)));
        out.push_back({x, y, {0.35f * s, 1.15f * s, 0.60f * s}, 480.0f, false});
    }
    return out;
}

LanderPanel::Shake LanderPanel::shake(double t) const {
    const double crash = t - crashed_, land = t - landed_;
    if (state_ == Crashed && crash >= 0.0 && crash < 40.0) {
        const float s = 15.0f * ramp(crash, 0.0, 1.5) * (1.0f - ramp(crash, 1.5, 40.0)) * (1.0f - ramp(crash, 1.5, 40.0));
        return {s * wave(crash, 5.1, 0.1), s * wave(crash, 4.3, 0.35)};
    }
    if (state_ == Landed && land >= 0.0 && land < 18.0) {
        const float s = 5.0f * ramp(land, 0.0, 1.5) * (1.0f - ramp(land, 1.5, 18.0));
        return {0.0f, s * std::fabs(wave(land, 12.0, 0.0))};
    }
    return {0.0f, 0.0f};
}

} // namespace ae
