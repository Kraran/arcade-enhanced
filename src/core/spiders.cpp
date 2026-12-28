#include "core/spiders.h"

#include <algorithm>
#include <cmath>
#include <type_traits>

namespace ae {

namespace {

// Known dumps, as catalogued by MAME. Checksums only, never contents.
const std::vector<RomSet>& rom_sets() {
    static const std::vector<RomSet> sets = {
        {"spiders",
         {
             {"sp-ic74", 0x0000, 0x1000, "ddfe4fb2ccc925df7ae97821f8681b32e47630b4"},
             {"sp-ic73", 0x1000, 0x1000, "ea2b07d19bd50c3b57da8fd8e13b8ab0e8ca3084"},
             {"sp-ic72", 0x2000, 0x1000, "94e9edd52e8bd72bbb5dc91b0aa11955e940799c"},
             {"sp-ic71", 0x3000, 0x1000, "2d02343a78a4a65e5a1798552cd015f16ad5423a"},
             {"sp-ic33", 0x4000, 0x1000, "b551030df417b40f4a8488fc82a8b5809d3d32f6"},
             {"sp-ic25", 0x5000, 0x1000, "beb45e2e6270607c14cdf964c08fe320ce8236a0"},
             {"sp-ic24", 0x6000, 0x1000, "3f524c7dbbfe8aad7860d15c38d2702732895681"},
             {"sp-ic23", 0x7000, 0x1000, "20c5709d9650c426b91aed5318a9ab0a10009f17"},
             {"sp-ic22", 0x8000, 0x1000, "2e57831092730db5fbdb97c2d78d8842868906f4"},
             {"sp-ic21", 0x9000, 0x1000, "c0eac1e332da1eada062059ae742b666051da76c"},
             {"sp-ic20", 0xA000, 0x1000, "37567d19596506385e9dcc7a7c0cf65120189ae0"},
             {"sp-ic3", 0xB000, 0x0800, "23b1f9234e0de678e96d1a6876d8d0a341150385"},
         }},
    };
    return sets;
}

constexpr uint32_t kStateMagic = 0x31495053; // "SPI1"

// When the beam leaves the last visible line, seen by the program through a
// monostable (a 74123 with 22 kohm and 10 nF: 70.4 us) that each visible line
// starts again: longer than a line, it falls once a frame.
constexpr int kDisplayed = 32; // characters of a line
constexpr int kBlankSeen = -Spiders::kCharsPerLine + kDisplayed + 50;
constexpr int kLinesSeen = (Spiders::kLines - Spiders::kVisibleLines) * Spiders::kCharsPerLine + kDisplayed;

// The sound board's processor: 3 MHz crystal, 0.75 MHz. In 14ths of a main
// cycle, one of its own is 14 * 700 / 750 = 13.0667: 196 / 15.
constexpr int64_t kSoundNumerator = 196, kSoundDenominator = 15;

} // namespace

const GameInfo Spiders::kInfo = {
    "spiders", "Spiders", "Sigma", 1981, 12, kScreenWidth, kScreenHeight, kRefreshHz, false, 1, 999990,
};

Spiders::Spiders()
    : cpu_(M6809::Bus{
          [this](uint16_t a) { return read(a); },
          [this](uint16_t a, uint8_t v) { write(a, v); },
      }),
      sound_cpu_(M6800::Bus{
          [this](uint16_t a) { return sound_read(a); },
          [this](uint16_t a, uint8_t v) { sound_write(a, v); },
      }),
      rom_(kImageSize, 0) {
    reset();
}

RomLoadResult Spiders::load_roms(const std::string& path) {
    RomLoadResult r = load_rom_set(path, rom_sets(), kImageSize);
    if (r.ok) load_image(r.program);
    return r;
}

void Spiders::load_image(const std::vector<uint8_t>& image) {
    rom_ = image;
    rom_.resize(kImageSize, 0);
    reset();
}

void Spiders::reset() {
    ram_.fill(0);
    nvram_.fill(0);
    sound_ram_.fill(0);
    for (Pia6821* p : {&inputs_pia_, &video_pia_, &control_pia_, &sound_pia_}) *p = {};
    inputs_pia_.b.c1 = true; // the crosshatch button, released
    crtc_index_ = 0;
    crtc_.fill(0);
    graphics_at_ = 0;
    picture_.fill(0);
    t_ = sound_t_ = 0;
    sampled_ = 0;
    frames_ = 0;
    booted_ = false;
    events_ = {};
    seen_ = {};
    out_ = over_ = false;
    sound_.reset();
    samples_.clear();
    bass_ = 0.0;
    cpu_.reset();
    sound_cpu_.reset();
    update_lines();
}

// ---------------------------------------------------------------- memory

uint8_t Spiders::peek(uint16_t addr) const {
    if (addr < 0xC000) return ram_[addr];
    if (addr >= 0xC100) return rom_[size_t(addr - 0xC000)];
    if (addr >= 0xC020 && addr < 0xC028) return nvram_[size_t(addr - 0xC020)];
    return 0;
}

void Spiders::poke(uint16_t addr, uint8_t v) {
    if (addr < 0xC000) ram_[addr] = v;
}

uint8_t Spiders::buttons() const {
    return uint8_t((inputs.coin ? 0x02 : 0) | (inputs.p1_fire ? 0x08 : 0) | (inputs.p2_fire ? 0x10 : 0) |
                   (inputs.start1 ? 0x20 : 0) | (inputs.start2 ? 0x40 : 0));
}

uint8_t Spiders::stick() const {
    return uint8_t((inputs.p2_right ? 0x01 : 0) | (inputs.p2_left ? 0x02 : 0) | (inputs.p1_left ? 0x04 : 0) |
                   (inputs.p1_right ? 0x08 : 0));
}

uint8_t Spiders::read(uint16_t addr) {
    if (addr < 0xC000 || addr >= 0xC100) return peek(addr);
    uint8_t v = 0;
    switch (addr) {
    case 0xC044: v = inputs_pia_.read_port_a(buttons()); break;
    case 0xC045: v = Pia6821::read_control(inputs_pia_.a); break;
    case 0xC046: v = inputs_pia_.read_port_b(stick()); break;
    case 0xC047: v = Pia6821::read_control(inputs_pia_.b); break;
    // This one has its two address lines the other way round.
    case 0xC048: {
        // The graphics: port B gives an address, four bits at a time, each one
        // taken by a read here; or lets the bytes be read one after the other.
        uint8_t data = 0;
        if (video_pia_.data_selected(video_pia_.a)) {
            const uint8_t order = Pia6821::output(video_pia_.b, 0);
            if (order & 0x80) {
                data = graphics_at_ < kGraphicsSize ? rom_[kGraphics + graphics_at_] : uint8_t(0);
                ++graphics_at_;
            } else {
                const int shift = (order >> 4 & 3) * 4;
                graphics_at_ = uint16_t((graphics_at_ & ~(0x0F << shift)) | (~order & 0x0F) << shift);
            }
        }
        v = video_pia_.read_port_a(data);
        break;
    }
    case 0xC049: v = video_pia_.read_port_b(0); break;
    case 0xC04A: v = Pia6821::read_control(video_pia_.a); break;
    case 0xC04B: v = Pia6821::read_control(video_pia_.b); break;
    case 0xC050: v = control_pia_.read_port_a(0xFF); break;
    case 0xC051: v = Pia6821::read_control(control_pia_.a); break;
    case 0xC052: v = control_pia_.read_port_b(0); break;
    case 0xC053: v = Pia6821::read_control(control_pia_.b); break;
    case 0xC060: return dips[0];
    case 0xC080: return dips[1];
    case 0xC0A0: return dips[2];
    default: return peek(addr);
    }
    update_lines(); // reading a port answers its interrupts
    return v;
}

void Spiders::write(uint16_t addr, uint8_t v) {
    if (addr < 0xC000) {
        ram_[addr] = v;
        return;
    }
    switch (addr) {
    case 0xC000: crtc_index_ = v & 0x1F; return;
    case 0xC001:
        if (crtc_index_ < crtc_.size()) crtc_[crtc_index_] = v;
        return;
    case 0xC044: inputs_pia_.write_port_a(v); break;
    case 0xC045: Pia6821::write_control(inputs_pia_.a, v); break;
    case 0xC046: inputs_pia_.write_port_b(v); break;
    case 0xC047: Pia6821::write_control(inputs_pia_.b, v); break;
    case 0xC048: video_pia_.write_port_a(v); break;
    case 0xC049: video_pia_.write_port_b(v); break;
    case 0xC04A: Pia6821::write_control(video_pia_.a, v); break;
    case 0xC04B: Pia6821::write_control(video_pia_.b, v); break;
    case 0xC050: case 0xC051: case 0xC052: case 0xC053:
        run_sound_to(t_);
        if (addr == 0xC050) control_pia_.write_port_a(v);
        else if (addr == 0xC051) Pia6821::write_control(control_pia_.a, v);
        else if (addr == 0xC052) control_pia_.write_port_b(v);
        else Pia6821::write_control(control_pia_.b, v);
        // (Every effect off until the program has set the port up.)
        sound_.set_effects(Pia6821::output(control_pia_.a, 0));
        send_command();
        break;
    default:
        if (addr >= 0xC020 && addr < 0xC028) nvram_[size_t(addr - 0xC020)] = v;
        return;
    }
    update_lines();
}

void Spiders::update_lines() {
    cpu_.set_irq(Pia6821::irq(inputs_pia_.a) || Pia6821::irq(inputs_pia_.b) || Pia6821::irq(video_pia_.b) ||
                 Pia6821::irq(control_pia_.a) || Pia6821::irq(control_pia_.b));
    cpu_.set_firq(Pia6821::irq(video_pia_.a));
}

// ---------------------------------------------------------------- the sound board

void Spiders::send_command() {
    Pia6821::set_c1(sound_pia_.a, Pia6821::output(control_pia_.b, 0) & 0x80);
    sound_cpu_.set_irq(Pia6821::irq(sound_pia_.a));
}

uint8_t Spiders::sound_read(uint16_t addr) {
    if (addr < 0x80) return sound_ram_[addr];
    if (addr >= 0xF800) return rom_[kSoundRom + (addr & 0x7FF)];
    uint8_t v = 0;
    switch (addr) {
    case 0x80: v = sound_pia_.read_port_a(Pia6821::output(control_pia_.b, 0) & 0xF8); break;
    case 0x81: return Pia6821::read_control(sound_pia_.a);
    case 0x82: v = sound_pia_.read_port_b(0); break;
    case 0x83: return Pia6821::read_control(sound_pia_.b);
    default: return 0;
    }
    sound_cpu_.set_irq(Pia6821::irq(sound_pia_.a));
    return v;
}

void Spiders::sound_write(uint16_t addr, uint8_t v) {
    if (addr < 0x80) {
        sound_ram_[addr] = v;
        return;
    }
    switch (addr) {
    case 0x80: sound_pia_.write_port_a(v); break;
    case 0x81: Pia6821::write_control(sound_pia_.a, v); break;
    case 0x82: sound_pia_.write_port_b(v); break;
    case 0x83: Pia6821::write_control(sound_pia_.b, v); break;
    default: return;
    }
    sound_.set_tone(Pia6821::output(sound_pia_.a, 0));
    if (sound_pia_.b.ddr) sound_.set_note(Pia6821::output(sound_pia_.b, 0));
    sound_cpu_.set_irq(Pia6821::irq(sound_pia_.a));
}

// The sound board and its circuits, up to a time of the frame.
void Spiders::run_sound_to(int64_t t) {
    while (sound_t_ < t * 14 * kSoundDenominator) {
        sound_t_ += sound_cpu_.step() * kSoundNumerator;
        const int64_t due = std::min<int64_t>(sound_t_ / (14 * kSoundDenominator * kCyclesPerSample), kSamplesPerFrame);
        for (; sampled_ < due; ++sampled_) samples_.push_back(sound_.sample());
    }
}

void Spiders::mix_sound(float* out, int frames, int rate) {
    const size_t n = samples_.size();
    if (!n || frames <= 0 || rate <= 0) return;
    constexpr float kGain = 0.16f;
    const double step = double(n) / frames;
    const double slow = 1.0 - std::exp(-2.0 * 3.14159265358979 * 10.0 / rate);
    auto volts = [&](size_t k) {
        double v = 0.0;
        for (float part : samples_[std::min(k, n - 1)]) v += part;
        return v;
    };
    for (int j = 0; j < frames; ++j) {
        const double at = j * step;
        const size_t k = size_t(at);
        const double v = volts(k) + (volts(k + 1) - volts(k)) * (at - double(k));
        bass_ += (v - bass_) * slow;
        const float s = std::clamp(float(v - bass_) * kGain, -1.0f, 1.0f);
        out[2 * j] += s;
        out[2 * j + 1] += s;
    }
}

// ---------------------------------------------------------------- the picture

void Spiders::draw() {
    // Turned a quarter to the right or, for the second player of a table
    // cabinet, upside down.
    const bool turned = video_pia_.b.c2_out;
    int start = (crtc_[12] << 8 | crtc_[13]) & 0x3FFF;
    for (int y = 0; y < kVisibleLines; ++y) {
        const int row = start + (y >> 3) * kDisplayed;
        for (int c = 0; c < kDisplayed; ++c) {
            const int ma = row + c;
            int at = (ma << 3 & 0x3F00) | (y & 7) << 5 | (ma & 0x1F);
            if (turned) at ^= 0x3FFF;
            const uint8_t p0 = ram_[size_t(at)], p1 = ram_[size_t(0x4000 | at)], p2 = ram_[size_t(0x8000 | at)];
            for (int i = 0; i < 8; ++i) {
                const int bit = turned ? 7 - i : i;
                const int x = c * 8 + i;
                picture_[size_t((kScreenHeight - 1 - x) * kScreenWidth + y)] =
                    uint8_t((p2 >> bit & 1) << 2 | (p1 >> bit & 1) << 1 | (p0 >> bit & 1));
            }
        }
    }
}

void Spiders::render_rgb(uint32_t* out) const {
    for (size_t k = 0; k < picture_.size(); ++k) {
        const uint8_t c = picture_[k];
        out[k] = (c & 1 ? 0xFF0000u : 0) | (c & 2 ? 0x00FF00u : 0) | (c & 4 ? 0x0000FFu : 0);
    }
}

// ---------------------------------------------------------------- the frame

void Spiders::run_frame() {
    samples_.clear();
    sampled_ = 0;
    Pia6821::set_c1(inputs_pia_.a, inputs.coin);
    update_lines();
    auto run_to = [this](int64_t end) {
        while (t_ < end) t_ += cpu_.step();
    };
    run_to(kBlankSeen);
    Pia6821::set_c1(video_pia_.a, false);
    update_lines();
    run_to(kLinesSeen);
    Pia6821::set_c1(video_pia_.a, true);
    update_lines();
    run_to(kCyclesPerFrame);
    run_sound_to(kCyclesPerFrame);
    while (sampled_ < kSamplesPerFrame) {
        samples_.push_back(sound_.sample());
        ++sampled_;
    }
    t_ -= kCyclesPerFrame;
    sound_t_ -= int64_t(kCyclesPerFrame) * 14 * kSoundDenominator;
    draw();
    ++frames_;
    watch();
}

// ---------------------------------------------------------------- the game's memory

namespace {

int from_bcd(uint8_t v) { return (v >> 4) * 10 + (v & 15); }

} // namespace

bool Spiders::game_running() const { return ram_[kStep] >= 2 && !over_; }
int Spiders::credits() const { return from_bcd(ram_[kCredits]); }
int Spiders::players() const { return ram_[kTwoPlayers] ? 2 : 1; }
int Spiders::current_player() const { return ram_[kPlayerUp] ? 1 : 0; }

int Spiders::score(int player) const {
    const size_t at = record(player) + kScore;
    return from_bcd(ram_[at]) * 10000 + from_bcd(ram_[at + 1]) * 100 + from_bcd(ram_[at + 2]);
}

int Spiders::lives() const {
    if (!game_running()) return 0;
    return ram_[size_t(record(current_player()) + kReserve)] + (out_ ? 1 : 0);
}

int Spiders::high_score() const {
    return from_bcd(ram_[kHighScore]) * 10000 + from_bcd(ram_[kHighScore + 1]) * 100 + from_bcd(ram_[kHighScore + 2]);
}

void Spiders::set_high_score(int score) {
    score = std::clamp(score, 0, 999999);
    for (int k = 2; k >= 0; --k, score /= 100) ram_[size_t(kHighScore + k)] = uint8_t((score / 10 % 10) << 4 | score % 10);
}

void Spiders::watch() {
    events_ = {};
    // The program clears its memory as it starts, then reads the switches.
    if (!booted_) booted_ = ram_[kPlaysPerCoin] || ram_[kFreePlay];
    const int player = current_player();
    const uint8_t step = ram_[kStep];
    const uint8_t reserve[2] = {ram_[kPlayer + kReserve], ram_[kPlayer + kPlayerSize + kReserve]};
    const Seen now = {step, uint8_t(reserve[0] + reserve[1]), ram_[record(player)], ram_[kKilled], uint8_t(player)};
    if (step < 2) {
        over_ = out_ = false;
    } else if (step == 2) {
        if (seen_.step > 2) {
            events_.death = !over_;
            out_ = false;
        } else if (seen_.step < 2 || now.reserves < seen_.reserves) {
            out_ = true; // the next ship
        } else if (!out_ && now.reserves == 0) {
            over_ = true; // a frame after the last ship, still lost in a game
        }
    } else {
        out_ = true;
        if (seen_.step > 2 && now.player == seen_.player) {
            events_.extra_life = now.reserves > seen_.reserves;
            events_.wave = now.wave != seen_.wave;
            if (now.killed > seen_.killed) events_.spiders = now.killed - seen_.killed;
        }
    }
    seen_ = now;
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
        else if constexpr (std::is_same_v<T, SpidersSound>) ok = v.load(p) && ok;
        else ok = v.load(p, T::kStateSize) && ok;
        p += T::kStateSize;
    }
};

} // namespace

