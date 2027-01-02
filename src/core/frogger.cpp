#include "core/frogger.h"

#include "core/gorf_text.h"
#include "core/konami_letters.h"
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
constexpr uint8_t kInBay = 0x20;
constexpr uint16_t kFilled = 0x825C;      // filled, for each player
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

// What the sound board plays (its memory, 4040 + 2 x voice).
constexpr uint16_t kPlays = 0x40;
constexpr uint8_t kDrownSound = 0x02, kCrushSound = 0x03, kHopSound = 0x04, kTimeSound = 0x05, kStartsSound = 0x06, kFrogSound = 0x07, kFlySound = 0x18;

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
    append_konami_letters(tiles_, 3);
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
    stale_rows_ = ~0u;
    places_ = places_before_ = {};
    heard_ = {};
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
    else if (addr >= 0xA800 && addr < 0xB000) {
        video_[addr & 0x3FF] = v;
        stale_rows_ |= 1u << (addr & 31);
    }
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

// What the rows written since the last time show.
void Frogger::show_texts() {
    for (int row = 0; stale_rows_; ++row, stale_rows_ >>= 1) {
        if (!(stale_rows_ & 1)) continue;
        FroggerTexts::Row tiles;
        for (int c = 0; c < FroggerTexts::kColumns; ++c) tiles[size_t(c)] = video_[size_t(31 - c) * 32 + size_t(row)];
        if (!own_texts_) {
            const int rank = FroggerTexts::ranked(row, tiles);
            FroggerTexts::translate(row, tiles, text_language_, start_text_);
            if (rank >= 0) FroggerTexts::add_initials(tiles, names_[size_t(rank)]);
        }
        for (int c = 0; c < FroggerTexts::kColumns; ++c) shown_[size_t(31 - c) * 32 + size_t(row)] = tiles[size_t(c)];
    }
}

// The picture follows at once, even in a paused game.
void Frogger::texts_changed() {
    ++texts_version_;
    stale_rows_ = ~0u;
    next_line_ = kFirstLine;
    draw_to(kLines);
}

void Frogger::set_text_language(int lang) {
    if (lang == text_language_) return;
    Board::set_text_language(lang);
    start_text_ = start_key_.empty() ? std::u32string() : GorfTexts::start_text(lang, start_key_);
    texts_changed();
}

void Frogger::set_own_texts(bool own) {
    if (own == own_texts_) return;
    own_texts_ = own;
    texts_changed();
}

void Frogger::set_start_key(const std::string& name) {
    if (name.empty() || name == start_key_) return;
    start_key_ = name;
    start_text_ = GorfTexts::start_text(text_language_, start_key_);
    texts_changed();
}

