// Emulation of the 1981 Midway "Gorf" board (Dave Nutting Associates, the
// arcade version of the Bally Astrocade's chips): Z80 at 1.79 MHz, a bitmap
// of 320 x 204 pixels in four colours with a function generator (shift, flip,
// expand, OR / XOR with collision) and a pattern mover, a colour split and
// interrupts on chosen lines, a star and sparkle generator, two sound chips
// and the SC-01 voice.
// Original implementation for Arcade Enhanced, following MAME's documented
// behaviour (astrocde.cpp, astrocde_v.cpp by Nicola Salmoria, Mike Coates,
// Frank Palazzolo and Aaron Giles: BSD-3-Clause, see THIRD-PARTY.txt).
// No ROM data is embedded here: the player supplies the ROM set, only its
// checksums are listed.
#pragma once

#include "astrocade.h"
#include "board.h"
#include "clear_speech.h"
#include "sc01.h"
#include "z80.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace ae {

// What happened in the last frame of a game, read from the work RAM.
struct GorfEvents {
    bool death = false;     // a ship lost
    bool last_life = false; // ... and it was the last one of the game
    bool extra_life = false;
    bool mission_won = false;
    bool flagship = false;  // ... the fifth one: a rank up
    bool shot = false;      // the player's (also the one called back by a new one)
    bool hit = false;       // an enemy blown up
    bool blown = false;     // the flagship, its reactor hit: its long explosion starts
    bool any() const { return death || extra_life || mission_won || shot || hit || blown; }
};

class Gorf : public Board {
public:
    // Times are in pixels (7.16 MHz, 4 to a CPU cycle).
    static constexpr double kPixelHz = 7159090.0;
    static constexpr int kPixelsPerLine = 455, kLines = 262;
    static constexpr int kPixelsPerFrame = kPixelsPerLine * kLines; // 119210
    static constexpr double kRefreshHz = kPixelHz / kPixelsPerFrame; // ~60.05
    // As the beam draws it, then upright (the monitor is turned).
    static constexpr int kBeamWidth = 352, kBeamHeight = 240;
    static constexpr int kScreenWidth = kBeamHeight, kScreenHeight = kBeamWidth;
    // The bitmap in the picture: under it and beside it, the background.
    static constexpr int kBitmapLine = 22, kBitmapX = 16;

    // Loaded image layout: the program as the CPU sees it (the holes for the
    // RAM left empty), then the voice chip's ROM.
    static constexpr uint32_t kProgramSize = 0xD000, kVoice = 0xD000;
    static constexpr uint32_t kImageSize = kVoice + uint32_t(Sc01::kRomSize);

    Gorf();

    // The board's processor often has more to move than it can in a frame:
    // things then go on every two to four frames (missions 2 and 3 above
    // all), unevenly, by as much as the time gone by. On: the processor is
    // four times faster in the missions, and things move at every frame. The
    // game's main loop keeps the cabinet's pace, and so do the enemies.
    bool quick = false;
    static constexpr int kHurry = 4;
    // The cabinet's clock too. Its longest jobs (moving a formation, a new
    // attack...) run with the interrupts off, some for more than a frame: the
    // game's clock, an interrupt a frame, then misses a tick, and everything
    // stands still for it. Four times shorter, those jobs would hardly ever
    // cost one, and the enemies would go up to 5 % too fast. On, with
    // `quick`: the ticks the cabinet would have missed are left out.
    bool cabinet_clock = true;
    // The game's clock went on in the last frame: false when the cabinet would
    // have missed it. GorfMotion spreads the wait over the movement.
    bool clock_moved() const { return clock_moved_; }
    bool clock_waits() const { return skip_ticks_; } // it may miss some just now

    static const GameInfo kInfo;
    const GameInfo& info() const override { return kInfo; }

