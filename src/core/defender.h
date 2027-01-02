// Emulation of the 1980 Williams "Defender" board: 6809E at 1 MHz, 38 KB of
// picture memory (two pixels a byte, 16 colours out of 256) that the program
// draws itself, a window of 4 KB where it sees its inputs or more of its
// ROMs, 256 half bytes kept by a battery, and a sound board with a 6808 that
// drives a converter directly.
// Original implementation for Arcade Enhanced, following MAME's documented
// behaviour (williams.cpp and its parts by Aaron Giles and Michael
// Soderstrom: BSD-3-Clause, see THIRD-PARTY.txt). No ROM data is embedded
// here: the player supplies the ROM set, only its checksums are listed.
#pragma once

#include "board.h"
#include "defender_text.h"
#include "full_sound.h"
#include "m6800.h"
#include "m6809.h"
#include "pia6821.h"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace ae {

class Defender : public Board {
public:
    static constexpr double kCpuHz = 1000000.0;
    static constexpr int kCyclesPerLine = 64, kLines = 260;
    static constexpr int kCyclesPerFrame = kCyclesPerLine * kLines; // 16640
    static constexpr double kRefreshHz = kCpuHz / kCyclesPerFrame;  // ~60.1
    // The part of the picture memory that the monitor shows.
    static constexpr int kLeft = 12, kTop = 7, kScreenWidth = 292, kScreenHeight = 240;

    // Loaded image layout: the program (D000-FFFF), the four banks seen at
    // C000 (1, 2, 3 and 7), the sound board's program.
    static constexpr uint32_t kProgram = 0x0000, kBanks = 0x3000, kBank7 = 0x6000, kSoundRom = 0x6800;
    static constexpr uint32_t kImageSize = 0x7000;

    Defender();

    static const GameInfo kInfo;
    const GameInfo& info() const override { return kInfo; }

    RomLoadResult load_roms(const std::string& path) override;
    void load_image(const std::vector<uint8_t>& image);
    void reset() override;
    void run_frame() override;
    uint64_t frame_count() const override { return frames_; }

    std::vector<uint8_t> save_state() const override;
    bool load_state(const std::vector<uint8_t>& data) override;
    bool copy_from(const Board& other) override;

    void render_rgb(uint32_t* out) const override;
    void mix_sound(float* out, int frames, int rate) override;

    bool game_running() const override;
    int credits() const override;
    int players() const override;
    int current_player() const override;
    int score(int player) const override;
    int lives() const override;
    int high_score() const override;
    void set_high_score(int score) override; // the all time table's first line
    void set_score_list(const std::vector<ScoreEntry>& list) override;
    bool booting() const override { return !booted_; }
    int coin_count_frames() const override { return 30; }
    bool speaking() const override { return booted_ && !game_running() && !levels_.empty(); } // its last noise

    // What happened in the last frame, in a game.
    struct Events {
        bool shot = false;       // the laser
        bool bomb = false;       // a smart bomb
        bool jump = false;       // the ship leaves through hyperspace
        int kills = 0;           // enemies destroyed, pods included
        int pods = 0;
        int rescued = 0;         // humans caught in their fall
        bool wave = false;       // an attack wave is over
        bool death = false;      // the ship is lost: it flashes...
        bool burst = false;      // ... then blows up
        bool last_life = false;  // ... and it was the last one of the game
        bool extra_life = false; // for the points
        bool any() const { return shot || bomb || jump || kills || pods || rescued || wave || death || burst || extra_life; }
    };
    const Events& events() const { return events_; }

    // Where the game keeps things (found by reading the ROM and by playing).
    // A player's record: 4 bytes on the score (BCD), 3 on the next extra
    // ship's, the ships in reserve, the wave, the smart bombs, the humans.
    static constexpr uint16_t kCredits = 0xA037, kPlayerUp = 0xA08B, kPlayers = 0xA08C;
    static constexpr uint16_t kStatus = 0xA0BA; // 0 in play; its high bit: no game
    static constexpr uint16_t kHeading = 0xA0BB; // the ship's push: negative to the left
    static constexpr uint16_t kTurning = 0xA0AF; // set until the Reverse button is let go
    static constexpr uint16_t kPlayer = 0xA1C2, kPlayerSize = 0x3D;
    static constexpr uint16_t kReserve = 7, kWave = 8, kBombs = 9, kHumans = 10;
    // The two tables of the hall of fame, a half byte per address: 6 digits,
    // then 3 letters. The first in the work RAM, the other in the battery's.
    static constexpr uint16_t kToday = 0xB260, kAllTime = 0xC41D;
    static constexpr int kRanked = 8, kEntrySize = 12;
    int ranked_score(uint16_t table, int k) const;

