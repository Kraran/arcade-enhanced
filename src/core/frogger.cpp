#include "core/frogger.h"

#include "core/prom_colour.h"

#include <algorithm>
#include <functional>

namespace ae {

namespace {

// Known dumps, as catalogued by MAME: Konami's, then Sega's. Checksums only, never contents.
const std::vector<RomSet>& rom_sets() {
    using S = Frogger;
    // The sound board and the pictures are the same in all of them.
    const auto set = [](const char* id, std::vector<RomChip> chips, std::array<const char*, 5> names) {
        chips.insert(chips.end(), {
            {names[0], S::kSoundRom + 0x0000, 0x800, "f090afcfacf5f13cdfa0dfda8e3feb868c6ce8bc"},
            {names[1], S::kSoundRom + 0x0800, 0x800, "75582a94b696062cbdb66a4c5cf0bc0bb94f81ee"},
            {names[2], S::kSoundRom + 0x1000, 0x800, "2e1d34ae4da385fd7cac94707d25eeddf4604e1a"},
            {names[3], S::kGfx + 0x0000, 0x800, "78831fd287da18928651a8adb7e578d291493eff"},
            {names[4], S::kGfx + 0x0800, 0x800, "dd768967add61467baa08d5929001f157d6cd911"},
            {"pr-91.6l", S::kColours, 0x20, "66648b2b28d3dcbda5bdb2605d1977428939dd3c"},
        });
        return RomSet{id, std::move(chips)};
    };
    static constexpr std::array<const char*, 5> kSega = {"epr-608.ic32", "epr-609.ic33", "epr-610.ic34", "epr-607.ic101", "epr-606.ic102"};
    static const std::vector<RomSet> sets = {
        set("frogger",
            {
                {"frogger.26", S::kProgram + 0x0000, 0x1000, "e7e021776cad00f095a1ebbef407b7c0a8f5d835"},
                {"frogger.27", S::kProgram + 0x1000, 0x1000, "5e8692f2b0c7f4b3642b3ee6670e1c3b20029cdc"},
                {"frsm3.7", S::kProgram + 0x2000, 0x1000, "5a99060ea2506a3ac7d61ca5876ce5cb3e493565"},
            },
            {"frogger.608", "frogger.609", "frogger.610", "frogger.607", "frogger.606"}),
        set("froggers1",
            {
                {"epr-26.ic5", S::kProgram + 0x0000, 0x1000, "e7e021776cad00f095a1ebbef407b7c0a8f5d835"},
                {"epr-27.ic6", S::kProgram + 0x1000, 0x1000, "5e8692f2b0c7f4b3642b3ee6670e1c3b20029cdc"},
                {"epr-34.ic7", S::kProgram + 0x2000, 0x1000, "24e1bbde44eb5480b7a0570fa0dc1de388cb95ba"},
            },
            kSega),
    };
    return sets;
}

constexpr uint32_t kStateMagic = 0x31475246; // "FRG1"
constexpr int kWatchdogFrames = 8;

// The game's memory.
constexpr uint16_t kHurt = 0x8004;       // the frog dies
constexpr uint16_t kLadyHome = 0x8041, kFlyEaten = 0x805F; // the drawing, and the place, of the "200" shown then
constexpr uint8_t kTwoHundred = 0x19, kInBay = 0x20;
constexpr uint16_t kBays = 0x825C;       // filled, for each player
constexpr uint16_t kTwoPlayers = 0x8370; // how many play
constexpr uint16_t kLevel = 0x83B8;      // for each player
constexpr uint16_t kFrozen = 0x83CD;     // a frog is home: nothing moves for a while
constexpr uint16_t kNextLife = 0x83CE;   // the frog's death has been shown
constexpr uint16_t kLastFrog = 0x83CF;   // none in reserve
constexpr uint16_t kSoundOn = 0x83D9;    // 8 once the program is ready
constexpr uint16_t kCredits = 0x83E1;    // two digits
constexpr uint16_t kReserve = 0x83E5;    // frogs left, for each player, without the one that plays
constexpr uint16_t kBonusGiven = 0x83E7; // for each player
constexpr uint16_t kBoardLaid = 0x83EA;
// Four digits, the last two first, and the zero after them is always there.
constexpr uint16_t kScore2 = 0x83EB, kScore1 = 0x83ED, kHighScore = 0x83EF, kRanking = 0x83F1;
constexpr int kRanked = 5;
constexpr uint16_t kPlayerUp = 0x83FD;   // 1 or 2
constexpr uint16_t kPlaying = 0x83FE;    // 0 attract mode, else how many players are still in

constexpr uint32_t kWater = 0x000047;

// Bits 0 and 1 are crossed on two chips.
uint8_t uncross(uint8_t v) { return uint8_t((v & 0xFC) | (v & 1) << 1 | (v >> 1 & 1)); }
// So are the two halves of what goes to the line counters...
constexpr uint8_t swap_halves(uint8_t v) { return uint8_t(v << 4 | v >> 4); }
// ... and the wires that choose the colours.
constexpr size_t colour_set(uint8_t v) { return size_t((v >> 1 & 3) | (v & 1) << 2); }

} // namespace

const GameInfo Frogger::kInfo = {
    "frogger", "Frogger", "Konami", 1981, 8, kScreenWidth, kScreenHeight, kRefreshHz, true, 0, 99990,
};

Frogger::Frogger()
    : cpu_(Z80::Bus{
          [this](uint16_t a) { return read(a); },
          [this](uint16_t a, uint8_t v) { write(a, v); },
          [](uint16_t) { return uint8_t(0xFF); },
          [](uint16_t, uint8_t) {},
      }),
      picture_(size_t(kBeamWidth) * kBeamHeight, 0) {
    sound_.set_cycle_units(kSoundUnit);
    load_image({});
}

RomLoadResult Frogger::load_roms(const std::string& path) {
    RomLoadResult r = load_rom_set(path, rom_sets(), kImageSize);
    if (r.ok) load_image(r.program);
    return r;
}

void Frogger::load_image(const std::vector<uint8_t>& image) {
    rom_ = image;
    rom_.resize(kImageSize, 0);
    for (uint32_t k = 0; k < 0x800; ++k)
        for (uint32_t chip : {kSoundRom, kGfx + 0x800}) rom_[chip + k] = uncross(rom_[chip + k]);
    sound_.load_rom(&rom_[kSoundRom]);
    // Two bit planes, the high one first. A tile is 8 bytes, a byte a line; a
    // sprite is four of them: left then right, the top before the bottom.
    auto dot = [&](size_t byte, size_t x) {
        const int bit = 7 - int(x);
        return uint8_t((rom_[kGfx + byte] >> bit & 1) << 1 | (rom_[kGfx + 0x800 + byte] >> bit & 1));
    };
    tiles_.resize(256 * 64);
    for (size_t k = 0; k < tiles_.size(); ++k) tiles_[k] = dot(k / 8, k % 8);
    sprites_.resize(64 * 256);
    for (size_t code = 0; code < 64; ++code)
        for (size_t y = 0; y < 16; ++y)
            for (size_t x = 0; x < 16; ++x)
                sprites_[code * 256 + y * 16 + x] = dot(code * 32 + (y / 8) * 16 + (x / 8) * 8 + y % 8, x % 8);
    for (size_t k = 0; k < palette_.size(); ++k) palette_[k] = prom_colour(rom_[kColours + k]);
    reset();
}

void Frogger::reset() {
    cpu_.reset();
    sound_.reset();
    controls_.reset();
    link_.reset();
    ram_.fill(0);
    video_.fill(0);
    obj_.fill(0);
    nmi_on_ = false;
    idle_frames_ = 0;
    cycles_ = 0;
    next_line_ = kFirstLine;
    std::fill(picture_.begin(), picture_.end(), 0u);
    frames_ = 0;
    booted_ = false;
    placing_ = false;
    events_ = {};
    listed_.clear();
}

// ---------------------------------------------------------------- the processor's memory

uint8_t Frogger::peek(uint16_t addr) const {
    if (addr < 0x4000) return rom_[addr];
    if (addr >= 0x8000 && addr < 0x8800) return ram_[addr & 0x7FF];
    if (addr >= 0xA800 && addr < 0xB000) return video_[addr & 0x3FF];
    if (addr >= 0xB000 && addr < 0xB800) return obj_[addr & 0xFF];
    return 0xFF;
}

void Frogger::poke(uint16_t addr, uint8_t v) {
    if (addr >= 0x8000 && addr < 0x8800) ram_[addr & 0x7FF] = v;
    else if (addr >= 0xA800 && addr < 0xB000) video_[addr & 0x3FF] = v;
    else if (addr >= 0xB000 && addr < 0xB800) obj_[addr & 0xFF] = v;
}

uint8_t Frogger::read(uint16_t addr) {
    if (addr >= 0xC000) { // both 8255 can answer at once
        const int reg = addr >> 1 & 3;
        uint8_t v = 0xFF;
        if (addr & 0x1000) v &= link_.read(reg, reg == 2 ? uint8_t(0) : uint8_t(0xFF));
        if (addr & 0x2000) v &= controls_.read(reg, pins(reg));
        return v;
    }
    if ((addr & 0xF800) == 0x8800) idle_frames_ = 0;
    return peek(addr);
}

void Frogger::write(uint16_t addr, uint8_t v) {
    if (addr >= 0xC000) {
        const int reg = addr >> 1 & 3;
        if (addr & 0x1000) {
            sound_.run_to(cycles_ * kMainUnit);
            link_.write(reg, v);
            sound_orders();
        }
        if (addr & 0x2000) controls_.write(reg, v);
        return;
    }
    if (addr >= 0xB800) {
        if ((addr & 0x1C) == 0x08) nmi_on_ = v & 1;
        return; // the coin counters; 0C and 10 turn the picture over for a table
    }
    if (addr >= 0xA800) draw_to(cycles_ / kCyclesPerLine - (kLines - 240)); // the beam has gone this far
    else if (addr >= 0x8000 && addr < 0x8800) watch(addr, v);
    poke(addr, v);
}

void Frogger::sound_orders() {
    sound_.order(link_.a());
    sound_.control(link_.b());
}

// What the players hold, and the operator's switches: 3 frogs, one coin one
// credit, an upright cabinet, where both players have the same controls.
uint8_t Frogger::pins(int port) const {
    const Inputs& in = inputs;
    int held = 0; // 0 on the board
    switch (port) {
    case 0: held = (in.p1_right || in.p2_right ? 0x10 : 0) | (in.p1_left || in.p2_left ? 0x20 : 0) | (in.coin ? 0x80 : 0); break;
    case 1: held = 0x03 | (in.start2 ? 0x40 : 0) | (in.start1 ? 0x80 : 0); break;
    case 2: held = 0x0E | (in.p1_up || in.p2_up ? 0x10 : 0) | (in.p1_down || in.p2_down ? 0x40 : 0); break;
    default: break;
    }
    return uint8_t(~held);
}

// ---------------------------------------------------------------- the picture

// Whether the last column (the bottom of the picture) shows "CREDIT". In a
// game the time left is there.
bool Frogger::credit_row() const {
    constexpr std::array<uint8_t, 6> kWord = {0x13, 0x22, 0x15, 0x14, 0x19, 0x24};
    for (size_t k = 0; k < kWord.size(); ++k)
        if (video_[0x17F - 32 * k] != kWord[k]) return false;
    return true;
}

void Frogger::draw_line(int line) {
    uint32_t* to = &picture_[size_t(line - kFirstLine) * kBeamWidth];
    std::fill(to, to + kRiver, kWater);
    std::fill(to + kRiver, to + kBeamWidth, 0u);
    const size_t columns = hide_credit_text && credit_row() ? 31 : 32;
    for (size_t column = 0; column < columns; ++column) {
        const int y = (line + swap_halves(obj_[column * 2])) & 0xFF;
        const uint8_t* dots = &tiles_[size_t(video_[size_t(y / 8) * 32 + column]) * 64 + size_t(y % 8) * 8];
        const uint32_t* colours = &palette_[colour_set(obj_[column * 2 + 1]) * 4];
        for (size_t x = 0; x < 8; ++x)
            if (dots[x]) to[column * 8 + x] = colours[dots[x]];
    }
    // Sprites, the first on top. The first three show one line lower. The 16
    // first pixels of the line are lost, and they come one pixel later than the tiles.
    for (int k = 7; k >= 0; --k) {
        const uint8_t* s = &obj_[0x40 + size_t(k) * 4];
        const int y = line - uint8_t(240 - (swap_halves(s[0]) - (k < 3 ? 1 : 0)));
        if (y < 0 || y >= 16) continue;
        const int left = uint8_t(s[3] + 1);
        const uint8_t* dots = &sprites_[size_t(s[1] & 0x3F) * 256 + size_t(s[1] & 0x80 ? 15 - y : y) * 16];
        const uint32_t* colours = &palette_[colour_set(s[2]) * 4];
        for (int x = std::max(0, 17 - left); x < 16 && left + x < kBeamWidth; ++x) {
            const uint8_t dot = dots[s[1] & 0x40 ? 15 - x : x];
            if (dot) to[left + x] = colours[dot];
        }
    }
}

void Frogger::draw_to(int line) {
    for (; next_line_ <= std::min(line, kFirstLine + kBeamHeight - 1); ++next_line_) draw_line(next_line_);
}

void Frogger::render_rgb(uint32_t* out) const {
    for (int y = 0; y < kScreenHeight; ++y)
        for (int x = 0; x < kScreenWidth; ++x)
            out[size_t(y) * kScreenWidth + size_t(x)] = picture_[size_t(kBeamHeight - 1 - x) * kBeamWidth + size_t(y)];
}

// ---------------------------------------------------------------- the frame

// It begins as the beam leaves the picture: an interrupt runs the game then.
void Frogger::run_frame() {
    events_ = {};
    placing_ = false;
    sound_.begin_frame();
    if (++idle_frames_ > kWatchdogFrames) { // the program is lost: the board starts it again
        idle_frames_ = 0;
        cpu_.reset();
        controls_.reset();
        link_.reset();
        sound_orders();
        nmi_on_ = false;
    }
    next_line_ = kFirstLine;
    if (nmi_on_) cycles_ += cpu_.nmi();
    while (cycles_ < kCyclesPerFrame) cycles_ += cpu_.step();
    cycles_ -= kCyclesPerFrame;
    draw_to(kLines);
    sound_.end_frame(kFrameUnits);
    ++frames_;
    if (!booted_) booted_ = nmi_on_ && peek(kSoundOn) == 8;
}

// ---------------------------------------------------------------- the game's memory

// "GAME OVER" is there once the last frog's death has been shown. (When only
// the first player is out, the second one still has a frog to put down.)
bool Frogger::last_game_over() const {
    return peek(kPlaying) == 1 && peek(kNextLife) && peek(kLastFrog) && !peek(uint16_t(kReserve + current_player()));
}

bool Frogger::game_running() const { return booted_ && peek(kPlaying) && !last_game_over(); }
int Frogger::credits() const { return booted_ ? (peek(kCredits) >> 4) * 10 + (peek(kCredits) & 15) : 0; }
int Frogger::players() const { return peek(kTwoPlayers) == 2 ? 2 : 1; }
int Frogger::current_player() const { return peek(kPlayerUp) == 2 ? 1 : 0; }

int Frogger::lives() const {
    if (!game_running()) return 0;
    const bool there = peek(kFrozen) || placing_ || (peek(kBoardLaid) && !peek(kNextLife));
    return peek(uint16_t(kReserve + current_player())) + (there ? 1 : 0);
}

int Frogger::score_at(uint16_t addr) const {
    if (!booted_) return 0;
    int v = 0;
    for (uint8_t two : {peek(uint16_t(addr + 1)), peek(addr)}) v = v * 100 + std::min(two >> 4, 9) * 10 + std::min(two & 15, 9);
    return v * 10;
}

int Frogger::score(int player) const { return score_at(player ? kScore2 : kScore1); }
int Frogger::high_score() const { return score_at(kHighScore); }

void Frogger::put_score(uint16_t at, int score) {
    score = std::clamp(score, 0, kInfo.max_score) / 10;
    for (int k = 0; k < 2; ++k, score /= 100) poke(uint16_t(at + k), uint8_t(score / 10 % 10 << 4 | score % 10));
}

// (The program writes it at the top over and over.)
void Frogger::set_high_score(int score) {
    if (booted_ && score != high_score()) put_score(kHighScore, score);
}

// The game's ranking is the application's, and so is its record: the scores
// from the factory make way. It has no names.
void Frogger::set_score_list(const std::vector<ScoreEntry>& list) {
    if (!booted_ || peek(kPlaying)) return;
    std::vector<int> all;
    for (const ScoreEntry& e : list) all.push_back(std::clamp(e.score, 0, kInfo.max_score));
    std::stable_sort(all.begin(), all.end(), std::greater<>());
    all.resize(size_t(kRanked), 0);
    for (int k = 0; k < kRanked; ++k) put_score(uint16_t(kRanking + 2 * k), all[size_t(k)]);
    // Between games the record follows the list, but a score that has just
    // been made stays until the list has it, or not.
    if (all != listed_) {
        listed_ = all;
        set_high_score(all.front());
    }
}

// The program writes a byte of its memory: what it means for the player.
void Frogger::watch(uint16_t addr, uint8_t v) {
    if (addr < kHurt || !game_running()) return;
    const uint8_t was = peek(addr);
    const uint16_t up = uint16_t(current_player());
    if (addr == kHurt) {
        if (!v || was || peek(kFrozen)) return;
        events_.death = true;
        events_.last_life = peek(kPlaying) == 1 && peek(kLastFrog);
    } else if (addr == kLadyHome) {
        if (v == kTwoHundred && was != v) ++events_.ladies;
    } else if (addr == kFlyEaten) {
        if (v == kInBay && was != v) ++events_.flies;
    } else if (addr == kBays + up) {
        if (v == was + 1) ++events_.homes;
    } else if (addr == kLevel + up) {
        if (was && v == uint8_t(was + 1)) events_.level = true; // (0 before the first)
    } else if (addr == kReserve + up) {
        if (v == uint8_t(was - 1)) placing_ = true;
    } else if (addr == kBonusGiven + up) {
        if (v && !was) events_.extra_life = true;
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
        ok = v.load(p, T::kStateSize) && ok;
        p += T::kStateSize;
    }
};

} // namespace

