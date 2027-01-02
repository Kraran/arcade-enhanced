#include "core/llander.h"
#include "core/game_text.h"
#include "core/stereo.h"

#include <algorithm>
#include <string>
#include <cmath>
#include <cstring>

namespace ae {

namespace {

const std::vector<RomSet>& rom_sets() {
    static const std::vector<RomSet> sets = {
        {"llander",
         {
             {"034572-02.f1", 0x6000, 0x800, "5a15eaeaf825ccdf9ce013a6789cf51da20f785c"},
             {"034571-02.de1", 0x6800, 0x800, "4be6cef5af38734d580cbfb7e4070fe7981ddfd6"},
             {"034570-01.c1", 0x7000, 0x800, "ecf4430a0040c227c896aa2cd81ee03960b4d641"},
             {"034569-02.b1", 0x7800, 0x800, "9b21ba5e1518079c326ca6e15b9993e6c4483caa"},
             {"034599-01.r3", 0x4800, 0x800, "6ecb40169b797d9eb623bcb17872f745b1bf20fa"},
             {"034598-01.np3", 0x5000, 0x800, "eb4ffc289d254f699f821df3146aa2c6cd78597f"},
             {"034597-01.m3", 0x5800, 0x800, "e685b094c1261a351e4e82dfb487462163f136a4"},
             {"034602-01.c8", 0x0000, 0x100, "8cbded64d1dd35b18c4d5cece00f77e7b2cab2ad"},
         }},
    };
    return sets;
}

constexpr uint32_t kStateMagic = 0x324C4541; // "AEL2" (AEL1 had no lever counter)
constexpr float kMasterGain = 0.8f;

} // namespace

const GameInfo LunarLander::kInfo = {
    "llander", "Lunar Lander", "Atari", 1979, 8, kScreenWidth, kScreenHeight, kRefreshHz, false, 3, 9999, 1, true, true,
};

LunarLander::LunarLander()
    : cpu_(M6502::Bus{
          [this](uint16_t a) { return read(a); },
          [this](uint16_t a, uint8_t v) { write(a, v); },
      }),
      rom_(kImageSize, 0), sound_(kSoundRate) {}

RomLoadResult LunarLander::load_roms(const std::string& path) {
    RomLoadResult r = load_rom_set(path, rom_sets(), kImageSize);
    if (r.ok) load_image(r.program);
    return r;
}

void LunarLander::load_image(const std::vector<uint8_t>& image) {
    rom_ = image;
    rom_.resize(kImageSize, 0);
    reset();
    // The letters' drawings: blank, 0-9, A-Z (vector ROM 57A2).
    static constexpr VectorText::Letters kLetters = {0xB93, 0xB44, 0xB95, 0xB99, 0xBA1, 0xBA8, 0xBAF, 0xBB6, 0xBBD, 0xBC2, 0xBCA, 0xADF, 0xAE7,
        0xAF4, 0xAFA, 0xB02, 0xB0A, 0xB11, 0xB1A, 0xB21, 0xB28, 0xB2E, 0xB34, 0xB39, 0xB3F, 0xB44,
        0xB4A, 0xB51, 0xB5A, 0xB62, 0xB69, 0xB6F, 0xB75, 0xB7A, 0xB81, 0xB86, 0xB8D};
    texts_.set_font(
        kLetters,
        [](const void* ctx, uint16_t off) {
            return static_cast<const LunarLander*>(ctx)->peek(uint16_t(0x4000 + (off & 0x1FFF)));
        },
        this);
}

void LunarLander::reset() {
    prev_ok_ = false;
    ram_.fill(0);
    vram_.fill(0);
    lamps_ = 0;
    lever_ = 0;
    cycles_ = 0;
    next_nmi_ = kCyclesPerNmi;
    dvg_done_ = 0;
    frames_ = dvg_starts_ = 0;
    booted_ = false;
    bonus_phase_ = 0;
    bonus_base_ = bonus_wait_ = last_bonus_ = 0;
    bonus_frame_ = 0;
    drawing_.clear();
    shown_.clear();
    before_.clear();
    before_ok_ = false;
    go_frame_ = go_frame_before_ = 0;
    heading_ = -1;
    turn_ = turn_before_ = 0.0f;
    sound_.reset();
    sound_left_ = 0.0;
    samples_.clear();
    cpu_.reset();
    clear_fx();
}

uint8_t LunarLander::peek(uint16_t addr) const {
    addr &= 0x7FFF;
    if (addr < 0x2000) return ram_[addr & 0xFF];
    if (addr >= 0x4000 && addr < 0x4800) return vram_[addr - 0x4000];
    if (addr >= 0x4800 && addr < 0x6000) return rom_[addr];
    if (addr >= 0x6000) return rom_[addr];
    return 0xFF;
}

void LunarLander::poke(uint16_t addr, uint8_t v) {
    addr &= 0x7FFF;
    if (addr < 0x2000) ram_[addr & 0xFF] = v;
    else if (addr >= 0x4000 && addr < 0x4800) vram_[addr - 0x4000] = v;
}

bool LunarLander::dvg_busy() const { return cycles_ < dvg_done_; }

// IN0, a whole byte: bit 0 the DVG halted, 1 self test (off = 1), 2 tilt
// (active low), 3-5 unused (1), 6 the 3 kHz clock, 7 diagnostic step (1).
uint8_t LunarLander::in0() const {
    uint8_t v = 0xBE;
    if (!dvg_busy()) v |= 0x01;
    if (inputs.tilt) v &= uint8_t(~0x04);
    if (cpu_.cycles & 0x100) v |= 0x40;
    else v &= uint8_t(~0x40);
    return v;
}

// IN1, one bit per address, seen in bit 7.
uint8_t LunarLander::in1_bit(int bit) const {
    bool on = false;
    switch (bit) {
    case 0: on = inputs.start1; break;
    case 1: on = !inputs.coin; break; // active low
    case 2: on = false; break;
    case 3: on = true; break;         // third coin slot, active low
    case 4: on = inputs.start2; break; // select game
    case 5: on = inputs.p1_button3 || inputs.p2_button3; break; // abort
    case 6: on = inputs.p1_right || inputs.p2_right; break;
    case 7: on = inputs.p1_left || inputs.p2_left; break;
    default: break;
    }
    return on ? 0x80 : 0x7F;
}

uint8_t LunarLander::read(uint16_t addr) {
    addr &= 0x7FFF;
    if (addr < 0x2000 || addr >= 0x4000) return peek(addr);
    switch (addr & 0xFC00) {
    case 0x2000: return in0();
    case 0x2400:
        if ((addr & 0x3FF) < 8) return in1_bit(addr & 7);
        break;
    case 0x2800:
        if ((addr & 0x3FF) < 4) {
            const int s = 3 - (addr & 3);
            const uint8_t za = dsw1 >> (2 * s) & 1, zb = dsw1 >> (2 * s + 1) & 1;
            return uint8_t(0xFC | zb << 1 | za);
        }
        break;
    case 0x2C00: return lever_;
    default: break;
    }
    return 0xFF;
}

void LunarLander::write(uint16_t addr, uint8_t v) {
    addr &= 0x7FFF;
    // The program clears its RAM, writes "TIME", "FUEL"... and only then
    // reads the language switches: the first header would stay in English
    // until the view changes. The language is there from the start instead.
    if (addr == kLanguage && !booted_ && v == 0) v = (dsw1 >> 2) & 3;
    if (addr < 0x2000 || (addr >= 0x4000 && addr < 0x4800)) {
        poke(addr, v);
        return;
    }
    switch (addr & 0xFE00) {
    case 0x3000: dvg_go(); break;
    case 0x3200: lamps_ = v; break;
    case 0x3C00: sound_.write(v); break;
    case 0x3E00: sound_.noise_reset(); break;
    default: break; // 0x3400 watchdog
    }
}

namespace {

// A 12-bit DVG coordinate as a signed number (the game draws its terrain
// from places left of the screen, 0xFFA for -6).
int signed12(uint32_t v) {
    v &= 0xFFF;
    return v >= 0x800 ? int(v) - 0x1000 : int(v);
}

} // namespace

void LunarLander::dvg_go() {
    booted_ = true;
    ++dvg_starts_;
    drawing_.clear();
    calls_.clear();
    const int clocks = dvg_.run(
        [](const void* ctx, uint16_t off) {
            const auto* self = static_cast<const LunarLander*>(ctx);
            return self->peek(uint16_t(0x4000 + (off & 0x1FFF)));
        },
        this, drawing_, &calls_);
    // The languages the program lacks (in the others, its table is empty).
    if (text_language_ != GlFr && text_language_ != GlEs && text_language_ != GlDe)
        texts_.translate(drawing_, calls_, llander_phrases(), text_language_, kTextLeft, kTextRight);
    // The application inserts coins for the player: hide the attract mode's
    // "INSERT COINS" and "N FUEL UNITS PER COIN" lines (all four languages).
    if (hide_credit_text && !game_running() && fuel() == 0)
        std::erase_if(drawing_, [](const VectorLine& l) {
            const int ox = signed12(l.origin), oy = signed12(l.origin >> 16);
            return (oy == kInsertCoinsY || oy == kFuelPerCoinY) && ox >= 250 && ox <= 500;
        });
    for (VectorLine& l : drawing_) {
        l.x0 -= float(kLeftX);
        l.x1 -= float(kLeftX);
        l.y0 = float(kTopY) - l.y0;
        l.y1 = float(kTopY) - l.y1;
    }
    shown_.swap(drawing_);
    // drawing_ now holds the picture before, kept for the smooth motion.
    before_.swap(drawing_);
    before_ok_ = go_frame_ != 0 && go_frame_ == frames_; // drawn the frame before
    place_before_ = place_;
    place_ = {uint16_t(peek(kLanderX) | peek(kLanderX + 1) << 8), uint16_t(peek(kLanderY) | peek(kLanderY + 1) << 8)};
    go_frame_before_ = go_frame_;
    go_frame_ = frames_ + 1;
    dvg_done_ = cpu_.cycles + uint64_t(clocks / 8);
}

std::vector<LunarLander::Group> LunarLander::groups_of(const VectorList& lines) {
    std::vector<Group> out;
    for (size_t i = 0; i < lines.size(); ++i) {
        if (out.empty() || lines[i].origin != lines[out.back().begin].origin)
            out.push_back({i, i, signed12(lines[i].origin), signed12(lines[i].origin >> 16)});
        out.back().end = i + 1;
    }
    return out;
}

// The lander's turn, after each frame: a new heading leaves it at the angle it
// was shown at; it then goes to the new one, a step in the four frames the
// game takes for one (faster when it is more than a step behind).
void LunarLander::turn_lander() {
    turn_before_ = turn_;
    const bool here = booted_ && (peek(kPhase) & 0xC0) != 0 && !crash_.on;
    if (!here) {
        heading_ = -1;
        turn_ = turn_before_ = 0.0f;
        return;
    }
    if (go_frame_ == frames_) {
        const int now = peek(kHeading) & 31;
        if (heading_ >= 0 && now != heading_) {
            const int steps = ((now - heading_ + 48) & 31) - 16;
            // Heading up by one: the picture a step counterclockwise.
            const float back = std::abs(steps) <= 2 ? float(steps) * kHeadingStep : 0.0f; // farther: another lander
            turn_ = back != 0.0f ? turn_ + back : 0.0f;
            turn_before_ = turn_;
        }
        heading_ = now;
    }
    const float pace = std::max(kHeadingStep, std::fabs(turn_)) / kHeadingFrames;
    if (std::fabs(turn_) <= pace + 1e-4f) turn_ = 0.0f;
    else turn_ -= turn_ > 0.0f ? pace : -pace;
}

const VectorList* LunarLander::smooth_vectors(float alpha) {
    smooth_ = shown_;
    moved_ = Moved{};
    smoothed_ = true;
    alpha = std::clamp(alpha, 0.0f, 1.0f);
    // The lander, moved (picture units), then turned about its place.
    auto put_lander = [&](const Group& g, float dx, float dy) {
        moved_ = {dx, dy, turn_at(alpha)};
        const float cx = float(g.x - kLeftX), cy = float(kTopY - g.y);
        const float c = std::cos(moved_.turn), s = std::sin(moved_.turn);
        auto put = [&](float& x, float& y) {
            const float px = x - cx, py = y - cy;
            x = cx + dx + px * c - py * s;
            y = cy + dy + px * s + py * c;
        };
        for (size_t j = g.begin; j < g.end; ++j) {
            put(smooth_[j].x0, smooth_[j].y0);
            put(smooth_[j].x1, smooth_[j].y1);
        }
    };
    if (!booted_) return &smooth_;
    if (go_frame_ != frames_) { // nothing new this frame: only the lander turns on
        if (turn_ != 0.0f || turn_before_ != 0.0f)
            for (const Group& g : groups_of(shown_))
                if (g.x == place_.x >> 6 && g.y == place_.y >> 6) put_lander(g, 0.0f, 0.0f);
        return &smooth_;
    }
    constexpr int kMaxStep = 24; // farther in a frame: a jump, not glided
    const std::vector<Group> now = groups_of(shown_);
    const std::vector<Group> then = before_ok_ ? groups_of(before_) : std::vector<Group>{};
    // The lander: drawn from its place in RAM (>> 6), both frames.
    const int lx = place_.x >> 6, ly = place_.y >> 6;
    const int bx = place_before_.x >> 6, by = place_before_.y >> 6;
    bool lander_before = false;
    for (const Group& g : then)
        if (g.x == bx && g.y == by) lander_before = true;
    // Objects of the picture before that are still in place (texts, scores,
    // the lander's place) are not matched to another one.
    std::vector<bool> taken(then.size(), false);
    for (size_t k = 0; k < then.size(); ++k)
        for (const Group& g : now)
            if (g.x == then[k].x && g.y == then[k].y) taken[k] = true;
    for (const Group& g : now) {
        float dx = 0.0f, dy = 0.0f; // DVG units, added to the game's place
        if (g.x == lx && g.y == ly) {
            // The lander at its exact place, between the two frames.
            float ex = float(place_.x) / 64.0f, ey = float(place_.y) / 64.0f;
            const float px = float(place_before_.x) / 64.0f, py = float(place_before_.y) / 64.0f;
            if (lander_before && std::fabs(ex - px) <= kMaxStep && std::fabs(ey - py) <= kMaxStep) {
                ex = px + (ex - px) * alpha;
                ey = py + (ey - py) * alpha;
            }
            dx = ex - float(lx);
            dy = ey - float(ly);
            put_lander(g, dx, -dy);
            continue;
        } else {
            bool same = false;
            int best = -1, best_d = kMaxStep * 2 + 1;
            const int n = int(g.end - g.begin);
            for (size_t k = 0; k < then.size(); ++k) {
                const Group& t = then[k];
                if (t.x == g.x && t.y == g.y) {
                    same = true;
                    break;
                }
                const int m = int(t.end - t.begin);
                const int ddx = std::abs(t.x - g.x), ddy = std::abs(t.y - g.y);
                if (taken[k] || ddx > kMaxStep || ddy > kMaxStep || std::abs(m - n) > std::max(2, n / 4)) continue;
                if (ddx + ddy < best_d) {
                    best_d = ddx + ddy;
                    best = int(k);
                }
            }
            if (!same && best >= 0) {
                dx = float(then[size_t(best)].x - g.x) * (1.0f - alpha);
                dy = float(then[size_t(best)].y - g.y) * (1.0f - alpha);
            }
        }
        if (dx == 0.0f && dy == 0.0f) continue;
        // DVG units (y up) to picture units (y down).
        for (size_t j = g.begin; j < g.end; ++j) {
            smooth_[j].x0 += dx;
            smooth_[j].x1 += dx;
            smooth_[j].y0 -= dy;
            smooth_[j].y1 -= dy;
        }
    }
    return &smooth_;
}

void LunarLander::step_sound(int n) {
    constexpr double kCyclesPerSample = kCpuClockHz / kSoundRate;
    sound_left_ -= n;
    while (sound_left_ <= 0.0) {
        Sample s;
        sound_.step(s.noise, s.tones);
        samples_.push_back(s);
        sound_left_ += kCyclesPerSample;
    }
}

void LunarLander::run_frame() {
    if (samples_.size() >= 2) {
        prev_[0] = samples_[samples_.size() - 2];
        prev_[1] = samples_.back();
        prev_ok_ = true;
    }
    samples_.clear();
    thrust = uint8_t(std::clamp(inputs.pedal >= 0 ? inputs.pedal : (inputs.p1_button2 || inputs.p2_button2) ? 254 : 0, 0, 254));
    const uint64_t end = cycles_ + kCyclesPerFrame;
    while (cycles_ < end) {
        if (cycles_ >= next_nmi_) {
            next_nmi_ += kCyclesPerNmi;
            // The lever's counter follows the lever a step at a time.
            if (lever_ < thrust) lever_ = uint8_t(std::min<int>(thrust, lever_ + kLeverStep));
            else if (lever_ > thrust) lever_ = uint8_t(std::max<int>(thrust, lever_ - kLeverStep));
            cpu_.nmi(); // the self-test switch, which stops it, is off
        }
        const int n = cpu_.step();
        cycles_ += uint64_t(n);
        step_sound(n);
    }
    ++frames_;
    update_bonus();
    turn_lander();
    update_fx();
    smoothed_ = false;
    if (crash_.on) turn_ = turn_before_ = 0.0f; // its pieces fly from where the game has them
}

void LunarLander::update_bonus() {
    const uint8_t phase = booted_ ? peek(kPhase) : 0;
    const int now = score(0);
    if ((bonus_phase_ & 0x40) && (phase & 0x80) && !(sound_.latch() & 0x08)) bonus_wait_ = kBonusWait; // landed
    if ((phase & 0x40) || !(phase & 0x80)) {
        bonus_wait_ = 0; // flying again, or the game over: the score is the base
        bonus_base_ = now;
    } else if (bonus_wait_ > 0) {
        --bonus_wait_;
        if (now > bonus_base_) {
            bonus_wait_ = 0;
            if (fuel_bonus > 0) {
                const int before = fuel();
                const int after = std::min(9999, before + (now - bonus_base_) * fuel_bonus);
                auto to_bcd = [](int v) { return uint8_t((v / 10) << 4 | (v % 10)); };
                poke(kFuel, to_bcd(after % 100));
                poke(kFuel + 1, to_bcd(after / 100));
                last_bonus_ = after - before;
                bonus_frame_ = frames_;
            }
            bonus_base_ = now;
        }
    }
    bonus_phase_ = phase;
}

void LunarLander::render_rgb(uint32_t* out) const {
    std::fill(out, out + size_t(kScreenWidth) * kScreenHeight, 0u);
    for (const VectorLine& l : shown_) {
        const int v = int(255 * std::min(1.0f, l.intensity));
        const uint32_t c = uint32_t(v << 16 | v << 8 | v);
        const int steps = std::max(1, int(std::max(std::fabs(l.x1 - l.x0), std::fabs(l.y1 - l.y0))));
        for (int i = 0; i <= steps; ++i) {
            const float t = float(i) / float(steps);
            const int x = int(l.x0 + (l.x1 - l.x0) * t), y = int(l.y0 + (l.y1 - l.y0) * t);
            if (x >= 0 && x < kScreenWidth && y >= 0 && y < kScreenHeight) {
                uint32_t& p = out[size_t(y) * kScreenWidth + size_t(x)];
                p = std::max(p, c);
            }
        }
    }
}

void LunarLander::mix_sound(float* out, int frames, int rate) {
    if (frames <= 0 || rate <= 0 || samples_.empty()) return;
    const double step = double(samples_.size()) / frames;
    const size_t last = samples_.size() - 1;
    // Out of a game (attract mode), the lander's place means nothing: centre.
    const float target = game_running() ? lander_pan() : 0.0f;
    const float glide = std::min(1.0f, 1.0f / (kPanGlideSeconds * float(rate)));
    for (int j = 0; j < frames; ++j) {
        const double pos = (j + 0.5) * step - 0.5;
        const long i1 = std::clamp(long(std::floor(pos)), -1L, long(last));
        const float f = float(std::clamp(pos - double(i1), 0.0, 1.0));
        auto sample = [&](long k) -> const Sample& {
            if (k < 0) return prev_ok_ ? prev_[size_t(std::max(0L, 2 + k))] : samples_[0];
            return samples_[size_t(std::min(k, long(last)))];
        };
        const Sample& s0 = sample(i1 - 1);
        const Sample& a = sample(i1);
        const Sample& b = sample(i1 + 1);
        const Sample& s3 = sample(i1 + 2);
        auto at = [&](auto field) {
            const float y0 = field(s0), y1 = field(a), y2 = field(b), y3 = field(s3);
            return y1 + 0.5f * f *
                            (y2 - y0 + f * (2.0f * y0 - 5.0f * y1 + 4.0f * y2 - y3 + f * (3.0f * (y1 - y2) + y3 - y0)));
        };
        const float noise = at([](const Sample& x) { return x.noise; }) * kMasterGain;
        const float tones = at([](const Sample& x) { return x.tones; }) * kMasterGain;
        if (stereo_ <= 0.0f) { // as the board
            out[2 * j] += noise + tones;
            out[2 * j + 1] += noise + tones;
            continue;
        }
        // The noise at the lander's place, with constant power; a move glides.
        pan_ += (target - pan_) * glide;
        float g[2];
        pan_gains(pan_ * stereo_, g);
        out[2 * j] += noise * g[0] + tones;
        out[2 * j + 1] += noise * g[1] + tones;
    }
}

float LunarLander::lander_pan() const {
    return std::clamp((float(place_.x >> 6) - 512.0f) / 480.0f, -1.0f, 1.0f);
}

// ---------------------------------------------------------------- RAM facts

namespace {
int bcd(uint8_t v) { return std::min(9, v >> 4) * 10 + std::min(9, v & 0x0F); }
} // namespace

LanderWatcher::Events LanderWatcher::update(const LunarLander& game) {
    Events ev;
    const uint8_t phase = game.booting() ? 0 : game.peek(LunarLander::kPhase);
    if ((phase_ & 0x40) && (phase & 0x80)) {
        if (game.sound().latch() & 0x08) ev.crash = true;
        else ev.landed = true;
    }
    phase_ = phase;
    return ev;
}

bool LunarLander::game_running() const { return booted_ && (peek(kPhase) & 0xC0) != 0; }
int LunarLander::fuel() const { return booted_ ? bcd(peek(kFuel + 1)) * 100 + bcd(peek(kFuel)) : 0; }
// No credits on this cabinet: a coin buys fuel, which waits for the start.
int LunarLander::credits() const { return !game_running() && fuel() > 0 ? 1 : 0; }
int LunarLander::score(int) const { return booted_ ? bcd(peek(kScore + 1)) * 100 + bcd(peek(kScore)) : 0; }
// No ships: the fuel is what is left to play with, shown in hundreds.
int LunarLander::lives() const { return game_running() ? (fuel() + 99) / 100 : 0; }
int LunarLander::high_score() const { return best_; }
void LunarLander::set_high_score(int score) { best_ = score; }

int LunarLander::mission() const {
    switch (lamps_ & 0x0F) {
    case 0x08: return 0; // training
    case 0x04: return 1; // cadet
    case 0x02: return 2; // prime
    case 0x01: return 3; // command
    default: return -1;
    }
}

// MAME's names: lamp0 start / select, lamp1 training ... lamp4 command.
int LunarLander::output(const std::string& name) const {
    if (name.size() != 5 || name.compare(0, 4, "lamp") != 0) return -1;
    const int k = name[4] - '0';
    if (k < 0 || k > 4) return -1;
    return lamps_ >> (4 - k) & 1;
}

// ---------------------------------------------------------------- save states

std::vector<uint8_t> LunarLander::save_state() const {
    std::vector<uint8_t> out;
    auto put64 = [&](uint64_t v) {
        for (int k = 0; k < 8; ++k) out.push_back(uint8_t(v >> (8 * k)));
    };
    put64(kStateMagic);
    cpu_.save(out);
    out.insert(out.end(), ram_.begin(), ram_.end());
    out.insert(out.end(), vram_.begin(), vram_.end());
    out.push_back(lamps_);
    out.push_back(thrust);
    out.push_back(lever_);
    put64(cycles_);
    put64(next_nmi_);
    put64(dvg_done_);
    put64(frames_);
    uint64_t left = 0;
    std::memcpy(&left, &sound_left_, 8);
    put64(left);
    sound_.save(out);
    return out;
}

bool LunarLander::copy_from(const Board& other) {
    const auto* o = dynamic_cast<const LunarLander*>(&other);
    if (o) *this = *o;
    return o != nullptr;
}

bool LunarLander::load_state(const std::vector<uint8_t>& data) {
    const size_t size = 8 + M6502::kStateSize + ram_.size() + vram_.size() + 3 + 5 * 8 + LanderSound::kStateSize;
    if (data.size() != size) return false;
    const uint8_t* p = data.data();
    auto get64 = [&]() {
        uint64_t v = 0;
        for (int k = 0; k < 8; ++k) v |= uint64_t(*p++) << (8 * k);
        return v;
    };
    if (get64() != kStateMagic) return false;
    if (!cpu_.load(p, M6502::kStateSize)) return false;
    p += M6502::kStateSize;
    std::memcpy(ram_.data(), p, ram_.size());
    p += ram_.size();
    std::memcpy(vram_.data(), p, vram_.size());
    p += vram_.size();
    lamps_ = *p++;
    thrust = *p++;
    lever_ = *p++;
    cycles_ = get64();
    next_nmi_ = get64();
    dvg_done_ = get64();
    frames_ = get64();
    const uint64_t left = get64();
    std::memcpy(&sound_left_, &left, 8);
    if (!std::isfinite(sound_left_) || std::fabs(sound_left_) > 1000.0) sound_left_ = 0.0;
    if (!sound_.load(p, LanderSound::kStateSize)) return false;
    samples_.clear();
    prev_ok_ = false;
    // The picture: the display list as the memory holds it.
    const uint64_t done = dvg_done_;
    dvg_go();
    dvg_done_ = done;
    before_ok_ = false; // no picture before: nothing glides
    go_frame_ = 0;
    heading_ = -1;
    turn_ = turn_before_ = 0.0f;
    booted_ = frames_ >= 3;
    bonus_phase_ = booted_ ? peek(kPhase) : 0;
    bonus_base_ = score(0);
    bonus_wait_ = 0;
    clear_fx();
    return true;
}

void LunarLander::set_text_language(int lang) {
    Board::set_text_language(lang);
    const uint8_t v = lang == GlFr ? 0x04 : lang == GlEs ? 0x08 : lang == GlDe ? 0x0C : 0;
    dsw1 = uint8_t((dsw1 & ~0x0C) | v);
}

} // namespace ae