    // What the program draws in the picture memory and rubs out, in order, in
    // the last frame. It works a turn a frame: it moves its view of the world,
    // draws the top of the picture while the beam is at the bottom, then the
    // bottom as the next picture begins (so at a frame's end the top is a turn
    // ahead). A place is exact: 1/32 of a pixel across, 1/256 down.
    enum class Mark : uint8_t { Object, Shell, Ship };
    struct Drawing {
        Mark kind = Mark::Object;
        bool rubs_out = false;
        bool gone = false; // rubbed out for good, unless it is drawn again
        uint16_t owner = 0;   // its record in the work RAM
        uint16_t picture = 0; // its description in the ROM
        uint32_t turn = 0;
        uint16_t across = 0; // in the world; a shell, the ship (without its flame): in the picture memory, from its left
        uint16_t down = 0;
        uint16_t at = 0; // the address of its first byte
        uint8_t columns = 0, lines = 0;
        std::array<uint8_t, 96> bytes{}; // column by column, what was written
    };
    const std::vector<Drawing>& drawings() const { return drawings_; }
    static constexpr uint16_t kShipOwner = 1;
    static constexpr int kFlameColumns = 4; // drawn behind the ship: first when it looks right
    uint32_t turn() const { return turn_; }
    uint16_t view(uint32_t turn) const { return views_[turn % views_.size()]; } // the left of the picture memory in the world, the last turns only
    // The tips of the laser beams drawn in the last frame: the byte, and the way they go.
    struct Beam {
        uint16_t owner, tip;
        bool left;
    };
    const std::vector<Beam>& beams() const { return beams_; }
    static constexpr int kBeamStep = 4; // bytes a frame
    bool ship_bursting() const { return bursting_; } // its sparks were drawn in the last frame
    static constexpr uint16_t kSparks = 0xB300, kSparksEnd = 0xB800, kSparkSize = 10;
    // What grows or gathers: 16 records, each an enemy blown to pieces or
    // one that takes shape, as blocks of 2 x 2 pixels farther and farther apart.
    static constexpr uint16_t kClouds = 0x9C00, kCloudSize = 0x40;
    static constexpr int kCloudCount = 16;
    // The lists of what lives, linked by the records' first word; the stars.
    static constexpr uint16_t kObjects = 0xA065, kShells = 0xA06D, kStars = 0xAF9D;
    static constexpr int kStarCount = 16;
    static constexpr uint8_t kGroundColour = 7;
    static constexpr int kGroundColumns = 2 * 0x98;
    // The line of the ground on each column of the picture memory, as last
    // drawn, and the view then; false when there is no ground.
    bool ground(std::array<uint8_t, size_t(kGroundColumns)>& lines, uint16_t& view) const;
    // The landers that carry a human up, now: where each is, as the objects' records tell it.
    struct Abduction {
        uint16_t lander = 0, human = 0; // their records
        uint16_t across = 0, down = 0;  // the lander's: 1/32 of a pixel in the world, 1/256 in the picture memory
    };
    std::vector<Abduction> abductions() const;
    // A picture of the program's, by its description: a colour a pixel.
    struct Picture {
        int w = 0, h = 0;
        std::vector<uint8_t> v;
    };
    Picture picture(uint16_t description) const;
    uint32_t shade(uint8_t colour) const; // as the picture ends
    const std::array<uint8_t, 0xC000>& ram() const { return ram_; }
    uint16_t word(uint16_t addr) const { return uint16_t(peek(addr) << 8 | peek(uint16_t(addr + 1))); }

    // Each noise from where it is made: the board has only one at a time.
    void set_stereo(float width) override { stereo_ = width; }
    float place() const { return place_; } // -1 left, 1 right

    // More body than the cabinet's: deeper bass, and an echo on the explosions.
    bool full_sound = false;

    // The cabinet's processor falls behind now and then: 1 frame in 100 is
    // lost early in a game, 1 in 15 in the later waves. With `quick` it is twice as
    // fast, so none is; the game itself goes by the frame, at the same speed.
    bool quick = false;