    RomLoadResult load_roms(const std::string& path) override;
    void load_image(const std::vector<uint8_t>& image, bool voice_rom);
    // The voice chip's own ROM was found (else the project's phonemes).
    bool voice_rom() const { return voice_.own_rom(); }
    // Another voice says the same phonemes, far easier to follow, the other
    // sounds a little lower while it speaks. False: the cabinet's.
    bool clear_voice = false;
    void reset() override;
    void run_frame() override;
    uint64_t frame_count() const override { return frames_; }

    std::vector<uint8_t> save_state() const override;
    bool load_state(const std::vector<uint8_t>& data) override;
    bool copy_from(const Board& other) override;

    void render_rgb(uint32_t* out) const override;
    // The first mission's blue sky darker and duller, for what flies before
    // it to stand out (off: the cabinet's).
    void set_matte_sky(bool on);
    // The sky goes down as the first mission ends (over about 105 frames, by
    // 8 pixels every 2 to 4 frames, moving the border between the two halves
    // of the colours). Where it began in the last frame, upright; nothing
    // when it is still, or gone.
    std::optional<int> falling_sky() const;
    uint32_t sky_colour() const;
    void mix_sound(float* out, int frames, int rate) override;
    // The chip is left on its silent phoneme between two phrases; the clear
    // voice ends a little after it.
    bool speaking() const override { return voice_.state().phone != 0x3F || (clear_voice && speech_.speaking()); }

    bool game_running() const override;
    int credits() const override;
    int players() const override;
    int current_player() const override;
    int score(int player) const override;
    int lives() const override;
    int high_score() const override;
    void set_high_score(int score) override;
    bool booting() const override { return !booted_; }
    // The game keeps scores without initials: the application's best five go
    // in its table of three ship games, the one a single coin plays for.
    void set_score_list(const std::vector<ScoreEntry>& list) override;

    // Work RAM facts, found on the ROM (all in the protected bytes). Scores
    // are three bytes BCD, low first.
    static constexpr uint16_t kAttract = 0xD001;    // 1 out of a game, 0 in one (0 at power on too)
    static constexpr uint16_t kCredits = 0xD003;
    static constexpr uint16_t kScore1 = 0xD00C, kScore2 = 0xD01F;
    static constexpr uint16_t kTable = 0xD010;      // the best of the three ship games; six ship ones at D023
    static constexpr int kTableEntries = 5;
    static constexpr uint16_t kLives = 0xD032;      // player 1, player 2, the ship in play included
    static constexpr uint16_t kPlayerUp = 0xD034;   // 0 or 1
    static constexpr uint16_t kMissionKind = 0xD035; // of the player up: 1 to 5, then again
    static constexpr uint16_t kMission = 0xD036;    // the same, as shown: it goes on counting (BCD)
    static constexpr uint16_t kRank = 0xD037;       // 0 cadet to 5: one more each time the flagship is destroyed
    static constexpr uint16_t kTwoPlayers = 0xD039; // 1 in a two player game

    // The cabinet's lamps, by their MAME names.
    int output(const std::string& name) const override;

    // Operator switches (MAME's P4HANDLE): bit 0 and 1-2 coins, 3 English,
    // 4 two lives a credit (else 3), 5 bonus life at mission 5, 6 no free play,
    // 7 demo sounds.
    uint8_t dips = 0xEF;

    // The texts (gorf_text.h) in the language set, and how to start instead of
    // "INSERT COIN": the game reads them on its foreign ROM's socket. False:
    // its own table, as in every recording made before them. The game rubs a
    // text out by printing it again: a change waits for an empty screen.
    void set_translated(bool on);
    void set_text_language(int lang) override;
    // The key or button that starts a game, in capitals (GorfTexts::start_text).
    void set_start_key(const std::string& name);
    // The language of the texts in place now, -1 for the game's own table.
    int texts_in_place() const { return texts_; }

    // What the last frame brought (nothing out of a game).
    const GorfEvents& events() const { return events_; }
    int mission_number() const; // of the player up, from 1; 0 out of a game

    uint8_t peek(uint16_t addr) const;
    void poke(uint16_t addr, uint8_t v);