template <class Ar> void Spiders::visit(Ar& ar) {
    ar.part(cpu_);
    ar.part(sound_cpu_);
    for (Pia6821* pia : {&inputs_pia_, &video_pia_, &control_pia_, &sound_pia_}) ar.part(*pia);
    ar.part(sound_);
    for (uint8_t& v : ram_) ar.number(v, 1);
    for (uint8_t& v : nvram_) ar.number(v, 1);
    for (uint8_t& v : sound_ram_) ar.number(v, 1);
    ar.number(crtc_index_, 1);
    for (uint8_t& v : crtc_) ar.number(v, 1);
    ar.number(graphics_at_, 2);
    ar.number(t_, 8);
    ar.number(sound_t_, 8);
    ar.number(frames_, 8);
    ar.number(booted_, 1);
    ar.number(out_, 1);
    ar.number(over_, 1);
}

bool Spiders::possible() const {
    constexpr int64_t kLong = 256; // more than any instruction
    return t_ >= 0 && t_ <= kLong && sound_t_ >= 0 && sound_t_ <= kLong * 14 * kSoundDenominator;
}

std::vector<uint8_t> Spiders::save_state() const {
    std::vector<uint8_t> out;
    out.reserve(0xC200);
    Saver s{out};
    s.number(kStateMagic, 4);
    const_cast<Spiders*>(this)->visit(s); // reads only
    return out;
}

bool Spiders::load_state(const std::vector<uint8_t>& data) {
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
    samples_.clear();
    draw();
    // What was there before is not news.
    seen_.step = 0;
    const bool out = out_, over = over_, booted = booted_;
    watch();
    out_ = out;
    over_ = over;
    booted_ = booted;
    events_ = {};
    return true;
}

} // namespace ae
