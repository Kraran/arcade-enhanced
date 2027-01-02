#include "core/spiders.h"
#include "core/stereo.h"

#include <algorithm>
#include <bit>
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

constexpr uint32_t kStateMagic = 0x34495053;     // "SPI4"
// "SPI1": the same without the last bytes, about `quick`; "SPI2": without the texts';
// "SPI3": without those of the intro.
constexpr std::array<uint8_t, 3> kMagicStart = {'S', 'P', 'I'};
constexpr size_t kQuickBytes = 7, kIntroBytes = 3;

// When the beam leaves the last visible line, seen by the program through a
// monostable (a 74123 with 22 kohm and 10 nF: 70.4 us) that each visible line
// starts again: longer than a line, it falls once a frame.
constexpr int kDisplayed = 32; // characters of a line
constexpr int kBlankSeen = -Spiders::kCharsPerLine + kDisplayed + 50;
constexpr int kLinesSeen = (Spiders::kLines - Spiders::kVisibleLines) * Spiders::kCharsPerLine + kDisplayed;

// The sound board's processor: 3 MHz crystal, 0.75 MHz. In 14ths of a main
// cycle, one of its own is 14 * 700 / 750 = 13.0667: 196 / 15.
// Where the game keeps what it moves: the main loop's four turns, the ship,
// the spider on its thread, the explosions, the nests and their spiders.
constexpr uint16_t kRound = 0x1CA3, kShipX = 0x1CAD, kWeaver = 0x1E20;
constexpr uint16_t kWeaverBlast = 0x1D0F, kNestBlasts = 0x1D33, kMoversEnd = 0x1DB7, kNests = 0x2000, kNestsEnd = 0x2F30;
constexpr int kNestSize = 0x6C;

// `quick`: frames between two waits, frames a turn may take.
constexpr int kApart = 8, kLongestTurn = 20;

// The intro: the program's wait (X turns) and who asked for it, what is done
// of it in a frame when it is skipped, a player's mark once they have seen it.
constexpr uint16_t kWait = 0xDE2F, kWaitFrom = 0xDE2B, kWaitTurn = 0xFB77, kSeenIntro = 4;
constexpr int kSkipFrames = 24;
constexpr uint16_t kStopped = 0xF508, kWiped = 0xF514, kSceneFrom = 0xF518, kScene = 0x3C00;
constexpr int kShipBlows = kStopped; // after its stop of 42 frames
constexpr int kPagesStart = 0xFB62, kLoopStart = 0xC496; // clears the picture for them; the main loop is back

// The attract mode: the stack starts under 8000; the calls of its demonstration
// come from its loop, that of the giant spider from FB37. The picture of it.
constexpr uint16_t kStackEnd = 0x8000, kDemoFrom = 0xFC1D, kDemoEnd = 0xFC60, kGiantFrom = 0xFB3A, kGiantPicture = 0x3C33;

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
      rom_(kImageSize, 0), picture_(size_t(kScreenWidth) * kScreenHeight, 0) {
    reset();
}

RomLoadResult Spiders::load_roms(const std::string& path) {
    RomLoadResult r = load_rom_set(path, rom_sets(), kImageSize);
    if (r.ok) load_image(r.program);
    return r;
}