    // The game has no sprites: it copies each picture to the bitmap by
    // exclusive or, and copies it again at the same place to rub it out. The
    // copies of the last frame, in their order (not those of plain writes).
    struct BlitByte {
        uint16_t offset;    // in the bitmap, 80 bytes a line
        uint8_t value, old; // four pixels, the first one in the high bits; what was there
    };
    struct Blit {
        uint16_t source = 0;     // where the picture comes from (see Picture)
        uint32_t first = 0, count = 0; // its bytes in blit_bytes()
        int pixels = 0;          // lit ones
        int left = 0, top = 0, right = -1, bottom = -1; // round them, upright, inclusive
        float x() const { return float(left + right + 1) / 2.0f; }
        float y() const { return float(top + bottom + 1) / 2.0f; }
    };
    const std::vector<Blit>& blits() const { return blits_; }
    const std::vector<BlitByte>& blit_bytes() const { return blit_bytes_; }
    // What a picture shows, by its address (found on the ROM).
    enum class Picture {
        Other,    // letters, small markers
        Ship, Shot,
        ShipBlast, EnemyBlast, // the game's explosions
        Robot,    // Gorf
        Saucer, Bomb, Splash,
        Laser,    // mission 2: the laser ships and their divers
        Diver,    // mission 3
        Warp, WarpShot, // mission 4: growing as they come nearer
        FlagshipShot,
        Spark,    // mission 3: the divers' small bombs, two pixels drawn by the CPU
        Built,    // in the work RAM: the formations' steps, the flagship, its pieces
    };
    static Picture picture_of(uint16_t source);
    static constexpr uint16_t kFlagshipPicture = 0xDDB2, kSparkPicture = 0x9689, kFirstBlast = 0x25F1, kFirstShipBlast = 0x2397;
    // The last ship (and the flagship) goes up in rays, drawn pixel by pixel by
    // the CPU, that stay. The game cuts them at the edges of the bitmap: these
    // are whole, those begun in the last frame, from the values it drew them with.
    struct Ray {
        float x = 0, y = 0;   // the pixel before its first one, upright
        float vx = 0, vy = 0; // one step a frame
        int steps = 0;
        int shown = 0;        // the steps the game draws itself, in its bitmap
    };
    const std::vector<Ray>& rays() const { return rays_; }
    static constexpr uint16_t kRays = 0xDAE7; // 32 records of 14 bytes
    static constexpr int kRayCount = 32, kRayBytes = 14;
    // The other pixels the CPU turns over one by one in the last frame, in
    // their order: the lasers of mission 2, which grow by their head then go by
    // their tail, the rays of the Space Warp, the force field.
    struct Dot {
        enum Kind : uint8_t { Laser, Ray, Field } kind = Laser;
        int x = 0, y = 0;     // upright
        uint8_t delta = 0;    // the value changed, by exclusive or
        float vx = 0, vy = 0; // the way it goes
    };
    const std::vector<Dot>& dots() const { return dots_; }
    // The force field (missions 1 and 5), as the game keeps it: each column is
    // four pixels high and goes for good where something hits it. Gives the
    // top of each one lit now, upright, -1 elsewhere; false without a field.
    static constexpr uint16_t kFieldColumns = 0xDCD9, kFieldPlace = 0xDD9A, kFieldOn = 0xDD9C, kFlipped = 0xD03B;
    static constexpr int kFieldWidth = 192, kFieldHeight = 4;
    bool force_field(std::array<int, kFieldWidth>& tops, int& left) const;
    // The bitmap's pixel at (bx, by) is upright at (by + kUprightX, kUprightY - bx).
    static constexpr int kUprightX = kBitmapLine, kUprightY = kBeamWidth - 1 - kBitmapX;
    static constexpr int kBitmapPixels = 320, kBitmapRows = 204;
    // The colour of a value (0-3) at an upright place, in the last frame; out
    // of the picture, as the nearest of its edge (with a sparkle of its own).
    uint32_t shade(int x, int y, int value) const;
    const std::array<uint8_t, 0x4000>& bitmap() const { return video_; }
    // Whether the beam showed the bitmap, rather than a plain colour, at upright x.
    bool shows_bitmap(int x) const { return x - kUprightX < line_regs_[size_t(x)].blank; }

