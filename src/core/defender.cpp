#include "core/defender.h"

#include "core/stereo.h"

#include <algorithm>
#include <cmath>
#include <span>
#include <type_traits>
#include <utility>

namespace ae {

namespace {

// Known dumps, as catalogued by MAME. Checksums only, never contents.
const std::vector<RomSet>& rom_sets() {
    using D = Defender;
    static const std::vector<RomSet> sets = {
        {"defender", // the last version, "red label"
         {
             {"defend.1", D::kProgram + 0x0000, 0x0800, "a57f5278ffe44248fc73f9925d107f4024ad981a"},
             {"defend.4", D::kProgram + 0x0800, 0x0800, "ed6ce796702ff32209ced3cb1ba3837dbafa526f"},
             {"defend.2", D::kProgram + 0x1000, 0x1000, "a9481478da38f99efb67f0ecf82d084e14b93b42"},
             {"defend.3", D::kProgram + 0x2000, 0x1000, "a24cfc55de56a72758c76fe2a55f1ec6c353b16f"},
             {"defend.9", D::kBanks + 0x0000, 0x0800, "67ccc194b1753a18af0c85f5e603355549c4f727"},
             {"defend.12", D::kBanks + 0x0800, 0x0800, "26e48dfeefa0766837b1e762695b9532dbc8bc5e"},
             {"defend.8", D::kBanks + 0x1000, 0x0800, "9d7bc3c89e5a53c575946f06702c722b864b1ff0"},
             {"defend.11", D::kBanks + 0x1800, 0x0800, "59b018ba0f3fe6eadfd387dc180ac281460358bc"},
             {"defend.7", D::kBanks + 0x2000, 0x0800, "2f89951dbe55d80df43df8dcf497171f73e726d3"},
             {"defend.10", D::kBanks + 0x2800, 0x0800, "9292b94b0d74e57e03aada4852ad1997c34122ff"},
             {"defend.6", D::kBank7, 0x0800, "a960fd1559ed74b81deba434391e49fc6ec389ca"},
             {"video_sound_rom_1.ic12", D::kSoundRom, 0x0800, "ceb0d18483f0691978c604db94417e6941ad7ff2"},
         }},
    };
    return sets;
}

constexpr uint32_t kStateMagic = 0x31464544; // "DEF1"
constexpr int kWatchdogFrames = 180;
constexpr uint8_t kAlive = 0x39;

// The end of the tests: the program looks at its battery memory and, if that
// is empty, fills it with the factory settings, then waits for the operator
// in this page of the third bank. It is sent to look again instead, and the
// game comes.
constexpr uint16_t kCheckSettings = 0xF7D5, kAudits = 0xC799;
constexpr uint8_t kAuditsBank = 3;

// The frame starts at the line after the last one shown.
constexpr int kFirstLine = Defender::kTop + Defender::kScreenHeight;
constexpr int line_start(int line) { return ((line - kFirstLine + Defender::kLines) % Defender::kLines) * Defender::kCyclesPerLine; }

// A byte of colour is BBGGGRRR, each bit through its resistor (1200, 560 and
// 330 ohm; 560 and 330 for the blue).
uint32_t colour(uint8_t v) {
    static constexpr std::array<int, 8> kThree = {0, 38, 81, 118, 137, 174, 217, 255};
    static constexpr std::array<int, 4> kTwo = {0, 95, 160, 255};
    return uint32_t(kThree[size_t(v & 7)] << 16 | kThree[size_t(v >> 3 & 7)] << 8 | kTwo[size_t(v >> 6)]);
}

} // namespace

const GameInfo Defender::kInfo = [] {
    GameInfo g{"defender", "Defender", "Williams", 1981, 2, kScreenWidth, kScreenHeight, kRefreshHz, true, 5, 999975};
    g.eight_way = true;
    return g;
}();

Defender::Defender()
    : cpu_(M6809::Bus{
          [this](uint16_t a) { return read(a); },
          [this](uint16_t a, uint8_t v) { write(a, v); },
      }),
      sound_cpu_(M6800::Bus{
          [this](uint16_t a) { return sound_read(a); },
          [this](uint16_t a, uint8_t v) { sound_write(a, v); },
      }),
      picture_(size_t(kScreenWidth) * kScreenHeight, 0) {
    load_image({});
}

RomLoadResult Defender::load_roms(const std::string& path) {
    RomLoadResult r = load_rom_set(path, rom_sets(), kImageSize);
    if (r.ok) load_image(r.program);
    return r;
}

void Defender::load_image(const std::vector<uint8_t>& image) {
    rom_ = image;
    rom_.resize(kImageSize, 0);
    texts_.set_font(std::span(rom_).subspan(kBanks + 0x1000, 0x1000));
    reset();
}

void Defender::reset() {
    ram_.fill(0);
    cmos_.fill(0xF0);
    colours_.fill(0);
    sound_ram_.fill(0);
    for (Pia6821* p : {&buttons_pia_, &board_pia_, &sound_pia_}) *p = {};
    bank_ = 0;
    idle_frames_ = 0;
    watched_ = false;
    t_ = sound_t_ = 0;
    level_ = 0;
    frames_ = 0;
    booted_ = flying_ = false;
    played_.fill(0);
    events_ = {};
    std::fill(picture_.begin(), picture_.end(), 0u);
    levels_.clear();
    noises_.clear();
    tail_.clear();
    last_ = wave_ = bass_ = 0.0;
    drawings_.clear();
    beams_.clear();
    views_.fill(0);
    drawn_object_ = drawn_shell_ = 0;
    bursting_ = lost_ = false;
    place_ = heard_ = 0.0f;
    score_ = 0;
    blasting_ = was_full_ = false; // the next sound begins anew
    cpu_.reset();
    sound_cpu_.reset();
    update_lines();
}

// ---------------------------------------------------------------- memory

uint8_t Defender::peek(uint16_t addr) const {
    if (addr < 0xC000) return ram_[addr];
    if (addr >= 0xD000) return rom_[kProgram + size_t(addr - 0xD000)];
    const size_t at = addr & 0xFFF;
    if (bank_ >= 1 && bank_ <= 3) return rom_[kBanks + size_t(bank_ - 1) * 0x1000 + at];
    if (bank_ == 7 && at < 0x800) return rom_[kBank7 + at];
    if (bank_ == 0 && at >= 0x400 && at < 0x800) return cmos_[at & 0xFF];
    return 0;
}

void Defender::poke(uint16_t addr, uint8_t v) {
    if (addr < 0xC000) ram_[addr] = v;
}

uint8_t Defender::read(uint16_t addr) {
    if (bank_ == 0 && addr >= 0xC800 && addr < 0xD000) return io_read(addr);
    return peek(addr);
}

void Defender::write(uint16_t addr, uint8_t v) {
    if (addr < 0xC000) ram_[addr] = v;
    else if (addr >= 0xD000 && addr < 0xE000) bank_ = v & 0x0F;
    else if (addr < 0xD000 && bank_ == 0) io_write(addr, v);
}

// The cabinet's stick only goes up and down. Pushed to a side, the player's
// presses Reverse when the ship looks the other way, then Thrust.
int Defender::steer() const {
    constexpr int kThrust = 0x02, kReverse = 0x40;
    if (inputs.p1_left == inputs.p1_right || ram_[kStatus]) return 0;
    if (((ram_[kHeading] & 0x80) != 0) == inputs.p1_left) return kThrust;
    // Pressed anew now and then, should the program have missed it.
    return !ram_[kTurning] && frames_ % 8 < 5 ? kReverse : 0;
}

uint8_t Defender::buttons() const {
    const Inputs& in = inputs;
    return uint8_t((in.p1_fire ? 0x01 : 0) | (in.p1_button2 ? 0x02 : 0) | (in.p1_button3 ? 0x04 : 0) | (in.p1_button4 ? 0x08 : 0) |
                   (in.start2 ? 0x10 : 0) | (in.start1 ? 0x20 : 0) | (in.p1_button5 ? 0x40 : 0) | (in.p1_down ? 0x80 : 0) | steer());
}

uint8_t Defender::io_read(uint16_t addr) {
    if (addr < 0xCC00) { // where the beam is; the program reads it with a long instruction
        const int line = int((t_ + 4) / kCyclesPerLine + kFirstLine) % kLines;
        return uint8_t(std::min(line, 0xFF) & 0xFC);
    }
    uint8_t v = 0;
    switch (addr & 7) {
    case 0: v = board_pia_.read_port_a(uint8_t((inputs.coin ? 0x10 : 0) | (inputs.tilt ? 0x40 : 0))); break;
    case 1: return Pia6821::read_control(board_pia_.a);
    case 2: v = board_pia_.read_port_b(0); break;
    case 3: return Pia6821::read_control(board_pia_.b);
    case 4: v = buttons_pia_.read_port_a(buttons()); break;
    case 5: return Pia6821::read_control(buttons_pia_.a);
    case 6: v = buttons_pia_.read_port_b(inputs.p1_up ? 1 : 0); break;
    default: return Pia6821::read_control(buttons_pia_.b);
    }
    update_lines(); // reading a port answers its interrupts
    return v;
}

void Defender::io_write(uint16_t addr, uint8_t v) {
    const uint16_t at = addr & 0xFFF;
    if (at < 0x400) {
        if (at == 0x3FF) {
            if (v == kAlive) {
                idle_frames_ = 0;
                watched_ = true;
            }
        } else if (!(at & 0x10)) {
            colours_[at & 15] = v;
        }
        return; // (the rest turns the picture over, for a table cabinet)
    }
    if (at < 0x800) {
        cmos_[at & 0xFF] = v | 0xF0;
        return;
    }
    if (at < 0xC00) return;
    switch (at & 7) {
    case 0: board_pia_.write_port_a(v); break;
    case 1: Pia6821::write_control(board_pia_.a, v); break;
    case 2:
        run_sound_to(t_);
        board_pia_.write_port_b(v);
        send_command();
        break;
    case 3: Pia6821::write_control(board_pia_.b, v); break;
    case 4: buttons_pia_.write_port_a(v); break;
    case 5: Pia6821::write_control(buttons_pia_.a, v); break;
    case 6: buttons_pia_.write_port_b(v); break;
    default: Pia6821::write_control(buttons_pia_.b, v); break;
    }
    update_lines();
}

void Defender::update_lines() { cpu_.set_irq(Pia6821::irq(board_pia_.a) || Pia6821::irq(board_pia_.b)); }

// ---------------------------------------------------------------- the sound board

// Six wires; any order but "nothing" interrupts it.
void Defender::send_command() {
    const uint8_t order = Pia6821::output(board_pia_.b, 0xFF) | 0xC0;
    Pia6821::set_c1(sound_pia_.b, order != 0xFF);
    if (order != 0xFF) noises_.push_back({float(double(sound_t_) / double(kCyclesPerFrame * kMainUnit)), uint8_t(~order), score_});
    sound_cpu_.set_irq(Pia6821::irq(sound_pia_.a) || Pia6821::irq(sound_pia_.b));
}

uint8_t Defender::sound_read(uint16_t addr) {
    if (addr < 0x80) return sound_ram_[addr];
    if (addr >= 0xF800) return rom_[kSoundRom + (addr & 0x7FF)];
    if ((addr & 0x7FFC) != 0x0400) return 0;
    uint8_t v = 0;
    switch (addr & 3) {
    case 0: v = sound_pia_.read_port_a(0); break;
    case 1: return Pia6821::read_control(sound_pia_.a);
    case 2: v = sound_pia_.read_port_b(Pia6821::output(board_pia_.b, 0xFF) | 0xC0); break;
    default: return Pia6821::read_control(sound_pia_.b);
    }
    sound_cpu_.set_irq(Pia6821::irq(sound_pia_.a) || Pia6821::irq(sound_pia_.b));
    return v;
}

void Defender::sound_write(uint16_t addr, uint8_t v) {
    if (addr < 0x80) {
        sound_ram_[addr] = v;
        return;
    }
    if ((addr & 0x7FFC) != 0x0400) return;
    switch (addr & 3) {
    case 0: sound_pia_.write_port_a(v); break;
    case 1: Pia6821::write_control(sound_pia_.a, v); break;
    case 2: sound_pia_.write_port_b(v); break;
    default: Pia6821::write_control(sound_pia_.b, v); break;
    }
    sound_cpu_.set_irq(Pia6821::irq(sound_pia_.a) || Pia6821::irq(sound_pia_.b));
    const uint8_t level = Pia6821::output(sound_pia_.a, 0);
    if (level == level_) return;
    level_ = level;
    levels_.push_back({float(double(sound_t_) / double(kCyclesPerFrame * kMainUnit)), level});
}

void Defender::run_sound_to(int64_t t) {
    while (sound_t_ < t * kMainUnit) sound_t_ += sound_cpu_.step() * kSoundUnit;
}

namespace {

// The converter's output goes from a level to another at once. Each step is
// put between the samples where it falls, without what the output's rate
// cannot carry: an integrated windowed sine, kTaps samples long.
constexpr int kTaps = 32, kPhases = 64;

const std::vector<float>& steps() {
    static const std::vector<float> table = [] {
        constexpr int kFine = kTaps * kPhases;
        constexpr double kPi = 3.14159265358979, kCut = 0.9; // of the highest frequency there is
        std::vector<double> sum(size_t(kFine + 1), 0.0);
        for (int k = 1; k <= kFine; ++k) {
            const double x = (k - 0.5) / kPhases - kTaps / 2.0, a = kPi * x * kCut;
            const double w = 0.42 + 0.5 * std::cos(2.0 * kPi * x / kTaps) + 0.08 * std::cos(4.0 * kPi * x / kTaps);
            sum[size_t(k)] = sum[size_t(k - 1)] + (a == 0.0 ? 1.0 : std::sin(a) / a) * w;
        }
        // What each sample gains on the one before.
        std::vector<float> t(size_t(kPhases + 1) * kTaps);
        for (int p = 0; p <= kPhases; ++p)
            for (int k = 0; k < kTaps; ++k) {
                const auto at = [&](int n) { return sum[size_t(std::clamp(n * kPhases - p, 0, kFine))] / sum.back(); };
                t[size_t(p * kTaps + k)] = float(at(k + 1) - at(k));
            }
        return t;
    }();
    return table;
}

} // namespace

// What the program plays for something that blows up: the ship, the planet, a
// smart bomb, a human, a pod, a mutant, a baiter, a bomber, a lander, a
// swarmer. The thrust (16), its end (0F) and silence (13) are not in a score.
bool Defender::Noise::blast() const {
    if (number == 0x0F || number == 0x13 || number == 0x16) return false;
    constexpr std::array<uint16_t, 10> kBlasts = {0xD4B5, 0xD4C7, 0xD4D2, 0xD4E4, 0xD4F3, 0xD4F8, 0xD4FD, 0xD502, 0xD507, 0xD516};
    return std::find(kBlasts.begin(), kBlasts.end(), score) != kBlasts.end();
}

void Defender::mix_sound(float* out, int frames, int rate) {
    if (frames <= 0 || rate <= 0) return;
    constexpr double kGain = 0.5 / 255.0;
    const std::vector<float>& step = steps();
    tail_.resize(size_t(frames + kTaps + 1), 0.0);
    double before = last_;
    for (const Level& l : levels_) {
        const double at = std::clamp(double(l.at) * frames, 0.0, double(frames));
        const int n = int(at), phase = int((at - n) * kPhases);
        const double by = l.value - before;
        before = l.value;
        for (int k = 0; k < kTaps; ++k) tail_[size_t(n + k)] += by * step[size_t(phase * kTaps + k)];
    }
    last_ = before;
    const double slow = 1.0 - std::exp(-2.0 * 3.14159265358979 * 10.0 / rate); // what is constant is not heard
    const bool placed = stereo_ > 0.0f;
    const int slide = std::max(1, int(kPanGlideSeconds * float(rate)));
    std::array<float, 2> gains{1.0f, 1.0f};
    if (placed) pan_gains(place_ * stereo_, gains.data());
    if (full_sound && !was_full_) full_.clear();
    was_full_ = full_sound;
    size_t next = 0; // of the orders
    for (int j = 0; j < frames; ++j) {
        for (; next < noises_.size() && noises_[next].at * float(frames) <= float(j); ++next) blasting_ = noises_[next].blast();
        if (placed && place_ != heard_ && j <= slide) pan_gains((heard_ + (place_ - heard_) * float(j) / float(slide)) * stereo_, gains.data());
        wave_ += tail_[size_t(j)];
        bass_ += (wave_ - bass_) * slow;
        const float v = float((wave_ - bass_) * kGain);
        if (full_sound) {
            std::array<float, 2> both{};
            full_.run(v, blasting_, gains.data(), stereo_, both.data(), rate);
            out[2 * j] += both[0];
            out[2 * j + 1] += both[1];
            continue;
        }
        out[2 * j] += v * gains[0];
        out[2 * j + 1] += v * gains[1];
    }
    if (!noises_.empty()) blasting_ = noises_.back().blast();
    heard_ = place_;
    tail_.erase(tail_.begin(), tail_.begin() + frames);
}

// ---------------------------------------------------------------- the picture

// A column of the picture is 256 bytes, each one two pixels side by side.
void Defender::draw_line(int line) {
    uint32_t* out = &picture_[size_t(line - kTop) * kScreenWidth];
    std::array<uint32_t, 16> now;
    for (size_t k = 0; k < now.size(); ++k) now[k] = colour(colours_[k]);
    for (int x = 0; x < kScreenWidth; x += 2) {
        const uint8_t two = ram_[size_t((kLeft + x) / 2) * 256 + size_t(line)];
        out[x] = now[two >> 4];
        out[x + 1] = now[two & 15];
    }
}

void Defender::render_rgb(uint32_t* out) const { std::copy(picture_.begin(), picture_.end(), out); }

// ---------------------------------------------------------------- the frame

// The board's reset line: the battery memory stays.
void Defender::restart() {
    idle_frames_ = 0;
    watched_ = false;
    for (Pia6821* p : {&buttons_pia_, &board_pia_, &sound_pia_}) p->reset();
    bank_ = 0;
    cpu_.reset();
    sound_cpu_.reset();
    update_lines();
}

// Places of the program that say what happens.
void Defender::watch() {
    const uint8_t up = uint8_t(current_player());
    const uint16_t pc = cpu_.pc;
    if (pc < 0xD000) {
        if (bank_ == kAuditsBank && pc == kAudits && !booted_) cpu_.pc = kCheckSettings;
        if (bank_ == 2) note_text(pc);
        else if (bank_ == 7 && pc == 0xC649) {
            bursting_ = true;
            if (std::exchange(lost_, false)) {
                events_.burst = true;
                events_.last_life = last_ship_;
            }
        }
        if (bank_ != 1) return;
        if (pc == 0xC822) booted_ = true; // the title is drawn, the Start buttons work from now on
        // The application asks for the initials: the score is never good
        // enough for the game's own page.
        else if (pc == 0xC03C) cpu_.cc &= uint8_t(~M6809::CF);
        else if (pc == 0xC8F4) { // again and again under the title and the scores
            if (!own_texts_) texts_.start(ram_);
        } else if (pc == 0xC903) { // "CREDITS:": the coins are the application's
            cpu_.pc = 0xC919;
        }
        return;
    }
    if (pc >= 0xD000) note_drawing(pc);
    switch (pc) {
    case 0xD9A8: flying_ = true; break;  // a ship leaves the reserve
    case 0xDAA8: flying_ = false; break; // the last of its sparks are out
    case 0xDB2C: // "GAME OVER"
        flying_ = false;
        for (int p = 0; p < players(); ++p) {
            std::move_backward(played_.begin(), played_.end() - 1, played_.end());
            played_[0] = score(p);
        }
        break;
    default: break;
    }
    if (!game_running()) return;
    switch (pc) {
    case 0xD360: { // points: how many, in D, and for what, by the place that asks
        const uint16_t s = cpu_.s, from = uint16_t(ram_[s] << 8 | ram_[s + 1]);
        if (from != 0xEC11 && from != 0xF429) break;
        ++events_.kills;
        if (cpu_.d() == 0x0210) ++events_.pods; // 1000 points
        break;
    }
    case 0xE597: events_.shot = true; break;
    case 0xE8CB: events_.bomb = true; break;
    case 0xE927: events_.jump = true; break;
    case 0xEDA9: ++events_.rescued; break;
    case 0xDDEC: events_.wave = true; break;
    case 0xD3B0: events_.extra_life = true; break;
    case 0xDA46: // it blows up
        events_.death = true;
        events_.last_life = !ram_[record(up) + kReserve] && (players() < 2 || !ram_[record(1 - up) + kReserve]);
        last_ship_ = events_.last_life;
        lost_ = true;
        break;
    default: break;
    }
}

// A drawing routine's entry or end: what it draws, for the effects.
void Defender::note_drawing(uint16_t pc) {
    const auto cut = [&](Drawing& d) {
        for (int k = 0; k < std::min<int>(d.columns * d.lines, int(d.bytes.size())); ++k)
            if (const uint16_t a = uint16_t(d.at + (k / d.lines) * 256 + k % d.lines); a < 0x9C00) d.bytes[size_t(k)] = ram_[a];
    };
    const auto rub_out = [&](Mark kind, uint16_t owner, bool gone = false) {
        Drawing d;
        d.kind = kind;
        d.rubs_out = true;
        d.gone = gone;
        d.owner = owner;
        d.turn = turn_;
        drawings_.push_back(d);
    };
    switch (pc) {
    case 0xD54D: note_sound(); break;
    case 0xD59A: place_ = std::clamp((float(ram_[0xA0C1]) + 4.0f - 76.0f) / 70.0f, -1.0f, 1.0f); break; // the thrust
    case 0xE07E: // the view has moved
        views_[++turn_ % views_.size()] = word(0xA020);
        break;
    case 0xE3EA: drawn_object_ = cpu_.x; break;
    case 0xE3ED:
        if (!drawn_object_) break;
        [[fallthrough]];
    case 0xE493: {
        const bool shell = pc == 0xE493;
        uint16_t& what = shell ? drawn_shell_ : drawn_object_;
        if (!what) break;
        Drawing d;
        d.kind = shell ? Mark::Shell : Mark::Object;
        d.owner = what;
        d.picture = shell ? word(uint16_t(what + 0x12)) : word(uint16_t(what + 2));
        d.turn = turn_;
        d.across = word(uint16_t(what + 10));
        if (shell) d.across = uint16_t(d.across / 4); // 128 a pixel
        d.down = word(uint16_t(what + 12));
        d.at = word(uint16_t(what + 4));
        d.columns = shell ? 2 : peek(d.picture);
        d.lines = shell ? 3 : peek(uint16_t(d.picture + 1));
        what = 0;
        if (!d.lines || d.columns * d.lines > int(d.bytes.size())) break;
        cut(d);
        drawings_.push_back(d);
        break;
    }
    case 0xE490: drawn_shell_ = cpu_.x; break;
    case 0xE4C6: rub_out(Mark::Shell, cpu_.x, true); break;
    case 0xE3BB: rub_out(Mark::Object, cpu_.x); break;
    case 0xF408: // from anywhere in the program
        rub_out(Mark::Object, cpu_.x, true);
        rub_out(Mark::Shell, cpu_.x, true);
        break;
    case 0xE19A: case 0xE1CC: note_ship(); break;
    case 0xDA46: rub_out(Mark::Ship, kShipOwner, true); break;
    case 0xE5E9: beams_.push_back({cpu_.u, cpu_.x, false}); break;
    case 0xE656: beams_.push_back({cpu_.u, cpu_.x, true}); break;
    default: break;
    }
}

// The ship and, behind it, its flame.
void Defender::note_ship() {
    constexpr int kFlame = kFlameColumns, kShip = 8, kLines_ = 6;
    Drawing d;
    d.kind = Mark::Ship;
    d.owner = kShipOwner;
    d.turn = turn_;
    const bool left = ram_[0xA0BD] & 0x80, burning = ram_[0xA07B] & 2;
    const uint16_t ship = word(0xA0BF);
    d.picture = left ? 0xF9CB : 0xF9C1;
    d.across = uint16_t(word(0xA0C3) / 4);
    d.down = word(0xA0C5);
    d.columns = kShip + kFlame;
    d.lines = kLines_;
    d.at = ship;
    if (!left) d.at = uint16_t(ship - kFlame * 256);
    for (int c = 0; c < d.columns; ++c) {
        const int away = left ? c - kShip + 1 : kFlame - c; // from the ship
        for (int y = 0; y < kLines_; ++y) {
            if (away == 1 && y < 1) continue;
            if ((away == 2 || away == 3) && (!burning || y < 2 || y > 4)) continue;
            if (away == 4 && (!burning || y != 3)) continue;
            const uint16_t a = uint16_t(d.at + c * 256 + y);
            if (a < 0x9C00) d.bytes[size_t(c * kLines_ + y)] = ram_[a];
        }
    }
    drawings_.push_back(d);
}

// A noise is asked for, its score at D: it comes from what asks for it,
// unless a more urgent one is heard.
void Defender::note_sound() {
    if (peek(cpu_.d()) < ram_[0xA0B2]) return;
    score_ = cpu_.d();
    const uint16_t from = word(cpu_.s);
    const auto at = [](int column) { return std::clamp((float(column) + 3.0f - 76.0f) / 70.0f, -1.0f, 1.0f); };
    if (from == 0xE59F || from == 0xDA5F) { // the laser, the ship blown up
        place_ = at(ram_[0xA0C1]);
        return;
    }
    place_ = 0.0f;
    const uint16_t x = cpu_.x;
    if (x < 0xA200 || x >= 0xB200) return;
    const int away = int16_t(uint16_t(word(uint16_t(x + 10)) - word(0xA020))) >> 6;
    bool lives = false;
    uint16_t o = word(kObjects);
    for (int k = 0; o && k < 256 && !lives; ++k, o = word(o)) lives = o == x;
    if (lives || (away >= 0 && away < 0xA0)) place_ = at(away);
}

void Defender::note_text(uint16_t pc) {
    if (pc == 0xCAA7) texts_.begin(cpu_.u, cpu_.x);
    else if (pc == 0xCB09 && !own_texts_) texts_.finish(ram_);
}

void Defender::set_text_language(int lang) {
    if (lang == text_language_) return;
    Board::set_text_language(lang);
    texts_.set(lang, start_key_);
}

void Defender::set_start_key(const std::string& name) {
    if (name.empty() || name == start_key_) return;
    start_key_ = name;
    texts_.set(text_language_, name);
}

bool Defender::scanner_ground(uint16_t view, std::array<std::array<uint8_t, 3>, size_t(kScannerColumns) + 1>& columns) const {
    if (ram_[kStatus] & 2) return false;
    const size_t from = kBanks + 0xD69 + 3 * size_t(uint16_t(view - kScannerView) >> 10); // bank 1
    if (rom_.size() < from + 3 * columns.size()) return false;
    for (size_t c = 0; c < columns.size(); ++c) columns[c] = {rom_[from + 3 * c], rom_[from + 3 * c + 1], rom_[from + 3 * c + 2]};
    return true;
}

bool Defender::ground(std::array<uint8_t, size_t(kGroundColumns)>& lines, uint16_t& view) const {
    if (ram_[kStatus] & 2) return false;
    view = word(0xA015);
    // From the right: a line, then two pixels one above the other.
    uint16_t p = word(view & 0x20 ? 0xA005 : 0xA007);
    if (p < 0xB700 || p > 0xBC60) return false;
    for (int column = kGroundColumns / 2; column > 0; --column, p = uint16_t(p + 3)) {
        const uint8_t y = ram_[p];
        const bool down = ram_[size_t(p + 1)] == 0x70;
        const size_t x = size_t(2 * column);
        if (x < lines.size()) lines[x] = uint8_t(y + !down);
        if (x + 1 < lines.size()) lines[x + 1] = uint8_t(y + down);
    }
    lines[0] = lines[2];
    lines[1] = lines[2];
    return true;
}

// A lander that has just taken a human is given another routine for when it
// is shot, the one that lets the human fall. Its task knows the human, and
// where the list of those alive has it (nothing there: shot on the way).
std::vector<Defender::Abduction> Defender::abductions() const {
    constexpr uint16_t kCarrier = 0xF1E0, kLiving = 0xA11A, kLivingEnd = 0xA15A;
    std::vector<Abduction> all;
    if (!game_running() || ram_[kStatus]) return all;
    for (const uint16_t list : {kObjects, kFarObjects}) {
        uint16_t o = word(list);
        for (int k = 0; o && k < 256; ++k, o = word(o)) {
            if (word(uint16_t(o + 8)) != kCarrier) continue;
            const uint16_t task = word(uint16_t(o + 6)), human = word(uint16_t(task + 9)), at = word(uint16_t(task + 11));
            if (!human || at < kLiving || at >= kLivingEnd || word(at) != human) continue;
            all.push_back({o, human, word(uint16_t(o + 10)), word(uint16_t(o + 12))});
        }
    }
    return all;
}

Defender::Picture Defender::picture(uint16_t description) const {
    const auto byte = [&](uint16_t a) { return a >= 0xC000 && a < 0xD000 ? rom_[kBanks + 0x1000 + size_t(a - 0xC000)] : a >= 0xD000 ? peek(a) : uint8_t(0); };
    Picture p;
    const int columns = byte(description), lines = byte(uint16_t(description + 1));
    if (description < 0xC000 || !columns || !lines || columns > 16 || lines > 32) return p;
    const uint16_t from = uint16_t(byte(uint16_t(description + 2)) << 8 | byte(uint16_t(description + 3)));
    p.w = 2 * columns;
    p.h = lines;
    p.v.resize(size_t(p.w) * size_t(p.h));
    for (int c = 0; c < columns; ++c)
        for (int y = 0; y < lines; ++y) {
            const uint8_t two = byte(uint16_t(from + c * lines + y));
            p.v[size_t(y * p.w + 2 * c)] = two >> 4;
            p.v[size_t(y * p.w + 2 * c + 1)] = two & 15;
        }
    return p;
}

uint32_t Defender::shade(uint8_t c) const { return colour(colours_[c & 15]); }

void Defender::step() {
    watch();
    const int cycles = cpu_.step();
    if (!quick) {
        t_ += cycles;
        return;
    }
    half_ += cycles;
    t_ += half_ / 2;
    half_ %= 2;
}

void Defender::run_frame() {
    levels_.clear();
    noises_.clear();
    events_ = {};
    drawings_.clear();
    beams_.clear();
    bursting_ = false;
    half_ = 0; // so that a saved state has no need of it
    for (int k = 0; k < kLines; ++k) {
        const int line = (kFirstLine + k) % kLines;
        while (t_ < k * kCyclesPerLine) step();
        // The beam interrupts the program every 32 lines, and as it reaches
        // the bottom.
        if (line % 32 == 0 && line != 256) Pia6821::set_c1(board_pia_.b, line & 32);
        if (line == 0 || line == 240) Pia6821::set_c1(board_pia_.a, line == 240);
        update_lines();
        if (line >= kTop && line < kTop + kScreenHeight) draw_line(line);
    }
    while (t_ < kCyclesPerFrame) step();
    run_sound_to(kCyclesPerFrame);
    t_ -= kCyclesPerFrame;
    sound_t_ -= int64_t(kCyclesPerFrame) * kMainUnit;
    ++frames_;
    if (watched_ && ++idle_frames_ > kWatchdogFrames) restart(); // the program is lost
}

// ---------------------------------------------------------------- the game's memory

namespace {
int two_digits(uint8_t v) { return std::min(v >> 4, 9) * 10 + std::min(v & 15, 9); }
} // namespace

bool Defender::game_running() const { return booted_ && !(ram_[kStatus] & 0x80); }
int Defender::credits() const { return booted_ ? two_digits(ram_[kCredits]) : 0; }
int Defender::players() const { return ram_[kPlayers] == 2 ? 2 : 1; }
int Defender::current_player() const { return ram_[kPlayerUp] == 2 ? 1 : 0; }

int Defender::score(int player) const {
    if (!booted_ || player >= players()) return 0;
    const uint16_t at = record(player);
    return (two_digits(ram_[at + 1]) * 100 + two_digits(ram_[at + 2])) * 100 + two_digits(ram_[at + 3]);
}

int Defender::lives() const { return game_running() ? ram_[record(current_player()) + kReserve] + (flying_ ? 1 : 0) : 0; }

int Defender::ranked_score(uint16_t table, int k) const {
    int v = 0;
    for (int d = 0; d < 6; ++d) v = v * 10 + std::min<int>(half_byte(uint16_t(table + k * kEntrySize + d)), 9);
    return v;
}

void Defender::put_entry(uint16_t table, int k, const ScoreEntry& e) {
    constexpr uint8_t kBlank = 0x40;
    const auto put = [&](int at, int v) {
        const uint16_t addr = uint16_t(table + k * kEntrySize + at);
        if (addr < 0xC000) ram_[addr] = uint8_t(v);
        else cmos_[addr & 0xFF] = uint8_t(v | 0xF0);
    };
    int left = std::clamp(e.score, 0, 999999);
    for (int d = 5; d >= 0; --d, left /= 10) put(d, left % 10);
    for (int c = 0; c < 3; ++c) {
        const char letter = size_t(c) < e.initials.size() ? e.initials[size_t(c)] : ' ';
        const uint8_t v = letter >= 'A' && letter <= 'Z' ? uint8_t(letter) : kBlank;
        put(6 + 2 * c, v >> 4);
        put(7 + 2 * c, v & 15);
    }
}

int Defender::high_score() const { return booted_ ? std::max({ranked_score(kAllTime, 0), score(0), score(1)}) : 0; }

void Defender::set_high_score(int score) {
    if (booted_ && score != ranked_score(kAllTime, 0)) put_entry(kAllTime, 0, {"---", score});
}

// The hall of fame is the application's: its best scores of all time, and
// among them those made since the board was switched on.
void Defender::set_score_list(const std::vector<ScoreEntry>& list) {
    if (!booted_) return;
    std::vector<int32_t> left(played_.begin(), played_.end());
    std::vector<ScoreEntry> best, today;
    for (const ScoreEntry& e : list) {
        if (e.score <= 0) continue;
        best.push_back(e);
        const auto at = std::find(left.begin(), left.end(), e.score);
        if (at == left.end()) continue;
        *at = 0;
        today.push_back(e);
    }
    best.resize(size_t(kRanked));
    today.resize(size_t(kRanked));
    for (int k = 0; k < kRanked; ++k) {
        put_entry(kAllTime, k, best[size_t(k)]);
        put_entry(kToday, k, today[size_t(k)]);
    }
}

// ---------------------------------------------------------------- state

namespace {

struct Saver {
    std::vector<uint8_t>& out;
    template <class T> void number(T& v, int bytes) {
        for (int k = 0; k < bytes; ++k) out.push_back(uint8_t(uint64_t(v) >> (8 * k)));
    }
    template <class T> void part(T& v) { v.save(out); }
};

struct Loader { // the size was checked before
    const uint8_t* p;
    bool ok = true;
    template <class T> void number(T& v, int bytes) {
        uint64_t x = 0;
        for (int k = 0; k < bytes; ++k) x |= uint64_t(*p++) << (8 * k);
        v = T(x);
    }
    template <class T> void part(T& v) {
        if constexpr (std::is_same_v<T, Pia6821>) v.load(p);
        else ok = v.load(p, T::kStateSize) && ok;
        p += T::kStateSize;
    }
};

} // namespace

template <class Ar> void Defender::visit(Ar& ar) {
    ar.part(cpu_);
    ar.part(sound_cpu_);
    for (Pia6821* pia : {&buttons_pia_, &board_pia_, &sound_pia_}) ar.part(*pia);
    for (uint8_t& v : ram_) ar.number(v, 1);
    for (uint8_t& v : cmos_) ar.number(v, 1);
    for (uint8_t& v : colours_) ar.number(v, 1);
    for (uint8_t& v : sound_ram_) ar.number(v, 1);
    ar.number(bank_, 1);
    ar.number(idle_frames_, 1);
    ar.number(watched_, 1);
    ar.number(t_, 8);
    ar.number(sound_t_, 8);
    ar.number(level_, 1);
    ar.number(frames_, 8);
    ar.number(booted_, 1);
    ar.number(flying_, 1);
    for (int32_t& v : played_) ar.number(v, 4);
}

bool Defender::possible() const {
    constexpr int64_t kLong = 256; // more than any instruction
    return bank_ < 16 && idle_frames_ <= kWatchdogFrames && t_ >= 0 && t_ <= kLong && sound_t_ >= 0 && sound_t_ <= kLong * kSoundUnit;
}

std::vector<uint8_t> Defender::save_state() const {
    std::vector<uint8_t> out;
    out.reserve(0xC400);
    Saver s{out};
    s.number(kStateMagic, 4);
    const_cast<Defender*>(this)->visit(s); // reads only
    return out;
}

bool Defender::copy_from(const Board& other) {
    const auto* o = dynamic_cast<const Defender*>(&other);
    if (o) *this = *o;
    return o != nullptr;
}

bool Defender::load_state(const std::vector<uint8_t>& data) {
    // The board now is kept, and put back when the state given is damaged.
    const std::vector<uint8_t> before = save_state();
    if (data.size() != before.size()) return false;
    auto take = [&](const std::vector<uint8_t>& from) {
        Loader l{from.data()};
        uint32_t magic = 0;
        l.number(magic, 4);
        if (magic != kStateMagic) return false;
        visit(l);
        return l.ok && possible();
    };
    if (!take(data)) {
        take(before);
        return false;
    }
    levels_.clear();
    noises_.clear();
    events_ = {};
    drawings_.clear();
    beams_.clear();
    score_ = 0;
    blasting_ = was_full_ = false;
    drawn_object_ = drawn_shell_ = 0;
    views_.fill(word(0xA020));
    update_lines();
    sound_cpu_.set_irq(Pia6821::irq(sound_pia_.a) || Pia6821::irq(sound_pia_.b));
    for (int line = kTop; line < kTop + kScreenHeight; ++line) draw_line(line);
    return true;
}

} // namespace ae