template <class Ar> void Frogger::visit(Ar& ar) {
    ar.part(cpu_);
    sound_.visit(ar);
    controls_.visit(ar);
    link_.visit(ar);
    for (uint8_t& v : ram_) ar.number(v, 1);
    for (uint8_t& v : video_) ar.number(v, 1);
    for (uint8_t& v : obj_) ar.number(v, 1);
    ar.number(nmi_on_, 1);
    ar.number(idle_frames_, 1);
    ar.number(cycles_, 2);
    ar.number(frames_, 8);
    ar.number(booted_, 1);
}

std::vector<uint8_t> Frogger::save_state() const {
    std::vector<uint8_t> out;
    out.reserve(0x1200);
    Saver s{out};
    s.number(kStateMagic, 4);
    const_cast<Frogger*>(this)->visit(s); // reads only
    return out;
}

bool Frogger::load_state(const std::vector<uint8_t>& data) {
    // The board now is kept, and put back when the state given is damaged.
    const std::vector<uint8_t> before = save_state();
    if (data.size() != before.size()) return false;
    auto take = [&](const std::vector<uint8_t>& from) {
        Loader l{from.data()};
        uint32_t magic = 0;
        l.number(magic, 4);
        if (magic != kStateMagic) return false;
        visit(l);
        return l.ok && cycles_ >= 0 && cycles_ < 64 && sound_.possible();
    };
    if (!take(data)) {
        take(before);
        return false;
    }
    events_ = {};
    placing_ = false;
    listed_.clear();
    sound_.loaded();
    next_line_ = kFirstLine;
    draw_to(kLines);
    return true;
}

} // namespace ae