    // Stereo: the cabinet is mono (two loudspeakers, one above the other);
    // 0 keeps that. The effects then come from where what makes them is:
    // where each chip is now, -1 left to 1 right.
    void set_stereo(float width) override { stereo_ = std::clamp(width, 0.0f, 1.0f); }
    const std::array<float, 2>& sound_places() const { return place_; }

    // The sound of the last frame at kPixelHz / 64 (111.9 kHz): the upper
    // speaker's chip, the lower one's, the voice.
    static constexpr float kToneGain = 0.35f, kVoiceGain = 0.45f;
    // The clear voice: its gain, the level above which it is held back (half
    // the decibels), and what is left of the chips' sound under it.
    static constexpr float kClearGain = 0.55f, kClearKnee = 0.08f, kUnderVoice = 0.6f;
    struct Sample {
        float upper = 0, lower = 0, voice = 0;
    };
    const std::vector<Sample>& samples() const { return samples_; }

private:
    uint8_t read(uint16_t addr);
    void write(uint16_t addr, uint8_t v);
    uint8_t in(uint16_t port);
    void out(uint16_t port, uint8_t v);
    void generate(uint16_t offset, uint8_t v); // the function generator
    void move_pattern();
    void note_ray(uint16_t addr); // a write to the rays' records
    void copy_picture(); // move_pattern(), noted in blits_
    void note_blit(Blit& b);
    void note_dots(uint16_t offset, uint8_t old, uint8_t now); // a write of the CPU to the bitmap
    void start_line(int v);
    void draw_line(int y, uint64_t frame);
    void sound_to(int64_t t);
    void latch_line(int y);
    void watch();
    void place_sounds();
    int score_at(uint16_t addr) const;
    void put_score(uint16_t addr, int score);
    template <class Ar> void visit(Ar& ar); // every field of a state
    bool possible() const;                   // the fields just loaded make sense

    Z80 cpu_;
    std::vector<uint8_t> rom_;
    bool translated_ = true;
    int8_t texts_ = -1;    // in place, saved with the state
    bool foreign_ = false; // the made-up ROM is in its socket
    std::string start_key_ = "START", start_in_place_;
    void place_texts(int8_t lang);
    void change_texts(); // to those asked for, once the screen is empty
    std::array<uint8_t, 0x4000> video_{}; // 4000-7FFF
    std::array<uint8_t, 0x1000> ram_{};   // D000-DFFF, the first 64 bytes protected
    bool ram_unlocked_ = false;

    // Interrupts: a line held until taken, dropped at a given line, or only
    // offered to one instruction.
    bool irq_ = false, irq_once_ = false;
    uint8_t irq_vector_now_ = 0;
    int irq_off_line_ = -1;
    uint8_t irq_vector_ = 0, irq_enable_ = 0, irq_line_ = 0xFF;
    uint8_t feedback_v_ = 0, feedback_h_ = 0;

    // The function generator.
    uint8_t fg_control_ = 0, fg_expand_ = 0, fg_half_ = 0, fg_count_ = 0, fg_last_ = 0, fg_hits_ = 0;
    std::array<uint8_t, 4> fg_turn_{};
    // The pattern mover.
    uint16_t pm_source_ = 0, pm_dest_ = 0;
    uint8_t pm_mode_ = 0, pm_skip_ = 0, pm_width_ = 0, pm_height_ = 0;

    // What a line of the picture depends on besides the bitmap; kept for each
    // one, so that a loaded state shows its picture.
    struct LineRegs {
        std::array<uint8_t, 8> colours{};
        uint8_t mode = 0, split = 0, blank = 0, sparkle = 0; // sparkle: bits 0-3, 0 on
    };
    LineRegs regs_;
    std::array<LineRegs, kBeamHeight> line_regs_{};
    std::array<uint8_t, 8> latch_{}, lamps_{}; // the two output latches
    std::vector<uint16_t> picture_;            // colour x 16 + brightness, as the beam goes
    std::array<uint32_t, 512> palette_{};
    bool matte_sky_ = false;
    void build_palette();
    std::vector<uint8_t> stars_;