    // The scanner at the top, 64 columns for the whole world. The program only
    // draws it again every 8 frames: the addresses of its dots are in two lists.
    static constexpr int kScannerColumns = 64, kScannerLeft = 2 * 0x30, kScannerTop = 7, kScannerBottom = 0x28;
    static constexpr uint16_t kScannerView = 0x6D40;                        // from its left to the picture's
    static constexpr uint16_t kScannerGround = 0xB125, kScannerDots = 0xB05D, kScannerShip = 0xA097; // (the last: where the second list ends)
    static constexpr uint16_t kFarObjects = 0xA06B;                         // those too far to be drawn
    // The ground there: for each column, its line and two lines of two pixels. False when there is none.
    bool scanner_ground(uint16_t view, std::array<std::array<uint8_t, 3>, size_t(kScannerColumns) + 1>& columns) const;

    // The texts, and how to start a game where the coins were told.
    void set_start_key(const std::string& name);
    void set_text_language(int lang) override;

    uint8_t peek(uint16_t addr) const; // the ROMs at C000: the bank in place
    void poke(uint16_t addr, uint8_t v);

    // A change of the sound board's output, and when: 0 to 1 in the frame.
    struct Level {
        float at;
        uint8_t value;
    };
    const std::vector<Level>& levels() const { return levels_; }
    // An order given to the sound board, and when: it drops what it was doing.
    struct Noise {
        float at;
        uint8_t number; // 1 to 1F
        uint16_t score; // what the program is playing: its address
        bool blast() const; // something blows up
    };
    const std::vector<Noise>& noises() const { return noises_; }

private:
    uint8_t read(uint16_t addr);
    void write(uint16_t addr, uint8_t v);
    uint8_t io_read(uint16_t addr);
    void io_write(uint16_t addr, uint8_t v);
    uint8_t sound_read(uint16_t addr);
    void sound_write(uint16_t addr, uint8_t v);
    void run_sound_to(int64_t t);
    void send_command();
    void update_lines();
    uint8_t buttons() const;
    void draw_line(int line);
    void restart();
    void step();
    void watch();
    void note_drawing(uint16_t pc);
    void note_sound();
    void note_text(uint16_t pc);
    void note_ship();
    int steer() const;
    uint16_t record(int player) const { return uint16_t(kPlayer + (player == 1 ? kPlayerSize : 0)); }
    uint8_t half_byte(uint16_t addr) const { return (addr < 0xC000 ? ram_[addr] : cmos_[addr & 0xFF]) & 15; }
    void put_entry(uint16_t table, int k, const ScoreEntry& e);
    template <class Ar> void visit(Ar& ar);
    bool possible() const;

    // The sound processor runs at 3.579545 MHz / 4: in units common to both,
    // a cycle of the main one is 715909, one of its own 800000.
    static constexpr int64_t kMainUnit = 715909, kSoundUnit = 800000;

    M6809 cpu_;
    M6800 sound_cpu_;
    std::vector<uint8_t> rom_;
    std::array<uint8_t, 0xC000> ram_{};
    std::array<uint8_t, 0x100> cmos_{}; // kept by a battery: 4 bits each
    std::array<uint8_t, 16> colours_{};
    std::array<uint8_t, 0x80> sound_ram_{};
    Pia6821 buttons_pia_, board_pia_, sound_pia_;
    uint8_t bank_ = 0;
    uint8_t idle_frames_ = 0; // since the program last showed it is alive
    bool watched_ = false;

    int64_t t_ = 0;       // cycles in the frame, which starts below the picture
    int64_t sound_t_ = 0; // the sound board's time, in units
    uint8_t level_ = 0;   // what its converter is given
    uint64_t frames_ = 0;
    bool booted_ = false;
    bool flying_ = false;                   // the ship up is no longer counted in the reserve
    std::array<int32_t, kRanked> played_{}; // the last games' scores since power on, for today's table
    Events events_;

    std::vector<uint32_t> picture_; // the colours are those of each line's time
    std::vector<Level> levels_;
    std::vector<Noise> noises_;

    // For the effects; not part of a state.
    std::vector<Drawing> drawings_;
    std::vector<Beam> beams_;
    uint32_t turn_ = 0;
    std::array<uint16_t, 8> views_{};
    uint16_t drawn_object_ = 0, drawn_shell_ = 0;
    int half_ = 0;
    bool bursting_ = false, lost_ = false, last_ship_ = false;
    uint16_t score_ = 0; // of the noise asked for last
    bool blasting_ = false, was_full_ = false;
    FullSound full_;
    float stereo_ = 0.0f, place_ = 0.0f, heard_ = 0.0f;
    DefenderTexts texts_;
    std::string start_key_;
    // The sound's output: what each change still adds to the next samples.
    std::vector<double> tail_;
    double last_ = 0.0, wave_ = 0.0, bass_ = 0.0;
};

} // namespace ae