void Frogger::draw_line(int line) {
    if (stale_rows_) show_texts();
    uint32_t* to = &picture_[size_t(line - kFirstLine) * kBeamWidth];
    std::fill(to, to + kRiver, kWater);
    std::fill(to + kRiver, to + kBeamWidth, 0u);
    const size_t columns = size_t(rows_shown());
    for (size_t column = 0; column < columns; ++column) {
        const int y = (line + swap_halves(obj_[column * 2])) & 0xFF;
        const uint8_t* dots = &tiles_[size_t(shown_[size_t(y / 8) * 32 + column]) * 64 + size_t(y % 8) * 8];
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
    place_sounds();
    ++frames_;
    if (!booted_ && nmi_on_ && peek(kSoundOn) == 8) {
        booted_ = true;
        put_score(kScore1, 0); // from the factory: nobody has played yet
    }
}

// ---------------------------------------------------------------- for the effects

Frogger::Sprite Frogger::sprite(int k) const {
    const uint8_t* s = &obj_[0x40 + size_t(k) * 4];
    const int top = uint8_t(240 - (swap_halves(s[0]) - (k < 3 ? 1 : 0))); // its first line
    Sprite p;
    p.x = 224 - top;
    p.y = uint8_t(s[3] + 1);
    p.code = s[1] & 0x3F;
    p.flips = uint8_t((s[1] & 0x80 ? 1 : 0) | (s[1] & 0x40 ? 2 : 0));
    p.colour = uint8_t(colour_set(s[2]));
    p.shown = p.x > -kSpriteSize && p.x < kScreenWidth && p.y > kSpritesTop - kSpriteSize;
    return p;
}

uint8_t Frogger::sprite_dot(const Sprite& s, int x, int y) const {
    const int line = s.flips & 1 ? x : 15 - x, along = s.flips & 2 ? 15 - y : y;
    return sprites_[size_t(s.code) * 256 + size_t(line) * 16 + size_t(along)];
}

int Frogger::row_shift(int row) const { return swap_halves(obj_[size_t(row) * 2]); }
uint8_t Frogger::row_colour(int row) const { return uint8_t(colour_set(obj_[size_t(row) * 2 + 1])); }

// ---------------------------------------------------------------- the sounds' places

// Each voice says what it plays: the frog's own sounds come from where it is,
// the fly's from its bay, and the three voices of the tunes from the left,
// the right and the middle.
void Frogger::place_sounds() {
    places_before_ = places_;
    const Sprite frog = sprite(kFrogSlot);
    if (frog.shown && (is_frog(frog.code) || is_drowning(frog.code) || is_crushed(frog.code))) frog_x_ = float(frog.x) + kSpriteSize / 2.0f;
    if (events_.homes) fly_x_ = bay_x(events_.bay);
    constexpr std::array<float, 3> kTunes = {-0.5f, 0.5f, 0.0f};
    const auto at = [](float x) { return std::clamp(2.0f * x / float(kScreenWidth) - 1.0f, -1.0f, 1.0f); };
    for (size_t v = 0; v < heard_.size(); ++v) {
        const uint8_t plays = sound_.peek(uint16_t(kPlays + 2 * v));
        float place = kTunes[v];
        switch (plays) {
        case 0x00: heard_[v] = 0; continue; // silent: it stays there
        case kDrownSound: case kCrushSound: case kHopSound: place = at(frog_x_); break;
        case kFlySound: place = at(fly_x_); break;
        case kTimeSound: case kStartsSound: case kFrogSound: place = 0.0f; break;
        default: break;
        }
        if (heard_[v] != plays) places_before_[v] = places_[v] = place; // it begins
        else places_[v] += (place - places_[v]) * 0.25f;
        heard_[v] = plays;
    }
}

// ---------------------------------------------------------------- the game's memory

// "GAME OVER" is there once the last frog's death has been shown. (When only
// the first player is out, the second one still has a frog to put down.)
bool Frogger::last_game_over() const {
    return peek(kPlaying) == 1 && peek(kNextLife) && peek(kLastFrog) && !peek(uint16_t(kReserve + current_player()));
}

bool Frogger::game_running() const { return booted_ && peek(kPlaying) && !last_game_over(); }
bool Frogger::playing() const { return booted_ && peek(kPlaying); }
int Frogger::homes_filled(int player) const { return peek(uint16_t(kFilled + (player ? 1 : 0))); }
int Frogger::board_number(int player) const { return peek(uint16_t(kLevel + (player ? 1 : 0))); }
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
// from the factory make way. It has no names: they are only shown.
void Frogger::set_score_list(const std::vector<ScoreEntry>& list) {
    if (!booted_ || peek(kPlaying)) return;
    std::vector<ScoreEntry> best = list;
    std::stable_sort(best.begin(), best.end(), [](const ScoreEntry& a, const ScoreEntry& b) { return a.score > b.score; });
    best.resize(size_t(kRanked), {"---", 0});
    std::vector<int> all;
    bool changed = false; // the page, if it is there
    for (int k = 0; k < kRanked; ++k) {
        all.push_back(std::clamp(best[size_t(k)].score, 0, kInfo.max_score));
        if (names_[size_t(k)] == best[size_t(k)].initials) continue;
        names_[size_t(k)] = best[size_t(k)].initials;
        changed = true;
    }
    // The page of the ranking is written once, right after a game with the
    // score just made: put right while it is there.
    constexpr int kFirstRow = 15, kFirstColumn = 16, kDigits = 5;
    const auto tile = [](int row, int column) { return uint16_t(0xA800 + (31 - column) * 32 + row); };
    for (int k = 0; k < kRanked; ++k) {
        put_score(uint16_t(kRanking + 2 * k), all[size_t(k)]);
        const int row = kFirstRow + 2 * k;
        bool there = peek(tile(row, 9)) == k + 1 && peek(tile(row, 22)) == konami_tile(U'P'); // "1 ST   00000 PTS"
        for (int c = 0; c < kDigits; ++c) there = there && peek(tile(row, kFirstColumn + c)) <= 9;
        for (int c = kDigits - 1, left = all[size_t(k)]; there && c >= 0; --c, left /= 10)
            if (peek(tile(row, kFirstColumn + c)) != left % 10) {
                poke(tile(row, kFirstColumn + c), uint8_t(left % 10));
                changed = true;
            }
    }
    if (changed) texts_changed();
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
        if (v == Frogger::kTwoHundred && was != v) ++events_.ladies;
    } else if (addr == kFlyEaten) {
        if (v == kInBay && was != v) ++events_.flies;
    } else if (addr == kFilled + up) {
        if (v == was + 1) {
            ++events_.homes;
            events_.bay = std::clamp((sprite(kFrogSlot).x + 17) / 48, 0, kBays - 1);
        }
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

bool Frogger::copy_from(const Board& other) {
    const auto* o = dynamic_cast<const Frogger*>(&other);
    if (o) *this = *o;
    return o != nullptr;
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
    stale_rows_ = ~0u;
    heard_ = {};
    sound_.loaded();
    next_line_ = kFirstLine;
    draw_to(kLines);
    return true;
}

} // namespace ae