    int64_t t_ = 0; // pixel of the frame the CPU is at (0: the vertical blank starts)
    uint64_t frames_ = 0;
    bool booted_ = false;

    // Not saved: after a load, one frame primes them.
    GorfEvents events_;
    struct Seen {
        bool valid = false;
        int player = 0, lives = 0, mission = 0, rank = 0, score = 0;
    } seen_;

    std::vector<Blit> blits_;
    std::vector<BlitByte> blit_bytes_;
    std::vector<Ray> rays_;
    std::vector<Dot> dots_;
    std::array<Ray, kRayCount> slots_{}; // the last one of each record
    bool copying_ = false; // the pattern mover writes
    // The last shot and explosion drawn, the ship (upright), to tell new ones.
    struct Last {
        uint64_t frame = 0;
        float x = kScreenWidth / 2.0f, y = 0.0f;
        bool seen = false;
    };
    Last ship_, shot_, blast_, enemy_;
    std::vector<Last> blasts_; // the explosions just begun
    float stereo_ = 1.0f;
    std::array<float, 2> place_{}, heard_{}; // upper and lower chip: now, and in the last sample mixed

    // Sound.
    AstrocadeSound upper_, lower_;
    Sc01 voice_;
    // A mission's main loop sees to the shots fired, the pauses and the
    // attacks at each pass, and counts on a frame at least between two of
    // them. The faster processor keeps the cabinet's mean pace, never a whole
    // number of frames: the game looks for timers at a multiple of 256, which
    // passes in step with them could miss for ever.
    static constexpr uint16_t kNextWord = 0x005A; // the threaded code's "next", BC at the word to come
    static constexpr uint16_t kPassWord = 0x3406; // once in each pass
    static constexpr std::array<int64_t, 6> kPassFrames = {20, 21, 21, 22, 59, 21}; // by mission, in 20ths of a frame
    bool pass_due(int kind);
    int64_t next_pass_ = 0; // when, in pixels since the start
    // The ticks to leave out (cabinet_clock). What a job with the interrupts
    // off costs the cabinet, in frames: its length and kJobExtra more, when it
    // is longer than kShortJob; measured on the original pace, all missions
    // together. A job that waits for the beam (kBeamJob) is not longer for
    // the slower processor: kBeamJobCost.
    static constexpr uint8_t kClockVector = 0xC2; // the interrupt of the game's clock
    static constexpr uint16_t kBeamJob = 0x3612;
    static constexpr double kShortJob = 0.13, kJobExtra = 0.25, kBeamJobCost = 0.75;
    static constexpr double kMostOwed = 3.0; // ticks
    void job_done();
    // Out of the main loop for longer than this (frames): one of the game's
    // set scenes (the flagship's explosion, the sky's fall between two
    // missions), which the faster processor would play up to three times too
    // fast. The cabinet's own speed until the loop is back.
    static constexpr int64_t kLoopGone = 8;
    int64_t last_pass_ = 0; // in pixels since the start
    double owed_ = 0.0;     // ticks
    int64_t job_ = -1;      // how long the job under way has been, in pixels of the cabinet's; -1: none
    uint8_t beam_job_ = 0;  // it waits for the beam
    bool skip_ticks_ = false, ticked_ = false; // in this frame
    bool clock_moved_ = true;
    int hurry_ = 1; // how many times faster the processor is in this frame
    ClearSpeech speech_; // the clear voice; not part of a saved state
    float voice_level_ = 0.0f, under_ = 1.0f; // its level, as heard; the other sounds' gain
    int64_t sound_t_ = 0; // the sound chips' clock (4 pixels) reached in this frame
    int part_ = 0;        // clocks in the sample being made
    int upper_sum_ = 0, lower_sum_ = 0;
    std::vector<Sample> samples_;
};

} // namespace ae
