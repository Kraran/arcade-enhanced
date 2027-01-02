// Emulation of the 1981 Sigma Enterprises "Spiders" board: 6809 at 0.7 MHz
// (2.8 MHz crystal divided by the chip), 48 KB of RAM holding two pictures of
// three one-bit planes that the program draws itself, a 6845 for the beam,
// graphics ROMs read byte by byte through a PIA, and a sound board with a 6802
// and discrete circuits.
// Original implementation for Arcade Enhanced, following MAME's documented
// behaviour (spiders.cpp by K.Wilkins and Zsolt Vasvari, spiders_a.cpp by
// Derrick Renaud and Hans Andersson: BSD-3-Clause, see THIRD-PARTY.txt).
// No ROM data is embedded here: the player supplies the ROM set, only its
// checksums are listed.
#pragma once

#include "board.h"
#include "m6800.h"
#include "m6809.h"
#include "pia6821.h"
#include "spiders_sound.h"
#include "spiders_text.h"

#include <array>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace ae {

class Spiders : public Board {
public:
    // Times are in cycles of the main processor, which are also the beam's
    // characters (8 pixels).
    static constexpr double kCpuHz = 700000.0;
    static constexpr int kCharsPerLine = 45, kLines = 276, kVisibleLines = 224;
    static constexpr int kCyclesPerFrame = kCharsPerLine * kLines; // 12420
    static constexpr double kRefreshHz = kCpuHz / kCyclesPerFrame; // ~56.36
    // The beam draws 256 x 224; the monitor is turned.
    static constexpr int kScreenWidth = 224, kScreenHeight = 256;

    // Loaded image layout: the program (C000-FFFF), the graphics, the sound
    // board's program.
    static constexpr uint32_t kGraphics = 0x4000, kGraphicsSize = 0x7000, kSoundRom = 0xB000;
    static constexpr uint32_t kImageSize = 0xB800;

    Spiders();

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
    // The attract mode: a game shown by the program itself; its giant spider,
    // the picture it is at (-1 as it comes down its thread, -2: not there).
    bool demo() const;
    static constexpr int kGiantPictures = 20;
    int giant() const;
    int credits() const override;
    int players() const override;
    int current_player() const override;
    int score(int player) const override;
    int lives() const override;
    int high_score() const override;
    void set_high_score(int score) override;
    bool booting() const override { return !booted_; }

    // Operator switches, at their factory settings (MAME's DSW1-3): one coin a
    // play, 3 ships, a bonus at 15,000 points.
    std::array<uint8_t, 3> dips = {0xFF, 0x7F, 0x00};

    uint8_t peek(uint16_t addr) const;
    void poke(uint16_t addr, uint8_t v);

    // Where the game keeps things (found by reading the ROM and by playing).
    // Player 1's record is followed by player 2's: the wave's number (BCD, one
    // more as it begins), 3 bytes on the ships in reserve, 5 on the score.
    static constexpr uint16_t kStep = 0x1C00; // 0 attract mode, 1 waits for start, 2 between two ships, 3 and more in play
    static constexpr uint16_t kFreePlay = 0x1C0C, kPlaysPerCoin = 0x1C0D, kCredits = 0x1C12, kHighScore = 0x1C13;
    static constexpr uint16_t kPlayerUp = 0x1C1E, kTwoPlayers = 0x1C1F, kKilled = 0x1C23, kPlayer = 0x1C24;
    static constexpr uint16_t kPlayerSize = 0x13, kReserve = 3, kScore = 5;

    // What the program draws again and again. It has no sprites: it copies each
    // picture into its planes by exclusive or, and copies it again to rub it
    // out. The routines doing so are known, and noted as they start.
    enum class Thing : uint8_t {
        Ship,
        Shot,        // the player's
        Diver,       // a spider that has left the web
        Bomb,        // what the spiders drop
        Weaver,      // the one that comes down its thread
        Hatchling,   // one pixel, on its way to its place as a wave begins
        NestBlast, DiverBlast, WeaverBlast, BombBlast, WebBlast, // explosions
    };
    static bool blast(Thing t) { return t >= Thing::NestBlast; }
    struct CopyByte {
        uint16_t at;    // in a plane
        uint8_t planes; // which ones, a bit each
        uint8_t value;
    };
    struct Copy {
        Thing thing;
        uint16_t owner;       // the game's record of it
        bool rubs_out;        // most of it was lit there
        uint32_t first, count; // in copy_bytes()
        // Where the game has it, upright, for those whose pictures are not
        // all centred alike; -1: the middle of the picture will do.
        int x = -1, y = -1;
    };
    // Those of the last frame, in order.
    const std::vector<Copy>& copies() const { return copies_; }
    const std::vector<CopyByte>& copy_bytes() const { return copy_bytes_; }
    // Where a byte of the planes is, upright: its lowest bit, the others above.
    static constexpr int across(uint16_t at) { return at >> 5; }
    static constexpr int down(uint16_t at) { return kScreenHeight - 1 - (at & 31) * 8; }
    // The last frame: colours 0-7 (red 1, green 2, blue 4), upright.
    const std::vector<uint8_t>& picture() const { return picture_; }
    static uint32_t shade(uint8_t c) { return (c & 1 ? 0xFF0000u : 0) | (c & 2 ? 0x00FF00u : 0) | (c & 4 ? 0x0000FFu : 0); }