void Spiders::load_image(const std::vector<uint8_t>& image) {
    lines_ = {}; // they were in the ROMs before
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
    std::fill(picture_.begin(), picture_.end(), uint8_t(0));
    copies_.clear();
    copy_bytes_.clear();
    ship_at_ = 0;
    effects_ = 0;
    t_ = sound_t_ = 0;
    sampled_ = 0;
    frames_ = 0;
    booted_ = false;
    events_ = {};
    seen_ = {};
    out_ = over_ = false;
    sound_.reset();
    samples_.clear();
    bass_ = {};
    place_ = heard_ = {};
    late_ = 0;
    owed_ = since_held_ = 0;
    fire_held_ = fire_eaten_ = false;
    pages_ = 0;
    stuck_ = kFree;
    held_ = 0;
    place_texts(-1); // the program checks its ROMs first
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
    const bool fire = !fire_eaten_;
    return uint8_t((inputs.coin ? 0x02 : 0) | (fire && inputs.p1_fire ? 0x08 : 0) | (fire && inputs.p2_fire ? 0x10 : 0) |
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
    case 0xC050: case 0xC051: case 0xC052: case 0xC053: {
        run_sound_to(t_);
        if (addr == 0xC050) control_pia_.write_port_a(v);
        else if (addr == 0xC051) Pia6821::write_control(control_pia_.a, v);
        else if (addr == 0xC052) control_pia_.write_port_b(v);
        else Pia6821::write_control(control_pia_.b, v);
        // (Every effect off until the program has set the port up.)
        const uint8_t effects = Pia6821::output(control_pia_.a, 0) & 0x1F;
        place_effects(effects & ~effects_);
        effects_ = effects;
        sound_.set_effects(effects);
        if (addr == 0xC052 && v & 0x80) place_note(v);
        send_command();
        break;
    }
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

// The effects are heard from the thing that makes them.
void Spiders::place_effects(uint8_t fresh) {
    auto from = [&](int voice, int x) { place_[size_t(voice)] = std::clamp((float(x) - kScreenWidth / 2.0f) / (kScreenWidth / 2.0f), -1.0f, 1.0f); };
    if (fresh & 0x10) {
        from(SpidersSound::Shot, ram_[kShipX]);
        if (game_running()) events_.shot = true;
    }
    if (fresh & 0x08) {
        from(SpidersSound::Blast, ram_[kShipX]);
        events_.blown = game_running();
        events_.last_life = events_.blown && !ram_[kPlayer + kReserve] && !ram_[kPlayer + kPlayerSize + kReserve];
    }
    if (fresh & 0x04) from(SpidersSound::WebBlast, ram_[kWeaver + 1]);
}

// The notes: a spider flying or landing, an explosion; the tunes in the middle.
void Spiders::place_note(uint8_t command) {
    const uint16_t u = cpu_.u;
    int x = kScreenWidth / 2;
    if ((command == 0xA0 || command == 0xA8) && u >= kNests && u < kNestsEnd) x = ram_[size_t(u + 1)];
    else if ((command == 0xE0 || command == 0xC0) && u >= kWeaverBlast && u < kMoversEnd) x = (ram_[size_t(u + 1)] << 8 | ram_[size_t(u + 2)]) / 32 + 8;
    place_[SpidersSound::Note] = std::clamp((float(x) - kScreenWidth / 2.0f) / (kScreenWidth / 2.0f), -1.0f, 1.0f);
}

void Spiders::mix_sound(float* out, int frames, int rate) {
    // Those that move while they are heard.
    auto follow = [&](int voice, int x) { place_[size_t(voice)] = std::clamp((float(x) - kScreenWidth / 2.0f) / (kScreenWidth / 2.0f), -1.0f, 1.0f); };
    if (ram_[kWeaver] & 0x80) follow(SpidersSound::Web, ram_[kWeaver + 1]);
    for (const Copy& c : copies_)
        if (c.thing == Thing::Bomb && !c.rubs_out) follow(SpidersSound::Other, across(copy_bytes_[c.first].at));

    const size_t n = samples_.size();
    if (!n || frames <= 0 || rate <= 0) return;
    constexpr float kGain = 0.16f;
    const double step = double(n) / frames;
    const double slow = 1.0 - std::exp(-2.0 * 3.14159265358979 * 10.0 / rate);
    const int slide = std::max(1, frames / 4); // the places move without a click
    std::array<std::array<float, 2>, SpidersSound::kVoices> gains;
    gains.fill({1.0f, 1.0f});
    for (int j = 0; j < frames; ++j) {
        if (stereo_ > 0.0f && j < slide) {
            const float way = float(j + 1) / float(slide);
            for (size_t v = 0; v < gains.size(); ++v) pan_gains((heard_[v] + (place_[v] - heard_[v]) * way) * stereo_, gains[v].data());
        }
        const double at = j * step;
        const size_t k = size_t(at);
        const SpidersSound::Voices &a = samples_[k], &b = samples_[std::min(k + 1, n - 1)];
        const float part = float(at - double(k));
        std::array<double, 2> volts{};
        for (size_t v = 0; v < gains.size(); ++v) {
            const float one = a[v] + (b[v] - a[v]) * part;
            volts[0] += one * gains[v][0];
            volts[1] += one * gains[v][1];
        }
        for (size_t side = 0; side < 2; ++side) {
            bass_[side] += (volts[side] - bass_[side]) * slow;
            out[size_t(2 * j) + side] += std::clamp(float(volts[side] - bass_[side]) * kGain, -1.0f, 1.0f);
        }
    }
    heard_ = place_;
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
        out[k] = shade(picture_[k]);
    }
}

// ---------------------------------------------------------------- the frame

void Spiders::run_frame() {
    samples_.clear();
    events_ = {};
    copies_.clear();
    copy_bytes_.clear();
    sampled_ = 0;
    const bool fire = inputs.p1_fire || inputs.p2_fire;
    if (fire && !fire_held_ && intro()) {
        pages_ |= kSkipping;
        fire_eaten_ = true;
    }
    if (!fire) fire_eaten_ = false;
    fire_held_ = fire;
    Pia6821::set_c1(inputs_pia_.a, inputs.coin);
    update_lines();
    auto run_to = [this](int64_t end) {
        while (t_ < end) step_main();
    };
    run_to(kBlankSeen);
    // A frame the cabinet would have lost: the program goes on waiting.
    if (since_held_ < 255) ++since_held_;
    const bool hold = quick && owed_ && since_held_ >= kApart && went_round_ && stuck_ != kExploding && waiting() && game_running();
    if (hold) {
        --owed_;
        ++held_;
        since_held_ = 0;
    } else {
        Pia6821::set_c1(video_pia_.a, false);
    }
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
    if (pages_ & kSkipping) skip_intro();
    if (quick) catch_up();
    t_ -= kCyclesPerFrame;
    sound_t_ -= int64_t(kCyclesPerFrame) * 14 * kSoundDenominator;
    draw();
    ++frames_;
    watch();
}

bool Spiders::intro() const {
    if (skip_ == Skip::All) return pages_ & kPages;
    return skip_ == Skip::FirstOnly && first_intro();
}

bool Spiders::first_intro() const {
    const auto word = [this](int at) { return uint16_t(peek(uint16_t(cpu_.s + at)) << 8 | peek(uint16_t(cpu_.s + at + 1))); };
    if (ram_[kStep] == 1) return cpu_.pc >= kWait && cpu_.pc < kWait + 4 && word(0) == kWaitFrom && word(2) == kWaitTurn;
    return ram_[kStep] == 2 && !over_ && !ram_[size_t(record(current_player()) + kSeenIntro)];
}

// The program goes on fast, its waits cut short, until the ship may play.
void Spiders::skip_intro() {
    const int64_t at = t_;
    for (int64_t spent = 0; spent < kSkipFrames * int64_t(kCyclesPerFrame);) {
        if (skip_ == Skip::All ? !(pages_ & kPages) : ram_[kStep] < 1 || ram_[kStep] > 2) {
            pages_ &= uint8_t(~kSkipping);
            break;
        }
        if (cpu_.pc == kWait) cpu_.x = 1;
        step_main();
        spent += t_ - at;
        t_ = at;
    }
}

// The program finishes its turn of the main loop, as if in no time.
void Spiders::catch_up() {
    // The ship's explosion, with stops of its own, until the next ship.
    if (events_.blown) stuck_ = kExploding;
    else if (stuck_ == kExploding && ram_[kStep] < 3) stuck_ = kFree;
    if (stuck_ == kExploding) {
        late_ = 0;
        return;
    }
    if (waiting()) {
        stuck_ = kFree;
        return;
    }
    // (No turn in a frame waited for: that tells nothing.)
    if (stuck_ || (!went_round_ && since_held_ != 1) || !game_running() || ram_[kStep] < 3) {
        stuck_ = kStuck;
        late_ = 0;
        return;
    }
    const int64_t at = t_;
    int64_t spent = 0;
    while (!waiting() && !stuck_) {
        // Meant to stop the game: the ship's end, the pauses, a cleared wave's
        // wipe. The longest true turn paints the whole web anew: 15 frames.
        const uint16_t pc = cpu_.pc;
        if (spent > kLongestTurn * int64_t(kCyclesPerFrame) || pc == 0xF4F8 || pc == 0xDE2F || (pc >= 0xF9D0 && pc < 0xF9E6)) stuck_ = kStuck;
        const int64_t before = t_;
        if (!stuck_) step_main();
        spent += t_ - before;
        t_ = at;
    }
    late_ = stuck_ ? 0 : late_ + int32_t(spent);
    for (; late_ >= kCyclesPerFrame; late_ -= kCyclesPerFrame)
        if (owed_ < 255) ++owed_;
}

// ---------------------------------------------------------------- what the program draws

namespace {

// Where its drawing routines have their picture (X), its place (Y), the
// record of the thing (U) and most often the number of rows (B).
// Where it gives the points of a cocoon, of what flies (its flags in A: a
// spider or an egg), and where a white spider, worth the bonus, is shot.
constexpr int kCocoonPoints = 0xDD02, kFlyerPoints = 0xDD20, kWhiteShot = 0xE1B0;
constexpr uint8_t kHatched = 0x40;

const std::array<bool, 0x4000>& watched() {
    static const std::array<bool, 0x4000> table = [] {
        std::array<bool, 0x4000> t{};
        for (int pc : {0xF329, 0xF393, 0xEEE9, 0xE4E3, 0xE4FD, 0xE52B, 0xE555, 0xE585, 0xE5AF, 0xE605, 0xE7DF, 0xE813, 0xE84D, 0xE8A1,
                       0xE8CA, 0xE8EC, 0xE917, 0xF217, 0xF61F, 0xF4CD, 0xF69E, 0xF6C2, int(SpidersTexts::kPrint), int(SpidersTexts::kPrintGauge),
                       int(SpidersTexts::kPrintList), int(SpidersTexts::kPrices), int(SpidersTexts::kLetter), int(SpidersTexts::kLetterGauge),
                       kCocoonPoints, kFlyerPoints, kWhiteShot, kPagesStart, kLoopStart, kShipBlows})
            t[size_t(pc - 0xC000)] = true;
        return t;
    }();
    return table;
}

constexpr uint16_t kShipPicture = 0xCDD7, kShipPlace = 0x1CB0, kShipMoved = 0x1CAC;
constexpr uint16_t kShotPicture = 0xCEDA, kShotStep = 0xCEDE;

} // namespace

void Spiders::step_main() {
    static const std::array<bool, 0x4000>& at = watched();
    // (An interrupt comes first: the routine is still to start.)
    if (cpu_.pc >= 0xC000 && at[size_t(cpu_.pc - 0xC000)] && !cpu_.interrupted()) note();
    const bool idle = quick && late_ > 0 && waiting();
    const int cycles = cpu_.step();
    t_ += cycles;
    if (idle) late_ = std::max(0, late_ - cycles); // the cabinet catches up here
}

void Spiders::set_start_key(const std::string& name) {
    if (!name.empty()) start_key_ = name;
}

void Spiders::place_texts(int8_t lang) {
    if (rom_.size() < 0x4000) return;
    const auto free = rom_.begin() + (SpidersTexts::kFree - 0xC000);
    if (!lines_.empty()) std::fill(free, free + SpidersTexts::kFreeSize, uint8_t(0xFF));
    lines_ = SpidersTexts::make(rom_, lang, start_key_);
    std::copy(lines_.bytes().begin(), lines_.bytes().end(), free);
    texts_ = lang;
    start_in_place_ = start_key_;
}

// The program is about to print: a line of ours (spiders_text.h).
void Spiders::print() {
    using T = SpidersTexts;
    const uint16_t pc = cpu_.pc;
    if (pc == T::kLetter || pc == T::kLetterGauge) {
        cpu_.x = lines_.picture(cpu_.x);
        return;
    }
    // Another language asked for: between two lines of its own.
    const int8_t lang = translated_ ? int8_t(text_language_) : int8_t(-1);
    const bool ours = cpu_.u >= T::kFree;
    if (!ours && pc != T::kPrices && (texts_ != lang || (lang >= 0 && start_in_place_ != start_key_))) place_texts(lang);
    if (lines_.empty()) return;
    if (pc == T::kPrices) {
        cpu_.pc = T::kPricesEnd;
    } else if (pc == T::kPrintList) {
        if (cpu_.u == T::kListAt) cpu_.u = lines_.list();
    } else if (const T::Line* l = lines_.find(cpu_.u, cpu_.y)) {
        cpu_.u = l->text;
        cpu_.b = l->length;
        if (l->place) cpu_.y = l->place;
    }
}

// `rows` lines of the beam, `bytes` wide, the first ones left out; `pairs`: a
// line that starts with two empty bytes is left out whole.
Spiders::Copy* Spiders::copy(Thing thing, uint16_t owner, uint16_t to, uint16_t from, int rows, int bytes, Planes planes, int first, bool pairs) {
    Copy c{thing, owner, false, uint32_t(copy_bytes_.size()), 0};
    const int at[3] = {planes.red, planes.green, planes.blue};
    int lit = 0, there = 0;
    for (int r = 0; r < rows; ++r)
        for (int p = 0; p < 3; ++p) {
            if (at[p] < 0) continue;
            const uint16_t row = uint16_t(from + at[p] + r * bytes);
            if (pairs && !peek(row) && !peek(uint16_t(row + 1))) continue;
            for (int k = first; k < bytes; ++k) {
                const int place = int16_t(to) + r * 32 + k;
                const uint8_t v = peek(uint16_t(row + k));
                if (!v || place < 0 || place >= kScreenWidth * 32) continue;
                lit += std::popcount(v);
                there += std::popcount(uint8_t(v & ram_[size_t(p * 0x4000 + place)]));
                copy_bytes_.push_back({uint16_t(place), uint8_t(1 << p), v});
            }
        }
    c.count = uint32_t(copy_bytes_.size()) - c.first;
    if (!c.count) return nullptr;
    c.rubs_out = there * 10 >= lit * 7;
    copies_.push_back(c);
    return &copies_.back();
}

void Spiders::note() {
    if (cpu_.pc == kLoopStart) {
        pages_ &= uint8_t(~kPages);
        return;
    }
    if (cpu_.pc < 0xDB00) { // its texts: all it draws else comes after
        print();
        return;
    }
    const uint16_t x = cpu_.x, y = cpu_.y, u = cpu_.u;
    const int rows = cpu_.b;
    auto twice = [&](Thing thing, uint16_t from, uint16_t to, uint16_t picture, int lines, Planes planes, uint16_t owner) {
        if (Copy* c = copy(thing, owner, from, picture, lines, 2, planes)) c->rubs_out = true;
        if (Copy* c = copy(thing, owner, to, picture, lines, 2, planes)) c->rubs_out = false;
    };
    // A thing the game knows the place of.
    auto placed = [&](Copy* c) {
        if (!c || u >= 0x3000) return;
        c->x = ram_[size_t(u + 1)];
        c->y = kScreenHeight - 1 - ram_[size_t(u + 2)];
    };
    auto diver = [&](int lines, int bytes, Planes planes, int first = 0) { placed(copy(Thing::Diver, u, y, x, lines, bytes, planes, first)); };
    auto bomb = [&](int bytes, Planes planes) { copy(Thing::Bomb, u, y, x, rows, bytes, planes); };
    constexpr Planes kGreen{-1, 0, -1}, kRed{0, -1, -1}, kCyan{-1, 0, 0}, kWhite{0, 0, 0}, kYellow{0, 0, -1};
    constexpr Planes kShip{-1, 0, 30};
    // At the bottom of the picture, the first columns are left out.
    const int cut = (y & 31) ? 1 : 2;
    switch (cpu_.pc) {
    case 0xF329: // the ship appears
        if (x != kShipPicture) break;
        copy(Thing::Ship, kShipPlace, y, x, 15, 2, kShip);
        ship_at_ = y;
        break;
    case 0xF393: { // it has moved: the game only turns over what changes
        const uint16_t to = uint16_t(ram_[kShipPlace] << 8 | ram_[kShipPlace + 1]);
        if (!ram_[kShipMoved] || !ship_at_ || to == ship_at_) break;
        twice(Thing::Ship, ship_at_, to, kShipPicture, 15, kShip, kShipPlace);
        ship_at_ = to;
        break;
    }
    case 0xEEE9: // one step up: only what changes, here too
        if (x == kShotStep) twice(Thing::Shot, y, uint16_t(y + 1), kShotPicture, 1, kYellow, u);
        else copy(Thing::Shot, u, y, x, 1, 2, kYellow);
        break;
    case 0xE4E3: diver(9, 2, kGreen); break;
    case 0xE4FD: diver(9, 2, kWhite); break;
    case 0xE52B: diver(3, 2, {-1, 0, 6}); break;
    case 0xE555: diver(9, 3, kGreen, cut); break;
    case 0xE585: diver(9, 3, kGreen); break;
    case 0xE5AF: diver(9, 3, kWhite, cut); break;
    case 0xE605: diver(9, 3, kWhite); break;
    case 0xE7DF: bomb(1, kCyan); break;
    case 0xE813: bomb(2, kCyan); break;
    case 0xE84D: bomb(3, kCyan); break;
    case 0xE8A1: bomb(1, kRed); break;
    case 0xE8CA: bomb(2, kRed); break;
    case 0xE8EC: bomb(3, kRed); break;
    case 0xE917: copy(Thing::BombBlast, u, y, x, 13, 2, kYellow); break;
    case 0xF217:
        copy(u == kWeaverBlast ? Thing::WeaverBlast : u < kNestBlasts ? Thing::WebBlast : Thing::DiverBlast, u, y, x, 16, 2, {0, 32, -1});
        break;
    case 0xF61F: copy(Thing::NestBlast, u, y, x, 23, 3, {0, 69, 138}, 0, true); break;
    case 0xF4CD: placed(copy(Thing::Weaver, u, y, x, 5, 2, kRed)); break;
    case 0xF69E: // rubbed out, then drawn farther
    case 0xF6C2:
        copy_bytes_.push_back({y, 1, cpu_.a});
        copies_.push_back({Thing::Hatchling, u, cpu_.pc == 0xF69E, uint32_t(copy_bytes_.size() - 1), 1});
        break;
    case kShipBlows: events_.demo_blown = ram_[kStep] == 0; break; // (told by its sound in a game)
    case kPagesStart:
        if (ram_[kStep]) pages_ |= kPages; // not in the attract mode
        break;
    case kCocoonPoints: events_.cocoons += game_running(); break;
    case kFlyerPoints: events_.spiders += game_running() && (cpu_.a & kHatched); break;
    case kWhiteShot: events_.spiders += game_running(); break;
    default: break;
    }
}

// ---------------------------------------------------------------- the game's memory

namespace {

int from_bcd(uint8_t v) { return (v >> 4) * 10 + (v & 15); }

} // namespace

Spiders::CocoonPlace Spiders::cocoon(int n) const {
    const uint8_t* r = &ram_[size_t(kNests + n * kNestSize)];
    CocoonPlace p;
    p.there = r[0] & 0x80;
    p.x = r[3];
    p.y = kScreenHeight - 1 - r[4];
    for (int k = 0; k < kThreads; ++k) {
        const uint8_t* end = r + 0x0E + 3 * k;
        p.ends[size_t(k)] = p.there && end[0] & 0x80 ? std::pair{int(end[1]), kScreenHeight - 1 - end[2]} : std::pair{-1, -1};
    }
    return p;
}

bool Spiders::game_running() const { return ram_[kStep] >= 2 && !over_; }

// Told by the first calls on the program's stack, at the end of the memory.
bool Spiders::demo() const {
    const int from = peek(kStackEnd - 2) << 8 | peek(kStackEnd - 1);
    if (ram_[kStep] != 0 || cpu_.s > kStackEnd - 2) return false;
    if (from >= kDemoFrom && from < kDemoEnd) return true;
    // Its ship lost: a stop, then the explosion, a program of its own in memory.
    return from == kStopped || from == kWiped || (from == kSceneFrom && (cpu_.s > kStackEnd - 4 || peek(kStackEnd - 4) == kScene >> 8));
}

int Spiders::giant() const {
    const int from = peek(kStackEnd - 4) << 8 | peek(kStackEnd - 3);
    if (ram_[kStep] != 0 || cpu_.s > kStackEnd - 4 || from != kGiantFrom) return -2;
    const int picture = peek(kGiantPicture);
    return picture < kGiantPictures ? picture : -1;
}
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

int Spiders::web_steps_left() const {
    const WebBar b = web_bar();
    if (b.left < 0) return -1;
    // (While the last step is drawn, the web is closing: still 1.)
    return std::max(1, (kScreenWidth - b.left - b.right + b.step - 1) / b.step);
}

Spiders::WebBar Spiders::web_bar() const {
    if (!game_running()) return {};
    const size_t at = record(current_player()) + kCurtains;
    const int left = across(uint16_t(ram_[at + 1] << 8 | ram_[at + 2])), right = across(uint16_t(ram_[at + 3] << 8 | ram_[at + 4]));
    const int step = ram_[kCurtainStep];
    if (step == 0 || left >= kScreenWidth || right >= kScreenWidth) return {};
    return {left, kScreenWidth - 1 - right, step, (ram_[at] & 0x80) != 0};
}

void WebAlarm::update(const Spiders& s) {
    const int left = s.web_steps_left();
    const bool on = left > 0 && left <= kSteps;
    beat_ = false;
    if (!on && level_ <= 0.0f) {
        turn_ = 0.0f;
        return;
    }
    if (on) strength_ = float(kSteps - left) / float(kSteps - 1);
    // Never more than three flashes a second.
    if (on) rate_ = left == 1 ? 2.5f : left == 2 ? 1.7f : 1.0f;
    const float before = turn_;
    turn_ = std::fmod(turn_ + rate_ / float(Spiders::kRefreshHz), 1.0f);
    constexpr float kBright = 0.4f; // just before the brightest: a motor takes a moment to start
    beat_ = on && before < kBright && turn_ >= kBright;
    level_ = std::clamp(level_ + (on ? 0.05f : -0.05f), 0.0f, 1.0f);
}

float WebAlarm::light() const { return level_ * (0.5f - 0.5f * std::cos(turn_ * 6.2831853f)); }

void Spiders::set_high_score(int score) {
    score = std::clamp(score, 0, 999999);
    for (int k = 2; k >= 0; --k, score /= 100) ram_[size_t(kHighScore + k)] = uint8_t((score / 10 % 10) << 4 | score % 10);
}

void Spiders::watch() {
    for (const Copy& c : copies_) events_.hit = events_.hit || (blast(c.thing) && !c.rubs_out && game_running());
    // (Some were told by the program as it ran.)
    // The program clears its memory as it starts, then reads the switches.
    if (!booted_) booted_ = ram_[kPlaysPerCoin] || ram_[kFreePlay];
    const int player = current_player();
    const uint8_t step = ram_[kStep];
    const uint8_t reserve[2] = {ram_[kPlayer + kReserve], ram_[kPlayer + kPlayerSize + kReserve]};
    const Seen now = {step, uint8_t(reserve[0] + reserve[1]), ram_[record(player)], uint8_t(player), ram_[kRound]};
    went_round_ = step < 3 || now.round != seen_.round;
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
    ar.number(late_, 4);
    ar.number(owed_, 1);
    ar.number(since_held_, 1);
    ar.number(stuck_, 1);
    ar.number(texts_, 1);
    ar.number(fire_held_, 1);
    ar.number(pages_, 1);
    ar.number(fire_eaten_, 1);
}

bool Spiders::possible() const {
    constexpr int64_t kLong = 256; // more than any instruction
    return pages_ <= (kSkipping | kPages) && texts_ >= -1 && texts_ < kGameLanguageCount && late_ >= 0 && late_ < kCyclesPerFrame && t_ >= 0 && t_ <= kLong && sound_t_ >= 0 && sound_t_ <= kLong * 14 * kSoundDenominator;
}

std::vector<uint8_t> Spiders::save_state() const {
    std::vector<uint8_t> out;
    out.reserve(0xC200);
    Saver s{out};
    s.number(kStateMagic, 4);
    const_cast<Spiders*>(this)->visit(s); // reads only
    return out;
}

bool Spiders::copy_from(const Board& other) {
    const auto* o = dynamic_cast<const Spiders*>(&other);
    if (o) *this = *o;
    return o != nullptr;
}

bool Spiders::load_state(const std::vector<uint8_t>& given) {
    std::vector<uint8_t> data = given;
    if (data.size() >= 4 && std::equal(kMagicStart.begin(), kMagicStart.end(), data.begin()) && data[3] >= '1' && data[3] <= '3') {
        if (data[3] == '1') data.resize(data.size() + kQuickBytes, 0);
        if (data[3] < '3') data.push_back(0xFF); // the game's own texts
        data.resize(data.size() + kIntroBytes, 0);
        data[3] = '4';
    }
    // The board now is kept, and put back when the state given is damaged.
    const std::vector<uint8_t> before = save_state();
    const int8_t in_place = texts_;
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
    if (texts_ != in_place) place_texts(texts_); // the program may be in the middle of one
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
    copies_.clear();
    copy_bytes_.clear();
    effects_ = Pia6821::output(control_pia_.a, 0) & 0x1F;
    ship_at_ = uint16_t(ram_[kShipPlace] << 8 | ram_[kShipPlace + 1]);
    return true;
}

} // namespace ae
