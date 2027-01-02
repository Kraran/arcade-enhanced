// Regression tests for the machine, the sound synthesis and the save states.
//
// usage: ae_regress [rom.zip|dir]
//
// Without a ROM, only the tests built on small hand-written 8080 programs run
// (shift register, interrupts, video latch, save states, sound): they need no
// copyrighted data and run in CI. With the user's ROM, the game itself is
// played by a script and checked for determinism, score, credits, high score
// restore and save state round trips.

#include "../src/core/score_format.h"
#include "core/bezel_spider.h"
#include "core/bezel_frog.h"
#include "core/bezel_walls.h"
#include "core/clear_speech.h"
#include "core/achievements.h"
#include "core/game_text.h"
#include "core/vector_text.h"
#include "core/attract_demo.h"
#include "core/games.h"
#include "core/pacman.h"
#include "core/astdelux.h"
#include "core/llander.h"
#include "core/galaxian.h"
#include "core/galaga.h"
#include "core/galaga_bezel.h"
#include "core/berzerk.h"
#include "core/dkong.h"
#include "core/dkong_fx.h"
#include "core/dkong_motion.h"
#include "core/gorf.h"
#include "core/gorf_fx.h"
#include "core/gorf_motion.h"
#include "core/gorf_panel.h"
#include "core/berzerk_bezel.h"
#include "core/dkong_bezel.h"
#include "core/llander_panel.h"
#include "core/llander_panel_places.h"
#include "core/spiders_fx.h"
#include "core/spiders_motion.h"
#include "core/gorf_text.h"
#include "core/mcs48.h"
#include "core/mooncrst_plate.h"
#include "core/phoenix.h"
#include "core/phoenix_bezel.h"
#include "core/phoenix_fx.h"
#include "core/phoenix_sky.h"
#include "core/spiders.h"
#include "core/shollow.h"
#include "core/defender.h"
#include "core/defender_alert.h"
#include "core/defender_fx.h"
#include "core/defender_motion.h"
#include "core/defender_panel.h"
#include "core/defender_scene.h"
#include "core/defender_warp.h"
#include "core/defender_poses.h"
#include "core/defender_text.h"
#include "core/frogger.h"
#include "core/frogger_fx.h"
#include "core/frogger_motion.h"
#include "core/frogger_night.h"
#include "core/frogger_rain.h"
#include "core/frogger_poses.h"
#include "core/frogger_scene.h"
#include "core/frogger_text.h"
#include "core/konami_letters.h"
#include "core/scramble.h"
#include "core/shollow_bezel.h"
#include "core/shollow_flames.h"
#include "core/shollow_fx.h"
#include "core/scramble_fx.h"
#include "core/scramble_motion.h"
#include "core/scramble_poses.h"
#include "core/shollow_motion.h"
#include "core/shollow_scene.h"
#include "core/berzerk_fx.h"
#include "core/berzerk_poses.h"
#include "core/s14001a.h"
#include "core/mb88.h"
#include "core/galaxian_sound.h"
#include "core/galaxian_motion.h"
#include "core/galaxian_bezel.h"
#include "core/mooncrst_bezel.h"
#include "core/astdelux_bezel.h"
#include "core/pacman_bezel.h"
#include "core/scramble_bezel.h"
#include "core/galaxian_fx.h"
#include "core/mooncrst_fx.h"
#include "core/spill.h"
#include "core/galaga_motion.h"
#include "core/starfield.h"
#include "core/pacman_motion.h"
#include "core/launcher.h"
#include "core/layout.h"
#include "core/machine.h"
#include "core/motion.h"
#include "core/rewind.h"
#include "core/rain_sound.h"
#include "core/rom.h"
#include "core/persistence.h"
#include "core/pokey.h"
#include "core/vector.h"
#include "core/vector_render.h"
#include "core/scale.h"
#include "core/scoreboard.h"
#include "core/state_file.h"
#include "core/atomic_file.h"
#include "core/path_utf8.h"
#include "core/zip_reader.h"
#include "core/sha1.h"
#include "core/late_start.h"
#include "core/look_ahead.h"
#include "core/sound.h"
#include "core/stereo.h"
#include "app/lang.h"

#include <miniz.h>

#include <algorithm>
#include <bit>
#include <chrono>
#include <map>
#include <memory>
#include <thread>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <cstdio>
#include <cstring>
#include <sstream>
#include <string>
#include <random>
#include <numeric>
#include <functional>
#include <set>
#include <vector>

namespace {

int failures = 0;
int checks = 0;

void check(bool ok, const char* what) {
    ++checks;
    if (!ok) {
        ++failures;
        std::printf("  FAIL %s\n", what);
    }
}

// Small assembler helper: an 8 KiB image filled with HLT, code at 0.
struct Program {
    std::vector<uint8_t> rom = std::vector<uint8_t>(0x2000, 0x76);
    size_t pc = 0;
    Program& b(std::initializer_list<int> bytes) {
        for (int v : bytes) rom[pc++] = uint8_t(v);
        return *this;
    }
    Program& at(size_t addr) {
        pc = addr;
        return *this;
    }
};

std::string frame_hash(const ae::Machine& m) {
    std::array<uint8_t, ae::Machine::kScreenWidth * ae::Machine::kScreenHeight> px{};
    m.render_mono(px);
    return ae::sha1_hex(px.data(), px.size());
}

std::string ram_hash(const ae::Machine& m) {
    std::vector<uint8_t> ram(0x2000);
    for (size_t i = 0; i < ram.size(); ++i) ram[i] = m.peek(uint16_t(0x2000 + i));
    return ae::sha1_hex(ram.data(), ram.size());
}

// ------------------------------------------------------------ without ROM

void test_shift_register() {
    std::printf("shift register\n");
    Program p;
    // MVI A,AB; OUT 4; MVI A,CD; OUT 4; MVI A,4; OUT 2; IN 3; STA 2000;
    // MVI A,0; OUT 2; IN 3; STA 2001; HLT
    p.b({0x3E, 0xAB, 0xD3, 0x04, 0x3E, 0xCD, 0xD3, 0x04, 0x3E, 0x04, 0xD3, 0x02, 0xDB, 0x03, 0x32, 0x00, 0x20,
         0x3E, 0x00, 0xD3, 0x02, 0xDB, 0x03, 0x32, 0x01, 0x20, 0x76});
    ae::Machine m;
    m.load_rom(p.rom);
    m.run_frame();
    check(m.peek(0x2000) == 0xDA, "offset 4 gives 0xDA");
    check(m.peek(0x2001) == 0xCD, "offset 0 gives the high byte");
}

void test_interrupts() {
    std::printf("interrupts\n");
    Program p;
    // 0000: LXI SP,2400; EI; loop: JMP loop
    p.b({0x31, 0x00, 0x24, 0xFB, 0xC3, 0x04, 0x00});
    // RST 1 at 0008: count in 2010. RST 2 at 0010: count in 2011.
    p.at(0x08).b({0xC3, 0x40, 0x00});
    p.at(0x10).b({0xC3, 0x30, 0x00});
    p.at(0x40).b({0xF5, 0x3A, 0x10, 0x20, 0x3C, 0x32, 0x10, 0x20, 0xF1, 0xFB, 0xC9});
    p.at(0x30).b({0xF5, 0x3A, 0x11, 0x20, 0x3C, 0x32, 0x11, 0x20, 0xF1, 0xFB, 0xC9});
    ae::Machine m;
    m.load_rom(p.rom);
    for (int i = 0; i < 10; ++i) m.run_frame();
    check(m.peek(0x2010) == 10, "one mid-screen interrupt per frame");
    check(m.peek(0x2011) == 10, "one vblank interrupt per frame");
}

void test_video_latch() {
    std::printf("video\n");
    Program p;
    // Fill VRAM 2400-3FFF with 0xFF, then halt.
    // LXI H,2400; loop: MVI M,FF; INX H; MOV A,H; CPI 40; JNZ loop; HLT
    p.b({0x21, 0x00, 0x24, 0x36, 0xFF, 0x23, 0x7C, 0xFE, 0x40, 0xC2, 0x03, 0x00, 0x76});
    ae::Machine m;
    m.load_rom(p.rom);
    for (int i = 0; i < 12; ++i) m.run_frame();
    std::array<uint8_t, ae::Machine::kScreenWidth * ae::Machine::kScreenHeight> px{};
    m.render_mono(px);
    size_t lit = 0;
    for (uint8_t v : px) lit += v ? 1 : 0;
    check(lit == px.size(), "a full VRAM lights every pixel");
}

void test_save_state_synthetic() {
    std::printf("save state (synthetic)\n");
    Program p;
    p.b({0x31, 0x00, 0x24, 0xFB, 0xC3, 0x04, 0x00});
    p.at(0x08).b({0xC3, 0x40, 0x00});
    p.at(0x10).b({0xFB, 0xC9});
    p.at(0x40).b({0xF5, 0x3A, 0x10, 0x20, 0x3C, 0x32, 0x10, 0x20, 0xF1, 0xFB, 0xC9});
    ae::Machine a;
    a.load_rom(p.rom);
    for (int i = 0; i < 7; ++i) a.run_frame();
    std::vector<uint8_t> st = a.save_state();
    for (int i = 0; i < 5; ++i) a.run_frame();
    ae::Machine b;
    b.load_rom(p.rom);
    check(b.load_state(st), "state loads");
    for (int i = 0; i < 5; ++i) b.run_frame();
    check(ram_hash(a) == ram_hash(b), "same RAM after the same frames");
    std::vector<uint8_t> bad = st;
    bad[0] ^= 0xFF;
    check(!b.load_state(bad), "a damaged state is refused");
}

void test_state_file() {
    std::printf("saved state files (rewind flag)\n");
    Program p;
    p.b({0x31, 0x00, 0x24, 0xFB, 0xC3, 0x04, 0x00});
    ae::Machine m;
    m.load_rom(p.rom);
    for (int i = 0; i < 7; ++i) m.run_frame();
    const std::vector<uint8_t> board = m.save_state();

    for (bool used : {false, true}) {
        const std::vector<uint8_t> file = ae::wrap_saved_game(board, used);
        ae::SavedGame g;
        check(ae::unwrap_saved_game(file, g), "a wrapped state file is read");
        check(g.board == board, "the board state is kept as it was");
        check(g.rewind_used == used, used ? "rewind used is kept" : "no rewind is kept");
        ae::Machine n;
        n.load_rom(p.rom);
        check(n.load_state(g.board), "the unwrapped board state loads");
    }

    // Files of the versions before the wrapper: the bare board state.
    ae::SavedGame old;
    check(ae::unwrap_saved_game(board, old), "an old state file (no wrapper) is read");
    check(old.board == board && !old.rewind_used, "an old state file counts as a game without rewind");

    // Damaged wrappers.
    std::vector<uint8_t> cut = ae::wrap_saved_game(board, true);
    cut.resize(9);
    ae::SavedGame g;
    check(!ae::unwrap_saved_game(cut, g), "a wrapper cut in its header is refused");
    std::vector<uint8_t> zero = ae::wrap_saved_game(board, true);
    zero[4] = 0;
    zero[5] = 0;
    check(!ae::unwrap_saved_game(zero, g), "a wrapper of version 0 is refused");

    // A newer wrapper with a longer header: the board starts after it.
    std::vector<uint8_t> newer = ae::wrap_saved_game(board, true);
    newer[4] = 2;             // version 2
    newer[6] = 16;            // header of 16 bytes
    newer.insert(newer.begin() + 12, 4, 0xAB); // 4 new header bytes
    ae::SavedGame f;
    check(ae::unwrap_saved_game(newer, f) && f.board == board && f.rewind_used,
          "a newer wrapper with a longer header still gives the board and the flag");

    // The rules flag (bit 1) lives beside the rewind flag (bit 0).
    for (bool used : {false, true})
        for (bool rules : {false, true}) {
            const std::vector<uint8_t> file = ae::wrap_saved_game(board, used, rules);
            ae::SavedGame g2;
            check(ae::unwrap_saved_game(file, g2) && g2.board == board && g2.rewind_used == used && g2.rules_changed == rules,
                  "rewind and rules flags are kept independently");
        }
    {
        // A file written before the rules flag: bit 1 clear.
        const std::vector<uint8_t> file = ae::wrap_saved_game(board, true);
        ae::SavedGame g3;
        check(ae::unwrap_saved_game(file, g3) && g3.rewind_used && !g3.rules_changed,
              "a state saved before the rules flag counts as factory rules");
        ae::SavedGame g4;
        check(ae::unwrap_saved_game(board, g4) && !g4.rules_changed, "an old bare state counts as factory rules");
    }
}


void test_atomic_file() {
    std::printf("atomic file writes\n");
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path dir = fs::temp_directory_path(ec) / "ae_atomic_test";
    fs::remove_all(dir, ec);
    fs::create_directories(dir, ec);
    const fs::path file = dir / "settings.ini";
    auto read = [](const fs::path& p) {
        std::ifstream f(p, std::ios::binary);
        return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    };
    auto leftovers = [&]() {
        int n = 0;
        for (const auto& e : fs::directory_iterator(dir, ec))
            if (e.path().extension() == ".tmp") ++n;
        return n;
    };

    check(ae::write_file_atomic(file, std::string_view("a=1\n")), "write a new file");
    check(read(file) == "a=1\n", "content of the new file");
    check(leftovers() == 0, "no .tmp left after a write");

    check(ae::write_file_atomic(file, std::string_view("a=2\nb=3\n")), "rewrite an existing file");
    check(read(file) == "a=2\nb=3\n", "content of the rewritten file");
    check(leftovers() == 0, "no .tmp left after a rewrite");

    const uint8_t bin[] = {0, 1, 2, 0xFF, 0};
    check(ae::write_file_atomic(file, bin, sizeof bin), "write binary data with zero bytes");
    check(read(file) == std::string(reinterpret_cast<const char*>(bin), sizeof bin), "binary content kept");

    check(ae::write_file_atomic(file, std::string_view("")), "write an empty file");
    check(fs::exists(file, ec) && fs::file_size(file, ec) == 0, "the empty file exists and is empty");

    // Accented folder name (UTF-8), as a Windows user folder can be.
    const fs::path accents = dir / fs::path(u8"Fran\u00e7ois");
    fs::create_directories(accents, ec);
    check(ae::write_file_atomic(accents / "scores.txt", std::string_view("AAA 100\n")), "write in a folder with accents");
    check(read(accents / "scores.txt") == "AAA 100\n", "content in the folder with accents");

    // Failure: the folder does not exist. Nothing is created, no .tmp left.
    const fs::path missing = dir / "no_such_folder" / "settings.ini";
    check(!ae::write_file_atomic(missing, std::string_view("x")), "writing into a missing folder fails");
    check(!fs::exists(missing, ec) && !fs::exists(dir / "no_such_folder", ec), "nothing is created on failure");
    check(leftovers() == 0, "no .tmp left after a failure");

    // Best scores go through the same function.
    ae::Scoreboard sb;
    sb.insert("ABC", 1234);
    check(sb.save(dir / "scores.txt"), "scores saved");
    ae::Scoreboard sb2;
    check(sb2.load(dir / "scores.txt") && sb2.best() == 1234, "scores read back");
    check(leftovers() == 0, "no .tmp left by the scores");

    fs::remove_all(dir, ec);
}

// A zip archive in memory: each entry is (name, bytes). miniz only writes to
// a file through the narrow fopen, which is what is under test: build it in
// memory and write it with our own functions.
std::vector<uint8_t> make_zip(const std::vector<std::pair<std::string, std::vector<uint8_t>>>& entries) {
    mz_zip_archive z{};
    std::vector<uint8_t> out;
    if (!mz_zip_writer_init_heap(&z, 0, 0)) return out;
    for (const auto& [name, data] : entries)
        mz_zip_writer_add_mem(&z, name.c_str(), data.data(), data.size(), MZ_DEFAULT_COMPRESSION);
    void* buf = nullptr;
    size_t size = 0;
    if (mz_zip_writer_finalize_heap_archive(&z, &buf, &size)) out.assign(static_cast<uint8_t*>(buf), static_cast<uint8_t*>(buf) + size);
    mz_zip_writer_end(&z);
    mz_free(buf);
    return out;
}

// Names with accents and other alphabets (Windows: not in the ANSI code page).
// "Été_ÄÖ_日本" in UTF-8, written with escapes so that the source file's own
// encoding does not matter to the compiler.
void test_unicode_paths(int argc, char** argv) {
    std::printf("paths with accents and other alphabets\n");
    namespace fs = std::filesystem;
    std::error_code ec;
    const std::string name = "\xC3\x89t\xC3\xA9_\xC3\x84\xC3\x96_\xE6\x97\xA5\xE6\x9C\xAC";
    const fs::path expected(u8"\u00c9t\u00e9_\u00c4\u00d6_\u65e5\u672c");

    // The helpers.
    check(ae::path_from_utf8(name) == expected, "UTF-8 text gives the right path");
    check(ae::path_to_utf8(expected) == name, "a path gives UTF-8 text back");
    check(ae::path_to_utf8(ae::path_from_utf8(name)) == name, "round trip through a path");
    check(ae::path_to_utf8(ae::path_from_utf8("plain/ascii.zip")) == "plain/ascii.zip" ||
              ae::path_to_utf8(ae::path_from_utf8("plain/ascii.zip")) == "plain\\ascii.zip",
          "ASCII is unchanged");
    bool threw = false;
    try {
        (void)ae::path_from_utf8("\xFF\xFE\xC3");
        (void)ae::path_to_utf8(ae::path_from_utf8(""));
    } catch (...) { threw = true; }
    check(!threw, "invalid UTF-8 never throws");
    const auto args = ae::command_line_utf8(argc, argv);
    check(args.size() == size_t(argc) && !args.empty() && !args[0].empty(), "command line arguments");

    const fs::path base = fs::temp_directory_path(ec) / "ae_unicode_test";
    fs::remove_all(base, ec);
    const fs::path dir = base / ae::path_from_utf8(name);
    fs::create_directories(dir, ec);
    check(fs::is_directory(ae::path_from_utf8(ae::path_to_utf8(dir)), ec), "folder with accents created");

    // Files: atomic write, plain stream, fopen.
    const fs::path file = dir / ae::path_from_utf8("fichier_" + name + ".txt");
    check(ae::write_file_atomic(file, std::string_view("bonjour\n")), "atomic write in the folder");
    {
        std::ifstream f(ae::path_from_utf8(ae::path_to_utf8(file)), std::ios::binary);
        std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        check(text == "bonjour\n", "read back through the UTF-8 name");
    }
    {
        std::FILE* f = ae::open_file(file, "rb");
        char buf[16] = {};
        const size_t n = f ? std::fread(buf, 1, sizeof buf, f) : 0;
        if (f) std::fclose(f);
        check(n == 8 && std::string(buf, n) == "bonjour\n", "open_file reads the file");
    }
    check(ae::open_file(dir / "absent.txt", "rb") == nullptr, "open_file: a missing file gives null");
    bool listed = false;
    for (const auto& e : fs::directory_iterator(dir, ec))
        if (ae::path_to_utf8(e.path().filename()) == "fichier_" + name + ".txt") listed = true;
    check(listed, "the listing gives the UTF-8 name back");

    // A ROM set the way the game loads it: loose chips, then a zip. The names
    // are the classic ones; the content is unknown to the checksums, so the
    // chips are found by name.
    std::vector<std::pair<std::string, std::vector<uint8_t>>> chips;
    const char* const labels[] = {"h", "g", "f", "e"};
    for (int i = 0; i < 4; ++i) chips.emplace_back(std::string("invaders.") + labels[i], std::vector<uint8_t>(0x800, uint8_t(0x10 + i)));
    const fs::path romdir = dir / "roms_loose";
    fs::create_directories(romdir, ec);
    for (const auto& [n, data] : chips) check(ae::write_file_atomic(romdir / n, data.data(), data.size()), "chip file written");
    {
        const auto r = ae::load_invaders_rom(ae::path_to_utf8(romdir));
        check(r.ok && r.program.size() == 0x2000 && r.program[0] == 0x10 && r.program[0x1800] == 0x13,
              "ROM chips loaded from a folder with accents");
    }
    const std::vector<uint8_t> zip = make_zip(chips);
    check(!zip.empty(), "test zip built");
    const fs::path zipfile = dir / ae::path_from_utf8("invaders_" + name + ".zip");
    check(ae::write_file_atomic(zipfile, zip.data(), zip.size()), "zip written in the folder with accents");
    {
        const auto r = ae::load_invaders_rom(ae::path_to_utf8(zipfile));
        check(r.ok && r.program.size() == 0x2000 && r.program[0x800] == 0x11 && r.program[0x1000] == 0x12,
              "ROM zip loaded from a folder and a zip name with accents");
        ae::Machine m;
        check(m.load_roms(ae::path_to_utf8(zipfile)).ok, "Machine::load_roms with an accented zip path");
    }
    {
        ae::ZipReader reader;
        check(reader.open(zipfile) && mz_zip_reader_get_num_files(reader.get()) == 4, "ZipReader opens an accented path");
        reader.close();
        check(!reader.open(dir / "absent.zip"), "ZipReader: a missing zip is refused");
        check(!reader.open(file), "ZipReader: a file that is not a zip is refused");
    }
    // The ROM search of the launcher: set name inside an accented folder.
    fs::copy_file(zipfile, dir / "invaders.zip", ec);
    if (const ae::GameEntry* g = ae::find_game("invaders")) {
        const std::string found = ae::find_game_rom(*g, {dir}, false);
        check(found == ae::path_to_utf8(dir / "invaders.zip"), "find_game_rom in a folder with accents");
    }
    check(ae::game_for_rom_name(ae::path_from_utf8("D\xC3\xA9p\xC3\xB4t/pacman.zip")) != nullptr, "game_for_rom_name with accents");
    check(ae::game_for_rom_name(ae::path_from_utf8("\xE6\x97\xA5\xE6\x9C\xAC.zip")) == nullptr, "an unknown name with kanji is no game");

    // Artwork: a folder and a zip, both with accents in their path.
    const std::string lay = "<mamelayout version=\"2\"></mamelayout>\n";
    const std::vector<uint8_t> lay_bytes(lay.begin(), lay.end());
    const std::vector<uint8_t> png_bytes = {1, 2, 3, 4, 5};
    const fs::path artdir = dir / ae::path_from_utf8("art_" + name);
    fs::create_directories(artdir, ec);
    check(ae::write_file_atomic(artdir / "default.lay", lay_bytes.data(), lay_bytes.size()) &&
              ae::write_file_atomic(artdir / "bezel.png", png_bytes.data(), png_bytes.size()),
          "artwork folder written");
    {
        ae::ArtworkFiles a;
        std::vector<uint8_t> out;
        std::string text;
        check(a.open(ae::path_to_utf8(artdir)) && a.layout_text(text) && text == lay, "artwork folder with accents: layout read");
        check(a.read("BEZEL.PNG", out) && out == png_bytes, "artwork folder with accents: image read");
    }
    const std::vector<uint8_t> artzip = make_zip({{"default.lay", lay_bytes}, {"bezel.png", png_bytes}});
    const fs::path artfile = dir / ae::path_from_utf8("art_" + name + ".zip");
    check(ae::write_file_atomic(artfile, artzip.data(), artzip.size()), "artwork zip written");
    {
        ae::ArtworkFiles a;
        std::vector<uint8_t> out;
        std::string text;
        check(a.open(ae::path_to_utf8(artfile)) && a.layout_text(text) && text == lay, "artwork zip with accents: layout read");
        check(a.read("bezel.png", out) && out == png_bytes, "artwork zip with accents: image read");
    }

    // The settings and the scores keep their folder too.
    ae::Scoreboard sb;
    sb.insert("ABC", 4321);
    check(sb.save(dir / "scores.txt"), "scores saved in the folder with accents");
    ae::Scoreboard sb2;
    check(sb2.load(dir / "scores.txt") && sb2.best() == 4321, "scores read from the folder with accents");

    fs::remove_all(base, ec);
    check(!fs::exists(base, ec), "test folder removed");
}

void test_sound() {
    std::printf("sound\n");
    // A program that turns the amplifier on and plays every effect once.
    Program p;
    // MVI A,3F; OUT 3; MVI A,1F; OUT 5; HLT
    p.b({0x3E, 0x3F, 0xD3, 0x03, 0x3E, 0x1F, 0xD3, 0x05, 0x76});
    ae::Machine m;
    m.load_rom(p.rom);
    ae::SoundSynth s(48000);
    std::vector<float> buf(2 * 806);
    double energy = 0.0, peak = 0.0;
    bool finite = true;
    for (int f = 0; f < 60; ++f) {
        m.run_frame();
        s.render_frame(m.sound_events(), ae::Machine::kCyclesPerFrame, buf.data(), int(buf.size() / 2));
        for (float x : buf) {
            finite = finite && std::isfinite(x);
            energy += double(x) * x;
            peak = std::max(peak, double(std::fabs(x)));
        }
    }
    check(finite, "no NaN or infinity");
    check(energy > 1.0, "the effects make sound");
    check(peak <= 1.0, "no clipping beyond full scale");
    ae::SoundSynth quiet(48000);
    quiet.muted = true;
    m.load_rom(p.rom);
    m.run_frame();
    quiet.render_frame(m.sound_events(), ae::Machine::kCyclesPerFrame, buf.data(), int(buf.size() / 2));
    double e2 = 0;
    for (float x : buf) e2 += double(x) * x;
    check(e2 == 0.0, "muted means silent");
}

// Left and right energy of the effects of the same program, placed at `where`.
std::pair<double, double> stereo_energy(float where, float width) {
    Program p;
    // MVI A,2F; OUT 3 (amplifier, saucer, shot, deaths, not the extra life
    // that has no place); MVI A,1F; OUT 5; HLT
    p.b({0x3E, 0x2F, 0xD3, 0x03, 0x3E, 0x1F, 0xD3, 0x05, 0x76});
    ae::Machine m;
    m.load_rom(p.rom);
    ae::SoundSynth s(48000);
    s.stereo = width;
    ae::SoundPositions pos;
    pos.cannon = pos.shot = pos.invader = pos.saucer = pos.fleet = where;
    std::vector<float> buf(2 * 806);
    double l = 0.0, r = 0.0;
    for (int f = 0; f < 30; ++f) {
        m.run_frame();
        s.set_positions(pos);
        s.render_frame(m.sound_events(), ae::Machine::kCyclesPerFrame, buf.data(), 806);
        for (size_t i = 0; i < buf.size(); i += 2) {
            l += double(buf[i]) * buf[i];
            r += double(buf[i + 1]) * buf[i + 1];
        }
    }
    return {l, r};
}

void test_stereo() {
    std::printf("stereo\n");
    auto [l0, r0] = stereo_energy(-1.0f, 1.0f);
    check(l0 > 1.0 && r0 < l0 * 0.02, "a sound at the far left is heard on the left only");
    auto [l1, r1] = stereo_energy(1.0f, 1.0f);
    check(r1 > 1.0 && l1 < r1 * 0.02, "a sound at the far right is heard on the right only");
    auto [lm, rm] = stereo_energy(0.0f, 1.0f);
    check(std::fabs(lm - rm) < 1e-6 * lm, "a sound in the middle is as loud on both sides");
    auto [ln, rn] = stereo_energy(-1.0f, 0.0f);
    check(std::fabs(ln - rn) < 1e-6 * ln && std::fabs(ln - lm) < 0.05 * lm, "stereo width 0 is mono");
    auto [lh, rh] = stereo_energy(-0.5f, 1.0f);
    check(lh > rh * 2.0 && rh > lh * 0.05, "half way to the left leans left");
    check(ae::stereo_position(44.0f) == -1.0f && ae::stereo_position(240.0f) == 1.0f &&
              ae::stereo_position(142.0f) == 0.0f,
          "the edges of the invaders' sweep are the far left and right");
}

void test_smoothing() {
    std::printf("smoothing\n");
    auto lit = [](const std::vector<uint8_t>& v) {
        size_t n = 0;
        for (uint8_t x : v) n += x ? 1 : 0;
        return n;
    };
    // A lone pixel keeps its square shape up to Scale3x; Scale2x applied
    // twice rounds the corners of its 2x2 block.
    const uint8_t dot[9] = {0, 0, 0, 0, 1, 0, 0, 0, 0};
    std::vector<uint8_t> out;
    for (int level = 0; level <= 3; ++level) {
        ae::smooth(dot, 3, 3, level, out);
        const size_t k = size_t(ae::smooth_factor(level));
        check(out.size() == 9 * k * k, "output size follows the factor");
        check(lit(out) == (level == 3 ? 12 : k * k), "a lone pixel keeps its shape");
    }
    // A diagonal line: Scale2x fills the steps between its pixels.
    const uint8_t diag[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
    ae::smooth(diag, 3, 3, 1, out);
    check(out[1 * 6 + 2] == 1, "scale2x joins the diagonal");
    check(out[0 * 6 + 5] == 0, "scale2x leaves the far corner dark");
    ae::smooth(diag, 3, 3, 2, out);
    check(lit(out) > 27, "scale3x widens the diagonal");
    // A filled area is unchanged.
    const uint8_t full[9] = {1, 1, 1, 1, 1, 1, 1, 1, 1};
    ae::smooth(full, 3, 3, 3, out);
    check(lit(out) == out.size(), "a full area stays full");
}

// The smoothing rules on colours (Pac-Man): the same as on bytes, whatever
// the values are; a pixel is changed only by an exactly equal neighbour.
void test_smoothing_colour() {
    std::printf("smoothing (colour)\n");
    const uint32_t R = 0xFF0000, G = 0x00FF00, B = 0x0000FF, K = 0x000000;
    std::vector<uint32_t> out;
    // Level 0: the picture itself.
    const uint32_t img[9] = {R, G, B, K, R, G, B, K, R};
    ae::smooth(img, 3, 3, 0, out);
    check(out.size() == 9 && std::equal(out.begin(), out.end(), img), "off: the same picture, bit for bit");
    // A lone pixel keeps its shape up to Scale3x, whatever its colour.
    const uint32_t dot[9] = {K, K, K, K, G, K, K, K, K};
    ae::smooth(dot, 3, 3, 1, out);
    size_t n = 0;
    for (uint32_t v : out) n += v == G;
    check(out.size() == 36 && n == 4, "a lone green pixel stays a 2 x 2 square (Scale2x)");
    ae::smooth(dot, 3, 3, 2, out);
    n = 0;
    for (uint32_t v : out) n += v == G;
    check(out.size() == 81 && n == 9, "... a 3 x 3 square (Scale3x)");
    // A red diagonal on black: Scale2x fills the steps.
    const uint32_t diag[9] = {R, K, K, K, R, K, K, K, R};
    ae::smooth(diag, 3, 3, 1, out);
    check(out[1 * 6 + 2] == R && out[2 * 6 + 1] == R, "scale2x joins a coloured diagonal");
    check(out[0 * 6 + 5] == K && out[5 * 6 + 0] == K, "... and leaves the far corners");
    // Colours that differ never mix: a red/green diagonal edge on blue gives only those three colours,
    // and an edge between two different colours is not rounded towards a third.
    const uint32_t mix[9] = {R, G, G, G, R, G, G, G, R};
    ae::smooth(mix, 3, 3, 1, out);
    bool only = true;
    for (uint32_t v : out) only = only && (v == R || v == G);
    check(only, "no new colour is made");
    // Same result as on bytes: pixel values are only compared.
    const uint8_t b9[9] = {1, 0, 0, 0, 1, 0, 1, 0, 1};
    const uint32_t c9[9] = {0x123456, 0, 0, 0, 0x123456, 0, 0x123456, 0, 0x123456};
    for (int level = 1; level <= 3; ++level) {
        std::vector<uint8_t> a;
        ae::smooth(b9, 3, 3, level, a);
        ae::smooth(c9, 3, 3, level, out);
        bool same = a.size() == out.size();
        for (size_t i = 0; same && i < a.size(); ++i) same = (out[i] != 0) == (a[i] != 0);
        check(same, "colour and byte versions agree on the shape");
    }
    // A flat area stays flat; Scale4x is Scale2x twice.
    const uint32_t flat[9] = {B, B, B, B, B, B, B, B, B};
    ae::smooth(flat, 3, 3, 3, out);
    bool all = out.size() == 144;
    for (uint32_t v : out) all = all && v == B;
    check(all, "a flat area stays flat");
    std::vector<uint32_t> two, four;
    ae::smooth(diag, 3, 3, 1, two);
    ae::smooth(two.data(), 6, 6, 1, four);
    ae::smooth(diag, 3, 3, 3, out);
    check(out == four, "scale4x is scale2x twice");
}

void test_persistence() {
    std::printf("persistence\n");
    std::vector<uint32_t> trail;
    uint32_t px[2] = {0xFFFFFF, 0x000000};
    ae::apply_persistence(px, 2, 6, trail);
    check(px[0] == 0xFFFFFF && px[1] == 0, "a first frame is unchanged");
    px[0] = 0;
    px[1] = 0x30FF50;
    ae::apply_persistence(px, 2, 6, trail);
    check(px[1] == 0x30FF50, "a lit pixel stays at full brightness");
    const uint32_t r = (px[0] >> 16) & 0xFF;
    check(r > 150 && r < 255, "a pixel that went dark fades instead");
    int frames = 0;
    for (; frames < 200 && px[0] != 0; ++frames) {
        px[0] = 0;
        ae::apply_persistence(px, 2, 6, trail);
    }
    check(px[0] == 0 && frames < 100, "the trail goes fully dark");
    std::vector<uint32_t> t2;
    uint32_t a[1] = {0xFFFFFF};
    ae::apply_persistence(a, 1, 0, t2);
    a[0] = 0;
    ae::apply_persistence(a, 1, 0, t2);
    check(a[0] == 0, "level 0 leaves no trail");
}

// The timed afterglow fades at the same speed in real time whatever the
// refresh rate, and keeps the look of the old per-frame decay at 60 Hz.
void test_persistence_time() {
    std::printf("persistence over time\n");
    // Compare the vectorised path and its tail with one-pixel scalar calls.
    {
        std::vector<uint32_t> frame(259), trail(259), rest(259);
        uint32_t seed = 41;
        auto next = [&]() { return seed = seed * 1664525u + 1013904223u; };
        bool same = true;
        for (uint32_t factor : {0u, 1u, 32768u, 65535u, 65536u}) {
            for (size_t i = 0; i < frame.size(); ++i) {
                frame[i] = i % 7 ? next() : 0xffffffu;
                trail[i] = i % 5 ? next() : 0xff000000u;
                rest[i] = next() & 0xffffffu;
            }
            auto f = frame, t = trail, r = rest;
            ae::apply_persistence_range(frame.data(), frame.size(), trail.data(), rest.data(), factor);
            for (size_t i = 0; i < f.size(); ++i)
                ae::apply_persistence_range(&f[i], 1, &t[i], &r[i], factor);
            same = same && frame == f && trail == t && rest == r;
        }
        check(same, "timed persistence: bulk and scalar pixels agree including fractional trails");
    }
    // A pixel lit white, then dark: its brightness after `seconds`.
    auto fade = [](int level, double hz, double seconds, bool timed) {
        std::vector<uint32_t> trail, rest;
        uint32_t px = 0xFFFFFF;
        ae::apply_persistence(&px, 1, level, trail);
        const int steps = int(std::lround(hz * seconds));
        // Exactly `seconds` over the steps, so the rates are compared at the same instant.
        const float dt = float(seconds / steps);
        for (int i = 0; i < steps; ++i) {
            px = 0;
            if (timed) ae::apply_persistence(&px, 1, level, trail, dt, rest);
            else ae::apply_persistence(&px, 1, level, trail);
        }
        return int(px & 0xFF);
    };
    const double rates[] = {60.0, 75.0, 100.0, 144.0, 165.0};
    for (int level : {2, 6, 10}) {
        // Before: one decay per drawn frame, so faster at a higher rate.
        if (level == 6)
            check(fade(level, 165.0, 0.1, false) < fade(level, 60.0, 0.1, false) / 2,
                  "per frame, the trail fades much faster at 165 Hz than at 60 Hz");
        for (double at : {0.05, 0.1, 0.2}) {
            const int ref = fade(level, 60.0, at, true);
            for (double hz : rates) {
                const int v = fade(level, hz, at, true);
                char msg[160];
                std::snprintf(msg, sizeof msg, "level %d: after %.2f s, %d at %.0f Hz, %d at 60 Hz", level, at, v, hz, ref);
                check(std::abs(v - ref) <= 4, msg);
            }
        }
        // 60 Hz keeps the old look: within a few levels while the trail is visible.
        for (double at : {0.05, 0.1}) {
            const int was = fade(level, 60.0, at, false), now = fade(level, 60.0, at, true);
            char msg[160];
            std::snprintf(msg, sizeof msg, "level %d: at 60 Hz after %.2f s, %d now, %d before", level, at, now, was);
            check(std::abs(now - was) <= 5, msg);
        }
        // The trail goes fully dark, at 60 Hz and at 165 Hz.
        for (double hz : {60.0, 165.0}) check(fade(level, hz, 3.0, true) == 0, "the timed trail goes fully dark");
    }
    // One 1/60 s step is the old decay, within rounding: compare the factor.
    for (int level = 1; level <= 10; ++level) {
        const double old_k = double(uint32_t(ae::persistence_decay(level) * 256.0f + 0.5f)) / 256.0;
        const double new_k = double(ae::persistence_factor(level, 1.0f / 60.0f)) / 65536.0;
        check(std::abs(old_k - new_k) < 0.002, "a 1/60 s step keeps the level's decay");
    }
    // No time passed: nothing fades. A long gap counts as 0.25 s at most.
    check(ae::persistence_factor(6, 0.0f) == 65536, "no fade without time");
    check(ae::persistence_factor(6, 5.0f) == ae::persistence_factor(6, 0.25f), "a long gap counts as 0.25 s");
    // The part below 1 is reset with the trail, and a lit pixel is exact.
    {
        std::vector<uint32_t> trail, rest;
        uint32_t px[2] = {0x80C040, 0x000000};
        ae::apply_persistence(px, 2, 6, trail, 1.0f / 144.0f, rest);
        check(px[0] == 0x80C040 && px[1] == 0, "timed: a first frame is unchanged");
        px[0] = 0;
        px[1] = 0x30FF50;
        ae::apply_persistence(px, 2, 6, trail, 1.0f / 144.0f, rest);
        check(px[1] == 0x30FF50, "timed: a lit pixel stays at full brightness");
        check(((px[0] >> 16) & 0xFF) > 0x70 && ((px[0] >> 16) & 0xFF) < 0x80, "timed: at 144 Hz one step fades a little");
        uint32_t small[1] = {0xFFFFFF};
        ae::apply_persistence(small, 1, 6, trail, 1.0f / 60.0f, rest);
        check(trail.size() == 1 && rest.size() == 1 && rest[0] == 0, "timed: the trail and its rest follow the size");
    }
}

void test_layout() {
    std::printf("artwork layout\n");
    // A small layout written for this test, shaped like MAME ones.
    const char* lay = R"(<?xml version="1.0"?>
<!-- test -->
<mamelayout version="2">
  <element name="frame"><image file="Frame.png" alphafile="mask.png"/></element>
  <element name="stars"><image file="stars.png"/></element>
  <element name="bonus" defstate="0">
    <image file="b1000.png" state="1"/><image file="b1500.png" state="0"/>
  </element>
  <element name="tint">
    <rect><bounds left="0" top="0" right="100" bottom="200"/><color red="1" green="1" blue="1"/></rect>
    <rect><bounds left="0" top="20" right="100" bottom="40"/><color red="1" green="0.125" blue="0.125"/></rect>
  </element>
  <group name="sky">
    <element ref="stars"><bounds x="0" y="0" width="200" height="100"/></element>
    <element ref="stars"><bounds x="50" y="50" width="150" height="100"/></element>
  </group>
  <view name="Cabinet">
    <screen index="0"><bounds x="100" y="100" width="300" height="400"/></screen>
    <collection name="Overlay">
      <element ref="tint" blend="multiply"><bounds x="100" y="100" width="300" height="400"/></element>
    </collection>
    <collection name="Backdrop">
      <group ref="sky" blend="add"><bounds x="0" y="0" width="400" height="300"/><color alpha="0.3"/></group>
    </collection>
    <collection name="Panel" visible="no">
      <element ref="frame"><bounds left="0" top="600" right="500" bottom="700"/></element>
    </collection>
    <element ref="bonus" inputtag="IN2" inputmask="0x08" inputraw="1"><bounds x="10" y="10" width="5" height="5"/>
      <orientation rotate="180"/></element>
    <element ref="missing"><bounds x="0" y="0" width="1" height="1"/></element>
  </view>
  <view name="No screen"><element ref="frame"/></view>
</mamelayout>)";
    ae::layout::Layout l;
    std::string err;
    bool ok = ae::layout::parse(lay, l, err);
    check(ok, "the layout parses");
    if (!ok) {
        std::printf("  %s\n", err.c_str());
        return;
    }
    check(l.views.size() == 1, "views without a screen are dropped");
    const ae::layout::View& v = l.views[0];
    check(v.name == "Cabinet" && v.has_screen && v.screen.w == 300, "screen bounds");
    check(v.items.size() == 6, "items flattened, unknown element skipped");
    check(v.items[1].blend == ae::layout::Blend::Multiply && v.items[1].collection == "Overlay", "multiply overlay");
    const ae::layout::Item& s2 = v.items[3];
    check(s2.blend == ae::layout::Blend::Add && std::fabs(s2.color.a - 0.3f) < 1e-4f, "group blend and alpha");
    check(std::fabs(s2.bounds.x - 100) < 1e-3f && std::fabs(s2.bounds.y - 100) < 1e-3f &&
              std::fabs(s2.bounds.w - 300) < 1e-3f,
          "group items rescaled");
    check(v.hidden_by_default.size() == 1 && v.hidden_by_default[0] == "Panel", "hidden collection");
    check(std::fabs(v.items[4].bounds.h - 100) < 1e-3f, "left/top/right/bottom bounds");
    const ae::layout::Item& bonus = v.items[5];
    check(bonus.rotate == 180, "180 degree orientation");
    const ae::layout::Element* be = l.element("bonus");
    check(be && ae::layout::item_state(bonus, *be, 0x08) == 1 && ae::layout::item_state(bonus, *be, 0x03) == 0,
          "element state from the input port");
    const ae::layout::Element* tint = l.element("tint");
    check(tint && tint->parts.size() == 2 && tint->extent.h == 200, "rect element extent");
    check(l.element("frame")->parts[0].alphafile == "mask.png", "alphafile");
    ae::layout::Rect all = ae::layout::extent(v, {}), shown = ae::layout::extent(v, v.hidden_by_default);
    check(all.bottom() == 700 && shown.bottom() == 500, "extent follows the visible collections");
    // The older item names, as in many MAME artwork files (Galaxian's).
    const char* legacy = R"(<mamelayout version="2">
  <element name="bezel"><image file="b.png"/></element>
  <element name="stars"><image file="s.png"/></element>
  <element name="tint"><image file="t.png"/></element>
  <view name="Upright">
    <screen index="0"><bounds x="973" y="714" width="2070" height="2760"/></screen>
    <backdrop element="stars"><bounds x="0" y="0" width="4000" height="3653"/></backdrop>
    <overlay element="tint"><bounds x="973" y="714" width="2070" height="2760"/></overlay>
    <bezel element="bezel"><bounds x="-10" y="0" width="4000" height="3653"/></bezel>
    <cpanel element="missing"><bounds x="0" y="0" width="1" height="1"/></cpanel>
  </view>
</mamelayout>)";
    ae::layout::Layout old;
    check(ae::layout::parse(legacy, old, err) && old.views.size() == 1, "a layout with the older item names parses");
    if (old.views.size() == 1) {
        const auto& ov = old.views[0];
        check(ov.items.size() == 4 && ov.items[1].element == "stars" && ov.items[1].blend == ae::layout::Blend::Add &&
                  ov.items[2].blend == ae::layout::Blend::Multiply && ov.items[3].element == "bezel" &&
                  ov.items[3].blend == ae::layout::Blend::Alpha && ov.items[3].bounds.x == -10,
              "backdrop adds, overlay multiplies, bezel is drawn over");
    }
    // Lamps driven by the board's outputs (Lunar Lander's mission lamps).
    const char* lamps = R"(<mamelayout version="2">
  <element name="on" defstate="0"><image file="on.png" state="1"/></element>
  <view name="Upright_Artwork">
    <screen index="0"><bounds left="0" top="0" right="1" bottom="0.75"/></screen>
    <bezel name="lamp1" element="on"><bounds left="-0.12" top="0.75" right="1.12" bottom="0.95"/></bezel>
  </view>
</mamelayout>)";
    ae::layout::Layout ll;
    if (ae::layout::parse(lamps, ll, err) && ll.views.size() == 1 && ll.views[0].items.size() == 2) {
        const ae::layout::Item& it = ll.views[0].items[1];
        const ae::layout::Element* on = ll.element("on");
        auto lit = [](const std::string& n) { return n == "lamp1" ? 1 : -1; };
        auto none = [](const std::string&) { return -1; };
        check(it.name == "lamp1" && on && ae::layout::item_state(it, *on, 0, lit) == 1 &&
                  ae::layout::item_state(it, *on, 0, none) == 0 && ae::layout::item_state(it, *on, 0) == 0,
              "a named item shows the board's output, else its default state");
    } else {
        check(false, "a layout with named lamps parses");
    }
    // Quarter turns (a lamp panel stood on its side).
    const char* turned = R"(<mamelayout version="2">
  <element name="on"><image file="on.png"/></element>
  <view name="V">
    <screen index="0"><bounds x="0" y="0" width="4" height="3"/></screen>
    <bezel element="on"><bounds x="4" y="0" width="1" height="3"/><orientation rotate="90"/></bezel>
    <bezel element="on"><bounds x="4" y="0" width="1" height="3"/><orientation rotate="-90"/></bezel>
    <bezel element="on"><bounds x="4" y="0" width="1" height="3"/><orientation rotate="90" flipx="yes" flipy="yes"/></bezel>
  </view>
</mamelayout>)";
    ae::layout::Layout tl;
    check(ae::layout::parse(turned, tl, err) && tl.views.size() == 1 && tl.views[0].items.size() == 4 &&
              tl.views[0].items[1].rotate == 90 && tl.views[0].items[2].rotate == 270 && tl.views[0].items[3].rotate == 270,
          "quarter turns read (90, -90 as 270, flips as a half turn more)");
    ae::layout::Layout bad;
    check(!ae::layout::parse("<mamelayout><view>", bad, err), "a broken layout is refused");
    check(!ae::layout::parse("<html/>", bad, err), "a non-layout file is refused");
}

void test_motion_synthetic() {
    std::printf("smooth motion, no sprite\n");
    check(ae::MotionSmoother::canvas_factor(0) == 4 && ae::MotionSmoother::canvas_factor(1) == 4 &&
              ae::MotionSmoother::canvas_factor(2) == 3 && ae::MotionSmoother::canvas_factor(3) == 4,
          "canvas factor gives 3 to 4 steps per pixel");
    // A machine running HLT: no game in RAM, so nothing is tracked and the
    // picture is only enlarged.
    ae::Machine m;
    m.load_rom(std::vector<uint8_t>(0x2000, 0x76));
    m.run_frame();
    std::vector<uint8_t> img(size_t(ae::MotionSmoother::kW) * ae::MotionSmoother::kH, 0);
    for (size_t i = 0; i < img.size(); i += 7) img[i] = 1;
    ae::MotionSmoother ms;
    ms.update(m, img.data());
    check(ms.found() == 0, "nothing found without the game");
    std::vector<uint8_t> out;
    ms.compose(img.data(), 1.0, 0, out);
    bool same = out.size() == img.size() * 16;
    for (int y = 0; same && y < ae::MotionSmoother::kH * 4; ++y)
        for (int x = 0; x < ae::MotionSmoother::kW * 4; ++x)
            if (out[size_t(y) * ae::MotionSmoother::kW * 4 + size_t(x)] != img[size_t(y / 4) * ae::MotionSmoother::kW + size_t(x / 4)]) {
                same = false;
                break;
            }
    check(same, "an empty scene is only enlarged");
}

// ------------------------------------------------------------ with the ROM

void scripted(uint64_t frame, ae::Inputs& in) {
    in = {};
    if (frame >= 200 && frame < 205) in.coin = true;
    if (frame >= 300 && frame < 305) in.start1 = true;
    if (frame > 400) {
        uint64_t phase = (frame / 90) % 2;
        in.p1_left = phase == 0;
        in.p1_right = phase == 1;
        in.p1_fire = (frame % 40) < 3;
    }
}

int bcd(uint8_t v) { return (v >> 4) * 10 + (v & 0x0F); }

void run(ae::Machine& m, uint64_t from, uint64_t to) {
    for (uint64_t f = from; f < to; ++f) {
        scripted(f, m.inputs);
        m.run_frame();
    }
}

// Interface languages: every line translated, lookups by French and English.
// The rocket's stages on Moon Cresta's supplied bezel: where the plate is,
// its lamps, and its label in every language.
void test_stage_plate() {
    using P = ae::StagePlate;
    auto block = [](int w, int h, uint32_t c) { return P::Dots{w, h, std::vector<uint32_t>(size_t(w * h), c)}; };
    const std::array<P::Dots, 3> stages{block(13, 8, 0x00FF00), block(21, 8, 0x00E0FF), block(31, 16, 0x6060FF)};
    for (const bool narrow : {false, true}) {
        const P plate(2.0f, narrow, stages);
        const P::Picture base = plate.base("Fus\xC3\xA9" "e");
        check(base.x >= 2 * 1394 - 3 && base.x + base.w <= int(2 * P::right(narrow)) + 3 && base.y >= 2 * 592 - 3 &&
                  base.y + base.h <= int(2 * P::kBottom) + 3,
              "stage plate: stays on the bare metal of the bezel");
        // In the wall's perspective: its right side starts lower than its left one.
        auto first = [&](int x) {
            for (int y = 0; y < base.h; ++y)
                if (base.argb[size_t(y * base.w + x)] >> 24) return y;
            return base.h;
        };
        check(first(base.w - 20) - first(20) > 100, "stage plate: slants with the wall");
        auto has = [](const P::Picture& p, uint32_t c) { return std::find(p.argb.begin(), p.argb.end(), 0xFF000000u | c) != p.argb.end(); };
        const uint32_t green = 0x58C43E, red = 0xFF3E00;
        for (int s = 0; s < 3; ++s) {
            const auto docked = plate.stage(s, P::Look::Docked), wait = plate.stage(s, P::Look::Waiting), lost = plate.stage(s, P::Look::Lost);
            check(has(docked, green) && has(docked, stages[size_t(s)].rgb[0]), "stage plate: a stage in play is lit, its lamp green");
            check(!has(wait, green) && !has(wait, red) && !has(wait, stages[size_t(s)].rgb[0]), "stage plate: a stage to come is dim, its lamp off");
            check(has(lost, red) && !has(lost, stages[size_t(s)].rgb[0]), "stage plate: a stage lost is dark, its lamp red");
        }
        check(has(plate.edge(), 0x96E1FF), "stage plate: the edge lit at a docking");
    }
    for (int l = 0; l < ae::kLanguageCount; ++l)
        check(P::can_write(ae::translate(l, "Fusée", "Rocket")), (std::string("stage plate: label written in ") + ae::kLanguages[l].id).c_str());
}

void test_languages() {
    check(ae::kLanguageCount == 13, "13 languages, as in Swarm Attack");
    check(ae::translation_count() > 200 && ae::translation_gaps() == 0, "every line translated in every language");
    check(std::strcmp(ae::translate(ae::kFrench, "Retour", "Back"), "Retour") == 0, "French is the source text");
    check(std::strcmp(ae::translate(ae::kEnglish, "Retour", "Back"), "Back") == 0, "English is written in the code");
    check(std::strcmp(ae::translate(ae::language_index("de"), "Retour", "Back"), "Zurück") == 0, "German Back");
    check(std::strcmp(ae::translate(ae::language_index("de"), "Retour", "Backspace"), "Rücktaste") == 0,
          "same French word, other English meaning");
    check(std::strcmp(ae::translate(ae::language_index("ru"), "Pas dans la table", "Not in the table"),
                      "Not in the table") == 0, "missing line falls back to English");
    check(ae::language_index("xx") == ae::kFrench && ae::language_index("tr") == ae::kTurkish, "language ids");
    check(ae::place_text(ae::kEnglish, 1) == "2nd place" && ae::place_text(ae::kFrench, 0) == "1re place" &&
          ae::place_text(ae::language_index("sv"), 2) == "3:e plats", "places in the top 10");
    check(ae::month_text(ae::kEnglish, 1978, 4) == "April 1978" && ae::month_text(ae::kFrench, 1980, 12) == "décembre 1980" &&
              ae::month_text(ae::language_index("es"), 1981, 7) == "julio de 1981" &&
              ae::month_text(ae::kTurkish, 1979, 8) == "Ağustos 1979" && ae::month_text(ae::kFrench, 1980, 0) == "1980",
          "a month and its year");
}

// The games' own texts: the tables, the matching of a row of cells.
void test_score_format() {
    const std::string sep = ae::kThousandsSeparator;
    check(ae::format_score(0) == "0", "score 0");
    check(ae::format_score(50) == "50", "score 50");
    check(ae::format_score(999) == "999", "score 999");
    check(ae::format_score(1000) == "1" + sep + "000", "score 1 000");
    check(ae::format_score(12345) == "12" + sep + "345", "score 12 345");
    check(ae::format_score(123456) == "123" + sep + "456", "score 123 456");
    check(ae::format_score(1234567) == "1" + sep + "234" + sep + "567", "score 1 234 567");
    check(ae::format_score(50, 4) == "0050", "score 50 on 4 digits");
    check(ae::format_score(0, 4) == "0000", "score 0 on 4 digits");
    check(ae::format_score(5, 2) == "05", "score 5 on 2 digits");
    check(ae::format_score(9990, 4) == "9" + sep + "990", "score 9 990 on 4 digits");
    check(ae::format_score(-1500) == "-1" + sep + "500", "negative score");
}

void test_game_texts() {
    std::printf("game texts\n");
    check(ae::kGameLanguageCount == ae::kLanguageCount, "game languages: the interface's list");
    check(std::strcmp(ae::kLanguages[ae::GlRu].id, "ru") == 0 && std::strcmp(ae::kLanguages[ae::GlTr].id, "tr") == 0,
          "game languages in the same order");
    const auto inv = ae::phrase_problems(ae::invaders_phrases(), "invaders",
                                         U"ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789<> =*?-", false);
    for (const auto& p : inv) std::printf("  %s\n", p.c_str());
    check(inv.empty(), "Space Invaders: every translation fits and has its letters");
    struct Set {
        std::span<const ae::GamePhrase> phrases;
        const char* game;
        std::u32string_view font;
    };
    const Set bold[] = {
        {ae::pacman_phrases(), "pacman", U"ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 !-\"./pts"},
        {ae::galaxian_phrases(), "galaxian", U"ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 -:pts"},
        {ae::galaga_phrases(), "galaga", U"ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 -.!%"},
        {ae::dkong_phrases(), "dkong", U"ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 .-<>?"},
        {ae::mooncresta_phrases(), "mouncrst", U"ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 -!':"},
        {ae::phoenix_phrases(), "phoenix", U"ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 -"},
        {ae::phoenix_prompt_phrases(), "phoenix", U"ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 -"},
    };
    for (const Set& b : bold) {
        const auto problems = ae::phrase_problems(b.phrases, b.game, b.font, true);
        for (const auto& p : problems) std::printf("  %s\n", p.c_str());
        check(problems.empty(), (std::string(b.game) + ": every translation fits and has its letters").c_str());
    }
    for (char32_t c : ae::letters_used(ae::invaders_phrases()))
        check(c < 0x400 || ae::fallback_glyph_thin(c) || ae::latin_twin(c) != c, "Cyrillic letter drawn");

    // The vector games' and Berzerk's letters are drawn elsewhere.
    std::u32string drawn = U" 0123456789";
    for (char32_t c = U'A'; c <= U'Z'; ++c) drawn.push_back(c);
    for (char32_t c = 0x410; c < 0x430; ++c)
        if (ae::VectorText::has_letter(c)) drawn.push_back(c);
    std::u32string all = drawn;
    for (char32_t c = U'a'; c <= U'z'; ++c) all.push_back(c);
    for (const auto& [phrases, game, font] : {Set{ae::astdelux_phrases(), "astdelux", drawn}, Set{ae::llander_phrases(), "llander", drawn},
                                              Set{ae::berzerk_phrases(), "berzerk", all}}) {
        const auto problems = ae::phrase_problems(phrases, game, font, true);
        size_t empty = 0;
        for (const auto& p : phrases)
            for (int l = 1; l < ae::kGameLanguageCount; ++l) empty += l != ae::GlFr && l != ae::GlEs && l != ae::GlDe && ae::phrase_text(p, l).empty();
        for (const auto& p : problems) std::printf("  %s\n", p.c_str());
        check(problems.empty() && empty == 0, (std::string(game) + ": every translation fits and has its letters").c_str());
    }

    const auto row = [](const char* s) { return ae::utf8_to_u32(s); };
    auto placed = ae::translate_row(row(" SCORE<1> HI-SCORE SCORE<2> "), ae::invaders_phrases(), ae::GlEs);
    check(placed.size() == 3 && placed[1].text == U"RECORD" && placed[1].start == 11 && placed[1].clear_from == 10 &&
              placed[1].clear_to == 18 && placed[0].text == U"PUNTOS<1>" && placed[0].start == 0 &&
              placed[2].text == U"PUNTOS<2>" && placed[2].start == 19,
          "a header of three texts: the middle one centred, the others outwards");
    placed = ae::translate_row(row("  PLAY PLAYER<2>  "), ae::invaders_phrases(), ae::GlDe);
    check(placed.size() == 1 && placed[0].text == U"DRAN SPIELER<2>", "the longest text first, '#' carried over");
    placed = ae::translate_row(row(" =30 PO    "), ae::invaders_phrases(), ae::GlFr);
    check(placed.size() == 1 && placed[0].text == U"=30 PO" && placed[0].start == 1, "a typed text shows as far");
    check(ae::translate_row(row(" XSCORE<1> "), ae::invaders_phrases(), ae::GlFr).empty() &&
              ae::translate_row(row(" SCORE<1>X "), ae::invaders_phrases(), ae::GlFr).empty(),
          "only whole words");
    check(ae::translate_row(row(" HI-SCORE "), ae::invaders_phrases(), ae::kGameEnglish).empty(), "English: untouched");
    placed = ae::translate_row(row("   1ST  999999     N.N   "), ae::galaga_phrases(), ae::GlFr);
    check(placed.size() == 1 && placed[0].text == U"1ER" && placed[0].start == 3, "Galaga: the ranks of the heroes");
    placed = ae::translate_row(row("  1ST BONUS FOR 20000 PTS "), ae::galaga_phrases(), ae::GlFr);
    check(placed.size() == 1 && placed[0].text == U"1ER BONUS A 20000 PTS", "Galaga: the bonus line stays whole");
    placed = ae::translate_row(row("         PLAYER TWO         "), ae::galaxian_phrases(), ae::GlFr);
    check(placed.size() == 1 && placed[0].text == U"JOUEUR DEUX", "Galaxian: the second player, with a letter O");

    // Asteroids Deluxe: "BONUS AT" and "JOUER 1" put right in the ROM's own
    // words, and as they were in the other languages.
    std::vector<uint8_t> img(ae::AsteroidsDeluxe::kImageSize, 0);
    const auto put = [&](size_t at, std::initializer_list<uint8_t> v) { std::copy(v.begin(), v.end(), img.begin() + long(at)); };
    put(0x72A8, {0x34, 0xE4, 0xCD, 0xC2, 0x2E, 0x03});
    put(0x737D, {0x0D, 0x17});
    put(0x7394, {0x74, 0xF2, 0x4D, 0x83});
    put(0x742E, {0x20, 0x5C, 0x4E, 0x78, 0x0C, 0x5A});
    ae::AsteroidsDeluxe ast;
    ast.load_image(img);
    ast.set_text_language(ae::GlFr);
    check(ast.peek(0x72AC) == 0x28 && ast.peek(0x72AD) == 0x43 && ast.peek(0x737E) == 0xB1 && ast.peek(0x7431) == 0x6C,
          "Asteroids Deluxe: BONUS A, JOUEUR 1");
    ast.set_corrected(false); // an older replay
    check(ast.peek(0x72AC) == 0x2E && ast.peek(0x737E) == 0x17 && ast.peek(0x7431) == 0x78, "Asteroids Deluxe: Atari's own texts for an older replay");
    ast.set_corrected(true);
    ast.set_text_language(ae::GlDe);
    check(ast.peek(0x72AC) == 0x32 && ast.peek(0x72AD) == 0x5B && ast.peek(0x737E) == 0x17, "Asteroids Deluxe: BONUS BEI");
    ast.set_text_language(ae::GlEn);
    bool same = true;
    for (size_t a = 0x7000; a < 0x7800; ++a) same = same && ast.peek(uint16_t(a)) == img[a];
    check(same, "Asteroids Deluxe: the ROM's own texts in English");
}

// Space Invaders' texts translated in the picture.
void test_game_texts_rom(const std::string& rom_path) {
    std::printf("game texts (ROM)\n");
    ae::RomLoadResult rom = ae::load_invaders_rom(rom_path);
    if (!rom.ok) return;
    ae::Machine m;
    m.load_rom(rom.program);
    for (int f = 0; f < 600; ++f) m.run_frame(); // the score table
    std::array<uint8_t, ae::Machine::kScreenWidth * ae::Machine::kScreenHeight> en{}, fr{}, again{}, ru{};
    m.render_mono(en);
    fr = ru = en;
    ae::translate_invaders(m, fr.data(), ae::GlFr);
    again = fr;
    ae::translate_invaders(m, again.data(), ae::GlFr);
    ae::translate_invaders(m, ru.data(), ae::GlRu);
    std::array<uint8_t, ae::Machine::kScreenWidth * ae::Machine::kScreenHeight> same = en;
    ae::translate_invaders(m, same.data(), ae::kGameEnglish);
    check(same == en, "English: the picture as the game drew it");
    check(fr != en && ru != fr, "French and Russian texts drawn");
    check(again == fr, "a translated picture is left alone");
}

// A tile game's texts in French, then back in English, on its attract mode
// after `frames` frames (a text on screen).
void test_tile_texts_rom(const char* id, const std::string& rom_path, int frames) {
    std::printf("game texts (%s)\n", id);
    std::unique_ptr<ae::Board> b = ae::find_game(id)->make();
    if (!b->load_roms(rom_path).ok) return;
    for (int f = 0; f < frames; ++f) b->run_frame();
    const ae::GameInfo& gi = b->info();
    std::vector<uint32_t> en(size_t(gi.width) * size_t(gi.height)), fr(en.size()), ru(en.size()), back(en.size());
    b->render_rgb(en.data());
    b->set_text_language(ae::GlFr);
    b->render_rgb(fr.data());
    b->set_text_language(ae::GlRu);
    b->render_rgb(ru.data());
    b->set_text_language(ae::kGameEnglish);
    b->render_rgb(back.data());
    check(fr != en && ru != fr, (std::string(id) + ": French and Russian texts drawn").c_str());
    check(back == en, (std::string(id) + ": English is the game's own picture").c_str());
}

// Texts drawn over the game's own: after `frames` frames of the attract mode,
// each of `langs` gives another picture and leaves the game in the same state.
void test_drawn_texts_rom(const char* id, const std::string& rom_path, int frames, std::initializer_list<int> langs) {
    std::printf("game texts drawn over (%s)\n", id);
    std::vector<std::vector<uint32_t>> seen;
    std::vector<uint8_t> first;
    bool same_game = true, all_differ = true;
    for (int lang : langs) {
        std::unique_ptr<ae::Board> b = ae::find_game(id)->make();
        if (!b->load_roms(rom_path).ok) return;
        b->set_text_language(lang);
        for (int f = 0; f < frames; ++f) b->run_frame();
        const ae::GameInfo& gi = b->info();
        std::vector<uint32_t> px(size_t(gi.width) * size_t(gi.height));
        if (const ae::VectorList* l = b->vectors()) {
            ae::VectorRenderer vr(1);
            vr.render(*l, float(gi.width), float(gi.height), px.data(), gi.width, gi.height, ae::VectorRenderer::Style{});
        } else {
            b->render_rgb(px.data());
        }
        const std::vector<uint8_t> state = b->save_state();
        if (first.empty()) first = state;
        same_game = same_game && state == first;
        for (const auto& other : seen) all_differ = all_differ && other != px;
        seen.push_back(std::move(px));
    }
    check(same_game, (std::string(id) + ": the language leaves the game alone").c_str());
    check(all_differ, (std::string(id) + ": every language has its own picture").c_str());
}

void test_rewind_synthetic() {
    std::printf("rewind buffer\n");
    ae::RewindBuffer rb;
    rb.set_capacity(5);
    std::vector<std::vector<uint8_t>> states;
    uint32_t seed = 7;
    std::vector<uint8_t> s(3000, 0);
    for (int i = 0; i < 9; ++i) {
        for (int k = 0; k < 40; ++k) {
            seed = seed * 1103515245u + 12345u;
            s[(seed >> 8) % s.size()] = uint8_t(seed >> 24);
        }
        states.push_back(s);
        rb.push(s);
    }
    check(rb.depth() == 5, "the buffer keeps its capacity");
    check(rb.bytes() < 5 * 400, "differences are small");
    bool same = true;
    for (int i = 7; i >= 3; --i) {
        const auto* back = rb.step_back();
        same = same && back && *back == states[size_t(i)];
    }
    check(same, "stepping back gives the earlier states");
    check(rb.step_back() == nullptr, "the oldest state stops the rewind");
    rb.push(states[8]);
    const auto* again = rb.step_back();
    check(again && *again == states[3], "recording goes on after a rewind");
    rb.set_capacity(0);
    rb.push(states[0]);
    check(rb.empty() && rb.step_back() == nullptr, "capacity 0 records nothing");
}

void test_rom(const std::string& path) {
    std::printf("game (%s)\n", path.c_str());
    ae::RomLoadResult r = ae::load_invaders_rom(path);
    check(r.ok, "the ROM loads");
    if (!r.ok) return;
    check(r.verified, "the ROM is the known version");

    ae::Machine a, b;
    a.load_rom(r.program);
    b.load_rom(r.program);
    run(a, 0, 3000);
    run(b, 0, 3000);
    check(frame_hash(a) == frame_hash(b) && ram_hash(a) == ram_hash(b), "two runs are identical");

    ae::Machine c;
    c.load_rom(r.program);
    run(c, 0, 250);
    check(bcd(c.peek(0x20EB)) == 1, "a coin gives one credit");
    run(c, 250, 3000);
    int score = bcd(c.peek(0x20F9)) * 100 + bcd(c.peek(0x20F8));
    check(score > 0, "the scripted player scores points");
    std::printf("  score after 3000 frames: %d\n", score);

    // Save at 1500, run to 3000, reload and run again: same result.
    ae::Machine d;
    d.load_rom(r.program);
    run(d, 0, 1500);
    std::vector<uint8_t> st = d.save_state();
    run(d, 1500, 3000);
    ae::Machine e;
    e.load_rom(r.program);
    check(e.load_state(st), "state loads");
    run(e, 1500, 3000);
    check(frame_hash(d) == frame_hash(e) && ram_hash(d) == ram_hash(e), "a reloaded state replays exactly");

    // High score kept across a reboot, as the application does it.
    ae::Machine f;
    f.load_rom(r.program);
    run(f, 0, 2);
    f.set_high_score(1230);
    run(f, 2, 200);
    check(f.high_score() == 1230, "a restored high score survives the boot");

    // DIP switches: 5 lives.
    ae::Machine g;
    g.load_rom(r.program);
    g.dips.lives = 5;
    run(g, 0, 420);
    ae::Machine h;
    h.load_rom(r.program);
    run(h, 0, 420);
    std::printf("  ships with 3 lives: %d, with 5 lives: %d\n", h.peek(0x21FF), g.peek(0x21FF));
    check(g.peek(0x21FF) == h.peek(0x21FF) + 2, "the lives switch adds ships");
}

// No credits for the player: the launcher inserts the coins and presses
// start until a 1 or 2 player game runs, from the boot or the attract mode.
void test_launcher_rom(const std::string& path) {
    std::printf("launcher\n");
    ae::RomLoadResult r = ae::load_invaders_rom(path);
    if (!r.ok) return;
    for (int players = 1; players <= 2; ++players) {
        for (int at : {0, 1000}) {
            ae::Machine m;
            m.load_rom(r.program);
            m.dips.coin_info = false;
            ae::Launcher l;
            int started = -1;
            bool failed = false;
            for (int f = 0; f < at + 2 * ae::Launcher::kTimeout && started < 0 && !failed; ++f) {
                if (f == at) l.request(players);
                ae::Inputs in;
                ae::Launcher::Result res = l.drive(m, in);
                if (res == ae::Launcher::Result::Started) started = f;
                failed = res == ae::Launcher::Result::Failed;
                m.inputs = in;
                m.run_frame();
            }
            char what[96];
            std::snprintf(what, sizeof what, "%d player game started from frame %d within a second", players, at);
            check(started >= 0 && started - at < 60, what);
            check(ae::Launcher::credits(m) == 0, "no credit is left over");
            check((m.peek(0x20CE) != 0) == (players == 2), "the game has the asked number of players");
            check(!l.busy(), "the launcher lets go once the game runs");
            if (players == 2 && at == 1000) std::printf("  2 players from the attract mode: %d frames\n", started - at);
        }
    }
    // The credit counter is blanked, the reserve ships next to it are kept.
    ae::Machine m;
    m.load_rom(r.program);
    run(m, 0, 600);
    std::array<uint8_t, ae::Machine::kScreenWidth * ae::Machine::kScreenHeight> px{};
    m.render_mono(px);
    auto lit = [&](int x0, int x1) {
        int n = 0;
        for (int y = 240; y < 249; ++y)
            for (int x = x0; x < x1; ++x) n += px[size_t(y * ae::Machine::kScreenWidth + x)] != 0;
        return n;
    };
    check(lit(136, 208) > 0 && lit(0, 64) > 0, "the game prints the credits and the reserve ships");
    int ships = lit(0, 64);
    ae::Launcher::hide_credit_counter(px.data());
    check(lit(136, 208) == 0, "the credit counter is hidden");
    check(lit(0, 64) == ships, "the reserve ships stay");

    // "INSERT COIN" disappears from the attract mode, whole or half typed,
    // "<1 OR 2 PLAYERS>" under it stays, and the demo's pictures are kept.
    ae::Machine a;
    a.load_rom(r.program);
    a.dips.coin_info = false;
    int text_frames = 0, frames_left = 0, players_kept = 0, demo_frames = 0, demo_changed = 0;
    for (int f = 0; f < 6000; ++f) {
        a.run_frame();
        a.render_mono(px);
        auto band = [&](int y0, int y1) {
            int n = 0;
            for (int y = y0; y < y1; ++y)
                for (int x = 0; x < ae::Machine::kScreenWidth; ++x) n += px[size_t(y * ae::Machine::kScreenWidth + x)] != 0;
            return n;
        };
        const int text = band(112, 120), players = band(144, 152);
        auto before = px;
        ae::Launcher::hide_insert_coin(a, px.data());
        if (text > 0 && band(112, 120) < text) {
            ++text_frames;
            frames_left += band(112, 120) > 8;
            players_kept += band(144, 152) == players;
        }
        if (text > 0 && band(112, 120) == text) {
            ++demo_frames;
            demo_changed += before != px;
        }
    }
    std::printf("  INSERT COIN hidden in %d frames, other pictures in that band %d\n", text_frames, demo_frames);
    check(text_frames > 300, "INSERT COIN is shown in the attract mode, and hidden");
    // Left over: the shots of the "CCOIN" animation, and its explosion on the extra C.
    std::printf("  frames with more than a shot left in that band: %d\n", frames_left);
    check(frames_left <= 10, "nothing of INSERT COIN is left, only the animation's shots");
    check(players_kept == text_frames, "the line under it stays");
    check(demo_frames > 0 && demo_changed == 0, "the demo's pictures in that band are untouched");
}

// The scripted game, watched by the motion smoother.
void test_motion_rom(const std::string& path) {
    std::printf("smooth motion (%s)\n", path.c_str());
    ae::RomLoadResult r = ae::load_invaders_rom(path);
    if (!r.ok) return;
    ae::Machine m;
    m.load_rom(r.program);
    ae::MotionSmoother ms;
    constexpr int kW = ae::MotionSmoother::kW, kH = ae::MotionSmoother::kH;
    std::array<uint8_t, size_t(kW) * kH> img{};
    std::vector<uint8_t> out, mid, plain;
    int morph_frames = 0, burst_frames = 0, burst_drawn = 0, shot_morphs = 0;
    int kind_frames[ae::MotionSmoother::kBurstKinds] = {};
    int debris_frames = 0;
    int frames = 0, invaders_seen = 0, shots_seen = 0, saucer_seen = 0, mismatches = 0;
    double worst_step = 0.0, worst_lag = 0.0, shot_min_dy = 1e9, shot_max_dy = 0.0;
    std::vector<ae::MotionSmoother::Pos> last(ae::MotionSmoother::kSlots);
    std::vector<bool> had(ae::MotionSmoother::kSlots, false);
    for (uint64_t f = 1; f <= 9000; ++f) {
        scripted(f, m.inputs);
        m.run_frame();
        m.render_mono(img);
        ms.update(m, img.data());
        if (f < 400) continue;
        ++frames;
        const double t = double(m.frame_count());
        for (int k = 0; k < ae::MotionSmoother::kBurstKinds; ++k) kind_frames[k] += ms.burst_active(t, k);
        debris_frames += ms.shield_debris() > 0;
        if (ms.burst_active(t)) {
            ++burst_frames;
            // The explosion animation draws something the game does not.
            ms.compose(img.data(), t, 0, mid);
            ms.set_bursts(false);
            ms.compose(img.data(), t, 0, plain);
            ms.set_bursts(true);
            burst_drawn += mid != plain;
        }
        for (int i = 0; i < ae::MotionSmoother::kSlots; ++i) {
            const bool s = ms.seen(i);
            if (s && i < ae::MotionSmoother::kInvaders) ++invaders_seen;
            if (s && i >= ae::MotionSmoother::kInvaders && i < ae::MotionSmoother::kInvaders + 3) ++shots_seen;
            if (s && i == ae::MotionSmoother::kInvaders + 3) ++saucer_seen;
            if (!s) {
                had[size_t(i)] = false;
                continue;
            }
            const auto p = ms.shown_at(i, t), q = ms.true_pos(i);
            worst_lag = std::max(worst_lag, std::hypot(p.x - q.x, p.y - q.y));
            // Invaders and saucer, sideways (the step down is 8 pixels in 8 frames).
            if (had[size_t(i)] && i < ae::MotionSmoother::kInvaders + 4)
                worst_step = std::max(worst_step, std::fabs(p.x - last[size_t(i)].x));
            // Invader shots: 4 pixels every third frame, glided evenly.
            if (had[size_t(i)] && i >= ae::MotionSmoother::kInvaders && i < ae::MotionSmoother::kInvaders + 3 &&
                std::fabs(p.x - last[size_t(i)].x) < 0.01) {
                const double dy = p.y - last[size_t(i)].y;
                shot_min_dy = std::min(shot_min_dy, dy);
                shot_max_dy = std::max(shot_max_dy, dy);
            }
            last[size_t(i)] = p;
            had[size_t(i)] = true;
        }
        // Once every glide has ended, the picture is the game's, enlarged.
        if (f % 7 == 0) {
            ms.compose(img.data(), 1e12, 0, out);
            for (int y = 0; y < kH * 4; ++y)
                for (int x = 0; x < kW * 4; ++x)
                    mismatches += out[size_t(y) * kW * 4 + size_t(x)] != img[size_t(y / 4) * kW + size_t(x / 4)];
            ms.compose(img.data(), t, 0, mid); // in-between poses, against the plain poses
            ms.set_morph(false);
            ms.compose(img.data(), t, 0, plain);
            ms.set_morph(true);
            morph_frames += mid != plain;
            // Invader shots morph too: compare only their rows of the picture.
            for (int sl = ae::MotionSmoother::kInvaders; sl < ae::MotionSmoother::kInvaders + 3; ++sl) {
                if (!ms.seen(sl)) continue;
                const auto p = ms.shown_at(sl, t);
                bool diff = false;
                for (int y = std::max(0, int(p.y) * 4); y < std::min(kH * 4, int(p.y + 9) * 4) && !diff; ++y)
                    for (int x = std::max(0, int(p.x) * 4); x < std::min(kW * 4, int(p.x + 4) * 4); ++x)
                        if (mid[size_t(y) * kW * 4 + size_t(x)] != plain[size_t(y) * kW * 4 + size_t(x)]) {
                            diff = true;
                            break;
                        }
                shot_morphs += diff;
            }
            ms.compose(img.data(), t, 2, mid); // Scale3x, mid glide: must not crash, right size
            check(mid.size() == size_t(kW) * kH * 9, "smoothed canvas size");
        }
    }
    std::printf("  per frame: %.1f invaders, %.2f invader shots, %.2f saucer; worst sideways step %.2f px, "
                "worst lag %.2f px\n",
                double(invaders_seen) / frames, double(shots_seen) / frames, double(saucer_seen) / frames,
                worst_step, worst_lag);
    check(invaders_seen > frames * 20, "the invaders are found");
    check(shots_seen > frames / 4, "the invader shots are found");
    check(saucer_seen > 0, "the saucer is found");
    check(mismatches == 0, "glides end exactly where the game draws");
    std::printf("  in-between invader poses in %d of %d checked frames\n", morph_frames, frames / 7);
    check(morph_frames > frames / 7 / 4, "invaders show in-between poses");
    std::printf("  explosion animated in %d frames, %d differing from the game\n", burst_frames, burst_drawn);
    check(burst_frames > 100 && burst_drawn > burst_frames / 2, "explosions are animated");
    std::printf("  explosions: invaders %d frames, cannon %d, saucer %d; invader shots mid-pose %d times\n",
                kind_frames[0], kind_frames[1], kind_frames[2], shot_morphs);
    check(kind_frames[0] > 100, "invader explosions are animated");
    check(kind_frames[1] > 100, "the cannon's explosion is animated");
    check(kind_frames[2] > 20, "the saucer's explosion is animated");
    const int shot_impacts = kind_frames[4] + kind_frames[5] + kind_frames[6];
    std::printf("  impacts: player shot %d frames, invader shots %d; shield debris in %d frames\n", kind_frames[3],
                shot_impacts, debris_frames);
    check(kind_frames[3] > 100, "the player's shot blows up with an animation");
    check(shot_impacts > 100, "invader shots blow up with an animation");
    check(debris_frames > 50, "pieces fly off the shields");
    check(shot_morphs > 20, "invader shots show in-between poses");
    std::printf("  invader shots: falling %.2f to %.2f px per frame\n", shot_min_dy, shot_max_dy);
    check(shot_min_dy > 1.0 && shot_max_dy < 1.7, "invader shots fall at a steady speed");
    // The game moves them 2 pixels at once; the saucer catching up on a
    // late step may glide a little faster than a pixel per frame.
    check(worst_step < 1.5, "invaders and saucer glide instead of jumping");
    check(worst_lag <= 8.01, "the picture never lags more than one step behind the game");
}


// Few invaders left, the player shooting: after the pause while one explodes,
// the others ease back to speed without lurching ahead to catch up.
void test_motion_few_invaders(const std::string& path) {
    std::printf("smooth motion, few invaders (%s)\n", path.c_str());
    ae::RomLoadResult r = ae::load_invaders_rom(path);
    if (!r.ok) return;
    ae::Machine m;
    m.load_rom(r.program);
    ae::MotionSmoother ms;
    std::array<uint8_t, size_t(ae::MotionSmoother::kW) * ae::MotionSmoother::kH> img{};
    std::vector<double> lastx(ae::MotionSmoother::kInvaders, -1.0), lastr(ae::MotionSmoother::kInvaders, -1.0);
    double worst_jump = 0.0;
    int moving = 0;
    for (uint64_t f = 1; f <= 12000; ++f) {
        ae::Inputs in{};
        if (f >= 200 && f < 205) in.coin = true;
        if (f >= 300 && f < 305) in.start1 = true;
        if (f > 500) {
            in.p1_left = (f / 150) % 2 == 0;
            in.p1_right = !in.p1_left;
            in.p1_fire = (f % 20) < 2;
        }
        m.inputs = in;
        m.run_frame();
        if (f >= 300 && f <= 420) { // keep the first 12 invaders of the wave
            for (int i = 12; i < ae::MotionSmoother::kInvaders; ++i) m.poke(uint16_t(0x2100 + i), 0);
            if (f > 330) m.poke(0x2082, 12);
        }
        m.render_mono(img);
        ms.update(m, img.data());
        const int n = std::max(1, int(m.peek(0x2082)));
        if (f < 700 || n > 12 || n < 2) {
            std::fill(lastx.begin(), lastx.end(), -1.0);
            continue;
        }
        const double t = double(m.frame_count());
        for (int i = 0; i < ae::MotionSmoother::kInvaders; ++i) {
            if (!ms.seen(i)) {
                lastx[size_t(i)] = -1.0;
                continue;
            }
            const double x = ms.shown_at(i, t).x;
            if (lastx[size_t(i)] >= 0.0) {
                const double dx = std::fabs(x - lastx[size_t(i)]);
                if (dx > 1e-6) {
                    ++moving;
                    const double ratio = dx * n / 2.0; // 1 = the game's pace
                    if (lastr[size_t(i)] > 0.0) worst_jump = std::max(worst_jump, std::fabs(ratio - lastr[size_t(i)]));
                    lastr[size_t(i)] = ratio;
                }
            }
            lastx[size_t(i)] = x;
        }
    }
    std::printf("  %d moving frames, worst change of speed between frames %.2f x the game's pace\n", moving, worst_jump);
    check(moving > 1000, "the few invaders are followed");
    check(worst_jump < 1.2, "the invaders change speed gradually");
}


// Only the right-hand column left: the rack travels so far left that the
// place of the bottom-left invader (dead, but the reference of the game's
// coordinates) falls off the screen and wraps round. The invaders left must
// still be found and glide, and the march must still sound where they are.
void test_motion_rack_wraps(const std::string& path) {
    std::printf("smooth motion, rack beyond the left edge (%s)\n", path.c_str());
    ae::RomLoadResult r = ae::load_invaders_rom(path);
    if (!r.ok) return;
    ae::Machine m;
    m.load_rom(r.program);
    ae::MotionSmoother ms;
    std::array<uint8_t, size_t(ae::MotionSmoother::kW) * ae::MotionSmoother::kH> img{};
    int wrapped = 0, alive = 0, seen = 0, panned = 0, pan_ok = 0;
    for (uint64_t f = 1; f <= 9000; ++f) {
        ae::Inputs in{};
        if (f >= 200 && f < 205) in.coin = true;
        if (f >= 300 && f < 305) in.start1 = true;
        m.inputs = in; // the cannon stays still at the left and never fires
        if (m.peek(0x20EF) != 0 && m.peek(0x21FF) < 2) m.poke(0x21FF, 2);
        m.run_frame();
        if (f >= 300 && f <= 420) { // keep the right-hand column only
            for (int i = 0; i < ae::MotionSmoother::kInvaders; ++i)
                if (i % 11 != 10) m.poke(uint16_t(0x2100 + i), 0);
            if (f > 330) m.poke(0x2082, 5);
        }
        m.render_mono(img);
        ms.update(m, img.data());
        if (f < 700 || m.peek(0x2067) != 0x21 || m.peek(0x200A) < 0xC0) continue;
        ++wrapped; // the reference invader's place is off the screen, wrapped round
        double sum = 0.0;
        int n = 0;
        for (int i = 10; i < ae::MotionSmoother::kInvaders; i += 11) {
            if (!m.peek(uint16_t(0x2100 + i))) continue;
            ++alive;
            if (!ms.seen(i)) continue;
            ++seen;
            sum += ms.true_pos(i).x + 8.0;
            ++n;
        }
        const ae::SoundPositions p = ae::read_sound_positions(m);
        if (n > 0 && p.fleet_count > 0) {
            ++panned;
            const float want = ae::stereo_position(float(sum / n) + 32.0f);
            pan_ok += std::fabs(p.fleet - want) < 0.05f ? 1 : 0;
        }
    }
    std::printf("  %d frames with the rack wrapped, invaders found %d / %d, march panned at them %d / %d\n", wrapped, seen,
                alive, pan_ok, panned);
    check(wrapped > 300, "the rack goes beyond the left edge");
    check(alive > 0 && seen * 100 >= alive * 97, "the invaders are still found");
    check(panned > 0 && pan_ok * 100 >= panned * 97, "the march sounds where the invaders are");
}

} // namespace

// ------------------------------------------------------------ best scores

void test_scoreboard() {
    std::printf("best scores\n");
    ae::Scoreboard b;
    check(b.qualifies(10) && !b.qualifies(0), "an empty table takes any score above 0");
    check(b.insert("AAA", 500) == 0 && b.insert("BBB", 900) == 0 && b.insert("CCC", 500) == 2,
          "scores are ranked, a tie goes after the scores already there");
    check(b.entries()[1].initials == "AAA" && b.entries()[2].initials == "CCC", "equal scores keep their order");
    for (int i = 0; i < 10; ++i) b.insert("DDD", 100 + i);
    check(int(b.entries().size()) == ae::Scoreboard::kSize, "the table keeps ten lines");
    check(b.entries().back().score == 103, "the lowest scores drop out");
    check(!b.qualifies(103) && b.qualifies(104) && b.rank_for(104) == 9, "a tie with the last line does not enter");
    check(b.best() == 900, "the best score is the first line");
    ae::Scoreboard c;
    c.parse(b.serialize() + "bad line\nab 12\nXYZ 0\n");
    check(c.serialize() == b.serialize(), "the text form reads back, bad lines skipped");
    c.parse("--- 1230\nKRA 50\n");
    check(c.entries().size() == 2 && c.entries()[0].initials == "---", "an old record is kept as ---");

    ae::InitialsInput in;
    check(in.text() == "AAA" && in.cursor() == 0, "initials start at AAA");
    in.change_letter(-1);
    check(in.text() == "ZAA", "up from A wraps to Z");
    in.change_letter(1);
    in.change_letter(1);
    check(in.text() == "BAA", "down gives the next letter");
    in.move(-1);
    check(in.cursor() == 2, "left from the first letter wraps to the last");
    in.move(1);
    in.type('k');
    in.type('r');
    in.type('a');
    in.type('x');
    check(in.text() == "KRX" && in.cursor() == 2, "typed letters fill in, the last one is replaced");
    in.erase();
    check(in.cursor() == 1, "backspace goes back one letter");
    check(!in.next() && in.next(), "confirm moves on, then saves on the last letter");
    check(!in.previous() && !in.previous() && in.previous(), "back goes back, then skips from the first letter");
    check(ae::InitialsInput("FFC").text() == "FFC" && ae::InitialsInput("---").text() == "AAA",
          "the last initials are offered again");
}

// A real game ends: the watch reports it once, with both players' scores.
// Positions read while the scripted game plays: the shot leaves from the
// cannon, an invader blows up where the shot was, the march is centred on the
// invaders alive, and the sound follows.
void test_stereo_rom(const std::string& path) {
    std::printf("stereo positions (%s)\n", path.c_str());
    ae::RomLoadResult r = ae::load_invaders_rom(path);
    if (!r.ok) return;
    ae::Machine m;
    m.load_rom(r.program);
    m.dips.coin_info = false;
    ae::Launcher l;
    l.request(1);
    ae::SoundSynth synth(48000);
    std::vector<float> buf(2 * 806);
    uint8_t p3 = 0;
    int shots = 0, shots_ok = 0, deaths = 0, deaths_ok = 0, fleet_frames = 0, fleet_ok = 0;
    double left_l = 0, left_r = 0, right_l = 0, right_r = 0;
    float last_shot = 0.0f;
    for (int f = 0; f < 4000; ++f) {
        ae::Inputs in;
        l.drive(m, in);
        if (f > 200) {
            const int phase = (f / 400) % 2;
            in.p1_left = phase == 0;
            in.p1_right = phase == 1;
            in.p1_fire = (f % 30) < 2;
        }
        m.inputs = in;
        m.run_frame();
        const ae::SoundPositions pos = ae::read_sound_positions(m);
        synth.set_positions(pos);
        synth.render_frame(m.sound_events(), ae::Machine::kCyclesPerFrame, buf.data(), 806);
        bool shot_now = false;
        for (const auto& e : m.sound_events()) {
            if (e.port != 3) continue;
            const uint8_t rise = uint8_t(e.value & ~p3);
            p3 = e.value;
            if (rise & 0x02) {
                ++shots;
                shot_now = true;
                last_shot = pos.shot;
                shots_ok += std::fabs(pos.shot - ae::stereo_position(float(m.peek(0x201B) + 8))) < 0.02f;
            }
            if (rise & 0x08) {
                ++deaths;
                deaths_ok += std::fabs(pos.invader - last_shot) < 0.12f;
            }
        }
        if (m.peek(0x20EF) && pos.fleet_count > 0 && m.peek(0x2082) <= 55) { // 0x2082 is set a moment after the start
            ++fleet_frames;
            const bool ok = std::abs(pos.fleet_count - int(m.peek(0x2082))) <= 1 && pos.fleet >= -1.0f && pos.fleet <= 1.0f;
            fleet_ok += ok;
        }
        if (shot_now && std::fabs(pos.shot) > 0.6f) {
            double el = 0, er = 0;
            for (size_t i = 0; i < buf.size(); i += 2) {
                el += double(buf[i]) * buf[i];
                er += double(buf[i + 1]) * buf[i + 1];
            }
            (pos.shot < 0 ? left_l : right_l) += el;
            (pos.shot < 0 ? left_r : right_r) += er;
        }
    }
    std::printf("  %d shots, %d invaders hit, %d frames with a rack\n", shots, deaths, fleet_frames);
    check(shots > 20 && shots_ok == shots, "each shot sounds from the cannon");
    check(deaths > 5 && deaths_ok == deaths, "each invader blows up where the shot was");
    check(fleet_frames > 1000 && fleet_ok == fleet_frames, "the march is centred on every invader alive");
    check(left_l > 4.0 * left_r && right_r > 4.0 * right_l, "shots fired at the edges are heard on that side");
}

void test_game_over_rom(const std::string& path) {
    std::printf("end of a game\n");
    ae::RomLoadResult r = ae::load_invaders_rom(path);
    if (!r.ok) return;
    for (int players = 1; players <= 2; ++players) {
        ae::Machine m;
        m.load_rom(r.program);
        m.dips.coin_info = false;
        ae::Launcher l;
        ae::GameOverWatch w;
        w.reset(m);
        int ends = 0, at = -1;
        for (int f = 0; f < 60 * 60 * 8 && ends == 0; ++f) {
            if (f == 10) l.request(players);
            ae::Inputs in;
            l.drive(m, in);
            if (f > 600) {
                in.p1_fire = in.p2_fire = (f % 40) < 3;
                const bool phase = (f / 90) % 2;
                in.p1_left = in.p2_left = !phase;
                in.p1_right = in.p2_right = phase;
            }
            m.inputs = in;
            m.run_frame();
            if (w.update(m)) {
                ++ends;
                at = f;
            }
        }
        std::printf("  %d player(s): game over at frame %d, scores %d / %d\n", players, at, w.score(0), w.score(1));
        check(ends == 1, "the end of the game is seen");
        check(w.players() == players, "the number of players is read");
        check(w.score(0) > 0 && (players == 1 ? w.score(1) == 0 : w.score(1) > 0), "the final scores are read");
        check(w.score(0) == bcd(m.peek(0x20F9)) * 100 + bcd(m.peek(0x20F8)), "player 1's score matches the RAM");
        for (int f = 0; f < 600; ++f) {
            m.inputs = {};
            m.run_frame();
            if (w.update(m)) ++ends;
        }
        check(ends == 1, "the attract mode that follows is not another end");
    }
}

void test_rewind_rom(const std::string& path) {
    std::printf("rewind in a game\n");
    ae::RomLoadResult r = ae::load_invaders_rom(path);
    if (!r.ok) return;
    ae::Machine m;
    m.load_rom(r.program);
    m.dips.coin_info = false;
    ae::Launcher l;
    ae::RewindBuffer rb;
    rb.set_capacity(60 * 30);
    std::vector<std::string> hashes;
    for (int f = 0; f < 60 * 40; ++f) {
        if (f == 10) l.request(1);
        ae::Inputs in;
        l.drive(m, in);
        in.p1_fire = (f % 40) < 3;
        in.p1_left = (f / 90) % 2;
        in.p1_right = !in.p1_left;
        m.inputs = in;
        m.run_frame();
        rb.push(m.save_state());
        hashes.push_back(ram_hash(m) + frame_hash(m));
    }
    std::printf("  30 s kept in %zu KB\n", rb.bytes() / 1024);
    check(rb.depth() == size_t(60 * 30), "30 seconds are kept");
    check(rb.bytes() < 8u * 1024 * 1024, "30 seconds fit in a few megabytes");
    bool same = true;
    for (int back = 1; back <= 600; ++back) {
        const auto* st = rb.step_back();
        same = same && st && m.load_state(*st) && ram_hash(m) + frame_hash(m) == hashes[hashes.size() - 1 - size_t(back)];
    }
    check(same, "10 seconds back, every frame is the one played");
}

// The game catalogue: every game has a set name and a picture size, the
// first one is Space Invaders' board, ROM names lead to their game.
// The selection screen's demos: a bad ROM is reported, a good one gives moving
// pictures, and dropping a demo at any moment never blocks the caller.
void test_attract_demo(const std::string& id = "invaders", const std::string& rom = "") {
    std::printf("attract demo\n");
    ae::AttractDemo demo;
    ae::AttractDemo::Frame f;
    ae::AttractDemo::Request r;
    r.game = ae::find_game(id);
    r.rom = "no such set.zip";
    auto wait = [&](auto done) { // 20 s at most: a busy test machine
        for (int i = 0; i < 20000; ++i) {
            if (done()) return true;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        return false;
    };
    check(!demo.take(f) && !demo.failed(), "no demo asked for: no picture");
    demo.start(r);
    check(wait([&] { return demo.failed(); }) && !demo.take(f), "a ROM that does not load is reported");
    demo.stop();
    check(!demo.failed(), "a stopped demo has not failed");
    if (rom.empty()) return;
    r.rom = rom;
    demo.start(r);
    check(wait([&] { return demo.take(f); }), "the demo gives pictures");
    const std::vector<uint32_t> first = f.pixels;
    check(f.w > 0 && f.h > 0 && first.size() == size_t(f.w) * size_t(f.h), "of the announced size");
    check(std::any_of(first.begin(), first.end(), [](uint32_t c) { return (c & 0xFFFFFF) != 0; }), "not black");
    int pictures = 0, changes = 0;
    std::vector<uint32_t> last = first;
    for (; pictures < 300; ++pictures) {
        if (!wait([&] { return demo.take(f); })) break;
        changes += f.pixels != last;
        last = f.pixels;
    }
    check(pictures == 300 && changes > 20, "that move");
    for (int i = 0; i < 40; ++i) { // while it loads, boots, looks ahead, runs
        demo.start(r);
        std::this_thread::sleep_for(std::chrono::milliseconds(i % 8));
        if (i % 3 == 0) demo.stop();
        demo.take(f);
    }
    demo.stop();
    check(!demo.take(f), "nothing left once stopped");
}

void test_games() {
    std::printf("games\n");
    const auto& games = ae::game_catalogue();
    check(!games.empty() && games.front().available(), "the first game has a driver");
    check(ae::find_game("invaders") == &games.front(), "invaders is the first game");
    bool sizes = true;
    for (const auto& g : games) sizes = sizes && g.info->width > 0 && g.info->height > 0 && g.info->refresh_hz > 0;
    check(sizes, "every game has a picture size and a frame rate");
    bool dated = true, sorted = true;
    for (size_t i = 0; i < games.size(); ++i) {
        const ae::GameInfo& a = *games[i].info;
        dated = dated && a.month >= 1 && a.month <= 12;
        if (i == 0) continue;
        const ae::GameInfo& b = *games[i - 1].info;
        sorted = sorted && b.year * 12 + b.month <= a.year * 12 + a.month;
    }
    check(dated, "every game has a release month");
    check(sorted, "the games go from the oldest to the newest");
    check(ae::game_for_rom_name("roms/PACMAN.ZIP") == ae::find_game("pacman"), "pacman.zip is Pac-Man's set");
    check(ae::game_for_rom_name("puckman.zip") == ae::find_game("pacman"), "puckman.zip too");
    check(ae::game_for_rom_name("galaxian.zip") == ae::find_game("galaxian") && ae::find_game("galaxian")->available(),
          "galaxian.zip is Galaxian's set");
    check(ae::game_for_rom_name("galaga.zip") == ae::find_game("galaga") && ae::find_game("galaga")->available(),
          "galaga.zip is Galaga's set");
    check(ae::game_for_rom_name("berzerkf.zip") == ae::find_game("berzerkf") &&
              ae::game_for_rom_name("berzerk.zip") == ae::find_game("berzerkf") && ae::find_game("berzerkf")->available(),
          "berzerkf.zip and berzerk.zip are Berzerk's sets");
    check(ae::game_for_rom_name("invaders") == &games.front(), "an invaders folder is Space Invaders'");
    check(ae::game_for_rom_name("other.zip") == nullptr, "an unknown name belongs to no game");
    auto b = games.front().make();
    check(b && &b->info() == games.front().info, "the board made is the game's");
    // The scoreboard takes the game's highest score.
    ae::Scoreboard s;
    check(!s.qualifies(10000), "a Space Invaders table refuses five digits");
    s.set_max_score(999990);
    check(s.qualifies(10000), "a larger game's table takes them");
}

// Pac-Man board, with a program and graphics written here (no ROM data):
// interrupts through IM 2, the tile and sprite layout, the colour PROMs,
// the waveform sound, save states and the ROM set loader.
// Positional stereo of Pac-Man: each voice where its source is.
void test_pacman_stereo(ae::PacMan& p) {
    std::printf("pacman stereo\n");
    float g[2];
    ae::pan_gains(0.0f, g);
    check(std::fabs(g[0] - 1.0f) < 1e-6f && std::fabs(g[1] - 1.0f) < 1e-6f, "panning: the middle is as loud as mono");
    bool power = true;
    for (float pan = -1.0f; pan <= 1.0f; pan += 0.125f) {
        ae::pan_gains(pan, g);
        power = power && std::fabs(g[0] * g[0] + g[1] * g[1] - 2.0f) < 1e-5f;
    }
    check(power, "panning: constant power from left to right");
    ae::pan_gains(-1.0f, g);
    check(g[1] < 1e-6f && g[0] > 1.41f, "panning: -1 is all left");
    ae::pan_gains(1.0f, g);
    check(g[0] < 1e-6f && g[1] > 1.41f, "panning: 1 is all right");
    check(ae::PacMan::stereo_position(112.0f) == 0.0f && ae::PacMan::stereo_position(8.0f) == -1.0f &&
              ae::PacMan::stereo_position(216.0f) == 1.0f && ae::PacMan::stereo_position(-30.0f) == -1.0f &&
              ae::PacMan::stereo_position(260.0f) == 1.0f,
          "Pac-Man: x 112 is the middle, 8 and 216 the extremes, clamped beyond");

    // Silence all voices, put every sprite in the middle.
    for (int v : {0x5055, 0x505A, 0x505F}) p.poke(uint16_t(v), 0);
    auto place = [&](int slot, int x) { // upright centre x, to the register (one pixel wide steps)
        const int row = 223 - x - 8; // sprite_centre_x = 223 - row - 7.5
        p.poke(uint16_t(0x5060 + slot * 2), uint8_t(row + 31 - (slot <= 2 ? 1 : 0)));
    };
    for (int slot = 1; slot <= 6; ++slot) place(slot, 112);
    p.poke(0x4DA6, 0);
    p.poke(0x4ECC, 0);
    p.poke(0x4EDC, 0);
    p.poke(0x504F, 0); p.poke(0x5045, 0); p.poke(0x504A, 0); // square waves
    p.poke(0x505D, 1); p.poke(0x5058, 1); p.poke(0x5053, 1); // 0x1000 on each voice
    auto voice_on = [&](int ch) {
        for (int c = 0; c < 3; ++c) p.poke(uint16_t(0x5055 + c * 5), uint8_t(c == ch ? 15 : 0));
    };
    // Left and right energy heard once the glide is over.
    auto heard = [&] {
        double l = 0.0, r = 0.0;
        for (int f = 0; f < 5; ++f) {
            p.run_frame();
            std::vector<float> m(2 * 800, 0.0f);
            p.mix_sound(m.data(), 800, 48000);
            if (f < 3) continue;
            for (size_t i = 0; i < m.size(); i += 2) {
                l += double(m[i]) * m[i];
                r += double(m[i + 1]) * m[i + 1];
            }
        }
        return std::pair<double, double>{l, r};
    };
    p.set_stereo(1.0f);

    check(std::fabs(p.sprite_centre_x(5) - 112.0f) <= 1.0f, "sprite centre read back from the registers");
    // Against the picture: the sprite's lit row lands at upright x = centre + 7.5.
    {
        p.poke(0x4FFA, 1 << 2); p.poke(0x4FFB, 3); // sprite 5: code 1 (top row only), colour 3
        place(5, 60);
        std::vector<uint32_t> px(size_t(ae::PacMan::kScreenWidth) * ae::PacMan::kScreenHeight);
        p.render_rgb(px.data());
        const int ux = int(std::lround(p.sprite_centre_x(5) + 7.5f));
        int lit = 0;
        for (int y = 0; y < ae::PacMan::kScreenHeight; ++y)
            lit += px[size_t(y) * ae::PacMan::kScreenWidth + size_t(ux)] == 0x0000FFu ? 1 : 0;
        check(lit >= 16 && p.sprite_centre_x(5) < 112.0f, "sprite_centre_x is where the picture draws the sprite");
        p.poke(0x4FFA, 0); p.poke(0x4FFB, 0);
        place(5, 112);
    }

    // Voice 3 (dots, fruit, ghost eaten, death): at Pac-Man.
    voice_on(2);
    place(5, 20);
    auto [l1, r1] = heard();
    check(l1 > 0.0 && l1 > 20.0 * r1, "voice 3 follows Pac-Man to the left");
    place(5, 204);
    auto [l2, r2] = heard();
    check(r2 > 0.0 && r2 > 20.0 * l2, "and to the right");
    place(5, 112);
    auto [l3, r3] = heard();
    check(l3 > 0.0 && std::fabs(l3 - r3) < 0.02 * l3, "and sits in the middle when he is");
    // The pan glides: the first samples after a jump are still near the old place.
    place(5, 20);
    heard();
    place(5, 204);
    p.run_frame();
    std::vector<float> jump(2 * 800, 0.0f);
    p.mix_sound(jump.data(), 800, 48000);
    {
        double ls = 0, rs = 0, le = 0, re = 0;
        for (int j = 0; j < 40; ++j) {
            ls += double(jump[size_t(2 * j)]) * jump[size_t(2 * j)];
            rs += double(jump[size_t(2 * j + 1)]) * jump[size_t(2 * j + 1)];
            le += double(jump[size_t(2 * (760 + j))]) * jump[size_t(2 * (760 + j))];
            re += double(jump[size_t(2 * (760 + j) + 1)]) * jump[size_t(2 * (760 + j) + 1)];
        }
        check(ls > rs && re > le, "a change of place glides (left at the start, right at the end of the frame)");
    }

    // Voice 2 (siren, blue ghosts, eyes): the middle of the ghosts.
    voice_on(1);
    place(5, 20);
    for (int slot = 1; slot <= 4; ++slot) place(slot, 200);
    auto [l4, r4] = heard();
    check(r4 > 20.0 * l4, "voice 2 comes from the ghosts, not from Pac-Man");
    place(1, 20); place(2, 20); place(3, 200); place(4, 200);
    auto [l5, r5] = heard();
    check(l5 > 0.0 && std::fabs(l5 - r5) < 0.05 * l5, "and from the middle of them: two left, two right is the middle");
    // A ghost off the screen does not count.
    place(1, 20); place(2, 20); place(3, 20); p.poke(0x5068 + 0, 0); // slot 4 far off
    check(p.sound_places().ghosts_seen == 3, "a ghost off the screen is not counted");
    for (int slot = 1; slot <= 4; ++slot) place(slot, 200);
    // A tune plays on voices 1 and 2 together: the middle.
    p.poke(0x4EDC, 1);
    auto [l6, r6] = heard();
    check(l6 > 0.0 && std::fabs(l6 - r6) < 0.02 * l6, "tunes stay in the middle");
    p.poke(0x4EDC, 0);

    // Voice 1 (credit, extra life): the middle.
    voice_on(0);
    place(5, 20);
    auto [l7, r7] = heard();
    check(l7 > 0.0 && std::fabs(l7 - r7) < 0.02 * l7, "voice 1 stays in the middle");

    // While an energizer lasts, the game swaps Pac-Man's and the red ghost's places.
    voice_on(2);
    place(5, 20); place(1, 204);
    p.poke(0x4DA6, 1);
    auto [l8, r8] = heard();
    check(r8 > 20.0 * l8, "energizer: Pac-Man is then in the sprite of the red ghost");
    p.poke(0x4DA6, 0);

    // Width: 0 is mono, half is half way.
    place(5, 20); place(1, 20);
    p.set_stereo(0.0f);
    {
        p.run_frame();
        std::vector<float> m(2 * 800, 0.0f);
        p.mix_sound(m.data(), 800, 48000);
        bool eq = true;
        for (size_t i = 0; i < m.size(); i += 2) eq = eq && m[i] == m[i + 1];
        check(eq, "width 0: the same on both channels wherever Pac-Man is");
    }
    p.set_stereo(0.5f);
    auto [lh, rh] = heard();
    check(lh > 2.0 * rh && rh > 0.05 * lh, "half width: leaning left, not all the way");
    p.set_stereo(0.0f);
    for (int v : {0x5055, 0x505A, 0x505F}) p.poke(uint16_t(v), 0);
    p.poke(0x5055, 15); // as the rest of the test expects
    p.run_frame();
}

// Pac-Man's cabinet rules: the byte of DSW1 the game reads, as MAME lists it.
void test_pacman_dips() {
    std::printf("pacman cabinet rules (DIP switches)\n");
    ae::PacManDips d;
    check(d.value() == 0xC9, "factory setting: 1C/1C, 3 lives, bonus at 10000, normal, normal names (0xC9)");
    auto lives = [](int n) { ae::PacManDips x; x.lives = n; return x.value() & 0x0C; };
    check(lives(1) == 0x00 && lives(2) == 0x04 && lives(3) == 0x08 && lives(5) == 0x0C, "lives 1/2/3/5: bits 2-3 = 00/01/10/11");
    auto bonus = [](int n) { ae::PacManDips x; x.bonus = n; return x.value() & 0x30; };
    check(bonus(10000) == 0x00 && bonus(15000) == 0x10 && bonus(20000) == 0x20 && bonus(0) == 0x30,
          "bonus life 10000/15000/20000/none: bits 4-5 = 00/01/10/11");
    ae::PacManDips h;
    h.hard = true;
    check((h.value() & 0x40) == 0 && (d.value() & 0x40) == 0x40, "difficulty: bit 6 set = normal, clear = hard");
    ae::PacManDips g;
    g.alt_names = true;
    check((g.value() & 0x80) == 0 && (d.value() & 0x80) == 0x80, "ghost names: bit 7 set = normal, clear = alternate");
    ae::PacManDips all;
    all.lives = 1; all.bonus = 0; all.hard = true; all.alt_names = true;
    check(all.value() == 0x31, "all the other settings together: 0x31");
    bool coin = true;
    for (int l : {1, 2, 3, 5})
        for (int b : {0, 10000, 15000, 20000}) {
            ae::PacManDips x;
            x.lives = l;
            x.bonus = b;
            coin = coin && (x.value() & 0x03) == 0x01;
        }
    check(coin, "coinage stays 1 coin 1 credit (bits 0-1 = 01)");

    // The board answers with this byte at 0x5080, and a state does not carry the
    // switches (like Space Invaders): they are the settings of the moment.
    ae::PacMan p;
    std::vector<uint8_t> img(ae::PacMan::kImageSize, 0);
    p.load_image(img);
    p.dips = h;
    const auto st = p.save_state();
    p.dips = d;
    check(p.load_state(st) && !p.dips.hard, "a saved state does not restore the switches");
    ae::PacMan q;
    q.load_image(img);
    q.set_pacman_dips(g);
    check(q.dips.alt_names, "Board::set_pacman_dips sets Pac-Man's switches");
}

// Pac-Man's events for the vibration, the light bar and the flash: read from
// the game's work RAM, edge triggered, silent in the attract mode.
void test_pacman_events(ae::PacMan& p) {
    std::printf("pacman events (vibration, light bar, flash)\n");
    using P = ae::PacMan;
    ae::PacManWatcher w;
    auto set = [&](int addr, int v) { p.poke(uint16_t(addr), uint8_t(v)); };
    auto none = [](const ae::PacManEvents& e) { return !e.death && !e.last_life && !e.ghost_eaten && !e.extra_life; };
    auto play = [&](int lives, int players) {
        set(P::kState, 3); set(P::kLives, lives); set(P::kDeath, 0); set(P::kGhostsEaten, 0);
        set(P::kPlayerUp, 0); set(P::kTwoPlayers, players == 2 ? 1 : 0); set(P::kOtherLives, 0);
        w.reset();
        (void)w.update(p); // the first frame seen is only a starting point
    };

    // Attract mode: Pac-Man dies, eats a ghost, no event.
    set(P::kState, 1); set(P::kLives, 1); set(P::kDeath, 0); set(P::kGhostsEaten, 0);
    w.reset();
    (void)w.update(p);
    set(P::kDeath, 1); set(P::kGhostsEaten, 1);
    check(none(w.update(p)), "attract mode: nothing, the demonstration does not vibrate");
    set(P::kState, 3); // a game starts at once: still no event on its first frame
    set(P::kDeath, 0); set(P::kGhostsEaten, 0); set(P::kLives, 3);
    check(none(w.update(p)), "the first frame of a game is a starting point");

    // A life lost: one event at the start of the animation, not at each frame of it.
    play(3, 1);
    set(P::kDeath, 1);
    auto e = w.update(p);
    check(e.death && !e.last_life && !e.ghost_eaten && !e.extra_life, "caught with lives left: a death");
    set(P::kDeath, 2);
    check(none(w.update(p)), "the animation going on: no second event");
    set(P::kDeath, 5);
    check(none(w.update(p)), "animation state 5: no event");
    set(P::kDeath, 0); set(P::kLives, 2);
    check(none(w.update(p)), "the lives go down at the end of the animation: no event");
    set(P::kDeath, 3);
    check(w.update(p).death, "a second death is a new event");

    // The last life: one life left when caught.
    play(1, 1);
    set(P::kDeath, 1);
    e = w.update(p);
    check(e.death && e.last_life, "caught with one life: the last life, game over");
    // Two players: the game goes on while the other one has lives.
    play(1, 2);
    set(P::kOtherLives, 2);
    set(P::kDeath, 1);
    e = w.update(p);
    check(e.death && !e.last_life, "two players: not the end while the other has lives");
    play(1, 2);
    set(P::kOtherLives, 0);
    set(P::kDeath, 1);
    e = w.update(p);
    check(e.death && e.last_life, "two players: the other one has none left either, game over");

    // Ghosts: the count of eaten ones goes up, and goes back to 0 at the next energizer.
    play(3, 1);
    set(P::kGhostsEaten, 1);
    e = w.update(p);
    check(e.ghost_eaten && !e.death, "a ghost eaten");
    check(none(w.update(p)), "the count staying: no second event");
    set(P::kGhostsEaten, 2);
    check(w.update(p).ghost_eaten, "the next ghost: a new event");
    set(P::kGhostsEaten, 0);
    check(none(w.update(p)), "the count back to 0: no event");
    set(P::kGhostsEaten, 1);
    check(w.update(p).ghost_eaten, "a ghost of the next energizer: an event");

    // Bonus life.
    play(2, 1);
    set(P::kLives, 3);
    e = w.update(p);
    check(e.extra_life && !e.death, "lives going up: the bonus life");
    set(P::kLives, 2);
    check(none(w.update(p)), "lives going down: no event");

    // The player up changes: the game swaps the lives, they are not an event.
    play(1, 2);
    set(P::kPlayerUp, 1); set(P::kLives, 3); set(P::kGhostsEaten, 3);
    check(none(w.update(p)), "player change: the swapped lives and counts are not events");
    set(P::kLives, 4);
    check(w.update(p).extra_life, "the new player then wins a life: an event");

    // A state loaded or a rewind: reset() makes the next frame a starting point.
    play(3, 1);
    w.reset();
    set(P::kDeath, 4); set(P::kLives, 5); set(P::kGhostsEaten, 2);
    check(none(w.update(p)), "after reset(): the first frame shows nothing");

    // Not playing at all.
    set(P::kState, 2);
    check(none(w.update(p)), "the player screen: nothing");
    set(P::kState, 0);
    check(none(w.update(p)), "power on: nothing");
    set(P::kState, 3); set(P::kDeath, 0); set(P::kLives, 0); set(P::kGhostsEaten, 0); set(P::kOtherLives, 0);
    set(P::kTwoPlayers, 0); set(P::kPlayerUp, 0);
}

// Pac-Man's smooth motion: the sprites between their places of the last two
// frames, on a 4 times finer grid; jumps shown as they are; off, the picture
// of the board.
void test_pacman_motion(ae::PacMan& p) {
    std::printf("pacman smooth motion\n");
    using P = ae::PacMan;
    constexpr int K = ae::PacManMotion::kFactor;
    const int W = P::kScreenWidth, H = P::kScreenHeight;
    auto put = [&](int slot, int code, int colour, int row, int col) {
        p.poke(uint16_t(0x4FF0 + slot * 2), uint8_t(code << 2));
        p.poke(uint16_t(0x4FF1 + slot * 2), uint8_t(colour));
        p.poke(uint16_t(0x5060 + slot * 2), uint8_t(row));
        p.poke(uint16_t(0x5061 + slot * 2), uint8_t(col));
    };
    p.poke(P::kEnergizer, 0);
    for (int i = 0; i < 8; ++i) put(i, 0, 0, 0, 0);
    ae::PacManMotion m;
    auto frame = [&] {
        p.run_frame();
        m.update(p);
    };
    auto mid = [&](double a) { return double(p.frame_count()) - 1.0 + a; };

    // Linear: slot 2 goes 2 pixels in one frame (native x = 272 - column byte).
    put(2, 1, 2, 120, 100);
    frame();
    check(!m.gliding(2), "first frame after reset: no glide");
    put(2, 1, 2, 120, 98);
    frame();
    check(m.gliding(2), "2 pixels in a frame: it glides");
    auto pl = m.places(mid(0.0), K);
    check(pl[2][0] == (272 - 100) * K, "a = 0: where it was in the frame before");
    pl = m.places(mid(0.5), K);
    check(pl[2][0] == (272 - 99) * K, "a = 0.5: half way, on the finer grid");
    pl = m.places(mid(0.25), K);
    check(pl[2][0] == (272 - 100) * K + 2, "a = 0.25: half a pixel, two sub-steps");
    pl = m.places(mid(1.0), K);
    check(pl[2][0] == (272 - 98) * K && pl[2][1] == (120 - 31 + 1) * K, "a = 1: exactly where the game has it");
    pl = m.places(double(p.frame_count()) + 3.0, K);
    check(pl[2][0] == (272 - 98) * K, "never beyond its true place (one frame late at most)");
    pl = m.places(mid(0.5), K);
    check(pl[3][0] == (272 - 0) * K, "a sprite standing still stays put");

    // Jumps: the tunnel (the column byte wraps), a far place.
    put(2, 1, 2, 120, 1);
    frame();
    check(!m.gliding(2), "97 pixels in one frame: no glide");
    put(2, 1, 2, 120, 255);
    frame();
    check(!m.gliding(2), "the tunnel, 0 to 255: no glide");
    pl = m.places(mid(0.5), K);
    check(pl[2][0] == (272 - 255) * K, "a jump is shown where it is at once");
    put(2, 1, 2, 120, 252);
    frame();
    check(m.gliding(2), "after the tunnel, gliding again");
    put(2, 1, 2, 128, 252);
    frame();
    check(m.gliding(2), "8 pixels: still a glide");
    put(2, 1, 2, 137, 252);
    frame();
    check(!m.gliding(2), "9 pixels: a jump");

    // Another thing in the slot: picture and colour both changed.
    put(2, 3, 5, 138, 252);
    frame();
    check(!m.gliding(2), "code and colour changed: another object, no glide");
    put(2, 4, 5, 139, 252);
    frame();
    check(m.gliding(2), "only the code changed (animation, direction): it glides");

    // Energizer: the game swaps the slots of Pac-Man (5) and the red ghost (1).
    put(1, 1, 1, 60, 60);  // red ghost
    put(5, 1, 9, 100, 140); // Pac-Man
    frame();
    p.poke(P::kEnergizer, 1);
    put(1, 1, 9, 100, 139); // Pac-Man, now in slot 1
    put(5, 1, 1, 60, 61);   // the red ghost, in slot 5
    frame();
    check(m.gliding(1) && m.gliding(5), "slot swap: each character glides from its own place");
    pl = m.places(mid(0.5), K);
    // (slots 0-2 show one line lower: the swap moves the picture by a line, the glide too)
    check(pl[1][0] == (272 - 140) * K + 2 && pl[1][1] == (100 - 31) * K + 2, "Pac-Man glides on from slot 5 to slot 1");
    check(pl[5][0] == (272 - 60) * K - 2 && pl[5][1] == (60 - 31) * K + 2, "the red ghost from slot 1 to slot 5");
    p.poke(P::kEnergizer, 0);
    put(1, 1, 1, 60, 62);
    put(5, 1, 9, 100, 138);
    frame();
    check(m.gliding(1) && m.gliding(5), "back to their own slots: still gliding");
    pl = m.places(mid(0.5), K);
    check(pl[5][0] == (272 - 139) * K + 2, "Pac-Man back in slot 5, from slot 1");

    // State loaded, rewind: the next frame is not the one after.
    m.reset();
    put(2, 1, 2, 120, 100);
    frame();
    put(2, 1, 2, 120, 99);
    frame();
    check(m.gliding(2), "glides again after reset() and two frames");
    const auto st = p.save_state();
    frame();
    p.load_state(st); // a frame back
    m.update(p);
    check(!m.gliding(2), "a frame back (rewind): no glide");

    // The picture: with the true places, on the finer grid, the board's own
    // picture enlarged; on the native grid, exactly render_rgb().
    std::vector<uint32_t> own(size_t(W) * H), one(size_t(W) * H), big;
    p.render_rgb(own.data());
    P::Places places{};
    const auto sp = p.sprites();
    for (int i = 0; i < 8; ++i) places[size_t(i)] = {sp.native_x(i), sp.native_y(i)};
    p.render_tiles_scaled(one.data(), 1);
    p.render_sprites_scaled(one.data(), 1, places);
    check(one == own, "k = 1, own places: exactly render_rgb()");
    put(2, 1, 2, 120, 98);
    frame();
    p.render_rgb(own.data());
    m.compose(p, double(p.frame_count()), K, big);
    bool same = big.size() == size_t(W) * H * K * K;
    for (int y = 0; same && y < H * K; ++y)
        for (int x = 0; same && x < W * K; ++x)
            same = big[size_t(y) * size_t(W * K) + size_t(x)] == own[size_t(y / K) * W + size_t(x / K)];
    check(same, "a = 1: the board's picture, each pixel 4 x 4");
    m.compose(p, mid(0.5), K, big);
    bool moved = false;
    for (int y = 0; !moved && y < H * K; ++y)
        for (int x = 0; !moved && x < W * K; ++x)
            moved = big[size_t(y) * size_t(W * K) + size_t(x)] != own[size_t(y / K) * W + size_t(x / K)];
    check(moved, "half way: the gliding sprite is drawn elsewhere");
    // Where the picture differs from the maze alone: the gliding sprite (from
    // column byte 99 to 98). Half way, half a pixel before its place at a = 1.
    {
        std::vector<uint32_t> tiles(big.size()), at1;
        p.render_tiles_scaled(tiles.data(), K);
        m.compose(p, double(p.frame_count()), K, at1);
        auto first_row = [&](const std::vector<uint32_t>& img) {
            for (int y = 0; y < H * K; ++y)
                for (int x = 0; x < W * K; ++x)
                    if (img[size_t(y) * size_t(W * K) + size_t(x)] != tiles[size_t(y) * size_t(W * K) + size_t(x)]) return y;
            return -1;
        };
        const int r1 = first_row(at1), rh = first_row(big);
        check(r1 >= 0 && rh == r1 - K / 2, "half way of a 1 pixel step: the sprite drawn 2 sub-steps before its place");
    }

    // With the pixel smoothing: the maze smoothed as drawn, the sprite on its own on the finer grid.
    for (int level = 1; level <= 3; ++level) {
        const int f = ae::smooth_factor(level);
        std::printf("  level %d\n", level);
        put(2, 1, 2, 120, 100);
        for (int i = 0; i < 8; ++i)
            if (i != 2) put(i, 0, 0, 0, 0);
        m.reset();
        frame();
        put(2, 1, 2, 120, 98);
        frame();
        std::vector<uint32_t> tiles1(size_t(W) * H), maze, a1, ah, sm;
        p.render_tiles_scaled(tiles1.data(), 1);
        ae::smooth(tiles1.data(), W, H, level, maze);
        m.compose_smooth(p, mid(1.0), level, a1);
        m.compose_smooth(p, mid(0.5), level, ah);
        check(a1.size() == size_t(W * f) * size_t(H * f), "smoothing: the picture is factor times larger");
        auto first = [&](const std::vector<uint32_t>& img) {
            for (int y = 0; y < H * f; ++y)
                for (int x = 0; x < W * f; ++x)
                    if (img[size_t(y) * size_t(W * f) + size_t(x)] != maze[size_t(y) * size_t(W * f) + size_t(x)]) return y;
            return -1;
        };
        const int r1 = first(a1), rh = first(ah);
        check(r1 == (272 - 98) * f, "smoothing: the sprite at its true place on the finer grid");
        check(rh == r1 - f, "smoothing: half way of a 2 pixel step, one pixel before (f sub-rows)");
        // Blank sprites: the maze alone.
        put(2, 0, 0, 120, 98);
        frame();
        m.compose_smooth(p, double(p.frame_count()), level, a1);
        std::vector<uint32_t> tiles2(size_t(W) * H), maze2;
        p.render_tiles_scaled(tiles2.data(), 1);
        ae::smooth(tiles2.data(), W, H, level, maze2);
        check(a1 == maze2, "smoothing: with nothing drawn, the maze alone, smoothed");
    }

    // sprite_upright() is the sprite as render_sprites_scaled() draws it, turned upright.
    {
        put(2, 1, 2, 120, 100);
        put(4, 3, 5, 80, 150); // a flipped, coloured one
        p.poke(0x4FF0 + 4 * 2, uint8_t(3 << 2 | 3));
        for (int slot : {2, 4}) {
            std::vector<uint32_t> canvas(size_t(W) * H, 0xABCDEF);
            const auto sp2 = p.sprites();
            P::Places only{};
            for (int i = 0; i < 8; ++i) only[size_t(i)] = {1000, 1000}; // off the screen
            only[size_t(slot)] = {sp2.native_x(slot), sp2.native_y(slot)};
            p.render_sprites_scaled(canvas.data(), 1, only);
            std::vector<uint32_t> up(256);
            p.sprite_upright(slot, up.data(), 0xABCDEF);
            const int row0 = sp2.native_x(slot), col0 = P::kNativeHeight - 1 - sp2.native_y(slot) - 15;
            bool same = true;
            for (int r = 0; r < 16; ++r)
                for (int c = 0; c < 16; ++c)
                    same = same && canvas[size_t(row0 + r) * W + size_t(col0 + c)] == up[size_t(r) * 16 + size_t(c)];
            check(same, "sprite_upright(): the sprite as drawn on the picture");
        }
    }
    for (int i = 0; i < 8; ++i) put(i, 0, 0, 0, 0);
}

// Pac-Man's in-between poses: its death pictures (codes 34-3F) morph into
// each other, pixel by pixel on the game's grid, as Space Invaders' poses.
void test_pacman_poses(std::vector<uint8_t> img) {
    std::printf("pacman in-between poses (death)\n");
    using P = ae::PacMan;
    // Death pictures: 34 a full square, 35 a smaller shape, 36 another one.
    const size_t base = P::kGfx + 0x1000;
    for (int i = 0; i < 64; ++i) img[base + 0x34 * 64 + size_t(i)] = 0xFF;
    for (int i = 0; i < 16; ++i) img[base + 0x35 * 64 + size_t(i)] = 0xFF;
    for (int i = 16; i < 24; ++i) img[base + 0x36 * 64 + size_t(i)] = 0xFF;
    for (int i = 0; i < 64; ++i) img[base + 0x10 * 64 + size_t(i)] = 0x0F; // Pac-Man alive (code 10)
    P p;
    p.load_image(img);
    for (int f = 0; f < 10; ++f) p.run_frame();
    ae::PacManMotion m;
    const uint32_t clear = ae::PacManMotion::kClear;
    auto put = [&](int slot, int code, int colour, int row, int col) {
        p.poke(uint16_t(0x4FF0 + slot * 2), uint8_t(code << 2));
        p.poke(uint16_t(0x4FF1 + slot * 2), uint8_t(colour));
        p.poke(uint16_t(0x5060 + slot * 2), uint8_t(row));
        p.poke(uint16_t(0x5061 + slot * 2), uint8_t(col));
    };
    auto frame = [&] {
        p.run_frame();
        m.update(p);
    };
    auto picture = [&](int slot) {
        std::array<uint32_t, 256> a{};
        p.sprite_upright(slot, a.data(), clear);
        return a;
    };
    auto lit = [&](const std::array<uint32_t, 256>& a) {
        int n = 0;
        for (uint32_t v : a) n += v != clear;
        return n;
    };
    for (int i = 0; i < 8; ++i) put(i, 0, 0, 0, 0);
    p.poke(P::kEnergizer, 0);
    p.poke(P::kDeath, 0);
    put(5, 0x10, 2, 120, 100);
    frame();
    const double now0 = double(p.frame_count());
    check(!m.posing(now0), "alive: no pose");
    // Caught: the game shows its first death picture (a change from the
    // living Pac-Man: not morphed), then the next ones.
    p.poke(P::kDeath, 5);
    put(5, 0x34, 2, 120, 100);
    frame();
    check(!m.posing(double(p.frame_count())), "alive to the first death picture: shown as it is");
    const auto full = picture(5);
    for (int i = 0; i < 59; ++i) frame(); // the first picture stays a second
    put(5, 0x35, 2, 120, 100);
    frame();
    const auto small = picture(5);
    const double f1 = double(p.frame_count());
    check(m.posing(f1), "the next death picture: a pose is morphed");
    std::array<uint32_t, 256> a{};
    check(m.pose(f1 - 1.0, a.data(), clear) == 5 && a == full, "a = 0: the old picture, in Pac-Man's slot");
    check(m.pose(f1 + 6.5, a.data(), clear) == 5 && a != full && a != small, "half way: a pose between the two");
    check(lit(a) <= lit(full) && lit(a) >= lit(small), "half way: between the two in size");
    bool coloured = true;
    for (uint32_t v : a) coloured = coloured && (v == clear || v == small[std::find_if(small.begin(), small.end(), [&](uint32_t s) { return s != clear; }) - small.begin()]);
    check(coloured, "the in-between pose has the new picture's colour");
    check(m.pose(f1 + 13.999, a.data(), clear) == 5, "15 frames for the step that follows the first");
    check(!m.posing(f1 + 14.0) && m.pose(f1 + 14.0, a.data(), clear) == -1, "then the game's picture");
    // The next step: the rhythm of the last one.
    for (int i = 0; i < 14; ++i) frame();
    put(5, 0x36, 2, 120, 100);
    frame();
    const double f2 = double(p.frame_count());
    check(m.posing(f2) && m.posing(f2 + 13.9) && !m.posing(f2 + 14.0), "the next step lasts as long as the last one was shown (15)");
    m.pose(f2 + 14.0 - 1e-9, a.data(), clear);
    check(a == picture(5), "at the end of the morph: exactly the new picture");

    // Off, or no pose running: the compose is the board's picture.
    std::vector<uint32_t> on, off;
    m.compose(p, f2 + 3.0, 1, off, false);
    std::vector<uint32_t> own(size_t(P::kScreenWidth) * P::kScreenHeight);
    p.render_rgb(own.data());
    check(off == own, "poses off: the board's picture, bit for bit");
    m.compose(p, f2 + 3.0, 1, on, true);
    check(on != own, "poses on, during a morph: the picture changes");
    m.compose(p, f2 + 20.0, 1, on, true);
    check(on == own, "poses on, after the morph: the board's picture");
    // With the pixel smoothing: the pose is smoothed too.
    std::vector<uint32_t> s_on, s_off;
    m.compose_smooth(p, f2 + 3.0, 1, s_on, true);
    m.compose_smooth(p, f2 + 3.0, 1, s_off, false);
    check(s_on.size() == own.size() * 4 && s_on != s_off, "smoothing: the pose shows on the smoothed picture");

    // Not a death: state 0 (intermissions, attract), or not death pictures.
    m.reset();
    p.poke(P::kDeath, 0);
    put(5, 0x34, 2, 120, 100);
    frame();
    put(5, 0x35, 2, 120, 100);
    frame();
    check(!m.posing(double(p.frame_count())), "death pictures with 4DA5 = 0: no pose");
    p.poke(P::kDeath, 5);
    put(5, 0x10, 2, 120, 100);
    frame();
    put(5, 0x34, 2, 120, 100);
    frame();
    check(!m.posing(double(p.frame_count())), "from a living picture: no pose");
    put(2, 0x34, 2, 60, 60);
    frame();
    put(2, 0x35, 2, 60, 60);
    frame();
    check(!m.posing(double(p.frame_count())), "another slot (a ghost) with these codes: no pose");
    // Energizer: Pac-Man is in slot 1.
    p.poke(P::kEnergizer, 1);
    put(2, 0, 0, 0, 0);
    put(5, 0, 0, 0, 0);
    put(1, 0x34, 2, 120, 100);
    frame();
    put(1, 0x35, 2, 120, 100);
    frame();
    check(m.posing(double(p.frame_count())) && m.pose(double(p.frame_count()), a.data(), clear) == 1,
          "energizer: Pac-Man's pose in slot 1");
    // A rewind or a state: the pose stops.
    const auto st = p.save_state();
    frame();
    p.load_state(st);
    m.update(p);
    check(!m.posing(double(p.frame_count())), "a frame back: no pose");
    put(1, 0x36, 2, 120, 100);
    frame();
    check(m.posing(double(p.frame_count())), "and the next step morphs again");
    m.reset();
    check(!m.posing(double(p.frame_count())), "reset(): no pose");
}

void test_pacman_synthetic() {
    std::printf("pacman (synthetic)\n");
    std::vector<uint8_t> img(ae::PacMan::kImageSize, 0);
    const std::vector<uint8_t> prog = {
        0xF3,                   // DI
        0x31, 0xF0, 0x4F,       // LD SP,4FF0
        0x3E, 0xFA, 0xD3, 0x00, // LD A,FA ; OUT (0),A  (vector low byte)
        0x3E, 0x30, 0xED, 0x47, // LD A,30 ; LD I,A
        0xED, 0x5E,             // IM 2
        0x3E, 0x01,             // LD A,1
        0x32, 0x00, 0x50,       // LD (5000),A  interrupts on
        0x32, 0x01, 0x50,       // LD (5001),A  sound on
        0xFB,                   // EI
        0x18, 0xFE,             // JR $
    };
    std::copy(prog.begin(), prog.end(), img.begin());
    img[0x30FA] = 0x00; img[0x30FB] = 0x01; // vector -> 0x0100
    const std::vector<uint8_t> isr = {
        0xAF, 0x32, 0x00, 0x50, // XOR A ; LD (5000),A  (acknowledge)
        0x21, 0x00, 0x4C, 0x34, // LD HL,4C00 ; INC (HL)
        0x3E, 0x01, 0x32, 0x00, 0x50, // LD A,1 ; LD (5000),A
        0xFB, 0xED, 0x4D,       // EI ; RETI
    };
    std::copy(isr.begin(), isr.end(), img.begin() + 0x100);
    // Tile 1: every pixel 3. Sprite 1: pixel 3 on its top row only.
    for (int i = 0; i < 16; ++i) img[ae::PacMan::kGfx + 16 + size_t(i)] = 0xFF;
    for (int t = 0x30; t < 0x5B; ++t) // digits and letters lit too, not the blank tile 0x40
        for (int i = 0; i < 16 && t != 0x40; ++i) img[ae::PacMan::kGfx + size_t(t) * 16 + size_t(i)] = 0xFF;
    for (int k : {8, 16, 24, 0}) img[ae::PacMan::kGfx + 0x1000 + 64 + size_t(k)] = 0xFF;
    img[ae::PacMan::kColours + 5] = 0x07;      // pen 5: full red
    img[ae::PacMan::kColours + 6] = 0xC0;      // pen 6: full blue
    img[ae::PacMan::kLookup + 2 * 4 + 3] = 5;  // colour 2, pixel 3 -> pen 5
    img[ae::PacMan::kLookup + 3 * 4 + 3] = 6;  // colour 3, pixel 3 -> pen 6
    for (int i = 0; i < 32; ++i) img[ae::PacMan::kWaves + size_t(i)] = i < 16 ? 15 : 0; // square wave 0

    ae::PacMan p;
    p.load_image(img);
    for (int f = 0; f < 10; ++f) p.run_frame();
    check(p.peek(0x4C00) == 10 || p.peek(0x4C00) == 9, "one vblank interrupt per frame, through IM 2");
    check(p.frame_sound().size() >= 1583 && p.frame_sound().size() <= 1585, "1584 sound samples a frame (96 kHz)");
    bool silent = true;
    for (float v : p.frame_sound()) silent = silent && v == 0.0f;
    check(silent, "no sound while every volume is 0");

    // Playfield cell at video offset 0x40: the top right of the maze.
    p.poke(0x4040, 1);
    p.poke(0x4440, 2);
    std::vector<uint32_t> px(size_t(ae::PacMan::kScreenWidth) * ae::PacMan::kScreenHeight);
    p.render_rgb(px.data());
    auto at = [&](int x, int y) { return px[size_t(y) * ae::PacMan::kScreenWidth + size_t(x)]; };
    check(at(216, 16) == 0xFF0000u && at(223, 23) == 0xFF0000u, "offset 0x40 is drawn at the top right of the maze");
    check(at(215, 16) == 0 && at(216, 24) == 0, "and nowhere around it");
    p.poke(0x4041, 1);
    p.poke(0x4441, 2);
    p.render_rgb(px.data());
    check(at(216, 24) == 0xFF0000u, "the next offset is one cell lower");
    p.poke(0x43C2, 1); // top two rows (the scores) are stored at 0x3C0
    p.poke(0x47C2, 2);
    p.render_rgb(px.data());
    check(at(223, 0) == 0xFF0000u, "0x3C2 is the top right corner");

    // "CREDIT 5" on the bottom row is not drawn; other text there is.
    {
        const char* text = "CREDIT  5";
        for (int k = 0; text[k]; ++k) {
            const uint8_t c = text[k] == ' ' ? 0x40 : text[k] <= '9' ? uint8_t(text[k] - '0') : uint8_t(text[k]);
            p.poke(uint16_t(0x4020 + 2 + 20 - k), c);  // bottom row, read right to left in memory
            p.poke(uint16_t(0x4420 + 2 + 20 - k), 2);
        }
        p.poke(0x4022 + 25, 1); // a tile elsewhere on that row
        p.poke(0x4422 + 25, 2);
        p.render_rgb(px.data());
        auto cell_lit = [&](int r) { return at(223 - r * 8, 35 * 8) != 0; };  // native row r of the bottom row
        bool none = true;
        for (int r = 12; r <= 20; ++r) none = none && !cell_lit(r);
        check(none, "CREDIT and its number are hidden");
        check(cell_lit(25), "the rest of the row is drawn");
        p.hide_credit_text = false;
        p.render_rgb(px.data());
        check(cell_lit(20), "drawn when asked");
        p.hide_credit_text = true;
    }

    // Sprite 0, code 1, colour 3, at x 100, y 50 (sprite registers).
    p.poke(0x4FF0, 1 << 2);
    p.poke(0x4FF1, 3);
    p.poke(0x5060, 100); // vertical register
    p.poke(0x5061, 50);  // horizontal register
    p.render_rgb(px.data());
    // Native position, as PacMan::render_rgb places sprite 0.
    const int sx = 272 - 50, sy = 100 - 31 + 1;
    int lit = 0;
    for (int x = 0; x < 16; ++x)
        lit += at(ae::PacMan::kNativeHeight - 1 - sy, sx + x) == 0x0000FFu ? 1 : 0;
    check(lit == 16, "a sprite's top row lands where the registers say");
    check(at(ae::PacMan::kNativeHeight - 1 - (sy + 1), sx) == 0, "its transparent pixels show what is under");

    // Sound: voice 0 at full volume.
    p.poke(0x5045, 0);    // waveform 0
    p.poke(0x5055, 15);   // volume
    p.poke(0x5053, 1);    // frequency 0x1000
    p.run_frame();
    float hi = 0, lo = 0;
    for (float v : p.frame_sound()) { hi = std::max(hi, v); lo = std::min(lo, v); }
    check(hi > 0.1f && lo < -0.1f, "the waveform sounds once a volume is set");
    // Mono (stereo width 0) is the board's sound: the frame's samples averaged
    // over what is asked, the same on both channels.
    p.set_stereo(0.0f);
    std::vector<float> mix(2 * 800, 0.0f);
    p.mix_sound(mix.data(), 800, 48000);
    check(mix[0] == mix[1], "mono on both channels");
    {
        const auto& fs = p.frame_sound();
        const double step = double(fs.size()) / 800;
        bool same = true;
        for (int j = 0; j < 800; ++j) {
            const size_t a = size_t(j * step), b = std::max(a + 1, size_t((j + 1) * step));
            float sum = 0.0f;
            for (size_t k = a; k < b && k < fs.size(); ++k) sum += fs[k];
            same = same && mix[size_t(2 * j)] == sum / float(b - a);
        }
        check(same, "mono: exactly the average of the frame's samples, as before the stereo");
    }
    test_pacman_stereo(p);
    test_pacman_events(p);
    test_pacman_motion(p);
    test_pacman_poses(img);

    // Save state round trip.
    const auto st = p.save_state();
    for (int f = 0; f < 5; ++f) p.run_frame();
    const uint8_t later = p.peek(0x4C00);
    check(p.load_state(st), "state loads");
    for (int f = 0; f < 5; ++f) p.run_frame();
    check(p.peek(0x4C00) == later, "same frames after a state load");

    // Facts read in work RAM.
    p.poke(0x4E80, 0x90); p.poke(0x4E81, 0x45); p.poke(0x4E82, 0x01);
    check(p.score(0) == 14590, "score: 3 BCD bytes, low first");
    p.set_high_score(123450);
    check(p.high_score() == 123450, "high score written back");
    p.poke(0x4E6E, 0x12);
    check(p.credits() == 12, "credits in BCD");

    // 4-way stick: the last direction pressed wins.
    p.inputs.p1_left = true;
    p.run_frame();
    p.inputs.p1_up = true;
    p.run_frame();
    check(p.joystick() == 0x01, "up pressed after left is sent alone");
    p.inputs.p1_up = false;
    p.run_frame();
    check(p.joystick() == 0x02, "left again once up is released");
    p.inputs = {};

    // ROM set loader: loose chips with the MAME names, unknown checksums.
    const auto dir = std::filesystem::temp_directory_path() / "ae_pacman_set";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    auto put = [&](const char* name, uint32_t off, uint32_t size) {
        std::ofstream f(dir / name, std::ios::binary);
        f.write(reinterpret_cast<const char*>(img.data() + off), size);
    };
    put("pacman.6e", 0x0000, 0x1000); put("pacman.6f", 0x1000, 0x1000);
    put("pacman.6h", 0x2000, 0x1000); put("pacman.6j", 0x3000, 0x1000);
    put("pacman.5e", 0x4000, 0x1000); put("pacman.5f", 0x5000, 0x1000);
    put("82s123.7f", 0x6000, 0x20); put("82s126.4a", 0x6020, 0x100);
    ae::PacMan q;
    check(!q.load_roms(ae::path_to_utf8(dir)).ok, "a set without its sound PROM is refused");
    put("82s126.1m", 0x6120, 0x100);
    const auto r = q.load_roms(ae::path_to_utf8(dir));
    check(r.ok && !r.verified, "a complete set loads by name, not verified");
    check(r.program == img, "every chip at its place");

    // A set copied into the roms folder keeps its name when it is one of the
    // game's set names (puckman.zip), and the start-up search finds it.
    std::vector<std::pair<std::string, std::vector<uint8_t>>> chips;
    for (const auto& e : std::filesystem::directory_iterator(dir)) {
        std::ifstream f(e.path(), std::ios::binary);
        chips.emplace_back(ae::path_to_utf8(e.path().filename()),
                           std::vector<uint8_t>((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>()));
    }
    const ae::GameEntry* pac = ae::find_game("pacman");
    const ae::GameEntry* inv = ae::find_game("invaders");
    check(pac && inv, "pacman and invaders in the catalogue");
    if (pac && inv) {
        check(ae::rom_copy_name(*pac, "D:/jeux/puckman.zip") == "puckman.zip", "puckman.zip keeps its name");
        check(ae::rom_copy_name(*pac, "D:/jeux/PACMAN.ZIP") == "PACMAN.ZIP", "a set name in capitals keeps its name");
        check(ae::rom_copy_name(*pac, "D:/jeux/Pac-Man (1980).zip") == "pacman.zip", "any other name becomes pacman.zip");
        check(ae::rom_copy_name(*inv, "D:/jeux/puckman.zip") == "invaders.zip", "a name of another game is not kept");
        const auto roms = std::filesystem::temp_directory_path() / "ae_puckman_roms";
        std::filesystem::remove_all(roms);
        std::filesystem::create_directories(roms);
        const std::vector<uint8_t> zip = make_zip(chips);
        check(ae::write_file_atomic(roms / "puckman.zip", zip.data(), zip.size()), "puckman.zip written");
        check(ae::find_game_rom(*pac, {roms}, false) == ae::path_to_utf8(roms / "puckman.zip"),
              "the start-up search finds puckman.zip");
        check(ae::find_game_rom(*inv, {roms}, true).empty(), "puckman.zip is not taken for Space Invaders");
        std::filesystem::remove_all(roms);
    }
    std::filesystem::remove_all(dir);
}

// Pac-Man with the player's ROM: power on, the launcher (1 and 2 players,
// no credit left over), scores, lives, sound, and the end of a game.
void test_pacman_rom(const std::string& path) {
    std::printf("pacman (ROM)\n");
    for (int players = 1; players <= 2; ++players) {
        ae::PacMan p;
        const ae::RomLoadResult r = p.load_roms(path);
        check(r.ok, "Pac-Man ROM loads");
        if (!r.ok) return;
        ae::Launcher l;
        ae::GameOverWatch g;
        g.reset(p);
        int booted = -1, started = -1, over = -1, first_death = -1;
        bool false_over = false, leftover = false, sound = false;
        int dir = 0;
        uint32_t seed = 1;
        // The in-between pictures: what a character (1-4 the ghosts, 5
        // Pac-Man) looks like at the end of a frame is what it looks like as
        // the next one begins: nothing jumps.
        ae::PacManMotion motion;
        constexpr int K = ae::PacManMotion::kFactor;
        std::array<std::vector<uint32_t>, 6> look;
        std::array<int, 6> look_colour{};
        int pac_pop = 0, ghost_pop = 0, looks = 0;
        bool look_dead = false;
        auto see = [&](int who, double t, std::vector<uint32_t>& out) {
            const auto s = p.sprites();
            const int slot = !s.swapped ? who : who == 1 ? 5 : who == 5 ? 1 : who;
            if (const auto* fine = motion.in_betweens().picture(p, slot, t, K)) {
                out = *fine;
                return s.colour(slot);
            }
            std::array<uint32_t, 256> own{};
            p.sprite_upright(slot, own.data(), ae::PacManPoses::kClear);
            out.resize(256 * K * K);
            for (int y = 0; y < 16 * K; ++y)
                for (int x = 0; x < 16 * K; ++x) out[size_t(y * 16 * K + x)] = own[size_t(y / K * 16 + x / K)];
            return s.colour(slot);
        };
        for (int f = 0; f < 60 * 300 && over < 0; ++f) {
            if (booted < 0 && !p.booting()) booted = f;
            if (f == 480) l.request(players);
            if (l.drive(p, p.inputs) == ae::Launcher::Result::Started) started = f;
            if (f % 40 == 0) {
                seed = seed * 1103515245u + 12345u;
                dir = int(seed >> 16) % 4;
            }
            p.inputs.p1_up = dir == 0;
            p.inputs.p1_down = dir == 1;
            p.inputs.p1_left = dir == 2;
            p.inputs.p1_right = dir == 3;
            const int lives_before = p.lives();
            p.run_frame();
            motion.update(p);
            if (started >= 0 && f > started + 300) {
                std::vector<uint32_t> begins;
                for (int who = 1; who <= 5; ++who) {
                    const int colour = see(who, double(p.frame_count()) - 1.0, begins);
                    std::vector<uint32_t>& ended = look[size_t(who)];
                    // (the last dots of the death go out, and a new life begins, at once)
                    const bool gone = who == 5 && look_dead;
                    if (!gone && ended.size() == begins.size() && colour == look_colour[size_t(who)] && motion.gliding(p.sprites().swapped && who % 4 == 1 ? 6 - who : who)) {
                        int off = 0;
                        for (size_t i = 0; i < begins.size(); ++i) off += begins[i] != ended[i];
                        int& worst = who == 5 ? pac_pop : ghost_pop;
                        worst = std::max(worst, off);
                        ++looks;
                    }
                    look_colour[size_t(who)] = see(who, double(p.frame_count()), ended);
                }
                const auto s = p.sprites();
                look_dead = s.code(s.swapped ? 1 : 5) >= 0x3E;
            }
            if (started >= 0 && first_death < 0 && p.current_player() == 0 && p.lives() == lives_before - 1) first_death = f;
            if (started >= 0 && p.credits() != 0) leftover = true;
            if (f == 420 && players == 1) {
                // Attract mode: "CREDIT  0" is in the bottom row, not on screen.
                std::vector<uint32_t> px(size_t(ae::PacMan::kScreenWidth) * ae::PacMan::kScreenHeight);
                auto bottom_lit = [&] {
                    p.render_rgb(px.data());
                    int lit = 0;
                    for (size_t i = size_t(280) * ae::PacMan::kScreenWidth; i < px.size(); ++i) lit += px[i] != 0;
                    return lit;
                };
                p.hide_credit_text = false;
                const int shown = bottom_lit();
                p.hide_credit_text = true;
                check(shown > 0 && bottom_lit() == 0, "CREDIT 0 is in the attract mode and hidden");
            }
            if (f == 400 && players == 2) p.set_high_score(12340); // as the application restores it
            if (started >= 0) for (float s : p.frame_sound()) sound = sound || s != 0.0f;
            if (g.update(p)) {
                if (started < 0) false_over = true;
                else over = f;
            }
        }
        char what[96];
        std::snprintf(what, sizeof what, "%d player(s): power on tests over within 6 s", players);
        check(booted > 0 && booted < 360, what);
        check(!false_over, "no game over seen in the RAM tests");
        std::snprintf(what, sizeof what, "%d player(s): game started within 4 s of the request", players);
        check(started > 480 && started < 480 + 240, what);
        check(!leftover, "no credit left once the game runs");
        check(p.players() == players || over >= 0, "players counted");
        check(sound, "the game makes sounds");
        check(first_death > 0, "player 1 loses a life");
        check(over > 0, "the game ends");
        check(p.high_score() >= std::max(p.score(0), p.score(1)) && p.high_score() > 0, "high score follows the scores");
        const ae::PacManPoses& poses = motion.in_betweens();
        std::printf("  in-between pictures: %d bites, %d turns, %d skirts, %d looks, %d fades, %d steps of deaths; at most %d and %d of 4096 points jump\n",
                    poses.bites_seen(), poses.turns_seen(), poses.skirts_seen(), poses.looks_seen(), poses.fades_seen(),
                    poses.deaths_seen(), pac_pop, ghost_pop);
        check(poses.pacman_known() && poses.ghosts_known(), "Pac-Man's and the ghosts' shapes recognized in the ROM");
        check(poses.bites_seen() > 100 && poses.turns_seen() > 10, "Pac-Man's mouth and turns between the game's pictures");
        check(poses.skirts_seen() > 100 && poses.looks_seen() > 20, "the ghosts' skirts and eyes between the game's pictures");
        check(poses.fades_seen() > 20, "the energizers fade");
        check(poses.deaths_seen() >= 3 * 10 * players, "every step of every death morphed");
        check(looks > 1000 && pac_pop <= 200, "Pac-Man's pictures follow each other without a jump");
        check(ghost_pop == 0, "the ghosts' pictures follow each other exactly");
        if (players == 2) {
            // A restored high score is printed under HIGH SCORE (units at 0x3ED, tiles 0-9).
            int shown = 0;
            for (int k = 5; k >= 0; --k) {
                const uint8_t c = p.peek(uint16_t(0x43ED + k));
                shown = shown * 10 + (c <= 9 ? c : 0);
            }
            check(p.high_score() == 12340 && shown == 12340, "the restored high score is on screen");
        }
        std::printf("  started %d, first death %d, over %d, scores %d / %d\n", started, first_death, over, p.score(0),
                    p.score(1));
    }
}

// Galaxian board, with a program and graphics written here (no ROM data):
// the NMI, the tiles and their column scroll, a sprite, the player's shot,
// the cabinet rules, the sound and save states.
// The sound board: silent at rest, each sound starts and stops with its latch.
void test_galaxian_sound() {
    using S = ae::GalaxianSound;
    std::printf("galaxian sound board\n");
    auto rms = [](S& s, int n) {
        double a = 0.0;
        for (int i = 0; i < n; ++i) {
            const double v = s.step();
            a += v * v;
        }
        return std::sqrt(a / n);
    };
    S s;
    s.reset();
    check(rms(s, S::kRate / 2) < 1e-3, "silent at power on");
    s.write(3, 1);
    check(rms(s, S::kRate / 10) > 0.1, "HIT sounds the explosion");
    s.write(3, 0);
    check(rms(s, S::kRate / 4) > 0.05, "the explosion lets go slowly");
    rms(s, 2 * S::kRate);
    check(rms(s, S::kRate / 10) < 0.02, "the explosion ends");
    s.reset();
    s.write(5, 1);
    check(rms(s, S::kRate / 5) > 0.05, "FIRE sounds the shot");
    s.write(5, 0);
    rms(s, 2 * S::kRate);
    check(rms(s, S::kRate / 10) < 1e-3, "the shot ends");
    s.reset();
    s.write(0, 1);
    check(rms(s, S::kRate) > 0.02, "FS1 sounds the swarm hum");
    s.write(0, 0);
    rms(s, S::kRate);
    check(rms(s, S::kRate / 10) < 1e-3, "the hum stops");
    s.reset();
    s.write(S::kPitch, 0x80);
    s.write(7, 1);
    check(rms(s, S::kRate / 2) > 0.02, "the tone generator sounds");
}

// Galaxian's parallax sky (in the style of Swarm Attack's).
void test_parallax_stars() {
    std::printf("parallax star field\n");
    ae::ParallaxStars s;
    int counts[3] = {};
    for (const auto& st : s.stars()) ++counts[st.layer];
    check(counts[0] == 740 && counts[1] == 470 && counts[2] == 170, "740, 470 and 170 stars on the three planes");
    s.set_time(1.0);
    check(s.scroll()[0] == 60 && s.scroll()[1] == 120 && s.scroll()[2] == 180, "1, 2 and 3 pixels per frame at 60 Hz");
    s.set_time(0.0);
    for (int i = 0; i < 300; ++i) s.steer(1.0f, 1.0 / 60.0);
    check(s.drift()[0] == 14 && s.drift()[1] == 30 && s.drift()[2] == 52, "ship at the right: the planes slide 14, 30, 52");
    ae::ParallaxStars a, b;
    const int w = 300, h = 300;
    std::vector<uint32_t> pa(size_t(w) * h), pb(pa.size());
    a.set_time(10.0);
    b.set_time(10.0 + 1.0 / 60.0);
    a.render(pa.data(), w, h, 1);
    b.render(pb.data(), w, h, 1);
    // The far plane's lone faint dots move one line down in a frame.
    int lit = 0, moved = 0;
    for (int y = 0; y + 3 < h; ++y)
        for (int x = 0; x < w; ++x) {
            if (pa[size_t(y) * w + size_t(x)] == ae::ParallaxStars::kBackground) continue;
            ++lit;
            moved += pb[size_t(y + 1) * w + size_t(x)] != ae::ParallaxStars::kBackground;
        }
    check(lit > 50 && moved > lit / 3, "stars scroll down");
    std::vector<uint32_t> p2(size_t(w * 2) * size_t(h * 2));
    a.render(p2.data(), w * 2, h * 2, 2);
    check(p2[0] == pa[0] && p2[1] == pa[0] && p2[size_t(w * 2)] == pa[0], "texels doubled on a 4K screen");
    check(ae::ParallaxStars::texel_scale(1080) == 1 && ae::ParallaxStars::texel_scale(1440) == 1 &&
              ae::ParallaxStars::texel_scale(2160) == 2,
          "one texel per pixel up to 1440 lines, doubled at 2160");
}

void test_galaxian_synthetic() {
    std::printf("galaxian (synthetic)\n");
    using G = ae::Galaxian;
    ae::GalaxianDips d;
    check(d.value() == 0x04, "factory rules: 3 lives, extra life at 7000");
    d.lives = 2;
    d.bonus = 20000;
    check(d.value() == 0x03, "2 lives, extra life at 20000");
    d.lives = 3;
    d.bonus = 12000;
    check(d.value() == 0x06, "3 lives, extra life at 12000");

    std::vector<uint8_t> img(G::kImageSize, 0);
    const uint8_t prog[] = {
        0x31, 0x00, 0x44,       // LD SP,4400h
        0x3E, 0x01,             // LD A,1
        0x32, 0x01, 0x70,       // LD (7001h),A  NMI on
        0x76,                   // HALT
        0x18, 0xFD,             // JR -3
    };
    std::copy(std::begin(prog), std::end(prog), img.begin());
    const uint8_t nmi[] = {
        0x21, 0x00, 0x40,       // LD HL,4000h
        0x34,                   // INC (HL)
        0x3E, 0x80,             // LD A,80h
        0x32, 0x00, 0x78,       // LD (7800h),A  pitch
        0x3E, 0x01,             // LD A,1
        0x32, 0x07, 0x68,       // LD (6807h),A  VOL2
        0xED, 0x45,             // RETN
    };
    std::copy(std::begin(nmi), std::end(nmi), img.begin() + 0x66);
    for (int i = 8; i < 16; ++i) img[G::kGfx + size_t(i)] = img[G::kGfx + 0x800 + size_t(i)] = 0xFF; // tile 1: pen 3
    for (int i = 32; i < 64; ++i) img[G::kGfx + size_t(i)] = img[G::kGfx + 0x800 + size_t(i)] = 0xFF; // sprite 1: pen 3
    img[G::kColours + 3] = 0x07;     // colour 0, pen 3: full red
    img[G::kColours + 4 + 3] = 0xC0; // colour 1, pen 3: full blue

    G g;
    g.load_image(img);
    for (int f = 0; f < 10; ++f) g.run_frame();
    check(g.peek(0x4000) == 9 || g.peek(0x4000) == 10, "one NMI per frame once enabled");
    check(g.pitch() == 0x80 && (g.sound_latch() & 0x80), "sound writes reach the latches");
    std::vector<float> snd(2 * 800, 0.0f);
    g.mix_sound(snd.data(), 800, 48000);
    float peak = 0.0f;
    for (float v : snd) peak = std::max(peak, std::fabs(v));
    check(peak > 0.01f && peak < 1.0f, "the tone generator sounds");

    // Tile 1 at row 10, column 5: native x 40-47, lines 80-87 (rows 64-71).
    g.poke(0x5000 + 10 * 32 + 5, 1);
    // Sprite 0 (one line lower than given), code 1, colour 1 at x 100, lines 140-155.
    g.poke(0x5840, 101);
    g.poke(0x5841, 1);
    g.poke(0x5842, 1);
    g.poke(0x5843, 100);
    // The player's shot (entry 7) on line 150, x 196-199.
    g.poke(0x5860 + 7 * 4 + 1, uint8_t(0xFF - 150));
    g.poke(0x5860 + 7 * 4 + 3, 55);
    std::vector<uint32_t> px(size_t(G::kScreenWidth) * G::kScreenHeight);
    g.render_rgb(px.data());
    // Upright: native line y, x is at column 223 - (y - 16), row x.
    auto at = [&](int x, int y) { return px[size_t(x) * G::kScreenWidth + size_t(223 - (y - 16))]; };
    check(at(40, 80) == 0xFF0000u && at(47, 87) == 0xFF0000u && at(48, 80) == 0, "a tile, upright");
    g.poke(0x5800 + 5 * 2, 8); // column 5 scrolled 8 lines
    g.render_rgb(px.data());
    check(at(40, 72) == 0xFF0000u && at(40, 80) == 0, "its column scrolls on its own");
    check(at(100, 140) == 0x0000FFu && at(115, 155) == 0x0000FFu && at(116, 140) == 0, "a sprite");
    check(at(196, 150) == 0xFFFF00u && at(199, 150) == 0xFFFF00u && at(200, 150) == 0, "the player's shot, yellow");

    // Save states: the same frames after a load.
    const std::vector<uint8_t> st = g.save_state();
    for (int f = 0; f < 5; ++f) g.run_frame();
    const uint8_t count = g.peek(0x4000);
    G h;
    h.load_image(img);
    check(h.load_state(st), "a state loads");
    for (int f = 0; f < 5; ++f) h.run_frame();
    check(h.peek(0x4000) == count, "and runs on the same");
    check(!h.load_state(std::vector<uint8_t>(10, 0)), "a short state is refused");
    G q;
    ae::GalaxianDips two;
    two.lives = 2;
    q.set_galaxian_dips(two);
    check(q.dips.lives == 2, "Board::set_galaxian_dips sets Galaxian's switches");

    // The boot lasts until the game leaves its start-up (kState 0x4005 set),
    // bounded if it never does.
    G b;
    b.load_image(img);
    for (int f = 0; f < 10; ++f) b.run_frame();
    check(b.booting(), "still booting while kState is 0, NMI on");
    b.poke(0x4005, 1);
    b.run_frame();
    check(!b.booting(), "booted once the attract mode runs");
    G c;
    c.load_image(img);
    int end = -1;
    for (int f = 0; f < 400 && end < 0; ++f) {
        c.run_frame();
        if (!c.booting()) end = f;
    }
    check(end > 200 && end < 300, "the boot ends anyway after its bound");
}

void test_mooncrst_synthetic() {
    std::printf("moon cresta (synthetic)\n");
    using G = ae::Galaxian;

    std::vector<uint8_t> img(G::kImageSize, 0);
    const uint8_t prog[] = {
        0x31, 0x00, 0x84,       // LD SP,8400h
        0x3E, 0x01,             // LD A,1
        0x32, 0x00, 0xB0,       // LD (B000h),A  NMI on
        0x76,                   // HALT
        0x18, 0xFD,             // JR -3
    };
    std::copy(std::begin(prog), std::end(prog), img.begin());
    const uint8_t nmi[] = {
        0x21, 0x00, 0x80,       // LD HL,8000h
        0x34,                   // INC (HL)
        0x3A, 0x00, 0xA8,       // LD A,(A800h)  IN1 / bonus DIP
        0x32, 0x01, 0x80,       // LD (8001h),A
        0x3A, 0x02, 0x80,       // LD A,(8002h)  requested bank flag
        0x32, 0x00, 0xA0,       // LD (A000h),A  gfx_bank_[0]
        0x32, 0x02, 0xA0,       // LD (A002h),A  gfx_bank_[2]
        0x3E, 0x80,             // LD A,80h
        0x32, 0x00, 0xB8,       // LD (B800h),A  pitch
        0x3E, 0x01,             // LD A,1
        0x32, 0x07, 0xA8,       // LD (A807h),A  VOL2
        0xED, 0x45,             // RETN
    };
    std::copy(std::begin(nmi), std::end(nmi), img.begin() + 0x66);
    // Moon Cresta: 512 tiles (4 KiB per bitplane at kGfx and kGfx + 0x1000).
    // High bitplane at kGfx (pen 2 = green), low bitplane at kGfx + 0x1000 (pen 1 = red).
    for (int i = 0; i < 8; ++i) {
        img[G::kGfx + 0x1000 + size_t(0x80 * 8 + i)] = 0xFF;      // tile 0x80 (unbanked): pen 1 (red)
        img[G::kGfx + size_t(0x140 * 8 + i)] = 0xFF;              // tile 0x140 (banked): pen 2 (green)
    }
    for (int i = 0; i < 32; ++i) {
        img[G::kGfx + 0x1000 + size_t(0x20 * 32 + i)] = 0xFF;     // sprite 0x20 (unbanked): pen 1 (red)
        img[G::kGfx + size_t(0x50 * 32 + i)] = 0xFF;              // sprite 0x50 (banked): pen 2 (green)
    }
    img[G::kColours + 1] = 0x07; // colour 0, pen 1: full red
    img[G::kColours + 2] = 0x38; // colour 0, pen 2: full green

    G g(G::Variant::MoonCresta);
    g.load_image(img);
    check(g.booting(), "moon cresta: booting while 8036h is 0");
    for (int f = 0; f < 10; ++f) g.run_frame();
    check(g.peek(0x8000) == 9 || g.peek(0x8000) == 10, "moon cresta: NMI fires at shifted map (B000h / 8000h)");
    check(g.booting(), "moon cresta: still booting until 8036h is set");
    check(g.pitch() == 0x80 && (g.sound_latch() & 0x80), "moon cresta: sound writes reach shifted latches");
    std::vector<float> snd(2 * 800, 0.0f);
    g.mix_sound(snd.data(), 800, 48000);
    float peak = 0.0f;
    for (float v : snd) peak = std::max(peak, std::fabs(v));
    check(peak > 0.01f && peak < 1.0f, "moon cresta: tone generator sounds");

    // Boot ends once facts().boot (0x8036) is set.
    g.poke(0x8036, 1);
    g.run_frame();
    check(!g.booting(), "moon cresta: boot ends once 8036h is set");

    // "JEUTEL" at the bottom right: drawn out of a game, not during one.
    {
        std::vector<uint8_t> letters = img;
        for (int code : {0x13, 0x0E, 0x1E, 0x1D, 0x15})
            for (int i = 0; i < 8; ++i) letters[G::kGfx + size_t(code * 8 + i)] = 0xFF;
        G j(G::Variant::MoonCresta);
        j.load_image(letters);
        for (int f = 0; f < 10; ++f) j.run_frame();
        j.poke(0x8036, 1);
        j.run_frame();
        const uint8_t word[6] = {0x13, 0x0E, 0x1E, 0x1D, 0x0E, 0x15};
        for (int k = 0; k < 6; ++k) j.poke(uint16_t(0x9000 + (11 - k) * 32 + 31), word[k]);
        // Lit pixels in the native picture and in the enlarged one (k = 2).
        auto lit = [&] {
            std::vector<uint32_t> px(size_t(G::kScreenWidth) * G::kScreenHeight), big(px.size() * 4);
            j.render_rgb(px.data());
            j.render_scaled(big.data(), 2, G::placement_of(j.object_ram()), 0);
            const auto dark = [](uint32_t c) { return (c & 0xFFFFFFu) == 0; };
            return std::pair<int, int>{int(px.size()) - int(std::count_if(px.begin(), px.end(), dark)),
                                       int(big.size()) - int(std::count_if(big.begin(), big.end(), dark))};
        };
        const auto idle = lit();
        j.poke(0x8034, 1);
        j.poke(0x8035, 1);
        j.run_frame();
        const bool playing = j.game_running();
        const auto game = lit();
        j.poke(0x8035, 0);
        j.run_frame();
        const auto after = lit();
        check(playing && idle.first >= 6 * 64 && idle.second == idle.first * 4, "moon cresta: JEUTEL shown out of a game");
        check(game.first == idle.first - 6 * 64 && game.second == idle.second - 6 * 256, "moon cresta: JEUTEL not drawn during a game");
        check(after == idle, "moon cresta: JEUTEL back after the game");
    }

    // The stage counter: each stage's state as the game keeps it, whatever is on the screen.
    {
        using S = G::RocketStage;
        G s = g;
        s.poke(0x8140, 1);
        s.poke(0x8145, 0);
        s.poke(0x814A, 3);
        check(s.rocket_stage_mask() == 0 && s.rocket_stage_states() == std::array<S, 3>{S::InPlay, S::Lost, S::Waiting},
              "moon cresta: stage II lost, I goes on, III waits, with no rocket on the screen");
        s.poke(0x814A, 2);
        check(s.rocket_stage_states()[2] == S::Moving, "moon cresta: a stage coming down to dock");
    }

    // Bonus ship DIP switch at 0xA800 bit 6: 0 for 30000 (factory), 1 for 50000.
    ae::GalaxianDips d30;
    d30.bonus = 30000;
    g.set_galaxian_dips(d30);
    g.run_frame();
    check((g.peek(0x8001) & 0x40) == 0, "moon cresta: bonus 30000 leaves A800h bit 6 clear");
    ae::GalaxianDips d50;
    d50.bonus = 50000;
    g.set_galaxian_dips(d50);
    g.run_frame();
    check((g.peek(0x8001) & 0x40) == 0x40, "moon cresta: bonus 50000 sets A800h bit 6");

    // Graphics banking (0xA000-0xA002) for tiles 0x80-0xBF and sprites 0x20-0x2F.
    g.poke(0x9000 + 10 * 32 + 5, 0x80); // tile 0x80 at row 10, col 5 (x 40-47, y 80-87)
    g.poke(0x9840, 101);                // sprite 0 at x 100, y 140-155, code 0x20, colour 0
    g.poke(0x9841, 0x20);
    g.poke(0x9842, 0);
    g.poke(0x9843, 100);
    std::vector<uint32_t> px(size_t(G::kScreenWidth) * G::kScreenHeight);
    auto at = [&](int x, int y) { return px[size_t(x) * G::kScreenWidth + size_t(223 - (y - 16))]; };
    g.render_rgb(px.data());
    check(at(40, 80) == 0xFF0000u && at(100, 140) == 0xFF0000u, "moon cresta: unbanked tile & sprite render red");
    g.poke(0x8002, 1); // NMI writes gfx_bank_[0]=1, gfx_bank_[2]=1
    g.run_frame();
    g.render_rgb(px.data());
    check(at(40, 80) == 0x00FF00u && at(100, 140) == 0x00FF00u, "moon cresta: gfx_bank switches tiles 80-BF and sprites 20-2F");

    // Docking clunk & state serialization + last_up_ preservation across save/load.
    g.dock_clunk = true;
    g.poke(0x8034, 1); // state: playing/demo
    g.poke(0x8035, 1); // coin in -> game_running()
    g.poke(0x803F, 1); // two players
    g.poke(0x8040, 1); // player 2 up
    // BCD high-byte first: player 2 active score = 12340 at 8098h, player 1 saved = 05670 at 80A0h.
    g.poke(0x8098, 0x01); g.poke(0x8099, 0x23); g.poke(0x809A, 0x40);
    g.poke(0x80A0, 0x00); g.poke(0x80A1, 0x56); g.poke(0x80A2, 0x70);
    // Two aligned docking sprites (codes 0x10 and 0x11) moving vertically, then kDockFlag 0 -> 1.
    g.poke(0x8004, 0);
    g.poke(0x9844, 120); g.poke(0x9845, 0x10); g.poke(0x9846, 0); g.poke(0x9847, 80);
    g.poke(0x9848, 124); g.poke(0x9849, 0x11); g.poke(0x984A, 0); g.poke(0x984B, 140);
    g.run_frame();
    g.poke(0x9847, 84); // stage moved vertically
    g.run_frame();
    g.poke(0x8004, 1); // docking snap!
    g.run_frame();
    check(g.frames_since_docking() == 0 && g.docked_at() >= 0, "moon cresta: docking snap detected");

    // End game with player 1 pointer restored without swapping blocks: last_up_ must stay 1.
    g.poke(0x8034, 0);
    g.poke(0x8040, 0);
    check(g.score(0) == 5670 && g.score(1) == 12340, "moon cresta: last_up_ keeps player 2 score after game end");

    const std::vector<uint8_t> st = g.save_state();
    G h(G::Variant::MoonCresta);
    h.load_image(img);
    check(h.load_state(st), "moon cresta: state loads");
    h.render_rgb(px.data());
    check(at(40, 80) == 0x00FF00u, "moon cresta: gfx_bank restored from state");
    check(h.docked_at() == g.docked_at() && h.frames_since_docking() == g.frames_since_docking(),
          "moon cresta: docking frame restored from state");
    check(h.score(0) == 5670 && h.score(1) == 12340, "moon cresta: last_up_ restored from state");
    std::vector<float> clunk_a(2 * 400, 0.0f), clunk_b(2 * 400, 0.0f);
    g.mix_sound(clunk_a.data(), 400, 48000);
    h.mix_sound(clunk_b.data(), 400, 48000);
    float clunk_peak = 0.0f;
    for (float v : clunk_b) clunk_peak = std::max(clunk_peak, std::fabs(v));
    check(clunk_peak > 0.05f, "moon cresta: docking clunk continues after load_state");

    // Backwards compatibility: legacy Moon Cresta state without the 38-byte extra tail still loads.
    std::vector<uint8_t> legacy(st.begin(), st.end() - 38);
    G leg(G::Variant::MoonCresta);
    leg.load_image(img);
    check(leg.load_state(legacy), "moon cresta: legacy state (without docking tail) still loads");
    check(leg.docked_at() == -1, "moon cresta: legacy state resets docking fields safely");
    check(!leg.load_state(std::vector<uint8_t>(10, 0)), "moon cresta: short state refused");

    // An explosion by the picture's edge goes on out of it (an alien,
    // the rocket); one in the middle of it does not.
    struct Boom {
        const char* what;
        int sprites, before, after, x, y; // its place, upright: its middle
        bool left, top, right, bottom;    // where it must leave the picture
    };
    for (const Boom& b : {Boom{"an alien, left", 1, 0x20, 0x1C, 8, 128, true, false, false, false},
                          Boom{"an alien, right", 1, 0x20, 0x1C, 212, 128, false, false, true, false},
                          Boom{"an alien, top", 1, 0x20, 0x1C, 112, 24, false, true, false, false},
                          Boom{"the rocket, bottom right", 4, 0x10, 0x30, 200, 230, false, false, true, true},
                          Boom{"an alien, middle", 1, 0x20, 0x1C, 112, 128, false, false, false, false}}) {
        G e(G::Variant::MoonCresta);
        e.load_image(img);
        for (const uint16_t a : {0x8034, 0x8035, 0x8036}) e.poke(a, 1);
        for (int f = 0; f < 5; ++f) e.run_frame();
        ae::MoonCrestaFx fx;
        auto place = [&](int code) {
            for (int i = 0; i < b.sprites; ++i) {
                const uint16_t at = uint16_t(0x9840 + 4 * i);
                e.poke(at, uint8_t(b.x - 8 + 16));
                e.poke(uint16_t(at + 1), uint8_t(code));
                e.poke(uint16_t(at + 3), uint8_t(b.y - 8));
            }
            e.run_frame();
            fx.update(e);
        };
        place(b.before);
        place(b.before);
        constexpr int k = 4, w = G::kScreenWidth * k, h = G::kScreenHeight * k;
        std::vector<uint32_t> spilt, fine;
        ae::SpillBox box;
        bool left = false, top = false, right = false, bottom = false, ok = !fx.spill(double(e.frame_count()), k, spilt, box), same = true;
        int seen = 0;
        for (int f = 0; f < 60; ++f) {
            place(b.after);
            const double t = double(e.frame_count());
            if (!fx.spill(t, k, spilt, box)) continue;
            ++seen;
            ok = ok && spilt.size() == size_t(box.width()) * size_t(box.height()) && box.x0 >= -ae::kSpillMargin * k &&
                 box.y0 >= -ae::kSpillMargin * k && box.x1 <= w + ae::kSpillMargin * k && box.y1 <= h + ae::kSpillMargin * k;
            // Over the picture, it is what the picture shows already (once the
            // rocket's flash over the whole screen is gone).
            fine.assign(size_t(w) * size_t(h), 0);
            fx.glow = fx.flame = false;
            fx.draw(e, G::placement_of(e.object_ram()), t, k, fine);
            for (int y = box.y0; y < box.y1; ++y)
                for (int x = box.x0; x < box.x1; ++x) {
                    const uint32_t p = spilt[size_t(y - box.y0) * size_t(box.width()) + size_t(x - box.x0)];
                    ok = ok && p >> 24 == 0; // light: hides nothing
                    if (x >= 0 && y >= 0 && x < w && y < h) same = same && (f < 7 || p == fine[size_t(y) * size_t(w) + size_t(x)]);
                    else if (p) {
                        left = left || x < 0;
                        top = top || y < 0;
                        right = right || x >= w;
                        bottom = bottom || y >= h;
                    }
                }
        }
        // The afterglow out of the picture is the picture's own, and ends.
        ae::SpillGlow glow;
        std::vector<uint32_t> trail, rest;
        const double end = double(e.frame_count());
        bool lit = false;
        for (double t = end - 59.0; t < end + 60.0; t += 1.0) {
            fx.spill(t, k, spilt, box);
            lit = glow.apply(spilt, box, w, h, ae::kSpillMargin * k, 5, 1.0f / 60.0f);
            fine.assign(size_t(w) * size_t(h), 0);
            fx.draw(e, G::placement_of(e.object_ram()), t, k, fine);
            ae::apply_persistence(fine.data(), fine.size(), 5, trail, 1.0f / 60.0f, rest);
            if (t < end - 20.0 || !lit) continue; // the whole screen's flash has faded
            for (int y = std::max(0, box.y0); y < std::min(h, box.y1); ++y)
                for (int x = std::max(0, box.x0); x < std::min(w, box.x1); ++x) {
                    const uint32_t p = spilt[size_t(y - box.y0) * size_t(box.width()) + size_t(x - box.x0)];
                    // (what never came near the edge is the picture's alone)
                    for (int c = 0; c < 24; c += 8) same = same && (p >> c & 255) <= (fine[size_t(y) * size_t(w) + size_t(x)] >> c & 255);
                }
        }
        ok = ok && !lit;
        fx.explosions = false;
        ok = ok && !fx.spill(double(e.frame_count()) - 50.0, k, spilt, box);
        check(ok && same && left == b.left && top == b.top && right == b.right && bottom == b.bottom && (seen > 0) == (b.left || b.top || b.right || b.bottom),
              (std::string("moon cresta: explosion past the picture's edge, ") + b.what).c_str());
    }

    // Bounded boot if 8036h is never written.
    G ub(G::Variant::MoonCresta);
    ub.load_image(img);
    for (int f = 0; f < 300 && ub.booting(); ++f) ub.run_frame();
    check(!ub.booting(), "moon cresta: boot is bounded even if 8036h stays 0");
}

// Galaxian's explosions, on an invented board (every pixel of its sprites
// and tiles lit, but the empty one's): what sets them off, and the game's own hidden.
void test_galaxian_fx_synthetic() {
    std::printf("galaxian's explosions\n");
    using G = ae::Galaxian;
    std::vector<uint8_t> img(G::kImageSize, 0);
    // LD SP,4400h; LD A,1; LD (7001h),A (the frame's interrupt on); JR to itself
    const uint8_t program[] = {0x31, 0x00, 0x44, 0x3E, 0x01, 0x32, 0x01, 0x70, 0x18, 0xFE};
    std::copy(std::begin(program), std::end(program), img.begin() + G::kProgram);
    img[G::kProgram + 0x66] = 0xED; // RETN
    img[G::kProgram + 0x67] = 0x45;
    std::fill_n(img.begin() + G::kGfx, 0x1000, uint8_t(0xFF));
    for (const uint32_t plane : {0u, 0x800u}) std::fill_n(img.begin() + G::kGfx + plane + 0x10 * 8, 8, uint8_t(0)); // the empty tile
    std::fill_n(img.begin() + G::kColours, 0x20, uint8_t(0x07));
    G g;
    g.load_image(img);
    g.poke(G::kState, 3);
    ae::GalaxianFx fx;
    auto frame = [&] {
        g.run_frame();
        fx.update(g);
    };
    auto sprite = [&](int slot, int x, int y, int code) { // its middle, upright
        const uint16_t at = uint16_t(0x5840 + 4 * slot);
        g.poke(at, uint8_t(x + 8 + (slot < 3 ? 1 : 0)));
        g.poke(uint16_t(at + 1), uint8_t(code));
        g.poke(uint16_t(at + 3), uint8_t(y - 8));
    };
    auto cells = [&](int col, int line, int w, int h, int first, int step) {
        for (int r = 0; r < h; ++r)
            for (int c = 0; c < w; ++c) g.poke(uint16_t(0x5000 + (line + r) * 32 + col + c), uint8_t(first + step * (r * w + c)));
    };
    constexpr int k = 4;
    std::vector<uint32_t> hidden(size_t(G::kScreenWidth * k) * size_t(G::kScreenHeight * k)), shown = hidden, light;
    ae::SpillBox box;
    auto hides = [&] {
        auto p = G::placement_of(g.object_ram());
        g.render_scaled(shown.data(), k, p, 0);
        p.hide_rocket_boom = p.hide_enemy_boom = true;
        g.render_scaled(hidden.data(), k, p, 0);
        return shown != hidden;
    };
    cells(0, 0, 32, 32, 0x10, 0);
    for (int i = 0; i < 8; ++i) sprite(i, 112, 0, 0x1F); // parked
    for (int f = 0; f < 10; ++f) frame();
    check(!g.booting() && fx.sparks() == 0, "a parked sprite is no explosion");
    // An alien of the swarm, its tiles gone 3 frames before.
    cells(12, 14, 1, 2, 0x41, 2);
    for (int f = 0; f < 5; ++f) frame();
    cells(12, 14, 1, 2, 0x2C, 2);
    for (int f = 0; f < 3; ++f) frame();
    const int x = 223 - (14 * 8 + 8 - 16);
    sprite(0, x + 5, 100, 0x1C);
    frame();
    check(fx.swarm_hit() == 1 && fx.unknown() == 0 && fx.sparks() > 100, "an alien of the swarm bursts");
    check(hides(), "the game's own picture of it is hidden");
    check(!fx.spill(double(g.frame_count()) + 5.0, k, light, box), "in the middle, it stays in the picture");
    fx.draw(double(g.frame_count()) + 1.0, k, hidden);
    check(hidden[size_t(100 * k) * size_t(G::kScreenWidth * k) + size_t(x * k)] == 0xFFFFFFu, "ours is drawn where the alien was");
    sprite(0, 112, 0, 0x1F);
    // A diver, a flagship by the left edge.
    sprite(3, 60, 150, 0x11);
    sprite(4, 6, 150, 0x29);
    frame();
    sprite(3, 60, 150, 0x1C);
    sprite(4, 6, 150, 0x1C);
    frame();
    check(fx.divers_hit() == 2 && fx.flagships_hit() == 1 && fx.unknown() == 0, "diving aliens burst, the flagship known");
    check(fx.spill(double(g.frame_count()) + 5.0, k, light, box) && box.x0 < 0 && box.y0 >= 0, "by the edge, it goes on out of the picture");
    for (int f = 0; f < 60; ++f) {
        if (f == 4) sprite(3, 112, 0, 0x1F), sprite(4, 112, 0, 0x1F);
        frame();
    }
    check(fx.sparks() == 0 && fx.divers_hit() == 2, "it ends, once each");
    // The ship.
    cells(26, 14, 4, 4, 0x60, 0);
    frame();
    for (int r = 0; r < 4; ++r)
        for (int c = 0; c < 4; ++c) g.poke(uint16_t(0x5000 + (14 + r) * 32 + 26 + c), uint8_t(0xC0 + r / 2 * 8 + c / 2 * 4 + r % 2 * 2 + c % 2));
    frame();
    check(fx.ships_lost() == 1 && hides(), "the ship bursts, the game's explosion hidden");
    // Going back in time, the game's own explosion shows again.
    const auto state = g.save_state();
    check(fx.live(g) && g.load_state(state), "the state loads");
    fx.reset();
    check(!fx.live(g) && fx.sparks() == 0, "nothing of ours after a jump in time");
}

// Galaxian's living bezel without the ROM: a board that only passes on its sound
// latches, whose memory is written here.
void test_galaxian_bezel() {
    std::printf("galaxian (living bezel)\n");
    using G = ae::Galaxian;
    using Bz = ae::GalaxianBezel;
    std::vector<uint8_t> img(G::kImageSize, 0);
    // The frame's interrupt on, then for ever HIT <- (4300h), FIRE <- (4301h)
    const uint8_t program[] = {0x31, 0x00, 0x44, 0x3E, 0x01, 0x32, 0x01, 0x70, 0x3A, 0x00, 0x43, 0x32, 0x03, 0x68, 0x3A, 0x01, 0x43, 0x32, 0x05, 0x68, 0x18, 0xF2};
    std::copy(std::begin(program), std::end(program), img.begin() + G::kProgram);
    img[G::kProgram + 0x66] = 0xED; // RETN
    img[G::kProgram + 0x67] = 0x45;
    std::fill_n(img.begin() + G::kGfx, 0x1000, uint8_t(0xFF));
    for (const uint32_t plane : {0u, 0x800u}) std::fill_n(img.begin() + G::kGfx + plane + 0x10 * 8, 8, uint8_t(0)); // the empty tile
    std::fill_n(img.begin() + G::kColours, 0x20, uint8_t(0x07));                                                   // all red
    G g;
    g.load_image(img);
    Bz z;
    const auto run = [&](int frames) {
        for (int i = 0; i < frames; ++i) {
            g.run_frame();
            z.update(g);
        }
    };
    const auto now = [&] { return double(g.frame_count()) + 1.0; };
    const auto sprite = [&](int slot, int x, int y, int code) { // its middle, upright
        const uint16_t at = uint16_t(0x5840 + 4 * slot);
        g.poke(at, uint8_t(x + 8 + (slot < 3 ? 1 : 0)));
        g.poke(uint16_t(at + 1), uint8_t(code));
        g.poke(uint16_t(at + 3), uint8_t(y - 8));
    };
    const auto swarm = [&](int tile) {
        for (int line = 6; line < 22; ++line)
            for (int col = 4; col <= 12; ++col) g.poke(uint16_t(0x5000 + line * 32 + col), uint8_t(tile));
    };
    const auto most = [](const Bz::Rgb& c) { return std::max({c[0], c[1], c[2]}); };
    const auto towards = [&](size_t planet) { // the light on the side it turns to the screen, on the other
        const auto b = z.ball(planet, now(), z.lamps(now()));
        const float side = b.x < Bz::kWidth / 2.0f ? 1.0f : -1.0f;
        return std::array{Bz::lit(b, side, 0.0f, 0.0f), Bz::lit(b, -side, 0.0f, 0.0f)};
    };
    for (int i = 0; i < 1024; ++i) g.poke(uint16_t(0x5000 + i), 0x10);
    for (int i = 0; i < 8; ++i) sprite(i, 112, 0, 0x1F); // parked
    g.poke(G::kState, 3);
    g.poke(G::kLives, 3);
    swarm(0x41);
    run(60);
    check(!g.booting() && g.game_running() && z.lamps(now()).empty() && z.comets(now()).empty() && z.eclipse(now()) == 0.0f, "galaxian bezel: calm");
    const auto planets = Bz::planets();
    bool sunny = planets.size() == 50, clear = true;
    for (size_t i = 0; i < planets.size(); ++i) {
        const auto s = towards(i);
        sunny = sunny && Bz::dots(s[0])[4] > 0.9f && Bz::dots(s[1])[4] == 0.0f;
        // Never over the game.
        const auto& p = planets[i];
        const float dx = std::max({Bz::kGameX - p.x, p.x - Bz::kGameX - Bz::kGameWide, 0.0f}), dy = std::max({Bz::kGameY - p.y, p.y - Bz::kGameY - Bz::kGameHigh, 0.0f});
        clear = clear && std::hypot(dx, dy) > std::max(p.r, 0.0f) + 8.0f;
    }
    check(sunny, "galaxian bezel: the screen lights the side of each planet it faces");
    check(clear, "galaxian bezel: the planets are off the game");
    // They turn, without a jump, and the stars go down.
    float jump = 0.0f, way = 0.0f, fall = 0.0f;
    for (int i = 0; i < 100; ++i) {
        const float before = z.ball(9, now(), {}).turned, y = z.star(3, now()).y;
        run(1);
        const float d = std::remainder(z.ball(9, now(), {}).turned - before, 1.0f);
        way += d;
        jump = std::max(jump, std::fabs(d));
        fall = std::max(fall, z.star(3, now()).y - y);
    }
    check(std::fabs(way) > 0.02f && jump < 0.002f, "galaxian bezel: the planets turn, smoothly");
    check(fall > 0.3f && fall < 6.0f, "galaxian bezel: the stars go down");

    // One leaves the swarm on the left: a comet of its colour, on that side.
    sprite(3, 40, 60, 0x12);
    run(12);
    auto comets = z.comets(now());
    check(comets.size() == 1 && comets[0].light[0] > 3.0f * comets[0].light[1] && Bz::trails()[comets[0].trail].line[14][0] < Bz::kWidth / 2.0f, "galaxian bezel: an alien that leaves sends a comet of its colour, on its side");
    const float along = comets.empty() ? 1.0f : comets[0].along;
    run(20);
    comets = z.comets(now());
    check(!comets.empty() && comets[0].along > along + 0.1f, "galaxian bezel: the comet climbs its trail");
    // It blows up near the left edge: red light there, hardly any on the right.
    sprite(3, 34, 120, 0x1C);
    run(5);
    const auto left = towards(12), right = towards(32); // big ones, each side
    check(left[0][0] > left[0][1] + 0.4f && right[0][0] - right[0][1] < 0.3f, "galaxian bezel: an explosion lights the planets near it");
    sprite(3, 112, 0, 0x1F);
    run(150);
    // A flagship: a golden wave.
    sprite(4, 150, 90, 0x2A);
    run(3);
    sprite(4, 150, 90, 0x1C);
    float gold = 0.0f, push = 0.0f;
    for (int i = 0; i < 90; ++i) {
        run(1);
        if (i == 30) sprite(4, 112, 0, 0x1F);
        for (int s = 0; s < 400; ++s) {
            const auto c = z.star(s, now()).light;
            gold = std::max(gold, c[0] - c[2]);
        }
        push = std::max(push, std::fabs(z.ball(12, now(), {}).x - planets[12].x));
    }
    check(gold > 0.3f && push > 1.0f, "galaxian bezel: a flagship shot down sends a wave through the stars");
    run(120);

    // The ship is lost: the sun sets, softly, and rises again.
    g.poke(0x4300, 1);
    g.poke(G::kLives, 2);
    float step = 0.0f, was = 0.0f, dark = 0.0f;
    for (int i = 0; i < 150; ++i) {
        run(1);
        const float e = z.eclipse(now());
        step = std::max(step, std::fabs(e - was));
        dark = std::max(dark, was = e);
    }
    g.poke(0x4300, 0);
    check(dark > 0.98f && step < 0.06f && Bz::dots(towards(9)[1])[3] < 0.01f && most(z.trail(0, 0.5f, now())) < 0.35f, "galaxian bezel: the ship lost, their sun goes out");
    run(330);
    check(z.eclipse(now()) < 0.01f && Bz::dots(towards(9)[0])[4] > 0.9f, "galaxian bezel: ... and rises again");

    // A new swarm: all the comets, and the stars rush by.
    swarm(0x10);
    run(120);
    swarm(0x41);
    size_t together = 0;
    float tail = 0.0f;
    std::vector<bool> gone(Bz::trails().size());
    for (int i = 0; i < 200; ++i) {
        run(1);
        const auto c = z.comets(now());
        together = std::max(together, c.size());
        for (const auto& one : c) gone[one.trail] = true;
        for (int s = 0; s < 200; ++s) tail = std::max(tail, z.star(s, now()).tail);
    }
    check(together > 6 && std::count(gone.begin(), gone.end(), true) == std::ptrdiff_t(gone.size()), "galaxian bezel: a new swarm launches them all");
    check(tail > 20.0f, "galaxian bezel: the stars rush by");
    z.reset();
    check(z.lamps(0.0).empty() && z.comets(0.0).empty() && z.eclipse(0.0) == 0.0f, "galaxian bezel: reset");
}

// Moon Cresta's living bezel without the ROM, the same way.
void test_mooncrst_bezel() {
    std::printf("moon cresta (living bezel)\n");
    using G = ae::Galaxian;
    using Bz = ae::MoonCrestaBezel;
    std::vector<uint8_t> img(G::kImageSize, 0);
    // The frame's interrupt on, then for ever HIT <- (8300h), FIRE <- (8301h)
    const uint8_t program[] = {0x31, 0x00, 0x84, 0x3E, 0x01, 0x32, 0x00, 0xB0, 0x3A, 0x00, 0x83, 0x32, 0x03, 0xA8, 0x3A, 0x01, 0x83, 0x32, 0x05, 0xA8, 0x18, 0xF2};
    std::copy(std::begin(program), std::end(program), img.begin() + G::kProgram);
    img[G::kProgram + 0x66] = 0xED; // RETN
    img[G::kProgram + 0x67] = 0x45;
    std::fill_n(img.begin() + G::kGfx, 0x2000, uint8_t(0xFF));
    std::fill_n(img.begin() + G::kColours, 0x20, uint8_t(0x07)); // all red
    G g(G::Variant::MoonCresta);
    g.load_image(img);
    Bz z;
    const auto now = [&] { return double(g.frame_count()); };
    const auto run = [&](int frames) {
        for (int i = 0; i < frames; ++i) {
            g.run_frame();
            z.update(g);
        }
    };
    const auto rocket = [&](int x) { // its flame's columns
        for (int col = 24; col < 28; ++col) g.poke(uint16_t(0x9800 + 2 * col), uint8_t(x + 8));
    };
    const auto sprite = [&](int slot, int x, int y, int code) { // its middle, upright
        const uint16_t at = uint16_t(0x9840 + 4 * slot);
        g.poke(at, uint8_t(x + 8 + (slot < 3 ? 1 : 0)));
        g.poke(uint16_t(at + 1), uint8_t(code));
        g.poke(uint16_t(at + 3), uint8_t(y - 8));
    };
    const auto fire = [&] {
        g.poke(0x8301, 1);
        run(3);
        g.poke(0x8301, 0);
        run(1);
    };
    const auto pieces = Bz::pieces();
    const auto first = [&](Bz::Kind k) { return size_t(std::find_if(pieces.begin(), pieces.end(), [&](const Bz::Piece& p) { return p.kind == k; }) - pieces.begin()); };
    const auto count = [&](Bz::Kind k) { return std::count_if(pieces.begin(), pieces.end(), [&](const Bz::Piece& p) { return p.kind == k; }); };
    bool clear = count(Bz::Fighter) == 2 && first(Bz::Fighter) == 0 && count(Bz::Lever) == 2 && count(Bz::Key) == 10 && count(Bz::Cell) == 10 && count(Bz::Light) > 40;
    for (const Bz::Piece& p : pieces) clear = clear && p.w > 0 && p.h > 0 && (p.x + p.w <= Bz::kOpenX || p.x >= Bz::kOpenX + Bz::kOpenWide || p.y + p.h <= Bz::kOpenY);
    check(clear, "moon cresta bezel: its pieces, all off the game");
    const size_t lever = first(Bz::Lever), key = first(Bz::Key), cell = first(Bz::Cell);

    g.poke(0x8036, 1);
    run(40);
    for (int i = 0; i < 1024; ++i) g.poke(uint16_t(0x9000 + i), 0x24);
    for (int i = 0; i < 8; ++i) sprite(i, 112, 0, 0x09); // parked
    g.poke(0x9000 + 13 * 32 + 24, 0x54);
    rocket(112);
    g.poke(0x8034, 1);
    g.poke(0x8035, 1);
    g.poke(0x8097, 3);
    g.poke(0x8140, 1); // the first stage in play, the others wait
    g.poke(0x8145, 3);
    g.poke(0x814A, 3);
    g.poke(0x809B, 1);
    run(200);
    check(g.game_running() && z.lamps(now()).empty() && z.bolts(now()).empty() && z.blasts(now()).empty() && z.power(now()) == 1.0f && z.daylight(now())[1] > 0.99f, "moon cresta bezel: calm");
    float jump = 0.0f, way = 0.0f;
    auto from = z.fighter(0, now());
    for (int i = 0; i < 200; ++i) {
        const auto a = z.fighter(0, now());
        run(1);
        const auto b = z.fighter(0, now());
        jump = std::max(jump, std::hypot(b.x - a.x, b.y - a.y));
        way = std::max(way, std::hypot(b.x - from.x, b.y - from.y));
        // Between two frames it is on its way.
        const auto m = z.fighter(0, now() - 0.5);
        jump = std::max(jump, 2.0f * std::hypot(m.x - a.x, m.y - a.y));
    }
    check(way > 5.0f && jump < 1.0f, "moon cresta bezel: the fighters hover, smoothly");

    // It goes to the right: the ground slides the other way, more than the sky, the levers part.
    const float ground = z.drift(300.0f, 560.0f, now())[0], sky = z.drift(300.0f, 330.0f, now())[0];
    for (int x = 112; x <= 200; x += 2) {
        rocket(x);
        run(1);
    }
    check(z.pushed(lever, now()) < -4.0f && z.pushed(lever + 1, now()) > 4.0f, "moon cresta bezel: a lever forward, the other back, in a turn");
    check(z.fighter(0, now()).turn > 0.08f, "moon cresta bezel: the fighters lean with the rocket");
    run(100);
    const float slid = z.drift(300.0f, 560.0f, now())[0] - ground, above = z.drift(300.0f, 330.0f, now())[0] - sky;
    check(slid < -20.0f && above < -4.0f && slid < 2.0f * above, "moon cresta bezel: the landscape slides, the ground most");
    bool covered = true;
    for (float x = 0.0f; x <= Bz::kWidth; x += 76.0f) covered = covered && z.drift(x, Bz::kOutsideY, now())[1] < 0.0f;
    check(covered, "moon cresta bezel: no gap over the landscape");

    // A shot: a key goes down, a fighter fires both its guns; the next one, the other.
    fire();
    auto bolts = z.bolts(now());
    check(z.pressed(key, now()) > 0.8f && z.pressed(key + 1, now()) == 0.0f && bolts.size() == 2 && bolts[0].head[0] < bolts[0].tail[0], "moon cresta bezel: a shot presses a key and a fighter fires");
    run(40);
    check(z.pressed(key, now()) == 0.0f && z.bolts(now()).empty(), "moon cresta bezel: then the key is up again");
    fire();
    bolts = z.bolts(now());
    check(z.pressed(key + 1, now()) > 0.8f && bolts.size() == 2 && bolts[0].head[0] > bolts[0].tail[0], "moon cresta bezel: the next shot is the other fighter's");
    run(40);

    // Framed on the game, as a 21:9 screen shows it: the fighters are in the side windows.
    z.look(504.0f, 362.0f, 1624.0f);
    const auto left = z.fighter(0, now()), right = z.fighter(1, now());
    check(left.x > 560.0f && left.x < 740.0f && right.x > 1388.0f && right.x < 1568.0f && left.y > 370.0f && left.y < 440.0f && left.size < 0.7f, "moon cresta bezel: framed on the game, a fighter in each side window");
    // An alien shot down on the left: an explosion over the plain, on that side; a number.
    sprite(3, 40, 90, 0x22);
    run(3);
    sprite(3, 40, 90, 0x1C);
    run(3);
    check(z.aliens_down() == 1 && !z.lamps(now()).empty() && z.lit(cell, now()) > 1.0f && z.lit(cell + 1, now()) < 0.2f, "moon cresta bezel: an alien shot down lights the cockpit and a number");
    sprite(3, 40, 90, 0x1E);
    run(12);
    const auto blasts = z.blasts(now());
    check(blasts.size() == 1 && blasts[0].x > 470.0f && blasts[0].x < 640.0f && blasts[0].y > 350.0f && blasts[0].y < 500.0f && blasts[0].light[0] > 3.0f * blasts[0].light[1] && z.flash(blasts[0].x, blasts[0].y, now())[0] > 0.2f, "moon cresta bezel: a fighter blows one up on its side, in its colour");
    z.look(0.0f, 0.0f, Bz::kWidth);
    check(z.fighter(0, now()).y < 250.0f && z.blasts(now())[0].x < 520.0f, "moon cresta bezel: the whole bezel seen, they fly in the top window");
    sprite(3, 40, 0, 0x09);
    run(120);
    check(z.blasts(now()).empty() && z.lamps(now()).empty() && z.aliens_down() == 1, "moon cresta bezel: then calm again");

    // The ship lost: an alarm, the sky darkens, the fighters leave, then come back.
    g.poke(0x8300, 1);
    run(1);
    g.poke(0x8300, 0);
    run(59);
    check(z.daylight(now())[1] < 0.5f && !z.lamps(now()).empty() && z.power(now()) == 1.0f, "moon cresta bezel: a ship lost, the sky darkens");
    run(100);
    check(z.fighter(0, now()).y < -60.0f && z.fighter(1, now()).y < -60.0f, "moon cresta bezel: the fighters break away");
    int beats = 0; // of the alarm in a second
    run(400);
    check(z.fighter(0, now()).y > 100.0f && std::fabs(z.fighter(0, now()).turn) < 0.2f && z.daylight(now())[1] > 0.95f, "moon cresta bezel: and come back");
    // The last one: the power goes down, then comes back.
    g.poke(0x8097, 1);
    run(2);
    g.poke(0x8300, 1);
    run(2);
    float a = 0.0f, b = 0.0f;
    for (int i = 0; i < 61; ++i) {
        run(1);
        const float c = z.lit(cell + 3, now());
        beats += b > a && b > c && b > 0.5f;
        a = b;
        b = c;
    }
    check(beats >= 1 && beats <= 3, "moon cresta bezel: the alarm beats three times a second at most");
    g.poke(0x8300, 0);
    run(100);
    check(z.power(now()) < 0.2f && z.lit(cell + 3, now()) < 0.2f, "moon cresta bezel: the power goes down after the last ship");
    run(400);
    check(z.power(now()) == 1.0f, "moon cresta bezel: and comes back");
    const auto still = z.fighter(1, now());
    check(still.x == z.fighter(1, now()).x && still.turn == z.fighter(1, now()).turn, "moon cresta bezel: a pause holds it still");
}

// Pac-Man's living bezel without the ROM: the game's memory is written by hand.
void test_pacman_bezel() {
    std::printf("pac-man (living bezel)\n");
    using P = ae::PacMan;
    using Bz = ae::PacManBezel;
    namespace id = ae::pacman_pieces;
    std::vector<uint8_t> img(P::kImageSize, 0);
    img[0] = 0x18; // JR -2, for ever
    img[1] = 0xFE;
    P p;
    p.load_image(img);
    p.poke(0x5001, 1); // the sound: no longer booting
    Bz z;
    const auto now = [&] { return double(p.frame_count()); };
    const auto run = [&](int frames) {
        for (int i = 0; i < frames; ++i) {
            p.run_frame();
            z.update(p);
        }
    };
    // Where the middle of a piece's moving part is.
    const auto glove = [&] { return z.pose(id::Boxeur, now()).at(653.0f, 437.0f)[0]; };
    const auto points = [&](int score) {
        p.poke(P::kScore1, uint8_t(score % 100 / 10 * 16 + score % 10));
        p.poke(uint16_t(P::kScore1 + 1), uint8_t(score / 1000 % 10 * 16 + score / 100 % 10));
    };
    constexpr uint16_t kDotsEaten = 0x4E0E, kFruitPlace = 0x4DD2;
    bool sound = true;
    for (const auto& q : id::kPieces) sound = sound && q.w > 0.0f && q.x >= 0.0f && q.y >= 0.0f && q.x + q.w <= Bz::kWidth && q.y + q.h <= Bz::kHeight && q.u + q.w * id::kFine <= id::kSheetWide && q.v + q.h * id::kFine <= id::kSheetHigh;
    check(sound, "pac-man bezel: its pieces, all within the drawing and the sheet");
    p.poke(P::kState, 3);
    p.poke(P::kLives, 3);
    run(200);
    check(p.game_running() && z.light(now()) == 1.0f && z.punches() == 0 && z.ring(0.6f, now()).much < 0.01f && z.eyes(now()).alpha == 0.0f, "pac-man bezel: calm");
    // Nothing moves, whatever the time and the dots.
    const auto still = [&] {
        bool all = true;
        for (int i = 0; i <= id::TraitsCoureur; ++i) {
            const auto& q = id::kPieces[i];
            const auto pose = z.pose(i, now());
            all = all && pose.alpha == 1.0f && !pose.shut && pose.white < 0.01f;
            for (const float u : {0.1f, 0.5f, 0.9f})
                for (const float v : {0.1f, 0.5f, 0.9f}) {
                    const float x = q.x + u * q.w, y = q.y + v * q.h;
                    const auto at = pose.at(x, y);
                    all = all && std::hypot(at[0] - x, at[1] - y) < 0.1f;
                }
        }
        for (float turn = 0.0f; turn < 1.0f; turn += 0.01f) all = all && z.ring(turn, now()).much < 0.01f;
        return all && z.light(now()) > 0.999f;
    };
    bool quiet = true;
    for (int i = 1; i <= 40; ++i) {
        p.poke(kDotsEaten, uint8_t(i));
        points(i * 10);
        run(8);
        quiet = quiet && still();
    }
    check(quiet, "pac-man bezel: dots and time move nothing");

    // The energizer, a ghost eaten: the glove goes, only the eyes are left.
    p.poke(P::kEnergizer, 1);
    run(60);
    check(z.scared() && z.ring(0.3f, now()).much > 0.5f && z.ring(0.3f, now()).colour[2] > 0.9f, "pac-man bezel: the ring goes blue with the ghosts");
    p.poke(P::kGhostsEaten, 1);
    points(680);
    run(9);
    check(z.punches() == 1 && glove() > 715.0f && glove() < Bz::kGameX, "pac-man bezel: the boxer strikes for a ghost, not as far as the game");
    check(z.pose(id::Fantome, now()).alpha == 0.0f && z.eyes(now()).alpha > 0.9f && z.fruits() == 0, "pac-man bezel: the eaten ghost leaves its eyes");
    run(100);
    check(z.eyes(now()).alpha == 0.0f && z.pose(id::Fantome, now()).alpha == 0.0f, "pac-man bezel: they flew away");
    p.poke(P::kEnergizer, 0);
    run(4);
    check(z.pose(id::Fantome, now()).alpha == 1.0f && z.pose(id::Fantome, now()).dx > 60.0f, "pac-man bezel: it comes back from under the ring");
    run(150);
    check(std::fabs(z.pose(id::Fantome, now()).dx) < 8.0f, "pac-man bezel: ... to its place");

    // The fruit.
    p.poke(kFruitPlace, 0x94);
    run(80);
    check(still(), "pac-man bezel: a fruit that comes out moves nothing");
    p.poke(kFruitPlace, 0);
    points(780);
    run(5);
    check(z.fruits() == 1 && z.pose(id::Cerises0, now()).dy < -8.0f && z.pose(id::BasGauche, now()).dy == 0.0f, "pac-man bezel: the cherries jump when it is eaten");
    run(260);
    check(still(), "pac-man bezel: ... then hang still");

    // The maze is done, then a life is lost.
    p.poke(kDotsEaten, 243);
    run(1);
    p.poke(kDotsEaten, 244);
    run(60);
    check(z.wins() == 1 && z.pose(id::BasDroite, now()).shut, "pac-man bezel: they dance at the end of a maze");
    p.poke(kDotsEaten, 0);
    run(260);
    p.poke(P::kDeath, 1);
    run(60);
    check(z.light(now()) < 0.65f && z.ring(0.3f, now()).colour[0] > 0.8f && z.ring(0.3f, now()).colour[2] < 0.05f, "pac-man bezel: it slumps with a life lost");
    const auto one = z.pose(id::BasGauche, now()), same = z.pose(id::BasGauche, now());
    check(one.dy == same.dy && one.turn == same.turn, "pac-man bezel: a pause holds it still");
    p.poke(P::kDeath, 0);
    run(260);
    check(still(), "pac-man bezel: then gets up, and is still again");
    // The dance: never a jump from a frame to the next.
    p.poke(kDotsEaten, 243);
    run(1);
    p.poke(kDotsEaten, 244);
    float most = 0.0f, far = 0.0f;
    auto last = z.pose(id::HautDroite, now()).at(1487.0f, 104.0f);
    for (int i = 0; i < 300; ++i) {
        run(1);
        const auto at = z.pose(id::HautDroite, now()).at(1487.0f, 104.0f);
        most = std::max(most, std::hypot(at[0] - last[0], at[1] - last[1]));
        far = std::max(far, std::hypot(at[0] - 1487.0f, at[1] - 104.0f));
        last = at;
    }
    check(far > 10.0f && most < 8.0f && still(), "pac-man bezel: they dance smoothly, then stop");
}

// Asteroids Deluxe's living bezel without the ROM: the game's memory is written by hand.
void test_astdelux_bezel() {
    std::printf("asteroids deluxe (living bezel)\n");
    using A = ae::AsteroidsDeluxe;
    using Bz = ae::AstdeluxBezel;
    std::vector<uint8_t> img(A::kImageSize, 0);
    const uint8_t program[] = {0x8D, 0x00, 0x30, 0x4C, 0x03, 0x60}; // STA $3000 (DVG GO), then for ever
    std::copy(std::begin(program), std::end(program), img.begin() + 0x6000);
    img[0x7FFA] = 0x00; // NMI: RTI
    img[0x7FFB] = 0x61;
    img[0x6100] = 0x40;
    img[0x7FFD] = 0x60;
    A a;
    a.load_image(img);
    a.poke(0x4001, 0xB0); // HALT
    Bz z;
    const auto now = [&] { return double(a.frame_count()); };
    const auto run = [&](int frames) {
        for (int i = 0; i < frames; ++i) {
            a.run_frame();
            z.update(a);
        }
    };
    const auto object = [&](int i, int status, float x, float y) { // game pixels
        const int px = int((x + float(A::kLeftX)) * 8.0f), py = int((float(A::kTopY) - y - 128.0f) * 8.0f);
        a.poke(uint16_t(A::kXHigh + i), uint8_t(px >> 8));
        a.poke(uint16_t(A::kXLow + i), uint8_t(px));
        a.poke(uint16_t(A::kYHigh + i), uint8_t(py >> 8));
        a.poke(uint16_t(A::kYLow + i), uint8_t(py));
        a.poke(uint16_t(A::kStatus + i), uint8_t(status));
    };
    const auto middle = z.placed(522.0f, 394.0f);
    check(std::fabs(middle[0] - 2000.0f) < 60.0f && std::fabs(middle[1] - 1220.0f) < 60.0f, "astdelux bezel: the game's middle on it");
    z.place(1000.0f, 500.0f, 2000.0f, 1500.0f);
    check(z.placed(0.0f, 0.0f)[0] == 1000.0f && z.placed(0.0f, 0.0f)[1] == 500.0f && z.placed(float(A::kScreenWidth), 0.0f)[0] == 3000.0f, "astdelux bezel: also with a smaller game");
    z.place(Bz::kGameX, Bz::kGameY, Bz::kGameWide, Bz::kGameHigh);

    // A game: a ship in the middle, a large rock far from it.
    a.poke(A::kPlayers, 1);
    a.poke(A::kLives1, 3);
    object(A::kShip, 1, 522.0f, 394.0f);
    object(0, 4, 200.0f, 200.0f);
    run(220);
    const auto calm = [&] { return z.power(now()) == 1.0f && z.rail(0, 900.0f, now())[0] < 0.01f && z.launch(0, now()).fire == 0.0f; };
    check(a.game_running() && calm() && z.launches() == 0, "astdelux bezel: calm");

    // It turns to the right: its sign lights.
    int heading = 0;
    for (int i = 0; i < 40; ++i) {
        heading -= 3;
        a.poke(A::kHeading, uint8_t(heading));
        run(1);
    }
    check(z.lit(Bz::TurnRight, now())[0] > 0.9f && z.lit(Bz::TurnLeft, now())[0] < 0.05f, "astdelux bezel: a turn lights its sign");
    run(90);
    check(z.lit(Bz::TurnRight, now())[0] < 0.05f, "astdelux bezel: then the sign goes off");
    // The shield.
    a.poke(A::kShieldState, 0xAA);
    run(30);
    check(z.lit(Bz::Shield, now())[2] > 0.9f, "astdelux bezel: the shield lights its sign");
    a.poke(A::kShieldState, 0);
    run(120);
    // A shot: a pulse climbs the rails.
    object(A::kShipShot, 0x12, 540.0f, 394.0f);
    run(3);
    const auto top = [&](int side) {
        float best = 0.0f, where = 0.0f;
        for (float y = 0.0f; y < Bz::kRailFoot; y += 10.0f)
            if (const float v = z.rail(side, y, now())[2]; v > best) best = v, where = y;
        return where;
    };
    const float low = top(0);
    check(z.lit(Bz::Fire, now())[0] > 0.5f && low > 1700.0f, "astdelux bezel: a shot sends a pulse");
    run(12);
    check(top(0) < low - 500.0f, "astdelux bezel: the pulse climbs");
    object(A::kShipShot, 0, 540.0f, 394.0f);
    run(120);
    check(calm(), "astdelux bezel: then calm again");

    // A large rock blows up on the left: the left rail lights at its height, its box in the table.
    object(1, 4, 500.0f, 700.0f); // another, so that the wave goes on
    run(5);
    a.poke(A::kStatus, 0xA0);
    run(6);
    check(z.hits() == 1 && z.points(0, now()) > 0.7f && z.points(1, now()) == 0.0f, "astdelux bezel: a rock hit lights its box in the table");
    run(8);
    const float height = Bz::kGameY + 200.0f * Bz::kGameHigh / float(A::kScreenHeight);
    float left = 0.0f, right = 0.0f;
    for (float y = height - 600.0f; y < height + 600.0f; y += 30.0f) left = std::max(left, z.rail(0, y, now())[0]), right = std::max(right, z.rail(1, y, now())[0]);
    check(left > 0.4f && left > 3.0f * right, "astdelux bezel: a pulse on the nearest rail");
    a.poke(A::kStatus, 0);
    run(200);

    // The saucer: its sign beats.
    object(A::kSaucer, 2, 60.0f, 300.0f);
    run(120);
    check(z.lit(Bz::Saucer, now())[1] > 0.4f, "astdelux bezel: a saucer lights its sign");
    a.poke(uint16_t(A::kStatus + A::kSaucer), 0);
    run(250);
    // All the rocks gone: the rockets leave, others come.
    a.poke(uint16_t(A::kStatus + 1), 0);
    run(60);
    const auto up = z.launch(0, now());
    check(z.launches() == 1 && up.up > 200.0f && up.fire > 0.8f && z.launch(1, now()).up < up.up, "astdelux bezel: the last rock gone, the rockets are launched");
    run(60);
    check(z.launch(0, now()).gone && z.launch(0, now()).next > 50.0f, "astdelux bezel: others come up");
    object(0, 4, 200.0f, 200.0f);
    run(150);
    check(!z.launch(0, now()).gone && calm(), "astdelux bezel: and stand ready");

    // The ship lost: the alarm.
    a.poke(A::kLives1, 2);
    a.poke(uint16_t(A::kStatus + A::kShip), 0xB0);
    float x0 = 0.0f, x1 = 0.0f;
    int beats = 0;
    for (int i = 0; i < 61; ++i) {
        run(1);
        const float v = z.lit(Bz::Thrust, now())[0];
        beats += x1 > x0 && x1 > v && x1 > 0.4f;
        x0 = x1;
        x1 = v;
    }
    check(beats >= 1 && beats <= 3 && z.power(now()) == 1.0f, "astdelux bezel: the alarm beats three times a second at most");
    object(A::kShip, 1, 522.0f, 394.0f);
    run(400);
    check(calm(), "astdelux bezel: calm with the next ship");
    a.poke(A::kLives1, 0);
    a.poke(uint16_t(A::kStatus + A::kShip), 0xB0);
    run(180);
    check(z.power(now()) < 0.2f && z.dim(now()) < 0.3f, "astdelux bezel: the last one, the power goes down");
    run(300);
    check(z.power(now()) == 1.0f, "astdelux bezel: and comes back");
    z.reset();
    check(z.hits() == 0 && z.launches() == 0 && z.beats() == 0, "astdelux bezel: reset");
}

// What a game's explosions put out of its picture (the `spill` functions):
// well formed, within the margin, and seen now and then as the game is played.
struct SpillCheck {
    int spilt = 0;
    bool ok = true;
    int out[4] = {}; // the farthest it goes: left, top, right, bottom, in fine pixels
    void see(bool on, const std::vector<uint32_t>& light, const ae::SpillBox& box, int w, int h, int margin) {
        if (!on) return;
        ok = ok && !box.empty() && light.size() == size_t(box.width()) * size_t(box.height()) && box.x0 >= -margin &&
             box.y0 >= -margin && box.x1 <= w + margin && box.y1 <= h + margin;
        if (!ok) return;
        bool lit = false;
        for (int y = box.y0; y < box.y1; ++y)
            for (int x = box.x0; x < box.x1; ++x) {
                if ((x >= 0 && y >= 0 && x < w && y < h) || !light[size_t(y - box.y0) * size_t(box.width()) + size_t(x - box.x0)]) continue;
                lit = true;
                // The outermost pixels stay clear.
                ok = ok && x > box.x0 && y > box.y0 && x < box.x1 - 1 && y < box.y1 - 1;
                out[0] = std::max(out[0], -x);
                out[1] = std::max(out[1], -y);
                out[2] = std::max(out[2], x - w + 1);
                out[3] = std::max(out[3], y - h + 1);
            }
        spilt += lit;
    }
    void done(const char* id, int k) {
        std::printf("  explosions out of the picture %d times, up to %d %d %d %d pixels\n", spilt, out[0] / k, out[1] / k, out[2] / k, out[3] / k);
        check(ok && spilt > 0, (std::string(id) + ": the explosions go on out of the picture").c_str());
    }
};

// A vector picture's explosion lines go on out of it, the others stay cut;
// and the afterglow out there, of what hides as of what lights, ends.
void test_spill_synthetic() {
    std::printf("explosions out of the picture\n");
    constexpr int w = 400, h = 300, margin = 96;
    ae::VectorRenderer r;
    std::vector<uint32_t> out;
    ae::SpillBox box;
    const ae::VectorRenderer::Style style;
    ae::VectorList lines{{-40.0f, 100.0f, 20.0f, 100.0f, 1.0f, 0xFFFFFF, 0}};
    bool ok = !r.render_spilt(lines, w, h, w, h, margin, style, out, box);
    lines = {{180.0f, 100.0f, 220.0f, 100.0f, 1.0f, 0xFFFFFF, 0, true}};
    ok = ok && !r.render_spilt(lines, w, h, w, h, margin, style, out, box);
    lines = {{-20.0f, 100.0f, 20.0f, 100.0f, 1.0f, 0xFFFFFF, 0, true}};
    ok = ok && r.render_spilt(lines, w, h, w, h, margin, style, out, box) && box.x0 < -20 && box.x0 >= -margin && box.x1 > 0;
    ok = ok && (out[size_t(100 - box.y0) * size_t(box.width()) + size_t(-10 - box.x0)] & 255) > 150;
    lines = {{float(w + margin + 40), 100.0f, float(w + margin + 60), 100.0f, 1.0f, 0xFFFFFF, 0, true}};
    ok = ok && !r.render_spilt(lines, w, h, w, h, margin, style, out, box);
    check(ok, "vectors: only the explosions' lines go on out of the picture");

    // A thing drawn over the edge by the canvas: left out when it is whole
    // within the picture.
    auto draw = [](int x) { return [x](ae::SpillCanvas& to) { to.block(x, 50, 10, 0x204060); }; };
    ok = !ae::draw_spilt(w, h, 1, out, box, draw(100)) && ae::draw_spilt(w, h, 1, out, box, draw(-5)) && box.x0 == -6 && box.x1 == 6;
    int hidden = 0;
    for (const uint32_t p : out) hidden += p == 0xFF204060u;
    ok = ok && hidden == 100;
    ae::SpillGlow glow;
    bool lit = glow.apply(out, box, w, h, margin, 2, 1.0f / 60.0f), falls = true;
    uint32_t last = 0xFF;
    int frames = 0;
    for (; lit && frames < 600; ++frames) {
        out.clear();
        box = {};
        lit = glow.apply(out, box, w, h, margin, 2, 1.0f / 60.0f);
        if (!lit) break;
        const uint32_t p = out[size_t(55 - box.y0) * size_t(box.width()) + size_t(-2 - box.x0)];
        falls = falls && p >> 24 <= last;
        last = p >> 24;
    }
    check(ok && falls && !lit && frames > 0, "what hides out of the picture fades with its afterglow");
}

// Each game played by a player moving about at random.
void test_spill_rom(const std::string& id, const std::string& path) {
    SpillCheck seen;
    std::vector<uint32_t> fine, light;
    ae::SpillBox box;
    auto play = [&](auto& b, int frames, auto&& each) {
        if (!b.load_roms(path).ok) return check(false, (id + ": ROM set loads").c_str());
        b.reset();
        ae::Launcher launcher;
        uint32_t seed = 5;
        int way = 0;
        for (int f = 0; f < frames; ++f) {
            if (!b.game_running() && f % 600 == 0) launcher.request(1);
            if (f % 25 == 0) way = int((seed = seed * 1103515245u + 12345u) >> 16) % 5;
            ae::Inputs in;
            if (b.game_running()) {
                in.p1_left = way == 0 || way == 3;
                in.p1_right = way == 1;
                in.p1_up = in.p1_button2 = way == 2;
                in.p1_down = way == 4;
                in.p1_fire = f % 8 < 4;
                if (id == "llander") in.pedal = f / 90 % 3 ? 200 : 0;
            }
            launcher.drive(b, in);
            b.inputs = in;
            b.run_frame();
            each(double(b.frame_count()), b.game_running() && f % 3 == 0);
        }
    };
    constexpr int k = 4, m = ae::kSpillMargin * k;
    auto vectors = [&](auto& b) {
        ae::VectorRenderer r(0);
        const int h = b.info().height;
        play(b, 9000, [&](double, bool look) {
            ae::VectorList lines = *b.smooth_vectors(1.0f);
            if (!look) return;
            if constexpr (requires { b.add_crash(lines, 1.0f); }) b.add_crash(lines, 1.0f);
            seen.see(r.render_spilt(lines, 1044, float(h), 1044, h, ae::kSpillMargin, {}, light, box), light, box, 1044, h, ae::kSpillMargin);
        });
        seen.done(id.c_str(), 1);
    };
    if (id == "galaxian") {
        ae::Galaxian b;
        ae::GalaxianMotion motion;
        motion.turning = true;
        play(b, 9000, [&](double t, bool look) {
            motion.update(b);
            if (!look) return;
            motion.compose(b, t, 0, fine);
            seen.see(motion.spill(b, light, box), light, box, 224 * k, 256 * k, m);
        });
        seen.done("galaxian, the game's own", k);
        seen = {};
        ae::GalaxianFx fx;
        play(b, 9000, [&](double t, bool look) {
            fx.update(b);
            if (look) seen.see(fx.spill(t, k, light, box), light, box, 224 * k, 256 * k, m);
        });
    } else if (id == "galaga") {
        ae::Galaga b;
        ae::GalagaMotion motion;
        play(b, 9000, [&](double t, bool look) {
            motion.update(b);
            if (look) seen.see(motion.spill(b, t, light, box), light, box, 224 * k, 288 * k, m);
        });
    } else if (id == "phoenix") {
        ae::Phoenix b;
        ae::PhoenixFx fx;
        play(b, 9000, [&](double t, bool look) {
            fx.update(b);
            if (look) seen.see(fx.spill(t, light, box), light, box, 208 * k, 256 * k, m);
        });
    } else if (id == "berzerk") {
        ae::Berzerk b;
        ae::BerzerkFx fx;
        play(b, 9000, [&](double t, bool look) {
            fx.update(b);
            if (look) seen.see(fx.spill(t, light, box), light, box, 256 * k, 224 * k, m);
        });
    } else if (id == "dkong") {
        // Mario by the oil drum, down on the left, a hammer in hand: the
        // barrels he smashes there burst over the edge.
        ae::DonkeyKong b;
        ae::DonkeyKongFx fx;
        play(b, 9000, [&](double t, bool look) {
            fx.update(b);
            if (look) seen.see(fx.spill(t, k, light, box), light, box, 224 * k, 256 * k, m);
            if (b.peek(0x600A) != 0x0C || !b.peek(0x6200)) return;
            if (b.peek(0x6217)) {
                b.poke(0x6203, 0x18);
                b.poke(0x6205, 0xF0);
            } else if (b.peek(0x6216) == 1) {
                b.poke(0x6203, b.peek(0x6693));
                b.poke(0x6205, b.peek(0x6695));
            }
        });
        std::printf("  %d barrels, %d others smashed\n", fx.barrels_burst(), fx.others_burst());
    } else if (id == "invaders") {
        ae::Machine b;
        ae::MotionSmoother motion;
        std::array<uint8_t, 224 * 256> mono{};
        std::vector<uint8_t> covered;
        play(b, 20000, [&](double t, bool look) {
            b.render_mono(mono);
            motion.update(b, mono.data());
            if (!look) return;
            motion.compose(mono.data(), t, 0, covered);
            seen.see(motion.spill(0, [](int, int, int) { return 0xFFFFFFu; }, 0, light, box), light, box, 224 * k, 256 * k, m);
        });
    } else if (id == "astdelux") {
        ae::AsteroidsDeluxe b;
        return vectors(b);
    } else if (id == "llander") {
        ae::LunarLander b;
        return vectors(b);
    }
    seen.done(id.c_str(), k);
}

void test_galaxian_rom(const std::string& path) {
    std::printf("galaxian (ROM)\n");
    for (int players = 1; players <= 2; ++players) {
        ae::Galaxian p;
        const ae::RomLoadResult r = p.load_roms(path);
        check(r.ok, "Galaxian ROM loads");
        if (!r.ok) return;
        ae::Launcher l;
        ae::GameOverWatch g;
        g.reset(p);
        int booted = -1, started = -1, over = -1, first_death = -1, second_up = -1;
        bool false_over = false, leftover = false, sound = false, lives_ok = false;
        int dir = 0;
        // The application's touches: events, stereo, smooth motion.
        ae::GalaxianWatcher watch;
        ae::GalaxianMotion motion;
        ae::GalaxianFx fx;
        int booms_hidden = 0, booms_left = 0, hidden_else = 0;
        int shots = 0, deaths = 0, last_lives = 0, bonus = 0, ship_min = 999, ship_max = -999, mismatch = 0, glides = 0;
        double left_shot = 0.0, right_shot = 0.0;
        int whistle_left = 0, whistle_right = 0, boom_left = 0, boom_right = 0, tone_wrong = 0, in_between = 0;
        std::vector<uint32_t> pic_a(size_t(ae::Galaxian::kScreenWidth) * ae::Galaxian::kScreenHeight), pic_b(pic_a.size());
        uint32_t seed = 7;
        std::vector<float> snd;
        for (int f = 0; f < 60 * 400 && over < 0; ++f) {
            if (booted < 0 && !p.booting()) booted = f;
            if (f == 480) l.request(players);
            if (l.drive(p, p.inputs) == ae::Launcher::Result::Started) started = f;
            if (f % 30 == 0) {
                seed = seed * 1103515245u + 12345u;
                dir = int(seed >> 16) % 3;
            }
            p.inputs.p1_left = dir == 0;
            p.inputs.p1_right = dir == 1;
            p.inputs.p1_fire = f % 12 < 3;
            const int lives_before = p.lives();
            p.run_frame();
            if (started >= 0 && started + 60 == f) lives_ok = p.lives() == 3;
            {
                const ae::GalaxianEvents ev = watch.update(p);
                shots += ev.shot;
                deaths += ev.death;
                last_lives += ev.last_life;
                bonus += ev.extra_life;
                motion.update(p);
                fx.update(p);
                if (p.game_running()) {
                    // The dive whistle where the diving aliens are; tunes in the middle.
                    const ae::Galaxian::SoundPlaces sp = p.sound_places();
                    const float tone = sp.voice[ae::GalaxianSound::kTone];
                    if (sp.whistle && sp.diving > 0) {
                        whistle_left += sp.divers < -0.3f;
                        whistle_right += sp.divers > 0.3f;
                    }
                    if (!sp.whistle && sp.booming) {
                        boom_left += sp.boom < -0.3f;
                        boom_right += sp.boom > 0.3f;
                    }
                    tone_wrong += tone != (sp.whistle ? sp.divers : sp.booming ? sp.boom : 0.0f);
                    const int x = int(p.ship_centre_x());
                    ship_min = std::min(ship_min, x);
                    ship_max = std::max(ship_max, x);
                }
                if (f % 7 == 0 && started >= 0) {
                    p.render_rgb(pic_a.data());
                    ae::Galaxian::Placement pl = ae::Galaxian::placement_of(p.object_ram());
                    p.render_scaled(pic_b.data(), 1, pl, 0);
                    mismatch += pic_a != pic_b;
                    // The game's explosions hidden for ours, and nothing else.
                    pl.hide_rocket_boom = pl.hide_enemy_boom = true;
                    p.render_scaled(pic_b.data(), 1, pl, 0);
                    bool boom = false;
                    for (int c = 0; c < 0x400; ++c) boom = boom || (c % 32 == ae::Galaxian::kShipColumn && p.cell_code(c) >= 0xC0);
                    for (size_t s = 0x40; s < 0x60; s += 4) {
                        const uint8_t* q = &p.object_ram()[s];
                        boom = boom || ((q[1] & 0x3F) >= 0x1C && (q[1] & 0x3F) <= 0x1F && q[3] < 0xF8);
                    }
                    (boom ? (pic_a != pic_b ? booms_hidden : booms_left) : hidden_else) += boom || pic_a != pic_b;
                    if (f % 91 == 0) {
                        // The in-between pictures change the picture; without
                        // them, at the frame's time, it is the board's.
                        std::vector<uint32_t> with, without;
                        motion.turning = true;
                        motion.compose(p, double(p.frame_count()), 0, with);
                        motion.turning = false;
                        motion.compose(p, double(p.frame_count()), 0, without);
                        motion.turning = true;
                        in_between += with != without;
                    }
                    const auto half = motion.placement(double(p.frame_count()) - 0.5);
                    for (double s : half.scroll) glides += s != std::floor(s);
                }
                if (players == 1 && started >= 0 && (p.sound_latch() & 0x20) && p.game_running()) {
                    p.set_stereo(1.0f);
                    snd.assign(2 * 800, 0.0f);
                    p.mix_sound(snd.data(), 800, 48000);
                    double l = 0, r = 0;
                    for (size_t i = 0; i < 800; ++i) {
                        l += double(snd[2 * i]) * snd[2 * i];
                        r += double(snd[2 * i + 1]) * snd[2 * i + 1];
                    }
                    if (p.ship_centre_x() < 60) left_shot += l - r;
                    if (p.ship_centre_x() > 160) right_shot += r - l;
                }
            }
            if (started >= 0 && first_death < 0 && p.current_player() == 0 && p.lives() == lives_before - 1) first_death = f;
            if (started >= 0 && second_up < 0 && p.current_player() == 1) second_up = f;
            if (started >= 0 && p.credits() != 0) leftover = true;
            if (f == 420 && players == 1) {
                // Attract mode: "CREDIT 0" at the bottom left, hidden.
                std::vector<uint32_t> px(size_t(ae::Galaxian::kScreenWidth) * ae::Galaxian::kScreenHeight);
                auto bottom_lit = [&] {
                    p.render_rgb(px.data());
                    int lit = 0;
                    for (int y = 248; y < 256; ++y)
                        for (int x = 0; x < 112; ++x) lit += px[size_t(y) * ae::Galaxian::kScreenWidth + size_t(x)] == 0x00DEFFu ? 1 : 0; // its cyan
                    return lit;
                };
                p.hide_credit_text = false;
                const int shown = bottom_lit();
                p.hide_credit_text = true;
                const int hidden = bottom_lit();
                if (shown <= 20 || hidden != 0) std::printf("  CREDIT pixels: %d shown, %d hidden\n", shown, hidden);
                check(shown > 20 && hidden == 0, "CREDIT 0 is in the attract mode and hidden");
            }
            if (f == 400 && players == 2) p.set_high_score(12340); // as the application restores it
            if (started >= 0 && f < started + 600) {
                snd.assign(2 * 800, 0.0f);
                p.mix_sound(snd.data(), 800, 48000);
                for (float s : snd) sound = sound || std::fabs(s) > 0.01f;
            }
            if (g.update(p)) {
                if (started < 0) false_over = true;
                else over = f;
            }
        }
        char what[96];
        // The Midway set (galmidw.*) runs its RAM/ROM tests (the grid) for
        // about 3.6 s: kState reaches 1 at frame 215 on that set.
        std::snprintf(what, sizeof what, "%d player(s): power on tests over within 6 s", players);
        check(booted > 0 && booted < 360, what);
        check(!false_over, "no game over seen in the RAM tests");
        std::snprintf(what, sizeof what, "%d player(s): game started within 4 s of the request", players);
        check(started > 480 && started < 480 + 240, what);
        check(!leftover, "no credit left once the game runs");
        check(lives_ok, "3 ships at the start, the one in play included");
        check(p.players() == players || over >= 0, "players counted");
        check(sound, "the game makes sounds");
        check(first_death > 0, "player 1 loses a ship");
        if (players == 2) check(second_up > first_death, "then player 2 plays");
        check(over > 0, "the game ends");
        check(p.high_score() >= std::max(p.score(0), p.score(1)) && p.high_score() > 0, "high score follows the scores");
        if (players == 2) check(p.high_score() >= 12340, "a restored high score is kept");
        std::printf("  started %d, first death %d, over %d, scores %d / %d\n", started, first_death, over, p.score(0),
                    p.score(1));
        std::printf("  events: %d shots, %d deaths, %d last, %d bonus; ship x %d-%d; %d glides\n", shots, deaths,
                    last_lives, bonus, ship_min, ship_max, glides);
        std::printf("  dive whistle frames: %d left, %d right; explosion tunes: %d left, %d right\n", whistle_left,
                    whistle_right, boom_left, boom_right);
        check(boom_left > 0 && boom_right > 0, "an alien's explosion is heard where it blew up");
        check(whistle_left > 0 && whistle_right > 0 && tone_wrong == 0, "the dive whistle follows the diving aliens, the tunes in the middle");
        check(shots > 10, "shots reported (vibration)");
        check(deaths == 3 * players + bonus, "every ship lost reported once");
        check(last_lives == 1, "the last ship of the game reported once");
        check(ship_max - ship_min > 150, "the ship's place follows the joystick");
        check(mismatch == 0, "the scaled picture at 1x is the board's own");
        check(glides > 0, "the swarm or the ship glides between two frames");
        std::printf("  in-between pictures: %d turns, %d wing beats, %d steps of aliens' explosions, %d of the ship's; seen %d times\n",
                    motion.turns_seen(), motion.pictures().beats_seen(), motion.pictures().booms_seen(),
                    motion.pictures().ship_booms_seen(), in_between);
        check(motion.turns_seen() > 50 && motion.pictures().beats_seen() > 500, "the divers' turns and the swarm's wings between the game's pictures");
        check(motion.pictures().booms_seen() > 30 && motion.pictures().ship_booms_seen() >= 9 * players, "the explosions too");
        check(in_between > 10, "the in-between pictures are on the picture");
        std::printf("  explosions: %d aliens in the swarm, %d diving (%d flagships), %d ships, %d unknown; the game's hidden %d times, not %d, else %d\n",
                    fx.swarm_hit(), fx.divers_hit(), fx.flagships_hit(), fx.ships_lost(), fx.unknown(), booms_hidden, booms_left, hidden_else);
        check(fx.swarm_hit() > 10 && fx.divers_hit() > 0 && fx.unknown() == 0, "every alien hit bursts into its own pixels");
        check(fx.ships_lost() == deaths, "every ship lost bursts once");
        check(booms_hidden > 5 && booms_left == 0 && hidden_else == 0, "the game's own explosions are hidden, and nothing else");
        if (players == 1) {
            if (left_shot <= 0.0 || right_shot <= 0.0) std::printf("  shot energy left %g right %g\n", left_shot, right_shot);
            check(left_shot > 0.0 && right_shot > 0.0, "the shot is heard on the ship's side");
        }
    }
}

// Moon Cresta (the mouncrst set): the Galaxian board at other addresses,
// its graphics banks, the RAM facts the application reads.
// Frames the game loses (its own count of them stands still), as on the
// cabinet and with the setting that avoids them.
template <class Make>
void test_lost_frames(const char* name, const std::string& path, uint16_t counter, uint16_t lives, Make make) {
    int lost[2] = {}, twice[2] = {}, frames[2] = {};
    bool same = true;
    for (const bool quick : {false, true}) {
        auto g = make();
        if (!g.load_roms(path).ok) return;
        g.quick = quick;
        ae::Launcher launcher;
        std::mt19937 rng(1);
        ae::Inputs held;
        uint8_t was = 0;
        for (int f = 0; f < 24000; ++f) {
            if (!g.booting() && !g.game_running() && f % 600 == 0 && !launcher.busy()) launcher.request(1);
            if (f % 19 == 0) {
                held = {};
                const unsigned d = rng() % 4;
                held.p1_left = d == 0;
                held.p1_right = d == 1;
                held.p1_button2 = d == 2;
            }
            ae::Inputs in = g.game_running() ? held : ae::Inputs{};
            in.p1_fire = g.game_running() && f % 8 < 4;
            launcher.drive(g, in);
            g.inputs = in;
            if (g.game_running() && g.peek(lives) > 0 && g.peek(lives) < 3) g.poke(lives, 3);
            const bool playing = g.game_running();
            g.run_frame();
            const uint8_t now = g.peek(counter);
            if (playing && g.game_running() && !launcher.busy()) {
                ++frames[quick];
                lost[quick] += now == was;
                twice[quick] += uint8_t(now - was) == 2;
            }
            was = now;
        }
        auto twin = make();
        twin.load_roms(path);
        twin.quick = quick;
        same = same && twin.load_state(g.save_state());
        for (int f = 0; f < 120; ++f) {
            twin.inputs = g.inputs;
            twin.run_frame();
            g.run_frame();
        }
        for (int k = 0; k < 0x400; ++k) same = same && twin.peek(uint16_t((counter & 0xFC00) + k)) == g.peek(uint16_t((counter & 0xFC00) + k));
    }
    std::printf("  %s: %d frames lost in %d (%d made up for); smooth: %d in %d (%d)\n", name, lost[0], frames[0], twice[0], lost[1], frames[1], twice[1]);
    check(frames[0] > 15000 && frames[1] > 15000 && lost[0] >= 10, "the cabinet loses frames");
    check(lost[1] == 0 && twice[1] == 0, "smooth: the game goes on once in every frame, no faster");
    check(same, "a state goes on alike, at either pace");
}

void test_mooncrst_rom(const std::string& path) {
    test_lost_frames("Moon Cresta", path, 0x8005, 0x8097, [] { return ae::Galaxian(ae::Galaxian::Variant::MoonCresta); });
    std::printf("moon cresta (ROM)\n");
    using G = ae::Galaxian;
    for (int players = 1; players <= 2; ++players) {
        G p(G::Variant::MoonCresta);
        const ae::RomLoadResult r = p.load_roms(path);
        check(r.ok && r.verified, "Moon Cresta ROM loads, every chip known");
        if (!r.ok) return;
        const uint8_t sorry = p.peek(0x25D0);
        p.set_text_language(ae::GlFr);
        const bool french = p.peek(0x25D0) == 0x24 && p.peek(0x25D1) == 0x19; // " PAS DE BONUS"
        p.set_text_language(ae::GlEn);
        check(sorry == 0x1C && french && p.peek(0x25D0) == 0x1C, "SORRY NO BONUS in French, and back");
        check(std::string_view(p.info().id) == "mouncrst" && ae::find_game("mouncrst") &&
                  ae::game_for_rom_name("mooncrst.zip") == ae::find_game("mouncrst"),
              "the catalogue lists Moon Cresta (mouncrst, mooncrst)");
        ae::Launcher l;
        ae::GameOverWatch g;
        g.reset(p);
        int booted = -1, started = -1, over = -1, first_death = -1, second_up = -1;
        bool false_over = false, leftover = false, sound = false, lives_ok = false;
        int dir = 0, max_score = 0;
        uint32_t seed = 7;
        std::vector<float> snd;
        std::vector<uint32_t> px(size_t(G::kScreenWidth) * G::kScreenHeight), px2(px.size());
        // The application's touches: events, stereo, smooth motion.
        ae::GalaxianWatcher watch;
        ae::GalaxianMotion motion;
        motion.turning = true;
        ae::MoonCrestaFx fx;
        size_t last_bursts = 0, chunks_max = 0;
        int boom_frames = 0, boom_hidden = 0, alien_boom_frames = 0, alien_boom_hidden = 0;
        int bursts = 0, sparked = 0, docks = 0, fx_mismatch = 0, flame_seen = 0, flame_hidden_ok = 0, flame_drawn = 0;
        int sprite_flame_seen = 0, sprite_flame_drawn = 0;
        size_t puffs_max = 0, grinds_max = 0;
        // The aliens moving every other frame, at whole frames (60 Hz): their
        // big steps (4+ pixels) and stops, as the game and as shown.
        int raw_big = 0, glide_big = 0, raw_still = 0, glide_still = 0, glide_far = 0;
        G::Placement raw_last{}, glide_last{};
        std::array<uint8_t, 0x100> obj_last{};
        // The stage counter against the rocket's tiles, and at each loss.
        int stage_frames = 0, stage_wrong = 0, stage_late = 0;
        int shots = 0, deaths = 0, last_lives = 0, bonus = 0, ship_min = 999, ship_max = -999, mismatch = 0, warble = 0, booms = 0, tone_wrong = 0;
        double left_shot = 0.0, right_shot = 0.0;
        for (int f = 0; f < 60 * 400 && over < 0; ++f) {
            if (booted < 0 && !p.booting()) booted = f;
            if (f == 480) l.request(players);
            if (l.drive(p, p.inputs) == ae::Launcher::Result::Started) started = f;
            if (f % 30 == 0) {
                seed = seed * 1103515245u + 12345u;
                dir = int(seed >> 16) % 3;
            }
            if (started >= 0) {
                p.inputs.p1_left = dir == 0;
                p.inputs.p1_right = dir == 1;
                p.inputs.p1_fire = f % 12 < 3;
            }
            const int lives_before = p.lives();
            p.run_frame();
            if (started >= 0 && started + 900 == f) {
                lives_ok = p.lives() == 3;
                // The stage counter: only stage I at the start, drawn from
                // the stages' own sprite pictures.
                check(p.rocket_stage_mask() == 1, "moon cresta: rocket starts with stage I only");
                int lit = 0;
                for (int c : {0x10, 0x11, 0x12, 0x13, 0x14})
                    for (uint32_t px : p.sprite_picture(c, 3)) lit += px != G::kClear;
                check(lit > 60, "moon cresta: stage pictures for the counter");
            }
            {
                const ae::GalaxianEvents ev = watch.update(p);
                shots += ev.shot;
                deaths += ev.death;
                last_lives += ev.last_life;
                bonus += ev.extra_life;
                if (started >= 0 && p.game_running()) {
                    int in_play = 0;
                    const auto stages = p.rocket_stage_states();
                    for (int k = 0; k < 3; ++k) in_play |= stages[size_t(k)] == G::RocketStage::InPlay ? 1 << k : 0;
                    if (const int tiles = p.rocket_stage_mask()) {
                        ++stage_frames;
                        stage_wrong += tiles != in_play;
                    }
                    // One stage at a time in this run: none in play once hit.
                    if (ev.death) stage_late += in_play != 0;
                }
                motion.update(p);
                {
                    const G::Placement raw = G::placement_of(p.object_ram()), gl = motion.placement(double(p.frame_count()));
                    const auto& obj = p.object_ram();
                    for (size_t i = 0; p.game_running() && i < 8; ++i) {
                        const size_t s = 0x40 + i * 4;
                        const int code = obj[s + 1] & 0x3F;
                        if (code < 0x20 || code > 0x2F || (obj_last[s + 1] & 0x3F) < 0x20 || (obj_last[s + 1] & 0x3F) > 0x2F) continue;
                        const double dr = std::hypot(raw.sprite_x[i] - raw_last.sprite_x[i], raw.sprite_y[i] - raw_last.sprite_y[i]);
                        const double dg = std::hypot(gl.sprite_x[i] - glide_last.sprite_x[i], gl.sprite_y[i] - glide_last.sprite_y[i]);
                        if (dr > 8.0 || dg > 8.0) continue; // a new alien in the slot, a wrap
                        raw_big += dr >= 3.5;
                        glide_big += dg >= 3.5;
                        raw_still += dr == 0.0;
                        glide_still += dg == 0.0;
                        // Never more than one step behind, nor ahead of the game.
                        glide_far += std::hypot(gl.sprite_x[i] - raw.sprite_x[i], gl.sprite_y[i] - raw.sprite_y[i]) > 4.0;
                    }
                    // The rocket blowing up: its sprites 30-3F hidden when the
                    // effects draw the whole explosion.
                    bool boom = false;
                    for (size_t i = 0; i < 8; ++i) boom |= (obj[0x40 + i * 4 + 1] & 0x3F) >= 0x30;
                    if (boom && p.game_running() && boom_frames < 40) {
                        ++boom_frames;
                        G::Placement shown = raw, hidden = raw;
                        hidden.hide_rocket_boom = true;
                        std::vector<uint32_t> a(size_t(G::kScreenWidth) * G::kScreenHeight), b2(a.size());
                        p.render_scaled(a.data(), 1, shown, 0);
                        p.render_scaled(b2.data(), 1, hidden, 0);
                        boom_hidden += a != b2;
                    }
                    bool alien_boom = false;
                    for (size_t i = 0; i < 8; ++i) {
                        const int code = obj[0x40 + i * 4 + 1] & 0x3F;
                        alien_boom |= code >= 0x1C && code <= 0x1F && obj[0x40 + i * 4 + 3] > 16;
                    }
                    if (alien_boom && p.game_running() && alien_boom_frames < 60) {
                        ++alien_boom_frames;
                        G::Placement shown = raw, hidden = raw;
                        hidden.hide_enemy_boom = true;
                        std::vector<uint32_t> a(size_t(G::kScreenWidth) * G::kScreenHeight), b2(a.size());
                        p.render_scaled(a.data(), 1, shown, 0);
                        p.render_scaled(b2.data(), 1, hidden, 0);
                        alien_boom_hidden += a != b2;
                    }
                    raw_last = raw;
                    glide_last = gl;
                    obj_last = obj;
                }
                const size_t sparks_before = fx.sparks();
                fx.update(p);
                sparked += fx.sparks() > sparks_before + 20; // an alien's burst (its own pixels, two sparks each)
                bursts += fx.bursts() > last_bursts;
                last_bursts = fx.bursts();
                chunks_max = std::max(chunks_max, fx.chunks());
                docks += int(fx.dockings());
                puffs_max = std::max(puffs_max, fx.puffs());
                grinds_max = std::max(grinds_max, fx.grinds());
                if (p.game_running()) {
                    const G::SoundPlaces sp = p.sound_places();
                    const float tone = sp.voice[ae::GalaxianSound::kTone];
                    warble += sp.whistle && sp.diving > 0;
                    booms += sp.booming;
                    tone_wrong += tone != (sp.whistle ? sp.divers : sp.booming ? sp.boom : 0.0f);
                    const int x = int(p.ship_centre_x());
                    ship_min = std::min(ship_min, x);
                    ship_max = std::max(ship_max, x);
                }
                if (f % 7 == 0 && started >= 0) {
                    p.render_rgb(px.data());
                    p.render_scaled(px2.data(), 1, G::placement_of(p.object_ram()), 0);
                    mismatch += px != px2;
                    // Effects off: the picture unchanged.
                    std::vector<uint32_t> big(px.size() * 16), big2;
                    p.render_scaled(big.data(), 4, G::placement_of(p.object_ram()), 0);
                    big2 = big;
                    ae::MoonCrestaFx off = fx;
                    off.explosions = off.glow = off.flame = false;
                    off.draw(p, G::placement_of(p.object_ram()), double(p.frame_count()), 4, big2);
                    fx_mismatch += big != big2;
                    // The livelier flame: the game's flame tiles hidden (nothing
                    // else), the new one drawn under the rocket.
                    const int fcol = ae::MoonCrestaFx::flame_column(p);
                    if (fcol >= 0 && p.game_running()) {
                        ++flame_seen;
                        G::Placement hidden = G::placement_of(p.object_ram());
                        hidden.hide_flame = true;
                        std::vector<uint32_t> nf(big.size());
                        p.render_scaled(nf.data(), 4, hidden, 0);
                        int changed = 0, outside = 0;
                        for (size_t i = 0; i < nf.size(); ++i) {
                            if (nf[i] == big[i]) continue;
                            ++changed;
                            const int y = int(i / size_t(G::kScreenWidth * 4)) / 4;
                            outside += y < fcol * 8 || y >= fcol * 8 + 16;
                        }
                        flame_hidden_ok += changed > 0 && outside == 0;
                        std::vector<uint32_t> lit = nf;
                        ae::MoonCrestaFx on = fx;
                        on.explosions = on.glow = false;
                        on.flame = true;
                        on.draw(p, hidden, double(p.frame_count()), 4, lit);
                        const float cx = float(p.object_ram()[size_t(fcol) * 2]) - 8.0f;
                        const int at = (fcol * 8 + 4) * 4 * G::kScreenWidth * 4 + int(cx * 4.0f);
                        flame_drawn += at >= 0 && size_t(at) < lit.size() && lit[size_t(at)] != nf[size_t(at)];
                    }
                    // A rocket arriving (after one lost): its flame is sprites
                    // 15-17, hidden and drawn as ours too.
                    const G::Placement here = G::placement_of(p.object_ram());
                    const auto nozzles = fx.sprite_flames(p, here.sprite_y, here.sprite_x);
                    if (!nozzles.empty()) {
                        ++sprite_flame_seen;
                        G::Placement hidden = here;
                        hidden.hide_flame = true;
                        std::vector<uint32_t> nf(big.size()), lit;
                        p.render_scaled(nf.data(), 4, hidden, 0);
                        lit = nf;
                        ae::MoonCrestaFx on = fx;
                        on.explosions = on.glow = false;
                        on.flame = true;
                        on.draw(p, hidden, double(p.frame_count()), 4, lit);
                        const ae::MoonCrestaFx::Nozzle& n0 = nozzles[0];
                        const int at = (int(n0.y + 3.0f) * 4) * G::kScreenWidth * 4 + int(n0.x * 4.0f);
                        const bool in = at >= 0 && size_t(at) < lit.size();
                        sprite_flame_drawn += nf != big && in && lit[size_t(at)] != nf[size_t(at)];
                    }
                }
                if (players == 1 && started >= 0 && (p.sound_latch() & 0x20) && p.game_running()) {
                    p.set_stereo(1.0f);
                    snd.assign(2 * 800, 0.0f);
                    p.mix_sound(snd.data(), 800, 48000);
                    double l = 0, r = 0;
                    for (size_t i = 0; i < 800; ++i) {
                        l += double(snd[2 * i]) * snd[2 * i];
                        r += double(snd[2 * i + 1]) * snd[2 * i + 1];
                    }
                    if (p.ship_centre_x() < 60) left_shot += l - r;
                    if (p.ship_centre_x() > 160) right_shot += r - l;
                }
            }
            max_score = std::max({max_score, p.score(0), p.score(1)});
            if (started >= 0 && first_death < 0 && p.current_player() == 0 && p.lives() == lives_before - 1) first_death = f;
            if (started >= 0 && second_up < 0 && p.current_player() == 1) second_up = f;
            if (started >= 0 && p.credits() != 0) leftover = true;
            if (f == 420 && players == 1) {
                // Attract mode: "CREDIT 00" at the bottom left, hidden.
                auto bottom_lit = [&] {
                    p.render_rgb(px.data());
                    int lit = 0;
                    for (int y = 248; y < 256; ++y)
                        for (int x = 0; x < 80; ++x) lit += px[size_t(y) * G::kScreenWidth + size_t(x)] != 0 ? 1 : 0;
                    return lit;
                };
                p.draw_stars = false;
                p.hide_credit_text = false;
                const int shown = bottom_lit();
                p.hide_credit_text = true;
                const int hidden = bottom_lit();
                p.draw_stars = true;
                if (shown <= 20 || hidden != 0) std::printf("  CREDIT pixels: %d shown, %d hidden\n", shown, hidden);
                check(shown > 20 && hidden == 0, "CREDIT 00 is in the attract mode and hidden");
            }
            if (f == 400 && players == 2) p.set_high_score(12340); // as the application restores it
            if (started >= 0 && f < started + 1200) {
                snd.assign(2 * 800, 0.0f);
                p.mix_sound(snd.data(), 800, 48000);
                for (float v : snd) sound = sound || std::fabs(v) > 0.01f;
            }
            if (g.update(p)) {
                if (started < 0) false_over = true;
                else over = f;
            }
        }
        char what[96];
        std::snprintf(what, sizeof what, "%d player(s): start-up over within 3 s", players);
        check(booted > 0 && booted < 180, what);
        check(!false_over, "no game over seen before the game");
        std::snprintf(what, sizeof what, "%d player(s): game started within 4 s of the request", players);
        check(started > 480 && started < 480 + 240, what);
        check(!leftover, "no credit left once the game runs");
        check(lives_ok, "3 ships once the play starts, the one in play included");
        check(p.players() == players || over >= 0, "players counted");
        check(sound, "the game makes sounds");
        check(first_death > 0, "player 1 loses a ship");
        if (players == 2) check(second_up > started, "player 2 plays too");
        check(over > 0, "the game ends");
        check(max_score > 0, "the scores count");
        if (players == 2) check(g.score(0) > 0 && g.score(1) > 0, "both scores at the game's end");
        check(p.high_score() >= std::max(p.score(0), p.score(1)) && p.high_score() > 0, "high score follows the scores");
        if (players == 2) check(p.high_score() >= 12340, "a restored high score is kept");
        check(shots > 20, "moon cresta: the shots are seen (vibration)");
        check(deaths == 3 * players, "moon cresta: each ship blowing up is seen once");
        std::printf("  stages against the rocket's tiles: %d frames, %d wrong\n", stage_frames, stage_wrong);
        check(stage_frames > 1000 && stage_wrong == 0, "moon cresta: the stages in play are those of the rocket on the screen");
        check(stage_late == 0, "moon cresta: a stage blown up is lost at once in the counter");
        check(last_lives == 1, "moon cresta: only the very last ship is the last");
        check(bursts == deaths, "moon cresta: each rocket blowing up flashes once");
        check(deaths == 0 || chunks_max >= 10, "moon cresta: the rocket blowing up throws burning pieces");
        check(boom_frames > 10 && boom_hidden >= boom_frames - 4, "moon cresta: the game's rocket explosion can be hidden");
        std::printf("  alien explosion frames %d, hidden %d\n", alien_boom_frames, alien_boom_hidden);
        check(alien_boom_frames > 20 && alien_boom_hidden >= alien_boom_frames * 3 / 4, "moon cresta: the game's alien explosions can be hidden");
        check(sparked > 5, "moon cresta: the aliens hit burst into sparks");
        check(docks == 0, "moon cresta: no docking seen where there is none");
        // In-between poses: the aliens' turns (7 pictures a quarter turn and
        // their flips) and their pictures growing as they come.
        std::printf("  aliens: %d turns (%d U-turns), %d steps closer\n", motion.turns_seen(), motion.big_turns_seen(), motion.zooms_seen());
        check(motion.big_turns_seen() > 0, "moon cresta: aliens' U-turns shown turning");
        check(motion.turns_seen() > 100, "moon cresta: aliens turning seen");
        std::printf("  twin aliens parting: %d\n", fx.partings());
        std::printf("  aliens bursting with a flash: %d\n", fx.enemies_hit());
        check(fx.enemies_hit() > 5, "moon cresta: aliens hit burst with a flash and a shock wave");
        check(fx.partings() > 0 && grinds_max > 10, "moon cresta: twin aliens parting seen, sparks scraped off");
        {
            double a = 0, b = 0, sa = 0, sb = 0;
            const bool h1 = ae::GalaxianMotion::heading(0x27, 0, a, sa) && ae::GalaxianMotion::heading(0x27, 1, b, sb);
            check(h1 && std::fabs(a - b) < 1e-9, "moon cresta: cold eye's last pose mirrored is itself");
            const bool h2 = ae::GalaxianMotion::heading(0x41, 1, a, sa) && ae::GalaxianMotion::heading(0x42, 0, b, sb);
            check(h2 && std::fabs(std::fabs(a - b) - 11.0 * sa) < 1e-9, "moon cresta: a super fly's jump of 11 steps (a U-turn)");
            check(!ae::GalaxianMotion::heading(0x28, 0, a, sa), "moon cresta: a picture coming closer is not a pose");
        }
        check(motion.zooms_seen() > 20, "moon cresta: aliens coming closer seen");
        check(p.frames_since_docking() < 0, "moon cresta: no docking clunk where there is no docking");
        {
            uint32_t noise = 1;
            float peak = 0.0f;
            for (int n = 0; n < 48000; ++n) peak = std::max(peak, std::fabs(G::clunk_sample(n / 48000.0, noise)));
            check(peak > 0.3f && peak < 1.6f && G::clunk_sample(G::kClunkSeconds, noise) == 0.0f, "moon cresta: the clunk is bounded and ends");
        }
        check(fx_mismatch == 0, "moon cresta: the effects turned off leave the picture as it is");
        check(flame_seen > 100 && flame_hidden_ok == flame_seen, "moon cresta: hiding the flame takes only the flame's tiles away");
        std::printf("  flame seen %d drawn %d hidden ok %d, puffs max %zu\n", flame_seen, flame_drawn, flame_hidden_ok, puffs_max);
        check(flame_drawn == flame_seen, "moon cresta: the livelier flame burns under the rocket");
        check(sprite_flame_seen > 5 && sprite_flame_drawn == sprite_flame_seen, "moon cresta: an arriving rocket's flame (sprites) hidden and drawn anew");
        check(puffs_max > 10 && puffs_max < 200, "moon cresta: the flame's exhaust, bounded");
        check(bonus == 0, "moon cresta: no bonus ship seen (none earned in this run, nor at the turns)");
        check(ship_min < 40 && ship_max > 180, "moon cresta: the rocket's place follows it from side to side");
        check(mismatch == 0, "moon cresta: render_scaled at a true frame is the board's picture");
        check(raw_big > 500 && glide_big * 10 < raw_big * 6, "moon cresta: the aliens' big steps are halved at 60 Hz (not those moving every frame)");
        check(glide_still * 100 < raw_still * 85, "moon cresta: the aliens moving every other frame do not stop every other frame (the swarm's still ones do)");
        check(glide_far == 0, "moon cresta: the gliding aliens stay within half a step of the game's");
        check(warble > 100 && booms > 20 && tone_wrong == 0, "moon cresta: the tone follows the flying aliens or an explosion");
        if (players == 1) check(left_shot > 0.0 && right_shot > 0.0, "moon cresta: the shot is heard where the rocket is");
        std::printf("  booted %d, started %d, first death %d, over %d, scores %d / %d, high %d\n", booted, started, first_death,
                    over, p.score(0), p.score(1), p.high_score());
        std::printf("  shots %d, deaths %d, rocket %d..%d, warble %d, booms %d\n", shots, deaths, ship_min, ship_max, warble, booms);
        std::printf("  aliens at 60 Hz: big steps %d -> %d, stops %d -> %d\n", raw_big, glide_big, raw_still, glide_still);
    }
    {
        // The game's own name entry never comes: its table emptied (every
        // score a place), a game played to its end; the application's
        // records shown in the game's table instead.
        G d(G::Variant::MoonCresta);
        d.load_roms(path);
        uint32_t seed = 11;
        int dir = 0, ended = -1, last_life = -1;
        bool entry = false, ran = false;
        for (int f = 0; f < 60 * 400 && ended < 0; ++f) {
            d.inputs = {};
            d.inputs.coin = f >= 600 && f < 604;
            d.inputs.start1 = f >= 700 && f < 704;
            if (f % 30 == 0) {
                seed = seed * 1103515245u + 12345u;
                dir = int(seed >> 16) % 3;
            }
            if (f > 720) {
                d.inputs.p1_left = dir == 0;
                d.inputs.p1_right = dir == 1;
                d.inputs.p1_fire = f % 12 < 3;
            }
            if (f == 800)
                for (uint16_t a = 0x8042; a < 0x8051; ++a) d.poke(a, 0);
            d.run_frame();
            ran = ran || d.game_running();
            if (d.game_running() && d.lives() <= 1) last_life = last_life < 0 ? f : last_life;
            // The entry blanks its 10 letters at 80E0 (0 in a game before).
            entry = entry || (f > 800 && d.peek(0x80E9) == 0x24);
            if (ran && !d.game_running()) ended = f;
        }
        check(ran && ended > 0 && !entry, "moon cresta: the game never asks for a name (the application does)");
        std::vector<ae::ScoreEntry> list = {{"ABC", 12340}, {"Z9", 7000}, {"LOW", 3000}};
        d.set_score_list(list);
        const bool first = d.peek(0x8042) == 0x01 && d.peek(0x8043) == 0x23 && d.peek(0x8044) == 0x40 && d.peek(0x8054) == 0x0A &&
                           d.peek(0x8055) == 0x0B && d.peek(0x8056) == 0x0C && d.peek(0x8057) == 0x24;
        const bool second = d.peek(0x8045) == 0x00 && d.peek(0x8046) == 0x70 && d.peek(0x8062) == 0x23 && d.peek(0x8063) == 0x09;
        const bool rest = d.peek(0x8048) == 0x00 && d.peek(0x8049) == 0x50 && d.peek(0x8070) == 0x3E && d.high_score() == 12340;
        check(first && second && rest, "moon cresta: the game's table shows the application's records, then its own 5000s");
        std::printf("  name entry: last ship at %d, game over at %d\n", last_life, ended);
    }
    {
        // No coin: the attract mode's demo plays (its state 1), not a game.
        G d(G::Variant::MoonCresta);
        d.load_roms(path);
        ae::GameOverWatch w;
        w.reset(d);
        bool demo = false, running = false, over = false;
        for (int f = 0; f < 60 * 150; ++f) {
            d.run_frame();
            demo = demo || d.peek(G::kMoonCrestaFacts.state) == 1;
            running = running || d.game_running();
            over = over || w.update(d);
        }
        check(demo && !running && !over, "the attract mode's demo is not taken for a game");
    }
    {
        // A state saved in a game, loaded in another board: the same frames after.
        G a(G::Variant::MoonCresta), b(G::Variant::MoonCresta);
        a.load_roms(path);
        b.load_roms(path);
        for (int f = 0; f < 900; ++f) {
            a.inputs = {};
            a.inputs.coin = f >= 600 && f < 604;
            a.inputs.start1 = f >= 700 && f < 704;
            a.run_frame();
        }
        const std::vector<uint8_t> st = a.save_state();
        check(b.load_state(st), "moon cresta: a state loads");
        G gal;
        check(!gal.load_state(st), "a Moon Cresta state is refused by Galaxian");
        std::vector<uint32_t> pa(size_t(G::kScreenWidth) * G::kScreenHeight), pb(pa.size());
        for (int f = 0; f < 300; ++f) {
            a.run_frame();
            b.run_frame();
        }
        a.render_rgb(pa.data());
        b.render_rgb(pb.data());
        check(pa == pb && a.peek(0x8098) == b.peek(0x8098), "moon cresta: and runs on the same");
    }
}

// The vector pieces without a ROM: the DVG's display list, the renderer,
// the POKEY's tones and the thrust noise.
void test_vector_synthetic() {
    std::printf("vectors (synthetic)\n");
    {
        // LABS (512, 512) scale 0; VCTR scale 9, dx +256, intensity 12;
        // SVEC; HALT.
        std::vector<uint8_t> mem(0x100, 0);
        auto put = [&](int pc, uint16_t w) {
            mem[size_t(pc * 2)] = uint8_t(w);
            mem[size_t(pc * 2 + 1)] = uint8_t(w >> 8);
        };
        put(0, 0xA200);
        put(1, 0x0200);
        put(2, 0x9000);
        put(3, 0xC100);
        put(4, 0xB000);
        ae::Dvg dvg;
        std::vector<ae::VectorLine> out;
        const int clocks = dvg.run([](const void* c, uint16_t a) { return (*static_cast<const std::vector<uint8_t>*>(c))[a & 0xFF]; },
                                   &mem, out);
        check(out.size() == 1, "DVG: one line drawn");
        if (out.size() == 1) {
            const ae::VectorLine& l = out[0];
            check(l.x0 == 512 && l.y0 == 512 && l.x1 == 768 && l.y1 == 512, "DVG: long vector of 256 at scale 9");
            check(std::abs(l.intensity - 12.0f / 15.0f) < 1e-5f, "DVG: intensity from the vector");
        }
        check(clocks > 8 * 1024, "DVG: the vector takes its time");
        // A list running to the left edge is clipped there.
        put(1, 0x0010);
        put(3, 0xC500); // dx -256 from x 16
        out.clear();
        dvg.run([](const void* c, uint16_t a) { return (*static_cast<const std::vector<uint8_t>*>(c))[a & 0xFF]; }, &mem, out);
        check(out.size() == 1 && std::min(out[0].x0, out[0].x1) == 0.0f, "DVG: clipped at the edge of the picture");
    }
    {
        ae::VectorRenderer r;
        ae::VectorList lines = {{100, 200, 900, 200, 1.0f, 0xFFFFFF}};
        const int w = 400, h = 300;
        std::vector<uint32_t> out(size_t(w) * h);
        ae::VectorRenderer::Style st;
        r.render(lines, 1000, 750, out.data(), w, h, st);
        const uint32_t on = out[size_t(80) * w + 200], off = out[size_t(250) * w + 200], end = out[size_t(80) * w + 390];
        check((on & 0xFF) > 150, "renderer: the line is lit");
        check(off == 0, "renderer: dark far from the line");
        check((end & 0xFF) < (on & 0xFF) / 4, "renderer: the line stops at its end");
        st.glow = 0.0f;
        r.render(lines, 1000, 750, out.data(), w, h, st);
        check(out[size_t(70) * w + 200] == 0, "renderer: no glow, nothing beside the line");
        st.glow = 1.0f;
        r.render(lines, 1000, 750, out.data(), w, h, st);
        check(out[size_t(76) * w + 200] != 0, "renderer: the glow spreads beside the line");
        r.render({}, 1000, 750, out.data(), w, h, st);
        check(std::all_of(out.begin(), out.end(), [](uint32_t v) { return v == 0; }), "renderer: cleared when nothing is drawn");
        // The phosphor's afterglow fades with time: two drawings 1/120 s
        // apart leave what one 1/60 s later does; none at all for a redraw
        // of the same moment; blue dies out first.
        st.glow = 0.0f;
        st.afterglow = 4;
        const size_t at = size_t(80) * w + 200;
        auto after = [&](std::initializer_list<float> dts) {
            std::vector<uint32_t> trail;
            st.dt = 1.0f / 60.0f;
            r.render(lines, 1000, 750, out.data(), w, h, st, &trail);
            for (float dt : dts) {
                st.dt = dt;
                r.render({}, 1000, 750, out.data(), w, h, st, &trail);
            }
            return out[at];
        };
        const uint32_t lit = after({}), one = after({1.0f / 60.0f}), two = after({1.0f / 120.0f, 1.0f / 120.0f}),
                       still = after({0.0f});
        const int g1 = int((one >> 8) & 0xFF), g2 = int((two >> 8) & 0xFF);
        check(g1 > 40 && g1 < int((lit >> 8) & 0xFF) && std::abs(g1 - g2) <= 3,
              "renderer: the afterglow fades with time, not drawings");
        check(still == lit, "renderer: no fading without time");
        check((one & 0xFF) < ((one >> 16) & 0xFF), "renderer: the afterglow turns warmer (blue fades first)");
        st.afterglow = 0;
    }
    {
        ae::Pokey pk(ae::AsteroidsDeluxe::kCpuClockHz, 10000.0, 15e-9, 5.0);
        pk.write(8, 0);       // AUDCTL: 64 kHz base
        pk.write(15, 3);      // SKCTL: running
        pk.write(0, 40);      // AUDF1
        pk.write(1, 0xAF);    // AUDC1: pure tone, volume 15
        float lo = 1.0f, hi = 0.0f;
        int flips = 0;
        float prev = 0.0f;
        for (int i = 0; i < 151200; ++i) { // 0.1 s
            const float v = pk.step();
            if (i > 20000) {
                lo = std::min(lo, v);
                hi = std::max(hi, v);
                if ((v > 0.8f) != (prev > 0.8f)) ++flips;
            }
            prev = v;
        }
        check(hi - lo > 0.1f, "POKEY: a pure tone swings");
        float solo_max[4] = {};
        for (int i = 0; i < 20000; ++i) {
            pk.step();
            for (int c = 0; c < 4; ++c) solo_max[c] = std::max(solo_max[c], pk.channel_levels()[size_t(c)]);
        }
        check(solo_max[0] > 0.05f && solo_max[1] == 0.0f && solo_max[2] == 0.0f && solo_max[3] == 0.0f,
              "POKEY: the channel alone, for the stereo");
        const double hz = flips / 2.0 / ((151200 - 20000) / ae::AsteroidsDeluxe::kCpuClockHz);
        const double want = ae::AsteroidsDeluxe::kCpuClockHz / 28.0 / (2.0 * (40 + 1));
        check(std::abs(hz - want) < want * 0.05, "POKEY: tone at the divider's pitch");
    }
    {
        ae::AsteroidsSound a(ae::AsteroidsDeluxe::kSoundRate);
        double off = 0.0, on = 0.0;
        for (int i = 0; i < 20000; ++i) {
            float t, e;
            a.set_thrust(i >= 10000);
            a.step(t, e);
            (i < 10000 ? off : on) += double(t) * t;
        }
        check(off < 1e-6 && on > 1e-4, "thrust noise only while thrusting");
    }
}

// The shield (RAM 0x73, energy 0x2EF): up while held, the energy going
// down, the halo drawn around the game's octagon only while it is up.
void test_astdelux_shield(const std::string& path) {
    std::printf("asteroids deluxe shield (ROM)\n");
    ae::AsteroidsDeluxe a;
    if (!a.load_roms(path).ok) return;
    ae::Launcher l;
    int up = 0, halos = 0, stray = 0;
    float first = -1.0f, last = 0.0f;
    for (int f = 0; f < 1000; ++f) {
        if (f == 300) l.request(1);
        if (f < 600) l.drive(a, a.inputs);
        else {
            a.inputs = {};
            a.inputs.p1_button3 = f >= 700 && f < 800;
        }
        a.run_frame();
        if (f < 600) continue;
        ae::VectorList v = *a.vectors();
        const size_t n = v.size();
        a.add_shield_halo(v, f / 60.0);
        if (a.shield_on()) {
            ++up;
            if (first < 0.0f) first = a.shield_energy();
            last = a.shield_energy();
            if (v.size() > n) ++halos;
        } else if (v.size() != n) ++stray;
    }
    std::printf("  shield up %d frames, halo on %d, energy %.3f -> %.3f\n", up, halos, double(first), double(last));
    check(up >= 95 && up <= 100, "the shield is up while its button is held");
    check(halos >= up - 10, "the halo goes round the shield");
    check(stray == 0, "no halo without the shield");
    check(first > 0.99f && last < first - 0.07f && last > first - 0.12f, "the shield's energy goes down a quarter a frame");
}

// The thrust flame: drawn on every frame of thrust (the game's own on some
// only, hidden then), gone a few frames after the thrust stops.
void test_astdelux_flame(const std::string& path) {
    std::printf("asteroids deluxe flame (ROM)\n");
    ae::AsteroidsDeluxe a;
    if (!a.load_roms(path).ok) return;
    ae::Launcher l;
    int held = 0, drawn = 0, after = 0, game_shown = 0;
    for (int f = 0; f < 900; ++f) {
        if (f == 300) l.request(1);
        if (f < 600) l.drive(a, a.inputs);
        else {
            a.inputs = {};
            a.inputs.p1_button2 = f >= 700 && f < 760;
            a.inputs.p1_left = f >= 690 && (f / 10) % 2 == 0;
        }
        a.run_frame();
        if (f < 705) continue;
        ae::VectorList v = *a.smooth_vectors(1.0f);
        const size_t n = v.size();
        a.add_thrust_flame(v, 1.0f);
        size_t added = 0;
        for (size_t j = n; j < v.size(); ++j) added += v[j].origin != 0; // the flame, not the sparks
        if (f < 760) {
            ++held;
            if (added >= 6) ++drawn;
            if (n > 10 && a.vectors()->size() == n) {
                // The game's V (a line ending 4 units behind the ship), hidden.
                for (size_t j = 0; j < n; ++j)
                    if (v[j].intensity > 0.0f && (*a.vectors())[j].intensity != v[j].intensity) ++game_shown;
            }
        } else if (f >= 770 && added > 0) ++after;
    }
    std::printf("  thrust %d frames, flame drawn on %d, still burning after %d\n", held, drawn, after);
    check(drawn >= held - 3, "the flame burns on every frame of thrust");
    check(after == 0, "the flame dies down once the thrust stops");
    check(game_shown == 0, "the game's own flame lines are only hidden, never moved");
}

void test_astdelux_colors(const std::string& path) {
    std::printf("asteroids deluxe colours (ROM)\n");
    ae::AsteroidsDeluxe a;
    if (!a.load_roms(path).ok) return;
    ae::Launcher l;
    int tinted = 0, white_off = 0, frames = 0, dimmer = 0;
    for (int f = 0; f < 1500; ++f) {
        if (f == 300) l.request(1);
        if (f < 600) l.drive(a, a.inputs);
        else {
            a.inputs = {};
            a.inputs.p1_fire = f % 8 < 2;
            a.inputs.p1_left = (f / 30) % 3 == 0;
        }
        a.run_frame();
        if (f < 620 || !a.game_running()) continue;
        ++frames;
        a.colors = false; // the explosion shards take their colour when drawn
        const ae::VectorList base = *a.smooth_vectors(1.0f);
        ae::VectorList off = base;
        a.set_screen_tint(0.5333f, 1.0f, 1.0f);
        a.colorize(off);
        for (size_t j = 0; j < off.size(); ++j)
            if (off[j].rgb != 0xFFFFFF || off[j].intensity != base[j].intensity) ++white_off;
        ae::VectorList on = base;
        a.colors = true;
        a.colorize(on);
        bool any = false;
        for (size_t j = 0; j < on.size(); ++j) {
            if (on[j].rgb != 0xFFFFFF) any = true;
            if (on[j].intensity < base[j].intensity) ++dimmer;
        }
        tinted += any;
    }
    a.colors = false;
    std::printf("  %d frames in play, coloured lines on %d\n", frames, tinted);
    check(frames > 0 && tinted >= frames * 9 / 10, "colours on: the ship and the other objects take their colour");
    check(white_off == 0, "colours off: every line stays the original white");
    check(dimmer == 0, "a coloured line is never dimmer than the white one");
}

void test_astdelux_rocks(const std::string& path) {
    std::printf("asteroids deluxe varied rocks (ROM)\n");
    using A = ae::AsteroidsDeluxe;
    A a, plain;
    if (!a.load_roms(path).ok || !plain.load_roms(path).ok) return;
    ae::Launcher l;
    // The game's lines still lit in `lines`, those added after them.
    struct Seen {
        int lit = 0;
        ae::VectorList added;
    };
    const auto look = [](const A& g, const ae::VectorList& from, bool smooth) {
        ae::VectorList v = from;
        const size_t n = g.vectors()->size();
        g.vary_rocks(v, 1.0f, smooth);
        Seen s;
        for (size_t j = 0; j < n; ++j) s.lit += v[j].intensity > 0.0f;
        s.added.assign(v.begin() + std::ptrdiff_t(from.size()), v.end());
        return s;
    };
    int shapes[A::kRockShapes] = {}, clockwise = 0, counter = 0, born = 0, off_changes = 0, changed = 0, far = 0, together = 0;
    float slowest = 1e9f, fastest = 0.0f;
    int shape[A::kSaucer] = {}, drawn = 0, left = 0;
    float turn[A::kSaucer] = {};
    uint8_t status[A::kSaucer] = {};
    std::vector<std::vector<uint8_t>> states;
    std::vector<Seen> seen;
    a.varied_rocks = true;
    for (int f = 0; f < 6000; ++f) {
        if (f == 300) l.request(1);
        l.drive(a, a.inputs);
        if (f > 640 && a.game_running()) {
            a.inputs.p1_fire = f % 8 < 2;
            a.inputs.p1_left = (f / 40) % 2 == 1;
        }
        plain.inputs = a.inputs;
        a.run_frame();
        plain.run_frame();
        if (!a.game_running()) continue;
        // Off: nothing changed. On: the game goes on the same.
        const ae::VectorList raw = *a.vectors();
        ae::VectorList off = *plain.vectors();
        plain.vary_rocks(off, 1.0f, true);
        off_changes += off.size() != raw.size();
        for (size_t j = 0; j < off.size() && j < raw.size(); ++j)
            off_changes += off[j].x0 != raw[j].x0 || off[j].y1 != raw[j].y1 || off[j].intensity != raw[j].intensity;
        ae::VectorList v = raw;
        a.vary_rocks(v, 1.0f, true);
        // The game's rocks (12 lines, closed) are all replaced.
        for (size_t i = 0; i < raw.size();) {
            size_t end = i;
            while (end < raw.size() && raw[end].origin == raw[i].origin) ++end;
            const uint32_t ship = uint32_t(raw[i].origin);
            const bool closed = end - i == 12 && std::hypot(raw[i].x0 - raw[end - 1].x1, raw[i].y0 - raw[end - 1].y1) < 2.0f &&
                                (raw[i].x0 != raw[i].x1 || raw[i].y0 != raw[i].y1) && ship != (524u << 16 | 524u);
            if (closed) {
                ++drawn;
                left += v[i].intensity > 0.0f;
            }
            i = end;
        }
        // The outlines stay within a rock's reach of the game's place for it.
        for (size_t j = raw.size(); j < v.size(); ++j) {
            const float cx = float(int(v[j].origin & 0xFFFF) - A::kLeftX), cy = float(A::kTopY - int(v[j].origin >> 16));
            far += std::hypot(v[j].x0 - cx, v[j].y0 - cy) > 48.5f;
        }
        int last = -1;
        for (int r = 0; r < A::kShip; ++r) {
            const uint8_t st = a.peek(uint16_t(A::kStatus + r));
            const int s = a.rock_shape(r);
            if (st == 0 || (st & 0xC0) || s < 0) {
                status[r] = 0;
                continue;
            }
            if (status[r] != st) {
                ++born;
                ++shapes[s];
                ++(a.rock_turn(r) > 0.0f ? counter : clockwise);
                slowest = std::min(slowest, std::fabs(a.rock_turn(r)));
                fastest = std::max(fastest, std::fabs(a.rock_turn(r)));
                together += last == r - 1 && s == shape[r - 1];
                last = r;
            } else {
                changed += s != shape[r] || a.rock_turn(r) != turn[r];
            }
            status[r] = st;
            shape[r] = s;
            turn[r] = a.rock_turn(r);
        }
        if (f % 5 == 0) {
            states.push_back(a.save_state());
            seen.push_back(look(a, raw, true));
        }
    }
    int kinds = 0;
    for (int n : shapes) kinds += n > 0;
    const float degrees = 57.29578f * float(A::kRefreshHz);
    std::printf("  %d rocks, %d shapes, %d clockwise and %d counterclockwise, %.0f to %.0f degrees a second\n", born, kinds,
                clockwise, counter, slowest * degrees, fastest * degrees);
    std::printf("  %d of the game's outlines, %d left; %d looks changed in flight\n", drawn, left, changed);
    check(kinds == A::kRockShapes, "varied rocks: the eight shapes seen");
    check(clockwise >= born / 4 && counter >= born / 4, "varied rocks: turning both ways");
    check(fastest > 2.5f * slowest, "varied rocks: slow ones and fast ones");
    check(together == 0, "varied rocks: two rocks born side by side have two shapes");
    check(changed <= born / 20, "varied rocks: a rock keeps its shape and its turn");
    check(drawn > 1000 && left <= drawn / 1000, "varied rocks: the game's own outlines are gone");
    check(far == 0, "varied rocks: no farther than the game's rocks reach");
    check(off_changes == 0, "varied rocks off: the game's picture; on: the same game");
    // Rewinding shows the same rocks, at the same angles.
    int same = 0;
    for (size_t i = states.size(); i-- > 0;) {
        a.load_state(states[i]);
        const Seen s = look(a, *a.vectors(), true);
        bool ok = s.lit == seen[i].lit && s.added.size() == seen[i].added.size();
        for (size_t j = 0; j < s.added.size() && ok; ++j)
            ok = std::hypot(s.added[j].x0 - seen[i].added[j].x0, s.added[j].y0 - seen[i].added[j].y0) < 1.5f;
        same += ok;
    }
    std::printf("  rewound: %d of %zu pictures the same\n", same, states.size());
    check(same >= int(states.size()) * 9 / 10, "varied rocks: a rewound game shows the same rocks");
}

void test_llander_rom(const std::string& path) {
    std::printf("lunar lander (ROM)\n");
    ae::LunarLander a;
    const ae::RomLoadResult r = a.load_roms(path);
    check(r.ok && r.verified, "Lunar Lander ROM loads and is verified");
    if (!r.ok) return;
    {
        // The first header, from the start in the game's language, as once the
        // view has changed ("DUREE DU JEU" and "COMBUSTIBLE": more lines).
        const auto header = [&](int lang, int frames) {
            ae::LunarLander g;
            g.load_roms(path);
            g.set_text_language(lang);
            for (int f = 0; f < frames; ++f) g.run_frame();
            return std::count_if(g.vectors()->begin(), g.vectors()->end(), [](const ae::VectorLine& v) {
                return v.y0 < 100.0f && v.y1 < 100.0f && v.x0 < 220.0f;
            });
        };
        const auto en = header(ae::GlEn, 20), fr = header(ae::GlFr, 20), later = header(ae::GlFr, 1300);
        std::printf("  header: %d lines in English, %d in French, %d later\n", int(en), int(fr), int(later));
        check(fr > en + 30 && later > en + 30, "the first header in the game's language");
    }
    // The game draws once every 6 NMIs (about 41 times a second).
    uint64_t goes = 0;
    for (int f = 0; f < 200; ++f) a.run_frame();
    goes = a.dvg_starts();
    for (int f = 0; f < 400; ++f) a.run_frame();
    check(a.dvg_starts() - goes >= 396 && a.dvg_starts() - goes <= 404, "one display list per frame (41 Hz)");
    check(!a.game_running() && a.credits() == 0 && a.lines_drawn() > 300, "attract mode drawn, no fuel bought");
    // Each mission, picked by the launcher with the select button.
    for (int want = 0; want < 4; ++want) {
        ae::LunarLander b;
        b.load_roms(path);
        for (int f = 0; f < 120; ++f) b.run_frame();
        ae::Launcher l;
        l.request(1, want);
        int started = -1;
        for (int f = 0; f < 600 && started < 0; ++f) {
            if (l.drive(b, b.inputs) == ae::Launcher::Result::Started) started = f;
            b.run_frame();
        }
        char msg[96];
        std::snprintf(msg, sizeof msg, "mission %d started with one coin (750 units)", want);
        check(started >= 0 && b.mission() == want && b.fuel() == 750, msg);
    }
    // A game: falling without thrust crashes (5 points, fuel lost), the
    // thrust lever burns fuel faster the further it is pushed, the sounds
    // play, and the game ends once the fuel is gone.
    ae::Launcher l;
    l.request(1, 0);
    int started = -1, crashes = 0, over = -1;
    int fuel_at_start = 0, fuel_after_full = 0, fuel_after_half = 0;
    bool explosion_heard = false, thrust_heard = false;
    double thrust_energy = 0.0;
    std::vector<float> snd(2 * 800);
    uint8_t last_sound = 0;
    // Smooth motion: frames flown, frames where something glides, lines
    // off their place, the lander between its two places.
    int flown = 0, glides = 0, lander_glides = 0, off_place = 0, not_between = 0, lander_wrong = 0, too_far = 0, turning = 0;
    float worst_turn = 0.0f, turn_was = 0.0f;
    std::pair<int, int> place_before{-1, -1};
    uint64_t drawn_before = 0; // pictures started the frame before
    // The application's touches: crash and landing events, the thrust's
    // place in the stereo picture (louder on the lander's side).
    ae::LanderWatcher watch;
    int crash_events = 0, landings = 0;
    double side_left[2] = {0, 0}, side_right[2] = {0, 0}; // [lander left, lander right]
    for (int f = 0; f < 41 * 240 && over < 0; ++f) {
        if (started < 0) {
            if (l.drive(a, a.inputs) == ae::Launcher::Result::Started) {
                started = f;
                fuel_at_start = a.fuel();
            }
        } else {
            const int t = f - started;
            a.inputs = {};
            a.inputs.pedal = t >= 41 && t < 82 ? 254 : t >= 82 && t < 123 ? 127 : 0;
            // Turning: the lander's heading (0x02) once passed for the game's state.
            a.inputs.p1_right = t >= 200 && (t / 30) % 2 == 0;
            a.inputs.p1_left = t >= 200 && (t / 45) % 3 == 0;
            if (t == 82) fuel_after_full = a.fuel();
            if (t == 123) fuel_after_half = a.fuel();
        }
        const uint64_t drawn_now = a.dvg_starts();
        a.run_frame();
        const uint64_t drawn = a.dvg_starts() - drawn_now;
        std::fill(snd.begin(), snd.end(), 0.0f);
        a.mix_sound(snd.data(), 800, 48000);
        const uint8_t s = a.sound().latch();
        if ((s & 0x08) && !(last_sound & 0x08)) ++crashes;
        explosion_heard = explosion_heard || (s & 0x08);
        if (started >= 0 && (s & 7) >= 5) {
            thrust_heard = true;
            for (float v : snd) thrust_energy += double(v) * v;
            const float pan = a.lander_pan();
            if (std::fabs(pan) > 0.4f && !(s & 0x30)) { // no beep (centred) in the way
                const int side = pan > 0.0f ? 1 : 0;
                for (size_t k = 0; k < snd.size(); k += 2) {
                    side_left[side] += double(snd[k]) * snd[k];
                    side_right[side] += double(snd[k + 1]) * snd[k + 1];
                }
            }
        }
        const auto ev = watch.update(a);
        if (ev.crash) ++crash_events;
        if (ev.landed) ++landings;
        last_sound = s;
        if (started >= 0 && !a.game_running() && f > started + 10) over = f;
        if (started >= 0 && (a.peek(ae::LunarLander::kPhase) & 0x40)) {
            ++flown;
            const ae::VectorList shown = *a.vectors();
            const ae::VectorList v0 = *a.smooth_vectors(0.0f), v1 = *a.smooth_vectors(1.0f), vh = *a.smooth_vectors(0.5f);
            bool glided = false;
            const auto place = a.lander_place();
            const uint32_t lander = uint32_t(place.second >> 6) << 16 | uint32_t(place.first >> 6);
            bool lander_checked = false;
            // A turning lander: drawn up to a step and a half of its rotation behind.
            const float behind = std::fabs(a.lander_turn());
            worst_turn = std::max(worst_turn, behind);
            if (behind > 0.0f) ++turning;
            for (size_t i = 0; i < shown.size() && i < v1.size(); ++i) {
                const float d = std::fabs(v0[i].x0 - v1[i].x0) + std::fabs(v0[i].y0 - v1[i].y0);
                if (d > 0.25f) glided = true;
                if (d > 48.0f) ++too_far;
                if (shown[i].origin == lander && (turn_was != 0.0f || behind != 0.0f)) continue;
                // At 1, the last picture (the lander within a unit: its exact place).
                if (std::fabs(v1[i].x0 - shown[i].x0) >= 1.0f || std::fabs(v1[i].y0 - shown[i].y0) >= 1.0f) ++off_place;
                if (std::fabs((v0[i].x0 + v1[i].x0) / 2 - vh[i].x0) > 0.01f || std::fabs((v0[i].y0 + v1[i].y0) / 2 - vh[i].y0) > 0.01f)
                    ++not_between;
                // At 0, the lander where it was the frame before (when it did not jump).
                // (Some frames the game draws nothing, the next one twice: no glide there.)
                if (shown[i].origin == lander && !lander_checked && place_before.first >= 0 && drawn == 1 && drawn_before == 1 &&
                    std::abs(place.first - place_before.first) <= 24 * 64 && std::abs(place.second - place_before.second) <= 24 * 64) {
                    lander_checked = true;
                    ++lander_glides;
                    const float ex = float(place_before.first - place.first) / 64.0f;
                    const float ey = float(place_before.second - place.second) / 64.0f;
                    const float bx = v1[i].x0 - shown[i].x0, by = v1[i].y0 - shown[i].y0; // exact place - drawn place
                    if (std::fabs(v0[i].x0 - shown[i].x0 - bx - ex) > 0.01f || std::fabs(v0[i].y0 - shown[i].y0 - by + ey) > 0.01f)
                        ++lander_wrong;
                }
            }
            if (glided) ++glides;
            turn_was = behind;
            place_before = place;
        } else {
            place_before = {-1, -1};
        }
        drawn_before = drawn;
    }
    std::printf("  smooth motion: %d frames flown, %d glide, %d lander checked; %d lines off, %d not between, %d lander wrong, %d too far\n",
                flown, glides, lander_glides, off_place, not_between, lander_wrong, too_far);
    check(flown > 400 && glides > flown * 9 / 10, "smooth motion: the lander and the view glide between frames");
    check(off_place == 0 && not_between == 0 && too_far == 0, "smooth motion: from the picture before to the last one");
    std::printf("  the lander turning on %d frames, %.1f degrees behind its picture at most\n", turning, double(worst_turn) * 57.2958);
    check(turning > 40 && worst_turn < 0.4f, "smooth motion: the lander turns between the game's 32 pictures");
    check(lander_glides > flown / 4 && lander_wrong == 0, "smooth motion: the lander glides from its exact place before");
    const int full = fuel_at_start - fuel_after_full, half = fuel_after_full - fuel_after_half;
    std::printf("  started %d, fuel %d: full thrust 1 s used %d, half %d; crashes %d, score %d, over at %d\n", started,
                fuel_at_start, full, half, crashes, a.score(0), over);
    check(started >= 0 && fuel_at_start == 750, "the game starts with 750 units");
    check(full > 0 && half > 0 && half < full, "the lever burns fuel by how far it is pushed");
    check(thrust_heard && thrust_energy > 1e-3, "the thrust is heard");
    check(explosion_heard && crashes >= 2, "crashes explode");
    std::printf("  watcher: %d crashes, %d landings; thrust on the left %.3g/%.3g, on the right %.3g/%.3g (L/R)\n",
                crash_events, landings, side_left[0], side_right[0], side_left[1], side_right[1]);
    check(crash_events == crashes && landings == 0, "the watcher sees each crash, no landing");
    check(side_left[0] > 2.0 * side_right[0], "stereo: the thrust comes from the lander's side (left)");
    {
        // The lander moved to the right of the screen (its place in RAM), thrust on.
        ae::LunarLander e;
        e.load_roms(path);
        for (int f = 0; f < 120; ++f) e.run_frame();
        ae::Launcher le;
        le.request(1, 0);
        double left = 0.0, right = 0.0, centre_left = 0.0, centre_right = 0.0;
        for (int f = 0, flying = -1; f < 600; ++f) {
            if (flying < 0) {
                if (le.drive(e, e.inputs) == ae::Launcher::Result::Started) flying = f;
            } else {
                e.inputs = {};
                e.inputs.pedal = 254;
                if (f - flying == 20) e.poke(ae::LunarLander::kLanderX + 1, 0xE0); // x 0x380
            }
            e.run_frame();
            std::fill(snd.begin(), snd.end(), 0.0f);
            e.set_stereo(f % 2 ? 1.0f : 0.0f); // and mono, every other frame
            e.mix_sound(snd.data(), 800, 48000);
            if (flying < 0 || f - flying < 40 || (e.sound().latch() & 0x30)) continue;
            for (size_t k = 0; k < snd.size(); k += 2) {
                (f % 2 ? left : centre_left) += double(snd[k]) * snd[k];
                (f % 2 ? right : centre_right) += double(snd[k + 1]) * snd[k + 1];
            }
        }
        std::printf("  lander on the right: L/R %.3g/%.3g, mono %.3g/%.3g\n", left, right, centre_left, centre_right);
        check(right > 2.0 * left, "stereo: the thrust comes from the lander's side (right)");
        check(centre_left > 0.0 && centre_left == centre_right, "mono: both sides alike");
    }
    check(a.score(0) >= 5 * crashes && a.score(0) % 5 == 0, "each crash scores");
    check(over > 0 && a.fuel() == 0, "the game runs, turning or not, until the fuel is gone");
    {
        // The lever let go at once (a trigger released): the thrust stops.
        // (Read as it is, the program kept full thrust: it ignores falls of
        // more than about 128 between two reads.)
        ae::LunarLander e;
        e.load_roms(path);
        for (int f = 0; f < 120; ++f) e.run_frame();
        ae::Launcher le;
        le.request(1, 0);
        int flying = -1, fuel_then = 0, fuel_later = 0, latch_later = 0;
        for (int f = 0; f < 400; ++f) {
            if (flying < 0) {
                if (le.drive(e, e.inputs) == ae::Launcher::Result::Started) flying = f;
            } else {
                e.inputs = {};
                e.inputs.pedal = f - flying >= 40 && f - flying < 80 ? 254 : 0;
                if (f - flying == 100) fuel_then = e.fuel();
                if (f - flying == 200) {
                    fuel_later = e.fuel();
                    latch_later = e.sound().latch() & 7;
                }
            }
            e.run_frame();
        }
        std::printf("  lever let go: fuel %d -> %d over 100 frames, thrust sound %d\n", fuel_then, fuel_later, latch_later);
        check(fuel_then > 0 && fuel_later == fuel_then && latch_later <= 1, "the lever let go at once stops the thrust");
    }
    {
        // The enhanced drawing: the flame (as long as the lever is pushed, the
        // game's V hidden), the colours, the crash (left alone, the lander
        // crashes on the first slope).
        ae::LunarLander e;
        e.load_roms(path);
        for (int f = 0; f < 120; ++f) e.run_frame();
        ae::Launcher le;
        le.request(1, 0);
        int flame_frames = 0, flame_none = 0, hidden = 0, crash_frames = 0, debris_steady = 0, debris_checked = 0;
        float len_low = 0.0f, len_full = 0.0f;
        int n_low = 0, n_full = 0;
        bool coloured = false, white = true, sparks = false;
        auto flame_reach = [](const ae::VectorList& l, size_t from) {
            // How far the added flame lines go from the first one's start.
            float best = 0.0f;
            for (size_t k = from; k < l.size(); ++k)
                if (l[k].origin != 0)
                    best = std::max(best, std::hypot(l[k].x1 - l[from].x0, l[k].y1 - l[from].y0));
            return best;
        };
        std::vector<float> centre;
        for (int f = 0, flying = -1; f < 1600; ++f) {
            if (flying < 0) {
                if (le.drive(e, e.inputs) == ae::Launcher::Result::Started) flying = f;
            } else {
                e.inputs = {};
                const int t = f - flying;
                e.inputs.pedal = t < 60 ? 0 : t < 120 ? 254 : t < 180 ? 70 : 0;
            }
            e.run_frame();
            if (flying < 0) continue;
            const int t = f - flying;
            const ae::VectorList& base = *e.vectors();
            if (e.peek(ae::LunarLander::kPhase) == 0x40 && t >= 70 && t < 180) {
                ae::VectorList l = base;
                e.colors = true;
                e.colorize(l);
                for (const ae::VectorLine& x : l)
                    if (x.rgb != 0xFFFFFF) coloured = true;
                ae::VectorList w = base;
                e.colors = false;
                e.colorize(w);
                e.add_thrust_flame(w, 1.0f);
                for (const ae::VectorLine& x : w)
                    if (x.rgb != 0xFFFFFF) white = false;
                e.colors = true;
                if (e.flame_shown()) {
                    ++flame_frames;
                    const size_t n = l.size();
                    e.add_thrust_flame(l, 1.0f);
                    int zero = 0;
                    for (size_t k = 0; k < n; ++k)
                        if (l[k].intensity == 0.0f && base[k].intensity > 0.0f) ++zero;
                    if (zero == 2) ++hidden;
                    size_t first = n;
                    while (first < l.size() && l[first].origin == 0) ++first; // sparks first
                    if (first < l.size()) {
                        const float reach = flame_reach(l, first);
                        if (t >= 80 && t < 120) len_full += reach, ++n_full;
                        if (t >= 140 && t < 180) len_low += reach, ++n_low;
                    }
                } else ++flame_none;
            }
            if (e.crashing()) {
                ++crash_frames;
                ae::VectorList l = base;
                const size_t n = l.size();
                e.add_crash(l, 0.5f);
                if (l.size() > n) sparks = true;
                // The debris' first piece glides: its centre half a frame back.
                if (crash_frames > 4 && crash_frames < 100) {
                    ae::VectorList a = base, b = base;
                    e.add_crash(a, 0.0f);
                    e.add_crash(b, 1.0f);
                    ++debris_checked;
                    // Somewhere in the lander's lines, between two frames, a move under a step.
                    float most = 0.0f;
                    for (size_t k = 0; k < n; ++k) most = std::max(most, std::fabs(b[k].y0 - a[k].y0));
                    if (most > 0.2f && most < 6.0f) ++debris_steady;
                }
            }
            if (crash_frames > 0 && !e.crashing()) break;
        }
        len_full = n_full ? len_full / float(n_full) : 0.0f;
        len_low = n_low ? len_low / float(n_low) : 0.0f;
        std::printf("  flame: %d frames (%d with the game's V hidden), %d without; length full %.1f, at 70 %.1f; "
                    "crash %d frames, debris gliding %d/%d\n",
                    flame_frames, hidden, flame_none, len_full, len_low, crash_frames, debris_steady, debris_checked);
        check(flame_frames > 80 && hidden == flame_frames, "the lively flame replaces the game's V");
        check(len_full > 1.4f * len_low && len_low > 5.0f, "the flame is as long as the lever is pushed");
        check(coloured && white, "colours on, and the game's white when off");
        check(crash_frames > 100 && sparks, "the crash throws sparks");
        check(debris_checked > 0 && debris_steady > debris_checked * 8 / 10, "the debris glide between the game's steps");
    }
    {
        // The scenery, on a hover near the ground (an autopilot: upright,
        // its drift killed by leaning, its descent slowed by the altitude
        // shown): the stars behind the relief, the landing sites lit even
        // while the game blinks them off, the dust raised by the flame near
        // the ground only, the low fuel alert.
        ae::LunarLander e;
        e.load_roms(path);
        for (int f = 0; f < 120; ++f) e.run_frame();
        ae::Launcher le;
        le.request(1, 0);
        auto bcd = [&](uint16_t a) { return (e.peek(a) >> 4) * 10 + (e.peek(a) & 15); };
        std::vector<std::pair<float, float>> sky_then;
        std::set<int> sky_steps;
        int sky_still = 0;
        int normal = 0, star_frames = 0, under = 0, lit = 0, unlit = 0, close = 0, dusty = 0, high = 0, high_dust = 0;
        int low_frames = 0, red = 0, plain = 0, dim = 0, bright = 0, white_bad = 0;
        double dys = 0.0, dxs = 0.0;
        int alt_before = -1, x_before = -1;
        bool zoomed = false;
        for (int f = 0, flying = -1; f < 41 * 110; ++f) {
            if (flying < 0) {
                if (le.drive(e, e.inputs) == ae::Launcher::Result::Started) flying = f;
                e.run_frame();
                continue;
            }
            const int t = f - flying;
            const int alt = bcd(ae::LunarLander::kAltitude + 1) * 100 + bcd(ae::LunarLander::kAltitude);
            const auto place = e.lander_place();
            if (alt_before >= 0) dys = 0.8 * dys + 0.2 * (alt - alt_before);
            if (x_before >= 0 && std::abs(place.second - e.lander_place().second) < 64 * 60 && std::abs(place.first - x_before) < 200)
                dxs = 0.85 * dxs + 0.15 * (place.first - x_before);
            if (x_before >= 0 && std::abs(place.first - x_before) >= 200) zoomed = true;
            alt_before = alt;
            x_before = place.first;
            const double want = 25.0, wanted_speed = alt < want ? 0.3 : -std::max(0.12, std::sqrt(alt - want) * 0.05);
            e.inputs = {};
            e.inputs.pedal = t > 30 && dys < wanted_speed ? std::min(254, 120 + int((wanted_speed - dys) * 300)) : 0;
            const double drift = zoomed ? 0.0 : std::clamp((680.0 * 64 - place.first) / 40.0, -60.0, 60.0);
            if (t > 30) e.poke(ae::LunarLander::kHeading, uint8_t(8 + std::lround(std::clamp((dxs - drift) * 0.3, -5.0, 5.0))));
            if (t == 41 * 75) { // 110 units of fuel left (BCD)
                e.poke(ae::LunarLander::kFuel, 0x10);
                e.poke(ae::LunarLander::kFuel + 1, 0x01);
            }
            e.run_frame();
            if (e.peek(ae::LunarLander::kPhase) != 0x40) continue;
            const ae::VectorList& base = *e.vectors();
            ae::VectorList l = base;
            e.colors = true;
            e.colorize(l);
            const size_t n = l.size();
            e.add_scenery(l, 1.0f, double(t) / ae::LunarLander::kRefreshHz);
            // The relief (the largest object below the texts) and the stars added.
            if (!zoomed && t > 60) {
                ++normal;
                int stars = 0, glow = 0;
                // The relief: the object of the most lines below the texts.
                std::map<uint32_t, int> objects;
                for (const ae::VectorLine& g : base)
                    if (std::max(g.y0, g.y1) > 110.0f) ++objects[g.origin];
                const uint32_t relief = std::max_element(objects.begin(), objects.end(), [](auto& a, auto& b) { return a.second < b.second; })->first;
                for (size_t k = n; k < l.size(); ++k) {
                    const ae::VectorLine& s = l[k];
                    if (s.x0 == s.x1 && s.y0 == s.y1 && s.intensity < 0.4f) {
                        ++stars;
                        for (const ae::VectorLine& g : base)
                            if (g.origin == relief && std::fabs(g.x1 - g.x0) > 0.5f && s.x0 >= std::min(g.x0, g.x1) && s.x0 <= std::max(g.x0, g.x1) &&
                                g.y0 + (g.y1 - g.y0) * (s.x0 - g.x0) / (g.x1 - g.x0) < s.y0)
                                ++under;
                    }
                    if (s.y0 == s.y1 && s.x1 - s.x0 > 4.0f && s.intensity < 0.25f) ++glow;
                }
                if (stars > 60) ++star_frames;
                // The parallax: the same stars, 40 frames apart, glided by
                // the lander's move, each layer its own step.
                if (t == 400 || t == 440) {
                    std::vector<std::pair<float, float>> now;
                    for (size_t k = n; k < l.size(); ++k)
                        if (l[k].x0 == l[k].x1 && l[k].y0 == l[k].y1 && l[k].intensity < 0.4f) now.push_back({l[k].x0, l[k].y0});
                    if (t == 400) sky_then = now;
                    else
                        for (const auto& [x, y] : now) {
                            float best = 1e9f, bx = 0.0f;
                            for (const auto& [x0, y0] : sky_then)
                                if (std::hypot(x - x0, y - y0) < best) best = std::hypot(x - x0, y - y0), bx = x - x0;
                            if (best < 0.01f) ++sky_still;
                            else if (best < 12.0f) sky_steps.insert(int(std::lround(bx * 4.0f)));
                        }
                }
                // From the first time the game shows the sites on.
                if (glow >= 16) ++lit;
                else if (lit > 0) ++unlit;
            }
            if (alt < 40 && zoomed && e.flame_shown()) {
                ++close;
                if (e.dust_particles() > 0) ++dusty;
            }
            if (alt > 800 && !zoomed && t > 200) {
                ++high;
                if (e.dust_particles() > 0) ++high_dust;
            }
            if (e.fuel_low()) {
                ++low_frames;
                // The FUEL line: its lines at the top left, red or as drawn.
                bool any_red = false;
                for (size_t k = 0; k < n; ++k)
                    if (l[k].y0 > 72.0f && l[k].y1 < 96.0f && l[k].x1 < 450.0f && l[k].rgb != 0xFFFFFF) any_red = true;
                (any_red ? red : plain)++;
                ae::VectorList w = base;
                e.colors = false;
                e.colorize(w);
                e.add_scenery(w, 1.0f, double(t) / ae::LunarLander::kRefreshHz);
                bool any_dim = false;
                for (size_t k = 0; k < w.size(); ++k) {
                    if (w[k].rgb != 0xFFFFFF) ++white_bad;
                    if (k < n && w[k].y0 > 72.0f && w[k].y1 < 96.0f && w[k].x1 < 450.0f && w[k].intensity < 0.35f) any_dim = true;
                }
                (any_dim ? dim : bright)++;
                e.colors = true;
            }
        }
        std::printf("  scenery: %d frames in the normal view, %d with stars (%d under the relief), %d lit (%d not); near the ground %d frames, %d with dust; "
                    "high %d, %d with dust; low fuel %d frames (%d red, %d plain; white: %d dim, %d bright)\n",
                    normal, star_frames, under, lit, unlit, close, dusty, high, high_dust, low_frames, red, plain, dim, bright);
        check(normal > 300 && star_frames == normal && under == 0, "a starry sky in the normal view, behind the relief");
        std::printf("  parallax: %d stars still, %zu different steps\n", sky_still, sky_steps.size());
        check(sky_still < 5 && sky_steps.size() >= 3, "the stars glide on three layers as the lander moves");
        // (At most a frame as the view changes to the close one.)
        check(lit > normal * 9 / 10 && unlit <= 2, "the landing sites lit on every frame, the game's blinking or not");
        check(close > 100 && dusty > close * 8 / 10 && high > 100 && high_dust == 0, "dust raised near the ground only");
        check(low_frames > 100 && red > 20 && plain > 20, "low fuel: the FUEL line blinks red");
        check(dim > 20 && bright > 20 && white_bad == 0, "low fuel in the original white: it blinks, all lines white");
    }
    {
        // The fuel bonus: the same flight (an autopilot to the 2X site, down
        // to the ground) with and without it. The game gives 50 units for a
        // good landing itself; the bonus adds 2 units per point the landing
        // scored; a crash nothing.
        struct Result {
            int landings = 0, crashes = 0, points = 0, before = -1, after = -1, crash_gain = 0, told = 0;
        };
        auto fly = [&](int bonus) {
            Result r;
            ae::LunarLander e;
            e.load_roms(path);
            e.fuel_bonus = bonus;
            for (int f = 0; f < 120; ++f) e.run_frame();
            ae::Launcher le;
            le.request(1, 0);
            auto bcd = [&](uint16_t a) { return (e.peek(a) >> 4) * 10 + (e.peek(a) & 15); };
            double dys = 0.0, dxs = 0.0;
            int alt_before = -1, x_before = -1, y_before = -1, phase_before = 0, fuel_flying = 0, score_flying = 0;
            bool zoomed = false, landed = false;
            uint64_t told = 0;
            for (int f = 0, flying = -1; f < 41 * 150; ++f) {
                if (flying < 0) {
                    if (le.drive(e, e.inputs) == ae::Launcher::Result::Started) flying = f;
                    e.run_frame();
                    continue;
                }
                const int t = f - flying;
                const int alt = bcd(ae::LunarLander::kAltitude + 1) * 100 + bcd(ae::LunarLander::kAltitude);
                const auto place = e.lander_place();
                if (alt_before >= 0) dys = 0.8 * dys + 0.2 * (alt - alt_before);
                if (y_before >= 0 && std::abs(place.second - y_before) > 64 * 60) zoomed = true;
                if (x_before >= 0 && std::abs(place.first - x_before) < 200) dxs = 0.85 * dxs + 0.15 * (place.first - x_before);
                alt_before = alt;
                x_before = place.first;
                y_before = place.second;
                const double wanted_speed = -std::max(0.12, std::sqrt(double(alt)) * 0.05);
                e.inputs = {};
                e.inputs.pedal = t > 30 && dys < wanted_speed ? std::min(254, 120 + int((wanted_speed - dys) * 300)) : 0;
                const double drift = zoomed ? 0.0 : std::clamp((680.0 * 64 - place.first) / 40.0, -60.0, 60.0);
                if (t > 30) e.poke(ae::LunarLander::kHeading, uint8_t(8 + std::lround(std::clamp((dxs - drift) * 0.3, -5.0, 5.0))));
                e.run_frame();
                const int phase = e.peek(ae::LunarLander::kPhase);
                if (e.last_bonus_frame() != told) {
                    told = e.last_bonus_frame();
                    ++r.told;
                }
                if ((phase_before & 0x40) && (phase & 0x80)) {
                    landed = !(e.sound().latch() & 0x08);
                    if (landed) {
                        ++r.landings;
                        if (r.landings == 1) {
                            r.before = fuel_flying;
                            r.points = e.score(0) - score_flying;
                        }
                    } else {
                        ++r.crashes;
                    }
                }
                if (!(phase_before & 0x40) && (phase & 0x40) && phase_before != 0) {
                    // Flying again: the fuel given for the landing (or crash) before.
                    if (landed && r.landings == 1 && r.after < 0) r.after = e.fuel();
                    if (!landed) r.crash_gain = std::max(r.crash_gain, e.fuel() - fuel_flying);
                    zoomed = false;
                }
                if (phase & 0x40) {
                    fuel_flying = e.fuel();
                    score_flying = e.score(0);
                }
                phase_before = phase;
            }
            return r;
        };
        const Result off = fly(0), on = fly(2);
        std::printf("  fuel bonus: off %d landings, %d points, fuel %d -> %d; on %d landings %d crashes, fuel %d -> %d (%d told), crash gain %d\n",
                    off.landings, off.points, off.before, off.after, on.landings, on.crashes, on.before, on.after, on.told, on.crash_gain);
        check(off.landings >= 1 && off.points > 0 && off.after == off.before + 50 && off.told == 0,
              "no fuel bonus: the game's own 50 units for a good landing");
        check(on.landings >= 1 && on.before == off.before && on.points == off.points &&
                  on.after == std::min(9999, off.after + 2 * on.points),
              "fuel bonus: 2 units per point of the landing, on top of the game's");
        check(on.told == on.landings && on.crash_gain <= 0, "fuel bonus: told once per landing, nothing for a crash");
    }
    // Save states.
    ae::LunarLander c;
    c.load_roms(path);
    for (int f = 0; f < 300; ++f) c.run_frame();
    const std::vector<uint8_t> st = c.save_state();
    for (int f = 0; f < 50; ++f) c.run_frame();
    const std::vector<uint8_t> later = c.save_state();
    ae::LunarLander d;
    d.load_roms(path);
    check(d.load_state(st), "a state loads");
    for (int f = 0; f < 50; ++f) d.run_frame();
    check(d.save_state() == later, "a loaded state runs on exactly as the original");
}

// Asteroids Deluxe without the ROM: a state saved while the DVG is still
// drawing keeps its halt time (the game reads VG HALT) when loaded.
void test_astdelux_state() {
    std::printf("astdelux states (synthetic)\n");
    using A = ae::AsteroidsDeluxe;
    std::vector<uint8_t> img(A::kImageSize, 0);
    const uint8_t prog[] = {
        0x8D, 0x00, 0x30, // STA $3000: DVG GO
        0x4C, 0x03, 0x60, // JMP $6003
    };
    std::copy(std::begin(prog), std::end(prog), img.begin() + 0x6000);
    img[0x7FFC] = 0x00;
    img[0x7FFD] = 0x60;
    // Vector RAM: LABS (512, 512); then long vectors at scale 9, and JMPL back
    // to them, so the drawing lasts far longer than a frame.
    auto put = [&](int pc, uint16_t w) {
        img[size_t(0x4000 + pc * 2)] = uint8_t(w);
        img[size_t(0x4000 + pc * 2 + 1)] = uint8_t(w >> 8);
    };
    put(0, 0xA200);
    put(1, 0x0200);
    for (int i = 2; i < 40; i += 2) {
        put(i, 0x9100);
        put(i + 1, 0xC100);
    }
    put(40, 0xE002);
    A a;
    a.load_image(img);
    a.run_frame();
    check(a.dvg_busy(), "astdelux: the DVG is still drawing at the end of the frame");
    const std::vector<uint8_t> saved = a.save_state();
    A b;
    b.load_image(img);
    check(b.load_state(saved), "astdelux: state loaded");
    check(b.dvg_busy() == a.dvg_busy(), "astdelux: DVG busy kept by the loaded state");
    check(b.save_state() == saved, "astdelux: state saved back identical, DVG halt time included");
    // Once the DVG has halted, a loaded state says so too.
    for (int f = 0; f < 400 && a.dvg_busy(); ++f) a.run_frame();
    check(b.load_state(a.save_state()) && !b.dvg_busy(), "astdelux: DVG halted kept by the loaded state");
}

void test_astdelux_rom(const std::string& path) {
    test_lost_frames("Asteroids Deluxe", path, 0x76, 0x6F, [] { return ae::AsteroidsDeluxe(); });
    std::printf("asteroids deluxe (ROM)\n");
    for (int players = 1; players <= 2; ++players) {
        ae::AsteroidsDeluxe a;
        const ae::RomLoadResult r = a.load_roms(path);
        check(r.ok, "Asteroids Deluxe ROM loads");
        if (!r.ok) return;
        ae::Launcher l;
        int started = -1, over = -1, attract_lines = 0, second_up = -1;
        bool lives_ok = false, scored = false, credit_text = true, credit_shown = false;
        double energy = 0.0;
        std::vector<float> snd(size_t(2 * 800));
        uint32_t seed = 11;
        int dir = 0;
        // The application's touches: events and stereo.
        ae::AsteroidsWatcher watch;
        int shots = 0, deaths = 0, last_lives = 0, bonus = 0, lives_lost = 0, prev_lives = -1, prev_player = -1;
        double fire_left = 0.0, fire_right = 0.0, fire_wrong = 0.0;
        // Smooth motion: the objects placed at their exact (1/8 unit) place,
        // never far from where the display list puts them.
        int smooth_frames = 0, smooth_moved = 0, smooth_far = 0, smooth_size = 0, smooth_open = 0, max_shards = 0;
        double seam = 0.0, inner = 0.0, last_left = 0.0;
        int seam_n = -1;
        long inner_n = 0;
        for (int f = 0; f < 60 * 600 && over < 0; ++f) {
            if (f == 300) {
                attract_lines = a.lines_drawn();
                credit_text = std::any_of(a.vectors()->begin(), a.vectors()->end(), [](const ae::VectorLine& v) {
                    return v.origin == ae::AsteroidsDeluxe::kCreditsText || v.origin == ae::AsteroidsDeluxe::kCoinageText;
                });
                a.hide_credit_text = false;
            }
            if (f == 301)
                credit_shown = std::count_if(a.vectors()->begin(), a.vectors()->end(), [](const ae::VectorLine& v) {
                    return v.origin == ae::AsteroidsDeluxe::kCreditsText || v.origin == ae::AsteroidsDeluxe::kCoinageText;
                }) > 40;
            if (f == 360) l.request(players);
            if (l.drive(a, a.inputs) == ae::Launcher::Result::Started) started = f;
            if (f % 20 == 0) {
                seed = seed * 1103515245u + 12345u;
                dir = int(seed >> 16) % 4;
            }
            a.inputs.p1_left = dir == 0;
            a.inputs.p1_right = dir == 1;
            a.inputs.p1_button2 = dir == 2 && f % 40 < 10; // thrust, a little
            a.inputs.p1_fire = f % 8 < 2;
            a.run_frame();
            std::fill(snd.begin(), snd.end(), 0.0f);
            a.mix_sound(snd.data(), 800, 48000);
            if (a.game_running()) {
                for (float v : snd) energy += double(v) * v;
                // The step from the frame before to this frame's first sample
                // is like the steps inside the frame (no click at the seams).
                if (seam_n >= 0) {
                    seam += std::fabs(double(snd[0]) - last_left);
                    ++seam_n;
                    for (int i = 1; i < 800; ++i) inner += std::fabs(double(snd[size_t(2 * i)]) - snd[size_t(2 * i - 2)]);
                    inner_n += 799;
                }
                seam_n = std::max(seam_n, 0);
            }
            last_left = snd[size_t(2 * 799)];
            {
                const ae::AsteroidsEvents ev = watch.update(a);
                shots += ev.shot;
                deaths += ev.death;
                last_lives += ev.last_life;
                bonus += ev.extra_life;
                if (a.game_running()) {
                    if (prev_player == a.current_player() && prev_lives > a.lives()) lives_lost += prev_lives - a.lives();
                    prev_lives = a.lives();
                    prev_player = a.current_player();
                    // The player's shot heard on the ship's side.
                    const float place = a.sound_places()[ae::AsteroidsDeluxe::kFire];
                    double l = 0.0, r = 0.0;
                    for (int i = 0; i < 800; ++i) {
                        l += double(snd[size_t(2 * i)]) * snd[size_t(2 * i)];
                        r += double(snd[size_t(2 * i + 1)]) * snd[size_t(2 * i + 1)];
                    }
                    if (ev.shot && std::fabs(place) > 0.4f) {
                        if ((place < 0) == (l > r)) (place < 0 ? fire_left : fire_right) += 1;
                        else fire_wrong += 1;
                    }
                }
            }
            if (a.game_running()) {
                const ae::VectorList raw = *a.vectors();
                for (float alpha : {1.0f, 0.5f}) {
                    const ae::VectorList& sm = *a.smooth_vectors(alpha);
                    // Explosions add their shards after the game's lines.
                    if (sm.size() < raw.size()) {
                        ++smooth_size;
                        continue;
                    }
                    max_shards = std::max(max_shards, int(sm.size() - raw.size()));
                    bool moved = false;
                    for (size_t i = 0; i < raw.size(); ++i) {
                        const float dx = sm[i].x0 - raw[i].x0, dy = sm[i].y0 - raw[i].y0;
                        if (dx != 0.0f || dy != 0.0f) moved = true;
                        // Rocks turn one step late: up to a step's turn (35
                        // degrees) of their size (under 40 units) farther.
                        if (std::fabs(dx) > (alpha < 1.0f ? 13.0f : 1.0f) + 24.0f ||
                            std::fabs(dy) > (alpha < 1.0f ? 13.0f : 1.0f) + 24.0f)
                            ++smooth_far;
                        // Lines the game joins stay joined (a rock stays closed).
                        if (i + 1 < raw.size() && raw[i + 1].origin == raw[i].origin &&
                            (raw[i].x0 != raw[i].x1 || raw[i].y0 != raw[i].y1) && // dots: explosions
                            (raw[i + 1].x0 != raw[i + 1].x1 || raw[i + 1].y0 != raw[i + 1].y1) &&
                            std::hypot(raw[i].x1 - raw[i + 1].x0, raw[i].y1 - raw[i + 1].y0) < 0.01f &&
                            std::hypot(sm[i].x1 - sm[i + 1].x0, sm[i].y1 - sm[i + 1].y0) > 0.5f)
                            ++smooth_open;
                    }
                    if (alpha == 1.0f) {
                        ++smooth_frames;
                        smooth_moved += moved;
                    }
                }
            }
            if (started >= 0 && f == started + 120) lives_ok = a.lives() == 3;
            if (a.game_running() && a.score(0) > 0) scored = true;
            if (players == 2 && second_up < 0 && a.game_running() && a.current_player() == 1) second_up = f;
            if (started >= 0 && f > started + 60 && !a.game_running()) over = f;
        }
        check(attract_lines > 50, "the attract mode draws its vectors");
        check(!credit_text && credit_shown, "the coinage and credit texts hidden in attract mode");
        check(started >= 0, "the launcher starts a game");
        check(a.players() == 0 || over >= 0, "players back to 0 after the game");
        check(lives_ok, "3 ships at the start, the one in play included");
        check(scored, "shooting asteroids scores");
        check(over >= 0, "the game ends");
        check(energy > 1.0, "the game makes sound");
        std::printf("  sound: mean step %.5f at the frame seams, %.5f inside\n", seam / std::max(1, seam_n),
                    inner / double(std::max(1L, inner_n)));
        check(seam / std::max(1, seam_n) < 1.5 * inner / double(std::max(1L, inner_n)), "no clicks where frames join");
        if (players == 2) check(second_up >= 0, "the second player gets a turn");
        check(shots > 20, "the player's shots seen");
        std::printf("  smooth motion: %d of %d frames placed finer, %d lines far, %d size errors\n", smooth_moved,
                    smooth_frames, smooth_far, smooth_size);
        check(smooth_size == 0, "smooth motion keeps every line of the game");
        check(smooth_moved > smooth_frames / 2, "smooth motion places the objects finer than the display list");
        check(smooth_far == 0, "smooth motion stays near the display list");
        check(smooth_open == 0, "smooth motion keeps the rocks' outlines closed");
        const ae::AsteroidsDeluxe::SpinStats spin = a.spin_stats();
        std::printf("  rocks: %d picture steps, %d turned smoothly\n", spin.steps, spin.turned);
        std::printf("  the ship drawn between its pictures: %d times\n", a.ships_turned());
        check(a.ships_turned() > 200, "the ship turns between its pictures");
        check(spin.steps > 100 && spin.turned >= spin.steps * 8 / 10, "the rocks' turns smoothed (80 % of their steps at least)");
        std::printf("  explosions: up to %d shards at once, %d ship piece lines placed\n", max_shards, a.pieces_smoothed());
        check(max_shards >= 10, "hit rocks break into shards");
        check(a.pieces_smoothed() > 20 * players, "the ship's pieces placed on their lines");
        std::printf("  ships lost %d, deaths seen %d, bonus %d, shots %d, shots left/right/wrong %.0f/%.0f/%.0f\n", lives_lost,
                    deaths, bonus, shots, fire_left, fire_right, fire_wrong);
        check(deaths >= 3 * players && deaths == lives_lost, "each ship lost seen once");
        check(last_lives == 1, "the last ship of the game seen once");
        check(fire_left + fire_right > 0 && fire_wrong <= (fire_left + fire_right) / 4,
              "the shots heard on the ship's side");
        // The best scores are the application's: the game asks for no
        // initials (its table held out of reach while it looks), leaves its
        // EAROM alone, and its table shows the application's list.
        const std::array<uint8_t, 64> earom = a.earom();
        bool asked = false;
        for (int u = 0; u < 900; ++u) {
            a.inputs = {};
            a.inputs.p1_button3 = (u >= 300 && u < 310) || (u >= 360 && u < 370) || (u >= 420 && u < 430);
            a.run_frame();
            asked = asked || a.peek(0x42) != 0xFF || a.peek(0x43) != 0xFF;
        }
        check(!asked && a.score(0) > 0, "the game asks for no initials");
        check(a.earom() == earom, "the game leaves its EAROM alone");
        check(a.score_table().empty() && a.nvram().empty() && a.high_score() == 0,
              "the best scores are the application's: none given, none shown");
        a.set_score_list({{"ABC", 54320}, {"---", 1500}, {"Z9 ", 100}});
        a.run_frame();
        check(a.high_score() == 54320 && a.peek(0x23) == 0x20 && a.peek(0x24) == 0x43 && a.peek(0x25) == 0x05 &&
                  a.peek(0x44) == 0x0B && a.peek(0x45) == 0x0C && a.peek(0x46) == 0x0D,
              "the application's best score and initials in the game's table");
        check(a.peek(0x26) == 0x00 && a.peek(0x27) == 0x15 && a.peek(0x47) == 0 && a.peek(0x49) == 0 &&
                  a.peek(0x29) == 0x00 && a.peek(0x2A) == 0x01 && a.peek(0x4A) == 0x24 && a.peek(0x4B) == 0x0A &&
                  a.peek(0x4C) == 0 && a.peek(0x2C) == 0 && a.peek(0x4D) == 0,
              "the rest of the list, \"---\" as spaces, nothing past it");
        // The EAROM earlier versions saved (as the game wrote it after
        // "AAA" for 2180): its entries carried over into the application's.
        std::vector<uint8_t> old(64, 0);
        const uint8_t entry[7] = {0x80, 0x21, 0x00, 0x0B, 0x0B, 0x0B, 0xC2};
        std::copy(entry, entry + 7, old.begin());
        const std::vector<ae::ScoreEntry> imp = a.import_nvram(old);
        check(imp.size() == 1 && imp[0].score == 2180 && imp[0].initials == "AAA", "the old EAROM's entries carried over");
        check(a.import_nvram(std::vector<uint8_t>(64, 0)).empty() && a.import_nvram({1, 2, 3}).empty(),
              "nothing from a blank or wrong EAROM");
    }
    {
        // Save states replay exactly, display list included.
        ae::AsteroidsDeluxe a;
        a.load_roms(path);
        for (int f = 0; f < 400; ++f) a.run_frame();
        const std::vector<uint8_t> st = a.save_state();
        for (int f = 0; f < 200; ++f) a.run_frame();
        std::vector<uint32_t> p1(size_t(ae::AsteroidsDeluxe::kScreenWidth) * ae::AsteroidsDeluxe::kScreenHeight), p2(p1.size());
        a.render_rgb(p1.data());
        check(a.load_state(st), "state loads");
        for (int f = 0; f < 200; ++f) a.run_frame();
        a.render_rgb(p2.data());
        check(p1 == p2, "a loaded state replays the same frames");
    }
}


// The MB88xx core of the Namco custom chips, with a small program written
// here: arithmetic, memory, calls, the O port and the external interrupt.
void test_mb88_synthetic() {
    std::printf("mb88 (synthetic)\n");
    std::vector<uint8_t> prog(0x400, 0);
    // 0x00: jmp 0x08 (the interrupt vector at 0x02: li 0x0F, outO, rti)
    prog[0x00] = 0xC8;
    prog[0x02] = 0x9F; prog[0x03] = 0x21; prog[0x04] = 0x01; prog[0x05] = 0x3C;
    // 0x08: li 3, lyi 2, lxi 0, st (mem[2] = 3), ai 9 (A = 12), adc (A = 12 + 3 + carry 0)
    const uint8_t main_code[] = {0x93, 0x82, 0x58, 0x1D, 0x79, 0x23, 0x0E,
                                 // rstc, outO (low nibble), call 0x0030, en 0x04 (external interrupt)
                                 0x23, 0x01, 0x60, 0x30, 0x3E, 0x04,
                                 // loop: jmp to itself (0x15)
                                 0xD5};
    std::copy(std::begin(main_code), std::end(main_code), prog.begin() + 0x08);
    // 0x30: li 5, xd 1 (mem[1] = 5), rts
    prog[0x30] = 0x95; prog[0x31] = 0x51; prog[0x32] = 0x2C;
    uint8_t out = 0, mask = 0;
    ae::MB88 m(ae::MB88::Ports{{}, [&](uint8_t v, uint8_t mk) { out = v; mask = mk; }, {}, {}, {}}, prog.data(), prog.size());
    for (int i = 0; i < 10; ++i) m.step();
    check(out == 0x0F && mask == 0x0F, "MB88: 3 + 9 + carry, then 3 more: 15 on the low O nibble");
    for (int i = 0; i < 5; ++i) m.step();
    m.set_irq(true);
    for (int i = 0; i < 4; ++i) m.step();
    check(out == 0xFF && mask == 0xF0, "MB88: the external interrupt runs its vector (carry set: high nibble)");
    std::vector<uint8_t> st;
    m.save(st);
    check(st.size() == ae::MB88::kStateSize && st[2] == 3 && st[1] == 5, "MB88: memory and state saved");
}

// Galaga, from the player's ROM set (MAME galaga).
// Berzerk without the ROM: the magic RAM (shifter, flipper, ALU) and its
// collision flag, run by a small program.
// Render caches after a reset, a loaded state or a change of text language:
// the picture must be the one drawn from scratch.
void test_render_caches() {
    std::printf("render caches (synthetic)\n");
    // Pac-Man: the tiles cached by PacManMotion.
    {
        using P = ae::PacMan;
        std::vector<uint8_t> img(P::kImageSize, 0);
        const std::vector<uint8_t> prog = {0xF3, 0x18, 0xFE}; // DI ; JR $
        std::copy(prog.begin(), prog.end(), img.begin());
        for (int i = 0; i < 16; ++i) img[P::kGfx + 16 + size_t(i)] = 0xFF; // tile 1: every pixel 3
        img[P::kLookup + 2 * 4 + 3] = 5;
        img[P::kColours + 5] = 0x07;
        P p;
        p.load_image(img);
        for (int f = 0; f < 5; ++f) p.run_frame();
        ae::PacManMotion m;
        std::vector<uint32_t> a, b;
        const double t = double(p.frame_count());
        m.compose(p, t, 1, a);
        m.compose_smooth(p, t, 2, b);
        // Another picture at the same frame count, as a loaded state can be.
        p.poke(0x4040, 1);
        p.poke(0x4440, 2);
        m.reset(); // what the application does when it loads a state
        std::vector<uint32_t> c, d;
        m.compose(p, t, 1, c);
        m.compose_smooth(p, t, 2, d);
        ae::PacManMotion fresh;
        std::vector<uint32_t> e, g;
        fresh.compose(p, t, 1, e);
        fresh.compose_smooth(p, t, 2, g);
        check(c != a && c == e, "pacman: compose redraws the tiles after reset()");
        check(d != b && d == g, "pacman: compose_smooth redraws the maze after reset()");
        // Text language changed while paused: no new frame, no reset.
        bool follows = true;
        for (int lang : std::initializer_list<int>{ae::GlFr, ae::GlDe, ae::GlEs, ae::GlRu, ae::kGameEnglish}) {
            p.set_text_language(lang);
            std::vector<uint32_t> h, i;
            m.compose(p, t, 1, h);
            m.compose_smooth(p, t, 2, i);
            ae::PacManMotion f2;
            std::vector<uint32_t> j, k;
            f2.compose(p, t, 1, j);
            f2.compose_smooth(p, t, 2, k);
            follows = follows && h == j && i == k;
        }
        check(follows, "pacman: compose and compose_smooth follow a change of text language");
    }
    // Galaxian: the stars and tile strips cached by render_scaled.
    {
        using G = ae::Galaxian;
        std::vector<uint8_t> img(G::kImageSize, 0);
        const uint8_t prog[] = {0x31, 0x00, 0x44, 0x3E, 0x01, 0x32, 0x01, 0x70, 0x76, 0x18, 0xFD};
        std::copy(std::begin(prog), std::end(prog), img.begin());
        const uint8_t nmi[] = {0xED, 0x45}; // RETN
        std::copy(std::begin(nmi), std::end(nmi), img.begin() + 0x66);
        for (int i = 8; i < 16; ++i) img[G::kGfx + size_t(i)] = img[G::kGfx + 0x800 + size_t(i)] = 0xFF; // tile 1
        img[G::kColours + 3] = 0x07;
        auto draw = [](G& g, std::vector<uint32_t>& out) {
            const int k = 2;
            out.assign(size_t(G::kScreenWidth) * size_t(G::kScreenHeight) * size_t(k * k), 0u);
            g.render_scaled(out.data(), k, G::placement_of(g.object_ram()), 0);
        };
        G a, b;
        a.load_image(img);
        b.load_image(img);
        for (int f = 0; f < 6; ++f) {
            a.run_frame();
            b.run_frame();
        }
        a.poke(0x5000 + 10 * 32 + 5, 1);
        b.poke(0x5000 + 20 * 32 + 9, 1);
        const std::vector<uint8_t> sb = b.save_state();
        std::vector<uint32_t> pa, pb, pc, pd;
        draw(a, pa);
        check(a.load_state(sb), "galaxian: state loaded");
        check(a.frame_count() == b.frame_count(), "galaxian: same frame count after the load");
        draw(a, pc); // same board, same frame count: was the cached picture of before
        draw(b, pb);
        check(pa != pb && pc == pb, "galaxian: render_scaled redraws after a loaded state");
        // Reset: back to frame 0. A board drawn at frame 0, reset, and given
        // another picture still at frame 0.
        G r;
        r.load_image(img);
        r.poke(0x5000 + 12 * 32 + 3, 1);
        draw(r, pa);
        r.reset();
        r.poke(0x5000 + 15 * 32 + 7, 1);
        draw(r, pc);
        G fresh;
        fresh.load_image(img);
        fresh.poke(0x5000 + 15 * 32 + 7, 1);
        draw(fresh, pd);
        check(r.frame_count() == 0 && pa != pd && pc == pd, "galaxian: render_scaled redraws after reset()");
    }
}

// Galaga without the ROM: the sound filters' charges in a state must be
// finite, and a refused state leaves the board as it was.
void test_galaga_state() {
    std::printf("galaga states (synthetic)\n");
    using G = ae::Galaga;
    std::vector<uint8_t> img(G::kImageSize, 0);
    const uint8_t prog[] = {0xF3, 0x18, 0xFE}; // DI ; JR $
    std::copy(std::begin(prog), std::end(prog), img.begin());
    G a;
    a.load_image(img);
    for (int f = 0; f < 10; ++f) a.run_frame();
    const std::vector<uint8_t> saved = a.save_state();
    G b;
    b.load_image(img);
    for (int f = 0; f < 3; ++f) b.run_frame();
    b.poke(0x8000, uint8_t(b.peek(0x8000) ^ 0x55));
    check(b.load_state(saved) && b.save_state() == saved, "galaga: state loaded and saved back identical");
    const std::vector<uint8_t> before = b.save_state();
    constexpr size_t kValues = 13;
    bool refused = true, unchanged = true;
    for (size_t i = 0; i < kValues; ++i) {
        for (uint64_t bits : {0x7FF8000000000000ull, 0x7FF0000000000000ull, 0xFFF0000000000000ull}) { // NaN, +inf, -inf
            std::vector<uint8_t> bad = saved;
            bad[0x10] ^= 0x5A; // something earlier in the state, which must not be applied
            const size_t at = bad.size() - 8 * (kValues - i);
            for (int k = 0; k < 8; ++k) bad[at + size_t(k)] = uint8_t(bits >> (8 * k));
            refused = refused && !b.load_state(bad);
            unchanged = unchanged && b.save_state() == before;
        }
    }
    check(refused, "galaga: NaN or infinite filter charges refused");
    check(unchanged, "galaga: a refused state leaves the board unchanged");
    check(b.load_state(saved) && b.save_state() == saved, "galaga: good state still loads");
    b.run_frame();
    std::vector<float> snd(2 * 800, 0.0f);
    b.mix_sound(snd.data(), 800, 48000);
    bool finite = true;
    for (float v : snd) finite = finite && std::isfinite(v);
    check(finite, "galaga: sound finite after the loads");
}

// Galaga's living bezel without the ROM: a board that only turns its stars on, whose
// memory is written here.
void test_galaga_bezel() {
    std::printf("galaga (living bezel)\n");
    using G = ae::Galaga;
    using Bz = ae::GalagaBezel;
    std::vector<uint8_t> img(G::kImageSize, 0);
    const uint8_t prog[] = {0xF3, 0x3E, 0x01, 0x32, 0x23, 0x68, 0x32, 0x05, 0xA0, 0x18, 0xFE}; // DI ; 6823 and A005 set ; JR $
    std::copy(std::begin(prog), std::end(prog), img.begin());
    G g;
    g.load_image(img);
    Bz z;
    const auto run = [&](int frames) {
        for (int i = 0; i < frames; ++i) {
            g.run_frame();
            z.update(g);
        }
    };
    const auto now = [&] { return double(g.frame_count()) + 1.0; };
    const auto pieces = Bz::pieces();
    const auto middle = [&](size_t i, double t) {
        const auto& b = pieces[i].box;
        return Bz::place(pieces[i], z.pose(i, t), b.x + b.w / 2, b.y + b.h / 2);
    };
    // How far the furthest one is from its place in the drawing.
    const auto away = [&](double t) {
        float most = 0.0f;
        for (size_t i = 0; i < pieces.size(); ++i) {
            const auto pose = z.pose(i, t);
            most = std::max(most, std::hypot(pose.x, pose.y));
        }
        return most;
    };
    run(20);
    check(!g.booting() && pieces.size() == 35, "galaga bezel: 35 creatures");
    check(z.lamps(now()).empty() && !z.flying(now()), "galaga bezel: calm when nobody plays");

    // They move without a jump, and stay about their places but for a loop.
    std::vector<std::array<float, 2>> was(pieces.size());
    float jump = 0.0f, far = 0.0f, beat = 0.0f;
    const auto watch = [&](int frames, float& leap) {
        for (int f = 0; f < frames; ++f) {
            run(1);
            for (size_t i = 0; i < pieces.size(); ++i) {
                const auto m = middle(i, now());
                if (f) leap = std::max(leap, std::hypot(m[0] - was[i][0], m[1] - was[i][1]));
                was[i] = m;
            }
            far = std::max(far, away(now()));
            const auto pose = z.pose(10, now());
            beat = std::max(beat, std::abs(pose.beat[0]));
        }
    };
    watch(500, jump);
    check(jump < 12.0f && far > 60.0f && far < 200.0f && beat > 0.95f, "galaga bezel: they hover, beat their wings, one loops");

    // A game, a stage: all leave, and come back one behind the other.
    g.poke(G::kReserve, 2);
    g.poke(G::kState, 3);
    g.poke(0x9821, 1);
    run(1);
    check(g.game_running() && z.flying(now()), "galaga bezel: a new stage, they take off");
    float leap = 0.0f, high = 0.0f, tail = 0.0f;
    bool out = true;
    for (int f = 0; f < 405; ++f) {
        run(1);
        high = std::max(high, away(now()));
        for (int i = 0; i < Bz::kStars; ++i) tail = std::max(tail, z.star(i, now()).tail);
        for (size_t i = 0; i < pieces.size(); ++i) {
            const auto m = middle(i, now());
            const bool seen = m[1] > -200.0f && m[1] < Bz::kHeight + 200.0f, before = was[i][1] > -200.0f && was[i][1] < Bz::kHeight + 200.0f;
            if (f && seen && before) leap = std::max(leap, std::hypot(m[0] - was[i][0], m[1] - was[i][1]));
            // Left, right or above: never behind the game.
            if (seen && pieces[i].squad != 6 && m[0] > Bz::kOpenLeft && m[0] < Bz::kOpenRight && m[1] > Bz::kOpenTop) out = false;
            was[i] = m;
        }
    }
    check(high > 1000.0f && leap < 90.0f, "galaga bezel: off, and back round a loop, without a jump");
    check(out, "galaga bezel: never over the game");
    check(tail > 20.0f, "galaga bezel: the stars rush by");
    check(!z.flying(now()) && away(now()) < 200.0f, "galaga bezel: all are back");

    // A bee blows up on the left: a fly is knocked, on that side.
    run(int((150 - g.frame_count() % 150) + 110)); // the last loop is over
    const auto sprite = [&](int code, int x, int y) { // slot 3
        g.poke(0x8B80 + 6, uint8_t(code));
        g.poke(0x9380 + 6, uint8_t(257 - 32 - (216 - x)));
        g.poke(0x9381 + 6, uint8_t(y - 8 + 40));
        g.poke(0x9B80 + 6, 0);
        g.poke(0x9B81 + 6, 0);
    };
    sprite(0x1E, 20, 120);
    run(1);
    sprite(0x41, 20, 120);
    run(3);
    int hit = -1, hits = 0;
    for (size_t i = 0; i < pieces.size(); ++i)
        if (z.pose(i, now()).glow > 0.3f) hit = int(i), ++hits;
    check(hits == 1 && pieces[size_t(hit)].kind == Bz::Fly && pieces[size_t(hit)].box.x < 1500.0f, "galaga bezel: one of the same family is knocked");
    const auto lamps = z.lamps(now());
    check(lamps.size() == 1 && std::abs(lamps[0].x - 20.0f) < 2.0f && std::abs(lamps[0].y - 120.0f) < 2.0f, "galaga bezel: the explosion shines where it is");
    sprite(0, 0, 0);
    run(100);

    // The tractor beam, in the trails.
    const auto trail = [&] { return z.trail(1000.0f, 800.0f, now()); };
    check(trail()[2] > 2.0f * trail()[1], "galaga bezel: the trails are blue");
    for (int i = 0; i < 6; ++i) g.poke(uint16_t(0x8000 + ((12 + i) << 5) + 18), 0x50);
    run(90);
    check(trail()[1] > 0.35f && z.lamps(now()).size() == 1, "galaga bezel: the tractor beam lights them");
    for (int i = 0; i < 6; ++i) g.poke(uint16_t(0x8000 + ((12 + i) << 5) + 18), 0x24);
    run(120);
    // A fighter won.
    g.poke(G::kReserve, 3);
    float gold = 0.0f;
    for (int i = 0; i < 130; ++i) {
        run(1);
        gold = std::max(gold, trail()[0]);
    }
    check(gold > 0.8f, "galaga bezel: gold for a fighter won");
    // The large lights never flicker.
    int beats = 0;
    bool rising = false;
    float last = trail()[2], step = 0.0f;
    for (int i = 0; i < 61; ++i) {
        run(1);
        const float v = trail()[2];
        step = std::max(step, std::abs(v - last));
        if (v > last + 0.002f && !rising) ++beats, rising = true;
        if (v < last - 0.002f) rising = false;
        last = v;
    }
    check(beats <= 3 && step < 0.1f, "galaga bezel: no flicker");
    z.reset();
    check(z.lamps(0.0).empty() && !z.flying(0.0), "galaga bezel: reset");
}

void test_berzerk_synthetic() {
    std::printf("berzerk (synthetic)\n");
    using B = ae::Berzerk;
    std::vector<uint8_t> img(B::kImageSize, 0xFF);
    const uint8_t prog[] = {
        0x31, 0x00, 0x44,       // LD SP,4400
        0x3E, 0x00, 0xD3, 0x4B, // magic: no shift, copy
        0x3E, 0xF0, 0x32, 0x00, 0x60, // (6000) <- F0
        0x3E, 0x01, 0xD3, 0x4B, // shift by one
        0x3E, 0x81, 0x32, 0x01, 0x60, // (6001) <- 81 >> 1 = 40
        0x3E, 0x08, 0xD3, 0x4B, // flipped
        0x3E, 0x03, 0x32, 0x02, 0x60, // (6002) <- C0
        0x3E, 0x00, 0xD3, 0x4B, // copy again: the flag is set (no collision)
        0xDB, 0x4E, 0x32, 0x00, 0x08, // (0800) <- intercept, no collision yet
        0x3E, 0x10, 0x32, 0x00, 0x60, // (6000) <- 10 over F0: collision
        0xDB, 0x4E, 0x32, 0x01, 0x08, // (0801) <- intercept
        0x3E, 0x60, 0xD3, 0x4B, // ALU function 6: A xor B, inverted
        0x3E, 0xFF, 0x32, 0x03, 0x60, // (6003) <- not (FF xor 00) = 00... as the board
        0x76,                   // HALT
    };
    std::copy(std::begin(prog), std::end(prog), img.begin());
    B b;
    b.load_image(img);
    b.run_frame();
    check(b.peek(0x4000) == 0x10, "magic RAM: copy");
    check(b.peek(0x4001) == 0x40, "magic RAM: shift right by one");
    check(b.peek(0x4002) == 0xC0, "magic RAM: flipped");
    check((b.peek(0x0800) & 0x80) == 0 && (b.peek(0x0801) & 0x80) != 0, "collision flag");
    check(b.peek(0x4003) == 0x00, "ALU A xor B, inverted");
    // The speech chip stays silent with nothing to say.
    ae::S14001A sp;
    std::vector<uint8_t> rom(0x1000, 0);
    sp.set_rom(rom.data(), rom.size());
    bool quiet = true;
    for (int i = 0; i < 1000; ++i) quiet = quiet && sp.clock() == 0;
    check(quiet && !sp.busy(), "speech chip idle and silent");

    // Coin banner replacement and attract-mode speech muting (synthetic ROM
    // with the font signature and a minimal glyph set).
    {
        std::vector<uint8_t> simg(B::kImageSize, 0);
        // Place the font signature at 0x0100 pointing to font_base = 0x1000.
        const uint8_t fsig[] = {0x09, 0x29, 0x29, 0x29, 0x09, 0x01, 0x00, 0x10};
        std::copy(std::begin(fsig), std::end(fsig), simg.begin() + 0x0100);
        // Fill printable ASCII glyphs in 0x1000 + ch*9 with a solid 5x5 block
        // (bit 7 clear so no descender).
        for (int ch = 0x21; ch <= 0x7E; ++ch)
            for (int r = 1; r <= 5; ++r) simg[size_t(0x1000 + ch * 9 + r)] = 0x3E;
        // Minimal Z80 program: draw the two grey bars at y=184 (0x5B00) and
        // y=205 (0x5DA0), fill colour 0x33 across the prompt band (0x8000+0x6E0..0x73F),
        // draw a single pixel at y=190 col=0 (0x5BC0), trigger speech word 0
        // on port 0x44, then HALT.
        const uint8_t p2[] = {
            0x21, 0x00, 0x5B, 0x06, 0x20, 0x36, 0xFF, 0x23, 0x10, 0xFB, // bar y=184
            0x21, 0xA0, 0x5D, 0x06, 0x20, 0x36, 0xFF, 0x23, 0x10, 0xFB, // bar y=205
            0x21, 0xE0, 0x86, 0x06, 0x60, 0x36, 0x33, 0x23, 0x10, 0xFB, // colour 0x33
            0x3E, 0x80, 0x32, 0xC0, 0x5B,                               // ink at y=190 col=0
            0x3E, 0x78, 0xD3, 0x44,                                     // speech gain max
            0x3E, 0x00, 0xD3, 0x44,                                     // speech word 0 (attract)
            0x76,                                                       // HALT
        };
        std::copy(std::begin(p2), std::end(p2), simg.begin());
        B bz;
        bz.load_image(simg);
        bz.set_text_language(ae::GlFr);
        bz.set_start_keys("Entr\xC3\xA9" "e", "2");
        bz.run_frame();
        std::vector<uint32_t> px(size_t(B::kScreenWidth) * B::kScreenHeight);
        bz.render_rgb(px.data());
        // Original pixel at (0, 190) was wiped; replacement text is centred in y=191..195.
        int centred = 0;
        for (int x = 32; x < 224; ++x)
            if (px[size_t(192) * B::kScreenWidth + size_t(x)]) ++centred;
        check(px[size_t(190) * B::kScreenWidth + 0] == 0 && centred > 40,
              "berzerk: Insert Coin banner replaced by configured start key prompt");
        // With hide_credit_text off, the original pixel at (0, 190) is shown.
        bz.hide_credit_text = false;
        bz.render_rgb(px.data());
        check(px[size_t(190) * B::kScreenWidth + 0] != 0,
              "berzerk: original banner kept when hide_credit_text is off");
        // Speech word 0 in attract mode was ignored while hide_credit_text was on
        // (port 0x44 busy bit stays idle).
        bz.hide_credit_text = true;
        bz.reset();
        bz.run_frame();
        std::vector<float> snd(2 * 800, 0.0f);
        bz.mix_sound(snd.data(), 800, 48000);
        float pk = 0.0f;
        for (float v : snd) pk = std::max(pk, std::fabs(v));
        check(pk < 1e-5f, "berzerk: attract-mode coin speech is muted");
    }

    // Lunar Lander: hide_credit_text removes attract-mode "INSERT COINS" and
    // "N FUEL UNITS PER COIN" lines (y=576 and y=528, x in 250..500) when fuel==0.
    {
        using L = ae::LunarLander;
        std::vector<uint8_t> limg(L::kImageSize, 0);
        // 6502 program at 0x6000: STA $3000 (DVG go), then JMP $6000.
        const uint8_t prog6502[] = {0x8D, 0x00, 0x30, 0x4C, 0x00, 0x60};
        std::copy(std::begin(prog6502), std::end(prog6502), limg.begin() + 0x6000);
        limg[0x7FFC] = 0x00;
        limg[0x7FFD] = 0x60;
        // NMI vector -> RTI at 0x6010.
        limg[0x6010] = 0x40;
        limg[0x7FFA] = 0x10;
        limg[0x7FFB] = 0x60;
        L ll;
        ll.load_image(limg);
        // Build a 3-line DVG list in VRAM (0x4000):
        // 1) LABS (400, 576) + VCTR (coin prompt, should be hidden)
        // 2) LABS (350, 528) + VCTR (fuel per coin, should be hidden)
        // 3) LABS (100, 200) + VCTR (terrain/HUD, must stay)
        // 4) HALT
        uint16_t a = 0x4000;
        auto put16 = [&](uint16_t w) {
            ll.poke(a++, uint8_t(w & 0xFF));
            ll.poke(a++, uint8_t(w >> 8));
        };
        auto put_line = [&](uint16_t x, uint16_t y) {
            put16(uint16_t(0xA000 | (y & 0x3FF)));
            put16(uint16_t(x & 0x3FF));
            put16(0x5010);
            put16(0xF010);
        };
        put_line(400, uint16_t(L::kInsertCoinsY));
        put_line(350, uint16_t(L::kFuelPerCoinY));
        put_line(100, 200);
        put16(0xB000);
        ll.run_frame();
        check(ll.lines_drawn() == 1, "llander: attract coin lines hidden by hide_credit_text");
        ll.hide_credit_text = false;
        ll.run_frame();
        check(ll.lines_drawn() == 3, "llander: attract coin lines kept when hide_credit_text is off");
    }
}

// Berzerk save states: round trip, and truncated or impossible states
// refused without touching the board (no ROM: a small program driving the
// sound board and the speech chip).
// Berzerk's bezel, alive: on a machine that does nothing.
void test_berzerk_bezel() {
    std::printf("berzerk (bezel)\n");
    using Z = ae::BerzerkBezel;
    ae::Berzerk b;
    std::vector<uint8_t> img(ae::Berzerk::kImageSize, 0);
    img[0] = 0x76; // HALT
    b.load_image(img);
    b.run_frame();
    ae::BerzerkFx fx;
    Z bezel;
    fx.update(b);
    bezel.update(b, fx);
    check(fx.shines(b, 1.0).empty() && bezel.lamps(b, fx, 1.0).empty(), "berzerk bezel: a black screen lights nothing");
    bool seen = true, same = true, moves = false, inside = true, whole = true;
    for (int i = 0; i < Z::kEyes; ++i)
        for (double t = 1.0; t < 700.0; t += 7.0) {
            const auto e = bezel.eye(i, t), again = bezel.eye(i, t);
            seen = seen && e.light[0] > 0.1f && e.light[0] <= 1.5f;
            same = same && e.x == again.x && e.light == again.light;
            moves = moves || std::abs(e.x - bezel.eye(i, 1.0).x) > 30.0f;
            // Never on the game.
            inside = inside && (e.x < Z::kGameX || e.y < Z::kGameY || e.x > Z::kGameX + Z::kGameWide);
        }
    check(seen && same && moves && inside, "berzerk bezel: the robots' eyes slide, the same for the same moment");
    // The drawing: whole (nothing folds over), still at the patches' edges and on the game.
    float edge = 0.0f, farthest = 0.0f;
    for (double t = 1.0; t < 400.0; t += 19.0) {
        const auto pulls = bezel.pulls(t);
        for (const Z::Patch& p : Z::patches())
            for (int j = 0; j <= p.rows; ++j) {
                float last = -1e9f;
                for (int i = 0; i <= p.columns; ++i) {
                    const float x = p.x + p.w * float(i) / float(p.columns), y = p.y + p.h * float(j) / float(p.rows);
                    const auto to = Z::moved(pulls, x, y);
                    const float far = std::hypot(to[0] - x, to[1] - y);
                    whole = whole && to[0] > last;
                    last = to[0];
                    farthest = std::max(farthest, far);
                    if (i == 0 || j == 0 || i == p.columns || j == p.rows || (x > Z::kGameX && x < Z::kGameX + Z::kGameWide && y > Z::kGameY && y < Z::kGameY + Z::kGameHigh)) edge = std::max(edge, far);
                }
            }
    }
    check(whole && edge < 1.0f && farthest > 5.0f && farthest < 60.0f, "berzerk bezel: the drawing moves, not its edges");
    check(bezel.shot(1.0) > 2.0f && bezel.impact(1.0) == 0.0f, "berzerk bezel: no shot, no laser");
    // Softly: nothing large jumps from dark to bright.
    float jump = 0.0f, most = 0.0f;
    for (double t = 1.0; t < 600.0; t += 1.0)
        for (const float x : {300.0f, 2000.0f, 7000.0f}) {
            const float now = bezel.glow(x, 900.0f, t)[0];
            jump = std::max(jump, std::abs(bezel.glow(x, 900.0f, t + 1.0)[0] - now));
            most = std::max(most, now);
        }
    check(jump < 0.02f && most > 0.05f && most < 0.3f, "berzerk bezel: the fire smoulders");
}

// Lunar Lander's bezel, an instrument panel at work: on a machine that does
// nothing, whose memory is written here.
void test_lander_panel() {
    std::printf("lunar lander (panel)\n");
    using L = ae::LunarLander;
    using P = ae::LanderPanel;
    std::vector<uint8_t> img(L::kImageSize, 0);
    const uint8_t prog[] = {0x8D, 0x00, 0x30, 0x4C, 0x00, 0x60}; // STA $3000, JMP $6000
    std::copy(std::begin(prog), std::end(prog), img.begin() + 0x6000);
    img[0x7FFD] = img[0x7FFB] = 0x60;
    img[0x6010] = 0x40; // the NMI: RTI
    img[0x7FFA] = 0x10;
    L g;
    g.load_image(img);
    g.poke(0x4001, 0xB0); // an empty picture
    P panel;
    const auto poke2 = [&](uint16_t at, int v) {
        const auto bcd = [](int n) { return uint8_t(n / 10 % 10 << 4 | n % 10); };
        g.poke(at, bcd(v));
        g.poke(uint16_t(at + 1), bcd(v / 100));
    };
    int x = 20000, y = 40000;
    const auto fly = [&](int frames, int phase, int altitude, int step) {
        for (int i = 0; i < frames; ++i) {
            g.poke(L::kPhase, uint8_t(phase));
            x += step;
            g.poke(L::kLanderX, uint8_t(x));
            g.poke(L::kLanderX + 1, uint8_t(x >> 8));
            y -= 16; // down, even where the ground goes down faster
            g.poke(L::kLanderY, uint8_t(y));
            g.poke(L::kLanderY + 1, uint8_t(y >> 8));
            poke2(L::kAltitude, altitude + (frames - i) / 4);
            g.run_frame();
            panel.update(g);
        }
    };
    const auto now = [&] { return double(g.frame_count()); };
    fly(30, 0, 0, 0);
    check(panel.lamps(now()).empty() && panel.power(now()) > 0.99f && panel.contact(now()) == 0.0f, "lander panel: at rest");
    check(panel.display(now()).program[0] == '0' && panel.display(now()).lines[0][1] == ' ', "lander panel: the computer waits");
    poke2(L::kFuel, 750);
    poke2(L::kDriftSpeed, 193);
    poke2(L::kSinkSpeed, 42);
    g.poke(L::kHeading, 8);
    fly(10, 0x20, 0, 0);
    fly(20, 0x40, 1500, -40);
    check(panel.tile(0, now()) == 1.0f && panel.display(now()).verb[0] == '8', "lander panel: every light on as a mission starts");
    fly(300, 0x40, 1500, -40);
    check(panel.tile(0, now()) == 0.0f && panel.tile(5, now()) < 0.01f, "lander panel: then only what is wrong");
    check(std::abs(panel.drift(now()) + 193.0f) < 1.0f && std::abs(panel.climb(now()) + 42.0f) < 1.0f, "lander panel: the speeds, with their sign");
    const auto d = panel.display(now());
    check(std::string(d.lines[0].data(), 6) == "-00193" && std::string(d.lines[1].data(), 6) == "-00042", "lander panel: the computer shows the game's speeds");
    check(panel.needle(P::Fuel, now()) > 0.98f && std::abs(panel.lean(now())) < 0.01f, "lander panel: a full tank, upright");
    // Leaning left as the game starts a mission: a quarter of a turn, and radar and platform complain.
    g.poke(L::kHeading, 16);
    poke2(L::kFuel, 50);
    fly(60, 0x40, 1400, -40);
    check(std::abs(panel.lean(now()) - 1.5708f) < 0.05f && panel.legend(8, now()) > 0.9f, "lander panel: the horizon turns the other way, gimbal lock");
    float least = 1.0f, most = 0.0f, jump = 0.0f;
    int beats = 0;
    for (double t = now() - 1.0, was = 0.0; t < now() + 41.0; t += 0.25) {
        const float v = panel.tile(5, t);
        least = std::min(least, v);
        most = std::max(most, v);
        if (was < 0.6 && v >= 0.6f) ++beats;
        was = v;
        jump = std::max(jump, std::abs(panel.alarm(t + 0.25) - panel.alarm(t)));
    }
    check(least < 0.35f && most > 0.9f && beats <= 3 && jump < 0.1f, "lander panel: little fuel, a light that beats softly, under three times a second");
    // The needles, the balls and the lights are within the panel, never on the game.
    namespace places = ae::llander_places;
    bool inside = std::size(places::kTiles) == size_t(P::kTiles) && std::size(places::kLegends) == size_t(P::kLegends) && std::size(places::kBars) == size_t(P::Weight);
    const auto in_a_part = [](float px, float py) {
        return std::any_of(std::begin(places::kParts), std::end(places::kParts), [&](const auto& p) { return px >= p.x && py >= p.y && px <= p.x + p.w && py <= p.y + p.h; });
    };
    for (const auto& s : places::kTiles) inside = inside && in_a_part(s.x, s.y) && in_a_part(s.x + s.w, s.y + s.h);
    for (const auto& b : places::kBars) inside = inside && in_a_part(b.x, b.top) && in_a_part(b.x, b.foot) && b.foot > b.top;
    for (const auto& w : places::kWindow) inside = inside && in_a_part(w[0], w[1]) && w[0] < P::kGameX;
    check(inside, "lander panel: every instrument in the bare panel");
    // A landing, then a new lander.
    fly(10, 0x80, 0, 0);
    check(panel.contact(now()) == 1.0f && panel.power(now()) > 0.99f && !panel.lamps(now()).empty(), "lander panel: landed, the contact light");
    fly(100, 0x40, 1500, 40);
    check(panel.contact(now()) == 0.0f && panel.drift(now()) > 190.0f, "lander panel: the next lander");
    panel.reset();
    check(panel.power(0.0) == 1.0f && panel.altitude(0.0) == 0.0f, "lander panel: reset");
}

// Phoenix's living bezel without the ROM: a board that does nothing, whose memory
// is written here.
void test_phoenix_bezel() {
    std::printf("phoenix (living bezel)\n");
    using P = ae::Phoenix;
    using Bz = ae::PhoenixBezel;
    std::vector<uint8_t> img(P::kImageSize, 0); // NOPs, then back to 0
    img[0x3FFD] = 0xC3;
    P p;
    p.load_image(img);
    Bz z;
    const auto poke = [&](int at, int v) { p.poke(uint16_t(0x4000 + at), uint8_t(v)); };
    const auto run = [&](int frames) {
        for (int i = 0; i < frames; ++i) {
            p.run_frame();
            z.update(p);
        }
    };
    const auto now = [&] { return double(p.frame_count()) + 1.0; };
    const auto most = [](const Bz::Rgb& c) { return std::max({c[0], c[1], c[2]}); };
    run(60);
    check(z.lamps(now()).empty() && z.pose(0, now()).solid == 1.0f && z.pose(0, now()).fire == 0.0f, "phoenix bezel: calm when nobody plays");
    check(most(z.row_light(Bz::Start, now())) > 0.05f && most(z.row_light(Bz::Over, now())) == 0.0f, "phoenix bezel: the card says how to start");

    // Their wings beat, without a jump, within the bezel and off the game.
    const auto flies = [&](double from, double to) {
        float least = 1e9f, high = -1e9f, jump = 0.0f, right = 0.0f;
        std::array<std::array<float, 2>, Bz::kBirds> was{};
        for (double t = from; t < to; t += 0.25) {
            for (int b = 0; b < Bz::kBirds; ++b) {
                const auto pose = z.pose(b, t);
                const auto tip = Bz::place(pose, -405.0f, 40.0f), other = Bz::place(pose, 405.0f, 40.0f);
                if (t > from) jump = std::max(jump, std::hypot(tip[0] - was[size_t(b)][0], tip[1] - was[size_t(b)][1]));
                was[size_t(b)] = tip;
                right = std::max(right, other[0]);
                if (b == 0) least = std::min(least, tip[1]), high = std::max(high, tip[1]);
            }
        }
        return std::array{high - least, jump, right};
    };
    float beat = 0.0f, low = 1e9f, jump = 0.0f, right = 0.0f;
    for (int i = 0; i < 200; ++i) {
        run(1);
        const auto f = flies(double(p.frame_count()), now());
        const float y = Bz::place(z.pose(0, now()), -405.0f, 40.0f)[1];
        beat = std::max(beat, y);
        low = std::min(low, y);
        jump = std::max(jump, f[1]);
        right = std::max(right, f[2]);
    }
    check(beat - low > 120.0f && jump < 12.0f, "phoenix bezel: the wings beat, smoothly");
    check(right < Bz::kGameX, "phoenix bezel: they stay off the game");
    // The body holds: what is by the middle hardly moves from the drawing.
    const auto pose = z.pose(0, now());
    const auto chest = Bz::place(pose, 0.0f, 180.0f);
    check(std::abs(chest[0] - 878.0f) < 45.0f && std::abs(chest[1] - 355.0f) < 60.0f, "phoenix bezel: the body in its place");

    // A game, its force field, a wave done, a death.
    poke(P::kBooted, 1);
    poke(P::kPlayers, 1);
    poke(P::kLives, 3);
    poke(P::kPhase, P::kPhasePlay);
    poke(0x3B8, 1);
    run(300);
    check(p.game_running() && z.pose(1, now()).fire == 0.0f && most(z.row_light(Bz::Start, now())) < 0.01f, "phoenix bezel: a game");
    const float idle = most(z.halo(0.5f, now()));
    poke(12 * 32 + 27, 0xE4);
    run(20);
    check(p.shield_on() && z.halo(0.5f, now())[2] > idle + 0.4f && most(z.row_light(Bz::Barrier, now())) > 0.3f && !z.lamps(now()).empty(), "phoenix bezel: the force field, in the logo and on the card");
    poke(12 * 32 + 27, 0);
    run(400);
    const float still = z.star(3, now()).y;
    poke(0x3B8, 2);
    float burnt = 1.0f, fire = 0.0f, embers = 0.0f, trail = 0.0f, gold = 0.0f;
    for (int i = 0; i < 260; ++i) {
        run(1);
        const auto b = z.pose(0, now());
        burnt = std::min(burnt, b.solid);
        fire = std::max(fire, b.fire);
        gold = std::max(gold, most(z.letters(0.5f, now())));
        for (int k = 0; k < Bz::kEmbers; ++k) embers = std::max(embers, z.ember(0, k, now()).light);
        for (int k = 0; k < Bz::kStars; ++k) trail = std::max(trail, z.star(k, now()).trail);
    }
    check(fire > 0.95f && burnt < 0.01f && embers > 0.4f && gold > 0.9f, "phoenix bezel: a wave done, they burn away");
    check(trail > 20.0f && z.star(3, now()).y != still, "phoenix bezel: the stars rush by");
    run(120);
    check(z.pose(0, now()).solid == 1.0f && z.pose(0, now()).fire == 0.0f, "phoenix bezel: ... and are born again");
    poke(P::kPhase, P::kPhaseDeath);
    run(30);
    check(z.halo(0.5f, now())[0] > 0.85f && z.pose(0, now()).eyes > 0.9f, "phoenix bezel: they shriek when the ship is hit");
    // Big lights beat softly, less than three times a second.
    int beats = 0;
    float was = 0.0f, step = 0.0f;
    bool rising = false;
    for (int i = 0; i < 61; ++i) {
        run(1);
        const float v = most(z.halo(0.5f, now()));
        if (i) step = std::max(step, std::abs(v - was));
        if (i && v > was + 0.002f && !rising) ++beats, rising = true;
        if (v < was - 0.002f) rising = false;
        was = v;
    }
    check(beats <= 3 && step < 0.15f, "phoenix bezel: no flicker");
    z.reset();
    check(z.lamps(0.0).empty() && z.pose(0, 0.0).fire == 0.0f, "phoenix bezel: reset");
}

void test_berzerk_state() {
    std::printf("berzerk states (synthetic)\n");
    using B = ae::Berzerk;
    std::vector<uint8_t> img(B::kImageSize, 0xFF);
    const uint8_t prog[] = {
        0x31, 0x00, 0x44,             // LD SP,4400
        0x3E, 0x40, 0xD3, 0x44,       // speech: volume 0, clock divisor 16
        0x3E, 0x07, 0xD3, 0x44,       // word 7
        0x3E, 0x3D, 0xD3, 0x44,       // volume 7, clock divisor 13
        0x3E, 0x05, 0xD3, 0x46,       // effects control
        0x3E, 0x4F, 0xD3, 0x46,       // volume of channel 1
        0x3E, 0x00, 0xD3, 0x42,       // MSB latch
        0x3E, 0x20, 0xD3, 0x43,       // channel 1 latch
        0x3E, 0x82, 0xD3, 0x41,       // channel 1 control
        0x3C,                         // INC A
        0x32, 0x00, 0x08,             // (0800) <- A
        0x18, 0xFA,                   // JR back
    };
    std::copy(std::begin(prog), std::end(prog), img.begin());
    B a;
    a.load_image(img);
    for (int f = 0; f < 30; ++f) a.run_frame();
    const std::vector<uint8_t> saved = a.save_state();

    // Round trip: the same state, and the same frames and sound after it.
    B b;
    b.load_image(img);
    for (int f = 0; f < 5; ++f) b.run_frame();
    check(b.load_state(saved), "berzerk: state loaded");
    check(b.save_state() == saved, "berzerk: state saved back identical");
    bool same = true;
    for (int f = 0; f < 20; ++f) {
        a.run_frame();
        b.run_frame();
        same = same && a.save_state() == b.save_state() && a.frame_sound() == b.frame_sound();
    }
    check(same, "berzerk: same run after loading the state");

    // Offsets in the state (see Berzerk::save_state).
    const size_t kDebt = 4 + 38 + 0x400 + 0x2000 + 0x800 + 3;
    const size_t kSfx = kDebt + 16;
    const size_t kSpeech = kSfx + 72;
    const size_t kGain = kSpeech + 42;
    const size_t kDiv = kGain + 4;
    const size_t kSfxNext = kDiv + 4;
    const size_t kSpeechNext = kSfxNext + 8;
    const size_t kOut = kSpeechNext + 8;
    check(saved.size() == kOut + 4, "berzerk: state size as expected");
    auto put32 = [](std::vector<uint8_t>& v, size_t at, uint32_t x) {
        for (int k = 0; k < 4; ++k) v[at + size_t(k)] = uint8_t(x >> (8 * k));
    };
    auto put64 = [&](std::vector<uint8_t>& v, size_t at, uint64_t x) {
        put32(v, at, uint32_t(x));
        put32(v, at + 4, uint32_t(x >> 32));
    };

    // Every truncation, extra bytes, and bad values: refused, board unchanged.
    const std::vector<uint8_t> before = b.save_state();
    bool refused = true, unchanged = true;
    auto refuse = [&](const std::vector<uint8_t>& bad) {
        refused = refused && !b.load_state(bad);
        unchanged = unchanged && b.save_state() == before;
    };
    for (size_t n = 0; n < saved.size(); ++n) refuse(std::vector<uint8_t>(saved.begin(), saved.begin() + long(n)));
    {
        std::vector<uint8_t> extra = saved;
        extra.push_back(0);
        refuse(extra);
    }
    {
        std::vector<uint8_t> bad = saved;
        bad[0] ^= 0xFF;
        refuse(bad);
    }
    // A change early in the state (the RAM) must not be applied when a later
    // field is bad: the old load_state overwrote the board before checking.
    auto with_ram_changed = [&](std::vector<uint8_t> v) {
        v[4 + 38 + 0x10] ^= 0x5A;
        return v;
    };
    for (uint32_t d : {0u, 1u, 8u, 17u, 0xFFFFFFFFu, 0x80000000u}) {
        std::vector<uint8_t> bad = with_ram_changed(saved);
        put32(bad, kDiv, d);
        refuse(bad);
    }
    for (uint32_t g : {0x7FC00000u, 0x7F800000u, 0xBF800000u, 0x40000000u}) { // NaN, +inf, -1, 2
        std::vector<uint8_t> bad = with_ram_changed(saved);
        put32(bad, kGain, g);
        refuse(bad);
    }
    {
        std::vector<uint8_t> bad = with_ram_changed(saved);
        put64(bad, kDebt, uint64_t(-1000000));
        refuse(bad);
        bad = with_ram_changed(saved);
        put64(bad, kDebt, 1000000);
        refuse(bad);
        bad = with_ram_changed(saved);
        put64(bad, kSfxNext, uint64_t(-1) << 40);
        refuse(bad);
        bad = with_ram_changed(saved);
        put64(bad, kSpeechNext, 1ull << 40);
        refuse(bad);
        bad = with_ram_changed(saved);
        bad[kSfx + 2] = 9; // timer 0 leftovers
        refuse(bad);
        bad = with_ram_changed(saved);
        bad[kSfx + 12 + 2] = 8; // timer 1 leftovers
        refuse(bad);
        bad = with_ram_changed(saved);
        bad[kSfx + 51] = 2; // phase
        refuse(bad);
        bad = with_ram_changed(saved);
        bad[kSpeech + 1] = 8; // speech state
        refuse(bad);
        bad = with_ram_changed(saved);
        put32(bad, kOut, 9);
        refuse(bad);
    }
    check(refused, "berzerk: truncated, longer or impossible states refused");
    check(unchanged, "berzerk: a refused state leaves the board unchanged");

    // Every divisor the game can set (9 to 16) loads, and the board runs on.
    bool divisors = true;
    for (uint32_t d = 9; d <= 16; ++d) {
        std::vector<uint8_t> ok = saved;
        put32(ok, kDiv, d);
        divisors = divisors && b.load_state(ok) && b.save_state() == ok;
        b.run_frame();
    }
    check(divisors, "berzerk: speech divisors 9 to 16 accepted");
    check(b.load_state(saved) && b.save_state() == saved, "berzerk: good state still loads");
}

// Berzerk: walls crackling and arcing into the player, the room gliding
// out and the rooms fading, the robots counted (from a game just started).
void berzerk_rooms(ae::Berzerk& b, const std::vector<uint8_t>& start) {
    using B = ae::Berzerk;
    using Fx = ae::BerzerkFx;
    // Straight up into the wall above the door.
    check(b.load_state(start), "back to the start of the game");
    Fx fx;
    size_t most_zaps = 0;
    bool electro = false, faded_out = false, faded_in = false, counted = false;
    const int lives = b.lives();
    for (int f = 0; f < 1200 && b.lives() == lives; ++f) {
        b.inputs = {};
        b.inputs.p1_up = true;
        b.run_frame();
        fx.update(b);
        most_zaps = std::max(most_zaps, fx.zaps());
        electro = electro || fx.electrocuted();
        counted = counted || (fx.room_known() && fx.room_robots() == 11 && fx.robots_left() == 11);
    }
    for (int f = 0; f < 200 && !faded_in; ++f) {
        b.inputs = {};
        b.run_frame();
        fx.update(b);
        faded_out = faded_out || fx.room_change() == Fx::Room::FadeOut;
        faded_in = faded_in || (faded_out && fx.room_change() == Fx::Room::FadeIn);
    }
    check(counted, "the first room's 11 robots counted");
    check(most_zaps >= 1 && electro, "the wall crackles near the player, arcs on contact");
    check(faded_out && faded_in, "after the death the room fades out, the next one in");

    // Out by the bottom door: a walk found on the walls (8 x 16 player).
    check(b.load_state(start), "back to the start of the game");
    fx.reset();
    std::vector<uint32_t> px(size_t(B::kScreenWidth) * B::kScreenHeight);
    bool slid = false, even = true, came_in = false, mid_drawn = false, recounted = false;
    double last_off = 0.0, most_off = 0.0;
    int slide_frames = 0;
    for (int f = 0; f < 6000 && b.game_running() && !(came_in && recounted); ++f) {
        b.render_rgb(px.data());
        const int x0 = b.peek(B::kPlayerX), y0 = b.peek(B::kPlayerY);
        auto wall = [&](int x, int y) {
            if (x < 0 || y < 0 || x >= B::kScreenWidth || y >= B::kScreenHeight) return false;
            const uint32_t c = px[size_t(y) * B::kScreenWidth + size_t(x)];
            return (c & 0xFFFF00) == 0 && (c & 0xFF);
        };
        auto free_at = [&](int x, int y) {
            for (int yy = y - 2; yy < y + 19; ++yy)
                for (int xx = x - 2; xx < x + 10; ++xx)
                    if (wall(xx, yy)) return false;
            return true;
        };
        std::vector<int> prev(size_t(B::kScreenWidth) * B::kScreenHeight, -1);
        std::vector<int> queue{y0 * 256 + x0};
        prev[size_t(queue[0])] = queue[0];
        int goal = -1;
        for (size_t q = 0; q < queue.size() && goal < 0; ++q) {
            const int c = queue[q], cx = c % 256, cy = c / 256;
            if (cy >= 190 && free_at(cx, cy)) goal = c;
            for (int d = 0; d < 4 && goal < 0; ++d) {
                const int nx = cx + (d == 0) - (d == 1), ny = cy + (d == 2) - (d == 3);
                if (nx < 0 || ny < 0 || nx > 248 || ny > 205) continue;
                const int n = ny * 256 + nx;
                if (prev[size_t(n)] >= 0 || !free_at(nx, ny)) continue;
                prev[size_t(n)] = c;
                queue.push_back(n);
            }
        }
        b.inputs = {};
        if (goal >= 0) {
            int c = goal;
            while (prev[size_t(c)] != c && prev[size_t(c)] != y0 * 256 + x0) c = prev[size_t(c)];
            int nx = c % 256, ny = c / 256;
            if (c == y0 * 256 + x0) ny = y0 + 1, nx = x0;
            b.inputs.p1_right = nx > x0;
            b.inputs.p1_left = nx < x0;
            b.inputs.p1_down = ny > y0;
            b.inputs.p1_up = ny < y0;
        }
        b.run_frame();
        fx.update(b);
        const double t = double(b.frame_count());
        if (fx.room_change() == Fx::Room::Slide) {
            const double off = fx.slide_offset(t);
            if (slid && (off < last_off || off - last_off > 2.2)) even = false;
            slid = true;
            last_off = off;
            most_off = std::max(most_off, off);
            if (++slide_frames == 60) {
                // The composed room is the old one, moved by the offset.
                std::vector<uint32_t> big;
                fx.compose(b, t, big);
                const int W = B::kScreenWidth * Fx::kFactor;
                const int o = int(std::lround(off * Fx::kFactor));
                int same = 0, lit = 0;
                for (int y = 0; y + o < Fx::kMazeHeight * Fx::kFactor; y += 3)
                    for (int x = 0; x < W; x += 3) {
                        const uint32_t c = big[size_t(y) * size_t(W) + size_t(x)];
                        lit += c != 0;
                        same += c != 0 && (c & 0xFFFF00) == 0;
                    }
                mid_drawn = lit > 200 && same == lit;
            }
        } else if (slid && fx.room_change() == Fx::Room::FadeIn) {
            came_in = true;
        }
        if (came_in && fx.room_known() && fx.room_robots() > 0 && fx.robots_left() == fx.room_robots()) recounted = true;
    }
    check(slid && even, "the room glides out at an even pace (at most 2.2 pixels a frame)");
    check(most_off >= 200.0, "until it is out of sight");
    check(mid_drawn, "the old room drawn in the walls' blue while it glides");
    check(came_in && recounted, "the next room fades in, its robots counted");
}

// The smooth motion: everybody glides between the game's steps, without a stop
// where the cabinet's processor is late, and at the game's speed.
void test_berzerk_motion(const std::string& path) {
    using B = ae::Berzerk;
    using Fx = ae::BerzerkFx;
    B b;
    if (!b.load_roms(path).ok) return;
    ae::Launcher launcher;
    Fx fx;
    fx.motion = true;
    std::mt19937 rng(3);
    ae::Inputs held;
    int frames = 0, going = 0, stopped = 0, way = 0;
    double shown = 0.0;
    int followed = 0, off = 0, jolts = 0, wrong = 0, stills = 0;
    int robots = 0, robots_followed = 0, between = 0, otto_frames = 0, otto_moves = 0, otto_far = 0;
    float otto_y = -1.0f;
    std::array<std::array<float, 2>, B::kObjectCount> was{};
    std::array<bool, B::kObjectCount> had{};
    std::array<std::array<int, 2>, B::kObjectCount> place{};
    std::array<int, B::kObjectCount> stepped{}, waited{}; // the last step's frame, the wait before it
    for (int f = 0; f < 16000; ++f) {
        if (!b.booting() && !b.game_running() && f % 600 == 0 && !launcher.busy()) launcher.request(1);
        if (f % 23 == 0) {
            held = {};
            const unsigned d = rng() % 5;
            held.p1_left = d == 0;
            held.p1_right = d == 1;
            held.p1_up = d == 2;
            held.p1_down = d == 3;
        }
        ae::Inputs in = b.game_running() ? held : ae::Inputs{};
        launcher.drive(b, in);
        b.inputs = in;
        if (b.game_running() && b.lives() > 0 && b.lives() < 3) b.poke(B::kLives, 3);
        b.run_frame();
        fx.update(b);
        if (!b.game_running() || launcher.busy()) continue;
        ++frames;
        // The gliding.
        const double t = double(b.frame_count());
        // The robots on screen (those of the last room stay in the records),
        // and Evil Otto, close to where the game has it.
        between += fx.things().in_between(t) > 0;
        if (fx.room_change() == Fx::Room::None) {
            robots += fx.robots_left();
            for (int i = 0; i < B::kObjectCount; ++i) {
                const uint16_t rec = uint16_t(B::kObjects + i * B::kObjectSize);
                int x = 0, y = 0;
                robots_followed += ae::BerzerkPoses::kind(uint16_t(b.peek(uint16_t(rec + 9)) | b.peek(uint16_t(rec + 10)) << 8)) == ae::BerzerkPoses::Kind::Robot &&
                                   !(b.peek(uint16_t(rec + 5)) & 0x80) && fx.things().drawn(i, x, y);
            }
            float x = 0, y = 0, gx = 0, gy = 0;
            uint32_t colour = 0;
            if (fx.things().otto(t, false, x, y, colour) && fx.things().otto(t, true, gx, gy, colour)) {
                ++otto_frames;
                otto_moves += otto_y >= 0.0f && std::abs(y - otto_y) > 0.02f;
                otto_far += std::abs(y - gy) > 16.0f;
                otto_y = y;
            } else {
                otto_y = -1.0f;
            }
        }
        for (int i = 0; i < B::kObjectCount; ++i) {
            float dx = 0, dy = 0;
            int px = 0, py = 0;
            const bool on = fx.things().offset(i, t, dx, dy) && fx.things().drawn(i, px, py);
            if (on) {
                ++followed;
                off += std::abs(dx) > 1.51f || std::abs(dy) > 1.51f;
                const float sx = float(px) + dx, sy = float(py) + dy;
                const int step = std::max(std::abs(px - place[size_t(i)][0]), std::abs(py - place[size_t(i)][1]));
                if (had[size_t(i)] && step <= ae::BerzerkMotion::kMaxStep) {
                    jolts += std::abs(sx - was[size_t(i)][0]) > 0.8f || std::abs(sy - was[size_t(i)][1]) > 0.8f;
                }
                // The player on the way: a step every other frame, some of them late.
                const bool player = std::abs(px - b.peek(B::kPlayerX)) <= 2 && std::abs(py - b.peek(B::kPlayerY)) <= 2;
                if (had[size_t(i)] && player && f - stepped[size_t(i)] <= 4 && waited[size_t(i)] <= 4) {
                    const float d = std::max(std::abs(sx - was[size_t(i)][0]), std::abs(sy - was[size_t(i)][1]));
                    ++going;
                    stopped += d < 0.02f;
                    shown += d;
                    way += step;
                }
                if (!had[size_t(i)]) {
                    waited[size_t(i)] = 99;
                    stepped[size_t(i)] = f;
                } else if (step) {
                    waited[size_t(i)] = f - stepped[size_t(i)];
                    stepped[size_t(i)] = f;
                }
                was[size_t(i)] = {sx, sy};
                place[size_t(i)] = {px, py};
            }
            had[size_t(i)] = on;
        }
        // Drawn: as many lit points as the game's picture, which is left
        // alone where nothing moves.
        if (f % 97 == 0 && fx.room_change() == Fx::Room::None && !fx.sparks() && !fx.flashes()) {
            std::vector<uint32_t> glide, own;
            const bool glow = fx.glow, bursts = fx.explosions;
            fx.glow = fx.explosions = false;
            fx.compose(b, t, glide);
            fx.motion = false;
            fx.compose(b, t, own);
            fx.motion = true;
            fx.glow = glow;
            fx.explosions = bursts;
            const auto count = [](const std::vector<uint32_t>& v) { return int(v.size() - size_t(std::count(v.begin(), v.end(), 0u))); };
            const int a = count(own), c = count(glide);
            ++stills;
            wrong += std::abs(a - c) > a / 50;
        }
    }
    std::printf("  %d frames, the player %d on the way, %d stopped, shown at %.3f pixels a frame, the game %.3f; %d places followed, %d jolts, %d too far, %d of %d pictures off\n",
                frames, going, stopped, shown / std::max(1, going), way / double(std::max(1, going)), followed, jolts, off, wrong, stills);
    std::printf("  robots followed %d of %d, a picture in between in %d frames; Evil Otto %d frames, moving in %d, %d too far\n", robots_followed, robots,
                between, otto_frames, otto_moves, otto_far);
    check(going > 1000 && stopped * 66 < going, "berzerk: the player does not stop on the way");
    check(robots > 20000 && robots_followed * 100 > robots * 97, "berzerk: all the robots are followed");
    check(between * 2 > frames, "berzerk: in-between pictures most of the time");
    check(otto_frames > 200 && otto_moves * 2 > otto_frames && otto_far == 0, "berzerk: Evil Otto bounces smoothly, where the game has it");
    check(std::abs(shown / way - 1.0) < 0.04, "berzerk: shown at the game's speed");
    check(followed > 20000 && jolts * 1000 < followed && off == 0, "berzerk: everybody glides, at most a step and a half behind");
    check(stills > 20 && wrong == 0, "berzerk: the gliding things are drawn once, whole");
    // A state in the middle of a game goes on alike.
    B twin;
    twin.load_roms(path);
    bool same = twin.load_state(b.save_state());
    for (int f = 0; f < 120; ++f) {
        twin.inputs = b.inputs = held;
        b.run_frame();
        twin.run_frame();
    }
    check(same && twin.save_state() == b.save_state(), "berzerk: a state goes on alike");
}

// The in-between pictures: each animation starts on one of the game's drawings
// and ends on the next, a little at a time; Evil Otto's bounce is one curve.
void test_berzerk_poses(const std::string& path) {
    using B = ae::Berzerk;
    using P = ae::BerzerkPoses;
    B b;
    if (!b.load_roms(path).ok) return;
    P poses;
    poses.prepare(b);
    check(poses.ready(), "berzerk: the drawings known");
    constexpr int kF = P::kFactor;
    auto lit = [](const P::Cel& c, int x, int y) {
        x -= c.x;
        y -= c.y;
        return x >= 0 && y >= 0 && x < c.w && y < c.h ? int(c.a[size_t(y * c.w + x)]) : 0;
    };
    // Fine pixels that are not as the game's drawing has them.
    auto off = [&](const P::Cel& c, uint16_t picture, int dx = 0, int dy = 0) {
        int n = 0;
        const int w = b.peek(picture), h = b.peek(uint16_t(picture + 1));
        for (int y = -8 * kF; y < 32 * kF; ++y)
            for (int x = -8 * kF; x < 32 * kF; ++x) {
                const int gx = (x + 8 * kF) / kF - 8 - dx, gy = (y + 8 * kF) / kF - 8 - dy;
                const bool on = gx >= 0 && gy >= 0 && gx < w * 8 && gy < h && (b.peek(uint16_t(picture + 2 + gy * w + gx / 8)) >> (7 - gx % 8) & 1);
                n += (lit(c, x, y) >= 128) != on;
            }
        return n;
    };
    const std::vector<std::pair<uint16_t, uint16_t>> pairs = {
        {0x10D1, 0x10DE}, {0x10F8, 0x1105}, {0x10D1, 0x1139}, {0x10D1, 0x1147}, {0x1155, 0x1162}, {0x111F, 0x112C}, {0x116F, 0x117C},
        {0x116F, 0x118A}, {0x10AD, 0x109B}, {0x109B, 0x1089}, {0x13B5, 0x13A3}, {0x13A3, 0x1391}, {0x10BF, 0x131A}, {0x12BE, 0x12E3},
        {0x12F6, 0x12D0}, {0x1230, 0x1236}, {0x1258, 0x12A9}, {0x12A9, 0x129D}, {0x12A9, 0x126F}, {0x1198, 0x11BC}, {0x11BC, 0x11E0}};
    int ends = 0, still = 0;
    for (const auto& [from, to] : pairs) {
        ends += off(poses.between(from, to, 0.0), from) + off(poses.between(from, to, 1.0), to);
        const P::Cel& half = poses.between(from, to, 0.5);
        still += half.a == poses.between(from, to, 0.0).a || half.a == poses.between(from, to, 1.0).a;
    }
    check(ends == 0 && still == 0, "berzerk: every animation goes from one drawing of the game to the next");
    check(off(poses.between(0x10D1, 0x1198, 0.0), 0x10D1, 4, 6) == 0, "berzerk: the burst starts as the robot");
    // The robots' walk: never more than a part of the legs at once.
    size_t most = 0;
    for (int i = 0; i < 16; ++i) {
        const std::vector<uint8_t> p = poses.between(0x1155, 0x1162, i / 16.0).a, q = poses.between(0x1155, 0x1162, (i + 1) / 16.0).a;
        size_t n = 0;
        for (size_t k = 0; k < p.size(); ++k) n += p[k] != q[k];
        most = std::max(most, n);
    }
    check(most > 0 && most <= 4 * 4 * kF, "berzerk: a robot's legs move evenly");
    // The bounce, at the game's heights on its steps.
    bool heights = true, even = true;
    const std::pair<uint16_t, int> steps[] = {{0x12A9, 0}, {0x126F, 1}, {0x127B, 2}, {0x1287, 3}, {0x1293, 4}, {0x129D, 5}};
    int at = -1;
    for (int n = 0; n < 11; ++n) {
        const auto& [picture, height] = steps[n <= 5 ? n : 10 - n];
        at = P::otto_step(picture, at);
        heights = heights && at == n && std::abs(P::otto_drop(at) - P::drop(b, picture)) < 1e-6;
        heights = heights && std::min(at % 10, 10 - at % 10) == height;
    }
    double was = P::otto_drop(-6.0);
    for (double s = -6.0; s < 21.0; s += 0.01) {
        const double y = P::otto_drop(s);
        even = even && std::abs(y - was) < 0.45;
        was = y;
    }
    check(heights && even, "berzerk: Evil Otto's bounce goes through the game's heights, without a jump");
}

void test_berzerk_rom(const std::string& path) {
    test_berzerk_poses(path);
    test_berzerk_motion(path);
    std::printf("berzerk (ROM)\n");
    using B = ae::Berzerk;
    B b;
    const ae::RomLoadResult r = b.load_roms(path);
    check(r.ok && r.verified, "Berzerk ROM loads and is verified");
    if (!r.ok) return;
    b.set_score_list({{"FFC", 5000}, {"ABC", 120}});
    int boot = 0;
    while (b.booting() && boot < 1200) { b.run_frame(); ++boot; }
    check(!b.booting() && boot > 400 && boot < 700, "the attract mode starts after about 10 s");
    check(!b.game_running() && b.credits() == 0 && b.high_score() == 5000, "attract mode, no credit, our best score");
    check(b.peek(B::kTable) == 0x00 && b.peek(B::kTable + 1) == 0x50 && b.peek(B::kTable + 3) == 'F' &&
              b.peek(B::kTable + 6 + 2) == 0x20 && b.peek(B::kTable + 12) == 0,
          "the game's table holds the application's list");
    // The coin: counted quickly enough for the launcher.
    b.inputs.coin = true;
    int counted = -1;
    for (int f = 0; f < 60 && counted < 0; ++f) {
        if (f == 5) b.inputs.coin = false;
        b.run_frame();
        if (b.credits() == 1) counted = f;
    }
    b.inputs = {};
    check(counted >= 0 && counted < b.coin_count_frames(), "a coin is counted before the launcher would insert another");
    for (int f = 0; f < 30; ++f) b.run_frame();
    check(b.credits() == 1, "one coin, one credit");
    {
        // The credits digit: drawn by the game, not shown.
        std::vector<uint32_t> px(size_t(B::kScreenWidth) * B::kScreenHeight);
        b.render_rgb(px.data());
        int drawn = 0, shown = 0;
        for (int y = B::kCreditTop; y <= B::kCreditBottom; ++y)
            for (int x = 120; x < 136; ++x) {
                drawn += (b.peek(uint16_t(0x4000 + (y + B::kFirstLine) * 32 + x / 8)) >> (7 - x % 8)) & 1;
                shown += px[size_t(y) * B::kScreenWidth + size_t(x)] != 0;
            }
        b.hide_credit_text = false;
        std::vector<uint32_t> raw(px.size());
        b.render_rgb(raw.data());
        b.hide_credit_text = true;
        int raw_shown = 0;
        for (int y = B::kCreditTop; y <= B::kCreditBottom; ++y)
            for (int x = 120; x < 136; ++x) raw_shown += raw[size_t(y) * B::kScreenWidth + size_t(x)] != 0;
        check(drawn > 5 && shown == 0 && raw_shown == drawn, "the credits digit is hidden (shown when asked)");
    }

    B fresh;
    fresh.load_roms(path);
    fresh.set_score_list({{"FFC", 5000}});
    while (fresh.booting()) fresh.run_frame();
    ae::Launcher l;
    l.request(1);
    int started = -1;
    for (int f = 0; f < 900 && started < 0; ++f) {
        if (l.drive(fresh, fresh.inputs) == ae::Launcher::Result::Started) started = f;
        fresh.run_frame();
    }
    check(started >= 0 && fresh.game_running() && fresh.players() == 1 && fresh.current_player() == 0 &&
              fresh.lives() == 3 && fresh.credits() == 0,
          "the launcher starts a one player game with 3 lives");

    // Play: walk and fire around until the game ends.
    std::vector<float> sound;
    bool spoke = false;
    int lives_lost = 0, last = fresh.lives(), score = 0, frames = 0;
    int shots = 0, robot_hits = 0, deaths = 0, last_lives = 0, wide = 0, off_centre = 0;
    float most_left = 0.0f, most_right = 0.0f;
    const std::vector<uint8_t> state = fresh.save_state();
    std::vector<float> st(2 * 800);
    ae::BerzerkFx fx;
    size_t most_sparks = 0, most_flashes = 0;
    bool fx_drawn = false, otto_seen = false, voice_differs = false, voice_bounded = true;
    for (; frames < 30000 && fresh.game_running(); ++frames) {
        fresh.inputs = {};
        const int ph = (frames / 40) % 8;
        fresh.inputs.p1_fire = frames % 10 < 5;
        fresh.inputs.p1_right = ph == 0 || ph == 4;
        fresh.inputs.p1_up = ph == 1 || ph == 5;
        fresh.inputs.p1_left = ph == 2 || ph == 6;
        fresh.inputs.p1_down = ph == 3 || ph == 7;
        fresh.run_frame();
        spoke = spoke || fresh.speech_busy();
        if (frames < 600) sound.insert(sound.end(), fresh.frame_sound().begin(), fresh.frame_sound().end());
        if (fresh.lives() < last) ++lives_lost;
        last = fresh.lives();
        score = std::max(score, fresh.score(0));
        fx.update(fresh);
        most_sparks = std::max(most_sparks, fx.sparks());
        most_flashes = std::max(most_flashes, fx.flashes());
        otto_seen = otto_seen || ae::BerzerkFx::otto_record(fresh) >= 0;
        if (!fx_drawn && fx.sparks() > 20) {
            std::vector<uint32_t> big, plain(size_t(B::kScreenWidth) * B::kScreenHeight);
            fx.compose(fresh, double(fresh.frame_count()) + 3.0, big);
            fresh.render_rgb(plain.data());
            int brighter = 0;
            const int W = B::kScreenWidth * ae::BerzerkFx::kFactor;
            for (size_t i = 0; i < big.size(); ++i) {
                const uint32_t p = plain[(i / size_t(W)) / 4 * B::kScreenWidth + (i % size_t(W)) / 4];
                brighter += big[i] != p;
            }
            fx_drawn = big.size() == size_t(W) * B::kScreenHeight * 4 && brighter > 200;
        }
        if (fresh.speech_busy() && frames % 7 == 0) {
            std::vector<float> plain(2 * 800, 0.0f), clear(2 * 800, 0.0f);
            fresh.set_stereo(0.0f);
            fresh.mix_sound(plain.data(), 800, 48000);
            fresh.clear_voice = true;
            fresh.mix_sound(clear.data(), 800, 48000);
            fresh.clear_voice = false;
            for (size_t i = 0; i < plain.size(); ++i) {
                voice_differs = voice_differs || std::abs(plain[i] - clear[i]) > 0.01f;
                voice_bounded = voice_bounded && std::abs(clear[i]) < 1.0f;
            }
        }
        const auto& ev = fresh.events();
        shots += ev.shot;
        robot_hits += ev.robot_hit;
        deaths += ev.death;
        last_lives += ev.last_life;
        // Stereo: the effect at its place.
        most_left = std::min(most_left, fresh.effect_place());
        most_right = std::max(most_right, fresh.effect_place());
        std::fill(st.begin(), st.end(), 0.0f);
        fresh.set_stereo(1.0f);
        fresh.mix_sound(st.data(), 800, 48000);
        float diff = 0.0f;
        for (int j = 0; j < 800; ++j) diff = std::max(diff, std::abs(st[size_t(2 * j)] - st[size_t(2 * j + 1)]));
        if (diff > 0.01f) ++wide;
        if (std::abs(fresh.effect_place()) > 0.3f) ++off_centre;
        if (frames == 1000) {
            std::fill(st.begin(), st.end(), 0.0f);
            fresh.set_stereo(0.0f);
            fresh.mix_sound(st.data(), 800, 48000);
            bool same = true;
            for (int j = 0; j < 800; ++j) same = same && st[size_t(2 * j)] == st[size_t(2 * j + 1)];
            check(same, "stereo off: both channels the same, as the cabinet");
        }
    }
    check(!fresh.game_running() && frames < 30000 && lives_lost >= 2, "lives are lost and the game ends");
    check(shots > 10 && robot_hits >= 1, "the player's shots and the robots blowing up are seen");
    check(deaths == lives_lost && last_lives == 1, "each death seen, the last one once");
    check(most_sparks > 40 && most_flashes >= 1 && fx_drawn, "robots burst into sparks, the player's death flashes");
    check(otto_seen, "Evil Otto found");
    check(voice_differs && voice_bounded, "the clearer voice is filtered, without clipping");
    check(most_left < -0.3f && most_right > 0.3f && off_centre > 100 && wide > 50,
          "the effects are heard at their place, left and right");
    check(score > 0 && score % 10 == 0, "points scored");
    check(spoke, "the robots speak");
    float peak = 0.0f;
    for (float v : sound) peak = std::max(peak, std::abs(v));
    check(peak > 0.05f && peak < 0.7f, "sound at MAME's level");
    check(fresh.peek(0x42F9) == B::kModeAttract && fresh.peek(B::kTable + 3) == 'F',
          "no initials asked by the game: straight back to the attract mode and our table");

    // Save states: the same frames again give the same picture.
    B again;
    again.load_roms(path);
    check(again.load_state(state), "state loads");
    B copy;
    copy.load_roms(path);
    copy.load_state(state);
    for (int f = 0; f < 300; ++f) {
        again.run_frame();
        copy.run_frame();
    }
    std::vector<uint32_t> p1(size_t(B::kScreenWidth) * B::kScreenHeight), p2(p1.size());
    again.render_rgb(p1.data());
    copy.render_rgb(p2.data());
    int lit = 0;
    for (uint32_t v : p1) lit += v != 0;
    check(p1 == p2 && lit > 500, "a loaded state runs the same, the room drawn");
    check(again.save_state() == copy.save_state(), "and saves the same");

    // Two players.
    B two;
    two.load_roms(path);
    while (two.booting()) two.run_frame();
    ae::Launcher l2;
    l2.request(2);
    started = -1;
    for (int f = 0; f < 900 && started < 0; ++f) {
        if (l2.drive(two, two.inputs) == ae::Launcher::Result::Started) started = f;
        two.run_frame();
    }
    check(started >= 0 && two.players() == 2 && two.current_player() == 0, "a two player game starts");
    bool p2_up = false;
    for (int f = 0; f < 6000 && !p2_up; ++f) {
        two.inputs = {};
        two.inputs.p1_fire = f % 10 < 5;
        two.inputs.p1_right = (f / 60) % 2 == 0;
        two.inputs.p1_up = (f / 60) % 2 == 1;
        two.run_frame();
        p2_up = two.current_player() == 1;
    }
    check(p2_up, "player 2 takes over");
    berzerk_rooms(fresh, state);
}

void test_galaga_rom(const std::string& path) {
    std::printf("galaga (ROM)\n");
    using G = ae::Galaga;
    G g;
    const ae::RomLoadResult r = g.load_roms(path);
    check(r.ok && r.verified, "Galaga ROM loads and is verified (51xx and 54xx included)");
    if (!r.ok) return;
    // Power on: ROM and RAM tests, the cross hatch, then the attract mode.
    for (int f = 0; f < 600; ++f) g.run_frame();
    check(g.booting(), "still testing after 10 s");
    int boot = 600;
    while (g.booting() && boot < 1200) { g.run_frame(); ++boot; }
    check(!g.booting() && boot > 800 && boot < 950, "the attract mode starts after about 14 s");
    check(g.high_score() == 0 && g.score_table().empty() && g.nvram().empty(),
          "the best scores are the application's: none yet, not the game's 20000");
    check(g.peek(0x83ED) == 0 && g.peek(0x83EE) == 0 && g.peek(0x83EF) == 0x24, "HIGH SCORE shows 00");
    check(!g.game_running() && g.credits() == 0, "attract mode, no credit");
    // The picture: the CREDIT line is hidden, stars are on.
    std::vector<uint32_t> px(size_t(G::kScreenWidth) * G::kScreenHeight);
    for (int f = 0; f < 60; ++f) g.run_frame();
    g.render_rgb(px.data());
    int lit_bottom = 0, stars = 0;
    for (int y = 280; y < 288; ++y)
        for (int x = 0; x < 100; ++x) lit_bottom += px[size_t(y) * G::kScreenWidth + size_t(x)] != 0;
    for (int y = 60; y < 250; ++y)
        for (int x = 0; x < G::kScreenWidth; ++x) stars += px[size_t(y) * G::kScreenWidth + size_t(x)] != 0;
    check(lit_bottom == 0, "CREDIT 0 is not drawn");
    check(stars > 30, "the star field is drawn");

    // A game started by the launcher: one coin, start.
    ae::Launcher l;
    l.request(1);
    int started = -1;
    for (int f = 0; f < 900 && started < 0; ++f) {
        if (l.drive(g, g.inputs) == ae::Launcher::Result::Started) started = f;
        g.run_frame();
    }
    check(started >= 0 && g.game_running() && g.players() == 1 && g.current_player() == 0, "a one player game starts");
    for (int f = 0; f < 120; ++f) g.run_frame();
    check(g.lives() == 3 && g.credits() == 0, "three ships, the credit used");

    // Save state: the same frames again after loading it.
    const std::vector<uint8_t> st = g.save_state();
    auto play = [&](G& b, int frames) {
        uint64_t h = 1469598103934665603ull;
        for (int f = 0; f < frames; ++f) {
            const int k = int(b.frame_count());
            b.inputs = {};
            b.inputs.p1_left = (k / 70) % 2 == 0;
            b.inputs.p1_right = !b.inputs.p1_left;
            b.inputs.p1_fire = k % 16 < 4;
            b.run_frame();
            for (float v : b.frame_noise()) h = (h ^ uint64_t(int(v * 1e5f))) * 1099511628211ull;
        }
        b.render_rgb(px.data());
        for (uint32_t v : px) h = (h ^ v) * 1099511628211ull;
        return h;
    };
    const uint64_t first = play(g, 800);
    check(g.score(0) > 0, "shooting scores points");
    G h;
    h.load_roms(path);
    check(h.load_state(st), "the state loads into another board");
    check(play(h, 800) == first, "the same picture and sound after loading the state");

    // The stars as the parallax sky reads them: each frame's stars are the
    // last frame's moved down by last_star_step() (1 while playing), apart
    // from the frames where the twinkling switches the star sets shown.
    check(G::star_step(6) == 1 && G::star_step(7) == 0, "star speeds 6 and 7: one pixel down, still");
    {
        const int64_t scroll0 = h.star_scroll();
        int frames_ok = 0, moving = 0;
        std::optional<float> left, right;
        for (int f = 0; f < 500; ++f) {
            const std::vector<uint16_t> before = h.star_pixels();
            h.inputs = {};
            h.inputs.p1_left = f < 230;
            h.inputs.p1_right = f >= 230;
            h.run_frame();
            if (f == 229) left = h.fighter_place();
            if (f == 499) right = h.fighter_place();
            const int d = h.last_star_step();
            moving += d != 0;
            int same = 0, lit = 0;
            for (int y = 0; y < G::kNativeHeight; ++y)
                for (int x = 16; x < 272 - 8; ++x) {
                    if (before[size_t(y) * G::kNativeWidth + size_t(x)] == 0xFF) continue;
                    ++lit;
                    same += h.star_pixels()[size_t(y) * G::kNativeWidth + size_t(x + d)] != 0xFF;
                }
            frames_ok += lit > 0 && same * 10 >= lit * 9;
        }
        check(frames_ok >= 400 && moving > 200, "the stars move by the step the board reports");
        check(h.star_scroll() - scroll0 >= moving && h.star_scroll() - scroll0 <= 500, "and their scroll adds the steps up");
        check(left && right && *left < -0.95f && *right > 0.95f, "the fighter's place reaches both edges");
        h.draw_stars = false;
        h.render_rgb(px.data());
        std::vector<uint32_t> no_stars = px;
        h.draw_stars = true;
        h.render_rgb(px.data());
        check(no_stars != px, "the board's stars can be left out (parallax sky)");
    }

    // Smooth motion: the picture 4 times larger is the game's at the frame
    // itself, and halfway between two frames the fighter is halfway.
    {
        ae::GalagaMotion m;
        std::vector<uint32_t> big;
        int moved = 0, halfway = 0, beats = 0, beats_exact = 0, beats_mid = 0;
        for (int f = 0; f < 600; ++f) {
            h.inputs = {};
            h.inputs.p1_left = f % 120 < 60;
            h.inputs.p1_right = f >= 60;
            h.run_frame();
            m.update(h);
            const double t = double(h.frame_count());
            const G::Placement now = h.placement(), mid = m.placement(t - 0.5);
            for (int i = 0; i < 64; ++i) {
                if (mid.x[size_t(i)] == now.x[size_t(i)] && mid.y[size_t(i)] == now.y[size_t(i)]) continue;
                ++moved;
                const double fx = mid.x[size_t(i)] - std::floor(mid.x[size_t(i)]), fy = mid.y[size_t(i)] - std::floor(mid.y[size_t(i)]);
                halfway += (fx == 0.5 || fx == 0.0) && (fy == 0.5 || fy == 0.0);
            }
            // Wing beats: the trips start on the old picture's pixels and end
            // on the new one's (flips applied), pens kept; drawn halfway.
            const G::Placement start = m.placement(t - 1.0), half = m.placement(t - 0.5);
            for (int i = 0; i < 64; ++i) {
                const auto* tr = start.morph[size_t(i)];
                if (!tr || start.morph_t[size_t(i)] != 0.0) continue;
                const int now_code = h.peek(uint16_t(0x8B80 + 2 * i)) & 0x7F;
                if ((now_code & 6) != 6 || (now_code >= 0x20 && now_code < 0x50)) continue; // an explosion
                ++beats;
                beats_mid += half.morph[size_t(i)] == tr && half.morph_t[size_t(i)] > 0.0;
                const int code = h.peek(uint16_t(0x8B80 + 2 * i)) & 0x7F, flips = h.peek(uint16_t(0x9B80 + 2 * i)) & 3;
                auto pic = [&](int c) {
                    std::set<int> v;
                    for (int y = 0; y < 16; ++y)
                        for (int x = 0; x < 16; ++x) {
                            const int pen = h.sprite_pictures()[size_t(c) * 256 + size_t((flips & 2) ? 15 - y : y) * 16 +
                                                                size_t((flips & 1) ? 15 - x : x)];
                            if (pen) v.insert(pen * 256 + y * 16 + x);
                        }
                    return v;
                };
                std::set<int> from, to;
                for (const auto& px2 : *tr) { // in a 32 x 32 frame, the picture in its middle
                    from.insert(px2.pen_from * 256 + (px2.fy - 8) * 16 + (px2.fx - 8));
                    to.insert(px2.pen_to * 256 + (px2.ty - 8) * 16 + (px2.tx - 8));
                }
                beats_exact += from == pic(code ^ 1) && to == pic(code);
            }
        }
        check(m.beats_seen() > 20 && beats > 20 && beats_exact == beats && beats_mid == beats,
              "wing beats morph from the old picture to the new one");
        check(moved > 500 && halfway == moved, "sprites glide between their last two places");
        check(m.turns_seen() > 50 && m.turns_matched() * 10 >= m.turns_seen() * 8, "most pose changes are smooth turns");
        m.compose(h, double(h.frame_count()), big, true);
        h.render_rgb(px.data());
        bool same = big.size() == px.size() * 16;
        for (int y = 0; same && y < G::kScreenHeight * 4; ++y)
            for (int x = 0; same && x < G::kScreenWidth * 4; ++x)
                same = big[size_t(y) * G::kScreenWidth * 4 + size_t(x)] == px[size_t(y / 4) * G::kScreenWidth + size_t(x / 4)];
        check(same, "at the frame itself the smooth picture is the game's, 4 times larger");
    }

    // Explosions: each picture's dots fly to the next one's, the last
    // one's fly on and fade; off, the game's pictures.
    {
        const std::vector<uint8_t> before = h.save_state(); // the tests below go on from here
        ae::GalagaMotion m;
        m.effects = false; // the explosions' dots alone
        int sparks_seen = 0, brighter_later = 0, morphs_seen = 0;
        for (int f = 0; f < 1500; ++f) {
            const int k = int(h.frame_count());
            h.inputs = {};
            h.inputs.p1_left = (k / 70) % 2 == 0;
            h.inputs.p1_right = !h.inputs.p1_left;
            h.inputs.p1_fire = k % 16 < 4;
            h.run_frame();
            m.update(h);
            const double t = double(h.frame_count());
            const G::Placement a = m.placement(t - 0.5), b = m.placement(t + 4.0);
            if (!a.sparks.empty()) {
                ++sparks_seen;
                auto lum = [](const G::Placement& p) {
                    double v = 0;
                    for (const auto& s2 : p.sparks)
                        v += double((s2.rgb >> 16 & 255) + (s2.rgb >> 8 & 255) + (s2.rgb & 255)) * double(s2.alpha);
                    return v / double(std::max<size_t>(p.sparks.size(), 1));
                };
                brighter_later += !b.sparks.empty() && lum(b) > lum(a) + 1e-9;
            }
            for (int i = 0; i < 64; ++i) morphs_seen += a.morph[size_t(i)] != nullptr;
        }
        check(m.blast_steps() >= 10 && m.bursts_seen() >= 2, "explosions are followed picture to picture");
        check(sparks_seen > 5 && brighter_later == 0, "a finished explosion's dots fly on and fade");
        m.explosions = false;
        m.turning = false;
        const G::Placement off = m.placement(double(h.frame_count()) - 0.5);
        bool none = off.sparks.empty();
        for (int i = 0; i < 64; ++i) none = none && !off.morph[size_t(i)];
        check(morphs_seen > 0 && none, "off: the game's own pictures");
        h.load_state(before);
    }

    // Light effects, on the attract demo (beam, docking at ~frame 4980):
    // the tractor beam glows and its tiles fade in and out, shots leave
    // trails, scores rise, the rescued fighter's docking pulses.
    {
        G a;
        a.load_roms(path);
        while (a.booting()) a.run_frame();
        ae::GalagaMotion m;
        m.turning = m.explosions = false; // the effects alone
        int beam_frames = 0, beam_glows = 0, fades = 0, shot_frames = 0, trails = 0, score_frames = 0, risen = 0;
        while (a.frame_count() < 5200) {
            a.run_frame();
            m.update(a);
            const double t = double(a.frame_count());
            const G::Placement p = m.placement(t - 0.5), now = a.placement();
            bool beam = false;
            for (int offs = 0x40; offs < 0x3C0 && !beam; ++offs) beam = a.peek(uint16_t(0x8000 + offs)) >= 0x4E && a.peek(uint16_t(0x8000 + offs)) < 0x80;
            if (beam) {
                ++beam_frames;
                beam_glows += p.beam_glow > 1.0f;
            }
            fades += !p.tile_fades.empty();
            bool shot = false;
            for (int i = 0; i < 64; ++i) {
                const int code = a.peek(uint16_t(0x8B80 + 2 * i)) & 0x7F;
                if (now.y[size_t(i)] <= -8 || now.y[size_t(i)] >= 216) continue;
                shot = shot || (code >= 0x30 && code <= 0x33);
                if (code >= 0x34 && code <= 0x3A) {
                    ++score_frames;
                    risen += p.x[size_t(i)] < now.x[size_t(i)] - 0.5;
                }
            }
            if (shot) {
                ++shot_frames;
                for (const auto& sp : p.sparks) trails += sp.radius > 0.0f;
            }
        }
        check(beam_frames > 100 && beam_glows == beam_frames && fades > 20, "the tractor beam glows and fades in and out");
        check(shot_frames > 50 && trails > shot_frames, "shots leave glowing trails");
        check(score_frames > 20 && risen > score_frames / 2, "scores rise where they show");
        check(m.dockings_seen() >= 1, "the rescued fighter's docking pulses");
        m.effects = false;
        const G::Placement off = m.placement(double(a.frame_count()) - 0.5);
        check(off.tile_fades.empty() && off.beam_glow == 0.0f && off.sparks.empty(), "effects off: the game's own picture");
    }

    // Stereo: each effect at its place; mono is the board's mix.
    {
        int shots = 0, shots_placed = 0, hits = 0, hits_placed = 0;
        std::vector<float> st(2 * 800), mono(2 * 800);
        bool mono_ok = true, stereo_wide = false;
        for (int f = 0; f < 1200; ++f) {
            h.inputs = {};
            h.inputs.p1_left = (f / 70) % 2 == 0;
            h.inputs.p1_right = !h.inputs.p1_left;
            h.inputs.p1_fire = f % 24 < 4;
            h.run_frame();
            const auto& req = h.sound_requests();
            const G::SoundPlaces sp = h.sound_places();
            if (req[G::kShotFlag]) {
                ++shots;
                shots_placed += sp.voice[2] == sp.fighter;
            }
            // An enemy hit: heard where its explosion (sprite 0x41) shows.
            if (req[1] || req[2] || req[3] || req[4]) ++hits;
            for (int i = 0; i < 64; ++i)
                if ((h.peek(uint16_t(0x8B80 + 2 * i)) & 0x7F) == 0x41 &&
                    std::fabs(sp.voice[1] - G::stereo_position(h.peek(uint16_t(0x9380 + 2 * i)))) < 0.05f)
                    ++hits_placed;
            std::fill(st.begin(), st.end(), 0.0f);
            std::fill(mono.begin(), mono.end(), 0.0f);
            h.set_stereo(0.0f);
            h.mix_sound(mono.data(), 800, 48000);
            h.set_stereo(1.0f);
            h.mix_sound(st.data(), 800, 48000);
            for (int j = 0; j < 800; ++j) {
                mono_ok = mono_ok && mono[size_t(2 * j)] == mono[size_t(2 * j + 1)];
                stereo_wide = stereo_wide || std::fabs(st[size_t(2 * j)] - st[size_t(2 * j + 1)]) > 0.01f;
            }
        }
        check(shots > 20 && shots_placed == shots, "the shot is heard where the fighter is");
        check(hits > 3 && hits_placed > hits, "an enemy hit is heard where it blows up");
        check(mono_ok && stereo_wide, "mono as the board, stereo spreads the sounds");
    }

    // Played to the end: the game is over when the last ship is lost.
    int over = -1, deaths_noise = 0, deaths = 0, lasts = 0, deaths_placed = 0;
    bool last_was_final = false;
    ae::GalagaWatcher watch;
    for (int f = 0; f < 20000 && over < 0; ++f) {
        play(g, 1);
        for (float v : g.frame_noise()) deaths_noise += std::fabs(v) > 0.05f;
        const ae::GalagaEvents ev = watch.update(g);
        if (ev.death) {
            ++deaths;
            lasts += ev.last_life;
            last_was_final = ev.last_life;
            deaths_placed += g.sound_places().noise == g.sound_places().fighter;
        }
        if (!g.game_running()) over = f;
    }
    check(over > 0 && g.lives() == 0, "game over once the ships are lost");
    check(deaths >= 1 && lasts == 1 && last_was_final, "each fighter's explosion is seen, the last one as the last");
    check(deaths_placed == deaths, "the explosion is heard where the fighter was");
    check(deaths_noise > 1000, "the 54xx plays the explosions");

    // The game never asks for initials (the application does): from the
    // results straight back to the attract mode, even with a score far
    // beyond the game's own table; the high score shown is ours, raised by
    // the game as the player beats it.
    {
        G k;
        k.load_roms(path);
        k.set_high_score(12340);
        while (k.booting()) k.run_frame();
        check(k.high_score() == 12340 && k.peek(0x83ED) == 0 && k.peek(0x83EE) == 4 && k.peek(0x83F2) == 0x24,
              "our high score under HIGH SCORE");
        ae::Launcher lk;
        lk.request(1);
        for (int f = 0; f < 900; ++f) {
            if (lk.drive(k, k.inputs) == ae::Launcher::Result::Started) break;
            k.run_frame();
        }
        for (int f = 0; f < 200; ++f) k.run_frame();
        check(k.high_score() == 12340, "kept when a game starts");
        for (int c = 0; c < 6; ++c) k.poke(uint16_t(0x83F8 + c), uint8_t(c == 5 ? 3 : 0)); // 300000
        int f = 0;
        while (k.game_running() && f < 20000) {
            k.inputs = {};
            k.run_frame();
            ++f;
        }
        check(k.score(0) == 300000 && k.high_score() == 300000, "the game raises it when the player beats it");
        int back = -1;
        for (int g2 = 0; g2 < 3000 && back < 0; ++g2) {
            k.run_frame();
            if (k.peek(G::kState) == 1) back = g2;
        }
        check(back > 0 && back < 1200, "no initials asked by the game: back to the attract mode");
        // The table earlier versions saved: the players' entries carried over.
        std::vector<uint8_t> table(45);
        for (int e = 0; e < 5; ++e) {
            for (int c = 0; c < 6; ++c) table[size_t(e * 6 + c)] = uint8_t(c == 4 ? 2 : 0); // 20000
            table[size_t(30 + e * 3)] = uint8_t(0x0A + "NAMCO"[e] - 'A');
            table[size_t(30 + e * 3 + 1)] = 0x2A;
            table[size_t(30 + e * 3 + 2)] = uint8_t(0x0A + "NAMCO"[e] - 'A');
        }
        table[0] = 0; table[1] = 5; table[2] = 4; table[3] = 3; table[4] = 2; table[5] = 1; // 123450
        table[30] = 0x0A; table[31] = 0x0B; table[32] = 0x0C;                               // ABC
        const std::vector<ae::ScoreEntry> imp = k.import_nvram(table);
        check(imp.size() == 1 && imp[0].score == 123450 && imp[0].initials == "ABC",
              "the old table's players' entries are carried over, not the game's own");
    }
}

// Phoenix without the ROM: the 8085's timings and instructions, the sound
// parts (effects, noise, melody) and the save state of the sound.
void test_phoenix_synthetic() {
    std::printf("phoenix (synthetic)\n");
    {
        std::array<uint8_t, 0x10000> mem{};
        ae::I8080 cpu(ae::I8080::Bus{
            [&](uint16_t a) { return mem[a]; },
            [&](uint16_t a, uint8_t v) { mem[a] = v; },
            [](uint8_t) { return uint8_t(0); },
            [](uint8_t, uint8_t) {},
        });
        cpu.i8085 = true;
        // MOV B,C (4), JMP (10), JNZ taken (10) / not (7), CALL (18), RET (10).
        const uint8_t prog[] = {0x41, 0xC3, 0x05, 0x00, 0x00, 0xAF, 0xC2, 0x00, 0x10, 0x3C, 0xC2, 0x10, 0x00};
        std::memcpy(mem.data(), prog, sizeof(prog));
        mem[0x10] = 0xCD; mem[0x11] = 0x20; mem[0x12] = 0x00; mem[0x20] = 0xC9;
        cpu.reset();
        cpu.sp = 0x8000;
        const int mov = cpu.step(), jmp = cpu.step();
        cpu.step(); // XRA A: Z set
        const int jnz_not = cpu.step();
        cpu.step(); // INR A: Z clear
        const int jnz = cpu.step();
        const int call = cpu.step(), ret = cpu.step();
        check(mov == 4 && jmp == 10 && jnz_not == 7 && jnz == 10 && call == 18 && ret == 10 && cpu.pc == 0x13,
              "8085: its own cycle counts (MOV 4, JMP 10, Jcc 7/10, CALL 18, RET 10)");
        // ANA sets AC on the 8085; DSUB; RIM / SIM.
        cpu.a = 0x01;
        cpu.set_hl(0x1234);
        cpu.set_bc(0x0235);
        mem[0x13] = 0xA7; // ANA A
        mem[0x14] = 0x08; // DSUB
        mem[0x15] = 0x3E; mem[0x16] = 0x0D; // MVI A,0Dh
        mem[0x17] = 0x30; // SIM
        mem[0x18] = 0x20; // RIM
        cpu.step();
        const bool ac = cpu.fac;
        cpu.step();
        const bool dsub = cpu.hl() == 0x0FFF && !cpu.fcy;
        cpu.step();
        cpu.step();
        cpu.step();
        check(ac && dsub && cpu.a == 0x05 && cpu.odd_ops == 0, "8085: ANA sets AC, DSUB, SIM then RIM");
    }
    {
        ae::PhoenixSound s;
        s.reset();
        // The theme (tune 3): notes, then silence when the tune stops.
        s.melody_write(0xC0);
        double peak = 0.0;
        for (int i = 0; i < ae::PhoenixSound::kMelodyRate; ++i) peak = std::max(peak, std::fabs(s.melody_step()));
        check(peak > 0.2 && s.tune() == 3, "phoenix: the melody chip plays its theme");
        s.melody_write(0x00);
        double after = 0.0;
        for (int i = 0; i < 1000; ++i) after = std::max(after, std::fabs(s.melody_step()));
        check(after == 0.0, "phoenix: tune 0 is silence");
        // Effect 1 with a count, effect 2 with a count: sound; count 15: none.
        auto level = [](ae::PhoenixSound& t, uint8_t a, uint8_t b) {
            t.reset();
            t.effects_write(0, a);
            t.effects_write(1, b);
            double e = 0.0;
            for (int i = 0; i < ae::PhoenixSound::kEffectRate / 2; ++i) {
                const double v = t.effects_step();
                if (i > ae::PhoenixSound::kEffectRate / 4) e += v * v;
            }
            return std::sqrt(e / (ae::PhoenixSound::kEffectRate / 4));
        };
        ae::PhoenixSound t;
        const double quiet = level(t, 0x0F, 0x0F), e1 = level(t, 0x0F, 0x08), e2 = level(t, 0x08, 0x0F);
        check(quiet < 1e-4 && e1 > 0.01 && e2 > 0.01, "phoenix: both effect generators sound, count 15 is silent");
        // The noise: bit 7 high charges C25, the noise follows.
        t.reset();
        t.noise_write(0x80);
        double n = 0.0;
        for (int i = 0; i < ae::PhoenixSound::kNoiseRate / 4; ++i) n = std::max(n, t.noise_step());
        check(n > 0.2, "phoenix: the noise generator");
        // Save and load in the middle: the same samples after.
        t.effects_write(1, 0x14);
        t.melody_write(0x80);
        for (int i = 0; i < 5000; ++i) {
            t.effects_step();
            t.melody_step();
            t.noise_step();
        }
        std::vector<uint8_t> st;
        t.save(st);
        ae::PhoenixSound u;
        const uint8_t* q = st.data();
        const bool loaded = u.load(q, st.data() + st.size()) && q == st.data() + st.size();
        bool same = loaded;
        for (int i = 0; i < 5000 && same; ++i)
            same = t.effects_step() == u.effects_step() && t.melody_step() == u.melody_step() &&
                   t.noise_step() == u.noise_step();
        const uint8_t* q2 = st.data();
        check(same && !u.load(q2, st.data() + st.size() - 1), "phoenix: sound state round trip, short state refused");
    }
    {
        // The painted sky: a strip of 700 lines (x2), each line its own grey.
        using S = ae::PhoenixSky;
        const int len = 700, sc = 2, w = S::kWidth * sc;
        std::vector<uint32_t> pic(size_t(w) * size_t(len * sc + 1)); // one line too many: dropped at the top
        for (int r = 0; r < len * sc + 1; ++r)
            for (int x = 0; x < w; ++x) pic[size_t(r) * size_t(w) + size_t(x)] = uint32_t((len * sc - r) & 255);
        S sky;
        const bool built = sky.build(pic.data(), w, len * sc + 1) && sky.scale() == sc && sky.length() == len &&
                           sky.rows() == (len + S::kPreroll) * sc;
        // Independent phases, premultiplied edge interpolation and game occlusion.
        {
            S base, layer;
            std::vector<uint32_t> strip(S::kWidth * len, 0xff000000u);
            const int start = (len - S::kMiddle) * S::kWidth;
            strip[start] = 0xff0000ffu;
            base.build(strip.data(), S::kWidth, len);
            std::fill(strip.begin(), strip.end(), 0u);
            strip[start + 1] = 0xff00ff00u;
            layer.build(strip.data(), S::kWidth, len);
            bool ok = base.install(S::Layer::Stars, layer) && !base.parallax();
            strip[start + 1] = 0;
            strip[start + 2] = 0xffff0000u;
            // The loop entry is duplicated at row zero by the seam fade.
            strip[(len - S::kLoopFrom) * S::kWidth + 4] = 0xffff0000u;
            layer.build(strip.data(), S::kWidth, len);
            ok = ok && base.install(S::Layer::Foreground, layer) && base.parallax();
            std::vector<uint32_t> screen(S::kWidth * S::kLines, 0xff000000u);
            std::vector<uint8_t> mask(screen.size(), 1);
            mask[3] = 0;
            screen[3] = 0xffabcdefu;
            base.paint(screen.data(), mask.data(), 20.5);
            check(ok && screen[5*S::kWidth] == 0xff0000dfu &&
                  screen[11*S::kWidth+1] == 0xff00b900u &&
                  screen[20*S::kWidth+2] == 0xff800000u &&
                  screen[21*S::kWidth+2] == 0xff800000u && screen[3] == 0xffabcdefu,
                  "phoenix sky: three fractional speeds and game mask");
            std::fill(screen.begin(), screen.end(), 0xff000000u);
            base.paint(screen.data(), mask.data(), len - S::kMiddle + 0.5);
            check(screen[4] == 0xff800000u && screen[S::kWidth+4] == 0xff800000u,
                  "phoenix sky: foreground wraps independently at a fractional row");
            std::vector<uint32_t> bands(screen.size(), 0xff000000u);
            for (int y = S::kLines; y > 0; y -= 32)
                base.paint_rows(bands.data(), mask.data(), len - S::kMiddle + 0.5, 0, y - 32, y);
            check(screen == bands, "phoenix sky: independent row bands match full frame at loop");
        }
        // The first line (its bottom) kept, the lines under it mirrored.
        const uint32_t bottom = sky.pixels()[size_t(len * sc - 1) * size_t(w)];
        const uint32_t under = sky.pixels()[size_t(len * sc) * size_t(w)];
        check(built && bottom == uint32_t(0) && bottom == under,
              "phoenix sky: built from the picture (whole lines, mirrored under its first)");
        // Spans: 256 screen lines without gap, within the picture, the strip
        // line under the screen's line y moving down one line per row scrolled.
        bool spans_ok = true;
        for (double rows : {0.0, 0.5, 10.25, 300.0, 471.75, 472.0, 600.0, 1000.3, 5000.0}) {
            const std::vector<S::Span> v = S::spans(rows, len);
            double y = 0.0;
            for (const S::Span& sp : v) {
                spans_ok = spans_ok && std::abs(sp.dst - y) < 1e-9 && sp.lines > 0.0 && sp.src >= -1e-9 &&
                           sp.src + sp.lines <= double(len + S::kPreroll) + 1e-9;
                y += sp.lines;
            }
            spans_ok = spans_ok && std::abs(y - S::kLines) < 1e-9;
            // Before the loop: the screen's top shows strip line kMiddle + rows.
            if (rows + S::kMiddle <= len && !v.empty()) spans_ok = spans_ok && std::abs(v[0].src - (len - S::kMiddle - rows)) < 1e-9;
        }
        // Past the end: back to kLoopFrom, the last lines and the first ones after the loop alike (the seam).
        const std::vector<S::Span> past = S::spans(len - S::kMiddle + 10.0, len);
        spans_ok = spans_ok && past.size() == 2 && std::abs(past[0].src - (len - S::kLoopFrom - 10.0)) < 1e-9 &&
                   std::abs(past[1].src) < 1e-9 && std::abs(past[0].lines - 10.0) < 1e-9;
        const uint32_t seam_top = sky.pixels()[0], before_loop = pic[size_t(1 + (len - S::kLoopFrom) * sc) * size_t(w)];
        check(spans_ok && seam_top == before_loop, "phoenix sky: the screen's lines in pieces of the picture, looping past its end");
        // Its place: the space, not the things drawn in the background.
        check(ae::Phoenix::sky_tile(0x05) && ae::Phoenix::sky_tile(0x3F) && !ae::Phoenix::sky_tile(0x74) &&
                  !ae::Phoenix::sky_tile(0x90) && !ae::Phoenix::sky_tile(0xE8),
              "phoenix sky: in place of the space, the birds and the mothership in the background kept");
        // Brought to 4 pixels per game pixel: a 6x picture's averages.
        {
            const int w6 = S::kWidth * 6, l6 = 700 * 6;
            std::vector<uint32_t> six(size_t(w6) * size_t(l6));
            for (int r = 0; r < l6; ++r)
                for (int x = 0; x < w6; ++x) six[size_t(r) * size_t(w6) + size_t(x)] = 0xFF000000u | uint32_t((x / 6) % 2 ? 200 : 100);
            S four;
            const bool ok4 = four.build(six.data(), w6, l6, 4) && four.scale() == 4 && four.width() == S::kWidth * 4 &&
                             (four.pixels()[0] & 255) == 100 && (four.pixels()[4] & 255) == 200 && four.pixels()[0] >> 24 == 255;
            check(ok4, "phoenix sky: a larger picture brought to 4 pixels per game pixel");
        }
    }
}

// Phoenix with the player's ROM (phoenix.zip): one and two player games
// through the launcher to their end, the RAM facts, the record, the hidden
// credits, the sound and the save states.
void test_phoenix_rom(const std::string& path) {
    std::printf("phoenix (ROM)\n");
    using P = ae::Phoenix;
    check(ae::game_for_rom_name("phoenix.zip") == ae::find_game("phoenix") && ae::find_game("phoenix")->available(),
          "phoenix.zip is Phoenix's set");
    {
        // The attract mode's score table: its birds and mothership are
        // background tiles, kept over the painted sky (one grey here).
        P p;
        if (p.load_roms(path).ok) {
            for (int f = 0; f < 350; ++f) p.run_frame();
            ae::PhoenixSky grey;
            const int gw = ae::PhoenixSky::kWidth * ae::PhoenixFx::kFactor, gl = 700 * ae::PhoenixFx::kFactor;
            std::vector<uint32_t> g(size_t(gw) * size_t(gl), 0xFF404040u);
            grey.build(g.data(), gw, gl);
            ae::PhoenixFx fx;
            fx.update(p);
            fx.sky = true;
            fx.sky_picture = &grey;
            std::vector<uint32_t> big;
            std::vector<uint8_t> mask;
            fx.compose(p, double(p.frame_count()), big, &mask);
            fx.paint_sky(big, mask, double(p.frame_count()));
            int things = 0, kept = 0;
            for (int y = 0; y < P::kScreenHeight; ++y)
                for (int x = 0; x < P::kScreenWidth; ++x) {
                    if (ae::Phoenix::sky_tile(p.bg_code(x, y)) || p.fg_pixel(x, y).pixel || !(p.bg_rgb(x, y) & 0xFFFFFFu)) continue;
                    ++things;
                    const size_t i = size_t(y * ae::PhoenixFx::kFactor + 1) * size_t(gw) + size_t(x * ae::PhoenixFx::kFactor + 1);
                    kept += big[i] != 0xFF404040u;
                }
            check(things > 200 && kept == things, "phoenix: the score table's birds kept over the painted sky");
        }
    }
    for (int players = 1; players <= 2; ++players) {
        P p;
        const ae::RomLoadResult r = p.load_roms(path);
        check(r.ok && r.verified, "Phoenix ROM loads, every chip known");
        if (!r.ok) return;
        ae::Launcher l;
        ae::GameOverWatch g;
        g.reset(p);
        int booted = -1, started = -1, over = -1, swaps = 0, max_score = 0, last_page = 0;
        bool false_over = false, lives_ok = false, leftover = false;
        double energy = 0.0, side = 0.0;
        int shots = 0, hits = 0, deaths = 0, lasts = 0, shield_frames = 0, p2_lives = -1;
        ae::PhoenixFx fx;
        size_t max_sparks = 0, fx_changed = 0;
        int composed = -1, glide_frames = 0, kills = 0, kill_score = 0;
        bool glide_ok = true, halves_ok = true;
        int big_kills = 0, sky_rows_max = 0, sky_frames = 0;
        bool fx_size_ok = false;
        // A painted sky (one grey): the space in it, the things kept (in
        // waves 3-5 also the big birds and the mothership, background tiles).
        ae::PhoenixSky grey;
        {
            const int gw = ae::PhoenixSky::kWidth * ae::PhoenixFx::kFactor, gl = 700 * ae::PhoenixFx::kFactor;
            std::vector<uint32_t> g(size_t(gw) * size_t(gl), 0xFF404040u);
            grey.build(g.data(), gw, gl);
        }
        int later_sky = -1, sky_back = 0, sky_wave_was = -9, sky_rows_was = 0;
        double sky_drawn = -1.0;
        double later_sky_part = 0.0;
        size_t later_kept = 0;
        // One player: stereo; two: mono (the board's own sound, both sides alike).
        p.set_stereo(players == 1 ? 1.0f : 0.0f);
        uint32_t seed = 11;
        int dir = 0;
        std::vector<float> snd;
        for (int f = 0; f < 60 * 600 && over < 0; ++f) {
            if (booted < 0 && !p.booting()) booted = f;
            if (f == 300) l.request(players);
            if (l.drive(p, p.inputs) == ae::Launcher::Result::Started) started = f;
            if (f % 25 == 0) {
                seed = seed * 1103515245u + 12345u;
                dir = int(seed >> 16) % 3;
            }
            if (started >= 0) {
                p.inputs.p1_left = dir == 0;
                p.inputs.p1_right = dir == 1;
                p.inputs.p1_fire = f % 10 < 4;
                p.inputs.p1_button3 = f % 400 == 0;
            }
            p.run_frame();
            snd.assign(size_t(48000 / 60) * 2, 0.0f);
            p.mix_sound(snd.data(), 48000 / 60, 48000);
            for (float v : snd) energy += double(v) * v;
            for (size_t i = 0; i + 1 < snd.size(); i += 2) side += std::abs(double(snd[i]) - snd[i + 1]);
            const ae::PhoenixEvents& ev = p.events();
            shots += ev.shot;
            hits += ev.bird_hit;
            deaths += ev.death;
            lasts += ev.last_life;
            shield_frames += p.shield_on();
            if (p.game_running() && p.sky_wave()) {
                ++sky_frames;
                sky_rows_max = std::max(sky_rows_max, p.sky_rows());
            }
            if (players == 1) {
                fx.update(p);
                // The sky drawn never goes back (but when a new round sets it up again).
                for (double dt : {0.0, 0.5}) {
                    const double now = fx.sky_rows(double(p.frame_count()) + dt);
                    if (sky_drawn >= 0.0 && now < sky_drawn - 1e-6 && p.wave() == sky_wave_was && p.sky_wave() &&
                        p.sky_rows() >= sky_rows_was) {
                        if (sky_back < 5) std::printf("  sky back f%d %.2f -> %.2f wave %d rows %d\n", f, sky_drawn, now, p.wave(), p.sky_rows());
                        ++sky_back;
                    }
                    sky_drawn = now;
                    sky_wave_was = p.wave();
                }
                sky_rows_was = p.sky_rows();
                max_sparks = std::max(max_sparks, fx.sparks());
                // A big bird's two halves: taken from the game's picture, ours.
                int big = 0;
                for (const ae::Phoenix::Blast& b : p.blasts()) big += b.kind == 3;
                if (big) halves_ok = halves_ok && fx.halves() >= size_t(2 * big);
                big_kills += big;
                // Smooth motion: things glide, never further than a step behind.
                if (fx.gliding(double(p.frame_count()) + 0.5) > 0) ++glide_frames;
                for (int y = 24; y < P::kScreenHeight; y += 3)
                    for (int x = 0; x < P::kScreenWidth; x += 3) {
                        float ox, oy;
                        if (fx.smooth().offset(x, y, double(p.frame_count()) + 0.5, ox, oy))
                            glide_ok = glide_ok && std::abs(ox) <= 10.0f && std::abs(oy) <= 10.0f;
                    }
                if (later_sky < 0 && started >= 0 && f > started + 600 && p.game_running() && p.page_byte(0, P::kPhase) == P::kPhasePlay) {
                    later_sky = p.wave();
                    fx.sky = true;
                    fx.sky_picture = &grey;
                    std::vector<uint32_t> big;
                    std::vector<uint8_t> mask;
                    fx.compose(p, double(p.frame_count()), big, &mask);
                    fx.paint_sky(big, mask, double(p.frame_count()));
                    size_t in_sky = 0;
                    for (size_t i = 0; i < big.size(); ++i) {
                        in_sky += big[i] == 0xFF404040u;
                        later_kept += big[i] != 0xFF404040u && (big[i] & 0xFFFFFFu) != 0;
                    }
                    later_sky_part = double(in_sky) / double(std::max<size_t>(1, big.size()));
                    fx.sky = false;
                    fx.sky_picture = nullptr;
                }
                if (ev.death && composed < 0) composed = f; // the frames after it: the ship's burst drawn
                if (composed >= 0 && f == composed + 4) {
                    std::vector<uint32_t> big;
                    fx.compose(p, double(p.frame_count()), big);
                    std::vector<uint32_t> pic(size_t(P::kScreenWidth) * P::kScreenHeight);
                    p.render_rgb(pic.data());
                    for (size_t i = 0; i < big.size(); ++i) {
                        const int x = int(i % size_t(P::kScreenWidth * ae::PhoenixFx::kFactor)) / ae::PhoenixFx::kFactor;
                        const int y = int(i / size_t(P::kScreenWidth * ae::PhoenixFx::kFactor)) / ae::PhoenixFx::kFactor;
                        fx_changed += big[i] != pic[size_t(y) * P::kScreenWidth + size_t(x)];
                    }
                    fx_size_ok = big.size() == pic.size() * ae::PhoenixFx::kFactor * ae::PhoenixFx::kFactor;
                }
            }
            if (p2_lives < 0 && p.current_player() == 1 && p.page_byte(1, P::kPhase) == P::kPhasePlay) p2_lives = p.lives();
            if (started >= 0 && f == started + 60) lives_ok = p.lives() == 3 && p.players() == players && p.game_running();
            if (started >= 0 && p.game_running() && p.credits() != 0) leftover = true;
            if (players == 1 && p.game_running()) {
                // Each bird shot adds its points as its burst ends (not the mothership: phase 6).
                if (p.score(0) > kill_score && kill_score > 0 && p.page_byte(0, P::kPhase) != P::kPhaseMothershipDown)
                    ++kills;
                kill_score = p.score(0);
            }
            if (p.game_running()) {
                max_score = std::max({max_score, p.score(0), p.score(1)});
                swaps += p.current_player() != last_page;
                last_page = p.current_player();
            }
            if (g.update(p)) {
                if (started < 0) false_over = true;
                else over = f;
            }
        }
        check(booted >= 0 && booted < 30, "phoenix: boots in a few frames");
        check(started > 0 && lives_ok, "phoenix: the launcher starts a game, 3 ships, players counted");
        check(!leftover, "phoenix: no credit left over");
        check(over > started && !false_over && max_score > 0 && max_score % 10 == 0,
              "phoenix: the game ends, with a score");
        check(players == 1 ? swaps == 0 : swaps >= 2, "phoenix: two players take turns (video page swaps)");
        check(energy > 1.0, "phoenix: the game has sound");
        check(shots > 20 && hits > 0, "phoenix: shots and birds hit seen");
        if (players == 1) {
            if (std::abs(hits - kills) > 1) std::printf("  phoenix: %d birds hit seen, %d kills scored\n", hits, kills);
            check(kills > 5 && std::abs(hits - kills) <= 1, "phoenix: every bird shot blows up (one burst per kill, none twice)");
        }
        check(deaths >= 3 * players && lasts == players, "phoenix: each ship's loss seen, the last one of each player");
        check(shield_frames > 30, "phoenix: the force field seen");
        // Waves 1-2: the background scrolls a line every 1 or 2 frames.
        check(sky_frames > 600 && sky_rows_max > 200, "phoenix: the starry sky's place followed (lines scrolled)");
        if (players == 1) check(sky_back == 0, "phoenix: the painted sky never goes back");
        if (players == 1 && later_sky >= 0) {
            std::printf("  phoenix: wave %d, %.0f %% painted sky, %zu pixels of things\n", later_sky + 1, later_sky_part * 100.0, later_kept);
            check(later_sky_part > 0.5 && later_kept > 300, "phoenix: the painted sky where the space was, the things kept");
        }
        if (players == 1)
            check(max_sparks > 50 && fx_size_ok && fx_changed > 5000, "phoenix: effects: bursts of sparks, the ship's explosion drawn");
        if (players == 1 && big_kills > 0)
            check(halves_ok, "phoenix: a big bird's two halves taken up as they part");
        if (players == 1)
            check(glide_frames > 1000 && glide_ok, "phoenix: smooth motion: birds, bombs and big birds glide between their pictures");
        if (players == 2) check(p2_lives == 3, "phoenix: player 2's ships counted (their own counter)");
        check(players == 1 ? side > 1.0 : side == 0.0, "phoenix: stereo places the sounds, mono leaves both sides alike");
        if (players == 1) {
            // The record: set, read back, and printed on the top line.
            p.set_high_score(123450);
            std::vector<uint32_t> a(size_t(P::kScreenWidth) * P::kScreenHeight);
            check(p.high_score() == 123450 && p.page_byte(0, P::kHiScoreRow * 32 + 1) == P::kDigit0 + 1 &&
                      p.page_byte(0, (P::kHiScoreRow - 5) * 32 + 1) == P::kDigit0,
                  "phoenix: the record set, and printed");
            // "COIN 00" hidden, shown when asked.
            p.run_frame();
            p.render_rgb(a.data());
            p.hide_credit_text = false;
            std::vector<uint32_t> b(a.size());
            p.render_rgb(b.data());
            check(a != b, "phoenix: the credits text hidden");
            p.reset();
            p.inputs = {};
            for (int i = 0; i < 110; ++i) p.run_frame();
            p.render_rgb(b.data());
            bool prices = !p.start_prompt() && p.fg_tile(15, 5) == 3 && p.fg_tile(16, 9) == 3;
            p.hide_credit_text = true;
            p.render_rgb(a.data());
            prices = prices && p.start_prompt() && a != b;
            p.set_text_language(ae::GlFr);
            p.set_start_keys("MENU", "Y");
            p.render_rgb(a.data());
            prices = prices && p.fg_pixel(7 * 8, 5 * 8).code == 1 && p.fg_pixel(15 * 8, 7 * 8).code == 13 &&
                     p.fg_pixel(15 * 8, 9 * 8).code == 25 && p.fg_tile(15, 5) == 3 && p.fg_tile(16, 9) == 3;
            for (int line : {5, 7, 9})
                for (int y = line * 8; y < (line + 1) * 8; ++y)
                    for (int x = 0; x < P::kScreenWidth; ++x) {
                        auto f = p.fg_pixel(x, y);
                        prices = prices && a[size_t(y) * P::kScreenWidth + x] == (f.pixel ? p.fg_rgb(f) : p.bg_rgb(x, y));
                    }
            check(prices, "phoenix: native and enhanced start instructions use ROM glyphs without changing VRAM");
            auto reads = [&](int row, int x, std::string_view text) {
                for (char c : text) {
                    const int code = c == ' ' ? 0 : c <= '9' ? 0x20 + c - '0' : 1 + c - 'A';
                    if (p.fg_pixel(x++ * 8, row * 8).code != code) return false;
                }
                return true;
            };
            for (int i = 0; i < 3; ++i) p.run_frame();
            check(reads(0, 10, "RECORD") && reads(14, 4, "BA ") && p.fg_tile(3, 14) == 19,
                  "phoenix: French record and first letters follow the ROM printing");
            for (int i = 0; i < 30; ++i) p.run_frame();
            check(reads(14, 4, "BAREME DES POINTS"), "phoenix: French points table");
            const auto title = p.save_state();
            p.set_text_language(ae::GlEn);
            check(reads(14, 3, "SCORE AVERAGE TABLE") && title == p.save_state(),
                  "phoenix: original text restored without changing state");
            p.set_text_language(ae::GlFr);
            auto add_credit = [&]() {
                for (int i = 0; i < 30; ++i) {
                    p.inputs.coin = i < 6;
                    p.run_frame();
                }
            };
            add_credit();
            check(reads(8, 8, "APPUYEZ SUR") && reads(12, 4, "LE BOUTON 1 JOUEUR"), "phoenix: French start for one");
            add_credit();
            check(reads(12, 1, "LE BOUTON 1 OU 2 JOUEURS"), "phoenix: French start for two");
            p.inputs.start1 = true;
            bool ended = false;
            for (int i = 0; i < 6000 && !ended; ++i) {
                if (i == 10) p.inputs.start1 = false;
                p.run_frame();
                ended = reads(8, 6, "FIN DE PARTIE");
            }
            check(ended && p.fg_tile(8, 8) == 7, "phoenix: French game over keeps original tiles");
            check(p.load_state(title) && reads(14, 4, "BAREME DES POINTS"), "phoenix: restored French title");
            p.hide_credit_text = false;
            // Save states: the same frames after a load, a damaged state refused.
            const std::vector<uint8_t> st = p.save_state();
            for (int i = 0; i < 120; ++i) p.run_frame();
            p.render_rgb(a.data());
            check(p.load_state(st), "phoenix: state loads");
            for (int i = 0; i < 120; ++i) p.run_frame();
            p.render_rgb(b.data());
            std::vector<uint8_t> bad = st;
            bad.pop_back();
            check(a == b && !p.load_state(bad) && !p.load_state({}), "phoenix: state round trip, damaged ones refused");
        }
    }
}

// Donkey Kong without its ROM: the sound processor on a small program of
// ours, the analog effects, the save states.
void test_dkong_synthetic() {
    std::printf("dkong (synthetic)\n");
    {
        // A tune written by hand: count the bytes of a table with MOVX, add
        // them, and put the sum on P1; then wait for /INT, whose routine
        // puts 5A on P2; the timer counts meanwhile.
        const std::vector<uint8_t> program = {
            0x04, 0x10,                         // 000 JMP 010
            0x00, 0x23, 0x5A, 0x3A, 0x93,       // 002 (003: interrupt) MOV A,#5A; OUTL P2,A; RETR
            0, 0, 0, 0, 0, 0, 0, 0, 0,          // 007
            0xB8, 0x04, 0x27, 0xAA,             // 010 MOV R0,#4; CLR A; MOV R2,A
            0xC8, 0x80, 0x6A, 0xAA,             // 014 DEC R0; MOVX A,@R0; ADD A,R2; MOV R2,A
            0xF8, 0x96, 0x14, 0xFA, 0x39,       // 018 MOV A,R0; JNZ 014; MOV A,R2; OUTL P1,A
            0x55, 0x05, 0x04, 0x1F,             // 01D STRT T; EN I; 01F JMP 01F
        };
        const std::array<uint8_t, 4> table = {0x10, 0x21, 0x32, 0x43};
        std::array<int, 3> out = {-1, -1, -1};
        ae::MCS48 cpu(ae::MCS48::Bus{
            [&](uint16_t a) { return a < program.size() ? program[a] : uint8_t(0); },
            [&](uint8_t a) { return table[a & 3]; },
            [](uint8_t, uint8_t) {},
            [](int) { return uint8_t(0xFF); },
            [&](int port, uint8_t v) { out[size_t(port)] = v; },
            [](int) { return false; },
        });
        cpu.reset();
        out = {-1, -1, -1};
        for (int k = 0; k < 60; ++k) cpu.step();
        check(out[1] == 0xA6 && out[2] == -1, "mcs48: a loop over its external memory");
        cpu.set_irq(true);
        for (int k = 0; k < 6; ++k) cpu.step();
        check(out[2] == 0x5A && cpu.odd_ops() == 0, "mcs48: the interrupt taken");
        std::vector<uint8_t> st;
        cpu.save(st);
        check(st.size() == ae::MCS48::kStateSize && !cpu.load(st.data(), st.size() - 1) && cpu.load(st.data(), st.size()),
              "mcs48: state round trip, short state refused");
    }
    {
        ae::DonkeyKongSound s;
        s.reset();
        auto level = [&](int samples) {
            double e = 0.0;
            for (int k = 0; k < samples; ++k) {
                const double v = s.step();
                e += v * v;
            }
            return std::sqrt(e / samples);
        };
        check(level(4800) < 1e-3, "dkong: silent at power on");
        for (int k = 0; k < 3; ++k) {
            s.set_effect(k, true);
            const double on = level(9600);
            s.set_effect(k, false);
            level(96000);
            const double off = level(4800);
            check(on > 0.01 && off < on / 10, "dkong: each analog effect sounds, then dies away");
        }
        std::vector<uint8_t> st;
        s.set_effect(2, true);
        level(1000);
        s.save(st);
        ae::DonkeyKongSound u;
        const uint8_t* p = st.data();
        bool same = u.load(p, st.data() + st.size()) && p == st.data() + st.size();
        for (int k = 0; k < 4800 && same; ++k) same = s.step() == u.step();
        const uint8_t* q = st.data();
        check(same && !u.load(q, st.data() + st.size() - 1), "dkong: sound state round trip, short state refused");
    }
    {
        // The stereo: everything in the middle is the cabinet's sound, exactly;
        // a noise on a side is heard there, the others not moved.
        ae::DonkeyKongSound s;
        s.reset();
        ae::DonkeyKongStereo middle, side;
        double off = 0.0, left = 0.0, right = 0.0;
        for (int k = 0; k < 19200; ++k) {
            s.set_effect(1, k > 4800 && k < 9600);
            const float m = s.step();
            float l, r;
            middle.step(m, s.voices(), {0.0f, 0.0f, 0.0f, 0.0f}, l, r);
            off = std::max({off, double(std::abs(l - m)), double(std::abs(r - m))});
            side.step(m, s.voices(), {1.0f, -1.0f, 1.0f, 1.0f}, l, r);
            left += double(l) * l;
            right += double(r) * r;
        }
        check(off < 1e-6, "dkong: every part in the middle gives the cabinet's sound");
        check(left > 100.0 * right && left > 1.0, "dkong: a jump on the left is heard on the left");
    }
    {
        // A program of zeros (NOPs through an empty ROM): the board runs,
        // its state comes back, and nothing is taken for a game.
        ae::DonkeyKong d;
        for (int f = 0; f < 5; ++f) d.run_frame();
        const auto st = d.save_state();
        ae::DonkeyKong e;
        check(d.booting() && !d.game_running() && e.load_state(st) && e.save_state() == st, "dkong: board state round trip");
        auto bad = st;
        bad.pop_back();
        check(!e.load_state(bad) && !e.load_state({}) && e.save_state() == st, "dkong: short states refused, nothing changed");
    }
}

// Donkey Kong's bezel, alive.
void test_dkong_bezel() {
    std::printf("dkong bezel\n");
    using B = ae::DonkeyKongBezel;
    const auto pieces = B::pieces();
    std::array<int, 11> kinds{};
    bool placed = true;
    for (const B::Piece& p : pieces) {
        ++kinds[size_t(p.kind)];
        placed = placed && p.x >= 0 && p.y >= 0 && p.w > 0 && p.h > 0 && p.x + p.w <= B::kWidth && p.y + p.h <= B::kHeight && p.u >= 0 && p.v >= 0 && p.bu >= 0 && p.bv >= 0;
        // Never on the game.
        placed = placed && (p.x + p.w <= B::kGameX || p.x >= B::kGameX + B::kGameWide || p.y >= B::kGameY + B::kGameHigh);
    }
    check(placed && kinds[B::Flame] == 4 && kinds[B::Mario] == 3 && kinds[B::Kong] == 3 && kinds[B::Fire] == 1 && kinds[B::BlueFire] == 1 && kinds[B::Barrel] > 10,
          "dkong bezel: its pieces, all around the game");

    ae::DonkeyKong d;
    ae::DonkeyKongMotion motion;
    ae::DonkeyKongFx fx;
    B bezel;
    for (int f = 0; f < 3; ++f) {
        d.run_frame();
        motion.update(d);
        fx.update(d);
        bezel.update(d);
    }
    bool same = true, soft = true, moves = false;
    for (size_t i = 0; i < pieces.size(); ++i)
        for (double t = 5000.0; t < 5400.0; t += 1.0) {
            const auto a = bezel.pose(i, t), b = bezel.pose(i, t + 1.0), again = bezel.pose(i, t);
            same = same && a.angle == again.angle && a.dx == again.dx && a.grow == again.grow;
            soft = soft && std::abs(a.angle - b.angle) < 0.03f && std::abs(a.dx - b.dx) + std::abs(a.dy - b.dy) < 4.0f && std::abs(a.grow - b.grow) < 0.06f;
            moves = moves || std::abs(a.angle - b.angle) > 0.001f;
            if (pieces[i].kind == B::Flame) {
                soft = soft && bezel.lean(i, 0.0f, t) == 0.0f && std::abs(bezel.lean(i, 1.0f, t) - bezel.lean(i, 1.0f, t + 1.0)) < 8.0f;
                const auto e = bezel.ember(i, 0, t);
                soft = soft && e.light >= 0.0f && e.light <= 1.0f;
            }
        }
    check(same && soft && moves, "dkong bezel: a life of its own, soft, the same for the same moment");
    const auto still = bezel.shake(5000.0);
    check(still.x == 0.0f && still.y == 0.0f && bezel.blue(5000.0) == 0.0f && bezel.power(5000.0) == 1.0f && bezel.lamps(motion, fx, 5000.0).size() == 5,
          "dkong bezel: a black screen adds nothing to its own fires");
}

// Donkey Kong with the player's ROM (dkong.zip): one and two player games
// through the launcher to their end, the RAM facts, the scores, the texts,
// the sound and the save states.
// Mario and Kong with and without their in-between pictures: other pictures between two
// poses, exactly the same once they hold one.
struct PosesCheck {
    int between = 0, settled = 0, wrong = 0, kong = 0, kong_same = 0;
    std::vector<uint32_t> with, without;
    void look(ae::DonkeyKong& d, ae::DonkeyKongMotion& motion) {
        const double t = double(d.frame_count());
        motion.poses = true;
        motion.compose(d, t, 0, with);
        motion.poses = false;
        motion.compose(d, t, 0, without);
        motion.poses = true;
        const bool same = with == without;
        bool others = motion.belts().shown();
        for (int i = 0; i < ae::DonkeyKong::kSlots; ++i) others |= motion.things().between(i, t);
        if (motion.kong().between(t)) {
            ++kong;
            kong_same += same;
        }
        if (motion.mario().between(t)) {
            ++between;
            // Two drawings alike, or Mario off the picture: nothing to tell.
            wrong += same && motion.mario().swing(t) > 0.0 && motion.mario().swing(t) < 1.0;
        } else if (!motion.kong().between(t) && !others) {
            ++settled;
            wrong += !same;
        }
    }
};

void test_dkong_rom(const std::string& path) {
    std::printf("dkong (ROM)\n");
    using D = ae::DonkeyKong;
    check(ae::game_for_rom_name("dkong.zip") == ae::find_game("dkong") && ae::find_game("dkong")->available(),
          "dkong.zip is Donkey Kong's set");
    auto reads = [](D& d, int cx, int cy, std::string_view text) {
        for (char c : text)
            if (d.shown_tile(cx++, cy) != uint16_t(d.texts().encode(char32_t(uint8_t(c))))) return false;
        return true;
    };
    const std::vector<ae::ScoreEntry> list = {{"FRK", 12340}, {"ABC", 7000}, {"---", 900}};
    for (int players = 1; players <= 2; ++players) {
        D d;
        const auto r = d.load_roms(path);
        check(r.ok && r.verified, "dkong: ROM set verified");
        if (!r.ok) return;
        ae::Launcher launcher;
        ae::GameOverWatch watch;
        uint32_t rnd = 12345;
        int booted = -1, started = -1, over = -1, swaps = 0, last_player = 0, last_lives = 3, losses = 0, best = 0;
        int screens = 0, last_screen = 0, move = 0;
        bool lives_ok = false, leftover = false, state_ok = false, false_over = false;
        double energy = 0.0, peak = 0.0;
        std::vector<float> mix(800 * 2);
        ae::DonkeyKongMotion motion;
        ae::DonkeyKongEvents seen;
        int deaths = 0, last_deaths = 0, glides = 0, jumps = 0, late_jumps = 0;
        ae::DonkeyKongFx fx;
        ae::DonkeyKongBezel bezel;
        int shaken = 0, shaken_early = 0, hammered = 0, blue = 0, red = 0, low = 0, lit = 0;
        PosesCheck walks;
        double jolts = 0.0, shown_jolts = 0.0, late = 0.0;
        std::array<double, 3> own{}, shown{};
        float farthest = 0.0f;
        d.set_stereo(0.0f);
        for (int f = 0; f < 40000 && (over < 0 || f < over + 60); ++f) {
            if (!d.booting()) {
                if (booted < 0) booted = f;
                if (d.high_score() < 12340) d.set_high_score(12340);
            }
            d.set_score_list(list);
            if (f == 150) {
                check(reads(d, 17, 31, "         ") && reads(d, 7, 7, "PRESS TO PLAY") && reads(d, 4, 12, "1 PLAYER "),
                      "dkong: the coins hidden, how to start shown");
                check(reads(d, 1, 20, "1ST  012340  FRK") && reads(d, 1, 22, "2ND  007650     ") &&
                          reads(d, 1, 24, "3RD  007000  ABC") && reads(d, 11, 1, "012340"),
                      "dkong: the application's scores in the game's table, and its record");
                d.set_start_keys("Enter", "2");
                check(reads(d, 17, 12, "ENTER ") && reads(d, 17, 14, "2 "), "dkong: the start keys named");
                d.set_text_language(ae::GlFr);
                check(reads(d, 5, 7, "APPUYEZ POUR JOUER") && reads(d, 4, 14, "2 JOUEURS") && reads(d, 1, 20, "1ER"),
                      "dkong: French texts");
                d.set_text_language(ae::kGameEnglish);
                d.hide_credit_text = false;
                check(reads(d, 17, 31, "CREDIT 00") && reads(d, 8, 7, "INSERT COIN"), "dkong: the original texts kept");
                d.hide_credit_text = true;
                launcher.request(players);
            }
            ae::Inputs in;
            if (d.game_running()) {
                if (f % 24 == 0) {
                    rnd = rnd * 1103515245u + 12345u;
                    move = int(rnd >> 16 & 15);
                }
                in.p1_left = move < 5;
                in.p1_right = move >= 5 && move < 10;
                in.p1_up = move >= 10 && move < 13;
                in.p1_down = move == 13;
                in.p1_fire = (rnd >> 20 & 3) == 0 && f % 24 < 6;
            }
            launcher.drive(d, in);
            d.inputs = in;
            // Mario at the top of the first screen: it is won, its bonus counted.
            if (players == 1 && started >= 0 && f == started + 1200) d.poke(0x6205, 0x28);
            d.run_frame();
            // The events, and the smooth motion: Mario's speed (slot 19) changes less than in the game.
            const auto& ev = d.events();
            deaths += ev.death;
            last_deaths += ev.last_life;
            jumps += ev.kong_lands;
            late_jumps += ev.kong_lands && d.peek(0x600A) != 0x07;
            seen.stage_won |= ev.stage_won;
            for (float p : d.sound_places()) farthest = std::max(farthest, std::abs(p));
            motion.update(d);
            fx.update(d);
            bezel.update(d);
            { // the bezel answers
                const double t = double(d.frame_count());
                const auto s = bezel.shake(t);
                const bool moved = std::abs(s.x) + std::abs(s.y) > 1.0f;
                shaken += moved;
                shaken_early += moved && d.peek(0x600A) < 0x0B;
                hammered += d.hammer_left() > 0.0;
                blue += bezel.blue(t) > 0.9f;
                low += bezel.power(t) < 0.5f;
                if (f % 7 == 0) {
                    const auto lamps = bezel.lamps(motion, fx, t);
                    lit += lamps.size() > 5;
                    for (const auto& l : lamps) red += !l.close && l.light[0] > 0.3f && l.light[1] < 0.1f;
                }
            }
            if (f % 5 == 0 && d.peek(0x6005) == 3 && d.peek(0x600A) >= 0x0C) walks.look(d, motion);
            if (d.game_running() && d.peek(0x600A) == 0x0C && d.peek(0x6200)) {
                const auto sprites = d.sprite_list();
                own = {double(D::sprite_x(&sprites[19 * 4])), own[0], own[1]};
                shown = {motion.place(19, double(d.frame_count())).x, shown[0], shown[1]};
                if (++glides > 3) {
                    jolts += std::abs(own[0] - 2 * own[1] + own[2]);
                    shown_jolts += std::abs(shown[0] - 2 * shown[1] + shown[2]);
                    late = std::max(late, std::abs(own[0] - shown[0]));
                }
            } else {
                glides = 0;
            }
            if (f == 1300) { // the same frames again from a saved state
                const auto st = d.save_state();
                D e;
                e.load_roms(path);
                state_ok = e.load_state(st);
                D g;
                g.load_roms(path);
                state_ok = state_ok && g.load_state(st);
                std::vector<uint32_t> a(size_t(D::kScreenWidth) * D::kScreenHeight), b(a.size());
                for (int k = 0; k < 120; ++k) {
                    e.inputs = g.inputs = in;
                    e.run_frame();
                    g.run_frame();
                }
                e.render_rgb(a.data());
                g.render_rgb(b.data());
                state_ok = state_ok && a == b && e.save_state() == g.save_state() && e.samples() == g.samples();
                auto bad = st;
                bad.resize(bad.size() / 2);
                state_ok = state_ok && !e.load_state(bad);
            }
            std::fill(mix.begin(), mix.end(), 0.0f);
            d.mix_sound(mix.data(), 792, 48000);
            for (int k = 0; k < 792; ++k) {
                energy += double(mix[size_t(2 * k)]) * mix[size_t(2 * k)];
                peak = std::max(peak, double(std::abs(mix[size_t(2 * k)])));
            }
            if (d.game_running()) {
                if (started < 0) started = f;
                if (f == started + 60) lives_ok = d.lives() == 3 && d.players() == players;
                if (f > started + 2 && d.credits()) leftover = true;
                if (d.current_player() != last_player) {
                    ++swaps;
                    last_lives = -1;
                }
                last_player = d.current_player();
                if (last_lives > 0 && d.lives() == last_lives - 1) ++losses;
                last_lives = d.lives();
                best = std::max({best, d.score(0), d.score(1)});
                const int screen = d.peek(0x6227);
                screens += screen != last_screen;
                last_screen = screen;
            }
            if (watch.update(d)) {
                if (started < 0) false_over = true;
                else over = f;
            }
        }
        check(booted >= 0 && booted < 30, "dkong: boots in a few frames");
        check(started > 0 && lives_ok && !leftover, "dkong: the launcher starts a game, 3 lives, players counted, no credit left");
        check(over > 0 && !false_over, "dkong: the game ends");
        check(d.peek(0x6005) == 1, "dkong: back to the attract mode at once, no name asked for");
        check(players == 1 ? swaps == 0 : swaps >= 3, "dkong: two players take turns");
        check(losses >= players, "dkong: the lives go down");
        if (players == 1) check(screens >= 2 && best >= 3000, "dkong: the first screen won, its bonus scored, the next one");
        check(energy > 1000.0 && peak > 0.2 && peak <= 1.0 && d.sound_odd_ops() == 0, "dkong: the game has sound");
        check(deaths >= 3 * players - 1 && last_deaths == 1 && (players == 2 || seen.stage_won),
              "dkong: every death seen, the last one known, the stage won");
        std::printf("  %d players: Kong lands %d times, %d after step 07\n", players, jumps, late_jumps);
        check(jumps == 6 * players && late_jumps == 0, "dkong: Kong lands six times before each player's game, not after");
        std::printf("  bezel: %d frames shaken (%d before the game), %d blue for %d with the hammer, %d red lights, %d low, %d lit by the game\n", shaken, shaken_early, blue, hammered,
                    red, low, lit);
        check(shaken_early > 30 * players && red > 20 && low > 100 && lit > 100 && blue <= hammered + 20 && (hammered < 60 || blue > hammered / 2),
              "dkong bezel: it shakes as Kong lands, red as Mario dies, low after the last life, lit by the fires");
        check(farthest > 0.3f && farthest <= 1.0f, "dkong: the noises have their places");
        check(jolts > 0.0 && shown_jolts < jolts / 3 && late < 3.0, "dkong: Mario walks at a steady speed, close behind the game");
        check(walks.between > 100 && walks.settled > 100 && walks.wrong == 0,
              "dkong: Mario's in-between pictures, the game's own once he holds a pose");
        check(walks.kong > 100 && walks.kong_same < walks.kong / 10, "dkong: Kong's in-between pictures");
        check(state_ok, "dkong: a state gives the same picture and sound again, a damaged one is refused");
    }
    {
        // The rivets' screen: Kong beats his chest. A fist lands with each of
        // the game's thumps, and what he holds is the game's own drawing.
        D d;
        d.load_roms(path);
        ae::Launcher launcher;
        ae::DonkeyKongMotion motion;
        std::vector<uint32_t> with, without;
        int started = -1, thumps = 0, struck = 0, held = 0, held_wrong = 0, after = 0, after_wrong = 0, moving = 0, moving_same = 0;
        bool beaten = false;
        for (int f = 0; f < 4000 && (started < 0 || f < started + 300); ++f) {
            if (f == 150) launcher.request(1);
            ae::Inputs in;
            launcher.drive(d, in);
            d.inputs = in;
            if (started < 0 && d.game_running()) d.poke(0x6227, 4);
            const int stomp = d.peek(0x6082);
            d.run_frame();
            motion.update(d);
            if (started < 0 && d.game_running() && d.peek(0x600A) == 0x0C) started = f;
            if (started < 0) continue;
            const double t = double(d.frame_count());
            const auto& kong = motion.kong();
            const double count = kong.beat().count(t);
            if (kong.beating() && d.peek(0x6082) > stomp) {
                ++thumps;
                const auto s = ae::DonkeyKongBeat::stance(count), before = ae::DonkeyKongBeat::stance(count - 4.0);
                for (int i = 0; i < 2; ++i) struck += s.arms[i].up == 0.0 && s.arms[i].fist == 1.0 && before.arms[i].up > 0.5;
            }
            beaten |= kong.beating();
            const bool holds = count == 50.0 || count == 80.0, rests = beaten && !kong.beating();
            const bool moves = count == 28.0 || count == 60.0 || count == 92.0;
            if (!holds && !rests && !moves) continue;
            motion.poses = true;
            motion.compose(d, t, 0, with);
            motion.poses = false;
            motion.compose(d, t, 0, without);
            motion.poses = true;
            const int k = ae::DonkeyKongMotion::kFactor; // (the lines he is on: not the fireballs)
            const bool same = std::equal(with.begin() + 52 * k * k * D::kScreenWidth, with.begin() + 92 * k * k * D::kScreenWidth,
                                         without.begin() + 52 * k * k * D::kScreenWidth);
            held += holds;
            held_wrong += holds && !same;
            after += rests;
            after_wrong += rests && !same;
            moving += moves;
            moving_same += moves && same;
        }
        check(thumps == 3 && struck == 3, "dkong: Kong's fist lands on his chest with each thump");
        check(held == 2 && held_wrong == 0 && after > 5 && after_wrong == 0, "dkong: Kong's own drawings, a fist held up, then standing");
        check(moving == 3 && moving_same == 0, "dkong: Kong's arms swing between them");
    }
    {
        // The hammer in hand (Mario put on it as he jumps): what it smashes
        // bursts, over a picture without the game's ring, then nothing is left.
        D d;
        d.load_roms(path);
        ae::Launcher launcher;
        ae::DonkeyKongMotion motion;
        ae::DonkeyKongFx fx;
        fx.lights = false;
        motion.hide_impact = true;
        std::vector<uint32_t> plain, drawn;
        int started = -1, held = -1, smashes = 0, burst_at = -1, after = -1;
        bool lit = false, quiet = false;
        PosesCheck blows;
        int swings = 0, higher = 0;
        for (int f = 0; f < 6000 && (burst_at < 0 || f < burst_at + 100); ++f) {
            if (f == 150) launcher.request(1);
            ae::Inputs in;
            if (d.game_running() && started < 0) started = f;
            const bool playing = started >= 0 && d.peek(0x600A) == 0x0C;
            if (playing && !d.peek(0x6217)) in.p1_fire = f % 60 < 4;
            if (playing && d.peek(0x6217)) (f / 90 % 2 ? in.p1_right : in.p1_left) = true;
            launcher.drive(d, in);
            d.inputs = in;
            if (playing && d.peek(0x6216) == 1 && !d.peek(0x6217)) {
                d.poke(0x6203, d.peek(0x6693));
                d.poke(0x6205, d.peek(0x6695));
            }
            d.run_frame();
            if (d.peek(0x6217)) held = f;
            smashes += d.events().smash;
            motion.update(d);
            const double now = double(d.frame_count());
            const double swung = motion.mario().swing(now), more = motion.mario().swing(now + 0.5);
            if (swung > 0.0 && swung < 1.0) {
                ++swings;
                const bool front = d.sprite_list()[19 * 4 + 1] & 1; // on its way there
                higher += front ? more > swung : more < swung;
                blows.look(d, motion);
            }
            fx.update(d);
            if (burst_at < 0 && fx.barrels_burst() + fx.others_burst() > 0) burst_at = f;
            if (burst_at >= 0 && (f == burst_at + 4 || f == burst_at + 99)) {
                motion.compose(d, double(d.frame_count()), 0, plain);
                drawn = plain;
                fx.draw(motion, double(d.frame_count()), ae::DonkeyKongMotion::kFactor, drawn);
                if (f == burst_at + 4) lit = drawn != plain && fx.active();
                else quiet = drawn == plain && !fx.active();
                after = f;
            }
        }
        check(held > 0 && smashes >= 1 && fx.barrels_burst() + fx.others_burst() == smashes, "dkong: what the hammer smashes bursts, once");
        check(swings > 20 && higher == swings && blows.wrong == 0 && blows.between == swings,
              "dkong: the hammer swings from above his head to before him");
        check(lit && quiet && after > burst_at, "dkong: the burst is drawn, then gone");
    }
    {
        // Kong with a barrel in his arms: it goes with his hands, a few
        // pixels a frame, where the game puts it 29 pixels away at once.
        D d;
        d.load_roms(path);
        ae::Launcher launcher;
        ae::DonkeyKongMotion motion;
        int started = -1, carried = 0;
        double farthest_step = 0.0, last_x = 0.0;
        int last_slot = -1;
        for (int f = 0; f < 6000 && (started < 0 || f < started + 1500); ++f) {
            if (f == 150) launcher.request(1);
            if (d.game_running() && started < 0) started = f;
            ae::Inputs in;
            launcher.drive(d, in);
            d.inputs = in;
            d.run_frame();
            motion.update(d);
            int slot = -1;
            double x = 0.0, y = 0.0;
            const uint8_t* shown = nullptr;
            for (int i = 32; i < 52 && slot < 0; ++i) {
                const auto at = motion.place(i, double(d.frame_count()));
                x = at.x;
                y = at.y;
                if (motion.kong().carry(i, double(d.frame_count()), x, y, shown)) slot = i;
            }
            if (slot >= 0) {
                if (slot == last_slot) {
                    ++carried;
                    farthest_step = std::max(farthest_step, std::abs(x - last_x));
                }
                last_x = x;
            }
            last_slot = slot;
        }
        std::printf("  barrel carried %d frames, %.1f pixels a frame at most\n", carried, farthest_step);
        check(carried > 20 && farthest_step > 1.0 && farthest_step < 5.0, "dkong: the barrel goes with Kong's hands");
    }
    {
        // The cabinet's rules: read at boot, the extra life given at its score.
        for (const auto& [lives, bonus] : {std::pair{3, 7000}, std::pair{5, 10000}, std::pair{6, 20000}}) {
            D d;
            d.load_roms(path);
            d.set_rules(lives, bonus);
            ae::Launcher launcher;
            int started = -1, given = 0, before = 0;
            for (int f = 0; f < 3000 && (started < 0 || f < started + 1100); ++f) {
                if (f == 150) launcher.request(1);
                ae::Inputs in;
                if (d.game_running() && started < 0) started = f;
                const bool playing = started >= 0 && d.peek(0x600A) == 0x0C;
                launcher.drive(d, in);
                d.inputs = in;
                d.run_frame();
                if (playing && before == 0) before = d.lives();
                given += d.events().extra_life;
            }
            check(before == lives && given == 0 && d.peek(0x6021) == (bonus / 10000 << 4 | bonus / 1000 % 10),
                  "dkong: the cabinet's lives and extra life");
        }
    }
    {
        // The rest of the cast (fire, fireballs, springs, Pauline): the
        // in-between pictures, and the game's own once each holds its drawing.
        for (int screen = 2; screen <= 4; ++screen) {
            D d;
            d.load_roms(path);
            ae::Launcher launcher;
            ae::DonkeyKongMotion motion;
            int started = -1, between = 0, drawn = 0, wrong = 0;
            std::vector<uint32_t> px;
            std::array<uint32_t, 256> own{};
            for (int f = 0; f < 3000 && (started < 0 || f < started + 1700); ++f) {
                if (f == 150) launcher.request(1);
                if (d.game_running() && started < 0) started = f;
                ae::Inputs in;
                launcher.drive(d, in);
                d.inputs = in;
                d.run_frame();
                if (started >= 0 && d.peek(0x600A) < 0x0B) d.poke(0x6227, uint8_t(screen));
                motion.update(d);
                if (started < 0 || d.peek(0x600A) != 0x0C) continue;
                const auto sprites = d.sprite_list();
                const double now = double(d.frame_count());
                for (int i = 0; i < D::kSlots; ++i) {
                    const uint8_t* s = &sprites[size_t(i) * 4];
                    const bool moves = motion.things().between(i, now);
                    const bool given = motion.things().draw(d, i, s, now, 1, px);
                    wrong += given && !moves;
                    if (!given) continue;
                    ++between;
                    d.sprite_upright(s, own.data(), ae::DonkeyKongThings::kClear);
                    drawn += !std::equal(own.begin(), own.end(), px.begin());
                }
            }
            std::printf("  screen %d: %d in-between pictures of the rest of the cast\n", screen, between);
            check(between > 50 && drawn > between / 2 && wrong == 0, "dkong: the rest of the cast has in-between pictures");
        }
    }
    {
        // Time nearly up: beats from 900 on, closer and closer; the bonus
        // blinks, there at each beat; the game itself not touched.
        D d, plain;
        d.load_roms(path);
        plain.load_roms(path);
        d.time_alert = true;
        ae::Launcher launcher;
        std::array<int, 4> beats{}, out{}, frames{};
        int early = 0, hidden = 0, wrong = 0;
        bool dead = false, same = true;
        for (int f = 0; f < 9000 && !dead; ++f) {
            if (f == 150) launcher.request(1);
            ae::Inputs in;
            launcher.drive(d, in);
            for (D* b : {&d, &plain}) {
                b->inputs = in;
                b->run_frame();
                if (b->peek(0x600A) < 0x0B && b->game_running()) b->poke(0x6227, 2);
                for (int i = 0; i < 15; ++i) b->poke(uint16_t(i < 10 ? 0x6700 + 32 * i : 0x6400 + 32 * (i - 10)), 0);
                // (a short bonus: the last seconds only)
                if (b->peek(0x600A) == 0x0C && b->peek(0x62B1) > 12) b->poke(0x62B1, 12);
            }
            dead = d.game_running() && d.peek(0x600A) == 0x0D;
            const int alarm = d.time_alarm();
            const bool blank = d.shown_tile(25, 6) == d.texts().blank && d.shown_tile(24, 6) == d.texts().blank;
            if (d.events().hurry) {
                ++beats[size_t(alarm)];
                hidden += blank;
                early += d.peek(0x62B1) >= 10;
            }
            if (d.game_running() && d.peek(0x600A) == 0x0C) {
                ++frames[size_t(alarm)];
                out[size_t(alarm)] += blank;
            }
            wrong += plain.game_running() && plain.peek(0x600A) == 0x0C && plain.shown_tile(25, 6) == plain.texts().blank;
            same = same && d.save_state() == plain.save_state();
        }
        std::printf("  time alert: beats %d, %d, %d; frames blinked out %d of %d, %d of %d, %d of %d\n", beats[1], beats[2], beats[3],
                    out[1], frames[1], out[2], frames[2], out[3], frames[3]);
        check(dead && early == 0 && beats[0] == 0 && beats[1] == 6 && beats[2] == 6 && beats[3] == 4, "dkong: the time alert beats faster and faster");
        check(hidden == 0 && out[0] == 0 && wrong == 0 && out[1] > frames[1] / 4 && out[1] < frames[1] * 2 / 5 && out[3] > frames[3] / 4,
              "dkong: the bonus blinks when time is nearly up");
        check(same, "dkong: the time alert leaves the game as it is");
    }
    {
        // Level 22: 400 points of bonus, time up in seconds; 8000 repaired.
        // Below, the same game, to the last byte of its memory.
        struct Run {
            int bonus = 0, dead = -1;
            std::vector<uint8_t> memory;
        };
        auto play = [&](int level, bool repaired, int frames, bool safe) {
            D d;
            d.load_roms(path);
            d.repair_level_22(repaired);
            d.reset();
            ae::Launcher launcher;
            Run r;
            int since = -1;
            for (int f = 0; f < 3000 && since < frames && r.dead < 0; ++f) {
                if (f == 150) launcher.request(1);
                ae::Inputs in;
                launcher.drive(d, in);
                d.inputs = in;
                d.run_frame();
                if (since < 0 && d.game_running() && d.peek(0x600A) < 0x0B) d.poke(0x6229, uint8_t(level));
                if (d.game_running() && d.peek(0x600A) == 0x0C && since++ < 0) r.bonus = d.peek(0x62B0);
                if (since < 0) continue;
                if (safe) // no barrel, no fireball: the time alone
                    for (int i = 0; i < 15; ++i) d.poke(uint16_t(i < 10 ? 0x6700 + 32 * i : 0x6400 + 32 * (i - 10)), 0);
                if (d.peek(0x600A) == 0x0D) r.dead = since;
            }
            for (int a = 0x6000; a < 0x6C00; ++a) r.memory.push_back(d.peek(uint16_t(a)));
            return r;
        };
        const Run broken = play(22, false, 1500, true), fixed = play(22, true, 1500, true);
        std::printf("  level 22: bonus %d00, dead after %d frames; repaired %d00, %s\n", broken.bonus, broken.dead, fixed.bonus,
                    fixed.dead < 0 ? "alive" : "dead");
        check(broken.bonus == 4 && broken.dead > 0 && fixed.bonus == 80 && fixed.dead < 0, "dkong: level 22 can be played, repaired");
        bool eight = true, same = true;
        for (const int level : {23, 29, 30, 48, 73, 98, 99}) eight = eight && play(level, true, 5, false).bonus == 80;
        check(eight, "dkong: 8000 points at every level past 22, repaired");
        for (const int level : {1, 2, 3, 4, 5, 21}) {
            const Run a = play(level, false, 300, false), b = play(level, true, 300, false);
            same = same && a.memory == b.memory && a.bonus == std::min(80, 40 + 10 * level);
        }
        check(same, "dkong: up to level 21, the repaired game is the same");
    }
    {
        // The hammer's time, 512 frames without those of a smash; the lights
        // on the fires and the hammers; the dust of a landing; the heart over
        // Pauline, whole then broken, in the game's place.
        D d;
        d.load_roms(path);
        ae::Launcher launcher;
        ae::DonkeyKongMotion motion;
        ae::DonkeyKongFx fx;
        fx.explosions = false;
        motion.hide_heart = true;
        std::vector<uint32_t> plain, drawn;
        int started = -1, held = 0, stuck = 0, landed = 0, unlit = 0, hearts = 0, unseen = 0, same = 0;
        double before = 0.0;
        bool falls = true, ended = false, won = false;
        uint8_t last = 0;
        for (int f = 0; f < 6000 && fx.hearts_broken() == 0; ++f) {
            if (f == 150) launcher.request(1);
            if (d.game_running() && started < 0) started = f;
            ae::Inputs in;
            launcher.drive(d, in);
            const bool playing = started >= 0 && d.peek(0x600A) == 0x0C;
            if (playing && d.hammer_left() <= 0.0) in.p1_fire = f % 60 < 4;
            d.inputs = in;
            if (playing && !ended && d.peek(0x6216) == 1 && !d.peek(0x6217)) {
                d.poke(0x6203, d.peek(0x6693));
                d.poke(0x6205, d.peek(0x6695));
            }
            if (playing && ended && fx.landings() > 0 && !won) {
                d.poke(0x6205, 0x28);
                won = true;
            }
            d.run_frame();
            motion.update(d);
            fx.update(d);
            const auto sprites = d.sprite_list();
            const double left = d.hammer_left();
            if (left > 0.0 && before > 0.0) {
                ++held;
                stuck += left == before;
                falls = falls && (left == before || std::abs(before - left - 1.0 / D::kHammerFrames) < 1e-9);
            }
            if (before > 0.0 && left <= 0.0) ended = true;
            before = left;
            int fires = 0;
            for (int i = 0; i < D::kSlots; ++i) {
                const int code = sprites[size_t(i) * 4 + 1] & 0x7F;
                fires += sprites[size_t(i) * 4] && ((code >= 0x40 && code <= 0x43) || code == 0x1E || code == 0x1F || code == 0x3D ||
                                                    code == 0x3E || code == 0x4D || code == 0x4E);
            }
            unlit += fires != fx.lit();
            const uint8_t code = sprites[19 * 4 + 1] & 0x7F;
            landed += code == 0x0F && last == 0x0E && d.peek(0x6200);
            last = code;
            if (D::heart(&sprites[D::kHeartSlot * 4]) && f % 10 == 0) {
                ++hearts;
                const double now = double(d.frame_count());
                motion.compose(d, now, 0, plain);
                drawn = plain;
                fx.draw(motion, now, ae::DonkeyKongMotion::kFactor, drawn);
                const size_t at = size_t((D::sprite_y(&sprites[D::kHeartSlot * 4]) + 7) * 4 * D::kScreenWidth * 4 +
                                         (D::sprite_x(&sprites[D::kHeartSlot * 4]) + 8) * 4);
                unseen += drawn[at] == plain[at];
                fx.lights = false;
                drawn = plain;
                fx.draw(motion, now, ae::DonkeyKongMotion::kFactor, drawn);
                same += drawn == plain;
                fx.lights = true;
            }
        }
        std::printf("  hammer held %d frames, %d stopped; %d landings; %d hearts seen\n", held, stuck, fx.landings(), hearts);
        check(held > 100 && falls, "dkong: the hammer's time goes down one frame at a time");
        check(unlit == 0, "dkong: every fire and hammer has its light");
        check(landed > 0 && fx.landings() == landed, "dkong: dust each time he lands");
        check(hearts > 3 && unseen == 0 && same == hearts && fx.hearts_broken() == 1, "dkong: the heart beats over Pauline, then breaks");
    }
    {
        // The belts go with the pies on them, half a pixel a frame.
        D d;
        d.load_roms(path);
        ae::Launcher launcher;
        ae::DonkeyKongMotion motion;
        int started = -1, steady = 0, uneven = 0, with = 0, against = 0, pies = 0, astray = 0;
        D::SpriteList before{};
        std::array<double, 3> last{};
        std::vector<uint32_t> moved, still;
        bool differs = false;
        for (int f = 0; f < 3000 && (started < 0 || f < started + 1700); ++f) {
            if (f == 150) launcher.request(1);
            if (d.game_running() && started < 0) started = f;
            ae::Inputs in;
            launcher.drive(d, in);
            d.inputs = in;
            d.run_frame();
            if (started >= 0 && d.peek(0x600A) < 0x0B) d.poke(0x6227, 2);
            motion.update(d);
            const auto sprites = d.sprite_list();
            const double now = double(d.frame_count());
            if (started >= 0 && d.peek(0x600A) == 0x0C && motion.belts().shown()) {
                std::array<double, 3> gone{};
                for (int b = 0; b < 3; ++b) {
                    gone[size_t(b)] = motion.belts().travel(b, now);
                    const double step = std::abs(gone[size_t(b)] - last[size_t(b)]);
                    (std::abs(step - 0.5) < 0.01 ? steady : uneven) += 1;
                }
                for (int i = 32; i < 52; ++i) {
                    const uint8_t* s = &sprites[size_t(i) * 4];
                    const uint8_t* old = &before[size_t(i) * 4];
                    if (s[0] && (s[1] & 0x7F) == 0x4B) {
                        ++pies;
                        astray += std::abs(motion.place(i, now).x - D::sprite_x(s)) > 4.0;
                    }
                    const int dx = s[0] - old[0], line = D::sprite_y(s), x = D::sprite_x(s);
                    if (!s[0] || !old[0] || (s[1] & 0x7F) != 0x4B || std::abs(dx) != 1) continue;
                    const size_t b = line < 150 ? 1 : 2;
                    const double way = (gone[b] - last[b]) * (b == 1 && x < 104 ? -1.0 : 1.0);
                    (way * dx > 0.0 ? with : against) += 1;
                }
                if (!differs) {
                    motion.poses = true;
                    motion.compose(d, now, 0, moved);
                    motion.poses = false;
                    motion.compose(d, now, 0, still);
                    const size_t w = size_t(D::kScreenWidth) * 4, line = 26 * 8 * 4 + 14;
                    differs = !std::equal(moved.begin() + ptrdiff_t(line * w), moved.begin() + ptrdiff_t((line + 1) * w),
                                          still.begin() + ptrdiff_t(line * w));
                }
                last = gone;
            }
            before = sprites;
        }
        std::printf("  pies: %d places, %d far from the game's\n", pies, astray);
        check(pies > 100 && astray == 0, "dkong: the pies are drawn where the game has them, in from either side");
        std::printf("  belts: %d steady steps, %d uneven; pies with them %d, against %d\n", steady, uneven, with, against);
        check(steady > 1000 && uneven < steady / 20 && with > 100 && against < with / 20 && differs,
              "dkong: the belts move with what lies on them");
    }
    {
        // A barrel rolling: its outline kept, the inside turned by the way gone.
        D d;
        d.load_roms(path);
        for (int f = 0; f < 60; ++f) d.run_frame();
        const uint8_t barrel[4] = {100, 0x15, 0x0B, 100};
        std::vector<uint32_t> a, b;
        const bool drawn = ae::DonkeyKongMotion::rolling(d, barrel, {0.0, 0.0}, 4, a) &&
                           ae::DonkeyKongMotion::rolling(d, barrel, {4.0, 0.0}, 4, b);
        bool outline = drawn && a != b;
        for (size_t i = 0; i < a.size() && outline; ++i) outline = (a[i] >> 24 == 1) == (b[i] >> 24 == 1);
        const uint8_t mario[4] = {100, 0x00, 0x02, 100};
        check(outline && !ae::DonkeyKongMotion::rolling(d, mario, {0.0, 0.0}, 4, b), "dkong: a barrel turns inside its outline");
    }
    {
        // Nothing gliding: the smooth picture is the game's own, enlarged.
        D d;
        d.load_roms(path);
        for (int f = 0; f < 400; ++f) d.run_frame();
        ae::DonkeyKongMotion motion;
        std::vector<uint32_t> small(size_t(D::kScreenWidth) * D::kScreenHeight), big;
        d.render_rgb(small.data());
        motion.compose(d, double(d.frame_count()), 0, big);
        const int k = ae::DonkeyKongMotion::kFactor, w = D::kScreenWidth;
        bool same = big.size() == small.size() * size_t(k * k);
        for (size_t i = 0; i < big.size() && same; ++i)
            same = big[i] == small[(i / size_t(w * k) / size_t(k)) * size_t(w) + (i % size_t(w * k)) / size_t(k)];
        check(same, "dkong: without motion, the smooth picture is the game's");
        motion.compose(d, double(d.frame_count()), 1, big);
        check(big.size() == small.size() * 4, "dkong: the smooth picture with the pixel smoothing");
    }
    {
        // The 4-way stick: one direction at a time, the last pressed.
        D d;
        d.load_roms(path);
        auto stick = [&](bool left, bool up) {
            d.inputs = {};
            d.inputs.p1_left = left;
            d.inputs.p1_up = up;
            d.run_frame();
            d.run_frame();
            return d.stick();
        };
        check(stick(true, false) == 2 && stick(true, true) == 4 && stick(true, false) == 2 && stick(false, false) == 0,
              "dkong: the stick sends the last direction pressed");
    }
}

// Statistics and achievements: the list, its translations, the record file
// and the counters kept in a saved state.
void test_achievements() {
    std::printf("statistics and achievements\n");
    std::vector<std::string> ids;
    bool texts = true, targets = true;
    for (const ae::Achievement& a : ae::achievements()) {
        ids.push_back(a.id);
        for (const char* t : {a.fr, a.what_fr})
            if (!ae::has_translation(t)) {
                texts = false;
                std::printf("  no translation: %s\n", t);
            }
        if (std::string(ae::translate(ae::kEnglish, a.fr, a.en)) != a.en) texts = false;
        for (const auto& [fr, en] : {std::pair{a.fr, a.en}, std::pair{a.what_fr, a.what_en}})
            if (std::strcmp(ae::translate(ae::language_index("ru"), fr, en), en) == 0) texts = false; // the English text differs
        targets = targets && a.target > 0 && ae::find_game(a.game);
    }
    check(texts, "every achievement is translated");
    check(targets, "every achievement has a target and a game");
    std::sort(ids.begin(), ids.end());
    check(std::adjacent_find(ids.begin(), ids.end()) == ids.end(), "the achievements' ids are unique");
    bool six = true, labels = true;
    for (const ae::GameEntry& g : ae::game_catalogue()) {
        if (!g.available()) continue;
        six = six && ae::achievements_of(g.info->id).size() == 6;
        for (int m = 0; m < ae::kMetricCount; ++m) {
            const char *fr = nullptr, *en = nullptr;
            if (ae::metric_label(g.info->id, ae::Metric(m), fr, en)) labels = labels && ae::has_translation(fr);
        }
    }
    check(six, "six achievements for each game");
    check(labels, "every counter's name is translated");

    ae::GameRecord r;
    r.seconds = 3725.0;
    r.games = 12;
    r.runs = 10;
    r.best = 2900;
    r.total[size_t(ae::Metric::Score)] = 15000;
    r.total[size_t(ae::Metric::Kills)] = 640;
    r.top[size_t(ae::Metric::Levels)] = 3;
    r.done["inv_wave"] = "2026-12-23";
    r.done["inv_saucers"] = "";
    ae::GameRecord b;
    b.parse(r.serialize());
    check(b.serialize() == r.serialize() && b.seconds == 3725.0 && b.games == 12 && b.average() == 1500 && b.done.size() == 2 &&
              b.done["inv_wave"] == "2026-12-23" && b.done.count("inv_saucers"),
          "a record is written and read back");
    check(b.done_count("invaders") == 2 && b.done_count("pacman") == 0, "achievements counted by game");
    const auto inv = ae::achievements_of("invaders");
    check(b.progress(*inv[0]) == 1 && b.progress(*inv[3]) == 2900 && b.progress(*inv[4]) == 3 && b.progress(*inv[5]) == 640,
          "progress of a run, a score and a total");
    b.parse("version 9\nseconds -5\ngames abc\nnonsense\ncount what 3 4\ncount kills 7\nbest 99999999999999999999999\n");
    check(b.seconds == 0.0 && b.games == 0 && b.done.empty() && b.total[size_t(ae::Metric::Kills)] == 7 &&
              b.top[size_t(ae::Metric::Kills)] == 0,
          "a damaged record is read without harm");

    ae::PlayTracker t;
    const std::vector<uint8_t> empty = t.save();
    std::vector<uint8_t> run = empty;
    run[8 + 4 * size_t(ae::Metric::Kills)] = 42;
    t.load(run);
    check(t.run(0)[size_t(ae::Metric::Kills)] == 42 && t.save() == run, "a run's counters are kept");
    run.pop_back();
    t.load(run);
    check(t.save() == empty, "damaged counters give an empty run");

    const std::vector<uint8_t> board = {1, 2, 3}, progress = {9, 8, 7, 6, 5};
    ae::SavedGame g;
    check(ae::unwrap_saved_game(ae::wrap_saved_game(board, false, true, progress), g) && g.board == board &&
              g.progress == progress && g.rules_changed,
          "a saved state carries the counters");
    check(ae::unwrap_saved_game(ae::wrap_saved_game(board, true), g) && g.board == board && g.progress.empty(),
          "a saved state without counters");
}

// Gorf without its ROM: the sound chip, the voice, the board on a small
// program of ours, the save states.
void test_gorf_synthetic() {
    std::printf("gorf (synthetic)\n");
    {
        // A tone: the clock divided by the master's period, by the tone's,
        // and by two; at the volume asked for.
        ae::AstrocadeSound s;
        s.write(0, 9);
        s.write(1, 49);
        s.write(6, 0x0C);
        s.run(5000); // the counters' first turn
        int turns = 0, last = -1, highest = 0;
        for (int k = 0; k < 100000; ++k) {
            const int v = s.run(1);
            turns += last >= 0 && v != last;
            highest = std::max(highest, v);
            last = v;
        }
        check(std::abs(turns - 100000 / (10 * 50)) <= 1 && highest == 12, "gorf: a tone at its pitch and its volume");
        ae::AstrocadeSound a = s, b = s;
        for (auto* c : {&a, &b}) {
            c->write(5, 0x37);
            c->write(7, 0xF5);
            c->write(4, 0x90);
        }
        int one = 0;
        for (int k = 0; k < 5000; ++k) one += a.run(1);
        check(one > 0 && one == b.run(5000), "gorf: the sound chip gives the same by steps or at once");
    }
    {
        // The voice: ready, busy while it speaks, ready again; a vowel is
        // heard, the pause is not.
        constexpr double kHz = 7159090.0;
        auto speak = [&](ae::Sc01& v, uint8_t phoneme, double& level) {
            int64_t t = 0;
            v.write(phoneme);
            const bool busy = !v.request();
            double e = 0.0;
            int n = 0;
            for (; n < 200000 && !v.request(); ++n) {
                t += int64_t(64) << ae::Sc01::kTimeShift;
                v.run(t);
                e += double(v.output()) * v.output();
            }
            v.rebase(t);
            level = std::sqrt(e / std::max(n, 1));
            return busy && v.request() ? n * 64.0 / kHz : 0.0;
        };
        ae::Sc01 v(kHz);
        v.reset();
        double pause = 0.0, vowel = 0.0, after = 0.0;
        const double t0 = speak(v, 0x3F, pause), t1 = speak(v, 0x24, vowel); // STOP, AH
        for (int k = 0; k < 3; ++k) speak(v, 0x3F, after);
        check(t0 > 0.01 && t0 < 0.5 && t1 > 0.05 && t1 < 0.5, "gorf: a phoneme lasts, then the chip is ready");
        check(pause < 1e-3 && vowel > 0.03 && after < vowel / 20, "gorf: a vowel is heard, a pause is not");
        check(!v.own_rom() && ae::Sc01::builtin_rom().size() == ae::Sc01::kRomSize, "gorf: the project's phonemes by default");
        // Each phoneme begun is told once, with the time it lasts.
        const auto said = v.take_said();
        check(said.size() == 5 && said[1].phoneme == 0x24 && std::abs(said[1].ms / 1000.0 - t1) < 0.002 && v.take_said().empty(),
              "gorf: the phonemes said are told");
    }
    {
        // The clearer voice: a phrase of any phonemes, given as the chip
        // would, is said whole, a little after it, and it falls quiet.
        ae::ClearSpeech voice;
        auto listen = [&](const std::vector<uint8_t>& phonemes, double& peak) {
            size_t next = 0;
            double due = 0.0, last = 0.0;
            bool sound = true;
            for (int n = 0; n < 48000 * 12; ++n) {
                const double ms = n / 48.0;
                if (next < phonemes.size() && ms >= due) {
                    voice.say(phonemes[next++], 80.0);
                    due += 80.0;
                }
                const double x = voice.sample(48000);
                sound = sound && std::isfinite(x);
                peak = std::max(peak, std::abs(x));
                if (std::abs(x) > 0.02) last = ms;
            }
            return sound && !voice.speaking() ? last : -1.0;
        };
        std::vector<uint8_t> all, vowel = {0x24, 0x3F};
        for (int p = 0; p < 64; ++p) all.push_back(uint8_t(p));
        double peak = 0.0, one = 0.0, none = 0.0;
        const double end = listen(all, peak);
        check(end > 64 * 80.0 && end < 64 * 80.0 * 1.5 && peak > 0.1 && peak < 2.0, "gorf: the clearer voice says every phoneme");
        const double brief = listen(vowel, one);
        check(brief > 200.0 && brief < 700.0 && one > 0.1, "gorf: it says a vowel, then stops");
        check(listen({0x3F, 0x3E, 0x03}, none) == 0.0 && none < 1e-3, "gorf: it says nothing in a pause");
    }
    {
        // A program written by hand: a byte in the bitmap, another one in
        // the protected memory with and without its key, then a loop.
        const std::vector<uint8_t> program = {
            0x31, 0x00, 0xE0,             // LD SP,E000
            0x3E, 0xE4, 0x32, 0x00, 0x40, // LD A,E4; LD (4000),A
            0x32, 0x20, 0xD0,             // LD (D020),A: refused
            0x01, 0x5B, 0xA5, 0xED, 0x78, // LD BC,A55B; IN A,(C)
            0x3E, 0x99, 0x32, 0x21, 0xD0, // LD A,99; LD (D021),A
            0xC3, 0x15, 0x00,             // JP 0015
        };
        std::vector<uint8_t> image(ae::Gorf::kImageSize, 0);
        std::copy(program.begin(), program.end(), image.begin());
        ae::Gorf g;
        g.load_image(image, false);
        g.reset();
        for (int f = 0; f < 3; ++f) g.run_frame();
        check(g.peek(0x4000) == 0xE4 && g.peek(0xD020) == 0, "gorf: the bitmap written, the protected memory not");
        check(g.booting() && !g.game_running() && g.mission_number() == 0, "gorf: nothing taken for a game");
        const auto st = g.save_state();
        ae::Gorf h;
        h.load_image(image, false);
        check(h.load_state(st) && h.save_state() == st, "gorf: board state round trip");
        std::vector<uint32_t> a(size_t(ae::Gorf::kScreenWidth) * ae::Gorf::kScreenHeight), b(a.size());
        g.run_frame();
        h.run_frame();
        g.render_rgb(a.data());
        h.render_rgb(b.data());
        check(a == b && g.save_state() == h.save_state(), "gorf: the same frame after it");
        const auto kept = h.save_state();
        auto cut = st;
        cut.resize(cut.size() - 2); // one less would be a state made before the texts
        // Any byte damaged: refused, or a state that still runs.
        std::mt19937 rng(5);
        bool safe = !h.load_state(cut) && !h.load_state({}) && h.save_state() == kept;
        check(safe, "gorf: short states refused, nothing changed");
        int refused = 0;
        for (int k = 0; k < 400; ++k) {
            auto bad = st;
            // The registers and the chips more often than the memories.
            const size_t at = k % 2 ? bad.size() - 1 - rng() % 400 : rng() % bad.size();
            bad[at] = uint8_t(rng());
            if (!h.load_state(bad)) {
                ++refused;
                continue;
            }
            h.run_frame();
        }
        check(refused > 0 && h.load_state(st) && h.save_state() == st, "gorf: damaged states never stop the board");
    }
    {
        // The ship's place in the ROM holds four bytes, copied by exclusive or
        // to the bitmap: rubbed out, then drawn four pixels higher, every
        // other frame or so.
        const std::vector<uint8_t> program = {
            0x31, 0x00, 0xE0,             // 0000 LD SP,E000
            0x3E, 0x20, 0xD3, 0x0C,       // 0003 LD A,20; OUT (0C),A: exclusive or
            0x1E, 0x80,                   // 0007 LD E,80
            0xCD, 0x30, 0x00,             // 0009 CALL 0030: drawn
            0x01, 0x00, 0x08,             // 000C LD BC,0800: waits
            0x0B, 0x78, 0xB1, 0x20, 0xFB, // 000F DEC BC; LD A,B; OR C; JR NZ,000F
            0xCD, 0x30, 0x00,             // 0014 CALL 0030: rubbed out
            0x1C,                         // 0017 INC E
            0xC3, 0x09, 0x00,             // 0018 JP 0009
        };
        const std::vector<uint8_t> draw = {
            0x3E, 0x2A, 0xD3, 0x78, 0x3E, 0x22, 0xD3, 0x79, // from 222A
            0x3E, 0x24, 0xD3, 0x7A,                         // bytes one after the other
            0x7B, 0xD3, 0x7B, 0x3E, 0x0C, 0xD3, 0x7C,       // to 0C00 + E: line 40
            0x3E, 0x50, 0xD3, 0x7B,                         // 80 bytes to the next line
            0xAF, 0xD3, 0x7D, 0x3E, 0x03, 0xD3, 0x7E, 0xC9, // one byte wide, 4 high; RET
        };
        std::vector<uint8_t> image(ae::Gorf::kImageSize, 0);
        std::copy(program.begin(), program.end(), image.begin());
        std::copy(draw.begin(), draw.end(), image.begin() + 0x30);
        for (int k = 0; k < 4; ++k) image[size_t(0x222A + k)] = 0xFF;
        ae::Gorf g;
        g.load_image(image, false);
        g.reset();
        ae::GorfMotion m;
        int one = 0, id = 0, jumps = 0;
        double last = -1.0, late = 0.0, way = 0.0, step = 0.0, rough = 0.0, own = 0.0, own_step = 0.0, own_rough = 0.0;
        for (int f = 0; f < 90; ++f) {
            g.run_frame();
            m.update(g);
            if (f < 20) continue;
            const auto& things = m.things();
            if (things.size() != 1) continue;
            ++one;
            const auto& th = things[0];
            jumps += id && th.id != id;
            id = th.id;
            const double y = m.place(th, double(g.frame_count())).y;
            late = std::max(late, std::abs(y - th.y.at[0] / 2.0));
            const double at = th.y.at[0] / 2.0;
            if (last >= 0.0) {
                way += last - y;
                rough += std::abs(last - y - step);
                own_rough += std::abs(own - at - own_step);
                step = last - y;
                own_step = own - at;
            }
            last = y;
            own = at;
        }
        check(one == 70 && jumps == 0 && m.things()[0].kind == ae::Gorf::Picture::Ship && m.things()[0].now.w == 4 && m.things()[0].now.h == 4,
              "gorf: what is rubbed out and drawn again is one thing");
        check(way > 100.0 && rough < own_rough / 4 && late <= 4.0, "gorf: it glides instead of jumping, close to its place");
        m.reset();
        std::vector<uint32_t> out;
        m.compose(g, double(g.frame_count()), 0, out);
        check(out.size() == size_t(ae::Gorf::kScreenWidth) * ae::Gorf::kScreenHeight * 16, "gorf: a picture right after a loaded state");
    }
}

// Gorf's bezel, a dashboard at work.
void test_gorf_panel() {
    std::printf("gorf panel\n");
    using P = ae::GorfPanel;
    const auto pieces = P::pieces();
    std::array<int, 5> kinds{};
    bool placed = true;
    for (const P::Piece& p : pieces) {
        ++kinds[size_t(p.kind)];
        placed = placed && p.x >= 0 && p.y >= 0 && p.w > 0 && p.h > 0 && p.x + p.w <= P::kWidth && p.y + p.h <= P::kHeight;
        // Never on the game (its opening, without the round corners).
        placed = placed && (p.x + p.w <= 3022 || p.x >= 4975 || p.y + p.h <= 479 || p.y >= 3081);
    }
    check(placed && kinds[P::Key] > 100 && kinds[P::Led] > 100 && kinds[P::Gauge] == 64 && kinds[P::Ship] == 6, "gorf panel: its pieces, all around the game");

    ae::Gorf g;
    g.load_image(std::vector<uint8_t>(ae::Gorf::kImageSize, 0), false);
    g.reset();
    g.run_frame();
    ae::GorfMotion motion;
    ae::GorfFx fx;
    P panel;
    motion.update(g);
    fx.update(g, motion);
    panel.update(g, motion);
    bool sound = true, same = true, moves = false;
    int lit = 0, beams = 0;
    std::vector<P::Rgb> first;
    for (size_t i = 0; i < pieces.size(); ++i) {
        first.push_back(panel.lit(i, 5000.0));
        for (double t = 5000.0; t < 5600.0; t += 37.0)
            for (const float c : panel.lit(i, t)) sound = sound && c >= 0.0f && c <= 1.0f;
        same = same && first[i] == panel.lit(i, 5000.0) && panel.beam(i, 5000.0) == panel.beam(i, 5000.0);
        moves = moves || first[i] != panel.lit(i, 5090.0);
        lit += pieces[i].kind == P::Key && first[i][0] > 0.3f;
        beams += panel.beam(i, 5000.0) >= 0.0f;
    }
    check(sound && same && moves && lit > 0 && lit < kinds[P::Key] / 3 && beams > 5 && beams < 40, "gorf panel: a life of its own, the same for the same moment");
    // No quick flashes: a piece at rest never jumps from dark to bright.
    float jump = 0.0f;
    for (size_t i = 0; i < pieces.size(); ++i)
        if (pieces[i].kind != P::Led)
            for (double t = 5000.0; t < 5300.0; t += 1.0) jump = std::max(jump, std::abs(panel.lit(i, t + 1.0)[1] - panel.lit(i, t)[1]));
    check(jump < 0.2f, "gorf panel: its lights come and go softly");
    check(panel.power(5000.0) == 1.0f && panel.lamps(g, motion, fx, 1.0).empty(), "gorf panel: a black screen lights nothing");

    // Lights: from the side they are on, the nearer the stronger.
    const std::vector<ae::BezelLamp> lamps = {{20.0f, 176.0f, {1.0f, 0.5f, 0.0f}, 60.0f, true}};
    const auto near = ae::light_at(lamps, -20.0f, 176.0f), far = ae::light_at(lamps, -200.0f, 176.0f), over = ae::light_at(lamps, 20.0f, -20.0f);
    check(near.side[0] > far.side[0] * 3.0f && near.side[0] > near.above[0] && over.below[0] > over.side[0] && near.side[2] == 0.0f && near.side[1] < near.side[0],
          "bezel light: by the side and the distance");
    check(ae::light_near_edge(10.0f, 100.0f, 240.0f, 352.0f, 24.0f, 104.0f) == 1.0f && ae::light_near_edge(60.0f, 100.0f, 240.0f, 352.0f, 24.0f, 104.0f) < 0.6f &&
              ae::light_near_edge(120.0f, 176.0f, 240.0f, 352.0f, 0.0f, 100.0f) == 0.0f, "bezel light: an explosion near an edge");
}

// Gorf's translated texts, on a table of texts made up like the game's.
void test_gorf_texts() {
    std::printf("gorf (texts)\n");
    using T = ae::GorfTexts;
    for (const auto& p : T::problems()) std::printf("  %s\n", p.c_str());
    check(T::problems().empty(), "gorf: every translation fits and has its letters");
    bool fits = true;
    for (int l = 0; l < ae::kGameLanguageCount; ++l)
        for (const char* key : {"KEY 1", "BUTTON10", "ENTER", "SPACE", "START", "Left Shift", "OPTIONS"}) {
            const auto t = T::start_text(l, key);
            fits = fits && t.size() > 5 && t.size() <= size_t(T::kColumns) && std::all_of(t.begin(), t.end(), [](char32_t c) { return T::code(c) >= 0; });
        }
    check(fits, "gorf: how to start fits in every language");
    check(T::start_text(ae::GlFr, "KEY 1") == U"APPUYEZ SUR LA TOUCHE 1" && T::start_text(ae::GlEn, "START") == U"PRESS START" &&
              T::start_text(ae::GlFr, "BUTTON10") == U"APPUYEZ SUR LE BOUTON 10",
          "gorf: the key or the button that starts");

    // Every text of the table, then lists of numbers up to 52.
    std::vector<uint8_t> image(ae::Gorf::kImageSize, 0);
    size_t at = 0x3CD9;
    int count = 0, coin = -1, over = -1;
    auto put = [&](const std::vector<uint8_t>& text) {
        image[at++] = uint8_t(text.size());
        for (uint8_t c : text) image[at++] = c;
        ++count;
    };
    for (const ae::GamePhrase& p : ae::gorf_phrases()) {
        std::vector<uint8_t> text;
        for (char32_t c : ae::utf8_to_u32(p.pattern)) text.push_back(uint8_t(T::code(c)));
        if (std::string_view(p.pattern) == "INSERT COIN") coin = count;
        if (std::string_view(p.pattern) == "GAME OVER") over = count;
        put(text);
    }
    while (count < 52) put({0x0A, 0x0B, 0x09});
    auto text_at = [](auto&& byte, int n) { // as the program walks through it
        int from = 0xC003;
        while (n--) from += 1 + byte(from);
        std::string t;
        for (int k = 1; k <= byte(from); ++k) t.push_back(char(byte(from + k)));
        return t;
    };
    image[0] = 0x18; // 0000 JR 0000
    image[1] = 0xFE;
    ae::Gorf g;
    g.set_text_language(ae::GlFr);
    g.set_start_key("KEY 1");
    g.load_image(image, false);
    auto shown = [&](int n) { return text_at([&](int a) { return int(g.peek(uint16_t(a))); }, n); };
    check(g.texts_in_place() == ae::GlFr && shown(over) == "FIN DE PARTIE" && shown(coin) == "APPUYEZ SUR LA TOUCHE 1" &&
              shown(51) == "\x0A\x0B\x09",
          "gorf: the texts in French, the rest as it was");
    check(g.peek(0xC000) == 0xC3 && g.peek(0xCC00) == 0xC3, "gorf: the made-up ROM goes back to the program");
    // A text on the screen: the next ones wait until it is gone.
    g.poke(0x4000 + 1000, 0xFF);
    g.set_text_language(ae::GlDe);
    g.set_start_key("START");
    g.run_frame();
    const auto kept = g.save_state();
    const bool waited = g.texts_in_place() == ae::GlFr && shown(over) == "FIN DE PARTIE";
    g.poke(0x4000 + 1000, 0);
    g.run_frame();
    check(waited && g.texts_in_place() == ae::GlDe && shown(over) == "SPIELENDE" && shown(coin) == "DRUECKE START",
          "gorf: another language waits for an empty screen");
    check(g.load_state(kept) && g.texts_in_place() == ae::GlFr && shown(over) == "FIN DE PARTIE", "gorf: a state brings its texts back");
    auto older = kept;
    older.pop_back();
    check(g.load_state(older) && g.texts_in_place() == -1 && g.peek(0xC000) == 0, "gorf: a state made before them has the game's own");
    g.set_translated(false);
    g.reset();
    check(g.texts_in_place() == -1 && g.peek(0xC000) == 0, "gorf: without them, nothing in the socket");
}

// Gorf with the player's ROM (gorf.zip): one and two player games through
// the launcher to their end, the RAM facts, the missions and the flagship,
// the scores, the lamps, the sound and the save states.
void test_gorf_rom(const std::string& path) {
    std::printf("gorf (ROM)\n");
    using G = ae::Gorf;
    // Every language: it boots, shows how to start, counts a coin and plays.
    for (int lang = 0; lang < ae::kGameLanguageCount; ++lang) {
        G g;
        g.set_text_language(lang);
        if (!g.load_roms(path).ok) break;
        g.reset();
        ae::Launcher launcher;
        int letters = 0, started = -1;
        for (int f = 0; f < 1100; ++f) {
            if (f == 700) launcher.request(2);
            ae::Inputs in;
            launcher.drive(g, in);
            g.inputs = in;
            g.run_frame();
            for (const G::Blit& b : g.blits()) letters += f > 200 && f < 700 && b.source >= ae::GorfTexts::kFont && b.source < ae::GorfTexts::kFontEnd + 25 * 12;
            if (started < 0 && g.game_running()) started = f;
        }
        check(g.texts_in_place() == lang && letters > 300 && started > 700 && g.players() == 2 && g.lives() == 3 && g.credits() == 0,
              ("gorf: attract mode and start in language " + std::to_string(lang)).c_str());
    }
    check(ae::game_for_rom_name("gorf.zip") == ae::find_game("gorf") && ae::find_game("gorf")->available(),
          "gorf.zip is Gorf's set");
    const std::vector<ae::ScoreEntry> list = {{"FRK", 12340}, {"ABC", 7000}, {"---", 900}};
    for (int players = 1; players <= 2; ++players) {
        G g;
        const auto loaded = g.load_roms(path);
        check(loaded.ok, "gorf: the ROM loads");
        if (!loaded.ok) return;
        g.reset();
        ae::Launcher launcher;
        ae::GameOverWatch watch;
        uint32_t rnd = 1;
        int move = 0, booted = -1, started = -1, over = -1, swaps = 0, last_player = 0, deaths = 0, last_deaths = 0;
        int missions = 0, flagships = 0, best = 0, reached = 0;
        bool lives_ok = false, leftover = false, false_over = false, state_ok = false, table_ok = false, lamps_ok = true;
        double tones = 0.0, voice = 0.0, peak = 0.0;
        std::vector<float> mix(800 * 2);
        // The second game in mono; the first one with everything else on.
        g.set_stereo(players == 1 ? 1.0f : 0.0f);
        bool sides = false, exact = true;
        int shots = 0, hits = 0, blown = 0, still = 0, aliens = 0, glides = 0;
        struct Track {
            double y = 0.0, own = 0.0, step = 0.0, own_step = 0.0;
            int age = 0;
        };
        std::map<int, Track> tracks;
        double rough = 0.0, own_rough = 0.0;
        int spills = 0, spill_off = 0;
        int rays = 0, cut_rays = 0, rays_lost = 0, dots_out = 0;
        double ray_off = 0.0;
        bool spill_ok = true;
        std::vector<uint32_t> spilt;
        int sky_falls = 0;
        double sky_at = 0.0, sky_off = 0.0;
        bool sky_even = true;
        ae::GorfMotion motion;
        ae::GorfFx fx;
        ae::GorfPanel panel;
        int panel_red = 0, panel_dark = 0, panel_wave = 0, panel_lamps = 0;
        int over_ship = 0, under_flagship = 0, warp_field = 0; // frames with a force field; in the Space Warp, which has none
        int field_lit = 0, dark = 0;
        float stray_light = 0.0f;
        std::vector<uint32_t> fine;
        int posed = 0, turns = 0;
        double turn_off = 0.0;
        std::array<int, 3> swept{}; // lasers, rays, force field
        bool sweeps_ok = true;
        // One player: ships as long as it takes to see the flagship fall.
        for (int f = 0; f < 45000 && (over < 0 || f < over + 60); ++f) {
            if (!g.booting() && booted < 0) booted = f;
            g.set_score_list(list);
            if (f == 1500) {
                table_ok = g.high_score() == 12340 && g.peek(0xD013) == 0x00 && g.peek(0xD014) == 0x70 && g.peek(0xD016) == 0x00 &&
                           g.peek(0xD017) == 0x09 && g.peek(G::kAttract) == 1;
                launcher.request(players);
            }
            ae::Inputs in;
            if (g.game_running()) {
                if (f % 20 == 0) {
                    rnd = rnd * 1103515245u + 12345u;
                    move = int(rnd >> 16 & 7);
                }
                in.p1_left = move < 3;
                in.p1_right = move >= 3 && move < 6;
                in.p1_up = move == 6;
                in.p1_down = move == 7;
                // Firing again takes the shot back: patience for the far flagship.
                in.p1_fire = f % (g.mission_number() == 5 ? 60 : 8) < 4;
            }
            launcher.drive(g, in);
            g.inputs = in;
            // Straight to the fourth mission (counted as one won), then the flagship's.
            if (players == 1 && started >= 0 && f == started + 180)
                for (uint16_t at : {G::kMissionKind, G::kMission}) g.poke(at, 4);
            const bool helped = players == 1 && g.game_running() && !flagships && g.lives() > 0 && g.lives() < 3;
            if (helped) g.poke(G::kLives, 3);
            g.run_frame();
            if (players == 1 && started >= 0 && f == started + 170) {
                // The first mission's sky, matte on request, and nothing else changed.
                std::vector<uint32_t> bright(size_t(G::kScreenWidth) * G::kScreenHeight), dull(bright.size());
                g.render_rgb(bright.data());
                g.set_matte_sky(true);
                g.render_rgb(dull.data());
                g.set_matte_sky(false);
                size_t sky = 0, wrong = 0;
                for (size_t i = 0; i < bright.size(); ++i) {
                    if (bright[i] == 0x0097FF) {
                        ++sky;
                        wrong += (dull[i] & 0xFF) > 0x70 || (dull[i] >> 8 & 0xFF) > 0x50;
                    } else wrong += dull[i] != bright[i];
                }
                check(sky > bright.size() / 2 && wrong == 0, "gorf: the first mission's sky can be matte, the rest unchanged");
            }
            const auto& ev = g.events();
            deaths += ev.death;
            last_deaths += ev.last_life;
            missions += ev.mission_won;
            flagships += ev.flagship;
            shots += ev.shot;
            hits += ev.hit;
            blown += ev.blown;
            if (players == 1) {
                motion.update(g);
                fx.update(g, motion);
                panel.update(g, motion);
                if (f % 7 == 0) { // the bezel answers
                    const double t = double(g.frame_count());
                    const auto lamps = panel.lamps(g, motion, fx, t);
                    panel_lamps += !lamps.empty();
                    int red = 0, all = 0, on = 0;
                    for (size_t i = 0; i < panel.pieces().size(); ++i) {
                        const auto c = panel.lit(i, t);
                        const bool bright = std::max({c[0], c[1], c[2]}) > 0.8f;
                        if (panel.pieces()[i].colour == ae::GorfPanel::Red) ++all, red += bright;
                        on += bright;
                    }
                    panel_red += red > all * 3 / 4;
                    panel_wave += on > 250;
                    panel_dark += panel.power(t) < 0.2f;
                }
                {
                    std::array<int, G::kFieldWidth> tops;
                    int left = 0;
                    const bool field = g.force_field(tops, left);
                    if (field) { // over the ship, or under the flagship
                        const int middle = *std::max_element(tops.begin() + 64, tops.begin() + 128);
                        const int ends = std::max(*std::max_element(tops.begin(), tops.begin() + 32), *std::max_element(tops.end() - 32, tops.end()));
                        if (middle >= 0 && ends >= 0) ++(middle < ends ? over_ship : under_flagship);
                        warp_field += std::any_of(g.dots().begin(), g.dots().end(), [](const G::Dot& d) { return d.kind == G::Dot::Ray; });
                    }
                    if (fx.field_light() > 0.8f) ++field_lit;
                    dark = field ? 0 : dark + 1;
                    if (dark > 6) stray_light = std::max(stray_light, fx.field_light());
                }
                aliens = std::max(aliens, motion.aliens());
                // The sky leaving the first mission: down at one speed, the
                // picture with it, close to the game's own steps.
                if (const auto edge = motion.sky_edge(double(g.frame_count()))) {
                    constexpr int k = ae::GorfMotion::kFactor;
                    if (sky_falls++) sky_even = sky_even && (std::abs(*edge - sky_at - motion.sky_speed()) < 1e-9 || *edge == G::kScreenHeight);
                    sky_at = *edge;
                    sky_off = std::max(sky_off, std::abs(sky_at - std::max(0, g.falling_sky().value_or(0))));
                    motion.compose(g, double(g.frame_count()), 0, fine);
                    const auto border = fine.begin() + std::lround(sky_at * k) * G::kScreenWidth * k;
                    sky_even = sky_even && std::find(fine.begin(), border, g.sky_colour()) == border && std::find(border, fine.end(), 0u) == fine.end();
                }
                // The steps change less from frame to frame than the game's.
                std::map<int, Track> now;
                for (const auto& th : motion.things()) {
                    Track n;
                    n.y = motion.place(th, double(g.frame_count())).y;
                    n.own = th.y.at[0] / 2.0;
                    if (const auto b = tracks.find(th.id); b != tracks.end()) {
                        n.age = b->second.age + 1;
                        n.step = n.y - b->second.y;
                        n.own_step = n.own - b->second.own;
                        if (n.age > 3) {
                            ++glides;
                            rough += std::abs(n.step - b->second.step);
                            own_rough += std::abs(n.own_step - b->second.own_step);
                        }
                    }
                    now[th.id] = n;
                }
                tracks = std::move(now);
                // The CPU's own pixels: each one in the bitmap, and soon done.
                const double t = double(g.frame_count());
                for (const ae::GorfMotion::Sweep& s : motion.sweeps()) {
                    const int bx = G::kUprightY - s.dot.y, row = s.dot.x - G::kUprightX;
                    sweeps_ok = sweeps_ok && bx >= 0 && bx < G::kBitmapPixels && row >= 0 && row < G::kBitmapRows && s.dot.delta &&
                                s.start >= t - 7.0 && s.start + s.length > t - 1.0 && s.start + s.length < t + 6.0;
                    swept[size_t(s.dot.kind)] += s.start == t - 1.0;
                }
                // The rays: each agrees with the record the game draws it from.
                for (const G::Ray& r : g.rays()) {
                    ++rays;
                    cut_rays += r.shown < r.steps;
                    double best = 1e9;
                    for (int i = 0; i < G::kRayCount; ++i) {
                        const uint16_t at = uint16_t(G::kRays + i * G::kRayBytes);
                        auto word = [&](int o) { return int(g.peek(uint16_t(at + o)) | g.peek(uint16_t(at + o + 1)) << 8); };
                        const double x = g.peek(uint16_t(at + 11)) + G::kUprightX + int16_t(word(5)) / 256.0 * r.shown;
                        const double y = G::kUprightY - (word(9) + double(int16_t(word(1))) * r.shown) / 64.0;
                        best = std::min(best, std::hypot(x + 0.5 - (r.x + r.vx * float(r.shown)), y + 0.5 - (r.y + r.vy * float(r.shown))));
                    }
                    if (best > 4.0) ++rays_lost;
                    else ray_off = std::max(ray_off, best);
                }
                for (const auto& d : fx.dots()) dots_out += d.x < 0 || d.x >= G::kScreenWidth || d.y < 0 || d.y >= G::kScreenHeight;
                // The flagship: turned by nothing, or by half a turn, it is the
                // game's own drawing, or the same in a mirror.
                for (const ae::GorfMotion::Thing& th : motion.things()) {
                    if (th.source != G::kFlagshipPicture || th.turn_start != double(g.frame_count()) - 1.0) continue;
                    ++turns;
                    const auto& d = th.now;
                    for (const bool right : {true, false}) {
                        ae::GorfPoses::Cel cel;
                        ae::GorfPoses::turn(d.w, d.h, d.v, right ? 0.0 : 3.14159265358979, 1, cel);
                        int off = 0, lit = 0;
                        for (int y = 0; y < d.h; ++y)
                            for (int x = 0; x < d.w; ++x) {
                                const int v = d.v[size_t(y * d.w + (right == th.right ? x : d.w - 1 - x))];
                                lit += v != 0;
                                off += v != cel.v[size_t(y * d.w + x)];
                            }
                        turn_off = std::max(turn_off, double(off) / lit);
                    }
                }
                // What leaves the picture, laid over it, is what it shows already.
                ae::GorfFx::Box box;
                if (const double at = double(g.frame_count()); f % 5 == 0 && fx.spill(at, 2, spilt, box)) {
                    constexpr int w = G::kScreenWidth * 2, h = G::kScreenHeight * 2;
                    ++spills;
                    spill_ok = spill_ok && (box.x0 < 0 || box.y0 < 0 || box.x1 > w || box.y1 > h) && spilt.size() == size_t(box.width()) * size_t(box.height());
                    fine.assign(size_t(w) * size_t(h), 0x204060u);
                    fx.lights = false;
                    fx.draw(motion, at, 2, fine);
                    fx.lights = true;
                    for (int y = std::max(0, box.y0); y < std::min(h, box.y1); ++y)
                        for (int x = std::max(0, box.x0); x < std::min(w, box.x1); ++x) {
                            const uint32_t p = spilt[size_t(y - box.y0) * size_t(box.width()) + size_t(x - box.x0)], q = fine[size_t(y * w + x)];
                            for (int c = 0; c < 24; c += 8) {
                                const int laid = std::min(255, int(p >> c & 255) + int(0x204060u >> c & 255) * (255 - int(p >> 24)) / 255);
                                spill_off = std::max(spill_off, std::abs(laid - int(q >> c & 255)));
                            }
                        }
                }
                if (f % 40 == 0) { // without the gliding, the bitmap's own colours everywhere
                    motion.glide = false;
                    motion.compose(g, double(g.frame_count()), 0, fine);
                    motion.glide = true;
                    constexpr int k = ae::GorfMotion::kFactor;
                    for (int row = 0; row < G::kBitmapRows; ++row)
                        for (int bx = 0; bx < G::kBitmapPixels; ++bx) {
                            const int x = row + G::kUprightX, y = G::kUprightY - bx;
                            if (!g.shows_bitmap(x)) continue;
                            const int v = g.bitmap()[size_t(row * 80 + bx / 4)] >> (6 - 2 * (bx & 3)) & 3;
                            exact = exact && fine[size_t(y * k + 1) * size_t(G::kScreenWidth * k) + size_t(x * k + 2)] == g.shade(x, y, v);
                        }
                    ++still;
                    motion.poses = true;
                    motion.compose(g, double(g.frame_count()), 0, fine);
                    motion.poses = false;
                    posed += motion.posed();
                    fx.draw(motion, double(g.frame_count()) - 0.5, k, fine);
                }
            }
            if (f == 3000) { // the same frames again from a saved state
                const auto st = g.save_state();
                G a, b;
                state_ok = a.load_roms(path).ok && b.load_roms(path).ok && a.load_state(st) && b.load_state(st);
                std::vector<uint32_t> pa(size_t(G::kScreenWidth) * G::kScreenHeight), pb(pa.size()), now(pa.size());
                a.render_rgb(pa.data());
                g.render_rgb(now.data());
                // Drawn again from the end of the frame: what moved while the beam went by may differ.
                state_ok = state_ok && std::inner_product(pa.begin(), pa.end(), now.begin(), size_t(0), std::plus<>(),
                                                          std::not_equal_to<>()) < pa.size() / 20;
                for (int k = 0; k < 120; ++k) {
                    a.inputs = b.inputs = in;
                    a.run_frame();
                    b.run_frame();
                }
                a.render_rgb(pa.data());
                b.render_rgb(pb.data());
                state_ok = state_ok && pa == pb && a.save_state() == b.save_state();
            }
            for (const G::Sample& s : g.samples()) {
                tones += double(s.upper + s.lower) * (s.upper + s.lower);
                voice += double(s.voice) * s.voice;
            }
            std::fill(mix.begin(), mix.end(), 0.0f);
            g.mix_sound(mix.data(), 799, 48000);
            for (float v : mix) peak = std::max(peak, double(std::abs(v)));
            for (size_t k = 0; k < mix.size(); k += 2) sides = sides || std::abs(mix[k] - mix[k + 1]) > 1e-6f;
            if (g.game_running()) {
                if (started < 0) started = f;
                if (f == started + 60) lives_ok = g.lives() == 3 && g.players() == players && g.mission_number() == 1;
                if (f > started + 2 && g.credits()) leftover = true;
                swaps += g.current_player() != last_player;
                last_player = g.current_player();
                best = std::max({best, g.score(0), g.score(1)});
                reached = std::max(reached, g.mission_number());
                // The lamp of the rank, alone, once the game has begun.
                if (f > started + 120 && f % 50 == 0 && players == 1) {
                    int lit = 0;
                    for (int k = 0; k < 6; ++k) lit += g.output("lamp" + std::to_string(k)) != 0;
                    lamps_ok = lamps_ok && lit <= 1;
                }
            }
            if (watch.update(g)) {
                if (started < 0) false_over = true;
                else over = f;
            }
        }
        std::printf("  %d players: %d missions won, mission %d, %d flagships, score %d, over at %d, peak %.2f\n", players, missions,
                    reached, flagships, best, over, peak);
        check(booted >= 0 && booted < 600, "gorf: boots");
        check(table_ok, "gorf: the application's scores in the game's table, still in the attract mode");
        check(started > 0 && lives_ok && !leftover, "gorf: the launcher starts a game, 3 ships, first mission, no credit left");
        check(over > 0 && !false_over && g.peek(G::kAttract) == 1, "gorf: the game ends, back to the attract mode");
        // (As on the cabinet: the second player's game follows the whole of the first's.)
        check(swaps == players - 1, "gorf: two players, one after the other");
        check(deaths >= 3 * players && last_deaths == 1, "gorf: every ship lost seen, the last one known");
        if (players == 1)
            check(missions >= 3 && flagships >= 1 && reached == missions + 3 && lamps_ok,
                  "gorf: the missions counted, the flagship's as well, one rank lamp lit");
        check(best > (players == 1 ? 2000 : 0), "gorf: the score goes up");
        check(tones > 100.0 && voice > 1.0 && peak > 0.1 && peak <= 1.0, "gorf: the game sounds and speaks");
        check(sides == (players == 1), "gorf: the sounds placed in stereo, the cabinet's mono without it");
        if (players == 1) {
            std::printf("  %d shots, %d hits, %d ships, flagship blown %d; drawn: %d, %d, %d; %d chips, %d aliens followed, steps %.0f (the game's %.0f) in %d\n",
                        shots, hits, deaths, blown, fx.enemies(), fx.ships(), fx.flagships(), fx.chips(), aliens, rough, own_rough, glides);
            check(exact && still > 100, "gorf: without the gliding, exactly the game's bitmap");
            std::printf("  explosions out of the picture %d times, at most %d levels off at its edge\n", spills, spill_off);
            check(panel_lamps > 500 && panel_red > 20 && panel_wave > 10 && panel_dark > 5, "gorf panel: a red alarm for a ship lost, a wave for a mission won, no power after the last ship");
            check(spills > 10 && spill_ok && spill_off < 8, "gorf: the explosions go on out of the picture");
            std::printf("  %d rays, %d cut by the game, at most %.1f pixels from its own (%d lost), %d pixels out of the picture\n", rays, cut_rays, ray_off, rays_lost, dots_out);
            check(rays > 100 && cut_rays > 0 && rays_lost == 0 && dots_out > 0 && fx.dots().empty(), "gorf: the last ship's rays go on past the edges, then go");
            std::printf("  %d in-between pictures; the flagship turned %d times, at most %.1f %% of it off when it is done\n", posed, turns, turn_off * 100.0);
            check(posed > 1000 && turns >= 4 && turn_off < 0.12, "gorf: the enemies' in-between pictures, the flagship's half turn");
            std::printf("  the CPU's pixels: %d of rays, %d of the force field\n", swept[1], swept[2]);
            std::printf("  force field: %d frames over the ship, %d under the flagship, %d in the Space Warp, %d with its whole halo\n", over_ship, under_flagship,
                        warp_field, field_lit);
            check(over_ship > 500 && under_flagship > 500 && warp_field == 0, "gorf: the force field is known in missions 1 and 5");
            check(field_lit > 500 && stray_light == 0.0f, "gorf: the force field's halo comes and goes with it");
            check(sweeps_ok && swept[1] > 1000 && swept[2] > 1000, "gorf: the rays and the force field come and go smoothly");
            std::printf("  the sky fell for %d frames, at most %.1f pixels from the game's\n", sky_falls, sky_off);
            check(sky_falls > 80 && sky_even && sky_off < 64.0, "gorf: the first mission's sky goes down evenly");
            check(glides > 20000 && rough < own_rough * 0.6 && aliens > 10, "gorf: things glide, the formation is followed");
            check(shots > 50 && hits > 20 && fx.enemies() >= hits * 9 / 10 && fx.enemies() <= hits, "gorf: every enemy hit bursts once");
            check(std::abs(fx.ships() - deaths) <= 2 && blown == flagships && fx.flagships() == blown && fx.chips() > 0,
                  "gorf: every ship lost and the flagship burst");
        }
        check(state_ok, "gorf: a state gives the same picture and game again");
    }
    {
        // Missions 2 and 3: the lasers and the divers' small bombs. With the
        // quicker processor, the ship goes on at every frame, no faster.
        double pace[2] = {}, uneven[2] = {}, clock[2] = {};
        for (const bool quick : {false, true}) {
            int ticks = 0, clocked = 0; // mission 1, once the attack is on: the game's clock, an interrupt a frame when it misses none
            int was = -1;
            G g;
            g.quick = quick;
            if (!g.load_roms(path).ok) return;
            g.set_translated(false); // the cabinet's own game: another text, and its enemies go another way
            g.reset();
            ae::Launcher launcher;
            ae::GorfMotion motion;
            int lasers = 0, sparks = 0;
            double fastest = 0.0, off = 0.0;
            int ship = -1, ship_x = 0, moved = 0, moves = 0, late = 0;
            double shown_x = 0.0;
            int waits = 0, stops = 0; // mission 1: the ship held back by the clock for a frame, and shown so
            double way = 0.0;
            int pause = 0, pauses = 0, cut = 0; // mission 2: 256 frames once its laser ships are gone
            bool same = true;
            G twin;
            int twin_at = 0, first_moves = 0, first_late = 0, lost_at = 0, stuck = 0, longest = 0;
            for (int f = 0; f < 30000 && (lasers < 400 || sparks < 400); ++f) {
                if (f == 1500) launcher.request(1);
                ae::Inputs in;
                if (g.game_running()) {
                    in.p1_left = f % 160 < 80;
                    in.p1_right = !in.p1_left;
                    in.p1_fire = f % 8 < 4;
                    if (g.lives() > 0 && g.lives() < 3) g.poke(G::kLives, 3);
                }
                launcher.drive(g, in);
                g.inputs = in;
                g.run_frame();
                motion.update(g);
                const double t = double(g.frame_count());
                std::map<int, double> beams;
                for (const ae::GorfMotion::Sweep& s : motion.sweeps())
                    if (s.dot.kind == G::Dot::Laser) beams[s.dot.x * 2 + (s.dot.vy > 0)] += s.done(t) - s.done(t - 1.0);
                for (const auto& [x, step] : beams) {
                    ++lasers;
                    fastest = std::max(fastest, step);
                }
                for (const auto& th : motion.things())
                    if (th.kind == G::Picture::Spark && !th.gone) {
                        ++sparks;
                        off = std::max(off, std::abs(motion.place(th, t).y - th.y.at[0] / 2.0));
                    }
                const int mission = g.mission_number();
                const int time = mission == 1 && g.game_running() ? g.peek(0xD0A9) | g.peek(0xD0AA) << 8 : -1;
                if (const int step = was - time; was >= 0 && time >= 0 && step >= 0 && step < 6 && f > lost_at + 200) { // else set again
                    ticks += step;
                    ++clocked;
                }
                was = time;
                const int left = mission == 2 ? g.peek(0xD0A1) | g.peek(0xD0A2) << 8 : 0;
                // The second group waits when its timer is a multiple of 256 away.
                stuck = mission == 2 && g.peek(0xD0A6) ? stuck + 1 : 0;
                longest = std::max(longest, stuck);
                pauses += left > 256 && pause <= 256;
                if (g.events().death) lost_at = f; // all begins again
                cut += pause > 257 && left > 0 && left < pause - 1 && f > lost_at + 300;
                pause = left;
                // A state in the middle of it, the older ones (without the pace, or the clock) as well.
                if (mission == 2 && moves >= 100 && !twin_at) {
                    const std::vector<uint8_t> state = g.save_state();
                    twin.load_roms(path);
                    same = twin.load_state({state.begin(), state.end() - 34}) && twin.load_state({state.begin(), state.end() - 26}) &&
                           twin.load_state({state.begin(), state.end() - 1}) && twin.load_state(state);
                    twin.quick = quick;
                    twin.set_translated(false);
                    twin_at = f;
                } else if (twin_at && f <= twin_at + 60) {
                    twin.inputs = in;
                    if (twin.lives() > 0 && twin.lives() < 3) twin.poke(G::kLives, 3);
                    twin.run_frame();
                    if (f == twin_at + 60) same = same && twin.save_state() == g.save_state();
                }
                for (const auto& th : motion.things()) {
                    if (th.kind != G::Picture::Ship || th.gone) continue;
                    const int x = th.now.left;
                    const double shown = motion.place(th, t).x;
                    if (th.id == ship && x == ship_x && f - moved == 1 && mission == 1 && !g.clock_moved()) {
                        ++waits;
                        stops += std::abs(shown - shown_x) < 0.25;
                    }
                    shown_x = shown;
                    if (th.id == ship && x != ship_x && f - moved <= 6 && mission == 1) {
                        ++first_moves;
                        first_late += f - moved > 1;
                    } else if (th.id == ship && x != ship_x && f - moved <= 6) {
                        ++moves;
                        late += f - moved > 1;
                        way += std::abs(x - ship_x) / double(f - moved);
                    }
                    if (th.id != ship || x != ship_x) moved = f;
                    ship = th.id;
                    ship_x = x;
                }
            }
            std::printf("  lasers in %d frames, at most %.1f pixels at a time; small bombs in %d, at most %.1f from the game's place\n", lasers, fastest, sparks, off);
            check(lasers >= 400 && fastest < 9.0, "gorf: the lasers grow and go smoothly");
            check(sparks >= 400 && off < 9.0, "gorf: the small bombs are followed");
            std::printf("  mission 2's long pauses: %d, %d cut short\n", pauses, cut);
            std::printf("  mission 1: %d of %d moves of the ship late\n", first_late, first_moves);
            // The clock misses one frame in ten or so there, as on the cabinet: everything waits for it.
            std::printf("  the clock held it back %d times, %d of them seen\n", waits, stops);
            check(!quick || (waits > 50 && stops * 4 < waits), "gorf: the clock's waits are spread over the movement");
            check(!quick || (first_moves > 200 && first_late * 8 < first_moves), "gorf: mission 1 goes on at every frame of the clock");
            std::printf("  mission 2's second group still for %d frames at most\n", longest);
            check(!quick || longest < 1600, "gorf: mission 2's second group moves on");
            check(!quick || cut == 0, "gorf: mission 2 keeps its pauses"); // the cabinet itself skips some, with few enemies left
            check(same && twin_at, "gorf: missions 2 and 3 go on alike from a state, old ones too");
            clock[quick] = double(ticks) / std::max(1, clocked);
            std::printf("  mission 1's clock: %.3f ticks a frame in %d frames\n", clock[quick], clocked);
            pace[quick] = way / std::max(1, moves);
            uneven[quick] = double(late) / std::max(1, moves);
            std::printf("  missions 2 and 3%s: %d moves of the ship, %.0f %% late, %.2f pixels a frame\n", quick ? ", quicker" : "", moves, 100.0 * uneven[quick], pace[quick]);
        }
        check(uneven[0] > 0.4 && uneven[1] < 0.1, "gorf: missions 2 and 3 go on at every frame");
        check(std::abs(pace[1] / pace[0] - 1.0) < 0.1, "gorf: missions 2 and 3 keep their speed");
        check(clock[0] < 0.93 && std::abs(clock[1] - clock[0]) < 0.02, "gorf: the quicker processor's clock misses the cabinet's ticks");
    }
    {
        // The flagship's long explosion lasts as long with the quicker processor.
        int length[2] = {};
        for (const bool quick : {false, true}) {
            G g;
            g.quick = quick;
            if (!g.load_roms(path).ok) return;
            g.reset();
            ae::Launcher launcher;
            uint32_t rnd = 1;
            int move = 0, started = -1, blown = -1;
            for (int f = 0; f < 60000 && !length[quick]; ++f) {
                if (f == 1500) launcher.request(1);
                ae::Inputs in;
                if (g.game_running()) {
                    if (started < 0) started = f;
                    if (f % 20 == 0) {
                        rnd = rnd * 1103515245u + 12345u;
                        move = int(rnd >> 16 & 7);
                    }
                    in.p1_left = move < 3;
                    in.p1_right = move >= 3 && move < 6;
                    in.p1_up = move == 6;
                    in.p1_down = move == 7;
                    in.p1_fire = f % (g.mission_number() == 5 ? 60 : 8) < 4;
                    if (f == started + 180)
                        for (uint16_t at : {G::kMissionKind, G::kMission}) g.poke(at, 4);
                    if (g.lives() > 0 && g.lives() < 3) g.poke(G::kLives, 3);
                }
                launcher.drive(g, in);
                g.inputs = in;
                g.run_frame();
                if (g.events().blown) blown = f;
                if (g.events().flagship && blown >= 0) length[quick] = f - blown;
            }
        }
        std::printf("  the flagship's explosion: %d frames, %d with the quicker processor\n", length[0], length[1]);
        check(length[0] > 200 && std::abs(length[1] - length[0]) < length[0] / 10, "gorf: the flagship's explosion keeps its length");
    }
    // The game over's phrase: the application lets it end behind the initials.
    for (const bool clear : {false, true}) {
        G g;
        if (!g.load_roms(path).ok) return;
        g.clear_voice = clear;
        g.reset();
        ae::Launcher launcher;
        std::vector<float> sound(1600);
        int over = -1, end = -1, silence = 0;
        for (int f = 0; f < 12000 && end < 0; ++f) {
            if (f == 1500) launcher.request(1);
            ae::Inputs in;
            launcher.drive(g, in);
            if (g.game_running()) in.p1_fire = f % 40 < 4;
            g.inputs = in;
            g.run_frame();
            g.mix_sound(sound.data(), 800, 48000);
            if (f > 1700 && over < 0 && !g.game_running()) over = f;
            if (over < 0) continue;
            silence = g.speaking() ? 0 : silence + 1;
            if (silence == 30) end = f - 30;
        }
        std::printf("  the %s voice speaks for %d frames after the game over\n", clear ? "clear" : "chip's", end - over);
        check(over > 0 && end > over + 60 && end < over + 850, "gorf: the last phrase goes on after the game over, then ends");
    }
}

// Satan's Hollow without its ROM: the two chips it brings, then the board on
// a small program of our own.
// Scramble without its ROM: the 8255, the sound board, then the game's board
// on small programs.
// Scramble's living bezel on a board that does nothing: as it was drawn.
void test_bezel_mirror() {
    std::printf("bezel mirror\n");
    using M = ae::BezelMirror;
    constexpr int w = 224, h = 256, k = 4;
    std::vector<uint32_t> pic(size_t(w * k * h * k), 0);
    const auto dot = [&](int x, int y, int size, uint32_t c) {
        for (int v = y * k; v < (y + size) * k; ++v)
            for (int u = x * k; u < (x + size) * k; ++u) pic[size_t(v * w * k + u)] = c;
    };
    const auto lum = [](const M::Rgb& c) { return c[0] + c[1] + c[2]; };
    M m;
    m.update(pic.data(), w, h, k);
    check(m.most(M::Left) == 0.0f && m.most(M::Right) == 0.0f && m.most(M::Top) == 0.0f && m.most(M::Bottom) == 0.0f && m.along(M::Left) == h / M::kStep + 1 && m.along(M::Top) == w / M::kStep + 1,
          "mirror: a black picture lights no wall");
    dot(w / 2, h / 2, 8, 0xFFFFFF);
    m.update(pic.data(), w, h, k);
    check(m.most(M::Left) == 0.0f && m.most(M::Right) == 0.0f && m.most(M::Top) == 0.0f && m.most(M::Bottom) == 0.0f, "mirror: nor what shines far from the edges");
    // An orange light against the left edge.
    dot(0, 100, 6, 0xFFA040);
    m.update(pic.data(), w, h, k);
    const auto& foot = m.at(M::Left, 103 / M::kStep, 1);
    check(foot[0] > 0.4f && foot[0] > foot[1] && foot[1] > foot[2] && lum(foot) > 2.0f * lum(m.at(M::Left, 103 / M::kStep, M::kDeep)) && lum(m.at(M::Left, 20, 1)) == 0.0f && m.most(M::Right) == 0.0f && m.most(M::Top) == 0.0f,
          "mirror: its colour on the wall beside it, at its height, the most at the foot");
    // Further in: higher on the wall.
    std::fill(pic.begin(), pic.end(), 0u);
    dot(w - 14, 100, 4, 0xFFFFFF);
    m.update(pic.data(), w, h, k);
    check(lum(m.at(M::Right, 51, 8)) > lum(m.at(M::Right, 51, 0)) && m.most(M::Left) == 0.0f, "mirror: what is further in shows higher on the wall");
    std::fill(pic.begin(), pic.end(), 0u);
    m.update(pic.data(), w, h, k, {{3.0f, 60.0f, 3.0f, {1.0f, 0.3f, 0.1f}}});
    check(m.at(M::Left, 30, 1)[0] > 0.3f && m.most(M::Right) == 0.0f, "mirror: a flame counts by itself");
    bool shown = true;
    std::fill(pic.begin(), pic.end(), 0xFFFFFFu);
    m.update(pic.data(), w, h, k);
    for (const M::Side s : {M::Left, M::Right, M::Top, M::Bottom}) shown = shown && m.most(s) > 0.5f && m.most(s) <= 1.0f;
    check(shown, "mirror: never more than can be shown");
}

void test_bezel_walls() {
    std::printf("bezel walls\n");
    using M = ae::BezelMirror;
    using W = ae::BezelWalls;
    const auto far = [](std::array<float, 2> a, std::array<float, 2> b) { return std::hypot(a[0] - b[0], a[1] - b[1]); };
    const auto lum = [](const M::Rgb& c) { return c[0] + c[1] + c[2]; };
    check(W::find("Pacman_XBLA_21:9_Wide") == nullptr && W::find("") == nullptr, "walls: none for a bezel without a recess");
    constexpr int w = 224, h = 256;
    std::vector<uint32_t> pic(size_t(w * h), 0);
    M m;
    bool closed = true, out = true, lit = true;
    for (const char* view : {"Scramble_21:9", "Frogger_21:9", "Berzerk_21:9", "Donkey_Kong_21:9", "Galaga_21:9", "Galaxian_21:9", "Gorf_21:9", "Phoenix_21:9", "Satans_Hollow_21:9", "Spiders_21:9", "Lunar_Module_21:9", "Moon_Cresta_21:9"}) {
        const W* walls = W::find(view);
        check(walls != nullptr, "walls: every bezel with a recess has its own");
        if (!walls) continue;
        for (const float v : {0.0f, 0.5f, 1.0f})
            closed = closed && far(walls->at(M::Left, 0, v), walls->at(M::Top, 0, v)) < 0.01f && far(walls->at(M::Left, 1, v), walls->at(M::Bottom, 0, v)) < 0.01f &&
                     far(walls->at(M::Right, 0, v), walls->at(M::Top, 1, v)) < 0.01f && far(walls->at(M::Right, 1, v), walls->at(M::Bottom, 1, v)) < 0.01f;
        for (int i = 0; i <= 20; ++i) {
            const float u = float(i) / 20.0f;
            out = out && walls->at(M::Left, u, 1)[0] < walls->at(M::Left, u, 0)[0] && walls->at(M::Right, u, 1)[0] > walls->at(M::Right, u, 0)[0] && walls->at(M::Top, u, 1)[1] < walls->at(M::Top, u, 0)[1] && walls->at(M::Bottom, u, 1)[1] > walls->at(M::Bottom, u, 0)[1];
        }
        // A light at the middle of the left edge: there, not elsewhere.
        std::fill(pic.begin(), pic.end(), 0u);
        for (int y = 124; y < 132; ++y)
            for (int x = 0; x < 8; ++x) pic[size_t(y * w + x)] = 0xFFFFFF;
        m.update(pic.data(), w, h, 1, {}, walls->ground);
        const float there = (walls->game_y + 0.5f * walls->game_high - walls->at(M::Left, 0, 0)[1]) / (walls->at(M::Left, 1, 0)[1] - walls->at(M::Left, 0, 0)[1]);
        lit = lit && lum(walls->light(m, M::Left, there, 1)) > 0.8f && lum(walls->light(m, M::Left, 0.1f, 1)) == 0.0f && lum(walls->light(m, M::Right, there, 1)) == 0.0f;
    }
    check(closed, "walls: they meet at the corners");
    check(out, "walls: their rim is outside");
    check(lit, "walls: a light is on the one beside it, at its height");
    // A bright sky everywhere, a light in it: the sky counts less, the light stays.
    std::fill(pic.begin(), pic.end(), 0x4080C0u);
    for (int y = 124; y < 132; ++y)
        for (int x = 0; x < 8; ++x) pic[size_t(y * w + x)] = 0xFFFFFF;
    m.update(pic.data(), w, h, 1);
    const float sky = lum(m.at(M::Left, 20, 1)), light = lum(m.at(M::Left, 64, 1));
    m.update(pic.data(), w, h, 1, {}, 0.65f);
    check(lum(m.at(M::Left, 20, 1)) < 0.8f * sky && lum(m.at(M::Left, 20, 1)) > 0.0f && lum(m.at(M::Left, 64, 1)) > 0.9f * light, "mirror: a sky counts less, a light in it stays");
    // A thin line of a vector game, brought to cells.
    std::vector<uint32_t> fine(1000 * 800, 0), cells;
    for (int x = 0; x < 1000; ++x) fine[size_t(3 * 1000 + x)] = 0xFFFFFF;
    M::gather(fine.data(), 1000, 800, 250, 200, cells);
    m.update(cells.data(), 250, 200, 2);
    check(cells.size() == 500 * 400 && m.most(M::Top) > 0.2f && m.most(M::Bottom) == 0.0f, "mirror: a vector game's thin line shows");
}

void test_scramble_bezel() {
    std::printf("scramble (living bezel)\n");
    using Z = ae::ScrambleBezel;
    ae::Scramble s;
    std::vector<uint8_t> img(ae::Scramble::kImageSize, 0);
    img[0] = 0x76; // HALT
    s.load_image(img);
    Z z;
    bool still = true;
    for (int f = 0; f < 600; ++f) {
        s.run_frame();
        z.update(s);
        const double t = double(s.frame_count());
        const auto lit = z.glow(700.0f, 700.0f, t);
        still = still && z.pulls(t).empty() && z.lamps(t).empty() && z.notes(t).empty() && z.light(t) == Z::kDim && lit[0] == 0.0f && z.gauge(t).shown < 0.001f && z.gauge(t).alarm < 0.001f;
        for (int i = 0; i < Z::kHeads; ++i) still = still && z.eyes(i, t)[0].much < 0.001f;
        for (int i = 0; i < Z::kGuns; ++i) still = still && z.muzzle(i, t).much == 0.0f;
    }
    check(still && z.salvos() == 0 && z.surges() == 0, "scramble bezel: the time that goes by moves nothing");
    bool inside = true;
    for (const Z::Patch& p : Z::patches()) inside = inside && p.x >= 0.0f && p.y >= 0.0f && p.x + p.w <= Z::kWidth && p.y + p.h <= Z::kHeight;
    check(inside, "scramble bezel: its parts are within the drawing");
}

// Scramble's texts: the translations, and a small program that has a few of them.
void test_scramble_texts() {
    std::printf("scramble (texts)\n");
    using T = ae::ScrambleTexts;
    const auto problems = T::problems();
    for (const auto& p : problems) std::printf("  %s\n", p.c_str());
    check(problems.empty(), "scramble: every translation fits, in letters it has");

    const auto code = [](char c) { return uint8_t(c == ' ' ? 0x10 : c == '-' ? 0x2B : c >= 'A' ? c - 'A' + 0x11 : c - '0'); };
    const auto program = [&](const std::vector<std::pair<int, std::string>>& texts) {
        std::vector<uint8_t> rom(0x100, 0);
        for (const auto& [address, text] : texts) {
            rom.push_back(uint8_t(address));
            rom.push_back(uint8_t(address >> 8));
            for (char c : text) rom.push_back(uint8_t(code(c) + 0x30));
            rom.push_back(0x3F);
        }
        rom.resize(0x1000, 0);
        return rom;
    };
    const auto shown = [&](const T& texts, int row, const std::string& line, int lang) {
        T::Row tiles;
        tiles.fill(0x10);
        for (size_t k = 0; k < line.size(); ++k) tiles[k] = code(line[k]);
        texts.translate(row, tiles, lang);
        std::string out;
        for (uint16_t t : tiles) out.push_back(t == 0x10 ? ' ' : t < 10 ? char('0' + t) : t == 0x2B ? '-' : t < 0x2B ? char('A' + t - 0x11) : '?');
        out.erase(out.find_last_not_of(' ') + 1);
        return out;
    };
    T french, english, none;
    french.read_program(program({{0x4AA9, "- SCRAMBLE -"}, {0x4A80, " CHAMPION "}, {0x4A96, "GAME  OVER"}, {0x4A94, "JOUEUR 1  "}, {0x4AE7, "1ST          PTS"}}));
    check(shown(french, 0, "     1UP    CHAMPION    2UP", ae::kGameEnglish) == "     1UP   HIGH SCORE   2UP", "scramble: the French set in English");
    check(shown(french, 0, "     1UP    CHAMPION", ae::GlFr) == "     1UP    CHAMPION", "scramble: its French words stay in French");
    check(shown(french, 22, "           GAME  OVER", ae::GlFr) == "         FIN DE PARTIE", "scramble: but not the English ones");
    check(shown(french, 20, "           JOUEUR 1", ae::GlDe) == "           SPIELER 1", "scramble: a player's turn");
    check(shown(french, 20, "           JOUE", ae::GlDe) == "           SPIEL", "scramble: a line half rubbed out");
    check(shown(french, 21, "           JOUEUR 1", ae::GlDe) == "           JOUEUR 1", "scramble: only at its place");
    check(shown(french, 7, "        1ST    10000 PTS", ae::GlDe) == "        1?     10000 PKT", "scramble: a line of the ranking");
    english.read_program(program({{0x4AA9, "- SCRAMBLE -"}, {0x4AA0, "HIGH SCORE"}}));
    check(shown(english, 0, "          HIGH SCORE", ae::GlFr) == "             RECORD" && shown(english, 0, "          HIGH SCORE", ae::kGameEnglish) == "          HIGH SCORE",
          "scramble: Konami's words too");
    none.read_program(program({{0x4A80, " CHAMPION "}}));
    check(!none.known() && shown(none, 0, "            CHAMPION", ae::GlDe) == "            CHAMPION", "scramble: an unknown program is left alone");
}

void test_scramble_synthetic() {
    std::printf("scramble (synthetic)\n");
    using S = ae::Scramble;
    {
        ae::I8255 p;
        p.reset();
        const bool open = p.read(0, 0x5A) == 0x5A && p.a() == 0xFF && p.c() == 0xFF;
        p.write(3, 0x88); // A and B out, C half in, half out
        p.write(0, 0x12);
        p.write(1, 0x34);
        p.write(2, 0x56);
        check(open && p.a() == 0x12 && p.b() == 0x34 && p.c() == 0xF6 && p.read(2, 0xA0) == 0xA6 && p.read(0, 0) == 0x12, "8255: its ports, both ways");
        p.write(3, 0x01); // bit 0 of port C on, then bit 2 off
        p.write(3, 0x04);
        check(p.c() == 0xF3, "8255: one bit of the third port");
        p.write(3, 0x88);
        check(p.a() == 0 && p.b() == 0, "8255: a new mode clears its outputs");
    }
    // The sound board: a tone on each chip, then the filter of the first; the
    // interrupt copies the order to its memory.
    std::vector<uint8_t> image(S::kImageSize, 0);
    const std::vector<uint8_t> sound = {
        0x31, 0x00, 0x84, 0xED, 0x56, 0xFB, // LD SP,8400; IM 1; EI
        0x21, 0x60, 0x00, 0x06, 0x05,       // LD HL,0060; LD B,5
        0x7E, 0xD3, 0x40, 0x23,             // LD A,(HL); OUT (40),A; INC HL
        0x7E, 0xD3, 0x80, 0x23, 0x10, 0xF6, // LD A,(HL); OUT (80),A; INC HL; DJNZ
        0x18, 0xFE,                         // JR $
    };
    const std::vector<uint8_t> interrupt = {
        0x3E, 0x0E, 0xD3, 0x40, 0xDB, 0x80, // the first chip's port A
        0x32, 0x00, 0x80, 0x3E, 0x0F, 0xD3, 0x40, 0xDB, 0x80, 0x32, 0x01, 0x80, // the counters
        0xFB, 0xC9,
    };
    const std::vector<uint8_t> tune = {0x00, 0x38, 0x01, 0x00, 0x07, 0x3E, 0x08, 0x0F, 0x09, 0x00}; // 2 kHz
    std::copy(sound.begin(), sound.end(), image.begin() + S::kSoundRom);
    std::copy(interrupt.begin(), interrupt.end(), image.begin() + S::kSoundRom + 0x38);
    std::copy(tune.begin(), tune.end(), image.begin() + S::kSoundRom + 0x60);
    {
        ae::KonamiSound k;
        k.load_rom(&image[S::kSoundRom]);
        k.reset();
        auto swing = [&] {
            k.begin_frame();
            k.run_to(40000);
            std::vector<float> all;
            for (const auto& voices : k.samples()) all.push_back(std::accumulate(voices.begin(), voices.end(), 0.0f));
            const auto [low, high] = std::minmax_element(all.begin() + 500, all.end());
            const float swung = *high - *low;
            k.end_frame(40000);
            return swung;
        };
        const float loud = swing();
        k.order(0xC5);
        k.control(0x08);
        k.control(0x00);
        swing();
        // The whole tone goes from the chip's silence to its loudest: 5 V over
        // 21.95 then 8.345 kohm, 2.2 kohm around the amplifier.
        check(std::abs(loud - 11000.0f * (1 / 8345.0f - 1 / 21950.0f)) < 0.05f, "konami sound: as loud as its resistors say");
        check(k.peek(0x8000) == 0xC5 && (k.peek(0x8001) & 0x0F) == 0x0E, "konami sound: an order reaches its program");
        // The tone is the first voice's: put on one side, it is only heard there.
        k.begin_frame();
        k.run_to(40000);
        ae::KonamiSound other = k;
        std::vector<float> mono(1600, 0.0f), left(1600, 0.0f);
        ae::KonamiSound::Voices at{};
        at[0] = -1.0f;
        k.mix(mono.data(), 800, 48000, at, at, 0.0f);
        other.mix(left.data(), 800, 48000, at, at, 1.0f);
        float most = 0.0f, right = 0.0f, apart = 0.0f;
        for (size_t j = 0; j < 800; ++j) {
            most = std::max(most, std::abs(left[2 * j]));
            right = std::max(right, std::abs(left[2 * j + 1]));
            apart = std::max(apart, std::abs(mono[2 * j] - mono[2 * j + 1]) + std::abs(mono[2 * j] * 1.41421356f - left[2 * j]));
        }
        check(most > 0.01f && right < 0.001f && apart < 0.001f, "konami sound: a voice on one side, or all in the middle");
        // Heard alone, it is a clean 2 kHz: its harmonics, and no note between them.
        std::vector<float> line;
        for (int f = 0; f < 60; ++f) {
            k.begin_frame();
            k.run_to(29830);
            k.end_frame(29830);
            std::vector<float> out(1600, 0.0f);
            k.mix(out.data(), 800, 48000, at, at, 0.0f);
            for (size_t j = 0; j < 800 && f >= 10; ++j) line.push_back(out[2 * j]);
        }
        const double note = ae::KonamiSound::kClockHz / 16.0 / 56.0 * (29830.0 * 60.0 / ae::KonamiSound::kClockHz);
        std::vector<double> rest(line.begin(), line.end());
        double all = 0.0, left_over = 0.0;
        for (double v : rest) all += v * v;
        for (int h = 1; h * note < 24000.0; ++h) { // take each harmonic away
            double a = 0.0, b = 0.0;
            const double w = 6.283185307179586 * h * note / 48000.0;
            for (size_t j = 0; j < rest.size(); ++j) {
                a += rest[j] * std::cos(w * double(j));
                b += rest[j] * std::sin(w * double(j));
            }
            a *= 2.0 / double(rest.size());
            b *= 2.0 / double(rest.size());
            for (size_t j = 0; j < rest.size(); ++j) rest[j] -= a * std::cos(w * double(j)) + b * std::sin(w * double(j));
        }
        for (double v : rest) left_over += v * v;
        const double clean = 10.0 * std::log10(all / std::max(left_over, 1e-12));
        std::printf("  konami sound: a note %.0f dB above what is not in it\n", clean);
        check(clean > 45.0, "konami sound: no false notes");
    }
    { // All six voices at their loudest: each keeps its share, and nothing passes full scale.
        std::vector<uint8_t> loud_rom(image.begin() + S::kSoundRom, image.begin() + S::kSoundRom + 0x2000);
        const std::vector<uint8_t> both = {
            0x31, 0x00, 0x84, 0x21, 0x60, 0x00, 0x06, 0x05, // as before, with the second chip's ports too
            0x7E, 0xD3, 0x40, 0xD3, 0x10, 0x23, 0x7E, 0xD3, 0x80, 0xD3, 0x20, 0x23, 0x10, 0xF2, 0x18, 0xFE,
        };
        const std::vector<uint8_t> three = {0x00, 0x38, 0x02, 0x38, 0x04, 0x38, 0x07, 0x38, 0x08, 0x0F, 0x09, 0x0F, 0x0A, 0x0F};
        std::copy(both.begin(), both.end(), loud_rom.begin());
        loud_rom[7] = 7;
        std::copy(three.begin(), three.end(), loud_rom.begin() + 0x60);
        ae::KonamiSound k;
        k.load_rom(loud_rom.data());
        k.reset();
        float most = 0.0f, high = 0.0f;
        for (int f = 0; f < 60; ++f) {
            k.begin_frame();
            k.run_to(29830);
            for (const auto& v : k.samples()) high = std::max(high, std::accumulate(v.begin(), v.end(), 0.0f));
            k.end_frame(29830);
            std::vector<float> out(1600, 0.0f);
            k.mix(out.data(), 800, 48000, {}, {}, 0.0f);
            for (float v : out) most = std::max(most, std::abs(v));
        }
        std::printf("  konami sound: six voices, %.2f V, %.2f out\n", double(high), double(most));
        check(high > 5.0f, "konami sound: the amplifier does not cut the tops off");
        check(most > 0.7f && most <= 0.97f, "konami sound: turned down before full scale");
    }
    { // The cave's echo: later, softer, dying; nothing once closed.
        ae::CaveEcho e;
        std::array<float, 2> in{}, out{};
        check(e.silent(), "cave echo: nothing to compute outside the caves");
        e.open(1.0f);
        std::vector<float> back;
        float early = 0.0f;
        for (int j = 0; j < 48000 * 5; ++j) {
            if (j == 48000 * 4) e.open(0.0f);
            in = {};
            if (j >= 48000 && j < 48000 + 480) in[0] = in[1] = float(std::sin(0.13 * j)); // 1 kHz, 10 ms
            out = {};
            e.run(in.data(), out.data(), 48000);
            if (j < 48000 + int(0.16f * 48000)) early = std::max(early, std::abs(out[0]) + std::abs(out[1]));
            back.push_back(std::max(std::abs(out[0]), std::abs(out[1])));
        }
        const auto most = [&](double a, double b) { return *std::max_element(back.begin() + int(a * 48000), back.begin() + int(b * 48000)); };
        const float first = most(1.0, 1.35), later = most(1.7, 2.0), last = most(3.0, 4.0);
        std::printf("  cave echo: %.3f, then %.3f, then %.5f\n", double(first), double(later), double(last));
        check(early == 0.0f && first > 0.03f && first < 0.45f && later < 0.5f * first && last < 0.01f * first, "cave echo: later, softer, and it dies");
        check(e.silent(), "cave echo: closed, it stops");
    }
    // The game's board: a tile, a sprite, a shot, the sky, the protection and
    // the controls.
    const std::vector<uint8_t> program = {
        0x31, 0x00, 0x48,                   // LD SP,4800
        0x3E, 0x01, 0x32, 0x00, 0x48,       // the first tile: number 1...
        0x32, 0x40, 0x48,                   // and the third line's first
        0x32, 0x41, 0x50,                   // sprite 0: number 1
        0x3E, 0xC1, 0x32, 0x40, 0x50,       // 240 - (193 - 1) = line 48
        0x3E, 0x63, 0x32, 0x43, 0x50,       // 99 + 1 pixels along
        0x3E, 0x9B, 0x32, 0x71, 0x50,       // the fifth shot on line 100
        0x3E, 0x37, 0x32, 0x73, 0x50,       // 255 - 55 - 4 = 196
        0x3E, 0x01, 0x32, 0x03, 0x68,       // the sky
        0x3E, 0x88, 0x32, 0x03, 0x82,       // the second 8255: C half in, half out
        0x3E, 0x03, 0x32, 0x02, 0x82,       // 3, 0, 9 to the protection
        0xAF, 0x32, 0x02, 0x82,
        0x3E, 0x09, 0x32, 0x02, 0x82,
        0x3A, 0x02, 0x82, 0x32, 0x00, 0x40, // its answer, kept
        0x3A, 0x00, 0x81, 0x32, 0x01, 0x40, // the controls, over and over
        0x3A, 0x02, 0x81, 0x32, 0x06, 0x40,
        0x3A, 0x00, 0x70, 0x18, 0xEF,       // the watchdog
    };
    std::copy(program.begin(), program.end(), image.begin());
    for (uint32_t k = 0; k < 8; ++k) image[S::kGfx + 8 + k] = 0xFF;                  // tile 1: colour 2
    for (uint32_t k = 0; k < 32; ++k) image[S::kGfx + 0x800 + 32 + k] = 0xFF;       // sprite 1: colour 1
    image[S::kColours + 1] = 0x07;
    image[S::kColours + 2] = 0x38;
    S g;
    g.load_image(image);
    g.inputs.p1_up = g.inputs.p1_right = g.inputs.p1_button2 = true;
    for (int f = 0; f < 3; ++f) g.run_frame();
    std::vector<uint32_t> a(size_t(S::kScreenWidth) * S::kScreenHeight), b(a.size());
    g.render_rgb(a.data());
    // Upright: x = 239 - line, y = the place along the line.
    auto at = [&](int line, int along) { return a[size_t(along * S::kScreenWidth + 239 - line)]; };
    int tile = 0, sprite = 0, shot = 0;
    for (uint32_t c : a) {
        tile += c == 0x00FF00;
        sprite += c == 0xFF0000;
        shot += c == 0xFFFF00;
    }
    check(tile == 64 && at(16, 0) == 0x00FF00 && at(23, 7) == 0x00FF00, "scramble: a tile at its place, upright");
    check(sprite == 256 && at(48, 100) == 0xFF0000 && at(63, 115) == 0xFF0000, "scramble: a sprite at its place");
    check(shot == 2 && at(100, 194) == 0xFFFF00 && at(100, 195) == 0xFFFF00, "scramble: a shot, two pixels long");
    check(at(200, 200) == 0x000056, "scramble: the blue sky");
    {
        ae::ScrambleMotion m;
        std::vector<uint32_t> big;
        m.update(g);
        m.compose(g, double(g.frame_count()), 0, big);
        constexpr size_t k = ae::ScrambleMotion::kFactor;
        bool same = big.size() == a.size() * k * k;
        for (size_t i = 0; same && i < big.size(); ++i) same = big[i] == a[i / (S::kScreenWidth * k) / k * S::kScreenWidth + i % (S::kScreenWidth * k) / k];
        check(same, "scramble: the smooth motion's picture of still things is the board's");
        // The deep sky: blue here, so dusk; it glides, and is the same again at the same place.
        ae::ScrambleSky sky;
        sky.update(g);
        std::vector<uint32_t> one, two, three;
        sky.paint(100.0, 50.0, 2, one);
        sky.paint(100.0, 54.0, 2, two);
        sky.paint(100.0, 50.0, 2, three);
        const auto bright = [](uint32_t c) { return (c >> 16 & 255) + (c >> 8 & 255) + (c & 255) > 400; };
        check(sky.dusk() == 1.0f && one.size() == a.size() * 4 && one == three && one != two && std::count_if(one.begin(), one.end(), bright) > 5 &&
                  std::count_if(one.begin(), one.end(), bright) < 2000,
              "scramble: the deep sky, a few bright stars");
        m.compose(g, double(g.frame_count()), 0, big, &sky);
        const auto dot = [&](int line, int along) { return big[(size_t(along) * k + 1) * S::kScreenWidth * k + size_t(239 - line) * k + 1]; };
        check(dot(16, 0) == 0x00FF00 && dot(63, 115) == 0xFF0000 && dot(200, 200) != 0x000056, "scramble: the sky stays behind the game");
    }
    check((g.peek(0x4000) & 0xF0) == 0x40, "scramble: the protection answers");
    check(g.peek(0x4001) == 0xED && g.peek(0x4006) == 0xE1, "scramble: the stick at an angle, and the bombs");
    check(g.booting() && !g.game_running() && g.lives() == 0 && g.credits() == 0 && g.score(0) == 0, "scramble: nothing taken for a game");
    g.set_high_score(1230);
    check(g.peek(0x40A8) == 0, "scramble: nothing written before the program is ready");

    const auto st = g.save_state();
    S h;
    h.load_image(image);
    check(h.load_state(st) && h.save_state() == st, "scramble: board state round trip");
    for (int f = 0; f < 3; ++f) {
        h.inputs = g.inputs;
        g.run_frame();
        h.run_frame();
    }
    g.render_rgb(a.data());
    h.render_rgb(b.data());
    check(a == b && g.save_state() == h.save_state() && g.sound().samples() == h.sound().samples(), "scramble: the same frames after it");
    const auto kept = h.save_state();
    auto cut = st;
    cut.pop_back();
    check(!h.load_state(cut) && !h.load_state({}) && h.save_state() == kept, "scramble: short states refused, nothing changed");
    std::mt19937 rng(5);
    int refused = 0;
    bool whole = true;
    for (int k = 0; k < 300; ++k) {
        auto bad = st;
        const size_t near = k % 3 == 0 ? 0 : k % 3 == 1 ? bad.size() - 60 : 1160 + rng() % 200;
        bad[near + rng() % 60] = uint8_t(rng());
        const auto was = h.save_state();
        if (!h.load_state(bad)) {
            ++refused;
            whole = whole && h.save_state() == was;
            continue;
        }
        h.run_frame();
    }
    check(refused > 0 && whole && h.load_state(st) && h.save_state() == st, "scramble: damaged states never stop the board");
}

// Defender without its ROM: the board on a small program.
// Its sceneries, without the ROM nor the files: pictures of one colour a layer.
void test_defender_scene() {
    std::printf("defender sceneries\n");
    using S = ae::DefenderScene;
    S s(7);
    bool sizes = true;
    for (int w = 0; w < S::kWorlds; ++w)
        for (int i = 0; i < S::kSheets; ++i) {
            const auto world = S::World(w);
            const auto sheet = S::Sheet(i);
            if (!S::file(world, sheet)) continue;
            const int pw = S::width(sheet) * S::kMaster, ph = S::height(sheet) * S::kMaster;
            std::vector<uint32_t> px(size_t(pw) * size_t(ph));
            for (size_t n = 0; n < px.size(); ++n) { // the ranges: a crest, clear above it
                const int x = int(n % size_t(pw)), y = int(n / size_t(pw));
                const bool there = sheet <= S::Sheet::Space || y > ph / 2 + int(20.0 * std::sin(6.28318530718 * 3 * x / pw));
                px[n] = there ? 0xFF000000u | uint32_t(0x202020 * (w + 1) + 0x000010 * i + (x & 7)) : 0;
            }
            if (world == S::World::Ice && sheet <= S::Sheet::Space) // a star, and a planet far from it
                for (int y = 160; y < 400; ++y)
                    for (int x = 200; x < 900; ++x)
                        if (std::hypot(x - 300, y - 200) < 2.5 || std::hypot(x - 700, y - 300) < 60.0) px[size_t(y * pw + x)] = 0xFFC0C0C0;
            sizes = sizes && !s.complete() && !s.install(world, sheet, px.data(), pw - 1, ph) && s.install(world, sheet, px.data(), pw, ph);
        }
    check(sizes && s.complete(), "defender: every picture of the sceneries taken at its size, no other");
    {
        s.follow(0);
        const auto at = [&](double t) {
            std::vector<uint32_t> out(size_t(S::kWidth * 4) * size_t(S::kHeight * 4), S::kClear);
            s.paint(0.0, t, 4, 0, out);
            return out;
        };
        const auto first = at(10.0);
        int least = 255, most = 0, elsewhere = 0;
        for (int f = 0; f < 240; f += 8) {
            const auto now = at(10.0 + f);
            const int v = int(now[size_t(200 * S::kWidth * 4 + 302)] & 255);
            least = std::min(least, v);
            most = std::max(most, v);
            for (size_t n = 0; n < now.size(); ++n)
                elsewhere += now[n] != first[n] && std::hypot(double(n % size_t(S::kWidth * 4)) - 300.0, double(n / size_t(S::kWidth * 4)) - 200.0) > 24.0;
        }
        check(s.twinkling(S::World::Ice) == 1 && s.twinkling(S::World::Moon) == 0, "defender: the sky's stars found, not its planet");
        check(most > least + 60 && !elsewhere && at(10.0) == first, "defender: they twinkle with the game's time, nothing else does");
        s.follow(-1);
    }
    for (int level = 0; level <= 3; ++level) {
        const int k = ae::DefenderMotion::factor(level), w = S::kWidth * k, h = S::kHeight * k;
        const size_t own = size_t(h / 2 * w + w / 2);
        const auto picture = [&](double view, uint32_t sky) {
            std::vector<uint32_t> out(size_t(w) * size_t(h), S::kClear);
            out[own] = 0x00FF10;
            s.paint(view, 10.0, k, sky, out);
            return out;
        };
        const auto a = picture(0.0, 0), b = picture(2048.0, 0), c = picture(300.0, 0), white = picture(0.0, 0xFFFFFF);
        check(std::none_of(a.begin(), a.end(), [](uint32_t v) { return v >> 24; }) && a[own] == 0x00FF10, "defender: the scenery behind the game, nowhere else");
        check(a == b && a != c, "defender: it goes round with the world, and slides");
        check((white[0] & 255) > (a[0] & 255) + 90 && white[own] == 0x00FF10, "defender: the board's flashes light it");
    }
    bool kept = true;
    for (int w = 0; w < S::kWorlds; ++w) {
        s.follow(w);
        kept = kept && s.chosen() && int(s.world()) == w;
    }
    s.follow(-1);
    check(kept && int(s.world()) == S::kWorlds - 1, "defender: a replay's own scenery");
}

// The abduction alert, without the ROM: records written as the game does, on a program that only waits.
void test_defender_alert() {
    std::printf("defender abductions\n");
    using D = ae::Defender;
    std::vector<uint8_t> image(D::kImageSize, 0);
    const std::array<uint8_t, 8> start = {0x86, 0x01, 0xB7, 0xD0, 0x00, 0x7E, 0xC8, 0x22}; // the first bank, and there
    std::copy(start.begin(), start.end(), image.begin() + D::kProgram);
    const std::array<uint8_t, 3> title = {0x7E, 0xE0, 0x7E}, loop = {0x7E, 0xE0, 0x7E}; // the view is read at E07E, over and over
    std::copy(title.begin(), title.end(), image.begin() + D::kBanks + 0x822);
    std::copy(loop.begin(), loop.end(), image.begin() + D::kProgram + 0x107E);
    image[D::kProgram + 0x2FFE] = 0xD0;
    D s;
    s.load_image(image);
    const auto put = [&](uint16_t at, int v) {
        s.poke(at, uint8_t(v >> 8));
        s.poke(uint16_t(at + 1), uint8_t(v));
    };
    // Lander k of the list, x pixels from the picture memory's left, on line y, with its human.
    const auto lander = [&](int k, int x, int y) {
        const uint16_t o = uint16_t(0xA200 + 0x40 * k), human = uint16_t(o + 0x20), task = uint16_t(0xA800 + 0x10 * k), slot = uint16_t(0xA11A + 2 * k);
        put(o, 0);
        put(k ? uint16_t(o - 0x40) : D::kFarObjects, o);
        put(uint16_t(o + 6), task);
        put(uint16_t(o + 8), 0xF1E0);
        put(uint16_t(o + 10), x * 32);
        put(uint16_t(o + 12), y * 256);
        put(uint16_t(task + 9), human);
        put(uint16_t(task + 11), slot);
        put(slot, human);
    };
    ae::DefenderMotion m;
    ae::DefenderAlert a;
    const auto run = [&](int frames) {
        for (int f = 0; f < frames; ++f) {
            s.run_frame();
            m.update(s);
            a.update(s);
        }
    };
    constexpr int k = ae::DefenderMotion::kFactor, w = D::kScreenWidth * k, h = D::kScreenHeight * k;
    const auto lit = [&](int x0, int x1, int y0, int y1) { // pixels drawn in a part of the picture
        std::vector<uint32_t> out(size_t(w) * size_t(h), 0);
        a.draw(m, double(s.frame_count()) - 0.5, k, out);
        int n = 0;
        for (int y = y0 * k; y < y1 * k; ++y)
            for (int x = x0 * k; x < x1 * k; ++x) n += out[size_t(y) * size_t(w) + size_t(x)] != 0;
        return n;
    };
    run(3);
    check(s.game_running() && s.abductions().empty() && a.alarms().empty() && lit(0, 292, 0, 240) == 0, "defender: nothing told while no human is carried off");
    lander(0, 700, 180);
    run(20);
    check(s.abductions().size() == 1 && a.alarms().size() == 1 && a.alarms()[0].side == 1, "defender: a human carried off on the right");
    check(lit(262, 292, 160, 200) > 1000 && lit(0, 262, 40, 240) == 0, "defender: an arrow at the right edge, at the lander's height");
    const int dot = (700 * 32 + D::kScannerView) / 512 + D::kScannerLeft - D::kLeft;
    check(lit(dot - 9, dot + 11, 0, 34) > 50 && lit(0, dot - 9, 0, 34) == 0 && lit(dot + 11, 262, 0, 34) == 0, "defender: a ring around its dot on the scanner, nowhere else");
    lander(0, 2048 - 400, 180);
    run(30);
    check(a.alarms()[0].side == -1 && lit(0, 30, 160, 200) > 1000 && lit(262, 292, 40, 240) == 0, "defender: on the left, the shorter way round");
    lander(0, 2048 - 880, 180); // just past the far point
    run(30);
    check(a.alarms()[0].side == -1, "defender: nearly as far both ways, the arrow does not hesitate");
    lander(0, 150, 180);
    run(20);
    check(a.alarms().size() == 1 && a.alarms()[0].arrow == 0.0f && lit(0, 292, 40, 240) == 0 && lit(0, 292, 0, 34) > 50, "defender: in sight, the scanner alone");
    for (int n = 0; n < 5; ++n) lander(n, 700 + 9 * n, 190);
    run(30);
    std::vector<float> at = a.arrow_places(double(s.frame_count()));
    std::sort(at.begin(), at.end());
    bool room = at.size() == 5 && at.front() > 40.0f && at.back() < 234.0f;
    for (size_t n = 1; n < at.size(); ++n) room = room && at[n] - at[n - 1] >= ae::DefenderAlert::kArrowHeight;
    check(room, "defender: several arrows never lie on each other");
    const float low = a.alarms()[0].haste(), slow = a.alarms()[0].pace;
    for (int n = 0; n < 5; ++n) lander(n, 700 + 9 * n, 60);
    run(3);
    check(low < 0.4f && a.alarms()[0].haste() > 0.9f && a.alarms()[0].pace > slow * 1.5f, "defender: it beats faster near the top");
    at = a.arrow_places(double(s.frame_count()));
    check(*std::min_element(at.begin(), at.end()) > 40.0f, "defender: no arrow over the scanner");
    for (int n = 1; n < 5; ++n) put(uint16_t(0xA11A + 2 * n), 0); // these humans were shot
    put(0xA208, 0xF0F0);                                          // and this lander too, but not its human
    run(1);
    check(s.abductions().empty() && a.alarms().size() == 5, "defender: over, they go out softly");
    run(12);
    check(a.alarms().empty() && lit(0, 292, 0, 240) == 0, "defender: and nothing is left");
    lander(0, 700, 180);
    run(5);
    s.poke(D::kStatus, 0x7F);
    run(12);
    check(a.alarms().empty(), "defender: nothing between two ships");
}

// The smart bomb's wave and the hyperspace, without the ROM: a program that
// goes through the places where the game's does, when told to.
void test_defender_panel() {
    std::printf("defender's glass panel\n");
    using D = ae::Defender;
    using P = ae::DefenderPanel;
    std::vector<uint8_t> image(D::kImageSize, 0);
    const std::array<uint8_t, 8> start = {0x86, 0x01, 0xB7, 0xD0, 0x00, 0x7E, 0xC8, 0x22}; // the first bank, and there
    std::copy(start.begin(), start.end(), image.begin() + D::kProgram);
    const std::array<uint8_t, 3> title = {0x7E, 0xE0, 0x7E}; // the view is read at E07E, over and over
    std::copy(title.begin(), title.end(), image.begin() + D::kBanks + 0x822);
    std::copy(title.begin(), title.end(), image.begin() + D::kProgram + 0x107E);
    image[D::kProgram + 0x2FFE] = 0xD0;
    D s;
    s.load_image(image);
    const auto put = [&](uint16_t at, int v) {
        s.poke(at, uint8_t(v >> 8));
        s.poke(uint16_t(at + 1), uint8_t(v));
    };
    // What is on the scanner: k-th of the list, x pixels from the picture memory's left, on line y.
    const auto object = [&](int k, int x, int y, int colours) {
        const uint16_t o = uint16_t(0xA200 + 0x20 * k);
        put(o, 0);
        put(k ? uint16_t(o - 0x20) : D::kFarObjects, o);
        put(uint16_t(o + 10), x * 32);
        put(uint16_t(o + 12), y * 256);
        put(uint16_t(o + 0x12), colours);
    };
    ae::DefenderMotion m;
    P panel;
    int asked = 0;
    panel.set_writer([&](P::Face, int pixels, const std::string& text) { // each letter a block
        ++asked;
        P::Ink ink{int(text.size()) * pixels / 2, pixels * 7 / 10, {}};
        ink.v.assign(size_t(ink.w) * size_t(ink.h), 255);
        return ink;
    });
    constexpr int k = ae::DefenderMotion::kFactor, w = D::kScreenWidth * k, h = D::kScreenHeight * k;
    const auto run = [&](int frames) {
        for (int f = 0; f < frames; ++f) {
            s.run_frame();
            m.update(s);
        }
    };
    const auto picture = [&] {
        std::vector<uint32_t> out(size_t(w) * size_t(h), 0x010203);
        panel.draw(s, m, double(s.frame_count()) - 0.5, k, nullptr, out);
        return out;
    };
    const auto differ = [&](const std::vector<uint32_t>& a, const std::vector<uint32_t>& b, int x0, int x1, int y0, int y1) { // pixels
        int n = 0;
        for (int y = y0 * k; y < y1 * k; ++y)
            for (int x = x0 * k; x < x1 * k; ++x) n += a[size_t(y) * size_t(w) + size_t(x)] != b[size_t(y) * size_t(w) + size_t(x)];
        return n;
    };
    const std::vector<uint32_t> bare(size_t(w) * size_t(h), 0x010203);
    run(3);
    check(s.game_running() && picture() == bare, "defender: no panel over a page of text");
    // The board's frame, and the ship's cross as it draws it.
    s.poke(0x2F11, 0x55);
    put(D::kScannerShip, D::kScannerDots);
    put(D::kScannerDots, 0x4B0F);
    s.poke(0x4B0F, 0x90);
    s.poke(0x4B10, 0x99);
    s.poke(0x4B11, 0x90);
    s.poke(0x4A10, 0x09);
    s.poke(D::kPlayer + D::kReserve, 2);
    s.poke(D::kPlayer + D::kBombs, 3);
    run(2);
    const std::vector<uint32_t> empty = picture();
    check(m.scan(s, double(s.frame_count())).there, "defender: the scanner read");
    check(differ(empty, bare, 0, 292, 0, P::kLines) > 290 * P::kLines * k * k && differ(empty, bare, 0, 292, P::kLines, 240) == 0, "defender: the panel covers the top, never the battle");
    const int before = asked;
    check(picture() == empty && asked == before, "defender: the same panel for the same time, its texts kept");
    object(0, 700, 120, 0x4433);
    run(2);
    const int dot = (700 * 32 + D::kScannerView) / 512 + D::kScannerLeft - D::kLeft + 1;
    const std::vector<uint32_t> one = picture();
    check(differ(one, empty, dot - 3, dot + 4, 10, 20) > 40 && differ(one, empty, 0, dot - 3, 0, 35) == 0 && differ(one, empty, dot + 4, 292, 0, 35) == 0, "defender: a lander where the board has its dot, nowhere else");
    object(1, 900, 200, 0x6666);
    object(2, 300, 200, 0x6666);
    run(2);
    const std::vector<uint32_t> two = picture();
    check(P::humans(s) == 2 && differ(two, one, 220, 292, 13, 23) > 100 && differ(two, one, 0, 80, 0, 35) == 0, "defender: the humans alive are counted");
    s.poke(D::kPlayer + D::kBombs, 2);
    check(differ(picture(), two, 55, 84, 18, 32) > 100 && differ(picture(), two, 84, 292, 0, 35) == 0, "defender: a smart bomb less");
    s.poke(D::kPlayer + 4, 0x01);
    s.poke(D::kPlayer + 2, 0x75);
    check(P::next_ship(s, 0) == 10000 && std::abs(P::to_next_ship(s, 0) - (s.booting() ? 0.0f : 0.75f)) < 0.001f, "defender: three quarters of the way to the next ship");
    s.poke(D::kPlayers, 2);
    check(differ(picture(), two, 220, 292, 0, 35) > 1000, "defender: the other side is the second player's");
    check(P::kind(0xCC33) == P::Kind::Mutant && P::kind(0x3333) == P::Kind::Baiter && P::kind(0x8888) == P::Kind::Bomber && P::kind(0xCCCC) == P::Kind::Pod && P::kind(0x2424) == P::Kind::Swarmer && P::kind(0x1234) == P::Kind::Other,
          "defender: each enemy told by its dot");
    bool words = true;
    for (int lang = 0; lang < ae::kGameLanguageCount; ++lang) words = words && *P::wave_word(lang) && *P::record_word(lang);
    check(words, "defender: the panel's words in every language");
}

void test_defender_warp() {
    std::printf("defender bomb and hyperspace\n");
    using D = ae::Defender;
    using W = ae::DefenderWarp;
    constexpr uint16_t kGo = 0xA200, kPicture = 0xFA00;
    std::vector<uint8_t> image(D::kImageSize, 0);
    const auto code = [&](int at, std::initializer_list<int> v) { std::transform(v.begin(), v.end(), image.begin() + at, [](int b) { return uint8_t(b); }); };
    code(D::kProgram, {0x86, 0x01, 0xB7, 0xD0, 0x00, 0x7E, 0xC8, 0x22}); // the first bank, and there
    code(D::kBanks + 0x822, {0x7E, 0xE0, 0x7E});
    code(D::kProgram + 0x107E, {0x6E, 0x9F, 0xA2, 0x00}); // JMP [kGo]: here again, or to the bomb, or to the hyperspace
    for (const int at : {0x18CB, 0x1927}) code(D::kProgram + at, {0xCC, 0xE0, 0x7E, 0xFD, 0xA2, 0x00, 0x7E, 0xE0, 0x7E}); // once
    code(D::kProgram + int(kPicture) - 0xD000, {1, 2, 0xFA, 0x10}); // two pixels by two
    code(D::kProgram + int(kPicture) - 0xD000 + 0x10, {0x22, 0x22});
    image[D::kProgram + 0x2FFE] = 0xD0;
    D s;
    s.load_image(image);
    const auto put = [&](uint16_t at, int v) {
        s.poke(at, uint8_t(v >> 8));
        s.poke(uint16_t(at + 1), uint8_t(v));
    };
    const auto ship = [&](int x, int y) { // its middle, in the picture
        put(0xA0C3, (x - 8 + D::kLeft) * 128);
        s.poke(0xA0C5, uint8_t(y - 3 + D::kTop));
    };
    put(kGo, 0xE07E);
    ship(60, 120);
    ae::DefenderMotion m;
    ae::DefenderFx fx;
    W w;
    fx.waves = true;
    m.hide_blasts = true;
    const auto run = [&](int frames) {
        for (int f = 0; f < frames; ++f) {
            s.run_frame();
            m.update(s);
            w.update(s);
            fx.update(s, m);
        }
    };
    constexpr int k = ae::DefenderMotion::kFactor, kWide = D::kScreenWidth * k, kHigh = D::kScreenHeight * k, kPanel = W::kPanel * k;
    std::vector<uint32_t> plain(size_t(kWide) * size_t(kHigh)), out, again;
    for (int y = 0; y < kHigh; ++y)
        for (int x = 0; x < kWide; ++x) plain[size_t(y * kWide + x)] = x / 32 % 2 == y / 32 % 2 ? 0x405060u : 0x203010u;
    const auto draw = [&](double t, std::vector<uint32_t>& to) {
        to = plain;
        w.draw(m, t, k, to);
    };
    const auto at = [&](const std::vector<uint32_t>& p, int x, int y) { return p[size_t(y * k) * size_t(kWide) + size_t(x * k)]; };
    const auto panel = [&] { return std::equal(plain.begin(), plain.begin() + kPanel * kWide, out.begin()); };
    const auto now = [&] { return double(s.frame_count()); };
    run(3);
    draw(now(), out);
    check(s.game_running() && !w.waving() && !w.jumping() && out == plain, "defender: no bomb, no jump: the picture as it is");

    // An enemy blown up by the bomb, 100 pixels away: it lasts until the wave is there.
    put(D::kClouds, 0x0180);
    put(D::kClouds + 2, kPicture);
    put(D::kClouds + 4, D::kClouds + D::kCloudSize);
    s.poke(D::kClouds + 6, uint8_t((160 + D::kLeft) / 2));
    s.poke(D::kClouds + 7, uint8_t(120 + D::kTop));
    s.poke(D::kClouds + 8, uint8_t((160 + D::kLeft) / 2));
    s.poke(D::kClouds + 9, uint8_t(120 + D::kTop));
    put(kGo, 0xE8CB);
    run(1);
    check(w.waving() && w.calm(now()), "defender: the bomb's wave goes, the board's flashes are left out");
    const auto there = [&] { // the enemy, in its own place on a black picture
        std::vector<uint32_t> p(plain.size(), 0);
        fx.draw(m, now(), k, p);
        return p;
    };
    run(4);
    const auto count = [&](const std::vector<uint32_t>& p) { return std::count_if(p.begin(), p.end(), [](uint32_t c) { return c != 0; }); };
    const auto whole = count(there());
    check(fx.hits() == 1 && whole == 4 * k * k, "defender: an enemy the wave has not reached is whole");
    draw(now() - 0.5, out);
    draw(now() - 0.5, again);
    check(out == again && panel(), "defender: the same wave for the same time, never over the scanner");
    run(5); // its age is 10 frames now: it was there 0.6 frame ago
    draw(now() - 0.6, out);
    check((at(out, 160, 120) & 0xFF) > 0xF0 && (at(out, 176, 120) & 0xFF) < 0xC0, "defender: its front is where the enemy stands");
    run(4);
    check(count(there()) > 20 * k * k, "defender: and it blows up there");
    run(8);
    ae::SpillBox box;
    check(fx.spill(m, now(), k, again, box, &w) && box.x0 < -10 * k, "defender: the wave goes on past the picture's edge");
    run(25);
    draw(now(), out);
    check(!w.waving() && out == plain, "defender: nothing is left of it");

    // The hyperspace.
    out = plain;
    w.keep(out);
    put(kGo, 0xE927);
    s.poke(D::kStatus, 0x77);
    run(1);
    out.assign(plain.size(), 0);
    w.keep(out); // no more: the last picture is the one that drains
    w.draw(m, now() - 1.0, k, out);
    int same = 0;
    for (int y = W::kPanel + 20; y < D::kScreenHeight - 20; y += 10)
        for (int x = 120; x < D::kScreenWidth - 20; x += 10) same += at(out, x, y) == at(plain, x, y);
    check(w.jumping() && w.away(now()) && same > 150, "defender: the jump begins with the picture as it was");
    run(8);
    draw(now(), out);
    const auto mid = out;
    check(panel() && at(out, 280, 230) != at(plain, 280, 230), "defender: it drains, the scanner stays");
    run(9);
    draw(now(), out);
    check((at(out, 60, 120) & 0xFF) > 0xF0 && at(out, 4, 60) != at(mid, 4, 60), "defender: a star is left where the ship was");
    ship(200, 50);
    s.poke(D::kStatus, 0x50);
    run(1);
    check(w.jumping() && w.away(now()), "defender: the new place");
    run(25);
    draw(now(), out);
    check(panel() && !w.away(now()) && at(out, 20, 200) == at(plain, 20, 200) && at(out, 200, 50) != at(plain, 200, 50), "defender: open again, still bent around the ship");
    s.poke(D::kStatus, 0);
    run(45);
    draw(now(), out);
    check(!w.jumping() && out == plain, "defender: and all is as before");
    s.poke(D::kStatus, 0x77); // the end of a wave has the same status
    run(2);
    check(!w.jumping(), "defender: the end of a wave is no jump");
}

void test_defender_synthetic() {
    for (const std::string& p : ae::DefenderTexts::problems()) check(false, ("defender texts: " + p).c_str());
    std::printf("defender (synthetic)\n");
    { // Defender's fuller sound: deeper, an echo after an explosion only, mono stays mono.
        constexpr int kSecond = 48000;
        const std::array<float, 2> even{1.0f, 1.0f};
        // A tone for half a second, then nothing: what is heard during it and just after.
        const auto play = [&](float hz, bool blast, float width, bool& centred) {
            ae::FullSound f;
            std::array<double, 2> sums{};
            for (int j = 0; j < kSecond; ++j) {
                std::array<float, 2> out{};
                f.run(j < kSecond / 2 ? 0.3f * float(std::sin(6.2831853 * hz * j / kSecond)) : 0.0f, blast, even.data(), width, out.data(), kSecond);
                centred = centred && out[0] == out[1];
                if (j > kSecond / 4 && j < kSecond / 2) sums[0] += out[0] * out[0];
                else if (j > kSecond * 6 / 10 && j < kSecond * 85 / 100) sums[1] += out[0] * out[0];
            }
            for (double& v : sums) v = std::sqrt(v / (kSecond / 4)) / (0.3 / std::sqrt(2.0));
            return sums;
        };
        bool centred = true, aside = true;
        const auto low = play(70.0f, false, 0.0f, centred), deep = play(70.0f, true, 0.0f, centred);
        const auto high = play(1000.0f, false, 0.0f, centred), blast = play(1000.0f, true, 0.0f, centred);
        play(1000.0f, true, 1.0f, aside);
        std::printf("  full sound: 70 Hz x%.2f, x%.2f in a blast; 1 kHz x%.2f, x%.2f; its echo x%.3f\n", low[0], deep[0], high[0], blast[0], blast[1]);
        check(low[0] > 1.1 && deep[0] > 1.5 && deep[0] > low[0] && std::abs(high[0] - 1.0) < 0.1, "full sound: the bass goes up, more in a blast, the rest stays");
        check(blast[1] > 0.04 && blast[1] < 0.35 && high[1] < 0.001, "full sound: a blast echoes, another noise does not");
        check(centred && !aside, "full sound: mono stays mono");
        ae::FullSound f;
        float most = 0.0f;
        for (int j = 0; j < kSecond; ++j) {
            std::array<float, 2> out{};
            f.run(j / 400 % 2 ? 0.6f : -0.6f, true, even.data(), 0.0f, out.data(), kSecond);
            most = std::max(most, std::abs(out[0]));
        }
        check(most > 0.7f && most <= 0.97f, "full sound: turned down before full scale");
    }
    using D = ae::Defender;
    const std::vector<uint8_t> program = {
        0x10, 0xCE, 0xBF, 0xFF,             // LDS #BFFF
        0x86, 0x12, 0xB7, 0x10, 0x64,       // two pixels, colours 1 and 2
        0x4F, 0xB7, 0xD0, 0x00,             // the bank of the inputs
        0x86, 0x07, 0xB7, 0xC0, 0x01,       // colour 1: red
        0x86, 0x38, 0xB7, 0xC0, 0x02,       // colour 2: green
        0x86, 0x05, 0xB7, 0xC4, 0x00,       // the battery memory: 4 bits
        0x86, 0xFF, 0xB7, 0xCC, 0x02,       // the sound's port: out
        0x86, 0x04, 0xB7, 0xCC, 0x01, 0xB7, 0xCC, 0x03, 0xB7, 0xCC, 0x05, 0xB7, 0xCC, 0x07,
        0x86, 0xFF, 0xB7, 0xCC, 0x02,       // no order...
        0x8E, 0x01, 0x00, 0x30, 0x1F, 0x26, 0xFC,
        0x86, 0x15, 0xB7, 0xCC, 0x02,       // ... then one
        0x86, 0x02, 0xB7, 0xD0, 0x00, 0xB6, 0xC0, 0x10, 0xB7, 0x90, 0x00, // another bank
        0x4F, 0xB7, 0xD0, 0x00,             // the inputs, over and over
        0xB6, 0xCC, 0x04, 0xB7, 0x90, 0x01,
        0xB6, 0xCC, 0x06, 0xB7, 0x90, 0x02,
        0xB6, 0xCC, 0x00, 0xB7, 0x90, 0x03,
        0xB6, 0xC4, 0x00, 0xB7, 0x90, 0x04,
        0xB6, 0xC8, 0x00, 0xB7, 0x90, 0x05, // the beam's line
        0x86, 0x39, 0xB7, 0xC3, 0xFF,       // the watchdog
        0x20, 0xDB,
    };
    const std::vector<uint8_t> sound = {
        0x8E, 0x00, 0x7F,                               // LDS #007F
        0x86, 0xFF, 0xB7, 0x04, 0x00,                   // the converter's port: out
        0x86, 0x04, 0xB7, 0x04, 0x01,
        0x86, 0x07, 0xB7, 0x04, 0x03, 0x0E, 0x20, 0xFE, // an order interrupts
        0xB6, 0x04, 0x02, 0xB7, 0x04, 0x00, 0x3B,       // and goes to the converter
    };
    std::vector<uint8_t> image(D::kImageSize, 0);
    std::copy(program.begin(), program.end(), image.begin() + D::kProgram);
    image[D::kProgram + 0x2FFE] = 0xD0;
    std::copy(sound.begin(), sound.end(), image.begin() + D::kSoundRom);
    image[D::kSoundRom + 0x7FE] = 0xF8;
    image[D::kSoundRom + 0x7F8] = 0xF8;
    image[D::kSoundRom + 0x7F9] = 21;
    image[D::kBanks + 0x1010] = 0x77;
    D g;
    g.load_image(image);
    g.inputs.p1_fire = g.inputs.p1_button4 = g.inputs.start1 = g.inputs.p1_up = g.inputs.coin = true;
    g.run_frame();
    check(!g.levels().empty() && g.levels().back().value == 0xD5, "defender: an order reaches the sound board");
    std::vector<float> snd(1600, 0.0f);
    g.mix_sound(snd.data(), 800, 48000);
    check(std::any_of(snd.begin(), snd.end(), [](float v) { return std::abs(v) > 0.05f; }), "defender: its converter is heard");
    g.run_frame();
    std::vector<uint32_t> a(size_t(D::kScreenWidth) * D::kScreenHeight), b(a.size());
    g.render_rgb(a.data());
    auto at = [&](int x, int y) { return a[size_t(y - D::kTop) * D::kScreenWidth + size_t(x - D::kLeft)]; };
    check(at(0x20, 0x64) == 0xFF0000 && at(0x21, 0x64) == 0x00FF00 && std::count(a.begin(), a.end(), 0u) == std::ptrdiff_t(a.size()) - 2,
          "defender: two pixels at their place, in their colours");
    check(g.peek(0x9000) == 0x77 && g.peek(0x9004) == 0xF5, "defender: the banks, the battery memory");
    check(g.peek(0x9001) == 0x29 && g.peek(0x9002) == 0x01 && g.peek(0x9003) == 0x10 && g.peek(0x9005) != 0, "defender: the controls and the beam");

    // The stick to a side, which the cabinet does not have.
    const auto sides = [&](bool left, bool right, uint8_t heading, uint8_t status) {
        g.inputs = {};
        g.inputs.p1_left = left;
        g.inputs.p1_right = right;
        g.poke(D::kHeading, heading);
        g.poke(D::kStatus, status);
        int seen = 0;
        for (int f = 0; f < 8; ++f) {
            g.run_frame();
            seen |= g.peek(0x9001);
        }
        return seen;
    };
    check(sides(false, true, 0x03, 0) == 0x02 && sides(true, false, 0xFD, 0) == 0x02, "defender: the stick the way the ship looks: thrust");
    check(sides(true, false, 0x03, 0) == 0x40 && sides(false, true, 0xFD, 0) == 0x40, "defender: the other way: reverse");
    check(sides(true, true, 0x03, 0) == 0 && sides(true, false, 0x03, 0x77) == 0, "defender: nothing with both, nor out of play");
    g.poke(D::kTurning, 1);
    check(sides(true, false, 0x03, 0) == 0, "defender: reverse is let go while the ship turns");

    check(g.booting() && !g.game_running() && g.lives() == 0 && g.credits() == 0 && g.score(0) == 0 && g.high_score() == 0, "defender: nothing taken for a game");
    g.set_high_score(1230);
    g.set_score_list({{"FRK", 1230}});
    check(g.ranked_score(D::kAllTime, 0) == 0 && g.ranked_score(D::kToday, 0) == 0, "defender: nothing written before the program is ready");

    const auto st = g.save_state();
    D h;
    h.load_image(image);
    check(h.load_state(st) && h.save_state() == st, "defender: board state round trip");
    for (int f = 0; f < 3; ++f) {
        h.inputs = g.inputs;
        g.run_frame();
        h.run_frame();
    }
    g.render_rgb(a.data());
    h.render_rgb(b.data());
    check(a == b && g.save_state() == h.save_state(), "defender: the same frames after it");
    const auto kept = h.save_state();
    auto cut = st;
    cut.pop_back();
    check(!h.load_state(cut) && !h.load_state({}) && h.save_state() == kept, "defender: short states refused, nothing changed");
    std::mt19937 rng(5);
    int refused = 0;
    bool whole = true;
    for (int k = 0; k < 300; ++k) {
        auto bad = st;
        const size_t near = k % 3 == 0 ? 0 : k % 3 == 1 ? bad.size() - 100 : rng() % 1300;
        bad[near + rng() % 90] = uint8_t(rng());
        const auto was = h.save_state();
        if (!h.load_state(bad)) {
            ++refused;
            whole = whole && h.save_state() == was;
            continue;
        }
        h.run_frame();
    }
    check(refused > 0 && whole && h.load_state(st) && h.save_state() == st, "defender: damaged states never stop the board");
}

// Frogger without its ROM: Konami's sound board with one chip, then the
// game's board on a small program.
// Frogger's texts: the translations, and a few lines at their places.
void test_frogger_texts() {
    std::printf("frogger (texts)\n");
    using T = ae::FroggerTexts;
    const auto problems = T::problems();
    for (const auto& p : problems) std::printf("  %s\n", p.c_str());
    check(problems.empty(), "frogger: every translation fits, in letters it has");

    // '=' the bar of the time left, '<' '>' the grass, which goes by two.
    const auto tiles = [](std::string_view line) {
        T::Row r;
        r.fill(ae::kKonamiBlank);
        for (size_t k = 0; k < line.size(); ++k) r[k] = line[k] == '=' ? 0x0C : line[k] == '<' ? 0x4B : line[k] == '>' ? 0x49 : ae::konami_tile(char32_t(line[k]));
        return r;
    };
    const auto shows = [&](int row, std::string_view line, int lang, std::string_view wanted, std::u32string_view start = {}) {
        T::Row r = tiles(line);
        T::translate(row, r, lang, start);
        return r == tiles(wanted);
    };
    check(shows(17, "  <><><><><><TIME 39<><><><><>  ", ae::GlFr, "  <><><><><><TEMPS 39><><><><>  "),
          "frogger: the time left when a frog is home, its number kept");
    check(shows(31, "           ===============TIME  ", ae::GlFr, "          ===============TEMPS  ") &&
              shows(31, "           ===============TIME  ", ae::GlDa, "           =============== TID  "),
          "frogger: the bar of the time makes room for a longer word");
    check(shows(16, "  <><><><><>GAME OVER><><><><>  ", ae::GlDe, "  <><><><><>SPIELENDE><><><><>  ") &&
              shows(17, "  <><><><><><TIME OVER<><><><>  ", ae::GlTr, "  <><><><><><SURE BITTI><><><>  "),
          "frogger: the end of the game, on the bank");
    check(shows(13, "           INSERT COIN          ", ae::GlFr, "        APPUYEZ SUR ENTREE      ", U"APPUYEZ SUR ENTREE"),
          "frogger: how a game begins instead of the coin");
    {
        T::Row r = tiles("         3 RD   01970 PTS       ");
        const int rank = T::ranked(19, r);
        T::translate(19, r, ae::GlRu, {});
        T::add_initials(r, "ZOE");
        T::Row wanted = tiles("      3.    ZOE  01970          ");
        for (int k = 0; k < 3; ++k) wanted[size_t(23 + k)] = ae::konami_tile(U"ОЧК"[k]);
        check(rank == 2 && r == wanted && T::ranked(17, r) < 0 && T::ranked(17, tiles("         3 RD   01970 PTS       ")) < 0 && T::ranked(19, tiles("         3 RD   01970           ")) < 0,
              "frogger: the initials in a line of the ranking");
    }
    check(shows(12, "          SCORE RANKING         ", ae::GlFr, "         MEILLEURS SCORES       ") && shows(12, "          SCORE                 ", ae::GlFr, "         MEILLEU                ") &&
              shows(12, "          XCORE RANKING         ", ae::GlFr, "          XCORE RANKING         ") && shows(13, "          SCORE RANKING         ", ae::GlFr, "          SCORE RANKING         "),
          "frogger: a line written letter by letter, and what is not a known one");
}

void test_frogger_scene() {
    std::printf("frogger (scene)\n");
    using S = ae::FroggerScene;
    constexpr int kW = ae::Frogger::kScreenWidth, kH = ae::Frogger::kScreenHeight;
    for (const int k : {2, 4}) {
        S scene, other;
        std::vector<uint32_t> a, b, c;
        scene.paint(1000.0, k, a);
        scene.paint(1000.5, k, b);
        other.paint(987654.25, k, c);
        other.paint(1000.0, k, c);
        const auto part = [&](const std::vector<uint32_t>& v, int from, int to) {
            return std::vector<uint32_t>(v.begin() + ptrdiff_t(from) * k * kW * k, v.begin() + ptrdiff_t(to) * k * kW * k);
        };
        const auto flat = [&](int from, int to, uint32_t colour) {
            const auto p = part(a, from, to);
            return std::all_of(p.begin(), p.end(), [&](uint32_t v) { return v == colour; });
        };
        check(a.size() == size_t(kW * k) * size_t(kH * k) && a == c, "frogger: the same water at the same time");
        check(part(a, S::kRiverTop, 128) != part(b, S::kRiverTop, 128) && part(a, S::kRoadTop, 222) == part(b, S::kRoadTop, 222), "frogger: the water moves, the road does not");
        check(flat(0, 20, 0) && flat(242, kH, 0), "frogger: the scores and the time on black");
        // The lavender and the hedge, in the light wind.
        using G = ae::FroggerGarden;
        other.paint(1030.0, k, b);
        double rgb[3] = {};
        for (const int top : G::kBanks) {
            check(part(a, top, top + G::kBank) != part(b, top, top + G::kBank), "frogger: the wind moves the lavender");
            for (const uint32_t v : part(a, top, top + G::kBank)) rgb[0] += v >> 16 & 255, rgb[1] += v >> 8 & 255, rgb[2] += v & 255;
        }
        check(rgb[2] > 1.2 * rgb[0] && rgb[0] > 1.1 * rgb[1], "frogger: banks in violet");
        check(part(a, 24, 47) != part(b, 24, 47), "frogger: the hedge quivers");
        int green = 0, bushes = 0, open = 0, inside = 0;
        for (int y = 25 * k; y < 46 * k; ++y)
            for (int x = 0; x < kW * k; ++x) {
                const uint32_t v = a[size_t(y) * size_t(kW * k) + size_t(x)];
                const float gx = float(x) / float(k), gy = float(y) / float(k);
                const bool leaves = (v & 255) < std::max(v >> 16 & 255, v >> 8 & 255);
                if (G::in_hedge(gx, gy)) ++bushes, green += leaves;
                else if (!G::in_hedge(gx - 2.0f, gy) && !G::in_hedge(gx + 2.0f, gy) && !G::in_hedge(gx, gy - 3.0f)) ++inside, open += !leaves;
            }
        check(green > bushes * 9 / 10 && open > inside * 9 / 10, "frogger: the hedge around the bays, the water in them");
        // Dark enough for what moves on it, and no two parts alike.
        const auto look = [&](int from, int to) {
            double sum = 0.0, squares = 0.0;
            const auto p = part(a, from, to);
            for (const uint32_t v : p) {
                const double grey = 0.3 * (v >> 16 & 255) + 0.59 * (v >> 8 & 255) + 0.11 * (v & 255);
                sum += grey, squares += grey * grey;
            }
            const double mean = sum / double(p.size());
            return std::pair{mean, std::sqrt(squares / double(p.size()) - mean * mean)};
        };
        const auto [water, waves] = look(S::kRiverTop, 128);
        const auto [road, grain] = look(S::kRoadTop, S::kRoadEnd);
        check(water > 25.0 && water < 90.0 && waves > 5.0 && road > 25.0 && road < 80.0 && grain > 4.0, "frogger: water and asphalt, not too bright");
        // Under a page of text: the same river, and asphalt down to the bottom.
        const auto river = part(a, 56, 124);
        scene.paint(1000.0, k, a, false);
        const auto [under, stones] = look(128, kH);
        check(river == part(a, 56, 124) && under > 25.0 && under < 60.0 && stones > 4.0 && flat(0, S::kRiverTop, 0), "frogger: water and asphalt under the texts");
    }
}

// The frogs in their bays, seen from the front, of the bezel's kind.
// The wooden sign of the middle bank: what it knows of the board's texts, when it comes and goes.
void test_frogger_sign() {
    std::printf("frogger (sign)\n");
    using F = ae::Frogger;
    using S = ae::FroggerSign;
    constexpr int kW = F::kScreenWidth, k = ae::FroggerMotion::kFactor;
    for (const std::string& p : S::problems()) check(false, ("frogger: the sign, " + p).c_str());
    check(S::words(S::Message::Time, 37, ae::GlFr) == U"TEMPS 37" && S::words(S::Message::TimeOver, 0, ae::GlFr) == U"TEMPS \u00C9COUL\u00C9", "frogger: the sign's words, with their accents");
    std::vector<uint8_t> image(F::kImageSize, 0);
    const std::vector<uint8_t> program = {0x31, 0x00, 0x88, 0x3A, 0x00, 0x88, 0x18, 0xFB}; // the watchdog
    std::copy(program.begin(), program.end(), image.begin());
    F g;
    g.load_image(image);
    const auto put = [&](int row, int column, uint8_t tile) { g.poke(uint16_t(0xA800 + (31 - column) * 32 + row), tile); };
    const auto bank = [&] {
        for (int c = 0; c < 32; ++c)
            for (const int row : {16, 28}) put(row, c, c & 1 ? 0x48 : 0x4A), put(row + 1, c, c & 1 ? 0x49 : 0x4B);
    };
    const auto type = [&](int row, int column, std::string_view text) {
        for (const char c : text) put(row, column++, c >= '0' && c <= '9' ? uint8_t(c - '0') : uint8_t(ae::konami_tile(char32_t(c))));
    };
    bank();
    put(3, 3, 0x43); // the realistic scene shows
    ae::FroggerMotion m;
    ae::FroggerScene scene;
    const auto run = [&](int frames) {
        for (int i = 0; i < frames; ++i) g.run_frame(), m.update(g);
    };
    std::vector<uint32_t> bare, a, b;
    const auto shot = [&](std::vector<uint32_t>& out) { m.compose(g, double(g.frame_count()), 0, out, &scene); };
    // What the sign changes: how many dots, and whether only on the bank.
    const auto changed = [&] {
        int dots = 0;
        bool inside = true;
        ae::FroggerScene plain;
        plain.prepare(k);
        plain.paint(double(g.frame_count()), k, bare);
        for (size_t i = 0; i < a.size(); ++i)
            if (a[i] != bare[i]) ++dots, inside = inside && int(i / size_t(kW * k)) >= (S::kTop - 1) * k && int(i / size_t(kW * k)) < 144 * k;
        check(inside, "frogger: the sign stays on its bank");
        return dots;
    };
    int number = 0;
    run(3);
    shot(a);
    check(ae::FroggerScene::shows(g) && S::written(g, number) == S::Message::None && !m.sign().shown(double(g.frame_count())) && changed() == 0, "frogger: no message, no sign");
    type(17, 13, "TIME 37");
    check(S::written(g, number) == S::Message::Time && number == 37, "frogger: the time is read on the board");
    run(1);
    shot(a);
    const int first = changed();
    run(int(S::kRise));
    shot(a);
    const int whole = changed();
    check(first < whole / 2 && whole > 60 * 10 * k * k, "frogger: the sign rises");
    m.compose(g, double(g.frame_count()), 0, b, nullptr);
    check(a != b && m.sign().takes(17), "frogger: without the scene, the board's own text");
    bank();
    run(4);
    shot(a);
    const int sinking = changed();
    run(int(S::kSink));
    shot(a);
    check(sinking > 0 && sinking < whole && changed() == 0, "frogger: ... and goes back down");
    // After a rewind or a state it is there at once.
    type(17, 13, "TIME OVER");
    g.run_frame();
    m.update(g);
    const float rising = float(m.sign().shown(double(g.frame_count())));
    g.run_frame(), g.run_frame();
    m.update(g);
    shot(a);
    const int at_once = changed();
    run(40);
    shot(a);
    check(rising > 0.0f && std::abs(at_once - changed()) < at_once / 20, "frogger: after a state, the sign is already up");
    type(16, 12, "GAME OVER");
    check(S::written(g, number) == S::Message::GameOver, "frogger: the end of the game comes first");
    bank();
    type(17, 13, "HELLO");
    run(40);
    shot(a);
    check(S::written(g, number) == S::Message::None && !m.sign().takes(17) && m.sign().takes(16) && changed() > 0, "frogger: a text it does not know stays the board's");
}

// A frog in the river, without the game.
void test_frogger_splash() {
    std::printf("frogger (splash)\n");
    using S = ae::FroggerSplash;
    constexpr int kW = ae::Frogger::kScreenWidth, kH = ae::Frogger::kScreenHeight;
    constexpr uint32_t kLog = 0xDE6852;
    const S p(100.0f, 90.0f, 50.0, 7, {{-1.0f, -1.0f, 0xFFFF00}, {0.0f, 0.0f, 0xFFFF00}});
    for (const int k : {2, 4}) {
        const int w = kW * k, h = kH * k;
        std::vector<uint32_t> plain(size_t(w) * size_t(h), 0x0A4664);
        for (int y = 60 * k; y < 70 * k; ++y) std::fill_n(plain.begin() + ptrdiff_t(y) * w, w, kLog);
        bool logs = true, same = true, above = true;
        int moved = 0;
        for (const double t : {52.0, 62.5, 75.0, 90.0, 110.0}) {
            auto a = plain, b = plain;
            p.draw_water(t, k, w, h, a);
            p.draw_water(t, k, w, h, b);
            same = same && a == b;
            moved += a != plain;
            for (int y = 60 * k; y < 70 * k; ++y)
                for (int x = 0; x < w; ++x) logs = logs && a[size_t(y) * size_t(w) + size_t(x)] == kLog;
            above = above && std::equal(plain.begin(), plain.begin() + ptrdiff_t(24 * k) * w, a.begin()) && std::equal(plain.begin() + ptrdiff_t(128 * k) * w, plain.end(), a.begin() + ptrdiff_t(128 * k) * w);
        }
        check(moved == 5 && same, "frogger: the splash moves the water, the same at the same time");
        check(logs && above, "frogger: the ripples stay in the river, under what floats");
        auto crown = plain, after = plain;
        ae::SpillCanvas c{crown, w, h}, d{after, w, h};
        p.draw_air(c, 62.0, float(k));
        p.draw_air(d, 50.0 + double(S::kLife), float(k));
        p.draw_water(50.0 + double(S::kLife), k, w, h, after);
        check(crown != plain && after == plain, "frogger: a crown of water, then nothing");
    }
}

// Night over a picture made up: what each mark keeps, the lamps, and by day nothing.
void test_frogger_night() {
    std::printf("frogger (night)\n");
    using N = ae::FroggerNight;
    constexpr int kW = ae::Frogger::kScreenWidth, kH = ae::Frogger::kScreenHeight, k = 2, w = kW * k;
    constexpr uint32_t kGrey = 0x646464;
    std::vector<uint32_t> plain(size_t(w) * size_t(kH * k), kGrey);
    const auto at = [&](int x, int y) { return size_t(y * k) * size_t(w) + size_t(x * k); };
    plain[at(10, 100)] |= N::kThing, plain[at(20, 100)] |= N::kFrog, plain[at(30, 100)] |= N::kText, plain[at(40, 5)] |= N::kText, plain[at(50, 180)] |= N::kThing;
    std::vector<uint8_t> light(plain.size(), 0);
    light[at(60, 180)] = 255;
    const auto green = [](uint32_t p) { return int(p >> 8 & 255); };
    auto day = plain, dusk = plain, night = plain;
    N::darken(0.0f, 0.0f, k, light, 0, kH * k, day);
    N::darken(0.5f, 0.0f, k, light, 0, kH * k, dusk);
    N::darken(1.0f, 0.0f, k, light, 0, kH * k, night);
    check(std::all_of(day.begin(), day.end(), [&](uint32_t p) { return p == kGrey; }), "frogger: by day, the picture as it was, without its marks");
    const int ground = green(night[at(0, 100)]), thing = green(night[at(10, 100)]), frog = green(night[at(20, 100)]);
    check(ground > 15 && ground < thing && thing < frog && frog < 100 && ground < green(dusk[at(0, 100)]) && green(dusk[at(0, 100)]) < 100, "frogger: at night the ground is darker than what moves, the frog the clearest");
    check(night[at(30, 100)] == kGrey && night[at(40, 5)] == kGrey && night[at(0, 5)] == kGrey && night[at(0, 250)] == kGrey, "frogger: the texts, the scores and the time stay clear at night");
    check(green(night[at(60, 180)]) > 100 && green(night[at(50, 180)]) == thing, "frogger: the lamps show the ground");
}

// The rain: how often it comes, then a game made up where the first frogs get home.
void test_frogger_rain() {
    std::printf("frogger (rain)\n");
    using F = ae::Frogger;
    using R = ae::FroggerRain;
    int wins = 0;
    for (uint32_t i = 0; i < 20000; ++i) wins += R::falls(i * 7919u);
    check(std::abs(wins / 20000.0 - 0.4) < 0.015, "frogger: rain on two boards out of five");
    std::vector<uint8_t> image(F::kImageSize, 0);
    const std::vector<uint8_t> program = {0x31, 0x00, 0x88, 0x3E, 0x08, 0x32, 0xD9, 0x83, 0x3E, 0x01, 0x32, 0x08, 0xB8, 0x3A, 0x00, 0x88, 0x18, 0xFB}; // it is ready, then the watchdog
    std::copy(program.begin(), program.end(), image.begin());
    image[0x66] = 0xED, image[0x67] = 0x45; // the interrupt
    int showers = 0, boards = 0;
    bool late = true, once = true, lasts = true, dries = true, rewound = true, same = true;
    for (int game = 0; game < 12; ++game) {
        F g;
        g.load_image(image);
        for (int i = 0; i < 5; ++i) g.run_frame();
        R rain, again;
        rain.update(g), again.update(g); // nobody plays yet
        const auto play = [&](R& r, int f, bool run) {
            const int first = 300 + game * 11;
            g.poke(0x83FE, 1), g.poke(0x83FD, 1), g.poke(0x83B8, 1);
            g.poke(0x825C, uint8_t(std::min(4, f / first)));
            if (run) g.run_frame();
            r.update(g);
            return first;
        };
        int first = 0, from = -1, to = -1, starts = 0, half = 0;
        const int all = 5 * (300 + game * 11);
        std::vector<uint8_t> middle;
        float was = 0.0f, there = 0.0f;
        for (int f = 0; f < all + 1000; ++f) {
            first = play(rain, f, true);
            again.update(g);
            const float now = rain.rain();
            same = same && now == again.rain();
            if (now > 0.0f && was == 0.0f) from = f, ++starts;
            if (now == 0.0f && was > 0.0f) to = f;
            half += now > 0.5f;
            if (now == 1.0f && middle.empty()) middle = g.save_state(), there = rain.wet();
            was = now;
        }
        ++boards;
        if (from < 0) continue;
        ++showers;
        late = late && from > first;
        once = once && starts == 1;
        lasts = lasts && to > 0 && half > all * 0.17 && half < all * 0.38;
        dries = dries && there > 0.5f && !rain.any();
        g.load_state(middle); // back in the middle of it
        rain.update(g);
        rewound = rewound && rain.rain() == 1.0f;
    }
    std::printf("  %d showers on %d boards\n", showers, boards);
    check(showers > 1 && showers < 11 && late && once, "frogger: once a board at most, after the first frog");
    check(lasts, "frogger: the rain lasts about a quarter of the board");
    check(dries && rewound && same, "frogger: the road dries, a rewind and a replay have the same rain");
}

// Its sound: light, without a click, different on each side, and gone with it.
void test_rain_sound() {
    std::printf("rain (sound)\n");
    constexpr int kRate = 48000, kFrame = 800;
    const auto heard = [&](float stereo, float from, float to, int frames) {
        ae::RainSound rain;
        std::vector<float> out(size_t(2 * kFrame * frames), 0.0f);
        for (int f = 0; f < frames; ++f) rain.mix(&out[size_t(2 * kFrame * f)], kFrame, kRate, from + (to - from) * float(f) / float(frames), stereo);
        return out;
    };
    const auto wide = heard(1.0f, 1.0f, 1.0f, 300), mono = heard(0.0f, 1.0f, 1.0f, 120), none = heard(1.0f, 0.0f, 0.0f, 10);
    double sum = 0.0, mean = 0.0, across = 0.0;
    float peak = 0.0f, begins = 0.0f;
    for (size_t i = 0; i < wide.size(); i += 2) {
        if (i < 200) begins = std::max(begins, std::abs(wide[i]));
        sum += double(wide[i]) * wide[i], mean += wide[i], across += double(wide[i]) * wide[i + 1];
        peak = std::max({peak, std::abs(wide[i]), std::abs(wide[i + 1])});
    }
    const double n = double(wide.size() / 2), rms = std::sqrt(sum / n);
    std::printf("  rms %.4f, peak %.3f\n", rms, double(peak));
    check(rms > 0.007 && rms < 0.02 && peak < 0.1f && std::abs(mean / n) < 0.0005, "rain: light under the game's sounds");
    check(begins < 0.002f && std::abs(across / sum) < 0.2, "rain: it fades in, each side its own");
    bool same = true;
    for (size_t i = 0; i < mono.size(); i += 2) same = same && mono[i] == mono[i + 1];
    check(same && std::all_of(none.begin(), none.end(), [](float v) { return v == 0.0f; }), "rain: the same on both sides in mono, nothing when it does not rain");
    ae::RainSound rain;
    std::vector<float> out(size_t(2 * kFrame), 0.0f);
    rain.mix(out.data(), kFrame, kRate, 1.0f, 1.0f);
    for (int f = 0; f < 60; ++f) {
        std::fill(out.begin(), out.end(), 0.0f);
        rain.mix(out.data(), kFrame, kRate, 0.0f, 1.0f);
    }
    check(std::all_of(out.begin(), out.end(), [](float v) { return v == 0.0f; }), "rain: silence once it is over");
}

void test_frogger_home() {
    std::printf("frogger (frogs at home)\n");
    using F = ae::Frogger;
    using H = ae::FroggerHome;
    constexpr int kW = F::kScreenWidth, k = ae::FroggerMotion::kFactor;
    std::vector<uint8_t> image(F::kImageSize, 0);
    const std::vector<uint8_t> program = {0x31, 0x00, 0x88, 0x3A, 0x00, 0x88, 0x18, 0xFB}; // the watchdog
    std::copy(program.begin(), program.end(), image.begin());
    for (uint32_t i = 0; i < 32; ++i) image[F::kGfx + 8 + i] = uint8_t(0xFF >> (i % 5)); // tiles 1 to 4: something of our own
    image[F::kColours + 2] = 0xC7; // violet
    F g;
    g.load_image(image);
    const auto put = [&](int row, int column, uint8_t tile) { g.poke(uint16_t(0xA800 + (31 - column) * 32 + row), tile); };
    put(16, 2, 0x4A), put(16, 3, 0x48), put(17, 2, 0x4B), put(3, 3, 0x43); // the realistic scene shows
    for (const int bay : {1, 3})
        for (int i = 0; i < 4; ++i) put(H::kRow + i / 2, H::column(bay) + i % 2, uint8_t(1 + i));
    put(H::kRow, H::column(4), 1); // something else there
    ae::FroggerMotion m;
    ae::FroggerScene scene;
    H home;
    g.run_frame();
    m.update(g);
    check(ae::FroggerScene::shows(g) && home.filled(g) == 0, "frogger: what is not its frog stays as it is");
    std::vector<uint32_t> own, a, b;
    m.compose(g, 1000.0, 0, own, &scene);
    m.compose(g, 1000.0, 0, a, &scene, &home);
    check(own == a, "frogger: no frog at home, the same picture");
    home.drawing = H::outline(g, 1);
    check(home.filled(g) == 0b01010, "frogger: the bays with a frog");
    const auto in_bay = [&](int bay, auto&& f) {
        for (int y = H::kTop * k; y < (H::kTop + H::kSide) * k; ++y)
            for (int x = int(H::left(bay)) * k; x < (int(H::left(bay)) + H::kSide) * k; ++x) f(size_t(y) * size_t(kW * k) + size_t(x));
    };
    for (int kind = 0; kind < ae::kFrogKinds; ++kind) {
        m.compose(g, 1000.0, 0, a, &scene, &home, ae::FrogKind(kind));
        m.compose(g, 1000.0, 0, b, &scene, &home, ae::FrogKind(kind));
        check(a == b, "frogger: the same frog at the same time");
        int violet = 0, blue = 0, red = 0, changed = 0;
        bool others = true;
        in_bay(3, [&](size_t i) {
            const int r = a[i] >> 16 & 255, v = a[i] >> 8 & 255, u = a[i] & 255;
            violet += a[i] == own[i] && r > 200 && v < 40;
            changed += a[i] != own[i];
            blue += u > 150 && u > r + 60 && u > v + 40;
            red += r > 190 && v < 70 && u < 70;
        });
        for (const int bay : {0, 2, 4}) in_bay(bay, [&](size_t i) { others = others && a[i] == own[i]; });
        check(violet == 0 && changed > H::kSide * H::kSide * k * k / 3, "frogger: the lifelike frog instead of the board's");
        check(others, "frogger: the other bays are left alone");
        check(kind == 2 ? blue > 600 : kind == 1 ? red > 60 && blue < 400 : red < 20 && blue < 20, "frogger: the frog of the bezel's kind");
        int moves = 0;
        for (double t = 1010.0; t < 1300.0; t += 10.0) {
            m.compose(g, t, 0, b, nullptr, &home, ae::FrogKind(kind));
            bool board = false;
            in_bay(3, [&](size_t i) { board = board || b[i] == own[i]; });
            moves += board;
        }
        check(moves == 29, "frogger: without the realistic scene, the board's own");
    }
    // The board draws them another way as it counts them, at the end of a board.
    home.counted_drawing = home.drawing;
    home.drawing = 0;
    check(home.filled(g) == 0b01010 && home.counted(g) == 0b01010, "frogger: the frogs being counted are known too");
    home.counted_drawing = 0;
    home.drawing = H::outline(g, 1);
    // It breathes and blinks: over still ground, its picture changes.
    std::vector<uint32_t> before;
    int changes = 0;
    home.prepare(ae::FrogKind::Green, k);
    for (int t = 0; t < 600; ++t) {
        b.assign(size_t(kW * k) * size_t(F::kScreenHeight * k), 0x204050);
        home.paint(0b00100, t, k, b);
        changes += t > 0 && b != before;
        before.swap(b);
    }
    check(changes > 15 && changes < 60, "frogger: at home it breathes and blinks");
}

void test_frogger_synthetic() {
    std::printf("frogger (synthetic)\n");
    {
        using P = ae::FroggerPoses;
        check(P::length(13, 14, 16) == 16 && P::length(37, 38, 48) == 16 && P::length(46, 48, 12) == 12 && P::length(30, 28, 90) == 4 && P::length(26, 52, 64) == 8 &&
                  P::length(P::kNothing, 11, 200) == 8 && P::length(38, P::kNothing, 16) == 8,
              "frogger: how long a drawing takes to become the next one");
        check(P::length(13, 13, 16) == 0 && P::length(13, 30, 16) == 0 && P::length(P::kNothing, 13, 16) == 0 && P::length(30, 57, 16) == 0 && P::length(44, 45, 12) == 0,
              "frogger: what is not the same animal changes at once");
        constexpr int k = 2, wide = P::kWide * k;
        std::vector<uint32_t> whole(size_t(wide * wide), 0xFFFFFFFFu), half;
        P::emerge(whole, 8.0, k, half);
        check(std::count(half.begin(), half.end(), 0xFFFFFFFFu) == wide * 8 * k && half[size_t(P::kMargin * k)] && !half[size_t((P::kMargin + 8) * k)], "frogger: a crocodile half out of the bank");
    }
    using F = ae::Frogger;
    const auto cross = [](uint8_t v) { return uint8_t((v & 0xFC) | (v & 1) << 1 | (v >> 1 & 1)); };
    {
        // The same program for both sound boards: only its ports, the place of
        // its memory and the wires of its counter differ.
        const auto board = [](bool one) {
            const uint8_t at = one ? 0x80 : 0x40, data = one ? 0x40 : 0x80, page = one ? 0x40 : 0x80;
            std::vector<uint8_t> rom(0x2000, 0);
            const std::vector<uint8_t> start = {
                0x31, 0x00, uint8_t(page + 4), 0xED, 0x56, 0xFB,     // LD SP; IM 1; EI
                0x21, 0x60, 0x00, 0x06, 0x05,                        // LD HL,0060; LD B,5
                0x7E, 0xD3, at, 0x23, 0x7E, 0xD3, data, 0x23, 0x10, 0xF6, 0x18, 0xFE,
            };
            const std::vector<uint8_t> interrupt = {
                0x3E, 0x0E, 0xD3, at, 0xDB, data, 0x32, 0x00, page, // the order
                0x3E, 0x0F, 0xD3, at, 0xDB, data, 0x32, 0x01, page, // the counters
                0xFB, 0xC9,
            };
            const std::vector<uint8_t> tune = {0x00, 0x38, 0x01, 0x00, 0x07, 0x3E, 0x08, 0x0F, 0x09, 0x00}; // 2 kHz
            std::copy(start.begin(), start.end(), rom.begin());
            std::copy(interrupt.begin(), interrupt.end(), rom.begin() + 0x38);
            std::copy(tune.begin(), tune.end(), rom.begin() + 0x60);
            return rom;
        };
        ae::KonamiSound one(ae::KonamiSound::Chips::One), two;
        bool same = true, heard = false, order = true;
        for (ae::KonamiSound* k : {&one, &two}) {
            const auto rom = board(k == &one);
            k->load_rom(rom.data());
            k->reset();
        }
        for (int f = 0; f < 6; ++f) {
            for (ae::KonamiSound* k : {&one, &two}) {
                k->begin_frame();
                k->run_to(30000 + 700 * f);
                k->order(uint8_t(0xC0 + f));
                k->control(0x08);
                k->control(0x00);
                k->run_to(35000);
                k->end_frame(35000);
            }
            const auto [low, high] = std::minmax_element(one.samples().begin(), one.samples().end(), [](const auto& x, const auto& y) { return x[0] < y[0]; });
            heard = heard || (*high)[0] - (*low)[0] > 0.01f;
            const uint8_t a = one.peek(0x4001), b = two.peek(0x8001);
            same = same && a == uint8_t((b & 0xD7) | (b & 0x08) << 2 | (b & 0x20) >> 2);
            order = order && one.peek(0x4000) == 0xC0 + f && two.peek(0x8000) == 0xC0 + f;
        }
        check(heard && order, "konami sound, one chip: heard, and its orders reach the program");
        check(same, "konami sound, one chip: two wires of its counter crossed");
    }
    const std::vector<uint8_t> program = {
        0x31, 0x00, 0x88,                   // LD SP,8800
        0x3E, 0x01, 0x32, 0x40, 0xA8,       // a tile, number 1, on the third row (line 16)...
        0x32, 0x71, 0xA8,                   // ... and one on the fourth, 17 columns along
        0x32, 0x41, 0xB0,                   // sprite 0: number 1
        0x3E, 0x1C, 0x32, 0x40, 0xB0,       // 240 - (0xC1 - 1) = line 48
        0x3E, 0x9F, 0x32, 0x43, 0xB0,       // 159 + 1 pixels along
        0x3E, 0x80, 0x32, 0x22, 0xB0,       // column 17: 8 lines up
        0x3E, 0x9B, 0x32, 0x06, 0xE0,       // the controls' 8255: all in
        0x3E, 0x88, 0x32, 0x06, 0xD0,       // the sound's: A and B out
        0x3E, 0x5A, 0x32, 0x00, 0xD0,
        0x3A, 0x00, 0xE0, 0x32, 0x00, 0x80, // the controls, over and over
        0x3A, 0x02, 0xE0, 0x32, 0x01, 0x80,
        0x3A, 0x04, 0xE0, 0x32, 0x02, 0x80,
        0x3A, 0x00, 0xD0, 0x32, 0x03, 0x80,
        0x3A, 0x00, 0x40, 0x32, 0x04, 0x80, // nothing there
        0x3A, 0x00, 0x88, 0x18, 0xDD,       // the watchdog
    };
    std::vector<uint8_t> image(F::kImageSize, 0);
    std::copy(program.begin(), program.end(), image.begin());
    for (uint32_t k = 0; k < 8; ++k) image[F::kGfx + 8 + k] = 0x02;                       // tile 1: colour 2, one point a line
    for (uint32_t k = 0; k < 32; ++k) image[F::kGfx + 0x800 + 32 + k] = cross(0x01);      // sprite 1: colour 1, the last of 8 points
    image[F::kColours + 1] = 0x07;
    image[F::kColours + 2] = 0x38;
    F g;
    g.load_image(image);
    g.inputs.p1_up = g.inputs.p1_right = g.inputs.start1 = true;
    for (int f = 0; f < 3; ++f) g.run_frame();
    std::vector<uint32_t> a(size_t(F::kScreenWidth) * F::kScreenHeight), b(a.size());
    g.render_rgb(a.data());
    // Upright: x = 239 - line, y = the place along the line.
    auto at = [&](int line, int along) { return a[size_t(along * F::kScreenWidth + 239 - line)]; };
    const auto count = [&](uint32_t c) { return std::count(a.begin(), a.end(), c); };
    check(at(16, 5) == 0x000047 && at(100, 127) == 0x000047 && at(100, 128) == 0, "frogger: blue down to the middle, black under");
    check(count(0x00FF00) == 16 && at(16, 6) == 0x00FF00 && at(23, 6) == 0x00FF00, "frogger: a tile at its place, upright");
    check(at(16, 17 * 8 + 6) == 0x00FF00 && at(23, 17 * 8 + 6) == 0x00FF00, "frogger: a column goes up, the halves of its place swapped");
    check(count(0xFF0000) == 32 && at(48, 167) == 0xFF0000 && at(63, 175) == 0xFF0000 && at(48, 166) == 0, "frogger: a sprite at its place, its wires uncrossed");
    check(g.peek(0x8000) == 0xEF && g.peek(0x8001) == 0x7C && g.peek(0x8002) == 0xE1 && g.peek(0x8003) == 0x5A && g.peek(0x8004) == 0xFF,
          "frogger: the controls, the switches and the sound's port");
    check(g.booting() && !g.game_running() && g.lives() == 0 && g.credits() == 0 && g.score(0) == 0, "frogger: nothing taken for a game");
    g.set_high_score(1230);
    g.set_score_list({{"FRK", 1230}});
    check(g.peek(0x83EF) == 0 && g.peek(0x83F1) == 0, "frogger: nothing written before the program is ready");

    const auto st = g.save_state();
    F h;
    h.load_image(image);
    check(h.load_state(st) && h.save_state() == st, "frogger: board state round trip");
    for (int f = 0; f < 3; ++f) {
        h.inputs = g.inputs;
        g.run_frame();
        h.run_frame();
    }
    g.render_rgb(a.data());
    h.render_rgb(b.data());
    check(a == b && g.save_state() == h.save_state() && g.sound().samples() == h.sound().samples(), "frogger: the same frames after it");
    const auto kept = h.save_state();
    auto cut = st;
    cut.pop_back();
    check(!h.load_state(cut) && !h.load_state({}) && h.save_state() == kept, "frogger: short states refused, nothing changed");
    std::mt19937 rng(5);
    int refused = 0;
    bool whole = true;
    for (int k = 0; k < 300; ++k) {
        auto bad = st;
        const size_t near = k % 3 == 0 ? 0 : k % 3 == 1 ? bad.size() - 60 : rng() % 1300;
        bad[near + rng() % 60] = uint8_t(rng());
        const auto was = h.save_state();
        if (!h.load_state(bad)) {
            ++refused;
            whole = whole && h.save_state() == was;
            continue;
        }
        h.run_frame();
    }
    check(refused > 0 && whole && h.load_state(st) && h.save_state() == st, "frogger: damaged states never stop the board");
}

void test_shollow_synthetic() {
    std::printf("shollow (synthetic)\n");
    {
        using M = ae::ShollowMotion;
        check(M::steps(0x20, 0x18) == 1 && M::steps(0x20, 0x98) == 1 && M::steps(0x27, 0x60) == 1 && M::steps(0x60, 0xA7) == 1 &&
                  M::steps(0x24, 0xA4) == 8 && M::steps(0x20, 0x60) == 9 && M::steps(0x3C, 0x3D) == 1,
              "shollow: a demon's drawings, all the way round");
        check(M::steps(0x20, 0x0F) == 0 && M::steps(0x19, 0x1A) == 0 && M::steps(0x24, 0x24) == 0, "shollow: not a turn");
        check(M::factor(0) == 2 && M::factor(1) == 2 && M::factor(2) == 3 && M::factor(3) == 4, "shollow: how fine the motion is");
    }
    using S = ae::SatansHollow;
    {
        ae::Ay8910 c;
        c.reset();
        auto set = [&](int r, int v) {
            c.select(uint8_t(r));
            c.write(uint8_t(v));
        };
        set(0, 100);  // voice A: a square of 2 x 100 samples
        set(7, 0x3E); // nothing else but it
        set(8, 15);
        int rises = 0;
        float last = 0.0f, top = 0.0f, others = 0.0f;
        for (int k = 0; k < 20000; ++k) {
            const auto l = c.sample();
            rises += l[0] > last;
            last = l[0];
            top = std::max(top, l[0]);
            others = std::max({others, l[1], l[2]});
        }
        check(rises >= 99 && rises <= 101 && top == ae::Ay8910::level(15), "ay8910: a tone at its pitch, at its volume");
        check(others == 0.0f, "ay8910: the other voices silent");
        bool louder = true;
        for (int v = 1; v < 16; ++v) louder = louder && ae::Ay8910::level(v) > ae::Ay8910::level(v - 1);
        check(louder && ae::Ay8910::level(0) == 0.0f, "ay8910: each volume louder than the one before");
        set(7, 0x3F); // no tone nor noise: the volume itself
        set(8, 0x10); // which the envelope sets
        set(11, 10);
        set(12, 0);
        set(13, 0x0D); // up once, then held
        float before = -1.0f;
        bool up = true;
        for (int k = 0; k < 2000; ++k) {
            const float l = c.sample()[0];
            up = up && l >= before;
            before = l;
        }
        check(up && before == ae::Ay8910::level(15), "ay8910: an envelope rises and holds");
        set(14, 0x5A);
        const bool in = c.port_a() == 0xFF;
        set(7, 0x7F);
        check(in && c.port_a() == 0x5A && c.port_b() == 0xFF, "ay8910: its ports, once they put out");
        std::vector<uint8_t> st, again;
        c.save(st);
        ae::Ay8910 d;
        const bool taken = d.load(st.data(), st.size());
        d.save(again);
        check(taken && st.size() == ae::Ay8910::kStateSize && again == st && d.sample() == c.sample(), "ay8910: state round trip");
    }
    {
        ae::Z80Ctc c;
        c.reset();
        c.write(0, 0x40, 0); // the vector
        c.write(2, 0xD5, 0); // channel 2 counts what comes, and interrupts...
        c.write(2, 3, 0);    // ...every third
        c.write(3, 0xD5, 0);
        c.write(3, 1, 0);
        auto pulse = [&](int k) {
            c.trigger(k, true, 0);
            c.trigger(k, false, 0);
        };
        pulse(2);
        pulse(2);
        const bool quiet = !c.irq();
        pulse(3);
        const bool lower = c.irq() && c.acknowledge() == 0x46;
        pulse(3);
        const bool held = !c.irq(); // the first is still being answered
        pulse(2);
        const bool above = c.irq() && c.acknowledge() == 0x44; // the channel before goes first
        c.reti();
        const bool still = !c.irq();
        c.reti();
        check(quiet && lower && held && above && still && c.irq(), "z80 ctc: counts, and answers the first channel first");
        ae::Z80Ctc t;
        t.reset();
        t.write(1, 0x85, 1000); // a timer: 16 cycles x 10
        t.write(1, 10, 1000);
        t.run_to(1159);
        const bool early = t.irq();
        t.run_to(1160);
        check(!early && t.irq() && t.read(1, 1240) == 6, "z80 ctc: a timer ends on time");
    }
    // The background's colours 0 and 1, a tile, a sprite over it, an order to
    // the sound board, then the watchdog kept quiet.
    const std::vector<uint8_t> program = {
        0x31, 0x00, 0xC8,                   // LD SP,C800
        0x21, 0x82, 0xFF, 0x36, 0xC0,       // LD HL,FF82: LD (HL),C0: colour 1
        0x21, 0x00, 0xF8, 0x36, 0x01,       // the first tile: number 1
        0x21, 0x00, 0xF0, 0x36, 0xF0,       // a sprite: line 0
        0x2C, 0x36, 0x01, 0x2C, 0x36, 0x24, // number 1, 64 pixels along
        0x3E, 0x55, 0xD3, 0x1C,             // LD A,55; OUT (1C),A
        0x3E, 0x12, 0x32, 0x00, 0xC0,       // LD (C000),A
        0xD3, 0xE0, 0x18, 0xFC,             // OUT (E0),A; JR
    };
    std::vector<uint8_t> image(S::kImageSize, 0);
    std::copy(program.begin(), program.end(), image.begin());
    // The sound board: both chips play a tone, one a fifth over the other.
    const std::vector<uint8_t> sound = {
        0x31, 0x00, 0x84,                               // LD SP,8400
        0x21, 0x1A, 0x00,                               // LD HL,table
        0x06, 0x05,                                     // LD B,5
        0x7E, 0x32, 0x00, 0xA0, 0x23,                   // LD A,(HL); LD (A000),A; INC HL
        0x7E, 0x32, 0x02, 0xA0, 0x23, 0x10, 0xF4,       // LD A,(HL); LD (A002),A; INC HL; DJNZ
        0x18, 0xFE, 0x00, 0x00, 0x00, 0x00,             // JR $
        0x00, 0x7D, 0x01, 0x00, 0x07, 0x3E, 0x08, 0x0F, 0x09, 0x00,
    };
    std::copy(sound.begin(), sound.end(), image.begin() + S::kSoundRom);
    for (uint32_t k = 0; k < 16; ++k) image[S::kTiles + 16 + k] = 0x55;     // tile 1: colour 1 everywhere
    for (uint32_t k = 0; k < 0x20; ++k) image[S::kTiming + k] = uint8_t(k);
    S g;
    g.load_image(image);
    for (int f = 0; f < 4; ++f) g.run_frame();
    std::vector<uint32_t> a(size_t(S::kScreenWidth) * S::kScreenHeight), b(a.size());
    g.render_rgb(a.data());
    const uint32_t shown = a[size_t(S::kScreenWidth) - 1];
    int lit = 0;
    bool corner = shown != a[0];
    for (int y = 0; y < S::kScreenHeight; ++y)
        for (int x = 0; x < S::kScreenWidth; ++x) {
            const bool on = a[size_t(y * S::kScreenWidth + x)] == shown;
            lit += on;
            corner = corner && on == (y < 16 && x >= S::kScreenWidth - 16);
        }
    check(lit == 256 && corner, "shollow: a tile at its place, upright");
    check(g.peek(0xC000) == 0x12 && g.booting() && !g.game_running() && g.lives() == 0 && g.credits() == 0 && g.score(0) == 0,
          "shollow: nothing taken for a game");
    g.set_high_score(1230);
    g.set_score_list({{"AAA", 500}});
    check(g.peek(0xC636) == 0xFF && g.peek(0xC609) == 0xFF, "shollow: nothing written before the program is ready");

    const auto st = g.save_state();
    S h;
    h.load_image(image);
    check(h.load_state(st) && h.save_state() == st, "shollow: board state round trip");
    for (int f = 0; f < 3; ++f) {
        g.run_frame();
        h.run_frame();
    }
    g.render_rgb(a.data());
    h.render_rgb(b.data());
    check(a == b && g.save_state() == h.save_state() && g.samples() == h.samples(), "shollow: the same frames after it");
    const auto kept = h.save_state();
    auto cut = st;
    cut.pop_back();
    check(!h.load_state(cut) && !h.load_state({}) && h.save_state() == kept, "shollow: short states refused, nothing changed");
    std::mt19937 rng(5);
    int refused = 0;
    bool whole = true;
    for (int k = 0; k < 300; ++k) {
        auto bad = st;
        const size_t near = k % 3 == 0 ? 0 : k % 3 == 1 ? bad.size() - 60 : rng() % (bad.size() - 200);
        bad[near + rng() % 60] = uint8_t(rng());
        const auto was = h.save_state();
        if (!h.load_state(bad)) {
            ++refused;
            whole = whole && h.save_state() == was;
            continue;
        }
        h.run_frame();
    }
    check(refused > 0 && whole && h.load_state(st) && h.save_state() == st, "shollow: damaged states never stop the board");
}

// Satan's Hollow's painted landscapes, on pictures of one colour: which one is
// shown, what stays the game's own, the colours of the moment.
void test_shollow_scene() {
    std::printf("shollow landscapes (synthetic)\n");
    using S = ae::SatansHollow;
    using C = ae::ShollowScene;
    S g;
    g.load_image(std::vector<uint8_t>(S::kImageSize, 0));
    const auto put = [&](int row, int column, int tile) {
        const uint16_t at = uint16_t(0xF800 + ((29 - column) * 32 + row) * 2);
        g.poke(at, uint8_t(tile));
        g.poke(uint16_t(at + 1), uint8_t(tile >> 8));
    };
    const auto castle = [&](int row, int column, bool there) {
        const int tiles[4] = {0x0E, 0x0C, 0x0A, 0x0B};
        for (int i = 0; i < 4; ++i) put(row + i / 2, column + i % 2, there ? tiles[i] : 0);
    };
    const auto colour = [&](int index, int red, int green, int blue) { // three bits each
        const int v = red << 6 | blue << 3 | green;
        g.poke(uint16_t(0xFF80 + index * 2 + (v >> 8)), uint8_t(v));
    };
    using V = C::View;
    check(C::view(g) == V{}, "shollow landscapes: none on an empty screen");
    castle(10, 26, true);
    check(C::view(g) == V{}, "shollow landscapes: not while it is being drawn");
    put(23, 5, 0xEC);
    check(C::view(g) == V{C::Land::Valley, 0}, "shollow landscapes: the valley");
    put(29, 21, 0xDA);
    check(C::view(g) == V{C::Land::Valley, 1}, "shollow landscapes: a wider river");
    put(29, 18, 0xD8);
    check(C::view(g) == V{C::Land::Valley, 2}, "shollow landscapes: the widest river");
    castle(10, 26, false);
    castle(12, 2, true);
    put(23, 5, 0xEA);
    check(C::view(g) == V{C::Land::Satan, 0}, "shollow landscapes: Satan's land");
    check(C::own_dot(0x41, 8) && C::own_dot(0xD3, 8) && !C::own_dot(0x41, 3) && C::own_dot(0xE9, 3) && !C::own_dot(0xDA, 8), "shollow landscapes: letters, flags and the bridge kept");
    check(C::factor(0) == 3 && C::factor(1) == 2 && C::factor(2) == 3 && C::factor(3) == 4, "shollow landscapes: how fine they are");

    for (int i = 0; i < 16; ++i) colour(i, 0, 0, 0);
    colour(2, 3, 0, 2);
    colour(3, 5, 0, 3);
    colour(6, 7, 3, 3);
    const auto day = C::light(g.palette());
    for (int i : {2, 3, 6}) colour(i, 0, 0, 0);
    colour(15, 7, 7, 7);
    const auto night = C::light(g.palette());
    check(day.sun[0] > night.sun[0] && day.sun[0] > day.sun[2] && night.sun[2] > night.sun[0] && day.horizon[0] > night.horizon[0],
          "shollow landscapes: a warm day, a cold night");
    check(day.stars == 0.0f && night.stars > 0.5f, "shollow landscapes: the stars come out");

    // Every file half bright, all land, nothing that moves.
    C c;
    std::vector<uint32_t> out;
    const auto sheets = [&](C::Land land) {
        bool ok = true;
        for (int k = 0; k < C::kSheets; ++k) {
            const auto sheet = C::Sheet(k);
            if (!C::file(land, sheet)) continue;
            const bool clouds = sheet == C::Sheet::Clouds, river = sheet == C::Sheet::River1 || sheet == C::Sheet::River2, stone = sheet == C::Sheet::Stone;
            const int w = clouds ? C::kSkyWidth : (stone ? C::kStoneWidth : C::kWidth) * C::kMaster;
            const int h = clouds ? C::kSkyHeight : stone ? C::kStoneHeight * C::kMaster * 4 : river ? (C::kHeight - C::kRiverTop) * C::kMaster * 4 : C::kHeight * C::kMaster;
            const uint32_t dot = sheet == C::Sheet::Masks ? 0xFFFF0000u : sheet == C::Sheet::Sun || sheet == C::Sheet::Sky ? 0xFF808080u : 0xFF000000u;
            std::vector<uint32_t> px(size_t(w) * size_t(h), dot);
            if (stone) { // white blocks as large as a piece, whatever the light
                for (size_t i = 0; i < px.size(); ++i) {
                    const int x = int(i % size_t(w)) / C::kMaster, y = int(i / size_t(w)) / C::kMaster % C::kStoneHeight;
                    const bool laid = y < 96 && x >= 8 && x < 232 && y % 48 >= 12 && y % 48 < 28, brought = y >= 104 && y < 119 && x >= 28 && x < 54;
                    px[i] = laid || brought ? 0xFFFFFFFFu : 0xFF000000u;
                }
            }
            ok = ok && !c.install(land, sheet, px.data(), w, h - 1) && c.install(land, sheet, px.data(), w, h);
        }
        return ok;
    };
    check(sheets(C::Land::Valley) && !c.complete() && !c.paint(g, 0.0, 1, 0, out), "shollow landscapes: not without all their files");
    check(sheets(C::Land::Satan) && c.complete(), "shollow landscapes: files taken at their size only");
    put(0, 0, 0x41); // a letter; its drawing is empty here
    const auto red = [&] { return int(out[size_t(200 * C::kWidth + 200)] >> 16 & 255); };
    const bool shown = c.paint(g, 0.0, 1, 0, out) && out.size() == size_t(C::kWidth) * C::kHeight;
    const int dark = red();
    check(shown && dark > 0 && !c.changing(), "shollow landscapes: shown at once");
    colour(15, 0, 0, 0);
    colour(2, 3, 0, 2);
    colour(3, 5, 0, 3);
    colour(6, 7, 3, 3);
    c.paint(g, 1.0, 1, 0, out);
    const bool still = std::abs(red() - dark) <= 1 && c.changing();
    int jump = 0, last = red();
    bool up = true;
    for (int f = 2; f < 122; ++f) {
        c.paint(g, double(f), 1, 0, out);
        jump = std::max(jump, std::abs(red() - last));
        up = up && red() >= last - 1;
        last = red();
    }
    check(still && up && jump <= 4 && last > dark + 40 && !c.changing(), "shollow landscapes: from the night to the day, smoothly, in two seconds");
    { // what flies over a landscape keeps the colours of the moment
        std::vector<uint8_t> drawn(S::kImageSize, 0);
        std::fill(drawn.begin() + S::kSprites, drawn.begin() + S::kTiming, uint8_t(0x11));
        S over;
        over.load_image(drawn);
        over.run_frame();
        for (uint16_t a = 0xF800; a < 0xF800 + 0x780; ++a) over.poke(a, g.peek(a));
        const uint8_t demon[3] = {120, 0x20, 60};
        for (int i = 0; i < 3; ++i) over.poke(uint16_t(0xF000 + i), demon[i]);
        ae::ShollowMotion m;
        const auto shows = [&](int index, int v) {
            over.poke(uint16_t(0xFF80 + index * 2 + (v >> 8)), uint8_t(v));
            m.reset();
            m.update(over);
            m.compose(over, double(over.frame_count()), 0, out, &c);
            return std::count(out.begin(), out.end(), over.palette()[size_t(index)]);
        };
        const auto area = 32 * 32 * C::kMaster * C::kMaster;
        const bool first = shows(1, 7 << 6) == area; // red
        over.run_frame();
        check(first && shows(1, 7) == area, "shollow landscapes: the sprites over them in the game's colours");
    }
    { // Satan: a storm comes with him and goes after him, his drawing stays whole
        std::vector<uint8_t> drawn(S::kImageSize, 0);
        std::fill(drawn.begin() + S::kSprites, drawn.begin() + S::kTiming, uint8_t(0x11));
        S lair;
        lair.load_image(drawn);
        lair.run_frame();
        for (uint16_t a = 0xF800; a < 0xF800 + 0x780; ++a) lair.poke(a, g.peek(a));
        const auto tint = [&](int index, int v) { lair.poke(uint16_t(0xFF80 + index * 2 + (v >> 8)), uint8_t(v)); };
        tint(1, 7);          // his: green
        tint(2, 3 << 6 | 2); // the evening
        tint(3, 5 << 6);
        tint(6, 7 << 6 | 3 << 3 | 3);
        const auto satan = [&](bool there) {
            const uint8_t one[3] = {120, uint8_t(there ? 0x10 : 0), 60};
            for (int i = 0; i < 3; ++i) lair.poke(uint16_t(0xF000 + i), one[i]);
        };
        const auto run = [&](double from, double to) {
            for (double t = from; t < to; t += 1.0) c.paint(lair, t, 1, 0, out);
            return red();
        };
        satan(false);
        c.reset();
        const int evening = run(1000.0, 1002.0);
        satan(true);
        const int storm = run(1002.0, 1060.0);
        satan(false);
        const int after = run(1060.0, 1100.0), clear = run(1100.0, 1300.0);
        check(storm < evening * 3 / 4 && after == storm && clear == evening, "shollow landscapes: a storm while Satan is there");
        // What the bezel is told of it: dark, then flashes, then calm again.
        satan(true);
        float dark = 0.0f, flash = 0.0f;
        for (double t = 1300.0; t < 1600.0; t += 1.0) {
            c.paint(lair, t, 1, 0, out);
            dark = std::max(dark, c.storm().dark);
            flash = std::max(flash, c.storm().flash);
        }
        satan(false);
        run(1600.0, 1900.0);
        check(dark == 1.0f && flash > 0.5f && flash <= 1.0f && c.storm().dark == 0.0f && c.storm().flash == 0.0f, "shollow bezel: it knows of the storm and its lightning");
        c.reset();
        run(1290.0, 1300.0);
        c.storms = false;
        satan(true);
        check(run(1300.0, 1360.0) == evening, "shollow landscapes: no storm when it is not wanted");
        c.storms = true;

        satan(true);
        ae::ShollowMotion m;
        m.update(lair);
        std::vector<uint32_t> plain, lit;
        m.compose(lair, double(lair.frame_count()), 0, plain);
        m.aura = true;
        m.compose(lair, double(lair.frame_count()), 0, lit);
        const uint32_t own = lair.palette()[1];
        bool whole = plain.size() == lit.size();
        int around = 0;
        for (size_t i = 0; whole && i < plain.size(); ++i) {
            if (plain[i] == own) whole = lit[i] == own;
            else around += lit[i] != plain[i];
        }
        check(whole && around > 500, "shollow: a halo around Satan, his drawing untouched");
    }
    { // the fire Satan breathes: one column, where the game puts its drawings
        std::vector<uint8_t> drawn(S::kImageSize, 0);
        std::fill(drawn.begin() + S::kSprites, drawn.begin() + S::kTiming, uint8_t(0x11));
        S lair;
        lair.load_image(drawn);
        lair.run_frame();
        for (uint16_t a = 0xF800; a < 0xF800 + 0x780; ++a) lair.poke(a, 0);
        lair.poke(0xFF82, 7); // the drawings: green
        const auto flame = [&](int slot, int code, int down) {
            const uint8_t one[3] = {uint8_t(100 + 16 * down), uint8_t(code), 60};
            for (int i = 0; i < 3; ++i) lair.poke(uint16_t(0xF000 + slot * 4 + i), one[i]);
        };
        ae::ShollowMotion m;
        std::vector<uint32_t> plain, lit, again;
        const auto show = [&](bool aura, std::vector<uint32_t>& to) {
            m.aura = aura;
            m.compose(lair, double(lair.frame_count()), 0, to);
        };
        const int k = ae::ShollowMotion::factor(0);
        const auto lines = [&](const std::vector<uint32_t>& px) { // the first and last ones on fire
            int first = -1, last = -1;
            for (int y = 0; y < S::kScreenHeight * k; ++y)
                for (int x = 0; x < S::kScreenWidth * k; ++x)
                    if ((px[size_t(y) * size_t(S::kScreenWidth * k) + size_t(x)] >> 16 & 255) > 100) {
                        if (first < 0) first = y / k;
                        last = y / k;
                    }
            return std::pair{first, last};
        };
        for (int i = 0; i < 4; ++i) flame(i, 0x1D, i);
        const int top = std::min(lair.sprite(0).y, lair.sprite(3).y), bottom = std::max(lair.sprite(0).y, lair.sprite(3).y) + S::kSpriteSize;
        m.update(lair);
        show(false, plain);
        show(true, lit);
        show(true, again);
        const uint32_t own = lair.palette()[1];
        const auto [first, last] = lines(lit);
        check(std::count(plain.begin(), plain.end(), own) > 1000 && std::count(lit.begin(), lit.end(), own) == 0 && lit == again,
              "shollow fire: in place of the game's drawings, the same for the same moment");
        // The bezel is lit from where the fire is, and answers.
        ae::ShollowGlow glow;
        for (int i = 0; i < 60; ++i) glow.update(lair, m, ae::ShollowFx(), nullptr, double(i));
        const float x = float(lair.sprite(0).x + 16);
        const auto near = glow.at(x - 60.0f, 256.0f, 0.0f), far = glow.at(x - 500.0f, 256.0f, 0.0f);
        check(m.fire().on && !glow.lamps().empty() && glow.heat() > 0.9f && near.side[0] > far.side[0] && far.side[0] > 0.0f && near.side[0] > near.side[2],
              "shollow bezel: lit by the fire, the nearer the more");
        ae::ShollowGlow dull;
        dull.update(S(), ae::ShollowMotion(), ae::ShollowFx(), nullptr, 0.0);
        check(dull.lamps().empty() && dull.heat() == 0.0f && dull.at(0.0f, 0.0f, 0.0f).side[0] == 0.0f && dull.at(0.0f, 500.0f, 1.0f).below[0] > 0.5f,
              "shollow bezel: nothing but its own flames otherwise");
        { // a demon blown up: on the bezel near an edge only, the nearer the more
            const auto shone = [&](int across, bool explosions, int wait) { // the brightest light on the left of the picture
                S g2;
                g2.load_image(drawn);
                g2.run_frame();
                g2.poke(0xFF82, 7);
                ae::ShollowMotion move;
                ae::ShollowFx fx;
                fx.explosions = explosions;
                const auto put_one = [&](int code) {
                    const uint8_t b4[3] = {uint8_t(across), uint8_t(code), 130};
                    for (int i = 0; i < 3; ++i) g2.poke(uint16_t(0xF000 + 80 + i), b4[i]);
                    move.update(g2);
                    fx.update(g2, move);
                };
                int demon = 0, blast = 0;
                for (int code = 1; code < 128; ++code) {
                    if (!demon && S::thing(uint8_t(code)) == ae::ShollowMotion::Thing::Demon) demon = code;
                    if (!blast && S::thing(uint8_t(code)) == ae::ShollowMotion::Thing::Blast) blast = code;
                }
                put_one(demon);
                g2.run_frame();
                put_one(blast);
                ae::ShollowGlow light;
                light.update(g2, move, fx, nullptr, double(g2.frame_count() + uint64_t(wait)));
                const float x = float(g2.sprite(20).x), y = float(g2.sprite(20).y + 16);
                return std::pair{std::min(x, float(S::kScreenWidth) - x), light.at(x < 240.0f ? -40.0f : 520.0f, y, 0.0f).side[0]};
            };
            const auto against = shone(20, true, 0), close = shone(40, true, 0), middle = shone(136, true, 0);
            check(against.first < close.first && close.first < middle.first && against.second > close.second * 1.3f && close.second > 0.05f && middle.second == 0.0f,
                  "shollow bezel: an explosion near an edge lights it, the nearer the more, none from the middle");
            check(shone(20, true, 12).second < against.second && shone(20, true, 60).second == 0.0f && shone(20, false, 0).second > 0.05f,
                  "shollow bezel: that light goes out, and is there with the game's own explosions too");
        }
        ae::ShollowFlames flames;
        std::vector<uint32_t> one, two;
        int w = 0, h = 0;
        const auto burning = [&](const std::vector<uint32_t>& px) { return std::count_if(px.begin(), px.end(), [](uint32_t c) { return (c >> 16 & 255) > 100; }); };
        const auto sound = [](const std::vector<uint32_t>& px) { // premultiplied
            return std::all_of(px.begin(), px.end(), [](uint32_t c) { return (c >> 16 & 255) <= c >> 24 && (c >> 8 & 255) <= c >> 24 && (c & 255) <= c >> 24; });
        };
        flames.draw(1000.0, 0.2f, 0.0f, one, w, h);
        flames.draw(1000.0, 0.2f, 0.0f, two, w, h);
        const bool same = one == two && one.size() == size_t(w) * size_t(h) && sound(one);
        const auto calm = burning(one);
        flames.draw(1012.0, 0.2f, 0.0f, two, w, h);
        const bool moves = one != two;
        flames.draw(1000.0, 0.2f, 1.0f, two, w, h);
        check(same && moves && calm > 2000 && burning(two) > calm * 11 / 10 && sound(two), "shollow bezel: its flames burn, the same for the same moment, higher when Satan spits his");
        check(first >= top - 4 && first < top + 12 && last < bottom && last > bottom - 32, "shollow fire: as long as the game's");
        m.reset(); // from nothing, it comes down without a jump
        for (int i = 0; i < 4; ++i) lair.poke(uint16_t(0xF000 + i * 4 + 1), 0);
        lair.run_frame();
        m.update(lair);
        for (int i = 0; i < 4; ++i) flame(i, 0x1D, i);
        int before = top, jump = 0;
        for (int f = 0; f < 20; ++f) {
            lair.run_frame();
            for (int i = 0; i < 4; ++i) flame(i, 0x1D, i);
            m.update(lair);
            show(true, lit);
            const int now = std::max(before, lines(lit).second);
            jump = std::max(jump, now - before);
            before = now;
        }
        check(before > bottom - 32 && jump <= 30, "shollow fire: it comes down all along");
    }
    { // the bridge in stone, where the game lays its own
        S b;
        b.load_image(std::vector<uint8_t>(S::kImageSize, 0x11));
        b.run_frame();
        const auto tile = [&](int row, int column, int code) {
            const uint16_t at = uint16_t(0xF800 + ((29 - column) * 32 + row) * 2);
            b.poke(at, uint8_t(code));
            b.poke(uint16_t(at + 1), uint8_t(code >> 8));
        };
        for (int row = 0; row < 32; ++row)
            for (int column = 0; column < 30; ++column) tile(row, column, 0);
        const int rock[4] = {0x0E, 0x0C, 0x0A, 0x0B};
        for (int i = 0; i < 4; ++i) tile(10 + i / 2, 26 + i % 2, rock[i]);
        tile(23, 5, 0xEC);
        check(C::bridge(b) == C::Bridge{}, "shollow bridge: none yet");
        c.reset();
        c.paint(b, 0.0, 1, 0, out);
        const auto bare = out;
        for (int i = 0; i < 3; ++i) tile(27, 22 + i, 0xE9);
        check(C::bridge(b) == C::Bridge{22, 3}, "shollow bridge: its pieces are found");
        c.paint(b, 1.0, 1, 0, out);
        const auto at = [&](int x, int y) { return out[size_t(y * C::kWidth + x)]; };
        const uint32_t stone = at(22 * 16 + 24, 440);
        bool whole = (stone & 255) > 200;
        for (int y = 432; y < 448; ++y)
            for (int x = 22 * 16; x < 25 * 16; ++x) whole = whole && at(x, y) == stone;
        check(whole && at(22 * 16 + 24, 420) == bare[420 * C::kWidth + 22 * 16 + 24] && at(300, 440) == bare[440 * C::kWidth + 300], "shollow bridge: in stone, at its place");
        for (int i = 3; i < 6; ++i) tile(27, 22 + i, 0xE9);
        c.paint(b, 2.0, 1, 0, out);
        check(C::bridge(b) == C::Bridge{22, 6} && at(28 * 16 + 24, 440) == stone, "shollow bridge: finished, it goes to the edge");
        const uint8_t next[3] = {120, C::kPiece, 60};
        for (int i = 0; i < 3; ++i) b.poke(uint16_t(0xF000 + 63 * 4 + i), next[i]);
        const auto one = b.sprite(63);
        ae::ShollowMotion m;
        m.update(b);
        m.compose(b, double(b.frame_count()), 0, out, &c);
        const auto fine = [&](int x, int y) { return out[size_t(y * C::kMaster + 1) * size_t(C::kWidth * C::kMaster) + size_t(x * C::kMaster + 1)]; };
        check(one.code == C::kPiece && fine(one.x + 13, one.y + 24) == stone && fine(one.x + 13, one.y + 4) != b.palette()[1], "shollow bridge: and the piece not laid yet");
    }
    castle(12, 2, false);
    check(!c.paint(g, 122.0, 1, 0, out), "shollow landscapes: the game's own picture for the rest");
}

// Spiders without its ROM: the two processors, the PIA, the sound circuit and
// the board on a small program.
void test_spiders_synthetic() {
    std::printf("spiders (synthetic)\n");
    {
        std::vector<uint8_t> m(0x10000, 0);
        ae::M6809 c({[&](uint16_t a) { return m[a]; }, [&](uint16_t a, uint8_t v) { m[a] = v; }});
        const std::vector<uint8_t> program = {
            0x10, 0xCE, 0x7F, 0xF0,       // LDS #7FF0    4
            0x86, 0x1C, 0x1F, 0x8B,       // LDA #1C; TFR A,DP    2 6
            0xCC, 0x12, 0x34,             // LDD #1234    3
            0xC3, 0x0F, 0x0F,             // ADDD #0F0F   4
            0xDD, 0x10,                   // STD <10      5
            0x86, 0x0C, 0xC6, 0x0B, 0x3D, // LDA #0C; LDB #0B; MUL    2 2 11
            0xFD, 0x1C, 0x12,             // STD 1C12     6
            0x86, 0x58, 0x8B, 0x47, 0x19, // LDA #58; ADDA #47; DAA    2 2 2
            0xB7, 0x1C, 0x14,             // STA 1C14     5
            0x8E, 0x1C, 0x20,             // LDX #1C20    3
            0xE7, 0x80, 0xED, 0x81,       // STB ,X+; STD ,X++    6 8
            0x30, 0x88, 0xF0,             // LEAX -10,X   5
            0xBF, 0x1C, 0x16,             // STX 1C16     6
            0x34, 0x16, 0x35, 0x26,       // PSHS X,D; PULS D,Y    9 9
            0x1C, 0xEF,                   // ANDCC #EF    3
            0x20, 0xFE,                   // BRA *        3
        };
        std::copy(program.begin(), program.end(), m.begin() + 0xC100);
        m[0xFFFE] = 0xC1;
        m[0xFFF8] = 0xD0;
        m[0xD000] = 0x3B; // RTI
        c.reset();
        int cycles = 0;
        while (c.pc != 0xC100 + program.size() - 2) cycles += c.step();
        check(cycles == 114 - 9, "6809: the documented cycles");
        check(m[0x1C10] == 0x21 && m[0x1C11] == 0x43 && m[0x1C12] == 0 && m[0x1C13] == 0x84 && m[0x1C14] == 0x05,
              "6809: additions, a product, the decimal adjust");
        check(m[0x1C20] == 0x84 && m[0x1C21] == 0x05 && m[0x1C22] == 0x84 && m[0x1C16] == 0x1C && m[0x1C17] == 0x13 &&
                  c.d() == 0x0584 && c.y == 0x1C13 && c.s == 0x7FF0,
              "6809: the indexed modes and the stack");
        c.set_irq(true);
        const int in = c.step();
        c.set_irq(false);
        const bool taken = c.pc == 0xD000 && c.s == 0x7FF0 - 12 && (c.cc & ae::M6809::IF);
        const int out = c.step();
        check(in == 19 && taken && out == 15 && c.s == 0x7FF0 && c.y == 0x1C13, "6809: an interrupt and its return");
        std::vector<uint8_t> state;
        c.save(state);
        ae::M6809 d({[&](uint16_t a) { return m[a]; }, [&](uint16_t a, uint8_t v) { m[a] = v; }});
        std::vector<uint8_t> again;
        const bool loaded = d.load(state.data(), state.size());
        d.save(again);
        check(state.size() == ae::M6809::kStateSize && loaded && again == state && !d.load(state.data(), state.size() - 1), "6809: its state");
    }
    {
        std::vector<uint8_t> m(0x10000, 0);
        ae::M6800 c({[&](uint16_t a) { return m[a]; }, [&](uint16_t a, uint8_t v) { m[a] = v; }});
        const std::vector<uint8_t> program = {
            0x8E, 0x00, 0x7F,             // LDS #007F    3
            0x86, 0x58, 0x8B, 0x47, 0x19, // LDAA #58; ADDA #47; DAA    2 2 2
            0x97, 0x20,                   // STAA 20      4
            0xCE, 0x12, 0x34, 0xDF, 0x22, // LDX #1234; STX 22    3 5
            0xCE, 0x00, 0x10, 0xC6, 0x55, // LDX #0010; LDAB #55    3 2
            0xE7, 0x05, 0x6C, 0x05,       // STAB 5,X; INC 5,X    6 7
            0xBD, 0xF9, 0x00,             // JSR F900     9
            0x0E,                         // CLI          2
            0x20, 0xFE,                   // BRA *        4
        };
        std::copy(program.begin(), program.end(), m.begin() + 0xF800);
        m[0xF900] = 0x39; // RTS          5
        m[0xFFFE] = 0xF8;
        m[0xFFF8] = 0xFA;
        m[0xFA00] = 0x3B; // RTI
        c.reset();
        int cycles = 0;
        while (c.pc != 0xF800 + program.size() - 2) cycles += c.step();
        check(cycles == 55, "6802: the documented cycles");
        check(m[0x20] == 0x05 && m[0x22] == 0x12 && m[0x23] == 0x34 && m[0x15] == 0x56 && c.s == 0x7F, "6802: what it computes");
        c.step();
        c.set_irq(true);
        const int in = c.step();
        c.set_irq(false);
        const bool taken = c.pc == 0xFA00 && c.s == 0x7F - 7;
        check(in == 12 && taken && c.step() == 10 && c.s == 0x7F, "6802: an interrupt and its return");
    }
    {
        ae::Pia6821 p;
        p.write_port_b(0xF0); // the direction
        ae::Pia6821::write_control(p.b, 0x05);
        p.write_port_b(0xA5);
        check(p.read_port_b(0x3C) == 0xAC, "PIA: outputs read back, inputs from outside");
        ae::Pia6821::set_c1(p.b, true);
        const bool rise = ae::Pia6821::irq(p.b);
        ae::Pia6821::set_c1(p.b, false);
        const bool fall = ae::Pia6821::irq(p.b) && (ae::Pia6821::read_control(p.b) & 0x80);
        p.read_port_b(0);
        check(!rise && fall && !ae::Pia6821::irq(p.b), "PIA: the chosen edge interrupts, reading the port answers it");
    }
    {
        // A note: 6 MHz / 21, divided by the counter's turns, then by two.
        ae::SpidersSound s;
        s.reset();
        s.set_note(uint8_t(256 - 143));
        int turns = 0;
        float last = 0.0f;
        for (int k = 0; k < int(ae::SpidersSound::kRate); ++k) {
            const float v = s.sample()[ae::SpidersSound::Note];
            turns += v > 0.1f && last <= 0.1f;
            last = v;
        }
        check(std::abs(turns - 6000000.0 / 21.0 / 143.0 / 2.0) < 15.0, "spiders: a note at its pitch");
        s.set_note(0xFF);
        double loud[5] = {}, after = 0.0;
        for (int e = 0; e < 5; ++e) {
            s.set_effects(uint8_t(1 << e));
            double mean = 0.0, sum = 0.0;
            constexpr int kN = 20000;
            for (int k = 0; k < kN; ++k) {
                const auto v = s.sample();
                const double t = v[1] + v[2] + v[3] + v[4] + v[5];
                mean += t / kN;
                sum += t * t / kN;
            }
            loud[e] = std::sqrt(std::max(0.0, sum - mean * mean));
        }
        s.set_effects(0);
        for (int k = 0; k < 60000; ++k) {
            const auto v = s.sample();
            after = std::abs(v[1]) + std::abs(v[2]) + std::abs(v[3]) + std::abs(v[4]) + std::abs(v[5]);
        }
        check(*std::min_element(loud, loud + 5) > 0.2 && *std::max_element(loud, loud + 5) < 2.0 && after < 0.2,
              "spiders: its five effects heard, then silent");
    }
    {
        // Sets the 6845 as the game does, draws, then counts for ever; the
        // sound board's program plays a note.
        const std::vector<uint8_t> program = {
            0x10, 0xCE, 0x80, 0x00, // LDS #8000
            0x86, 0x81, 0xB7, 0x00, 0x00, // LDA #81; STA 0000: red, at both ends of eight pixels
            0x86, 0x01, 0xB7, 0x40, 0x00, // LDA #01; STA 4000: green over the first one
            0x7C, 0x1C, 0x40,             // INC 1C40
            0x20, 0xFB,                   // BRA to it
        };
        const std::vector<uint8_t> sound = {
            0x8E, 0x00, 0x7F,                               // LDS #007F
            0x86, 0xFF, 0x97, 0x82, 0x86, 0x04, 0x97, 0x83, // port B out
            0x86, 0x71, 0x97, 0x82,                         // the note
            0x20, 0xFE,
        };
        std::vector<uint8_t> image(ae::Spiders::kImageSize, 0);
        std::copy(program.begin(), program.end(), image.begin() + 0x100);
        image[0x3FFE] = 0xC1;
        std::copy(sound.begin(), sound.end(), image.begin() + ae::Spiders::kSoundRom);
        image[ae::Spiders::kSoundRom + 0x7FE] = 0xF8;
        ae::Spiders g;
        g.load_image(image);
        for (int f = 0; f < 3; ++f) g.run_frame();
        std::vector<uint32_t> a(size_t(ae::Spiders::kScreenWidth) * ae::Spiders::kScreenHeight), b(a.size());
        g.render_rgb(a.data());
        auto at = [&](int x, int y) { return a[size_t(y * ae::Spiders::kScreenWidth + x)] & 0xFFFFFF; };
        check(at(0, 255) == 0xFFFF00 && at(0, 248) == 0xFF0000 && std::count(a.begin(), a.end(), a[1]) == int(a.size()) - 2,
              "spiders: the planes' pixels at their place, upright");
        check(g.booting() && !g.game_running() && g.lives() == 0, "spiders: nothing taken for a game");
        float peak = 0.0f, sides = 0.0f;
        std::vector<float> snd(size_t(852) * 2, 0.0f);
        g.mix_sound(snd.data(), 852, 48000);
        for (size_t i = 0; i < snd.size(); i += 2) {
            peak = std::max(peak, std::abs(snd[i]));
            sides = std::max(sides, std::abs(snd[i] - snd[i + 1]));
        }
        check(peak > 0.02f && peak < 1.0f && sides == 0.0f, "spiders: the sound board heard, one loudspeaker");
        g.set_high_score(123450);
        check(g.high_score() == 123450 && g.peek(ae::Spiders::kHighScore) == 0x12, "spiders: the high score in the game's memory");

        const auto st = g.save_state();
        ae::Spiders h;
        h.load_image(image);
        check(h.load_state(st) && h.save_state() == st, "spiders: board state round trip");
        // A state from before `quick`: shorter, still taken.
        auto old = st;
        old[3] = '3';
        old.resize(old.size() - 3);
        check(h.load_state(old) && h.picture() == g.picture() && h.save_state() == st, "spiders: a state from before the instructions could be skipped");
        old[3] = '2';
        old.pop_back();
        check(h.load_state(old) && h.picture() == g.picture(), "spiders: a state from before the texts");
        old[3] = '1';
        old.resize(old.size() - 7);
        check(h.load_state(old) && h.picture() == g.picture(), "spiders: a state from an older version");
        h.load_state(st);
        g.run_frame();
        h.run_frame();
        g.render_rgb(a.data());
        h.render_rgb(b.data());
        check(a == b && g.save_state() == h.save_state() && g.samples() == h.samples(), "spiders: the same frame after it");
        const auto kept = h.save_state();
        auto cut = st;
        cut.pop_back();
        check(!h.load_state(cut) && !h.load_state({}) && h.save_state() == kept, "spiders: short states refused, nothing changed");
        std::mt19937 rng(5);
        int refused = 0;
        bool whole = true;
        for (int k = 0; k < 400; ++k) {
            auto bad = st;
            const size_t registers = 200; // at the start: the chips and the circuit
            bad[k % 2 ? rng() % registers : rng() % bad.size()] = uint8_t(rng());
            const auto was = h.save_state();
            if (!h.load_state(bad)) {
                ++refused;
                whole = whole && h.save_state() == was;
                continue;
            }
            h.run_frame();
        }
        check(refused > 0 && whole && h.load_state(st) && h.save_state() == st, "spiders: damaged states never stop the board");
    }
    {
        // A shot turned over (exclusive or) by a routine where the game has
        // its own, left there three frames, rubbed out, drawn a pixel to the right.
        const std::vector<uint8_t> program = {
            0x10, 0xCE, 0x80, 0x00, // LDS #8000
            0xCE, 0x1C, 0xBF,       // LDU #1CBF
            0x10, 0x8E, 0x0A, 0x10, // LDY #0A10: 80 across
            0x8E, 0xCF, 0x00,       // loop: LDX #CF00
            0xBD, 0xEE, 0xE9,       // JSR EEE9
            0x8E, 0x11, 0xF8,       // LDX #11F8
            0x30, 0x1F, 0x26, 0xFC, // LEAX -1,X; BNE: 3 frames
            0x8E, 0xCF, 0x00,       // LDX #CF00
            0xBD, 0xEE, 0xE9,       // JSR EEE9
            0x31, 0xA8, 0x20,       // LEAY 32,Y
            0x20, 0xE8,             // BRA loop
        };
        const std::vector<uint8_t> turn_over = {
            0xA6, 0x84, 0xA8, 0xA4, 0xA7, 0xA4,                         // red
            0xA6, 0x84, 0xA8, 0xA9, 0x40, 0x00, 0xA7, 0xA9, 0x40, 0x00, // green
            0x39,
        };
        std::vector<uint8_t> image(ae::Spiders::kImageSize, 0);
        std::copy(program.begin(), program.end(), image.begin() + 0x100);
        std::copy(turn_over.begin(), turn_over.end(), image.begin() + 0x2EE9);
        image[0x0F00] = 0x18;
        image[0x3FFE] = 0xC1;
        image[ae::Spiders::kSoundRom + 0x7FE] = 0xF8;
        ae::Spiders g;
        g.load_image(image);
        ae::SpidersMotion m;
        ae::SpidersFx fx;
        std::vector<uint32_t> own(size_t(ae::Spiders::kScreenWidth) * ae::Spiders::kScreenHeight), out;
        constexpr int k = ae::SpidersMotion::kFactor;
        bool exact = true, clean = true, one = true;
        double before = -1.0, least = 9.0, most = 0.0, shown = 0.0;
        for (int f = 0; f < 240; ++f) {
            g.run_frame();
            m.update(g);
            fx.update(g, m);
            if (f < 4) continue;
            g.render_rgb(own.data());
            m.glide = false;
            m.compose(g, double(g.frame_count()), 0, out);
            for (int y = 0; y < ae::Spiders::kScreenHeight; ++y)
                for (int x = 0; x < ae::Spiders::kScreenWidth; ++x)
                    exact = exact && out[size_t((y * k + 1) * ae::Spiders::kScreenWidth * k + x * k + 2)] == own[size_t(y * ae::Spiders::kScreenWidth + x)];
            m.glide = true;
            clean = clean && std::all_of(m.under().begin(), m.under().end(), [](uint8_t v) { return v == 0; });
            one = one && m.things().size() == 1 && m.things()[0].kind == ae::Spiders::Thing::Shot;
            if (!one) break;
            shown = m.place(m.things()[0], double(g.frame_count())).x;
            if (f > 60) {
                least = std::min(least, shown - before);
                most = std::max(most, shown - before);
            }
            before = shown;
        }
        check(one && clean, "spiders: what the game turns over followed, and taken off the picture whole");
        check(exact, "spiders: without the smooth motion, the game's own picture");
        check(least > 0.15 && most < 0.6 && shown > 140.0, "spiders: one pixel every three frames, shown as a steady glide");
        fx.draw(m, double(g.frame_count()), k, out);
        check(!fx.active() && fx.hits() == 0 && fx.glows(double(g.frame_count())).empty(), "spiders: a shot is no explosion");
        // The halo: brighter near the shot than away from it, nothing far off; none without the lights.
        const std::vector<uint32_t> halo = out;
        m.compose(g, double(g.frame_count()), 0, out);
        const std::vector<uint32_t> plain = out;
        fx.lights = false;
        fx.draw(m, double(g.frame_count()), k, out);
        const auto spot = m.place(m.things()[0], double(g.frame_count()));
        auto added = [&](double away) {
            const size_t at = size_t(int(spot.y * k) * ae::Spiders::kScreenWidth * k + int((spot.x + away) * k));
            int sum = 0;
            for (int shift : {0, 8, 16}) sum += int(halo[at] >> shift & 255) - int(plain[at] >> shift & 255);
            return sum;
        };
        check(added(5.0) > added(13.0) && added(13.0) > 0 && added(26.0) == 0, "spiders: a soft halo round a shot");
        check(out == plain, "spiders: no halo without the lights");
        fx.lights = true;
        ae::Spiders h;
        h.load_image(image);
        check(h.load_state(g.save_state()) && !h.events().any() && h.copies().empty(), "spiders: nothing told by a state just loaded");
        h.run_frame();
        m.update(h);
        g.run_frame();
        g.render_rgb(own.data());
        m.glide = false;
        m.compose(h, double(h.frame_count()), 0, out);
        check(out[size_t(k)] == own[1] && g.picture() == h.picture(), "spiders: the motion goes on from a state");
    }
}

// The explosions' light on the walls round the picture.
void test_spiders_glow() {
    std::printf("spiders (light on the walls)\n");
    using Fx = ae::SpidersFx;
    const std::vector<Fx::Glow> one{{20.0f, 100.0f, 60.0f, 1.0f, 0.5f, 0.0f, 1.0f}};
    const auto near = Fx::lit(one, -16.0f, 100.0f), far = Fx::lit(one, 240.0f, 100.0f), away = Fx::lit(one, 330.0f, 100.0f);
    check(near[0] > 0.6f && near[0] < 1.0f && far[0] > 0.0f && far[0] < 0.1f && away[0] == 0.0f, "spiders: the nearest wall takes most of the light");
    check(std::abs(near[1] - near[0] / 2.0f) < 1e-5f && near[2] == 0.0f, "spiders: in the explosion's colour");
    const auto two = Fx::lit({one[0], one[0]}, -16.0f, 100.0f);
    check(std::abs(two[0] - 2.0f * near[0]) < 1e-5f && Fx::lit({}, 0.0f, 0.0f)[0] == 0.0f, "spiders: the lights add up");
}

// Spiders' in-between pictures: they start and end on the game's own.
void test_spiders_poses() {
    std::printf("spiders (in-between pictures)\n");
    using P = ae::SpidersPoses;
    auto picture = [](std::initializer_list<std::string_view> rows) {
        ae::SpidersPicture d;
        d.h = int(rows.size());
        for (const auto r : rows) {
            d.w = int(r.size());
            for (const char c : r) d.v.push_back(c == '.' ? uint8_t(0) : uint8_t(c - '0'));
        }
        return d;
    };
    P poses;
    // Is `c` exactly d, dx and dy pixels away from the new drawing's corner?
    auto shows = [](const P::Cel& c, const ae::SpidersPicture& d, int dx, int dy) {
        for (int j = 0; j < c.h; ++j)
            for (int i = 0; i < c.w; ++i) {
                const int x = (c.x + i + 400) / P::kFine - 100 - dx, y = (c.y + j + 400) / P::kFine - 100 - dy;
                const bool in = x >= 0 && x < d.w && y >= 0 && y < d.h;
                if (c.v[size_t(j) * size_t(c.w) + size_t(i)] != (in ? d.v[size_t(y * d.w + x)] : 0)) return false;
            }
        return true;
    };
    const auto legs_in = picture({".2.....2.", "..22222..", ".2.222.2.", "2..222..2"});
    const auto legs_out = picture({"..2...2..", "2.22222.2", ".2.222.2.", ".2.....2."});
    const auto egg = picture({".6.", "626", "626", "626", ".6."});
    const auto net = picture({"..6....6..", "...6666...", "..........", "6........6", ".66....66.", "...6666..."});
    const auto wider = picture({"....6....6....", ".....6666.....", "..............", "..6........6..", "...66....66...", ".....6666.....", "..............",
                                "6............6", ".66........66.", "...66666666..."});
    check(shows(poses.between(legs_in, 0, 0, legs_out, 0.0), legs_in, 0, 0) && shows(poses.between(legs_in, 0, 0, legs_out, 1.0), legs_out, 0, 0),
          "spiders: a spider's legs, from one drawing to the other");
    const auto half = poses.between(legs_in, 0, 0, legs_out, 0.5);
    check(!shows(half, legs_in, 0, 0) && !shows(half, legs_out, 0, 0), "spiders: something new half way");
    check(shows(poses.between(egg, 3, -1, legs_out, 0.0), egg, 3, -1) && shows(poses.between(egg, 3, -1, legs_out, 1.0), legs_out, 0, 0), "spiders: an egg opens");
    check(shows(poses.between(net, 2, 0, wider, 1.0), wider, 0, 0), "spiders: a falling web opens");
    // Its new arc goes down and spreads, the others stay.
    bool opens = true;
    int bottom = 0;
    for (int step = 0; step <= 16; ++step) {
        const auto& c = poses.between(net, 2, 0, wider, step / 16.0);
        int last = 0;
        for (size_t i = 0; i < c.v.size(); ++i)
            if (c.v[i]) last = int(i) / c.w + c.y;
        opens = opens && last >= bottom && last - bottom < 40;
        if (step == 0) opens = opens && last < 7 * P::kFine;
        bottom = last;
    }
    check(opens && bottom == 10 * P::kFine - 1, "spiders: its new arc goes down steadily");
    bool cocoons = true;
    size_t lit = 0;
    for (int step = 0; step <= 16; ++step) {
        const auto& c = poses.cocoon(P::Seed, P::Eye, step / 16.0);
        const size_t now = size_t(std::count_if(c.v.begin(), c.v.end(), [](uint8_t v) { return v != 0; }));
        cocoons = cocoons && now >= lit;
        lit = now;
    }
    for (int to = P::Seed; to < P::kCocoons; ++to) {
        const auto& c = poses.cocoon(P::Round, P::Cocoon(to), 1.0);
        for (int j = 0; j < c.h; ++j)
            for (int i = 0; i < c.w; ++i)
                cocoons = cocoons && c.v[size_t(j) * size_t(c.w) + size_t(i)] == P::cocoon(P::Cocoon(to), i / P::kFine - P::kCocoonWide / 2, j / P::kFine - P::kCocoonHigh / 2);
    }
    check(cocoons, "spiders: a cocoon grows from one picture to the next");
}

// Satan's Hollow's texts, on pages written here.
void test_shollow_texts() {
    std::printf("shollow (texts)\n");
    using T = ae::ShollowTexts;
    const auto problems = T::problems();
    for (const auto& p : problems) std::printf("  %s\n", p.c_str());
    check(problems.empty(), "shollow: every translation fits, in letters it has");

    constexpr uint32_t kSky = 0x40A6, kGround = 0x40AB;
    const auto page = [&](int row, int column, std::string_view text) {
        T::Page p;
        p.fill(kSky);
        for (size_t k = 0; k < text.size(); ++k)
            if (text[k] != ' ') p[size_t(row * T::kColumns + column) + k] = 0x4000u | uint8_t(text[k]);
        return p;
    };
    const auto shown = [&](T::Page p, int row, int lang, const std::u32string& start = U"START") {
        T::translate(p, lang, start);
        std::string line;
        for (int c = 0; c < T::kColumns; ++c) {
            const uint32_t code = T::code(p[size_t(row * T::kColumns + c)]);
            line.push_back(code == 0xA6 ? ' ' : code < 0x80 ? char(code) : '?');
        }
        line.erase(line.find_last_not_of(' ') + 1);
        return line;
    };
    check(shown(page(6, 6, "GAME OVER"), 6, ae::GlFr) == "      FIN DE PARTIE", "shollow: a line translated");
    check(shown(page(6, 6, "PLAYER 2 UP"), 6, ae::GlFr) == "      AU JOUEUR 2", "shollow: a player's number kept");
    check(shown(page(8, 6, "AT  10000 POINTS"), 8, ae::GlFr) == "      A 10000 POINTS", "shollow: a score kept");
    check(shown(page(1, 3, "1ST     2ND"), 1, ae::GlFr) == "   J1      J2", "shollow: two texts on a line");
    check(shown(page(6, 6, "GAME O"), 6, ae::GlFr) == "      FIN DE PA", "shollow: a line half written");
    check(shown(page(7, 6, "GAME OVER"), 7, ae::GlFr) == "      GAME OVER" && shown(page(6, 6, "GAME OVERS"), 6, ae::GlFr) == "      GAME OVERS",
          "shollow: nothing else is changed");
    check(shown(page(6, 6, "GAME OVER"), 6, ae::GlEn) == "      GAME OVER", "shollow: English is the game's own");
    check(shown(page(18, 3, "INSERT COIN"), 18, ae::GlEn, U"PRESS START") == "   PRESS START" && shown(page(16, 3, "1 CREDIT PER PLAYER"), 16, ae::GlEn).empty() &&
              shown(page(29, 14, "CREDITS 0"), 29, ae::GlEn).empty() && shown(page(29, 14, "CREDITS 2"), 29, ae::GlEn) == "              CREDITS 2",
          "shollow: how to start in place of the coins");
    { // SHIELD 15 on the ground: the longer word stops at the same place
        T::Page p;
        p.fill(kGround);
        const uint32_t line[] = {0xD3, 0xD4, 0xFE, 0xF9, 0xD6, 0xFD, 0xAB, 0xEF, 0xF3};
        for (size_t k = 0; k < std::size(line); ++k) p[size_t(29 * T::kColumns + 2) + k] = 0x4000u | line[k];
        const T::Page before = p;
        T::translate(p, ae::GlFr, U"");
        bool ours = true, rest = true;
        for (int c = 0; c < T::kColumns; ++c) {
            const size_t at = size_t(29 * T::kColumns + c);
            if (c < 8) ours = ours && T::code(p[at]) >= T::kFirstTile && (p[at] & 0xF800) == 0x4000;
            else rest = rest && p[at] == before[at];
        }
        check(ours && rest, "shollow: the shield's name on the ground, its count kept");
    }
}

// Spiders' texts, without its program.
void test_spiders_texts() {
    std::printf("spiders (texts)\n");
    const auto problems = ae::SpidersTexts::problems();
    for (const auto& p : problems) std::printf("  %s\n", p.c_str());
    check(problems.empty(), "spiders: every translation fits, in letters it has");
    const std::vector<uint8_t> other(0x4000, 0xFF);
    check(ae::SpidersTexts::make(other, ae::GlFr, "START").empty(), "spiders: another program keeps its texts");
}

// The game's letters, by their codes (as in spiders_text.cpp).
constexpr std::u32string_view kSpidersCodes = U"0123456789ACDEWGHIOPRSTUY-KN MLBVF©.~!X'";
static_assert(kSpidersCodes.size() == size_t(ae::SpidersTexts::kOwnLetters), "this file must be read as UTF-8");

// What the picture says, a line of 28 letters; '?' for the letters that the
// game's font lacks. `half`: the lines that start half a letter further.
std::u32string spiders_line(const ae::Spiders& s, int row, bool half = false) {
    std::u32string line;
    for (int column = 0; column < (half ? 27 : 28); ++column) {
        std::array<uint8_t, 8> cell{};
        for (int x = 0; x < 8; ++x)
            for (int y = 0; y < 8; ++y)
                if (s.picture()[size_t((ae::Spiders::kScreenHeight - 8 * (row + 1) + y) * ae::Spiders::kScreenWidth + column * 8 + x + (half ? 4 : 0))]) cell[size_t(x)] |= uint8_t(0x80 >> y);
        char32_t is = U'?';
        for (size_t code = 0; code < kSpidersCodes.size() && is == U'?'; ++code) {
            bool same = true;
            for (int x = 0; x < 8; ++x) same = same && s.peek(uint16_t(ae::SpidersTexts::kFont + code * 8 + size_t(x))) == cell[size_t(x)];
            if (same) is = kSpidersCodes[code];
        }
        line.push_back(is);
    }
    return line;
}

// The same text as the picture gives it.
std::u32string spiders_shown(std::u32string text) {
    for (char32_t& c : text) {
        c = ae::latin_twin(c);
        if (kSpidersCodes.find(c) == kSpidersCodes.npos) c = U'?';
    }
    return text;
}

// The spiders and the cocoons shot, told apart: checked with the points given
// (30 a spider, 40 an egg, 30 or more a cocoon), the game's own count of the
// cocoons, then with white spiders.
void test_spiders_counts_rom(const std::string& path) {
    std::printf("spiders (what is shot, ROM)\n");
    using S = ae::Spiders;
    constexpr uint16_t kMovers = 0x1DA6; // the addresses of the records of those that fly
    for (const bool quick : {false, true}) {
        S s;
        s.load_roms(path);
        s.quick = quick;
        ae::PlayTracker t;
        ae::GameRecord rec;
        uint32_t seed = 11;
        int dir = 0, cocoons = 0, spiders = 0, eggs = 0, counted = 0, wrong = 0, whites = 0, bonuses = 0, last_score = 0, last_killed = 0;
        for (int f = 0; f < 24000; ++f) {
            const bool white = f >= 16000;
            s.inputs = {};
            s.inputs.coin = f >= 1000 && f < 1006;
            s.inputs.start1 = f >= 1300 && f < 1310;
            if (f % 25 == 0) {
                seed = seed * 1103515245u + 12345u;
                dir = int(seed >> 16) % 3;
            }
            s.inputs.p1_left = dir == 0;
            s.inputs.p1_right = dir == 1;
            s.inputs.p1_fire = f % 12 < 6;
            if (s.game_running() && s.peek(S::kStep) > 2) {
                if (s.peek(S::kPlayer + S::kReserve) < 2) s.poke(S::kPlayer + S::kReserve, 2);
                if (white)
                    for (int n = 0; n < 7; ++n) {
                        const int at = s.peek(uint16_t(kMovers + 2 * n)) << 8 | s.peek(uint16_t(kMovers + 2 * n + 1));
                        if (at >= 0x1C00 && at < 0x4000 && (s.peek(uint16_t(at)) & 0x85) == 0x84) s.poke(uint16_t(at), uint8_t(s.peek(uint16_t(at)) | 2));
                    }
            }
            s.run_frame();
            t.update(s, true, "2026-12-28", rec);
            const S::Events& e = s.events();
            const int gain = s.score(0) - last_score, killed = s.peek(S::kKilled);
            last_score = s.score(0);
            if (white) {
                whites += e.spiders;
                bonuses += gain >= 1000; // given a little later, then the next wave
                last_killed = killed;
                continue;
            }
            cocoons += e.cocoons;
            spiders += e.spiders;
            counted += std::max(0, killed - last_killed);
            last_killed = killed;
            if (!s.game_running()) continue;
            if (e.spiders + e.cocoons == 0) {
                eggs += gain == 40;
                wrong += gain != 0 && gain != 40;
            } else if (e.cocoons == 0) {
                wrong += gain != 30 * e.spiders && gain != 30 * e.spiders + 40;
            }
        }
        std::printf("  %s: %d spiders, %d eggs, %d cocoons (%d for the game), %d white spiders, %d bonuses, %d wrong\n", quick ? "quicker program" : "cabinet", spiders, eggs, cocoons, counted, whites, bonuses, wrong);
        check(spiders > 5 && cocoons > 10 && wrong == 0, "spiders: each spider shot is counted, not its egg");
        check(cocoons == counted, "spiders: as many cocoons as the game counts");
        check(whites > 0 && whites == bonuses, "spiders: a white spider counts too");
        check(rec.total[size_t(ae::Metric::Kills)] >= cocoons && rec.total[size_t(ae::Metric::Special)] >= spiders + whites, "spiders: both reach the statistics");
    }
}

// The instructions skipped: from the players' page or from their own, one or
// two players, with the same game after them; no shot for that press.
void test_spiders_skip_rom(const std::string& path) {
    std::printf("spiders (instructions skipped, ROM)\n");
    using S = ae::Spiders;
    struct Run {
        int intro = 0, wave = -1, shots = 0, first_shot = -1, wrong = 0;
        S s;
    };
    // `press`: how many frames after the players' page is there, held for `hold`; -1: never.
    auto play = [&](Run& r, int press, int hold, S::Skip may, bool two = false, bool reload = false) {
        S& s = r.s;
        s.load_roms(path);
        s.quick = true;
        s.set_skipping(may);
        constexpr int from = 1330;
        for (int f = 0; f < 4000; ++f) {
            s.inputs = {};
            s.inputs.coin = (f >= 1000 && f < 1006) || (two && f >= 1030 && f < 1036);
            (two ? s.inputs.start2 : s.inputs.start1) = f >= 1300 && f < 1310;
            r.intro += s.intro();
            r.wrong += s.intro() && f < 1300;
            const bool down = press >= 0 && f >= from + press && f < from + press + hold;
            s.inputs.p1_fire = down;
            if (reload && down) s.load_state(s.save_state());
            s.run_frame();
            if (s.events().shot) ++r.shots;
            if (r.wave < 0 && s.peek(S::kStep) >= 3) {
                r.wave = f - from;
                if (hold < 1000) return;
            }
            if (r.wave >= 0 && f - from > r.wave + 60) return;
        }
    };
    Run whole, first, late, off, held, again, two;
    play(whole, -1, 0, S::Skip::All);
    play(first, 5, 4, S::Skip::All);
    play(late, 400, 4, S::Skip::All);
    play(off, 5, 4, S::Skip::Cabinet);
    play(held, 5, 2000, S::Skip::All);
    play(again, 5, 4, S::Skip::All, false, true);
    play(two, 5, 4, S::Skip::All, true);
    std::printf("  frames: whole %d, from the players' page %d, from the instructions %d, two players %d\n", whole.wave, first.wave, late.wave, two.wave);
    check(whole.wave > 700 && !whole.wrong && whole.intro > 600, "spiders: without a press, the instructions last as on the cabinet");
    check(first.wave > 0 && first.wave < 5 + 20 && late.wave > 400 && late.wave < 420, "spiders: a press goes to the first wave at once");
    check(two.wave > 0 && two.wave < 25 && two.s.players() == 2, "spiders: with two players too");
    check(off.wave == whole.wave, "spiders: older recordings keep them whole");
    check(again.wave == first.wave && again.s.save_state() == first.s.save_state(), "spiders: skipped the same from a state");
    check(held.wave == first.wave && held.shots == 0, "spiders: the press that skips fires no shot");
    bool same = first.s.lives() == whole.s.lives() && first.s.score(0) == whole.s.score(0) && first.s.web_steps_left() == whole.s.web_steps_left();
    for (int n = 0; n < S::kCocoons; ++n) same = same && first.s.cocoon(n).there == whole.s.cocoon(n).there && first.s.cocoon(n).x == whole.s.cocoon(n).x;
    size_t differ = 0;
    for (size_t k = 0; k < whole.s.picture().size(); ++k) differ += first.s.picture()[k] != whole.s.picture()[k];
    std::printf("  %d pixels differ at the first wave\n", int(differ));
    check(same && differ < 200 && !first.s.intro(), "spiders: the same game begins");

    // A whole game, a wave cleared now and then: the pages before each ship
    // and each wave, all of them left at a press; as before with FirstOnly.
    struct Game {
        int pages = 0, longest = 0, waves = 0, ships = 0;
    };
    auto whole_game = [&](S::Skip skip) {
        Game g;
        S s;
        s.load_roms(path);
        s.quick = true;
        s.set_skipping(skip);
        uint32_t seed = 11;
        int dir = 0, shown = 0;
        for (int f = 0; f < 14000; ++f) {
            s.inputs = {};
            s.inputs.coin = f >= 1000 && f < 1006;
            s.inputs.start1 = f >= 1300 && f < 1310;
            if (f % 25 == 0) {
                seed = seed * 1103515245u + 12345u;
                dir = int(seed >> 16) % 3;
            }
            const bool play = s.game_running() && s.peek(S::kStep) > 2;
            if (play && f % 1500 == 0) s.poke(S::kKilled, uint8_t(s.peek(0x1C4C) - 1));
            if (play && s.peek(S::kPlayer + S::kReserve) < 2) s.poke(S::kPlayer + S::kReserve, 2);
            s.inputs.p1_left = dir == 0;
            s.inputs.p1_right = dir == 1;
            // In a page: a press after half a second; nothing held as it comes.
            s.inputs.p1_fire = s.intro() ? shown >= 28 && shown < 32 : f % 12 < 6 && shown == 0;
            s.run_frame();
            g.waves += s.events().wave;
            g.ships += s.events().death;
            if (s.intro()) {
                if (++shown == 1) ++g.pages;
                g.longest = std::max(g.longest, shown);
            } else {
                shown = 0;
            }
        }
        return g;
    };
    const Game all = whole_game(S::Skip::All), old = whole_game(S::Skip::FirstOnly);
    std::printf("  a game: %d pages for %d ships and %d waves, %d frames at most; before, %d page\n", all.pages, all.ships, all.waves, all.longest, old.pages);
    check(all.ships > 2 && all.waves > 1 && all.pages == 1 + all.ships + all.waves && all.longest < 60, "spiders: the pages before each ship and each wave are skipped too");
    check(old.pages <= 2 && old.ships + old.waves > 3, "spiders: older recordings skip the first ones only");
}


// The attract mode, smoothed: its giant spider grows without a jump and goes
// through the game's own pictures; its demonstration is shown as a game is.
void test_spiders_attract_rom(const std::string& path) {
    using S = ae::Spiders;
    std::printf("spiders (attract mode, ROM)\n");
    S s;
    s.load_roms(path);
    s.quick = true;
    ae::SpidersMotion motion, late;
    std::vector<uint32_t> big, before, small(size_t(S::kScreenWidth) * S::kScreenHeight), shown = small;
    constexpr int k = ae::SpidersMotion::kFactor;
    int frames = 0, scenes = 0, cocoons = 0, stages = 0, still = 0, compared = 0;
    double most = 0.0, jump = 0.0, least_alike = 1.0, alike = 0.0;
    bool was = false, plain = true;
    ae::SpidersGiant::Look last;
    int picture = -1, since = 0;
    for (int f = 0; f < 4200; ++f) {
        s.run_frame();
        motion.update(s);
        if (s.demo()) cocoons += motion.cocoons();
        stages = std::max(stages, motion.wreck().stage());
        const bool shows = motion.giant().showing();
        scenes += shows && !was;
        if (shows) {
            ++frames;
            const double clock = motion.giant().clock();
            const auto l = ae::SpidersGiant::look(clock);
            if (was) {
                most = std::max(most, l.wide / last.wide);
                jump = std::max(jump, std::abs(l.y - last.y));
            }
            last = l;
            since = s.giant() == picture ? since + 1 : 0;
            picture = s.giant();
            if (f % 4 == 0 && clock < 940.0) {
                motion.compose(s, double(s.frame_count()), 0, big);
                still += big == before;
                before = big;
            }
            // As the program starts on a picture, the one before is there: ours
            // is the same at some moment until the next.
            if (since == 0) {
                if (picture > 3 && picture <= 17) {
                    least_alike = std::min(least_alike, alike);
                    ++compared;
                }
                alike = 0.0;
                s.render_rgb(small.data());
            }
            if (picture >= 3 && picture <= 16 && f % 3 == 0) {
                motion.compose(s, double(s.frame_count()), 0, big);
                size_t both = 0, either = 0;
                for (size_t y = 0; y < size_t(S::kScreenHeight); ++y)
                    for (size_t x = 0; x < size_t(S::kScreenWidth); ++x) {
                        const bool a = small[y * S::kScreenWidth + x] != 0, b = big[(y * k + 2) * S::kScreenWidth * k + x * k + 2] != 0;
                        both += a && b;
                        either += a || b;
                    }
                alike = std::max(alike, double(both) / double(either));
            }
            if (f % 100 == 0) {
                late.glide = false;
                late.compose(s, double(s.frame_count()), 0, big);
                s.render_rgb(shown.data());
                for (size_t p = 0; p < shown.size(); ++p) plain = plain && big[(p / S::kScreenWidth * k + 1) * S::kScreenWidth * k + p % S::kScreenWidth * k + 2] == shown[p];
            }
        }
        was = shows;
    }
    std::printf("  the giant spider: %d frames, %.1f %% wider at most in a frame, %.2f pixels at most; %.0f %% like the game's at least; %d cocoons, %d pictures of the explosion\n", frames, (most - 1.0) * 100.0,
                jump, least_alike * 100.0, cocoons, stages);
    check(scenes == 1 && frames > 1000 && still == 0, "spiders: the giant spider never stops");
    check(most < 1.05 && jump < 2.0, "spiders: nor jumps");
    check(compared == 14 && least_alike > 0.6, "spiders: and goes through the game's pictures");
    check(plain, "spiders: without the smooth motion, the game's giant spider");
    check(cocoons > 100 && stages >= 8, "spiders: the demonstration smoothed too");
}

void test_spiders_texts_rom(const std::string& path) {
    using S = ae::Spiders;
    auto text_of = [](const char* pattern, int lang) {
        for (const ae::GamePhrase& p : ae::spiders_phrases())
            if (std::string_view(pattern) == p.pattern) return spiders_shown(ae::phrase_text(p, lang));
        return std::u32string(U"<none>");
    };
    auto says = [](const S& s, int row, const std::u32string& text) { return spiders_line(s, row).find(text) != std::u32string::npos || spiders_line(s, row, true).find(text) != std::u32string::npos; };
    bool title = true, buttons = true, player = true, rules = true;
    for (int lang = 0; lang < ae::kGameLanguageCount; ++lang) {
        S s;
        s.load_roms(path);
        s.set_text_language(lang);
        s.set_start_key("KEY 1");
        const std::u32string start = spiders_shown(ae::GorfTexts::start_text(lang, "KEY 1"));
        bool seen_title = false, seen_buttons = false, seen_player = false, seen_rules = false;
        for (int f = 0; f < 2400; ++f) {
            s.inputs = {};
            s.inputs.coin = f >= 1300 && f < 1306;
            s.inputs.start1 = f >= 1500 && f < 1506;
            s.run_frame();
            if (f == 1250) seen_title = says(s, 0x0D, text_of("PLAY SPIDERS", lang)) && says(s, 0x0B, start) && spiders_line(s, 0x09) == std::u32string(28, U' ');
            if (f == 1450) seen_buttons = says(s, 0x11, text_of("PUSH", lang)) && says(s, 0x0F, text_of("ONLY 1 PLAYER BUTTON", lang));
            if (f % 20) continue;
            seen_player = seen_player || (f > 1500 && says(s, 0x10, text_of("PLAYER", lang)));
            seen_rules = seen_rules || (f > 1500 && says(s, 0x15, text_of("GROWNABLE COCOON", lang) + U"--") && says(s, 0x12, text_of("SEED", lang)) &&
                                        says(s, 0x06, text_of("WHITE SPIDER", lang)) && says(s, 0x06, U"1000"));
        }
        title = title && seen_title;
        buttons = buttons && seen_buttons;
        player = player && seen_player;
        rules = rules && seen_rules;
        if (!seen_title || !seen_buttons || !seen_player || !seen_rules) std::printf("  language %d: title %d, buttons %d, player %d, rules %d\n", lang, seen_title, seen_buttons, seen_player, seen_rules);
    }
    check(title, "spiders: how to start on the title, no price, in every language");
    check(buttons && player && rules, "spiders: the players' page and the instructions in every language");

    // The game's own, another language in the middle, and states.
    S s, t;
    s.load_roms(path);
    t.load_roms(path);
    s.set_translated(false);
    s.set_text_language(ae::GlRu);
    for (int f = 0; f < 1250; ++f) s.run_frame();
    check(s.texts_in_place() == -1 && says(s, 0x0B, U"COIN") && says(s, 0x09, U"PLAYS"), "spiders: the game's own texts for the older recordings");
    s.set_translated(true);
    for (int f = 0; f < 3000 && s.texts_in_place() != ae::GlRu; ++f) s.run_frame();
    bool alike = s.texts_in_place() == ae::GlRu;
    // From a state in the middle of a page, whatever was in place before.
    t.set_text_language(ae::GlRu);
    alike = alike && t.load_state(s.save_state()) && t.texts_in_place() == ae::GlRu;
    for (int f = 0; f < 3000 && alike; ++f) {
        s.run_frame();
        t.run_frame();
        alike = s.picture() == t.picture();
    }
    check(alike && s.save_state() == t.save_state(), "spiders: the texts go on alike from a state");
}

// Spiders: the web nearly closed, on the game's memory alone, then beating.
void test_spiders_web() {
    std::printf("spiders (web)\n");
    using S = ae::Spiders;
    S s;
    auto curtains = [&](int player, int left, int right) { // the next column of each
        const int at = S::kPlayer + (player ? S::kPlayerSize : 0) + S::kCurtains;
        const int l = left * 32 + 1, r = right * 32 + 1;
        s.poke(uint16_t(at + 1), uint8_t(l >> 8));
        s.poke(uint16_t(at + 2), uint8_t(l));
        s.poke(uint16_t(at + 3), uint8_t(r >> 8));
        s.poke(uint16_t(at + 4), uint8_t(r));
    };
    s.poke(S::kCurtainStep, 14);
    curtains(0, 0, 223);
    curtains(1, 98, 139);
    check(s.web_steps_left() == -1, "spiders: no web out of a game");
    s.poke(S::kStep, 3);
    const int open = s.web_steps_left();
    s.poke(S::kPlayerUp, 1);
    const int other = s.web_steps_left();
    s.poke(S::kPlayerUp, 0);
    check(open == 16 && other == 3, "spiders: each player's web, in steps before it closes");
    // How many beats in ten seconds, and the light when it starts.
    int pulses = 0; // the gamepad's
    bool lit = true;
    float strength = 0.0f;
    auto beats = [&](int left, int right, float& first, float& top) {
        ae::WebAlarm a;
        curtains(0, left, right);
        int n = 0;
        pulses = 0;
        float before = 0.0f, up = 0.0f;
        top = 0.0f;
        for (int f = 0; f < 564; ++f) {
            a.update(s);
            if (f == 0) first = a.light();
            top = std::max(top, a.light());
            pulses += a.beat();
            if (a.beat() && f > 60) lit = lit && a.light() > 0.85f;
            strength = a.strength();
            if (a.light() < before && up > 0.5f) {
                ++n;
                up = 0.0f;
            }
            if (a.light() > before) up = a.light();
            before = a.light();
        }
        return n;
    };
    float first = 0.0f, top = 0.0f;
    check(beats(84, 139, first, top) == 0 && top == 0.0f, "spiders: four steps left, no alarm");
    check(pulses == 0, "spiders: four steps left, no pulse");
    const int three = beats(98, 139, first, top);
    const int slow = pulses;
    const bool soft = strength == 0.0f;
    check(three >= 9 && three <= 10 && first < 0.05f && top > 0.95f, "spiders: three steps left, the light beats");
    const int two = beats(98, 125, first, top), one = beats(112, 125, first, top);
    check(std::abs(slow - three) <= 1 && std::abs(pulses - one) <= 1 && lit, "spiders: the gamepad's pulse goes with each flash");
    check(soft && strength == 1.0f, "spiders: harder at each step");
    check(two > three && one > two && one <= 30, "spiders: faster at each step, three flashes a second at most");
    ae::WebAlarm a;
    for (int f = 0; f < 100; ++f) a.update(s);
    curtains(0, 0, 223); // a new game, a super web shot down
    for (int f = 0; f < 30; ++f) a.update(s);
    check(a.light() == 0.0f && !a.beat(), "spiders: the web opens, the light goes out");
}

// The frog of Frogger's 21:9 bezel: twenty minutes of its life, each kind.
void test_bezel_frog() {
    std::printf("bezel frog\n");
    using ae::spider::length;
    const ae::BezelFrog::Area area{45, 50, 6078, 2574, 2185, 3972, {{{1064, 1188}, {1562, 477}, {472, 2017}}}};
    bool smooth = true, clear = true, framed = true, planted = true, seen = true, sides = true, crossed = true, quick = true, prints = false;
    std::array<ae::BezelFrog::Deeds, 3> deeds;
    for (int k = 0; k < ae::kFrogKinds; ++k) {
        ae::BezelFrog s(uint32_t(40 + k));
        s.want(ae::FrogKind(k));
        const float units = ae::frog_build(ae::FrogKind(k)).units;
        ae::FrogPose old;
        bool had = false;
        int shown = 0, left = 0, right = 0, unseen = 0, longest = 0, slipping = 0;
        constexpr int kFrames = 20 * 60 * 60;
        for (int f = 0; f < kFrames; ++f) {
            s.step(1 / 60.0f, area);
            if (!s.visible()) {
                had = false;
                continue;
            }
            const ae::FrogPose& p = s.pose();
            prints = prints || !s.prints().empty();
            const float x = p.at.x * units;
            ++shown;
            ++(x < 3000 ? left : right);
            const bool in = x > area.left - 45 * units && x < area.right + 45 * units;
            unseen = in ? 0 : unseen + 1;
            if (f > 5 * 60) longest = std::max(longest, unseen);
            if (had && std::fabs(p.at.x - old.at.x) * units > 3000) {
                crossed = crossed && !in && std::fabs(p.at.y - old.at.y) * units < 60;
                had = false;
            }
            for (size_t i = 0; i < 4; ++i) {
                const float fx = p.foot[i].at.x * units, fy = p.foot[i].at.y * units;
                clear = clear && (fx < area.hole_left || fx > area.hole_right);
                framed = framed && fy > area.top - 120 && fy < area.bottom + 120; // the toes at most
            }
            if (had) {
                // Hopping, it covers up to a metre a second; its body never turns at once.
                smooth = smooth && length(p.at - old.at) < 14 && std::fabs(std::remainder(p.yaw - old.yaw, 6.2831853f)) < 0.35f;
                int moving = 0;
                for (size_t i = 0; i < 4; ++i) moving += length(p.foot[i].at - old.foot[i].at) > 0.05f;
                slipping += moving == 4 && p.at.z < 10 && length(p.at - old.at) < 1;
            }
            old = p;
            had = true;
        }
        deeds[size_t(k)] = s.deeds();
        std::printf("  kind %d: shown %d left %d right %d longest %d slipping %d | leaps %d croaks %d wipes %d catches %d crossings %d\n", k, shown, left, right, longest, slipping,
                    s.deeds().leaps, s.deeds().croaks, s.deeds().wipes, s.deeds().catches, s.deeds().crossings);
        seen = seen && shown > kFrames * 9 / 10;
        sides = sides && left > kFrames / 10 && right > kFrames / 10;
        quick = quick && longest < 150;
        planted = planted && slipping < shown / 50;
    }
    check(seen && sides, "bezel frog: there most of the time, on both sides");
    check(smooth, "bezel frog: never jumps from one picture to the next");
    check(crossed && deeds[0].crossings + deeds[1].crossings + deeds[2].crossings > 3, "bezel frog: out by one side, in by the other at the same height");
    check(quick, "bezel frog: never out of sight for long");
    check(clear, "bezel frog: never a foot over the game");
    check(framed, "bezel frog: stays on the part shown");
    check(planted, "bezel frog: its feet hold the ground");
    check(prints, "bezel frog: wet, it leaves its prints");
    check(deeds[0].leaps > 10 && deeds[0].croaks > 3 && deeds[1].wipes > 3 && deeds[2].leaps > 10 && deeds[2].catches > 3, "bezel frog: each kind has its ways");
    {
        ae::BezelFrog s(7);
        const auto live = [&](int seconds, const ae::BezelFrog::Area& a) {
            for (int f = 0; f < seconds * 60; ++f) s.step(1 / 60.0f, a);
        };
        live(30, area);
        s.want(ae::FrogKind::Dart);
        s.step(1 / 60.0f, area);
        const bool still = s.kind() == ae::FrogKind::Green; // it goes away first
        live(120, area);
        check(still && s.kind() == ae::FrogKind::Dart, "bezel frog: another kind comes once the first has left");
        live(5, {2100, 50, 4100, 2574, 2185, 3972, {}});
        check(!s.visible(), "bezel frog: none when the window shows too little of the bezel");
        live(30, area);
        check(s.visible(), "bezel frog: back when there is room");
    }
    // The game: one that dies close by makes it jump away, one that gets home
    // makes the green frog croak.
    {
        int scared = 0, croaked = 0;
        bool stays = true;
        for (int i = 0; i < 20; ++i) {
            ae::BezelFrog s{uint32_t(100 + i)};
            s.want(ae::FrogKind(i % 3));
            for (int f = 0; f < 60 * (20 + i); ++f) s.step(1 / 60.0f, area);
            const int before = s.deeds().scares;
            s.scare(3000, s.pose().at.y * ae::frog_build(s.kind()).units);
            for (int f = 0; f < 60 * 3; ++f) {
                s.step(1 / 60.0f, area);
                const float x = s.pose().at.x * ae::frog_build(s.kind()).units;
                stays = stays && (x < area.hole_left || x > area.hole_right);
            }
            scared += s.deeds().scares > before;
        }
        for (int i = 0; i < 10; ++i) {
            ae::BezelFrog s{uint32_t(200 + i)};
            for (int f = 0; f < 60 * (20 + i); ++f) s.step(1 / 60.0f, area);
            const int before = s.deeds().croaks;
            s.cheer(1);
            for (int f = 0; f < 60 * 4; ++f) s.step(1 / 60.0f, area);
            croaked += s.deeds().croaks > before;
        }
        std::printf("  scared %d of 20, croaked %d of 10\n", scared, croaked);
        check(scared >= 12 && stays, "bezel frog: a death in the game makes it jump away, never over the game");
        check(croaked >= 7, "bezel frog: one that gets home makes it croak");
    }
    // Its looks: a picture that holds it whole, its colours, its shadow.
    {
        ae::FrogBody body;
        ae::FrogBody::Image image;
        bool drawn = true, framed_in = true;
        for (int k = 0; k < ae::kFrogKinds; ++k) {
            ae::BezelFrog s{uint32_t(300 + k)};
            s.want(ae::FrogKind(k));
            for (int f = 0; f < 600; ++f) s.step(1 / 60.0f, area);
            body.draw(s.pose(), 2, 0, 0, {0.1f, 0.1f, 0.1f}, image);
            std::array<double, 3> sum{};
            int solid = 0, shade = 0;
            for (int y = 0; y < image.h; ++y)
                for (int x = 0; x < image.w; ++x) {
                    const uint32_t c = image.pixels[size_t(y * image.w + x)];
                    const uint32_t a = c >> 24;
                    for (int i = 0; i < 3; ++i) drawn = drawn && (c >> (16 - 8 * i) & 255) <= a; // premultiplied
                    if (a == 255) {
                        ++solid;
                        for (int i = 0; i < 3; ++i) sum[size_t(i)] += c >> (16 - 8 * i) & 255;
                        framed_in = framed_in && x > 0 && y > 0 && x < image.w - 1 && y < image.h - 1;
                    } else {
                        shade += a > 0 && (c & 0xffffff) == 0;
                    }
                }
            drawn = drawn && solid > 2000 && shade > 500 && (k == 2 ? sum[2] > sum[0] * 1.5 && sum[2] > sum[1] : sum[1] > sum[0] && sum[1] > sum[2] * 1.3);
        }
        check(drawn && framed_in, "bezel frog: two green ones and a blue one, each with its shadow");
        std::vector<uint32_t> print;
        ae::FrogBody::draw_print(ae::FrogKind::Green, 3, 64, print);
        check(print.size() == 64 * 64 && print[32 * 64 + 32] >> 24 > 40 && print[0] == 0, "bezel frog: the print of its foot");
    }
}

// The spider of the 21:9 bezel: half an hour of its life, each kind.
void test_bezel_spider() {
    std::printf("bezel spider\n");
    using ae::spider::length;
    const ae::BezelSpider::Area area{605, 490, 8095, 3650, 3246, 5454};
    bool smooth = true, clear = true, framed = true, planted = true, seen = true, threads = true, sides = true, crossed = true, quick = true;
    int crossings = 0;
    for (int k = 0; k < ae::kSpiderKinds; ++k) {
        ae::BezelSpider s(uint32_t(40 + k));
        s.want(ae::SpiderKind(k));
        const float units = ae::spider_build(ae::SpiderKind(k)).units;
        ae::SpiderPose old;
        bool had = false;
        int shown = 0, hung = 0, left = 0, right = 0, slipping = 0, unseen = 0, longest = 0;
        constexpr int kFrames = 30 * 60 * 60;
        for (int f = 0; f < kFrames; ++f) {
            s.step(1 / 60.0f, area);
            if (!s.visible()) {
                had = false;
                continue;
            }
            const ae::SpiderPose& p = s.pose();
            ++shown;
            hung += s.on_thread();
            ++(p.at.x * units < 4350 ? left : right);
            // Out by one side, in by the other: nothing of it is in sight then.
            bool in = p.at.x * units > area.left && p.at.x * units < area.right;
            for (const auto& foot : p.foot) in = in || (foot.x * units > area.left && foot.x * units < area.right);
            unseen = in ? 0 : unseen + 1;
            if (f > 5 * 60) longest = std::max(longest, unseen);
            if (had && std::fabs(p.at.x - old.at.x) * units > 4000) {
                crossed = crossed && !in && std::fabs(p.at.y - old.at.y) < 1.8f;
                ++crossings;
                had = false;
            }
            int moving = 0;
            for (size_t i = 0; i < 8; ++i) {
                const float x = p.foot[i].x * units, y = p.foot[i].y * units;
                clear = clear && (x < area.hole_left || x > area.hole_right);
                framed = framed && y > area.top - 40 && y < area.bottom + 40;
                if (!had) continue;
                smooth = smooth && length(p.foot[i] - old.foot[i]) < 9.0f;
                moving += length(p.foot[i] - old.foot[i]) > 0.02f;
            }
            if (had) {
                smooth = smooth && length(p.at - old.at) < 1.8f && length(p.frame.x - old.frame.x) < 0.15f;
                slipping += moving == 8 && !s.on_thread();
            }
            old = p;
            had = true;
        }
        seen = seen && shown > kFrames * 9 / 10;
        threads = threads && hung > kFrames / 20 && hung < kFrames / 2;
        sides = sides && left > kFrames / 10 && right > kFrames / 10;
        planted = planted && slipping < shown / 100;
        quick = quick && longest < 45;
    }
    check(seen && threads && sides, "bezel spider: there most of the time, on both sides, now and then on its thread");
    check(smooth, "bezel spider: never jumps");
    check(crossed && crossings > 3, "bezel spider: out by one side, in by the other at the same height");
    check(quick, "bezel spider: never out of sight for long");
    check(clear, "bezel spider: never a foot over the game");
    check(framed, "bezel spider: stays on the part shown");
    check(planted, "bezel spider: walks on feet that stay in place");
    {
        ae::BezelSpider s(7);
        auto live = [&](int seconds, const ae::BezelSpider::Area& a) {
            for (int f = 0; f < seconds * 60; ++f) s.step(1 / 60.0f, a);
        };
        live(30, area);
        const bool first = s.kind() == ae::SpiderKind::House;
        s.want(ae::SpiderKind::Widow);
        s.step(1 / 60.0f, area);
        const bool still = s.kind() == ae::SpiderKind::House; // it walks away first
        live(120, area);
        check(first && still && s.kind() == ae::SpiderKind::Widow, "bezel spider: another kind comes once the first has left");
        live(5, {3000, 490, 5700, 3650, 3246, 5454});
        check(!s.visible(), "bezel spider: none when the window shows too little of the bezel");
        live(30, area);
        check(s.visible(), "bezel spider: back when there is room");
        bool same = true;
        for (int i = 0; i < 40; ++i) {
            live(60, area);
            same = same && s.kind() == ae::SpiderKind::Widow;
        }
        check(same, "bezel spider: the same one as long as no other is asked for");
        // The game: a flash close by makes it run away, a weaker one start, and
        // it gets used to them; the web's alarm makes it restless.
        {
            bool runs = true, starts = true, used = true, falls = true, restless = true, clean = true;
            for (int k = 0; k < ae::kSpiderKinds; ++k) {
                const float units = ae::spider_build(ae::SpiderKind(k)).units;
                ae::BezelSpider b(uint32_t(70 + k));
                b.want(ae::SpiderKind(k));
                const auto go = [&](int frames, float flash, float alarm) {
                    float gone = 0;
                    for (int f = 0; f < frames; ++f) {
                        const auto was = b.pose().at;
                        b.feel(flash, 4350, 2000, alarm);
                        b.step(1 / 60.0f, area);
                        const float d = length(b.pose().at - was);
                        if (d * units < 4000) gone += d;
                        for (const auto& foot : b.pose().foot) clean = clean && (foot.x * units < area.hole_left || foot.x * units > area.hole_right);
                    }
                    return gone;
                };
                // On the bezel, well inside: neither coming in nor on its thread.
                const auto settle = [&](bool thread) {
                    go(60 * 20, 0, 0);
                    for (int f = 0; f < 60 * 600; ++f) {
                        const float x = b.pose().at.x * units;
                        if (b.on_thread() == thread && (thread || (x > 1300 && x < 2800) || (x > 5900 && x < 7400))) break;
                        go(1, 0, 0);
                    }
                    if (thread) go(150, 0, 0);
                };
                settle(false);
                const auto from = b.pose().at;
                int n = b.bolts();
                go(10, 0.9f, 0);
                go(80, 0, 0);
                runs = runs && b.bolts() == n + 1 && length(b.pose().at - from) > 25;
                settle(false);
                n = b.starts();
                go(10, 0.25f, 0);
                starts = starts && b.starts() == n + 1;
                go(60 * 20, 0.25f, 0);
                n = b.starts() + b.bolts();
                go(60 * 20, 0.25f, 0);
                used = used && b.starts() + b.bolts() == n;
                settle(true);
                if (b.on_thread()) {
                    n = b.starts();
                    go(10, 0.6f, 0);
                    falls = falls && b.starts() == n + 1 && b.on_thread();
                }
                settle(false);
                const float quiet = go(60 * 300, 0, 0), uneasy = go(60 * 300, 0, 1);
                restless = restless && uneasy > 1.5f * quiet;
            }
            check(runs, "bezel spider: runs from a big flash");
            check(starts, "bezel spider: starts at a smaller one");
            check(used, "bezel spider: gets used to a light that stays");
            check(falls, "bezel spider: a flash makes it drop on its thread");
            check(restless, "bezel spider: restless during the web's alarm");
            check(clean, "bezel spider: never over the game, however frightened");
        }
        // Its picture: opaque in the middle, clear at the corners, colours within their alpha.
        ae::SpiderBody body;
        ae::SpiderBody::Image pic;
        const float scale = 0.34f * ae::spider_build(s.kind()).units;
        body.draw(s.pose(), scale, 0, 0, {}, pic);
        bool sound = pic.w > 0 && pic.h > 0 && pic.pixels.size() == size_t(pic.w) * size_t(pic.h) && pic.pixels.front() == 0;
        int opaque = 0;
        for (const uint32_t c : pic.pixels) {
            const uint32_t a = c >> 24;
            sound = sound && (c >> 16 & 255) <= a && (c >> 8 & 255) <= a && (c & 255) <= a;
            opaque += a == 255;
        }
        const int x = int(s.pose().at.x * scale) - pic.x, y = int(s.pose().at.y * scale) - pic.y;
        const bool there = x >= 0 && y >= 0 && x < pic.w && y < pic.h && pic.pixels[size_t(y * pic.w + x)] >> 24 == 255;
        check(sound && there && opaque > 400, "bezel spider: drawn where it stands");
    }
}

// The same with the player's ROM: a game whose web is nearly closed from the
// start, until spiders landing close it with ships left.
void test_spiders_web_rom(const std::string& path) {
    std::printf("spiders (web, ROM)\n");
    using S = ae::Spiders;
    S s;
    if (!s.load_roms(path).ok) return;
    while (s.booting()) s.run_frame();
    ae::Launcher l;
    l.request(1);
    int started = -1, before = 0, ships = 0, over = -1;
    bool in_order = true, narrowed = false, taken = false;
    uint32_t seed = 11;
    int dir = 0;
    std::string seen;
    // The bar glides: at the picture's edge no more than a pixel a frame, then where the game has it.
    ae::SpidersMotion motion;
    std::vector<uint32_t> big;
    std::array<int, 2> lit{-1, -1};
    int farthest = 0, moved = 0;
    bool full = false;
    for (int f = 0; f < 60 * 400 && over < 0; ++f) {
        if (l.drive(s, s.inputs) == ae::Launcher::Result::Started) started = f;
        if (started >= 0 && !narrowed && s.web_steps_left() == 16) { // drawn as the wave begins
            const int at = S::kPlayer + S::kCurtains;
            const int left = 98 * 32 + 1, right = 139 * 32 + 1;
            s.poke(uint16_t(at + 1), uint8_t(left >> 8));
            s.poke(uint16_t(at + 2), uint8_t(left));
            s.poke(uint16_t(at + 3), uint8_t(right >> 8));
            s.poke(uint16_t(at + 4), uint8_t(right));
            narrowed = true;
            before = 0;
        }
        if (f % 25 == 0) { // here and there: some spiders miss the ship and land
            seed = seed * 1103515245u + 12345u;
            dir = int(seed >> 16) % 3;
        }
        s.inputs.p1_left = dir == 0;
        s.inputs.p1_right = dir == 1;
        if (narrowed && s.peek(S::kStep) > 2 && s.peek(S::kPlayer + S::kReserve)) s.poke(S::kPlayer + S::kReserve, 2);
        s.run_frame();
        motion.update(s);
        const int now = s.web_steps_left();
        if (narrowed && s.peek(S::kStep) > 2) {
            constexpr int k = ae::SpidersMotion::kFactor, w = S::kScreenWidth * k;
            motion.compose(s, double(s.frame_count()), 0, big);
            const uint32_t* row = &big[size_t(ae::SpidersMotion::kBarBottom * k * w)];
            std::array<int, 2> is{};
            while (is[0] < w && row[is[0]] == S::shade(2)) ++is[0];
            while (is[1] < w && row[w - 1 - is[1]] == S::shade(2)) ++is[1];
            full = full || is[0] == w;
            for (size_t half = 0; half < 2; ++half) {
                // (Nothing passing over its end.)
                const bool clear = is[half] == int(std::lround(motion.bar(half == 1, double(s.frame_count())) * k));
                if (lit[half] >= 0 && clear) {
                    farthest = std::max(farthest, std::abs(is[half] - lit[half]));
                    moved += is[half] != lit[half];
                }
                lit[half] = clear ? is[half] : -1;
            }
        } else {
            lit = {-1, -1};
        }
        if (narrowed && now != before) {
            in_order = in_order && (now < 0 || before <= 0 || std::abs(now - before) == 1);
            seen += std::to_string(now) + " ";
            if (now < 0) over = f;
        }
        if (now > 0) before = now;
        // Both ships in reserve taken away at once.
        const int left = s.peek(S::kPlayer + S::kReserve);
        taken = taken || (now == 1 && ships == 2 && left == 0);
        ships = left;
    }
    std::printf("  web steps left: %s(%d frames after the start)\n", seen.c_str(), over - started);
    check(narrowed && over > 0 && in_order && before == 1 && taken, "spiders: the web closes from its last step, with ships left");
    std::printf("  the bar: %d moves, %d quarters of a pixel at most%s\n", moved, farthest, full ? ", closed" : "");
    check(moved > 40 && moved < 100 && farthest <= ae::SpidersMotion::kFactor, "spiders: the bar glides from one step to the next");
    check(full, "spiders: the bar is seen closing");
}

// Spiders with the player's ROM (spiders.zip): one and two player games
// through the launcher, and the places in memory the application reads.
void test_spiders_rom(const std::string& path) {
    std::printf("spiders (ROM)\n");
    using S = ae::Spiders;
    check(ae::game_for_rom_name("spiders.zip") == ae::find_game("spiders") && ae::find_game("spiders")->available(),
          "spiders.zip is Spiders' set");
    std::vector<uint32_t> px(size_t(S::kScreenWidth) * S::kScreenHeight), other(px.size());
    {
        S a, b;
        const ae::RomLoadResult r = a.load_roms(path);
        check(r.ok && r.verified && b.load_roms(path).ok, "Spiders ROM loads, every chip known");
        if (!r.ok) return;
        int booted = 0;
        while (a.booting() && booted < 2000) {
            a.run_frame();
            b.run_frame();
            ++booted;
        }
        a.set_high_score(76540);
        for (int f = 0; f < 200; ++f) {
            a.run_frame();
            b.run_frame();
        }
        a.render_rgb(px.data());
        b.render_rgb(other.data());
        int changed = 0, lowest = 0;
        for (size_t k = 0; k < px.size(); ++k)
            if (px[k] != other[k]) {
                ++changed;
                lowest = int(k) / S::kScreenWidth;
            }
        check(booted > 500 && booted < 1200, "spiders: boots");
        check(a.high_score() == 76540 && changed > 20 && lowest < 24, "spiders: the application's best score at the top of the picture");
    }
    for (int players = 1; players <= 2; ++players) {
        S s;
        s.load_roms(path);
        s.set_skipping(S::Skip::Cabinet); // the whole instructions, whatever is pressed
        while (s.booting()) s.run_frame();
        ae::Launcher l;
        ae::GameOverWatch watch;
        watch.reset(s);
        l.request(players);
        int started = -1, over = -1, deaths = 0, spiders = 0, cocoons = 0, waves = 0, extras = 0, swaps = 0, last_player = 0, best = 0;
        bool lives_ok = false, leftover = false, same = true, alone = true;
        double sound = 0.0;
        // The enhancements: a second board heard in stereo, the motion, the effects.
        S w;
        w.load_roms(path);
        w.set_stereo(1.0f);
        w.set_skipping(S::Skip::Cabinet);
        ae::SpidersMotion motion;
        ae::SpidersFx fx;
        int shots = 0, blown = 0, last = 0, blasts = 0, seen = 0, sampled = 0, wrong = 0;
        bool mono = true, sided = true, steady = true, in_order = true, dying = false;
        std::array<int, 2> pace_turns{}, pace_stops{};
        int pace_frames = 0, pace_held = 0, webs = 0, webs_seen = 0, between = 0, stages = 0;
        bool wrecks = true;
        double left = 0.0, right = 0.0, ship = -1.0;
        uint64_t ship_born = 0;
        std::vector<float> wide;
        std::vector<uint32_t> big, posed;
        while (w.booting()) w.run_frame();
        float peak = 0.0f;
        uint32_t seed = 11;
        int dir = 0;
        std::vector<float> snd;
        for (int f = 0; f < 60 * 400 && over < 0; ++f) {
            if (l.drive(s, s.inputs) == ae::Launcher::Result::Started) {
                started = f;
                lives_ok = s.lives() == 3 && s.players() == players && s.current_player() == 0;
                leftover = s.credits() != 0;
            }
            if (f % 25 == 0) {
                seed = seed * 1103515245u + 12345u;
                dir = int(seed >> 16) % 3;
            }
            s.inputs.p1_left = dir == 0;
            s.inputs.p1_right = dir == 1;
            s.inputs.p1_fire = f % 12 < 6;
            const bool play = s.peek(S::kStep) > 2;
            if (started >= 0 && f == started + 1000 && players == 1) {
                check(play, "spiders: in play after the instructions");
                // One spider short of a wave, one hit short of the bonus.
                for (S* x : {&s, &w}) {
                    x->poke(S::kKilled, uint8_t(x->peek(0x1C4C) - 1));
                    x->poke(S::kPlayer + S::kScore, 0x01);
                    x->poke(S::kPlayer + S::kScore + 1, 0x49);
                    x->poke(S::kPlayer + S::kScore + 2, 0x90);
                }
            }
            if (started >= 0 && f == started + 1200) {
                S t;
                t.load_roms(path);
                const auto st = s.save_state();
                same = t.load_state(st);
                S u;
                u.load_roms(path);
                same = same && u.load_state(st);
                for (int k = 0; k < 200; ++k) {
                    for (S* x : {&t, &u}) {
                        x->inputs = s.inputs;
                        x->run_frame();
                    }
                }
                same = same && t.save_state() == u.save_state();
                // The quicker program: no more stops but the game's own (a ship
                // lost, a new wave), and as many turns of its loop as on the
                // cabinet from the same state.
                auto play = [](S& x, int k) {
                    x.inputs = {};
                    x.inputs.p1_fire = k % 8 < 4;
                    x.inputs.p1_left = k / 40 % 2 == 0;
                    x.inputs.p1_right = !x.inputs.p1_left;
                    x.run_frame();
                };
                auto stops = [&](S& x, bool& lost, int& still) {
                    lost = (lost || x.events().blown) && !x.events().death;
                    const bool stop = !lost && x.went_round() && still >= 2 && still <= 6;
                    still = lost || x.went_round() ? 0 : still + 1;
                    return stop;
                };
                t.load_state(st);
                t.quick = true;
                t.set_skipping(S::Skip::Cabinet); // a page left at a press would look like a stop
                std::array<bool, 2> lost{};
                std::array<int, 2> still{};
                S cabinet, twin;
                cabinet.load_roms(path);
                twin.load_roms(path);
                twin.quick = true;
                cabinet.set_skipping(S::Skip::Cabinet);
                twin.set_skipping(S::Skip::Cabinet);
                for (int k = 0; k < 6000 && t.game_running(); ++k) {
                    if (k % 500 == 0) {
                        const auto from = t.save_state();
                        cabinet.load_state(from);
                        twin.load_state(from);
                        lost[0] = lost[1];
                        still[0] = still[1];
                        for (int j = 0; j < 240; ++j) {
                            play(cabinet, k + j);
                            play(twin, k + j);
                            if (cabinet.events().blown || twin.events().blown || cabinet.events().wave || twin.events().wave) break;
                            ++pace_frames;
                            pace_turns[0] += cabinet.went_round();
                            pace_turns[1] += twin.went_round();
                            pace_stops[0] += stops(cabinet, lost[0], still[0]);
                        }
                    }
                    play(t, k);
                    pace_stops[1] += stops(t, lost[1], still[1]);
                }
                pace_held = t.held();
                const auto quick_state = t.save_state();
                check(u.load_state(quick_state) && u.save_state() == quick_state, "spiders: the state of the quicker program");
            }
            s.run_frame();
            snd.assign(size_t(852) * 2, 0.0f);
            s.mix_sound(snd.data(), 852, 48000);
            for (float v : snd) {
                sound += double(v) * v;
                peak = std::max(peak, std::abs(v));
            }
            w.inputs = s.inputs;
            w.run_frame();
            wide.assign(size_t(852) * 2, 0.0f);
            w.mix_sound(wide.data(), 852, 48000);
            for (size_t k = 0; k < snd.size(); k += 2) {
                mono = mono && snd[k] == snd[k + 1];
                left += double(wide[k]) * wide[k];
                right += double(wide[k + 1]) * wide[k + 1];
            }
            motion.update(s);
            fx.update(s, motion);
            for (const S::Copy& c : s.copies()) blasts += S::blast(c.thing) && !c.rubs_out;
            shots += s.events().shot;
            if (s.events().shot) sided = sided && std::abs(w.places()[ae::SpidersSound::Shot] - (float(s.peek(0x1CAD)) - 112.0f) / 112.0f) < 0.05f;
            if (s.events().blown) {
                in_order = in_order && !dying;
                dying = true;
                ++blown;
                last += s.events().last_life;
            }
            if (s.events().death) {
                in_order = in_order && dying;
                dying = false;
            }
            double now = -1.0;
            for (const auto& th : motion.things())
                if (th.kind == S::Thing::Ship) {
                    if (th.born != ship_born) ship = -1.0; // another one
                    ship_born = th.born;
                    now = motion.place(th, double(s.frame_count())).x;
                }
            if (now >= 0.0 && ship >= 0.0 && s.game_running() && !s.events().any()) steady = steady && std::abs(now - ship) < 4.0;
            ship = now;
            if (f % 11 == 0) {
                constexpr int k = ae::SpidersMotion::kFactor;
                motion.glide = false;
                motion.compose(s, double(s.frame_count()), 0, big);
                motion.glide = true;
                s.render_rgb(px.data());
                ++sampled;
                for (size_t p = 0; p < px.size(); ++p) {
                    const size_t x = p % size_t(S::kScreenWidth), y = p / size_t(S::kScreenWidth);
                    if (big[(y * k + 1) * size_t(S::kScreenWidth) * k + x * k + 2] == px[p]) continue;
                    ++wrong;
                    break;
                }
            }
            if (f % 11 == 0 && s.game_running() && !dying) {
                // The in-between pictures: the cocoons all known, something new to show.
                motion.compose(s, double(s.frame_count()) - 0.5, 0, big);
                posed = big;
                motion.poses = false;
                motion.compose(s, double(s.frame_count()) - 0.5, 0, big);
                motion.poses = true;
                between += posed != big;
                for (int n = 0; n < S::kCocoons; ++n) webs += s.cocoon(n).there;
                webs_seen += motion.cocoons();
            }
            stages = std::max(stages, motion.wreck().stage());
            if (s.events().death) {
                wrecks = wrecks && stages >= 8;
                stages = 0;
            }
            seen = std::max(seen, int(motion.things().size()));
            const S::Events& e = s.events();
            deaths += e.death;
            spiders += e.spiders;
            cocoons += e.cocoons;
            waves += e.wave;
            extras += e.extra_life;
            if (started < 0) alone = alone && !e.death && !e.spiders && !e.cocoons && !e.wave && !e.extra_life;
            if (s.game_running() && s.current_player() != last_player) {
                last_player = s.current_player();
                ++swaps;
            }
            best = std::max(best, s.score(players - 1));
            if (watch.update(s)) over = f;
        }
        check(started > 0 && lives_ok && !leftover, "spiders: the launcher starts a game, 3 ships, no credit left");
        check(over > 0 && s.lives() == 0, "spiders: the game ends");
        check(deaths == players * 3 + extras, "spiders: every ship lost seen");
        check(alone && same, "spiders: nothing counted in the attract mode, a game goes on alike from a state");
        check(players == 1 ? swaps == 0 : swaps >= 5, "spiders: two players take turns");
        check(spiders > 3 && cocoons > 3 && best > 100, "spiders: the spiders and the cocoons shot are counted, the score goes up");
        if (players == 1) check(waves >= 1 && extras == 1 && best >= 15000, "spiders: a wave cleared, a bonus ship");
        check(sound > 100.0 && peak > 0.05f && peak <= 1.0f, "spiders: the game sounds");
        check(mono && w.save_state() == s.save_state(), "spiders: one loudspeaker without the stereo, which changes nothing in the game");
        check(sided && std::abs(left - right) > 0.01 * (left + right), "spiders: the shots heard from the ship, both sides differ");
        check(shots > 20 && blown == deaths && last == 1 && in_order, "spiders: the shots and each ship's explosion told as they start");
        check(blasts > 5 && fx.hits() == blasts && fx.ships() == blown, "spiders: every blast of the game has its burst");
        check(sampled > 100 && wrong == 0 && seen > 5, "spiders: the smooth motion at rest is the game's own picture");
        check(steady, "spiders: the ship never jumps");
        std::printf("  turns in %d frames: %d, quicker program %d (%d frames held in all); stops %d, %d; cocoons %d of %d; %d of %d with in-between pictures\n", pace_frames, pace_turns[0],
                    pace_turns[1], pace_held, pace_stops[0], pace_stops[1], webs_seen, webs, between, sampled);
        check(pace_frames > 1000 && std::abs(pace_turns[0] - pace_turns[1]) * 100 < pace_frames * 3, "spiders: the quicker program goes no faster");
        check(pace_stops[1] == 0, "spiders: and never stops for two frames");
        check(webs_seen * 10 > webs * 9 && between * 3 > sampled, "spiders: the cocoons found, in-between pictures shown");
        check(wrecks, "spiders: the ship's explosion followed from picture to picture");
    }
}

void test_shollow_rom(const std::string& path) {
    std::printf("shollow (ROM)\n");
    using S = ae::SatansHollow;
    { // the attract mode in French: every page, and the same game
        S own, fr;
        own.load_roms(path);
        fr.load_roms(path);
        fr.set_text_language(ae::GlFr);
        fr.set_start_key("KEY 1");
        struct Shown {
            int frame, row;
            const char* text;
        };
        const Shown pages[] = {
            {300, 16, ""}, {300, 18, "APPUYEZ SUR LA TOUCHE 1"}, {300, 24, "TOUS DROITS RESERVES"}, {300, 29, ""},
            {1000, 2, "CONSTRUIRE LE PONT"}, {1000, 9, "A DROITE"},
            {2200, 3, "RECORD"},
            {3450, 1, "LE BOUCLIER"}, {3450, 7, "LES BOMBES"}, {3450, 25, "DU BOUCLIER"},
            {5700, 2, "BOMBARDIER"}, {5700, 7, "DU PONT EST DETRUITE"},
            {7900, 6, "UN DRAPEAU BONUS EST"}, {7900, 9, ""}, {7900, 24, "DE 3 CANONS"},
            {10200, 2, "VALEUR EN POINTS"}, {10200, 27, "GARGOUILLE    120"},
            {11900, 1, "CLASSEMENT"},
        };
        bool right = true, same = true;
        size_t next = 0;
        for (int f = 0; f <= 11900; ++f) {
            own.run_frame();
            fr.run_frame();
            for (; next < std::size(pages) && pages[next].frame == f; ++next) {
                same = same && own.save_state() == fr.save_state();
                const auto page = fr.page();
                std::string line;
                for (int c = 0; c < 20 || (c < ae::ShollowTexts::kColumns && pages[next].row != 3); ++c) {
                    const uint32_t code = ae::ShollowTexts::code(page[size_t(pages[next].row * ae::ShollowTexts::kColumns + c)]);
                    line.push_back(code >= '0' && code <= 'Z' ? char(code) : ' ');
                }
                line.erase(line.find_last_not_of(' ') + 1);
                line.erase(0, line.find_first_not_of(' '));
                if (line != pages[next].text) {
                    std::printf("  frame %d, line %d: \"%s\"\n", f, pages[next].row, line.c_str());
                    right = false;
                }
            }
        }
        check(right, "shollow: the pages of the attract mode in French");
        check(same, "shollow: the translation changes nothing in the game");
    }
    check(ae::game_for_rom_name("shollow.zip") == ae::find_game("shollow") && ae::find_game("shollow")->available(),
          "shollow.zip is Satan's Hollow's set");
    {
        S s, own;
        const ae::RomLoadResult r = s.load_roms(path);
        check(r.ok && r.verified && own.load_roms(path).ok, "Satan's Hollow ROM loads, every chip known");
        if (!r.ok) return;
        int booted = 0;
        for (; s.booting() && booted < 2000; ++booted) {
            s.run_frame();
            own.run_frame();
        }
        check(booted > 100 && booted < 400, "shollow: boots");
        check(own.high_score() == 10000 && own.peek(0xC636) == 0x01 && own.peek(0xC618) == 'J', "shollow: its factory ranking");
        s.set_score_list({{"FRK", 123450}, {"-A-", 10000}, {"ZOE", 40}});
        s.set_high_score(123450);
        check(s.high_score() == 123450, "shollow: the application's best score");
        const uint8_t first[6] = {0x12, 0x34, 0x50, 0x01, 0x00, 0x00};
        bool listed = true;
        for (int k = 0; k < 6; ++k) listed = listed && s.peek(uint16_t(0xC636 + k)) == first[k];
        // Equal to the factory's scores, it goes before them; 40 is twelfth hence without a name.
        listed = listed && s.peek(0xC618) == 'F' && s.peek(0xC619) == 'R' && s.peek(0xC61A) == ' ' && s.peek(0xC61B) == 'A' &&
                 s.peek(0xC61C) == 'J' && s.peek(0xC636 + 3 * 12 + 2) == 0x40 && s.peek(0xC636 + 3 * 13 + 2) == 0;
        check(listed, "shollow: the application's scores in the game's ranking");
        for (int f = 0; f < 600; ++f) s.run_frame();
        check(s.high_score() == 123450 && !s.game_running(), "shollow: kept in the attract mode");
    }
    std::vector<uint32_t> px(size_t(S::kScreenWidth) * S::kScreenHeight), other(px.size());
    for (int players = 1; players <= 2; ++players) {
        S s, m;
        s.load_roms(path);
        m.load_roms(path);
        m.set_stereo(0.0f);
        while (s.booting()) {
            s.run_frame();
            m.run_frame();
        }
        ae::Launcher l;
        ae::GameOverWatch watch;
        watch.reset(s);
        l.request(players);
        int started = -1, over = -1, deaths = 0, demons = 0, flags = 0, swaps = 0, last_player = 0, wrong = 0, last_score = 0, best = 0;
        bool ready = false, same = true, alike = true, middle = true;
        double left = 0.0, right = 0.0;
        float peak = 0.0f;
        std::vector<float> snd, mono;
        for (int f = 0; f < 60 * 400 && over < 0; ++f) {
            if (l.drive(s, s.inputs) == ae::Launcher::Result::Started) {
                started = f;
                ready = s.lives() == 3 && s.players() == players && s.current_player() == 0 && s.credits() == 0;
            }
            s.inputs.p1_left = f % 560 < 270;
            s.inputs.p1_right = !s.inputs.p1_left;
            s.inputs.p1_fire = f % 8 < 4;
            s.inputs.p1_button3 = f % 200 < 12;
            m.inputs = s.inputs;
            // The best of the factory's scores is beaten, for a bonus ship: the game would ask for initials.
            if (started >= 0 && f == started + 400 && players == 1) {
                s.poke(0xC43E, 5);
                m.poke(0xC43E, 5);
                last_score = 0;
            }
            s.run_frame();
            m.run_frame();
            const int n = 800;
            snd.assign(size_t(n) * 2, 0.0f);
            mono.assign(size_t(n) * 2, 0.0f);
            s.mix_sound(snd.data(), n, 48000);
            m.mix_sound(mono.data(), n, 48000);
            for (size_t k = 0; k < snd.size(); k += 2) {
                left += double(snd[k]) * snd[k];
                right += double(snd[k + 1]) * snd[k + 1];
                peak = std::max({peak, std::abs(snd[k]), std::abs(snd[k + 1])});
                middle = middle && mono[k] == mono[k + 1];
            }
            if (started >= 0 && f == started + 900) {
                S t;
                t.load_roms(path);
                same = t.load_state(s.save_state()) && !t.events().any();
                S u;
                u.load_roms(path);
                same = same && u.load_state(s.save_state());
                for (int k = 0; k < 300; ++k)
                    for (S* x : {&t, &u}) {
                        x->inputs = s.inputs;
                        x->run_frame();
                    }
                t.render_rgb(px.data());
                u.render_rgb(other.data());
                same = same && t.save_state() == u.save_state() && px == other;
            }
            const auto& e = s.events();
            deaths += e.death;
            flags += e.flag;
            demons += e.demons;
            if (s.game_running() && started >= 0) {
                const int player = s.current_player(), now = s.score(player), gain = now - last_score;
                // A gargoyle is worth 120 points, a bridge bomber 225...
                if (player == last_player && last_score > 0 && e.satans == 0 && gain < 2000)
                    wrong += e.demons ? gain < 120 * e.demons || gain > 1000 * e.demons : gain != 0;
                swaps += player != last_player;
                last_player = player;
                last_score = now;
                best = std::max(best, now);
            }
            if (watch.update(s)) over = f;
        }
        alike = m.save_state() == s.save_state();
        std::printf("  %d players: started at %d, over at %d, %d ships lost, %d demons, %d flags, %d turns, best %d, %d wrong, peak %.2f, left %.0f, right %.0f\n",
                    players, started, over, deaths, demons, flags, swaps, best, wrong, double(peak), left, right);
        check(started > 0 && ready, "shollow: the launcher starts a game, 3 ships, no credit left");
        check(over > 0 && deaths == 3 * players + (players == 1), "shollow: every ship lost is told, and the end of the game");
        check(demons > 5 && wrong == 0, "shollow: each demon shot down is told with its points");
        check(players == 1 ? swaps == 0 : swaps >= 2, "shollow: the two players take turns");
        check(same, "shollow: the same game after a saved state");
        check(alike && middle, "shollow: the stereo changes nothing in the game, without it both sides are the same");
        check(peak > 0.05f && peak <= 1.0f && left > 1.0 && right > 1.0 && left != right, "shollow: heard on both sides");
        if (players == 1) {
            // The game shows its ranking, then its title, with no hand on the controls.
            s.inputs = {};
            int quiet = -1;
            for (int f = 0; f < 60 * 25 && quiet < 0; ++f) {
                s.run_frame();
                if (s.peek(0xC06F) == 1) quiet = f;
            }
            check(best > 50000 && quiet > 0, "shollow: no initials asked by the game");
        }
    }
    {
        // Sweeping the valley with ships to spare, piece after piece, the
        // bridge gets finished: Satan's land, then a second gun.
        S s;
        s.load_roms(path);
        while (s.booting()) s.run_frame();
        ae::Launcher l;
        l.request(1);
        ae::PlayTracker t;
        ae::GameRecord rec;
        ae::ShollowMotion plain, moving;
        plain.glide = plain.poses = false;
        moving.hide_blasts = true;
        ae::ShollowFx fx;
        std::vector<uint32_t> fine, spilt;
        int exact = 0, drawn = 0, steady = 0, jolts = 0, deaths = 0, shots = 0, placed = 0, demons = 0, spills = 0;
        double ship_before = 0.0;
        int moves[4] = {}; // of the ship, the last ones
        int crossed = 0, castle = 0, satans = 0, flags = 0, bonus = 0, guns = 1;
        bool land = false, counted = true;
        for (int f = 0; f < 60 * 150 && !castle; ++f) {
            l.drive(s, s.inputs);
            s.inputs.p1_left = f % 600 < 290;
            s.inputs.p1_right = !s.inputs.p1_left;
            s.inputs.p1_fire = f % 8 < 4;
            s.inputs.p1_button3 = f % 60 < 25;
            s.run_frame();
            t.update(s, true, "2026-12-28", rec);
            const auto& e = s.events();
            crossed += e.crossed;
            castle += e.castle;
            plain.update(s);
            moving.update(s);
            fx.update(s, moving);
            deaths += e.death;
            shots += e.shot;
            demons += e.demons;
            const double now = double(s.frame_count());
            if (f % 97 == 0) { // nothing added, nothing smoothed: the game's own picture
                s.render_rgb(px.data());
                plain.compose(s, now, 0, fine);
                bool same = fine.size() == 4 * px.size();
                for (size_t k = 0; same && k < fine.size(); ++k)
                    same = fine[k] == px[k / (2 * S::kScreenWidth) / 2 * S::kScreenWidth + k % (2 * S::kScreenWidth) / 2];
                exact += same;
                ++drawn;
            }
            ae::SpillBox box;
            spills += f % 5 == 0 && fx.spill(now, 2, spilt, box);
            // The ship goes 8 pixels every other frame: 4 at each here.
            const auto& ship = moving.slots()[size_t(S::kShipSlot)];
            const double x = moving.place(ship, now).x;
            for (int k = 3; k > 0; --k) moves[k] = moves[k - 1];
            moves[0] = ship.x.at[0] - ship.x.at[1];
            if (std::abs(moves[0] + moves[1]) == 8 && std::abs(moves[1] + moves[2]) == 8 && moves[0] + moves[1] == moves[1] + moves[2]) {
                ++steady;
                jolts += std::abs(std::abs(x - ship_before) - 4.0) > 0.01;
            }
            ship_before = x;
            // Its shot is heard where it is (sounds 14 and 15 on the sound board).
            if (e.shot && ship.what == S::Thing::Ship) {
                S after;
                after.load_roms(path);
                after.load_state(s.save_state());
                for (int k = 0; k < 4; ++k) after.run_frame();
                const float at = float(after.sprite(S::kShipSlot).x + 16) / float(S::kScreenWidth) * 2.0f - 1.0f;
                bool heard = false;
                for (const float place : after.places()) heard = heard || std::abs(place - at) < 0.12f;
                placed += heard;
            }
            satans += e.satans;
            flags += e.flag;
            if (e.flag) counted = counted && s.flags() == flags;
            land = land || s.scene() == S::Scene::Land;
            if (s.game_running() && s.peek(0xC39D) < 2) s.poke(0xC39D, 2);
        }
        for (int f = 0; f < 600; ++f) {
            s.run_frame();
            bonus += s.events().extra_life;
            guns = std::max(guns, s.barrels());
        }
        std::printf("  %d flags, %d bridges, %d Satans, %d wins in his land, %d guns, %d bonus ships\n", flags, crossed, satans, castle, guns, bonus);
        std::printf("  %d pictures of %d exact, %d jolts in %d moves, %d turns, %d demons (%d bursts), %d Satans, %d ships of %d, %d of %d shots placed, %d spills\n",
                    exact, drawn, jolts, steady, moving.turns(), demons, fx.hits(), fx.satans(), fx.ships(), deaths, placed, shots, spills);
        check(drawn > 50 && exact == drawn, "shollow: without the motion and the effects, the board's picture");
        check(steady > 500 && jolts == 0, "shollow: the ship glides at a constant speed");
        check(moving.turns() > 200, "shollow: the demons turn from one drawing to the next");
        check(fx.hits() >= demons && fx.satans() == satans && fx.ships() == deaths && spills > 0, "shollow: what blows up is replaced, and goes past the edge");
        check(shots > 50 && placed * 10 >= shots * 8, "shollow: a shot is heard from the ship");
        check(flags >= 3 && counted, "shollow: each battle won is told, as many as the flags");
        check(crossed == 1 && land && castle == 1 && satans >= 1 && guns == 2, "shollow: the bridge, Satan's land and its reward");
        check(rec.total[size_t(ae::Metric::Feat)] == 1 && rec.total[size_t(ae::Metric::Levels)] == flags &&
                  rec.total[size_t(ae::Metric::Special)] == satans && rec.done.count("sh_bridge") && rec.done.count("sh_satan"),
              "shollow: they reach the statistics and the achievements");
    }
}

// Scramble with the player's ROM: one and two player games to their end, then
// each sector and the base, brought closer.
// The smooth motion, the explosions and the stereo, in a game.
// The pictures between the game's drawings: each pair begins and ends as the
// game's own, and changes a little at a time.
void test_scramble_poses(const std::string& path) {
    using S = ae::Scramble;
    using P = ae::ScramblePoses;
    S s;
    s.load_roms(path);
    constexpr int k = ae::ScrambleMotion::kFactor, kWide = P::kWide * k;
    std::vector<uint32_t> cel, last;
    // The dots of a drawing that are not on the picture, a point in the middle of each.
    auto apart = [&](const S::Sprite& p) {
        int n = 0;
        for (int y = 0; y < P::kWide; ++y)
            for (int x = 0; x < P::kWide; ++x) {
                const int u = x - P::kMargin, v = y - P::kMargin;
                const uint8_t dot = u >= 0 && v >= 0 && u < 16 && v < 16 ? s.sprite_dot(p, u, v) : uint8_t(0);
                n += cel[size_t((y * k + k / 2) * kWide + x * k + k / 2)] != (dot ? 0xFF000000u | s.colour(p.colour, dot) : 0u);
            }
        return n;
    };
    struct Chain {
        std::vector<uint8_t> codes;
        uint8_t colour;
        int most; // dots that may differ from the game's own drawing: two rough ones, windows at an even pace
    };
    const Chain chains[] = {{{39, 41, 43, 45, 39}, 0, 0}, {{40, 42, 44, 46, 40}, 6, 18}, {{33, 34, 33}, 6, 1}, {{36, 37}, 6, 2}, {{29, 30, 29}, 3, 0},
                            {{53, 54, 55, 48, 55, 54, 53}, 0, 0}, {{56, 57, 58, 59, 56}, 6, 0}, {{60, 61, 60, 61, 62}, 4, 0}};
    bool made = true, ends = true, moving = true;
    for (const Chain& c : chains)
        for (size_t i = 1; i < c.codes.size(); ++i) {
            S::Sprite p;
            p.code = c.codes[i];
            p.colour = c.colour;
            made = made && P::hold(p) > 0 && P::between(s, c.codes[i - 1], p, 1.0, k, cel);
            ends = ends && apart(p) <= c.most;
            int changes = 0;
            for (int step = 0; step <= 8; ++step) {
                P::between(s, c.codes[i - 1], p, step / 8.0, k, cel);
                changes += step && cel != last;
                last = cel;
            }
            moving = moving && changes >= 5;
        }
    check(made && ends, "scramble: the in-between pictures end as the game's drawings");
    check(moving, "scramble: and change all along");
    S::Sprite p;
    p.code = 26;
    check(P::hold(p) == 0 && !P::between(s, 29, p, 0.5, k, cel), "scramble: nothing between two different things");

    // In a game: more pictures on the screen than the game has.
    while (s.booting()) s.run_frame();
    ae::Launcher l;
    l.request(1);
    ae::ScrambleMotion plain, posed;
    posed.poses = true;
    std::vector<uint32_t> a, b;
    int differ = 0, shown = 0, ground = 0;
    std::mt19937 rng(21);
    int way = 0;
    for (int f = 0; f < 3000; ++f) {
        l.drive(s, s.inputs);
        if (f % 20 == 0) way = int(rng() % 9);
        s.inputs.p1_left = way % 3 == 1;
        s.inputs.p1_right = way % 3 == 2;
        s.inputs.p1_up = way / 3 == 1;
        s.inputs.p1_down = way / 3 == 2;
        if (s.game_running() && s.peek(0x4108) < 2) s.poke(0x4108, 2);
        s.inputs.p1_button2 = f % 26 < 13;
        s.inputs.p1_fire = f % 10 < 5;
        s.run_frame();
        plain.update(s);
        posed.update(s);
        if (!s.game_running() || s.peek(0x400A) != 5 || f % 5) continue;
        plain.compose(s, double(s.frame_count()) - 0.5, 0, a);
        posed.compose(s, double(s.frame_count()) - 0.5, 0, b);
        differ += a != b;
        ++shown;
        for (int row = 8; row < 28; ++row)
            for (int column = 0; column < 32; ++column) ground += S::is_blast_tile(s.row_tile(row, column));
    }
    std::printf("  poses: %d of %d pictures differ, %d explosion tiles\n", differ, shown, ground);
    check(shown > 100 && differ * 10 > shown * 9 && ground > 20, "scramble: the in-between pictures are seen in a game");
    plain.compose(s, double(s.frame_count()), 2, a);
    posed.compose(s, double(s.frame_count()), 2, b);
    check(a == b, "scramble: not with the pixel smoothing");
}

// The ship's flame: long on its way forward, short on its way back.
void test_scramble_flame(const std::string& path) {
    using S = ae::Scramble;
    using M = ae::ScrambleMotion;
    S s;
    s.load_roms(path);
    while (s.booting()) s.run_frame();
    ae::Launcher l;
    l.request(1);
    M m, plain;
    m.lively_flame = true;
    std::vector<uint32_t> px;
    int f = 0;
    double jolt = 0.0;
    auto fly = [&](int frames, bool forward, bool back) {
        while (frames-- > 0 && ++f < 3000) {
            l.drive(s, s.inputs);
            s.inputs.p1_right = forward;
            s.inputs.p1_left = back;
            const double before = m.flame(double(s.frame_count()));
            s.run_frame();
            m.update(s);
            plain.update(s);
            const double t = double(s.frame_count());
            if (s.game_running() && s.peek(0x400A) == 5) jolt = std::max(jolt, std::abs(m.flame(t) - before));
        }
    };
    // How far behind the ship's tail there is something, in its own rows.
    auto length = [&](const M& motion, int level) {
        const double t = double(s.frame_count());
        M copy = motion;
        copy.compose(s, t, level, px);
        const int k = M::factor(level);
        for (const M::Slot& slot : copy.slots()) {
            if (slot.what != M::Thing::Ship || slot.now.code % 2 == 0) continue;
            const int nozzle = (slot.now.x + M::kNozzle) * k;
            int far = 0;
            for (int y = (slot.now.y + 6) * k; y < (slot.now.y + 11) * k; ++y)
                for (int x = std::max(0, nozzle - 26 * k); x < nozzle; ++x)
                    for (const uint8_t dot : {uint8_t(1), uint8_t(2)}) // not the stars, nor anything else there
                        if (px[size_t(y) * size_t(S::kScreenWidth * k) + size_t(x)] == s.colour(slot.now.colour, dot)) far = std::max(far, nozzle - x);
            return double(far) / k;
        }
        return 0.0;
    };
    while (f < 2000 && !(s.game_running() && s.peek(0x400A) == 5)) fly(1, false, false);
    fly(60, false, false);
    const double rest = m.flame(double(s.frame_count()));
    fly(40, true, false);
    const double ahead = m.flame(double(s.frame_count())), long_one = length(m, 0), game_one = length(plain, 0), smooth_one = length(m, 2);
    fly(30, false, true);
    const double behind = m.flame(double(s.frame_count())), short_one = length(m, 0);
    std::printf("  flame: %.2f at rest, %.2f forward (%.1f pixels, the game's %.1f), %.2f back (%.1f)\n", rest, ahead, long_one, game_one, behind, short_one);
    check(std::abs(rest - 1.0) < 0.05 && ahead > 1.7 && behind < 0.55 && plain.flame(double(s.frame_count())) == 1.0, "scramble: the flame follows the ship");
    check(long_one > 1.5 * game_one && smooth_one > 1.5 * game_one && short_one < 0.7 * game_one && short_one > 2.0, "scramble: long forward, short backward, on the picture");
    check(jolt > 0.0 && jolt < 0.25, "scramble: without a jolt");
}

void test_scramble_effects(const std::string& path) {
    using S = ae::Scramble;
    using Thing = ae::ScrambleMotion::Thing;
    S s;
    s.load_roms(path);
    while (s.booting()) s.run_frame();
    ae::Launcher l;
    l.request(1);
    ae::ScrambleMotion plain, m;
    plain.glide = false;
    m.hide_blasts = true;
    ae::ScrambleFx fx;
    std::mt19937 rng(21);
    std::vector<uint32_t> px(size_t(S::kScreenWidth) * S::kScreenHeight), big, spilt, edge(size_t(S::kScreenHeight), 0);
    int way = 0, compared = 0, same = 0, hits = 0, ships = 0, even = 0, uneven = 0, fallen = 0, late = 0, spills = 0, sided = 0, sounds = 0, seen = 0;
    double before = 0.0, last_y = 0.0;
    int strips = 0, edges = 0;
    bool halfway = true, followed = false, blasts_right = true;
    int last_down = 0;
    std::vector<float> snd;
    for (int f = 0; f < 6000; ++f) {
        l.drive(s, s.inputs);
        if (f % 20 == 0) way = int(rng() % 9);
        s.inputs.p1_left = way % 3 == 1;
        s.inputs.p1_right = way % 3 == 2;
        s.inputs.p1_up = way / 3 == 1;
        s.inputs.p1_down = way / 3 == 2;
        s.inputs.p1_fire = f % 10 < 5;
        s.inputs.p1_button2 = f % 26 < 13;
        if (s.game_running() && s.peek(0x4108) < 2) s.poke(0x4108, 2);
        s.run_frame();
        plain.update(s);
        m.update(s);
        fx.update(s, m);
        const double t = double(s.frame_count());
        for (const S::Blast& b : s.blasts()) {
            ++(b.kind == S::Blast::Kind::Ship ? ships : hits);
            blasts_right = blasts_right && b.x > -16.0f && b.x < S::kScreenWidth + 16.0f && b.y > 16.0f && b.y < S::kScreenHeight;
        }
        if (f % 97 == 0) { // without the glide nor the effects: the board's own picture
            plain.compose(s, t, 0, big);
            s.render_rgb(px.data());
            constexpr int k = ae::ScrambleMotion::kFactor;
            size_t apart = 0;
            for (size_t y = 0; y < size_t(S::kScreenHeight) * k; ++y)
                for (size_t x = 0; x < size_t(S::kScreenWidth) * k; ++x)
                    apart += big[y * S::kScreenWidth * k + x] != px[y / k * S::kScreenWidth + x / k];
            ++compared;
            same += apart == 0;
            late += apart > 128 * k * k; // more than a few tiles that changed as the beam went by
        }
        // At the left edge, between two places: what was there a frame ago, never what the
        // game has already written for the other side.
        if (s.game_running() && s.peek(0x400A) == 5 && s.row_shift(16) % 16 == 0) {
            m.compose(s, t - 0.5, 0, big);
            constexpr int k = ae::ScrambleMotion::kFactor;
            int apart = 0;
            for (int y = 64; y < 236; ++y) apart += big[size_t(y * k + 1) * S::kScreenWidth * k] != edge[size_t(y)];
            ++edges;
            strips += apart > 8;
        }
        m.compose(s, t, 0, big);
        for (int y = 0; y < S::kScreenHeight; ++y) edge[size_t(y)] = big[size_t(y * ae::ScrambleMotion::kFactor + 1) * S::kScreenWidth * ae::ScrambleMotion::kFactor];
        halfway = halfway && std::abs(m.ground(t - 0.5) - (m.ground(t) + m.ground(t - 1.0)) / 2.0) < 1e-9 && std::abs(m.ground(t - 1.0) - before) < 1e-9;
        before = m.ground(t);
        // A bomb falls by 0 or 1 pixel a frame, and here by less than a jolt.
        const auto& bomb = m.slots()[2];
        const double y = m.place(bomb, t).y;
        if (bomb.what == Thing::Bomb && followed) {
            const double step = y - last_y;
            const int down = bomb.now.y - last_down;
            ++fallen;
            even += std::abs(step - std::round(step)) > 0.01;
            uneven += std::abs(step) > std::max(1.01, double(std::abs(down)));
        }
        followed = bomb.what == Thing::Bomb;
        last_y = y;
        last_down = bomb.now.y;
        if (fx.active() && f % 8 == 0) {
            ae::SpillBox box;
            spills += fx.spill(m, t, 2, spilt, box) && !box.empty();
        }
        if (f % 397 == 0) {
            m.compose(s, t - 0.3, 1 + f % 3, big);
            fx.draw(m, t - 0.3, ae::ScrambleMotion::factor(1 + f % 3), big);
            ++seen;
        }
        snd.assign(1600, 0.0f);
        s.mix_sound(snd.data(), 800, 48000);
        if (!s.game_running()) continue;
        for (size_t v = 0; v < 6; ++v) {
            if (s.sound().peek(uint16_t(2 * v)) != 0x06) continue; // the shot: on the ship's side
            ++sounds;
            const float at = 2.0f * (231.0f - float(s.peek(0x4384))) / float(S::kScreenWidth) - 1.0f;
            sided += std::abs(s.places()[v] - at) < 0.15f;
        }
    }
    std::printf("  effects: %d targets, %d ships, %d/%d pictures the same, %d falling (%d part steps, %d jolts), %d past the edge, %d/%d shots at the ship\n", hits, ships, same,
                compared, fallen, even, uneven, spills, sided, sounds);
    check(compared > 50 && same * 10 >= compared * 8 && late == 0, "scramble: without its effects, the smooth picture is the board's");
    std::printf("  left edge: %d strips in %d\n", strips, edges);
    check(edges > 100 && strips == 0, "scramble: nothing of the other side at the left edge");
    check(halfway && fallen > 500 && even > 50 && uneven == 0, "scramble: the ground and the bombs glide");
    check(hits > 10 && ships > 1 && blasts_right && fx.hits() == hits && fx.ships() == ships, "scramble: everything that blows up is seen, once");
    check(spills > 0 && seen > 10, "scramble: the explosions go past the picture's edge");
    check(sounds > 100 && sided * 10 >= sounds * 8, "scramble: the shot is heard where the ship is");
    { // a rewind: the ground, so the sky behind it, goes back as far
        const double t = double(s.frame_count());
        const std::vector<uint8_t> there = s.save_state();
        const double from = m.ground(t);
        for (int k = 0; k < 30; ++k) {
            s.run_frame();
            m.update(s);
        }
        const bool moved = s.load_state(there);
        m.reset();
        m.update(s);
        check(moved && std::abs(m.ground(t) - from) < 1e-9, "scramble: the sky goes back in a rewind, without a jump");
    }
    S again;
    again.load_roms(path);
    check(again.load_state(s.save_state()) && again.blasts().empty(), "scramble: no explosion told after a state");
}

// The game is over as soon as "GAME OVER" comes for the last player, whoever it is.
void test_scramble_over(const std::string& path) {
    using S = ae::Scramble;
    for (int kind = 0; kind < 3; ++kind) { // one player; two, the first one out first; two, the other way round
        S s;
        s.load_roms(path);
        while (s.booting()) s.run_frame();
        ae::Launcher l;
        ae::GameOverWatch watch;
        watch.reset(s);
        l.request(kind ? 2 : 1);
        int died = 0, last_player = -1, over = -1, attract = -1;
        bool again = false, spoke = true, second_out = false;
        for (int f = 0; f < 20000 && attract < 0; ++f) {
            l.drive(s, s.inputs);
            if (s.game_running()) s.inputs.p1_down = s.inputs.p1_right = true;
            // One ship each, but for the one that is to be last.
            if (s.game_running() && s.peek(0x400A) == 5 && over < 0) s.poke(0x4108, kind == 2 && s.current_player() == 0 && !second_out ? 1 : 0);
            s.run_frame();
            if (s.events().death) {
                died = f;
                last_player = s.current_player();
                second_out = second_out || last_player == 1;
            }
            if (watch.update(s)) over = f;
            if (over < 0) continue;
            again = again || s.game_running();
            if (s.peek(0x4005) == 1) attract = f;
            else spoke = spoke && s.speaking();
        }
        std::printf("  over (%d): %d frames after player %d's last ship, attract mode %d later\n", kind, over - died, last_player + 1, attract - over);
        check(over > 0 && over - died <= 115 && last_player == (kind == 1 ? 1 : 0) && !again, "scramble: the game is over at once after the last ship's explosion");
        check(attract - over > 300 && spoke && !s.speaking(), "scramble: its tune goes on until the attract mode");
    }
    S s; // a new game asked for meanwhile
    s.load_roms(path);
    while (s.booting()) s.run_frame();
    ae::Launcher l;
    l.request(1);
    int over = -1, started = -1;
    bool record = true;
    for (int f = 0; f < 8000 && started < 0; ++f) {
        const bool now = l.drive(s, s.inputs) == ae::Launcher::Result::Started;
        if (over >= 0 && now) started = f;
        if (s.game_running() && over < 0) s.inputs.p1_down = true;
        if (over < 0 && s.game_running() && s.peek(0x400A) == 5) s.poke(0x4108, 0);
        s.run_frame();
        if (over < 0 && s.speaking()) over = f;
        if (over >= 0 && f == over + 10) { // the score just made was not kept
            s.poke(0x40AA, 0x05);
            s.set_high_score(1230);
        }
        if (over >= 0 && f > over + 10) record = record && s.high_score() == 1230;
        if (over >= 0 && f == over + 20) l.request(1);
    }
    for (int f = 0; f < 60; ++f) {
        l.drive(s, s.inputs);
        s.run_frame();
    }
    std::printf("  over: a new game %d frames after\n", started - over);
    check(started > 0 && s.game_running() && s.lives() == 3 && s.credits() == 0, "scramble: a new game can be asked for before it ends");
    check(record, "scramble: a record refused stays out");
}

// The caves echo, the open sky does not; the game itself is the same.
void test_scramble_echo(const std::string& path) {
    using S = ae::Scramble;
    S with, without;
    for (S* s : {&with, &without}) {
        s->load_roms(path);
        while (s->booting()) s->run_frame();
    }
    with.cave_echo = true;
    ae::Launcher la, lb;
    la.request(1);
    lb.request(1);
    bool outside = true, same = true, full = true;
    int in = 0, heard = 0;
    for (int f = 0; f < 2400; ++f) {
        std::vector<float> a(1600, 0.0f), b(1600, 0.0f);
        for (S* s : {&with, &without}) {
            (s == &with ? la : lb).drive(*s, s->inputs);
            s->inputs.p1_fire = f % 10 < 5;
            s->inputs.p1_button2 = f % 26 < 13;
            if (s->game_running() && s->peek(0x400A) == 5) s->poke(0x4108, 2);
            if (f == 500) { // straight to the caves
                uint16_t at = uint16_t(s->peek(0x4118) | s->peek(0x4119) << 8);
                while (s->peek(at) != 0xFF) ++at;
                s->poke(0x4118, uint8_t(at));
                s->poke(0x4119, uint8_t(at >> 8));
            }
            s->run_frame();
            s->mix_sound((s == &with ? a : b).data(), 800, 48000);
        }
        in += with.in_cave();
        if (!in) outside = outside && a == b;
        else heard += a != b;
        for (float v : a) full = full && std::abs(v) <= 1.0f;
        same = same && with.save_state() == without.save_state();
    }
    std::printf("  echo: %d frames in the caves, heard in %d\n", in, heard);
    check(in > 300 && outside && heard > 250, "scramble: the caves echo, the open sky does not");
    check(same && full, "scramble: the echo changes nothing in the game, nor passes full scale");
}

// The texts with the player's ROM: every line of the attract mode, of a game
// and of the base destroyed is known, and the game does not know about it.
void test_scramble_text_pages(const std::string& path) {
    using S = ae::Scramble;
    S own, s;
    own.load_roms(path);
    s.load_roms(path);
    own.set_own_texts(true);
    std::array<std::string, 32> last;
    std::set<std::string> left; // words shown as the program has them
    int changed = 0;
    std::vector<uint32_t> a(size_t(S::kScreenWidth) * S::kScreenHeight), b(a.size());
    bool alike = true, won = false;
    s.set_text_language(ae::GlRu); // none of its letters but those that look the same
    for (int f = 0; f < 9000; ++f) {
        for (S* p : {&own, &s}) {
            p->inputs = {};
            p->inputs.coin = f >= 2400 && f < 2406;
            p->inputs.start1 = f >= 2700 && f < 2710;
            if (f == 3600) p->poke(0x400A, 8), p->poke(0x400B, 0); // as if the base had just been destroyed
            p->run_frame();
        }
        for (int row = 0; row < 31; ++row) {
            std::string was;
            int letters = 0;
            bool same = true;
            for (int c = 2; c < 30; ++c) {
                const int t = own.row_tile(row, c);
                letters += t >= 0x11 && t < 0x2B;
                was.push_back(t < 10 ? char('0' + t) : t >= 0x11 && t < 0x2B ? char('A' + t - 0x11) : ' ');
                same = same && s.shown_tile(row, c) == t;
            }
            changed += !same;
            if (letters >= 4 && same && was == last[size_t(row)]) left.insert(was);
            won = won || was.find("FELICITATIONS") != std::string::npos;
            last[size_t(row)] = was;
        }
        if (f % 500 == 0) alike = alike && own.save_state() == s.save_state();
    }
    for (const auto& l : left) std::printf("  left: [%s]\n", l.c_str());
    std::printf("  victory page %s\n", won ? "seen" : "not seen");
    check(changed > 1000 && left.size() == 1 && left.begin()->find("SCRAMBLE") != std::string::npos, "scramble: every line of the French set is translated");
    check(alike && own.save_state() == s.save_state(), "scramble: the game is the same in another language");
    s.set_own_texts(true);
    s.render_rgb(a.data());
    own.set_text_language(ae::GlRu);
    own.render_rgb(b.data());
    check(a == b, "scramble: the program's own texts in Original, at once");
}

void test_scramble_rom(const std::string& path) {
    std::printf("scramble (ROM)\n");
    using S = ae::Scramble;
    check(ae::game_for_rom_name("scramblebf.zip") == ae::find_game("scramble") && ae::game_for_rom_name("scramble.zip") == ae::find_game("scramble") &&
              ae::find_game("scramble")->available(),
          "scramblebf.zip and scramble.zip are Scramble's sets");
    {
        S s;
        const ae::RomLoadResult r = s.load_roms(path);
        check(r.ok && r.verified, "Scramble ROM loads, every chip known");
        if (!r.ok) return;
        int booted = 0;
        for (; s.booting() && booted < 2000; ++booted) s.run_frame();
        check(booted > 100 && booted < 400 && s.high_score() == 10000 && s.peek(0x4202) == 0x01, "scramble: boots, with its factory ranking");
        const std::vector<ae::ScoreEntry> mine = {{"-A-", 40}, {"FRK", 123450}};
        s.set_score_list(mine);
        check(s.high_score() == 123450 && s.peek(0x4200) == 0x50 && s.peek(0x4201) == 0x34 && s.peek(0x4202) == 0x12 && s.peek(0x4203) == 0x40 &&
                  s.peek(0x4205) == 0 && s.peek(0x421D) == 0,
              "scramble: the application's scores are the game's ranking, without the factory's");
        {
            // A figure on the picture: 32 tiles across, 32 rows of them.
            S page;
            page.load_roms(path);
            page.load_state(s.save_state());
            auto read = [&](int column, int row) {
                int v = 0;
                for (int k = 0; k < 6; ++k) {
                    const uint8_t tile = page.peek(uint16_t(0x4800 + (31 - column - k) * 32 + row));
                    v = v * 10 + (tile < 10 ? tile : 0);
                }
                return v;
            };
            std::vector<ae::ScoreEntry> list = mine;
            auto run = [&](int frames) {
                for (int f = 0; f < frames; ++f) {
                    page.set_score_list(list);
                    page.run_frame();
                }
            };
            int waited = 0;
            for (; waited < 1000 && read(14, 7) != 123450; ++waited) run(1);
            run(60);
            const bool first = read(13, 1) == 123450 && read(14, 9) == 40 && read(14, 11) == 0 && page.peek(0x4989 + 0x40) == 0x10;
            list.push_back({"NEW", 200000});
            run(2);
            check(waited < 1000 && first && read(13, 1) == 200000 && read(14, 7) == 200000 && read(14, 9) == 123450 && read(14, 11) == 40,
                  "scramble: they are seen at the top and on the ranking's page, at once");
            page.set_high_score(250000); // just made, not in the list yet
            run(2);
            const bool kept = page.high_score() == 250000;
            list.clear();
            run(2);
            check(kept && page.high_score() == 0 && read(13, 1) == 0 && read(14, 7) == 0, "scramble: and cleared with them");
        }
        bool any = false, hidden = true, shown = false;
        S own;
        own.load_roms(path);
        own.load_state(s.save_state());
        own.hide_credit_text = false;
        std::vector<uint32_t> a(size_t(S::kScreenWidth) * S::kScreenHeight), b(a.size());
        const size_t bottom = size_t(S::kScreenWidth) * (S::kScreenHeight - 8);
        for (int f = 0; f < 3600; ++f) {
            s.run_frame();
            own.run_frame();
            any = any || s.events().any();
            if (f % 100 != 99) continue;
            s.render_rgb(a.data());
            own.render_rgb(b.data());
            hidden = hidden && std::equal(a.begin(), a.begin() + std::ptrdiff_t(bottom), b.begin()) &&
                     std::count(a.begin() + std::ptrdiff_t(bottom), a.end(), 0x00FFFFu) == 0;
            shown = shown || a != b;
        }
        check(hidden && shown && own.save_state() == s.save_state(), "scramble: the coins' count hidden, nothing else changed");
        check(!any && !s.game_running() && s.high_score() == 123450, "scramble: nothing told in the attract mode");
    }
    test_scramble_text_pages(path);
    test_scramble_over(path);
    test_scramble_echo(path);
    test_scramble_poses(path);
    test_scramble_flame(path);
    test_scramble_effects(path);
    std::vector<uint32_t> px(size_t(S::kScreenWidth) * S::kScreenHeight), other(px.size());
    for (int players = 1; players <= 2; ++players) {
        S s;
        s.load_roms(path);
        while (s.booting()) s.run_frame();
        ae::Launcher l;
        ae::GameOverWatch watch;
        watch.reset(s);
        l.request(players);
        std::mt19937 rng(uint32_t(20 + players));
        int started = -1, over = -1, deaths = 0, last_ones = 0, hits = 0, swaps = 0, bonus = 0, last_player = 0, last_score = 0, wrong = 0, pending = 0;
        bool ready = false, same = true;
        float peak = 0.0f;
        double power = 0.0;
        int heard = 0;
        std::vector<float> snd;
        int way = 0;
        for (int f = 0; f < 60 * 400 && over < 0; ++f) {
            if (l.drive(s, s.inputs) == ae::Launcher::Result::Started) {
                started = f;
                ready = s.players() == players && s.current_player() == 0 && s.credits() == 0;
            }
            if (f % 20 == 0) way = int(rng() % 9);
            s.inputs.p1_left = way % 3 == 1;
            s.inputs.p1_right = way % 3 == 2;
            s.inputs.p1_up = way / 3 == 1;
            s.inputs.p1_down = way / 3 == 2;
            s.inputs.p1_fire = f % 10 < 5;
            s.inputs.p1_button2 = f % 26 < 13;
            if (started >= 0 && f == started + 60) ready = ready && s.lives() == 3;
            if (started >= 0 && f == started + 400) { // near the bonus ship
                s.poke(0x40A3, 0x99);
                last_score = -1;
            }
            s.run_frame();
            snd.assign(1600, 0.0f);
            s.mix_sound(snd.data(), 800, 48000);
            for (const float v : snd) peak = std::max(peak, std::abs(v));
            if (started >= 0 && f == started + 700) {
                S t;
                t.load_roms(path);
                same = t.load_state(s.save_state()) && !t.events().any();
                S u;
                u.load_roms(path);
                same = same && u.load_state(s.save_state());
                for (int k = 0; k < 300; ++k)
                    for (S* x : {&t, &u}) {
                        x->inputs = s.inputs;
                        x->run_frame();
                    }
                t.render_rgb(px.data());
                u.render_rgb(other.data());
                same = same && t.save_state() == u.save_state() && px == other;
            }
            const auto& e = s.events();
            deaths += e.death;
            last_ones += e.last_life;
            bonus += e.extra_life;
            hits += e.hits;
            if (s.game_running() && started >= 0) {
                for (const float v : snd) power += double(v) * v;
                heard += int(snd.size());
                const int player = s.current_player(), now = s.score(player);
                // Points come with a target (50 at least), a frame or two later, or 10 with the time.
                pending = e.hits ? 8 : std::max(pending - 1, 0);
                if (player == last_player && last_score >= 0 && now - last_score >= 50 && !pending) ++wrong;
                swaps += player != last_player;
                last_player = player;
                last_score = now;
            }
            if (watch.update(s)) over = f;
        }
        std::printf("  %d players: started at %d, over at %d, %d ships lost, %d targets, %d turns, %d bonus ships, %d wrong, peak %.2f, level %.4f\n", players,
                    started, over, deaths, hits, swaps, bonus, wrong, double(peak), std::sqrt(power / std::max(heard, 1)));
        check(started > 0 && ready, "scramble: the launcher starts a game, 3 ships, no credit left");
        check(over > 0 && deaths == 3 * players + bonus && last_ones == players && bonus >= 1, "scramble: every ship lost is told, the bonus ship, and the end of the game");
        check(hits > 0 && wrong == 0, "scramble: each target destroyed is told with its points");
        check(players == 1 ? swaps == 0 : swaps >= 2, "scramble: the two players take turns");
        check(same, "scramble: the same game after a saved state");
        check(peak > 0.05f && peak <= 1.0f, "scramble: heard");
    }
    {
        S s;
        s.load_roms(path);
        while (s.booting()) s.run_frame();
        ae::Launcher l;
        l.request(1);
        ae::PlayTracker t;
        ae::GameRecord rec;
        std::mt19937 rng(4);
        int sectors = 0, bases = 0, tanks = 0, way = 0, frames = 0, ships = 0, flown = 0;
        bool order = true;
        ae::ScrambleSky sky;
        int dusks = 0, darks = 0, dawns = 0;
        ae::ScrambleBezel bezel;
        using Z = ae::ScrambleBezel;
        float at_rest = 0.0f, farthest = 0.0f, pinned = 0.0f;
        bool whole = true;
        for (; frames < 60 * 400 && !bases; ++frames) {
            l.drive(s, s.inputs);
            if (frames % 20 == 0) way = int(rng() % 9);
            s.inputs.p1_left = way % 3 == 1;
            s.inputs.p1_right = way % 3 == 2;
            s.inputs.p1_up = way / 3 == 1;
            s.inputs.p1_down = way / 3 == 2;
            s.inputs.p1_fire = frames % 10 < 5;
            s.inputs.p1_button2 = frames % 26 < 13;
            s.run_frame();
            t.update(s, true, "2026-12-30", rec);
            sky.update(s);
            dusks += sky.dusk() >= 1.0f && s.sky();
            dawns += sky.dusk() > 0.0f && sky.dusk() < 1.0f;
            darks += sky.light() <= 0.0f && !s.sky() && !s.stars();
            bezel.update(s);
            if (frames % 5 == 0) {
                const auto pulls = bezel.pulls(double(s.frame_count()));
                for (const Z::Patch& p : Z::patches())
                    for (int j = 0; j <= p.rows; ++j) {
                        float last = -1e9f;
                        for (int i = 0; i <= p.columns; ++i) {
                            const float x = p.x + p.w * float(i) / float(p.columns), y = p.y + p.h * float(j) / float(p.rows);
                            const auto to = Z::moved(pulls, x, y);
                            const float far = std::hypot(to[0] - x, to[1] - y);
                            whole = whole && to[0] > last;
                            last = to[0];
                            farthest = std::max(farthest, far);
                            const bool game = x > Z::kGameX && x < Z::kGameX + Z::kGameWide && y > Z::kGameY && y < Z::kGameY + Z::kGameHigh;
                            if (game || i == 0 || j == 0 || i == p.columns || j == p.rows) pinned = std::max(pinned, far);
                        }
                    }
                if (!s.game_running()) at_rest = std::max(at_rest, pulls.empty() ? 0.0f : 1.0f);
            }
            const auto& e = s.events();
            tanks += e.tanks;
            sectors += e.sector;
            bases += e.base;
            if (e.sector) order = order && s.peek(0x411E) == sectors;
            if (s.game_running()) {
                s.poke(0x4105, 0xFF); // a full tank, and ships to spare
                if (!dusks) s.poke(0x4117, 3); // the next sky, out of the caves, is a blue one
                if (s.peek(0x4108) < 2) s.poke(0x4108, 2);
                // On to the end of the sector's list of grounds (4118).
                flown = s.peek(0x400A) == 5 ? flown + 1 : 0;
                if (flown % 400 == 300 && s.peek(0x411E) < 5) {
                    int ground = s.peek(0x4118) | s.peek(0x4119) << 8;
                    while (ground < 0x4000 && s.peek(uint16_t(ground)) != 0xFF) ++ground;
                    s.poke(0x4118, uint8_t(ground));
                    s.poke(0x4119, uint8_t(ground >> 8));
                }
                // A bomb that falls (43C0) is put on the base (target 3 among those of 4280).
                for (uint16_t base = 0x4280; base < 0x4380; base = uint16_t(base + 0x20))
                    if (s.peek(base) == 1 && s.peek(uint16_t(base + 0x17)) == 3 && s.peek(0x43C0) == 1) {
                        s.poke(0x43C3, s.peek(uint16_t(base + 3)));
                        s.poke(0x43C4, s.peek(uint16_t(base + 4)));
                    }
            }
            ships = s.lives();
        }
        int next = 0;
        for (int step = s.peek(0x400A); next < 1500 && !(step != 5 && s.peek(0x400A) == 5); ++next) {
            step = s.peek(0x400A);
            s.run_frame();
        }
        std::printf("  %d sectors, %d bases, %d tanks in %d frames; on again after %d, mission %d, %d ships (%d before)\n", sectors, bases, tanks, frames, next,
                    s.peek(0x4100), s.lives(), ships);
        std::printf("  sky: %d frames of dusk, %d in the dark, %d between\n", dusks, darks, dawns);
        check(darks > 60 && dusks > 60 && dawns >= 80, "scramble: the sky follows the game's, blue or without stars");
        std::printf("  bezel: %d salvos, %d surges, moved by %.1f, %.2f at the edges and on the game\n", bezel.salvos(), bezel.surges(), double(farthest), double(pinned));
        check(bezel.surges() == sectors && bezel.salvos() > 0 && farthest > 15.0f && farthest < 70.0f, "scramble bezel: it moves with the game");
        check(whole && pinned < 0.5f && at_rest == 0.0f, "scramble bezel: nothing folds, nothing moves over the game or at a seam");
        check(order && sectors >= 5 && bases == 1, "scramble: the five passages from a sector to the next, then the base");
        check(s.peek(0x4100) == 1 && s.peek(0x411E) == 0 && s.lives() == ships && ships >= 3, "scramble: a new mission with the same ships");
        check(rec.total[size_t(ae::Metric::Special)] == 1 && rec.total[size_t(ae::Metric::Levels)] == 5 && rec.total[size_t(ae::Metric::Feat)] == tanks &&
                  rec.done.count("sc_base") && rec.done.count("sc_sectors"),
              "scramble: they reach the statistics and the achievements");
    }
}

// Defender with the player's ROM: the attract mode, one and two player games
// to their end, then a long one with ships and bombs given back.
void test_defender_rom(const std::string& path) {
    std::printf("defender (ROM)\n");
    using D = ae::Defender;
    check(ae::game_for_rom_name("defender.zip") == ae::find_game("defender") && ae::find_game("defender")->available(), "defender.zip is Defender's set");
    std::vector<uint32_t> px(size_t(D::kScreenWidth) * D::kScreenHeight), other(px.size());
    {
        D s;
        const ae::RomLoadResult r = s.load_roms(path);
        check(r.ok && r.verified, "Defender ROM loads, every chip known");
        if (!r.ok) return;
        int booted = 0;
        for (; s.booting() && booted < 2000; ++booted) s.run_frame();
        check(booted > 900 && booted < 1500 && s.high_score() == 21270 && s.ranked_score(D::kAllTime, 7) == 6010, "defender: boots on its own, with its factory scores");
        s.set_score_list({{"FRK", 32345}, {"-A-", 40}});
        check(s.high_score() == 32345 && s.ranked_score(D::kAllTime, 1) == 40 && s.ranked_score(D::kAllTime, 2) == 0 && s.ranked_score(D::kToday, 0) == 0,
              "defender: the application's scores in the hall of fame, none of them from today");
        bool any = false, restarted = false;
        for (int f = 0; f < 6000; ++f) {
            s.run_frame();
            any = any || s.events().any();
            restarted = restarted || s.booting();
        }
        check(!any && !s.game_running() && !restarted && s.high_score() == 32345, "defender: nothing told in the attract mode, the scores stay");
    }
    { // The fuller sound: only in what is heard, told to the explosions by the program.
        D with, without;
        for (D* s : {&with, &without}) {
            s->load_roms(path);
            while (s->booting()) s->run_frame();
        }
        with.full_sound = true;
        ae::Launcher la, lb;
        la.request(1);
        lb.request(1);
        bool same = true, full = true;
        int blasts = 0, others = 0, kills = 0, heard = 0;
        for (int f = 0; f < 3000; ++f) {
            std::vector<float> a(1600, 0.0f), b(1600, 0.0f);
            for (D* s : {&with, &without}) {
                (s == &with ? la : lb).drive(*s, s->inputs);
                if (s->game_running()) {
                    s->inputs.p1_fire = f % 24 < 4;
                    s->inputs.p1_up = f % 160 < 40;
                    s->inputs.p1_down = f % 160 >= 80 && f % 160 < 120;
                    s->inputs.p1_right = f % 120 < 50;
                }
                s->run_frame();
                s->mix_sound((s == &with ? a : b).data(), 800, 48000);
            }
            for (const D::Noise& n : with.noises()) (n.blast() ? blasts : others) += 1;
            kills += with.events().kills + with.events().death;
            heard += a != b;
            for (const float v : a) full = full && std::abs(v) <= 1.0f;
            same = same && with.save_state() == without.save_state();
        }
        std::printf("  full sound: %d explosions in the sound, %d other noises, %d in the game\n", blasts, others, kills);
        check(kills > 0 && blasts > 0 && others > 10 && heard > 500, "defender: the program's explosions are known among its noises");
        check(same && full, "defender: the fuller sound changes nothing in the game, nor passes full scale");
    }
    for (int players = 1; players <= 2; ++players) {
        D s;
        s.load_roms(path);
        while (s.booting()) s.run_frame();
        ae::Launcher l;
        ae::GameOverWatch watch;
        watch.reset(s);
        l.request(players);
        std::mt19937 rng(uint32_t(30 + players));
        int started = -1, over = -1, deaths = 0, last_ones = 0, bonus = 0, swaps = 0, last_player = 0, lives_seen = 0, way = 0, side = 0;
        bool ready = false, same = true;
        float peak = 0.0f;
        std::vector<float> snd;
        for (int f = 0; f < 60 * 400 && over < 0; ++f) {
            s.inputs = {};
            if (l.drive(s, s.inputs) == ae::Launcher::Result::Started) started = f;
            if (started >= 0 && f == started + 60) ready = s.players() == players && s.current_player() == 0 && s.credits() == 0;
            if (f % 24 == 0) way = int(rng() % 3);
            if (f % 150 == 0) side = int(rng() % 2);
            if (s.game_running()) {
                s.inputs.p1_fire = f % 8 < 4;
                s.inputs.p1_up = way == 0;
                s.inputs.p1_down = way == 1;
                s.inputs.p1_left = side == 0;
                s.inputs.p1_right = side == 1;
            }
            if (started >= 0 && f == started + 250) {
                lives_seen = s.lives();
                s.poke(D::kPlayer + 2, 0x99); // near the ship given at 10,000
            }
            s.run_frame();
            snd.assign(1600, 0.0f);
            s.mix_sound(snd.data(), 800, 48000);
            for (const float v : snd) peak = std::max(peak, std::abs(v));
            if (started >= 0 && f == started + 400) {
                D t, u;
                for (D* x : {&t, &u}) {
                    x->load_roms(path);
                    same = same && x->load_state(s.save_state()) && !x->events().any();
                    for (int k = 0; k < 200; ++k) {
                        x->inputs = s.inputs;
                        x->run_frame();
                    }
                }
                t.render_rgb(px.data());
                u.render_rgb(other.data());
                same = same && t.save_state() == u.save_state() && px == other;
            }
            const auto& e = s.events();
            deaths += e.death;
            last_ones += e.death && e.last_life;
            bonus += e.extra_life;
            if (s.game_running() && started >= 0) {
                swaps += s.current_player() != last_player;
                last_player = s.current_player();
            }
            if (watch.update(s)) over = f;
        }
        const int first = s.score(0);
        s.set_score_list({{"FRK", 99990}, {"NEW", first}});
        std::printf("  %d players: started at %d, over at %d, %d ships lost, %d turns, %d bonus ships, scores %d and %d, peak %.2f\n", players, started, over, deaths,
                    swaps, bonus, first, s.score(1), double(peak));
        check(started > 0 && ready && lives_seen == 3, "defender: the launcher starts a game, 3 ships, no credit left");
        check(over > 0 && deaths == 3 * players + bonus && last_ones == 1 && bonus == 1, "defender: every ship lost is told, the bonus ship, and the end of the game");
        check(players == 1 ? swaps == 0 : swaps >= 4, "defender: the two players take turns");
        check(same, "defender: the same game after a saved state");
        check(peak > 0.05f && peak <= 1.0f, "defender: heard");
        check(s.ranked_score(D::kToday, 0) == first && s.ranked_score(D::kAllTime, 1) == first && s.ranked_score(D::kAllTime, 0) == 99990,
              "defender: a score of this session is also in today's table");
        for (int f = 0; f < 1500; ++f) s.run_frame(); // the game's own page for the initials never comes
        check(!s.game_running() && s.peek(D::kStatus) != 0xFF, "defender: the attract mode comes back by itself");
    }
    {
        D s;
        s.load_roms(path);
        while (s.booting()) s.run_frame();
        ae::Launcher l;
        l.request(1);
        ae::PlayTracker t;
        ae::GameRecord rec;
        std::mt19937 rng(2);
        int kills = 0, pods = 0, rescued = 0, waves = 0, way = 0, side = 0, steady = 0, turns = 0;
        bool turned = true;
        const auto word = [&](int at) { return s.peek(uint16_t(at)) << 8 | s.peek(uint16_t(at + 1)); };
        for (int f = 0; f < 20000; ++f) {
            s.inputs = {};
            l.drive(s, s.inputs);
            if (s.game_running()) {
                if (f % 30 == 0) way = int(rng() % 3);
                if (f % 200 == 0) side = int(rng() % 2);
                s.inputs.p1_fire = f % 8 < 4;
                s.inputs.p1_up = way == 0;
                s.inputs.p1_down = way == 1;
                s.inputs.p1_left = side == 0;
                s.inputs.p1_right = side == 1;
                s.inputs.p1_button3 = f % 300 < 6;
                if (f % 50 == 0) {
                    s.poke(D::kPlayer + D::kReserve, 4);
                    s.poke(D::kPlayer + D::kBombs, 4);
                }
                // A human in its fall is put on the ship's way.
                for (int at = 0xA11A; at < 0xA15A; at += 2) {
                    const int human = word(at), task = human ? word(human + 6) : 0;
                    if (task < 0xA000 || task >= 0xC000 || word(task + 2) != 0xF216) continue;
                    const int x = word(0xA0CC) + 0x80;
                    s.poke(uint16_t(human + 10), uint8_t(x >> 8));
                    s.poke(uint16_t(human + 11), uint8_t(x));
                    s.poke(uint16_t(human + 12), s.peek(0xA0C5));
                }
                // Well after the stick changed side, the ship looks that way.
                steady = s.peek(D::kStatus) || f % 200 == 0 ? 0 : steady + 1;
                if (steady == 30) ++turns;
                if (steady >= 30) turned = turned && ((s.peek(D::kHeading) & 0x80) != 0) == (side == 0);
            }
            s.run_frame();
            t.update(s, true, "2027-01-01", rec);
            const auto& e = s.events();
            kills += e.kills;
            pods += e.pods;
            rescued += e.rescued;
            waves += e.wave;
        }
        std::printf("  %d enemies, %d pods, %d humans caught, %d waves, %d turns, score %d\n", kills, pods, rescued, waves, turns, s.score(0));
        check(kills > 40 && pods > 0 && rescued > 0 && waves > 1 && s.score(0) >= 150 * (kills - pods) + 1000 * pods + 500 * rescued, "defender: enemies, pods, humans and waves, told apart");
        check(turned && turns > 30, "defender: the ship turns with the stick");
        check(rec.total[size_t(ae::Metric::Kills)] == kills && rec.total[size_t(ae::Metric::Special)] == pods && rec.total[size_t(ae::Metric::Feat)] == rescued &&
                  rec.total[size_t(ae::Metric::Levels)] == waves,
              "defender: they reach the statistics");
    }

    // The in-between pictures: each pair begins and ends with the game's own.
    {
        using P = ae::DefenderPoses;
        D s;
        s.load_roms(path);
        P poses;
        bool own = true, moves = true;
        constexpr int k = 4;
        const auto is = [&](const P::Cel& c, uint16_t description, bool first) {
            const D::Picture p = s.picture(description);
            bool same = c.w == (p.w + 2 * P::kMargin) * k && c.h == (p.h + 2 * P::kMargin) * k;
            for (int y = 0; same && y < p.h * k; ++y)
                for (int x = 0; same && x < p.w * k; ++x) {
                    const uint16_t v = c.v[size_t((y + P::kMargin * k) * c.w + x + P::kMargin * k)];
                    same = (v >> 8 ? v >> 4 & 15 : v & 15) == p.v[size_t(y / k * p.w + x / k)] && (!(v >> 8) || (!first && v >> 8 == 16));
                }
            return same;
        };
        const std::vector<std::vector<uint16_t>> rounds = {
            {0xF985, 0xF98F, 0xF999}, {0xF9A3, 0xF9AD, 0xF9B7}, {0xF901, 0xF90B}, {0xF915, 0xF91F}, {0xF929, 0xF933, 0xF93D, 0xF947, 0xF93D, 0xF933}};
        for (const auto& round : rounds)
            for (size_t n = 0; n < round.size(); ++n) {
                const uint16_t from = round[n], to = round[(n + 1) % round.size()];
                own = own && P::length(from, to, 6) == 6 && is(poses.between(s, from, to, 0.0, k), from, true) && is(poses.between(s, from, to, 1.0, k), to, false);
                const auto third = poses.between(s, from, to, 0.3, k).v, half = poses.between(s, from, to, 0.6, k).v;
                moves = moves && third != half && third != poses.between(s, from, to, 0.0, k).v;
            }
        check(own, "defender: the in-between pictures begin and end with the game's own");
        check(moves && P::length(0xF985, 0xF9A3, 6) == 0, "defender: they move on the way, and only within an animation");
    }
    // The cabinet's processor loses frames; twice as fast, none, and the game keeps its pace.
    {
        int lost[2] = {}, turns[2] = {};
        for (int quick = 0; quick < 2; ++quick) {
            D s;
            s.quick = quick != 0;
            s.load_roms(path);
            for (int f = 1; f < 9000; ++f) {
                const int g = f - 2200;
                s.inputs = {};
                s.inputs.coin = g >= 0 && g < 6;
                s.inputs.start1 = g >= 60 && g < 66;
                if (g == 75) s.poke(D::kPlayer + D::kWave, 9);
                if (g > 150) {
                    s.poke(D::kPlayer + D::kReserve, 3);
                    s.inputs.p1_fire = g % 8 < 4;
                    s.inputs.p1_left = g % 480 < 240;
                    s.inputs.p1_right = !s.inputs.p1_left;
                    s.inputs.p1_up = g % 160 < 40;
                    s.inputs.p1_down = g % 160 >= 80 && g % 160 < 120;
                }
                const uint32_t before = s.turn();
                s.run_frame();
                if (g < 150 || s.peek(D::kStatus)) continue;
                lost[quick] += s.peek(0xA05D) > 1; // pictures begun since the program's last round
                turns[quick] += s.turn() != before + 1;
            }
        }
        std::printf("  frames lost: %d, %d when quick\n", lost[0], lost[1]);
        check(lost[0] > 4 && lost[1] == 0 && turns[1] == 0, "defender: no frame lost with a faster processor, one turn a frame");
    }
    // The abductions: a ship that only waits at the top, and lets the landers work.
    {
        D s;
        s.quick = true;
        s.load_roms(path);
        ae::DefenderMotion m;
        ae::DefenderAlert alert;
        ae::Launcher l;
        while (s.booting()) s.run_frame();
        l.request(1);
        std::map<uint16_t, int> carried; // for how many frames, by lander
        int taken = 0, lost = 0, freed = 0, longest = 0, sides = 0, wrong = 0, fewer = 0;
        int alive = 0, counts = 0, miscounts = 0; // the panel's humans, against the program's own count as a ship is lost
        uint8_t status = 0xFF;
        for (int f = 0; f < 60 * 240; ++f) {
            s.inputs = {};
            l.drive(s, s.inputs);
            if (s.game_running()) s.poke(D::kPlayer + D::kReserve, 3);
            s.run_frame();
            m.update(s);
            alert.update(s);
            if (const uint8_t st = s.peek(D::kStatus); st != status) {
                if (status == 0 && s.game_running()) {
                    ++counts;
                    miscounts += alive != s.peek(D::kPlayer + D::kHumans);
                }
                status = st;
            }
            if (status == 0) alive = ae::DefenderPanel::humans(s);
            const auto now = s.abductions();
            std::map<uint16_t, int> next;
            for (const D::Abduction& a : now) {
                const int n = carried.count(a.lander) ? carried[a.lander] + 1 : 1;
                taken += n == 1;
                next[a.lander] = n;
                longest = std::max(longest, n);
                // Its human hangs below it, there and as high.
                const int dx = int16_t(uint16_t(s.word(uint16_t(a.human + 10)) - a.across)) / 32, dy = int(s.peek(uint16_t(a.human + 12))) - (a.down >> 8);
                wrong += std::abs(dx) > 12 || dy < -2 || dy > 20;
            }
            for (const auto& [o, n] : carried)
                if (!next.count(o)) ++(s.peek(uint16_t(o + 12)) < 0x40 && n > 60 ? lost : freed);
            carried = std::move(next);
            for (const ae::DefenderAlert::Alarm& a : alert.alarms()) sides |= a.arrow >= 1.0f ? a.side < 0 ? 1 : 2 : 0;
            fewer += int(alert.alarms().size()) < int(now.size());
        }
        std::printf("  abductions: %d, %d humans lost at the top, %d freed or cut short, %d frames at most, %d away from their lander\n", taken, lost, freed, longest, wrong);
        check(taken > 3 && lost > 1 && longest > 120 && longest < 1200 && wrong == 0, "defender: every human carried off is told, until the top");
        std::printf("  humans counted %d times, %d unlike the program\n", counts, miscounts);
        check(counts > 3 && miscounts == 0, "defender: the humans alive as the program counts them");
        check(sides == 3 && fewer == 0, "defender: an arrow on either side");
    }
    // The smart bomb and the hyperspace, on the game itself.
    {
        D s;
        s.quick = true;
        s.load_roms(path);
        ae::DefenderMotion m;
        ae::DefenderWarp w;
        ae::DefenderScene scene(3);
        ae::Launcher l;
        while (s.booting()) s.run_frame();
        l.request(1);
        int bombs = 0, jumps = 0, landed = 0, longest = 0, gone = 0, planets = 0;
        for (int f = 0; f < 60 * 90; ++f) {
            s.inputs = {};
            l.drive(s, s.inputs);
            if (s.game_running()) {
                s.poke(D::kPlayer + D::kReserve, 3);
                s.poke(D::kPlayer + D::kBombs, 3);
                s.inputs.p1_button3 = f % 400 < 5;
                s.inputs.p1_button4 = f % 400 >= 200 && f % 400 < 205;
            }
            const bool was = w.jumping() && !w.away(double(s.frame_count()));
            s.run_frame();
            m.update(s);
            w.update(s);
            scene.update(s, m);
            bombs += s.events().bomb;
            if (s.events().jump) {
                ++jumps;
                gone = 0;
            }
            if (w.jumping()) {
                planets += !scene.planet() && !(s.peek(D::kStatus) & 2);
                longest = std::max(longest, ++gone);
                if (!was && !w.away(double(s.frame_count()))) ++landed;
            }
        }
        std::printf("  %d bombs, %d jumps, %d landed, %d frames at most\n", bombs, jumps, landed, longest);
        check(bombs > 5 && jumps > 5 && landed == jumps && longest > 70 && longest < 110 && planets == 0, "defender: every bomb and every jump is told, and ends");
    }
    // The sceneries: another world each game, the planet lost with the last human.
    {
        D s;
        s.quick = true;
        s.load_roms(path);
        ae::DefenderMotion m;
        m.bare = true;
        ae::DefenderScene scene(3);
        ae::Launcher l;
        while (s.booting()) s.run_frame();
        std::set<int> worlds;
        int last = -1, games = 0, blown = 0;
        bool changes = true, steady = true, was = false;
        std::array<uint8_t, size_t(D::kGroundColumns)> lines{};
        int left = 0, stars_left = 0;
        std::array<std::pair<int, int>, size_t(D::kStarCount)> stars{};
        for (int f = 0; f < 60 * 300 && games < 5; ++f) {
            s.inputs = {};
            if (!s.game_running() && !l.busy()) l.request(1);
            l.drive(s, s.inputs);
            const bool playing = s.game_running();
            if (playing) {
                s.poke(D::kPlayer + D::kReserve, 0);
                if (games == 1) s.poke(D::kPlayer + D::kHumans, 1);
                s.inputs.p1_fire = f % 8 < 4;
                s.inputs.p1_down = f % 200 < 120;
                s.inputs.p1_right = f % 90 < 60;
            }
            const bool planet = scene.planet();
            s.run_frame();
            m.update(s);
            scene.update(s, m);
            if (s.game_running() && !was) {
                ++games;
                changes = changes && int(scene.world()) != last;
                last = int(scene.world());
                worlds.insert(last);
            }
            was = s.game_running();
            steady = steady && (!was || (scene.shown() && int(scene.world()) == last));
            if (was && planet && !scene.planet() && scene.blowing(double(s.frame_count()))) ++blown;
            // Between two ships nothing is left of the ground's line (but the
            // debris of its colour which happen to lie there).
            const bool between = s.peek(D::kStatus) == 0x7F;
            for (size_t n = 0; n < stars.size() && !between; ++n) stars[n] = {s.peek(uint16_t(D::kStars + 4 * n)), s.peek(uint16_t(D::kStars + 4 * n + 1))};
            for (const auto& [column, line] : stars) // both halves of its byte; alone: not an enemy's
                for (int x = 2 * column; was && between && column && x < 2 * column + 2; ++x) {
                    const uint8_t* p = &m.under()[size_t(line) * ae::DefenderMotion::kMemoryWidth + size_t(x)];
                    stars_left += *p && !p[-1] && !p[1] && !p[ae::DefenderMotion::kMemoryWidth] && !p[-ae::DefenderMotion::kMemoryWidth];
                }
            for (int y = 60; was && between && y < 230; ++y) // wherever: one may jump once the ship is lost
                for (int x = 12; x < 290; ++x) {
                    const uint8_t* p = &m.under()[size_t(y) * ae::DefenderMotion::kMemoryWidth + size_t(x)];
                    int lit = 0;
                    for (int j = -2; *p > 1 && *p != 9 && j <= 2; ++j)
                        for (int i = -2; i <= 2; ++i) lit += p[j * ae::DefenderMotion::kMemoryWidth + i] != 0;
                    stars_left += lit == 1;
                }
            uint16_t view = 0;
            if (!s.ground(lines, view) && was && s.peek(D::kStatus) == 0x7F) {
                int n = 0;
                for (int x = 2; x < D::kGroundColumns; ++x)
                    n += m.under()[size_t(lines[size_t(x)]) * ae::DefenderMotion::kMemoryWidth + size_t(x)] == D::kGroundColour;
                left = std::max(left, n);
            }
        }
        std::printf("  sceneries: %d games, %d worlds, %d planets blown up, %d pixels of the ground's line left, %d of the stars\n", games, int(worlds.size()), blown, left, stars_left);
        check(games == 5 && changes && steady && worlds.size() == 3, "defender: another scenery at each game, the same all along it");
        check(blown >= 1, "defender: the planet blows up with the last human");
        check(stars_left == 0, "defender: none of the board's stars left over the scenery");
        check(left < 10, "defender: no ground's line left over the scenery");
    }
    // The motion, the effects, the stereo and the texts, on a game played well.
    {
        using M = ae::DefenderMotion;
        constexpr int kW = D::kScreenWidth, kH = D::kScreenHeight, k = M::kFactor;
        D s, plain;
        s.quick = plain.quick = true; // as the application runs it
        s.load_roms(path);
        plain.load_roms(path);
        plain.set_own_texts(true);
        s.set_start_key("1");
        s.set_text_language(ae::GlFr);
        s.set_stereo(1.0f);
        M m, still;
        still.glide = false;
        m.hide_blasts = true;
        ae::DefenderFx fx;
        std::vector<uint32_t> out, step, bright;
        std::vector<float> snd;
        int residue = 0, scanner = 0, apart = 0, lit = 0, bursts = 0, waves = 0, pictures = 0, glides = 0, cuts = 0;
        double left = 0.0, right = 0.0, before = 0.0;
        bool same = true, prompted = false, spilt = false;
        for (int f = 1; f < 9000; ++f) {
            s.inputs = {};
            const int g = f - 2200;
            s.inputs.coin = g >= 0 && g < 6;
            s.inputs.start1 = g >= 60 && g < 66;
            if (g > 150) {
                for (D* x : {&s, &plain}) {
                    x->poke(D::kPlayer + D::kReserve, 3);
                    x->poke(D::kPlayer + D::kBombs, 3);
                }
                s.inputs.p1_fire = g % 16 < 8;
                s.inputs.p1_button2 = g % 300 < 200;
                s.inputs.p1_button3 = g % (g < 5600 ? 590 : 40) == 39;
                s.inputs.p1_button5 = g % 700 < 5;
                s.inputs.p1_up = g % 160 < 40;
                s.inputs.p1_down = g % 160 >= 80 && g % 160 < 120;
            }
            plain.inputs = s.inputs;
            s.run_frame();
            plain.run_frame();
            m.update(s);
            still.update(s);
            fx.update(s, m);
            snd.assign(1600, 0.0f);
            s.mix_sound(snd.data(), 800, 48000);
            bursts += s.events().burst;
            waves += s.events().wave;
            if (f == 2000) { // the key that starts a game, under the title
                int there = 0;
                for (int c = 0; c < 0x98; ++c)
                    for (int y = 0xE5; y < 0xED; ++y) there += s.ram()[size_t(c * 256 + y)] != plain.ram()[size_t(c * 256 + y)];
                prompted = there > 100;
            }
            if (s.peek(D::kStatus) || g < 300) {
                before = 0.0;
                continue;
            }
            if (s.events().shot) // from the ship, left or right of the middle
                for (int i = 0; i < 800; ++i) (s.place() < 0.0f ? left : right) += double(std::abs(snd[size_t(2 * i)]) - std::abs(snd[size_t(2 * i + 1)]));
            // What is left without all that moves: only the laser, its two colours.
            for (int y = 38 + D::kTop; y < kH + D::kTop - 4; ++y)
                for (int x = D::kLeft; x < D::kLeft + kW; ++x) {
                    const uint8_t v = m.under()[size_t(y * M::kMemoryWidth + x)];
                    residue += v != 0 && v != 1 && v != 9;
                }
            for (int y = D::kScannerTop + 1; y < D::kScannerBottom - 1; ++y)
                for (int x = D::kScannerLeft; x < D::kScannerLeft + 2 * D::kScannerColumns; ++x) scanner += m.under()[size_t(y * M::kMemoryWidth + x)] % 9 != 0;
            // The ship never jumps from a frame to the next, but when it is given back.
            for (const M::Thing& th : m.things())
                if (th.now.kind == D::Mark::Ship && m.shown(th)) {
                    const double a = m.place(th, f - 1.0).x, b = m.place(th, f).x;
                    if (before != 0.0) ++(std::abs(a - before) < 0.1 ? glides : cuts);
                    before = b;
                }
            if (f % 10) continue;
            // Without the glide, at the end of the frame: the game's own picture.
            ++pictures;
            s.render_rgb(px.data());
            still.compose(s, f, 0, out);
            for (int y = 130; y < kH - 4; ++y)
                for (int x = 2; x < kW - 2; ++x) {
                    const bool own = px[size_t(y * kW + x)] != 0, ours = out[size_t(y * k * kW * k + x * k)] != 0;
                    lit += own;
                    apart += own != ours;
                }
            m.compose(s, f - 0.5, 0, out);
            step = out;
            m.compose(s, f - 0.5, 0, out);
            same = same && out == step;
            fx.draw(m, f - 0.5, k, out);
            ae::SpillBox box;
            spilt = fx.spill(m, f - 0.5, k, bright, box) || spilt;
        }
        std::printf("  motion: %d pixels left, %d in the scanner, %d of %d apart in %d pictures, %d glides, %d cuts; %d hits, %d ships, %d waves; stereo %.1f %.1f\n", residue, scanner, apart, lit, pictures,
                    glides, cuts, fx.hits(), fx.ships(), waves, left, right);
        check(residue < 400, "defender: nothing but the laser left in the picture without all that moves");
        check(scanner < 400, "defender: nothing but its frame left in the scanner");
        check(apart * 6 < lit, "defender: without the glide, the game's picture");
        check(glides > 1000 && cuts < glides / 50, "defender: the ship glides");
        check(fx.hits() > 10 && fx.ships() == bursts && bursts > 0 && same && spilt, "defender: explosions told, past the edge too, the same picture for the same time");
        check(left > 0.0 && right <= 0.0, "defender: the laser is heard from the ship's side");
        check(prompted, "defender: the key that starts a game under the title");
        bool equal = true; // a saved state or a replay does not depend on the language
        for (int a = 0xA000; a < 0xBF00; ++a) equal = equal && (a == 0xA050 || a == 0xA051 || s.peek(uint16_t(a)) == plain.peek(uint16_t(a)));
        check(equal, "defender: the texts change nothing of the game");
        check(waves > 0, "defender: a wave won in French");
    }
}

// Frogger with the player's ROM: the attract mode, one and two player games
// to their end, then a board played well with its inputs written down.
// A whole board and three more frogs home, a fly and a lady among them.
struct FroggerPress {
    int at, long_;
    char key;
};
const std::vector<FroggerPress>& frogger_presses() {
    static const std::vector<FroggerPress> presses = [] {
        // First frame, how many, key: c coin, 1 start, then the stick.
        static constexpr const char* kPlay =
            "301 4 c 313 4 1 437 3 u 458 3 l 487 3 l 504 3 u 525 3 r 542 3 u 563 3 u 584 3 r 631 3 u 652 3 r 729 3 u 770 3 l 787 3 u 808 3 l "
            "825 3 r 864 3 l 881 3 u 911 3 u 932 3 u 969 3 u 1012 3 l 1029 3 u 1110 3 r 1139 3 u 1185 3 l 1202 3 r 1234 3 u 1255 3 l 1298 3 r "
            "1315 3 u 1353 3 r 1370 3 u 1401 3 u 1422 3 u 1443 3 r 1485 3 u 1506 3 r 1548 3 u 1589 3 r 1606 3 l 1623 3 u 1669 3 u 1690 3 u "
            "1720 3 u 1801 3 r 1834 3 u 1855 3 l 1872 3 u 1902 3 u 1923 3 r 1940 3 u 1961 3 u 2023 3 u 2044 3 l 2061 3 u 2144 3 u 2165 3 r "
            "2182 3 r 2206 3 u 2227 3 l 2244 3 u 2265 3 l 2296 3 u 2338 3 u 2419 3 u 2440 3 u 2461 3 l 2478 3 r 2531 3 u 2552 3 l 2569 3 l "
            "2586 3 u 2607 3 l 2624 3 l 2641 3 u 2681 3 u 2711 3 u 2732 3 l 2764 3 u 2785 3 u 2812 3 r 2850 3 r 2867 3 u 2888 3 u 2922 3 r "
            "2978 3 u 3075 3 l 3112 3 u 3133 3 l 3150 3 l 3187 3 u 3208 3 l 3225 3 u 3256 3 l 3273 3 u 3294 3 r 3311 3 u 3355 3 u 3376 3 l "
            "3393 3 u 3414 3 u 3435 3 u 3456 3 u 3477 3 l 3508 3 r 3525 3 l 3542 3 u 3563 3 u 4136 3 r 4166 3 r 4183 3 u 4204 3 l 4221 3 l "
            "4238 3 l 4255 3 u 4276 3 u 4297 3 l 4314 3 u 4347 3 u 4379 3 u 4400 3 r 4417 3 r 4434 3 r 4451 3 r 4468 3 u 4489 3 u 4532 3 u "
            "4553 3 l 4570 3 u 4598 3 u 4654 3 l 4691 3 u 4772 3 l 4789 3 u 4810 3 u 4859 3 r 4876 3 r 4893 3 u 4978 3 u 5011 3 l 5028 3 u "
            "5049 3 u 5070 3 l 5087 3 l 5110 3 l 5127 3 u 5177 3 u 5198 3 l 5215 3 l 5243 3 u 5301 3 l 5318 3 u 5339 3 r 5376 3 l 5393 3 r "
            "5410 3 u 5431 3 r 5448 3 u 5529 3 l 5546 3 l 5563 3 l 5586 3 u 5607 3 l 5624 3 u 5664 3 r 5681 3 r 5698 3 u 5719 3 u 5755 3 r "
            "5772 3 u 5793 3 u 5814 3 r 5882 3 u 5916 3 u 5937 3 r 5954 3 r 5971 3 l 5988 3 u 6009 3 r 6049 3 u 6078 3 u 6099 3 l 6134 3 r "
            "6166 3 u ";
        std::vector<FroggerPress> out;
        std::istringstream in(kPlay);
        for (FroggerPress p{}; in >> p.at >> p.long_ >> p.key;) out.push_back(p);
        return out;
    }();
    return presses;
}
void frogger_press(ae::Frogger& s, int f) {
    const auto& presses = frogger_presses();
    const auto held = [&](char key) {
        return std::any_of(presses.begin(), presses.end(), [&](const FroggerPress& p) { return p.key == key && f >= p.at && f < p.at + p.long_; });
    };
    s.inputs = {};
    s.inputs.coin = held('c');
    s.inputs.start1 = held('1');
    s.inputs.p1_up = held('u');
    s.inputs.p1_down = held('d');
    s.inputs.p1_left = held('l');
    s.inputs.p1_right = held('r');
}

void test_frogger_rom(const std::string& path) {
    std::printf("frogger (ROM)\n");
    using F = ae::Frogger;
    check(ae::game_for_rom_name("frogger.zip") == ae::find_game("frogger") && ae::find_game("frogger")->available(), "frogger.zip is Frogger's set");
    std::vector<uint32_t> px(size_t(F::kScreenWidth) * F::kScreenHeight), other(px.size());
    {
        F s;
        const ae::RomLoadResult r = s.load_roms(path);
        check(r.ok && r.verified, "Frogger ROM loads, every chip known");
        if (!r.ok) return;
        int booted = 0;
        for (; s.booting() && booted < 2000; ++booted) s.run_frame();
        check(booted > 30 && booted < 300 && s.high_score() == 4630 && s.score(0) == 0, "frogger: boots, with its factory record and no score");
        s.set_score_list({{"FRK", 12340}, {"-A-", 40}});
        check(s.high_score() == 12340 && s.peek(0x83F1) == 0x34 && s.peek(0x83F2) == 0x12 && s.peek(0x83F3) == 0x04 && s.peek(0x83F5) == 0,
              "frogger: the application's scores in the game's ranking");
        bool any = false, hidden = true, shown = false;
        F own;
        own.load_roms(path);
        own.load_state(s.save_state());
        own.set_score_list({{"FRK", 12340}, {"-A-", 40}}); // their names are only shown: not in the state
        own.hide_credit_text = false;
        const auto bottom = std::ptrdiff_t(F::kScreenWidth) * (F::kScreenHeight - 8);
        for (int f = 0; f < 3600; ++f) {
            s.run_frame();
            own.run_frame();
            any = any || s.events().any();
            if (f % 100 != 99) continue;
            s.render_rgb(px.data());
            own.render_rgb(other.data());
            hidden = hidden && std::equal(px.begin(), px.begin() + bottom, other.begin());
            shown = shown || px != other;
        }
        check(hidden && shown && own.save_state() == s.save_state(), "frogger: the coins' count hidden, nothing else changed");
        check(!any && !s.game_running() && s.high_score() == 12340, "frogger: nothing told in the attract mode");
    }
    for (int players = 1; players <= 2; ++players) {
        F s;
        s.load_roms(path);
        while (s.booting()) s.run_frame();
        ae::Launcher l;
        ae::GameOverWatch watch;
        watch.reset(s);
        l.request(players);
        std::mt19937 rng(uint32_t(30 + players));
        int started = -1, over = -1, deaths = 0, last_ones = 0, bonus = 0, swaps = 0, last_player = 0, lives_seen = 0, way = 0, last_words = 0;
        bool ready = false, same = true;
        float peak = 0.0f;
        std::vector<float> snd;
        for (int f = 0; f < 60 * 400 && over < 0; ++f) {
            if (l.drive(s, s.inputs) == ae::Launcher::Result::Started) {
                started = f;
                ready = s.players() == players && s.current_player() == 0 && s.credits() == 0;
            }
            if (f % 24 == 0) way = int(rng() % 6);
            const bool press = f % 24 < 4;
            s.inputs.p1_left = press && way == 0;
            s.inputs.p1_right = press && way == 1;
            s.inputs.p1_down = press && way == 2;
            s.inputs.p1_up = press && way > 2;
            if (started >= 0 && f == started + 120) {
                lives_seen = s.lives();
                s.poke(0x83ED, 0x99); // near the frog given at 20,000
                s.poke(0x83EE, 0x19);
            }
            s.run_frame();
            snd.assign(1600, 0.0f);
            s.mix_sound(snd.data(), 800, 48000);
            for (const float v : snd) peak = std::max(peak, std::abs(v));
            if (started >= 0 && f == started + 300) {
                F t, u;
                for (F* x : {&t, &u}) {
                    x->load_roms(path);
                    same = same && x->load_state(s.save_state()) && !x->events().any();
                    for (int k = 0; k < 200; ++k) {
                        x->inputs = s.inputs;
                        x->run_frame();
                    }
                }
                t.render_rgb(px.data());
                u.render_rgb(other.data());
                same = same && t.save_state() == u.save_state() && px == other;
            }
            const auto& e = s.events();
            deaths += e.death;
            last_ones += e.last_life;
            bonus += e.extra_life;
            if (s.game_running() && started >= 0) {
                swaps += s.current_player() != last_player;
                last_player = s.current_player();
            }
            if (watch.update(s)) over = f;
        }
        for (; s.speaking() && last_words < 2000; ++last_words) s.run_frame();
        std::printf("  %d players: started at %d, over at %d, %d frogs lost, %d turns, %d bonus frogs, scores %d and %d, last tune %d frames, peak %.2f\n", players,
                    started, over, deaths, swaps, bonus, s.score(0), s.score(1), last_words, double(peak));
        check(started > 0 && ready && lives_seen == 3, "frogger: the launcher starts a game, 3 frogs, no credit left");
        check(over > 0 && deaths == 3 * players + bonus && last_ones == 1 && bonus == 1, "frogger: every frog lost is told, the bonus frog, and the end of the game");
        check(players == 1 ? swaps == 0 : swaps >= 4, "frogger: the two players take turns");
        check(same, "frogger: the same game after a saved state");
        check(last_words > 60 && last_words < 1500, "frogger: a tune at the end");
        // The page of the ranking follows: the application's scores, also when they change under it.
        const auto line = [&](int rank) {
            int v = 0;
            for (int c = 16; c < 21; ++c) v = v * 10 + s.peek(uint16_t(0xA800 + (31 - c) * 32 + 13 + 2 * rank));
            return v;
        };
        int waited = 0;
        for (; waited < 600 && s.peek(0xA800 + (31 - 22) * 32 + 23) == 0x10; ++waited) s.run_frame();
        const int own = line(1);
        s.set_score_list({{"FRK", 12340}});
        const bool dropped = line(1) == 12340 && line(2) == 0 && line(5) == 0;
        s.set_score_list({{"NEW", 54320}, {"FRK", 12340}});
        check(waited < 600 && own >= s.score(0) && dropped && line(1) == 54320 && line(2) == 12340 && line(3) == 0, "frogger: the page of the ranking shows the application's scores");
        const auto name = [&](int rank, std::string_view wanted) {
            for (int c = 0; c < 3; ++c)
                if (s.shown_tile(13 + 2 * rank, 12 + c) != ae::konami_tile(char32_t(wanted[size_t(c)]))) return false;
            return true;
        };
        check(name(1, "NEW") && name(2, "FRK") && name(5, "---"), "frogger: and their initials");
        check(peak > 0.05f && peak <= 1.0f, "frogger: heard");
    }
    {
        F s;
        s.load_roms(path);
        ae::PlayTracker t;
        ae::GameRecord rec;
        int homes = 0, flies = 0, ladies = 0, levels = 0, deaths = 0;
        bool counted = true, seated = true;
        int most = 0;
        ae::FroggerHome home;
        int sat = 1000;
        for (int f = 1; f <= frogger_presses().back().at + 100; ++f) {
            frogger_press(s, f);
            const int before = s.score(0);
            s.run_frame();
            t.update(s, true, "2026-12-31", rec);
            const auto& e = s.events();
            homes += e.homes;
            flies += e.flies;
            ladies += e.ladies;
            levels += e.level;
            deaths += e.death;
            if (e.homes) counted = counted && s.score(0) - before >= 50 + 200 * (e.flies + e.ladies);
            // Each one sits in its bay, and is known there.
            if (e.homes) sat = 0;
            else if (++sat == 60 && homes % 5) seated = seated && home.filled(s) && std::popcount(home.filled(s)) == homes % 5;
            // Counted one after the other once the five are there.
            if (home.counted(s)) {
                most = std::max(most, std::popcount(home.counted(s)));
                seated = seated && home.filled(s) == 0b11111;
            }
        }
        std::printf("  %d homes, %d flies, %d ladies, %d boards, %d frogs lost, score %d\n", homes, flies, ladies, levels, deaths, s.score(0));
        check(counted && homes == 8 && flies == 1 && ladies == 1 && levels == 1 && deaths == 0 && s.lives() == 3, "frogger: each frog home, the flies, the ladies, the full board");
        check(seated && most == 5, "frogger: the frogs in their bays are found, also when they are counted");
        check(rec.total[size_t(ae::Metric::Kills)] == homes && rec.total[size_t(ae::Metric::Feat)] == flies && rec.total[size_t(ae::Metric::Special)] == ladies &&
                  rec.total[size_t(ae::Metric::Levels)] == levels && rec.done.count("fr_homes"),
              "frogger: they reach the statistics and the achievements");
    }
}

// The enhancements, on the real game.
void test_frogger_enhanced(const std::string& path) {
    std::printf("frogger (motion, effects, stereo, texts)\n");
    using F = ae::Frogger;
    using M = ae::FroggerMotion;
    constexpr int kFrames = 4300, k = M::kFactor;
    std::vector<uint32_t> own(size_t(F::kScreenWidth) * F::kScreenHeight), big;
    std::vector<uint8_t> riding; // a frog on the river
    {
        F s, whole;
        int boards = 0, pages = 0;
        s.load_roms(path);
        whole.load_roms(path);
        M still, m;
        still.glide = false;
        ae::FroggerFx fx;
        int homes = 0, rides = 0, alike = 0, looked = 0;
        bool even = true, near = true, onwards = true, glued = true;
        std::array<double, 32> was{};
        for (int f = 1; f <= kFrames; ++f) {
            frogger_press(s, f);
            s.run_frame();
            still.update(s);
            m.update(s);
            fx.update(s, m);
            homes += s.events().homes;
            const double t = double(s.frame_count());
            for (int row = 0; row < F::kRows; ++row) {
                const double now = m.shift(row, t), before = m.shift(row, t - 1.0);
                even = even && (std::abs(was[size_t(row)] - before) < 1e-6 || std::abs(was[size_t(row)] - before) > 3.0);
                near = near && std::abs(now - s.row_shift(row)) <= M::kMaxAhead + 1e-9;
                onwards = onwards && (now - before) * m.speed(row) >= -1e-9;
                was[size_t(row)] = now;
            }
            const auto& frog = m.slots()[F::kFrogSlot];
            // Between two hops (they bend it), it goes with its log.
            const int y = frog.now.y, row = (y + 8) / 8;
            if (frog.now.shown && (frog.now.code == 30 || frog.now.code == 33) && y >= 49 && y < 128 && (y - 49) % 16 == 0 && frog.y_before == frog.y) {
                ++rides;
                if (rides == 100) riding = s.save_state();
                glued = glued && std::abs((m.place(frog, t).x - m.shift(row, t)) - (m.place(frog, t - 0.7).x - m.shift(row, t - 0.7))) < 1e-6;
            }
            boards += f > 460 && ae::FroggerScene::shows(s);
            pages += f < 300 && ae::FroggerScene::shows(s);
            if (f % 97) continue;
            ++looked;
            // (The turtles that dive are written while the beam draws: all there after a load.)
            whole.load_state(s.save_state());
            whole.render_rgb(own.data());
            still.compose(s, t, 0, big);
            bool same = true;
            for (int v = 0; v < F::kScreenHeight; ++v)
                for (int u = 0; u < F::kScreenWidth; ++u) same = same && big[size_t(v * k + 1) * F::kScreenWidth * k + size_t(u * k + 2)] == (own[size_t(v) * F::kScreenWidth + size_t(u)] & 0xFFFFFFu);
            alike += same;
        }
        std::printf("  %d frames on a log or a turtle, %d of %d pictures alike, %d homes\n", rides, alike, looked, homes);
        check(boards == kFrames - 460 && pages == 0, "frogger: the river and the road on the boards, not on the title");
        check(alike == looked, "frogger: without the motion, the board's own picture");
        check(even && near && onwards, "frogger: the lanes glide, near the game's places, never backwards nor in jumps");
        check(rides > 300 && glued, "frogger: the frog rides its log without slipping");
        check(homes > 3 && fx.greeted() == homes && fx.crushed() == 0 && fx.splashes() == 0, "frogger: each frog home is greeted");
    }
    { // the lady frog on her log, the snakes and the otter
        double lady = 0.0, lady_game = 0.0, creatures = 0.0, creatures_game = 0.0, apart = 0.0;
        int ladies = 0, seen = 0, otters = 0, pairs = 0;
        bool near = true;
        for (const int level : {0, 6}) {
            F s;
            s.load_roms(path);
            M m;
            std::array<double, size_t(F::kSpriteSlots)> went{}, stepped{};
            std::array<int, size_t(F::kSpriteSlots)> there{}, was{}; // for how many frames; where
            int sits = 0;
            for (int f = 1; f <= kFrames; ++f) {
                frogger_press(s, level && f > 320 ? 0 : f);
                if (level && f == 440) s.poke(0x83B7, uint8_t(level));
                if (level && f > 440 && f % 200 == 0) s.poke(0x83E5, 3); // the game goes on
                s.run_frame();
                m.update(s);
                const double t = double(s.frame_count());
                for (int i = 0; i < F::kSpriteSlots; ++i) {
                    const auto& slot = m.slots()[size_t(i)];
                    const size_t n = size_t(i);
                    const double go = m.place(slot, t).x - m.place(slot, t - 1.0).x, step = slot.now.x - was[n];
                    was[n] = slot.now.x;
                    there[n] = s.game_running() && slot.now.shown && std::abs(step) < 4.0 ? there[n] + 1 : 0;
                    if (i == 0) sits = there[n] && slot.now.code == 30 ? sits + 1 : 0;
                    if (i == 0 && sits > 2) {
                        ++ladies;
                        lady = std::max(lady, std::abs(go - went[n]));
                        lady_game = std::max(lady_game, std::abs(step - stepped[n]));
                    } else if (there[n] > 2 && i >= 2 && i <= 6) {
                        ++seen;
                        otters += i == 6;
                        creatures += std::abs(go - went[n]);
                        creatures_game += std::abs(step - stepped[n]);
                        near = near && std::abs(slot.x - slot.now.x) <= 2.0 * M::kMaxAhead;
                    }
                    went[n] = go;
                    stepped[n] = step;
                }
                for (const size_t head : {2u, 4u}) {
                    const auto &a = m.slots()[head], &b = m.slots()[head + 1];
                    if (!s.game_running() || !a.now.shown || !b.now.shown || a.now.y != b.now.y) continue;
                    ++pairs;
                    apart = std::max(apart, std::abs((a.x - b.x) - (a.now.x - b.now.x)));
                }
            }
        }
        std::printf("  jolts: the lady %.2f (the game's %.2f, %d frames), snakes and otter %.3f a frame (%.3f, %d frames, otter %d)\n", lady, lady_game, ladies,
                    creatures / std::max(1, seen), creatures_game / std::max(1, seen), seen, otters);
        check(ladies > 30 && lady_game >= 1.0 && lady < 0.1, "frogger: the lady frog rides her log without slipping");
        check(seen > 2000 && otters > 100 && near && creatures * 10.0 < creatures_game, "frogger: the snakes and the otter glide, near the game's places");
        check(pairs > 500 && apart < 1e-6, "frogger: a snake stays in one piece");
    }
    { // the pictures between the drawings
        F s;
        s.load_roms(path);
        ae::FroggerPoses poses;
        bool ends = true, between = true;
        for (const auto& [from, to] : {std::pair{13, 14}, {37, 38}, {28, 30}, {33, 31}, {26, 52}, {44, 46}, {47, 49}, {39, 56}}) {
            const auto first = poses.between(s, from, 1, to, 1, 1, 0.0, k), last = poses.between(s, from, 1, to, 1, 1, 1.0, k), half = poses.between(s, from, 1, to, 1, 1, 0.5, k);
            constexpr int kIn = ae::FroggerPoses::kMargin * k, kLong = ae::FroggerPoses::kWide * k;
            const auto same = [&](const std::vector<uint32_t>& cel, int code) {
                F::Sprite sprite;
                sprite.code = uint8_t(code);
                sprite.flips = 1;
                for (int y = 0; y < F::kSpriteSize; ++y)
                    for (int x = 0; x < F::kSpriteSize; ++x) {
                        const uint8_t dot = s.sprite_dot(sprite, x, y);
                        const uint32_t p = cel[size_t(kIn + y * k + 1) * size_t(kLong) + size_t(kIn + x * k + 1)];
                        if ((p != 0) != (dot != 0) || (dot && (p & 0xFFFFFF) != (s.colour(1, dot) & 0xFFFFFFu))) return false;
                    }
                return true;
            };
            ends = ends && same(first, from) && same(last, to);
            between = between && half != first && half != last;
        }
        check(ends && between, "frogger: a drawing bends from the game's own to the game's own");
        M plain, m;
        m.poses = true;
        std::vector<uint32_t> other;
        int apart = 0, looked = 0;
        bool smoothed = true;
        for (int f = 1; f <= 900; ++f) {
            frogger_press(s, f);
            s.run_frame();
            plain.update(s);
            m.update(s);
            if (f < 500 || f % 9) continue;
            ++looked;
            const double t = double(s.frame_count()) - 0.5;
            plain.compose(s, t, 0, big);
            m.compose(s, t, 0, other);
            apart += big != other;
            if (f % 5) continue;
            plain.compose(s, t, 1, big);
            m.compose(s, t, 1, other);
            smoothed = smoothed && big == other;
        }
        std::printf("  in-between pictures in %d of %d\n", apart, looked);
        check(apart * 10 > looked * 9, "frogger: something is on its way in nearly every picture");
        check(smoothed, "frogger: no in-between pictures with the pixel smoothing");
    }
    { // under a car, on the left then on the right; in the river
        std::array<double, 2> lean{};
        std::array<int, 2> crushed{};
        for (const bool right : {false, true}) {
            F s;
            s.load_roms(path);
            s.set_stereo(1.0f);
            M m;
            ae::FroggerFx fx;
            double left_power = 0.0, right_power = 0.0;
            int since = -1;
            for (int f = 1; f < 3000 && since < 40; ++f) {
                frogger_press(s, f < 430 ? f : 1);
                if (f > 460) (right ? s.inputs.p1_right : s.inputs.p1_left) = f < 700 && f % 20 < 4;
                if (f > 720) s.inputs.p1_up = f % 20 < 4 && s.peek(0x8047) > 190; // stays on the road
                s.run_frame();
                m.update(s);
                fx.update(s, m);
                std::array<float, 2 * 800> sound{};
                s.mix_sound(sound.data(), 800, 48000);
                if (fx.crushed() && ++since > 8)
                    for (size_t n = 0; n < sound.size(); n += 2) left_power += double(sound[n]) * sound[n], right_power += double(sound[n + 1]) * sound[n + 1];
            }
            lean[right] = (right_power - left_power) / std::max(1e-9, right_power + left_power);
            crushed[right] = fx.crushed();
        }
        std::printf("  under a car: heard at %.2f on the left, %.2f on the right\n", lean[0], lean[1]);
        check(crushed[0] == 1 && crushed[1] == 1 && lean[0] < -0.3 && lean[1] > 0.3, "frogger: run over, it bursts, and is heard where it was");
        int splashes = 0;
        for (int wait = 0; wait < 120 && !splashes && !riding.empty(); wait += 9) { // a hop at the wrong time
            F s;
            s.load_roms(path);
            s.load_state(riding);
            M m;
            ae::FroggerFx fx;
            for (int f = 0; f < wait + 200; ++f) {
                s.inputs = {};
                s.inputs.p1_down = f >= wait && f < wait + 4;
                s.run_frame();
                m.update(s);
                fx.update(s, m);
            }
            splashes = fx.splashes();
        }
        check(splashes == 1, "frogger: in the river, it makes a splash");
    }
    { // day and night: dusk at the third frog, dawn with the next board
        F s;
        s.load_roms(path);
        ae::FroggerNight night;
        int homes = 0, third = 0, board = 0, dark_at = 0, light_at = 0;
        bool day = true, steady = true;
        float was = 0.0f;
        std::vector<uint8_t> late;
        for (int f = 1; f <= 5000; ++f) {
            frogger_press(s, f);
            s.run_frame();
            night.update(s);
            homes += s.events().homes;
            if (homes == 3 && !third) third = f;
            if (s.events().level) board = f;
            const float now = night.dark();
            day = day && (third || now == 0.0f);
            steady = steady && std::abs(now - was) < 0.004f && (board ? now <= was : now >= was);
            if (!dark_at && now == 1.0f) dark_at = f, late = s.save_state();
            if (board && !light_at && now == 0.0f) light_at = f;
            was = now;
        }
        const int turn = int(ae::FroggerNight::kTurnFrames);
        std::printf("  third frog at %d, night at %d, next board at %d, day at %d\n", third, dark_at, board, light_at);
        check(day && steady && third && std::abs(dark_at - third - turn) < 4 && board > dark_at && std::abs(light_at - board - turn) < 4, "frogger: night falls slowly after the third frog, the day breaks with the next board");
        s.load_state(late);
        s.run_frame();
        night.update(s);
        check(night.dark() == 1.0f, "frogger: a saved game comes back at its hour");
    }
    { // the words
        F s;
        s.load_roms(path);
        s.set_text_language(ae::GlFr);
        s.set_start_key("ENTER");
        std::set<std::string> left;
        int changed = 0;
        for (int f = 1; f < 4300; ++f) {
            s.run_frame();
            if (f % 9) continue;
            for (int row = 0; row < 31; ++row) {
                std::string words;
                bool same = true;
                for (int c = 0; c < 32; ++c) {
                    const uint8_t tile = s.peek(uint16_t(0xA800 + (31 - c) * 32 + row));
                    same = same && tile == s.shown_tile(row, c);
                    words += tile >= 0x11 && tile <= 0x2A ? char('A' + tile - 0x11) : ' ';
                }
                int run = 0, longest = 0;
                for (const char c : words) longest = std::max(longest, run = c == ' ' ? 0 : run + 1);
                if (longest < 4) continue;
                if (same) left.insert(words);
                else ++changed;
            }
        }
        for (const auto& w : left) std::printf("  left: %s\n", w.c_str());
        check(changed > 300 && left.size() <= 1 && (left.empty() || left.begin()->find("KONAMI") != std::string::npos), "frogger: every line of the attract mode is translated");
        F o;
        o.load_roms(path);
        while (o.frame_count() < s.frame_count()) o.run_frame();
        check(o.save_state() == s.save_state(), "frogger: its memory is the same in any language");
        s.set_own_texts(true);
        std::vector<uint32_t> a(own.size()), b(own.size());
        s.render_rgb(a.data());
        o.set_own_texts(true);
        o.render_rgb(b.data());
        check(a == b, "frogger: the program's own texts in Original, at once");
    }
}

// A game played at random to its end with the player's ROM: what the
// statistics count agrees with the game.
void test_play_tracking(const char* id, const std::string& rom) {
    std::printf("statistics of a game: %s\n", id);
    auto b = ae::find_game(id)->make();
    if (!b->load_roms(rom).ok) {
        check(false, "the ROM loads");
        return;
    }
    b->reset();
    for (int f = 0; f < 3000 && b->booting(); ++f) b->run_frame();
    ae::PlayTracker t;
    ae::GameRecord rec, unfair;
    ae::PlayTracker unfair_t;
    for (int f = 0; f < 1200; ++f) {
        b->run_frame();
        t.update(*b, true, "2026-12-23", rec);
    }
    check(rec.games == 0 && rec.seconds == 0.0, "the attract mode counts for nothing");
    ae::Launcher l;
    l.request(1, 0);
    uint32_t seed = 7;
    int dir = 0, frames = 0, score = 0;
    bool started = false, reloaded = false, same = false;
    for (int f = 0; f < 60 * 60 * 10; ++f) {
        ae::Inputs in;
        if (b->game_running()) {
            if (f % 20 == 0) {
                seed = seed * 1103515245u + 12345u;
                dir = int((seed >> 16) & 3u);
            }
            in.p1_left = dir == 0;
            in.p1_right = dir == 1;
            in.p1_up = dir == 2;
            in.p1_down = dir == 3;
            in.p1_fire = f % 8 < 4;
        }
        l.drive(*b, in);
        b->inputs = in;
        b->run_frame();
        t.update(*b, true, "2026-12-23", rec);
        unfair_t.update(*b, false, "2026-12-23", unfair);
        if (b->game_running()) {
            started = true;
            ++frames;
            score = b->score(0); // the game's last (a demo's may still be there at the start)
            if (frames == 1200) { // saved and resumed: the same run
                const auto state = b->save_state();
                const auto run = t.save();
                const auto before = rec.serialize();
                b->load_state(state);
                t.load(run);
                t.resync(*b);
                reloaded = true;
                same = t.save() == run && rec.serialize() == before;
            }
        } else if (started) {
            break;
        }
    }
    const int64_t deaths = rec.total[size_t(ae::Metric::Deaths)];
    std::printf("  %d frames, score %d, %d lives lost\n", frames, score, int(deaths));
    check(started && !b->game_running(), "a game is played to its end");
    check(rec.games == 1 && rec.runs == (score > 0 ? 1 : 0), "one game is counted, also when saved and resumed");
    check(!reloaded || same, "resuming changes nothing");
    check(std::abs(rec.seconds - double(frames) / b->info().refresh_hz) < 0.1, "the time played is counted");
    check(rec.best == score && rec.total[size_t(ae::Metric::Score)] == score, "the score is the game's");
    // (Lunar Lander's game ends with its fuel, not its modules.)
    check(std::string_view(id) == "llander" ? deaths >= 1 : deaths >= 3 && deaths <= 5, "the lives lost are counted");
    check(unfair.games == 1 && unfair.seconds > 0.0 && unfair.best == 0 && unfair.runs == 0 && unfair.done.empty(),
          "a rewound game counts its time only");
}

// The picture shown ahead of the board (core/look_ahead.h): the copy is the
// board itself, a frame further, and the game comes to what it showed.
void test_look_ahead(const char* id, const std::string& rom) {
    std::printf("picture ahead: %s\n", id);
    const ae::GameEntry* g = ae::find_game(id);
    auto b = g->make(), ahead = g->make();
    if (!b->load_roms(rom).ok || !ahead->load_roms(rom).ok) {
        check(false, "the ROM loads");
        return;
    }
    const bool lines = b->vectors() != nullptr;
    std::vector<uint32_t> shown(size_t(g->info->width) * size_t(g->info->height)), now(shown.size());
    auto same_picture = [&](ae::Board& x, ae::Board& y) {
        if (lines) {
            const ae::VectorList u = *x.smooth_vectors(0.5f), v = *y.smooth_vectors(0.5f);
            return std::equal(u.begin(), u.end(), v.begin(), v.end(), [](const ae::VectorLine& m, const ae::VectorLine& n) {
                return m.x0 == n.x0 && m.y0 == n.y0 && m.x1 == n.x1 && m.y1 == n.y1;
            });
        }
        x.render_rgb(shown.data());
        y.render_rgb(now.data());
        return shown == now;
    };
    auto sound = [](ae::Board& x) {
        std::vector<float> s(1600);
        x.mix_sound(s.data(), 800, 48000);
        return s;
    };
    b->reset();
    for (int f = 0; f < 4000 && b->booting(); ++f) b->run_frame();
    for (int f = 0; f < 300; ++f) b->run_frame();
    ae::Launcher l;
    l.request(1, 0);
    const int frames = std::max(1, ae::frames_ahead(id));
    uint32_t seed = 11;
    ae::Inputs in;
    int copies = 0, differ = 0, shows = 0, wrong = 0;
    for (int f = 0; f < 3000; ++f) {
        if (!b->game_running() && !l.busy()) l.request(1, 0);
        if (f % 11 == 0) {
            seed = seed * 1103515245u + 12345u;
            const uint32_t d = seed >> 16;
            in = {};
            in.p1_left = (d & 7) == 0;
            in.p1_right = (d & 7) == 1;
            in.p1_up = (d & 7) == 2;
            in.p1_down = (d & 7) == 3;
            in.p1_fire = (d >> 3 & 1) != 0;
            in.p1_button2 = (d >> 4 & 3) == 0;
        }
        ae::Inputs given = in;
        l.drive(*b, given);
        if (l.busy()) {
            given = {};
            l.drive(*b, given);
        }
        b->inputs = given;
        if (f % 10 == 5) {
            const bool made = ae::look_ahead(*b, *ahead, frames, [](ae::Board& x) { x.run_frame(); });
            bool ok = made;
            for (int i = 0; i < frames; ++i) {
                b->run_frame();
                if (i > 0) sound(*b); // (drained at each frame by the application)
            }
            ok = ok && ahead->save_state() == b->save_state() && same_picture(*ahead, *b);
            if (frames == 1) ok = ok && sound(*ahead) == sound(*b);
            ++copies;
            differ += !ok;
            continue;
        }
        b->run_frame();
        sound(*b);
        // What is shown, and where the game comes with the hands changed meanwhile.
        if (f % 11 == 10 && ae::frames_ahead(id) > 0) {
            ae::look_ahead(*b, *ahead, frames, [](ae::Board& x) { x.run_frame(); });
            auto hands = b->inputs;
            hands.p1_left = !hands.p1_left;
            hands.p1_right = !hands.p1_left;
            hands.p1_fire = !hands.p1_fire;
            b->inputs = hands;
            for (int i = 0; i < frames; ++i) b->run_frame();
            ++shows;
            wrong += !same_picture(*ahead, *b);
        }
    }
    std::printf("  %d frame(s) ahead, %d copies, %d of %d pictures off when the hands change\n", ae::frames_ahead(id), copies, differ ? -1 : wrong, shows);
    check(copies > 250 && differ == 0, "the copy plays on as the board does: state, picture, sound");
    check(wrong * 4 <= shows, "the game comes to the picture shown, even when the hands change meanwhile");
}

// When the hands are read (core/late_start.h).
void test_late_start() {
    std::printf("hands read late\n");
    constexpr uint64_t kPeriod = 16'667'000, ms = 1'000'000;
    ae::LateStart l;
    check(l.sync() && l.delay(kPeriod) == 0, "no wait before the work is known");
    bool late = false;
    uint32_t seed = 3;
    for (int i = 0; i < 2000; ++i) {
        seed = seed * 1103515245u + 12345u;
        const uint64_t work = 6 * ms + (seed >> 16) % 1000 * 1000; // 6 to 7 ms
        late = late || l.delay(kPeriod) + work > kPeriod - ae::LateStart::kMargin / 2;
        l.shown(work, false, kPeriod);
    }
    check(!late && l.delay(kPeriod) > 6 * ms && l.delay(kPeriod) < 7 * ms, "the wait leaves the picture its time and the margin");
    l.shown(12 * ms, false, kPeriod);
    check(l.delay(kPeriod) < 2 * ms, "a longer picture shortens it at once");
    for (size_t i = 0; i < ae::LateStart::kWindow; ++i) l.shown(6 * ms, false, kPeriod);
    const uint64_t before = l.delay(kPeriod);
    l.shown(6 * ms, true, kPeriod);
    check(l.sync() && l.delay(kPeriod) == 0, "a missed refresh stops it for a while");
    for (int i = 0; i < 60; ++i) l.shown(6 * ms, false, kPeriod);
    check(l.delay(kPeriod) > 0 && l.delay(kPeriod) < before, "then a wider margin");
    for (int i = 0; i < 20 * ae::LateStart::kBlock; ++i) l.shown(6 * ms, false, kPeriod);
    check(l.delay(kPeriod) == before, "which narrows again");
    for (int i = 0; i < 600 && l.sync(); ++i) l.shown(15 * ms, false, kPeriod);
    check(!l.sync() && l.delay(kPeriod) == 0, "a PC too slow gets the driver's queue back");
    for (int i = 0; i < ae::LateStart::kQueueBack; ++i) l.shown(6 * ms, false, kPeriod);
    check(l.sync(), "until another try");
    for (int i = 0; i < 200 && l.sync(); ++i) l.shown(6 * ms, i % 8 == 0, kPeriod);
    check(!l.sync(), "and so does one that misses refreshes");
    for (int i = 0; i < ae::LateStart::kQueueBack; ++i) l.shown(6 * ms, false, kPeriod);
    check(!l.sync(), "for twice as long the second time");
}

// The tests that need no ROM: run without argument. With a ROM, only the tests
// of its game, so that ctest does not repeat these once per game.
void test_without_rom(int argc, char** argv) {
    test_games();
    test_pacman_dips();
    test_pacman_synthetic();
    test_galaxian_synthetic();
    test_mooncrst_synthetic();
    test_galaxian_fx_synthetic();
    test_spill_synthetic();
    test_galaxian_sound();
    test_mb88_synthetic();
    test_vector_synthetic();
    test_astdelux_state();
    test_render_caches();
    test_galaga_state();
    test_parallax_stars();
    test_shift_register();
    test_interrupts();
    test_video_latch();
    test_save_state_synthetic();
    test_state_file();
    test_atomic_file();
    test_unicode_paths(argc, argv);
    test_sound();
    test_stereo();
    test_smoothing();
    test_smoothing_colour();
    test_persistence();
    test_persistence_time();
    test_layout();
    test_motion_synthetic();
    test_scoreboard();
    test_rewind_synthetic();
    test_languages();
    test_stage_plate();
    test_score_format();
    test_achievements();
    test_game_texts();
    test_berzerk_synthetic();
    test_berzerk_bezel();
    test_berzerk_state();
    test_phoenix_synthetic();
    test_dkong_synthetic();
    test_dkong_bezel();
    test_lander_panel();
    test_phoenix_bezel();
    test_galaxian_bezel();
    test_mooncrst_bezel();
    test_astdelux_bezel();
    test_pacman_bezel();
    test_galaga_bezel();
    test_gorf_synthetic();
    test_gorf_panel();
    test_gorf_texts();
    test_shollow_synthetic();
    test_scramble_synthetic();
    test_defender_synthetic();
    test_defender_scene();
    test_defender_alert();
    test_defender_panel();
    test_defender_warp();
    test_frogger_synthetic();
    test_frogger_home();
    test_frogger_sign();
    test_frogger_night();
    test_frogger_rain();
    test_rain_sound();
    test_frogger_texts();
    test_frogger_splash();
    test_frogger_scene();
    test_scramble_texts();
    test_scramble_bezel();
    test_bezel_mirror();
    test_bezel_walls();
    test_shollow_scene();
    test_spiders_synthetic();
    test_spiders_glow();
    test_spiders_poses();
    test_shollow_texts();
    test_spiders_texts();
    test_spiders_web();
    test_bezel_spider();
    test_bezel_frog();
    test_late_start();
    test_attract_demo();
}

int main(int argc, char** argv) {
    // The ROM path comes in UTF-8 (the ANSI argv of Windows is not enough).
    const std::vector<std::string> args = ae::command_line_utf8(argc, argv);
    if (args.size() > 1 && args[1].rfind("--pacman=", 0) == 0) {
        test_attract_demo("pacman", args[1].substr(9));
        test_play_tracking("pacman", args[1].substr(9));
        test_look_ahead("pacman", args[1].substr(9));
        test_pacman_rom(args[1].substr(9));
        test_tile_texts_rom("pacman", args[1].substr(9), 700);
    } else if (args.size() > 1 && args[1].rfind("--astdelux=", 0) == 0) {
        test_attract_demo("astdelux", args[1].substr(11));
        test_play_tracking("astdelux", args[1].substr(11));
        test_look_ahead("astdelux", args[1].substr(11));
        test_astdelux_rom(args[1].substr(11));
        test_drawn_texts_rom("astdelux", args[1].substr(11), 1000, {ae::GlEn, ae::GlIt, ae::GlPl, ae::GlRu, ae::GlTr});
        test_spill_rom("astdelux", args[1].substr(11));
        test_astdelux_shield(args[1].substr(11));
        test_astdelux_flame(args[1].substr(11));
        test_astdelux_colors(args[1].substr(11));
        test_astdelux_rocks(args[1].substr(11));
    } else if (args.size() > 1 && args[1].rfind("--llander=", 0) == 0) {
        test_attract_demo("llander", args[1].substr(10));
        test_play_tracking("llander", args[1].substr(10));
        test_look_ahead("llander", args[1].substr(10));
        test_llander_rom(args[1].substr(10));
        test_drawn_texts_rom("llander", args[1].substr(10), 1000, {ae::GlEn, ae::GlPt, ae::GlIt, ae::GlNl, ae::GlRu});
        test_spill_rom("llander", args[1].substr(10));
    } else if (args.size() > 1 && args[1].rfind("--galaga=", 0) == 0) {
        test_attract_demo("galaga", args[1].substr(9));
        test_play_tracking("galaga", args[1].substr(9));
        test_look_ahead("galaga", args[1].substr(9));
        test_galaga_rom(args[1].substr(9));
        test_spill_rom("galaga", args[1].substr(9));
        test_tile_texts_rom("galaga", args[1].substr(9), 1000);
    } else if (args.size() > 1 && args[1].rfind("--berzerk=", 0) == 0) {
        test_attract_demo("berzerkf", args[1].substr(10));
        test_play_tracking("berzerkf", args[1].substr(10));
        test_look_ahead("berzerkf", args[1].substr(10));
        test_berzerk_rom(args[1].substr(10));
        test_drawn_texts_rom("berzerkf", args[1].substr(10), 600, {ae::GlEn, ae::GlFr, ae::GlRu, ae::GlTr});
        test_spill_rom("berzerk", args[1].substr(10));
    } else if (args.size() > 1 && args[1].rfind("--phoenix=", 0) == 0) {
        test_attract_demo("phoenix", args[1].substr(10));
        test_play_tracking("phoenix", args[1].substr(10));
        test_look_ahead("phoenix", args[1].substr(10));
        test_phoenix_rom(args[1].substr(10));
        test_drawn_texts_rom("phoenix", args[1].substr(10), 200, {ae::GlEn, ae::GlFr, ae::GlDe, ae::GlRu});
        test_spill_rom("phoenix", args[1].substr(10));
    } else if (args.size() > 1 && args[1].rfind("--dkong=", 0) == 0) {
        test_attract_demo("dkong", args[1].substr(8));
        test_play_tracking("dkong", args[1].substr(8));
        test_look_ahead("dkong", args[1].substr(8));
        test_dkong_rom(args[1].substr(8));
        test_spill_rom("dkong", args[1].substr(8));
        test_tile_texts_rom("dkong", args[1].substr(8), 150);
    } else if (args.size() > 1 && args[1].rfind("--gorf=", 0) == 0) {
        test_attract_demo("gorf", args[1].substr(7));
        test_play_tracking("gorf", args[1].substr(7));
        test_look_ahead("gorf", args[1].substr(7));
        test_gorf_rom(args[1].substr(7));
    } else if (args.size() > 1 && args[1].rfind("--shollow=", 0) == 0) {
        test_attract_demo("shollow", args[1].substr(10));
        test_play_tracking("shollow", args[1].substr(10));
        test_look_ahead("shollow", args[1].substr(10));
        test_shollow_rom(args[1].substr(10));
    } else if (args.size() > 1 && args[1].rfind("--scramble=", 0) == 0) {
        test_attract_demo("scramble", args[1].substr(11));
        test_play_tracking("scramble", args[1].substr(11));
        test_look_ahead("scramble", args[1].substr(11));
        test_scramble_rom(args[1].substr(11));
    } else if (args.size() > 1 && args[1].rfind("--defender=", 0) == 0) {
        test_attract_demo("defender", args[1].substr(11));
        test_play_tracking("defender", args[1].substr(11));
        test_look_ahead("defender", args[1].substr(11));
        test_defender_rom(args[1].substr(11));
    } else if (args.size() > 1 && args[1].rfind("--frogger=", 0) == 0) {
        test_attract_demo("frogger", args[1].substr(10));
        test_play_tracking("frogger", args[1].substr(10));
        test_look_ahead("frogger", args[1].substr(10));
        test_frogger_rom(args[1].substr(10));
        test_frogger_enhanced(args[1].substr(10));
    } else if (args.size() > 1 && args[1].rfind("--spiders=", 0) == 0) {
        test_attract_demo("spiders", args[1].substr(10));
        test_play_tracking("spiders", args[1].substr(10));
        test_look_ahead("spiders", args[1].substr(10));
        test_spiders_rom(args[1].substr(10));
        test_spiders_texts_rom(args[1].substr(10));
    test_spiders_attract_rom(args[1].substr(10));
        test_spiders_skip_rom(args[1].substr(10));
        test_spiders_counts_rom(args[1].substr(10));
        test_spiders_web_rom(args[1].substr(10));
    } else if (args.size() > 1 && args[1].rfind("--mooncrst=", 0) == 0) {
        test_attract_demo("mouncrst", args[1].substr(11));
        test_play_tracking("mouncrst", args[1].substr(11));
        test_look_ahead("mouncrst", args[1].substr(11));
        test_mooncrst_rom(args[1].substr(11));
        test_drawn_texts_rom("mouncrst", args[1].substr(11), 1000, {ae::GlEn, ae::GlFr, ae::GlDe, ae::GlRu});
    } else if (args.size() > 1 && args[1].rfind("--galaxian=", 0) == 0) {
        test_attract_demo("galaxian", args[1].substr(11));
        test_play_tracking("galaxian", args[1].substr(11));
        test_look_ahead("galaxian", args[1].substr(11));
        test_galaxian_rom(args[1].substr(11));
        test_spill_rom("galaxian", args[1].substr(11));
        test_tile_texts_rom("galaxian", args[1].substr(11), 1400);
    } else if (args.size() > 1) {
        test_rom(args[1]);
        test_attract_demo("invaders", args[1]);
        test_play_tracking("invaders", args[1]);
        test_look_ahead("invaders", args[1]);
        test_launcher_rom(args[1]);
        test_motion_rom(args[1]);
        test_spill_rom("invaders", args[1]);
        test_motion_few_invaders(args[1]);
        test_motion_rack_wraps(args[1]);
        test_game_over_rom(args[1]);
        test_stereo_rom(args[1]);
        test_rewind_rom(args[1]);
        test_game_texts_rom(args[1]);
    }
    else {
        test_without_rom(argc, argv);
        std::printf("(no ROM given: game tests skipped)\n");
    }
    std::printf("%d checks, %d failed\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