    // The game's main loop goes round once a frame, or once every other one
    // when there is too much to do: a few times in a hundred frames.
    bool went_round() const { return went_round_; }

    // The cabinet's processor is late when there is much to draw, and the game
    // then stops for two or three frames. With `quick`, each turn of the loop
    // is finished in its frame; the frames the cabinet would have lost are
    // still waited for, but one at a time and apart, where the smooth motion
    // hides them: the game is as fast as on the cabinet.
    bool quick = false;
    int held() const { return held_; } // frames waited for so, for the tests

    // The texts (spiders_text.h) in the language set, and how to start instead
    // of the prices. False: the game's own, as in every recording made before
    // them. What is on the screen stays until the game prints it again.
    void set_translated(bool on) { translated_ = on; }
    // Before each ship the game shows whose turn it is, and before each wave
    // its instructions too: 4 to 16 seconds. A press of fire then runs through
    // all of it at once: the program does all it has to, without its waits.
    // Cabinet and FirstOnly (a player's first wave) are for the recordings
    // made before.
    enum class Skip : uint8_t { Cabinet, FirstOnly, All };
    void set_skipping(Skip s) { skip_ = s; }
    bool intro() const; // one of these pages is shown, and a press skips it
    // The key or button that starts a game, in capitals (GorfTexts::start_text).
    void set_start_key(const std::string& name);
    // The language of the texts in place now, -1 for the game's own.
    int texts_in_place() const { return texts_; }

    // The cocoons and their threads, in the game's memory.
    static constexpr int kCocoons = 36, kThreads = 4;
    struct CocoonPlace {
        bool there = false;
        int x = 0, y = 0; // its middle, upright
        std::array<std::pair<int, int>, size_t(kThreads)> ends{}; // of its threads, -1: none
    };
    CocoonPlace cocoon(int n) const;

    // The green bar at the bottom closes the web: a spider that lands makes one
    // of its halves a step longer, from the left then from the right, and a super web shot
    // down makes one shorter. The game ends when they meet, whatever the ships
    // left. How many steps before that, for the current player: 1 when the next
    // spider closes it, -1 out of a game.
    static constexpr uint16_t kCurtains = 12; // in a player's record: a flag, the next column of the left one, of the right one
    static constexpr uint16_t kCurtainStep = 0x1C1D; // a step's columns (14 at the factory settings: 16 steps)
    int web_steps_left() const;
    // The bar itself: the columns of its left half, those of its right one
    // (-1 out of a game), and which of them the last step was for.
    struct WebBar {
        int left = -1, right = -1, step = 0;
        bool left_last = false;
    };
    WebBar web_bar() const;

    // What happened in the last frame.
    struct Events {
        bool shot = false;       // fired
        bool hit = false;        // something blown up
        bool blown = false;      // the ship starts its long explosion...
        bool demo_blown = false; // the same in the attract mode
        bool last_life = false;  // ...and there is no other
        bool any() const { return shot || hit || blown || death || extra_life || wave || cocoons || spiders; }
        bool death = false;      // the ship is gone, or the web closed round the garden
        bool extra_life = false;
        bool wave = false;       // a wave was cleared
        int cocoons = 0;         // shot, of any size: a wave ends when enough of them are
        int spiders = 0;         // shot down as they attack (not their eggs)
    };
    const Events& events() const { return events_; }

    // The sound of the last frame, one sample every 15 cycles.
    static constexpr int kCyclesPerSample = 3 * SpidersSound::kStepsPerSample;
    static constexpr int kSamplesPerFrame = kCyclesPerFrame / kCyclesPerSample; // 828, exactly
    const std::vector<SpidersSound::Voices>& samples() const { return samples_; }
    SpidersSound& sound() { return sound_; }
    // Where each voice is heard, -1 left to 1 right (0: the middle).
    const std::array<float, SpidersSound::kVoices>& places() const { return place_; }
    void set_stereo(float width) override { stereo_ = width; }
    uint8_t effects() const { return effects_; } // the five effects sounding now, a bit each

private:
    uint8_t read(uint16_t addr);
    void write(uint16_t addr, uint8_t v);
    uint8_t sound_read(uint16_t addr);
    void sound_write(uint16_t addr, uint8_t v);
    uint8_t buttons() const;
    uint8_t stick() const;
    void update_lines(); // the interrupts of the main processor
    void send_command(); // what the sound board's PIA receives
    void run_sound_to(int64_t t);
    void draw();
    void watch();
    void step_main();
    bool waiting() const { return cpu_.pc >= 0xC496 && cpu_.pc < 0xC49B; } // for the vertical blank
    void catch_up();
    void skip_intro();
    bool first_intro() const;
    void print();
    void place_texts(int8_t lang);
    void place_effects(uint8_t fresh);
    void place_note(uint8_t command);
    void note();
    struct Planes { // where each one's picture starts, -1: left alone
        int red, green, blue;
    };
    Copy* copy(Thing thing, uint16_t owner, uint16_t to, uint16_t from, int rows, int bytes, Planes planes, int first = 0, bool pairs = false);
    uint16_t record(int player) const { return uint16_t(kPlayer + (player ? kPlayerSize : 0)); }
    template <class Ar> void visit(Ar& ar);
    bool possible() const;

    M6809 cpu_;
    M6800 sound_cpu_;
    std::vector<uint8_t> rom_;
    std::array<uint8_t, 0xC000> ram_{};
    std::array<uint8_t, 8> nvram_{}; // the operator's coin counts
    std::array<uint8_t, 128> sound_ram_{};
    Pia6821 inputs_pia_, video_pia_, control_pia_, sound_pia_;

    // The 6845: the program sets the usual picture once, then only moves its start.
    uint8_t crtc_index_ = 0;
    std::array<uint8_t, 18> crtc_{};
    uint16_t graphics_at_ = 0; // the next graphics byte

    std::vector<uint8_t> picture_;
    int64_t t_ = 0;       // in the frame, 0 as the vertical blank starts
    int64_t sound_t_ = 0; // the sound board's time, in 14ths of a cycle
    int sampled_ = 0;     // samples made in this frame
    uint64_t frames_ = 0;
    bool booted_ = false;

    SpidersSound sound_;
    std::vector<SpidersSound::Voices> samples_;
    Events events_;
    std::vector<Copy> copies_;
    std::vector<CopyByte> copy_bytes_;
    bool went_round_ = true;
    // `quick`: by how many cycles the cabinet would be late, the frames it
    // would have lost, how long ago one was waited for.
    int32_t late_ = 0;
    uint8_t owed_ = 0, since_held_ = 0;
    enum : uint8_t { kFree, kStuck, kExploding };
    uint8_t stuck_ = kFree; // on something longer than a turn: left alone
    int held_ = 0;
    bool translated_ = true;
    Skip skip_ = Skip::All;
    bool fire_held_ = false; // saved with the state, as the next ones
    enum : uint8_t { kSkipping = 1, kPages = 2 }; // on their way out, shown
    uint8_t pages_ = 0;
    bool fire_eaten_ = false; // the press that skipped is no shot, saved too
    int8_t texts_ = -1; // in place, saved with the state
    SpidersTexts lines_;
    std::string start_key_ = "START", start_in_place_;
    uint8_t effects_ = 0;  // on now
    uint16_t ship_at_ = 0; // where the ship is drawn
    struct Seen { // what the last frame left in the game's memory
        uint8_t step = 0, reserves = 0, wave = 0, player = 0, round = 0;
    } seen_;
    bool out_ = false;  // the current player's ship has left the reserve
    bool over_ = false; // the last ship is lost
    // The amplifier's coupling: what is constant is not heard.
    std::array<double, 2> bass_{};
    float stereo_ = 0.0f;
    std::array<float, SpidersSound::kVoices> place_{}, heard_{}; // now, and as the last frame ended
};

// The web nearly closed: a light that beats, faster at each step.
class WebAlarm {
public:
    static constexpr int kSteps = 3; // left, when it starts
    void reset() { *this = {}; }
    void update(const Spiders& s); // after every emulated frame
    float light() const;           // 0 off to 1
    // True for the frame when a flash gets bright: the gamepad's pulse goes with it.
    bool beat() const { return beat_; }
    float strength() const { return strength_; } // 0 at the first step to 1 at the last
    float alert() const { return level_ * (0.5f + 0.5f * strength_); } // without the beat: 0 off to 1

private:
    float level_ = 0.0f, rate_ = 1.0f, turn_ = 0.0f, strength_ = 0.0f;
    bool beat_ = false;
};

} // namespace ae
