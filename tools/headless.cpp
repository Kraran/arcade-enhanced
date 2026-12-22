// Headless runner: executes a game without a window, for tests and CI.
//
// usage: headless <rom.zip|dir> [--game invaders|pacman|galaxian|astdelux] [--frames N] [--shot FRAME:out.ppm]...
//                 [--wav out.wav] [--play] [--lang N]
//   --game   the game (else found from the file name, then from the content)
//   --play   inserts a coin, starts a game and moves/fires automatically
// Space Invaders: black and white picture (as the board), sound synthesized
// and the count of each sound trigger. Other games (Pac-Man, Galaxian): colour picture
// and the board's own sound.

#include "../src/core/game_text.h"
#include "../src/core/games.h"
#include "../src/core/machine.h"
#include "../src/core/path_utf8.h"
#include "../src/core/rom.h"
#include "../src/core/sound.h"
#include "../src/core/stereo.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace {

bool write_ppm(const std::string& path, const ae::Machine& m) {
    std::array<uint8_t, ae::Machine::kScreenWidth * ae::Machine::kScreenHeight> px{};
    m.render_mono(px);
    ae::translate_invaders(m, px.data(), m.text_language());
    FILE* f = ae::open_file(ae::path_from_utf8(path), "wb");
    if (!f) return false;
    std::fprintf(f, "P6\n%d %d\n255\n", ae::Machine::kScreenWidth, ae::Machine::kScreenHeight);
    for (uint8_t p : px) {
        uint8_t v = p ? 255 : 0;
        uint8_t rgb[3] = {v, v, v};
        std::fwrite(rgb, 1, 3, f);
    }
    std::fclose(f);
    return true;
}

// `samples`: interleaved left, right.
bool write_wav(const std::string& path, const std::vector<float>& samples, int rate) {
    FILE* f = ae::open_file(ae::path_from_utf8(path), "wb");
    if (!f) return false;
    auto u32 = [&](uint32_t v) { std::fwrite(&v, 4, 1, f); };
    auto u16 = [&](uint16_t v) { std::fwrite(&v, 2, 1, f); };
    uint32_t data = uint32_t(samples.size() * 2);
    std::fwrite("RIFF", 1, 4, f); u32(36 + data); std::fwrite("WAVEfmt ", 1, 8, f);
    u32(16); u16(1); u16(2); u32(uint32_t(rate)); u32(uint32_t(rate * 4)); u16(4); u16(16); // 16-bit stereo
    std::fwrite("data", 1, 4, f); u32(data);
    for (float x : samples) {
        int16_t v = int16_t(std::max(-1.0f, std::min(1.0f, x)) * 32767.0f);
        std::fwrite(&v, 2, 1, f);
    }
    std::fclose(f);
    return true;
}

bool write_ppm_rgb(const std::string& path, const ae::Board& b) {
    const ae::GameInfo& gi = b.info();
    std::vector<uint32_t> px(size_t(gi.width) * size_t(gi.height));
    b.render_rgb(px.data());
    FILE* f = ae::open_file(ae::path_from_utf8(path), "wb");
    if (!f) return false;
    std::fprintf(f, "P6\n%d %d\n255\n", gi.width, gi.height);
    for (uint32_t p : px) {
        const uint8_t rgb[3] = {uint8_t(p >> 16), uint8_t(p >> 8), uint8_t(p)};
        std::fwrite(rgb, 1, 3, f);
    }
    std::fclose(f);
    return true;
}

void scripted_inputs(uint64_t frame, ae::Inputs& in) {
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

// A four-way game (Pac-Man): coin, start, then the stick turns round.
void scripted_inputs_4way(uint64_t frame, ae::Inputs& in) {
    in = {};
    if (frame >= 200 && frame < 205) in.coin = true;
    if (frame >= 300 && frame < 305) in.start1 = true;
    if (frame > 400) {
        const uint64_t phase = (frame / 60) % 4;
        in.p1_left = phase == 0;
        in.p1_up = phase == 1;
        in.p1_right = phase == 2;
        in.p1_down = phase == 3;
        in.p1_fire = frame % 80 < 4; // (Donkey Kong jumps)
    }
}

// Any board other than Space Invaders, through the Board interface.
int run_board(ae::Board& b, uint64_t frames, bool play, const std::map<uint64_t, std::string>& shots,
              const std::string& wav) {
    constexpr int kRate = 48000;
    const double hz = b.info().refresh_hz;
    std::vector<float> audio;
    double sample_acc = 0.0;
    auto t0 = std::chrono::steady_clock::now();
    for (uint64_t f = 1; f <= frames; ++f) {
        if (play) {
            if (b.info().four_way) scripted_inputs_4way(f, b.inputs);
            else scripted_inputs(f, b.inputs);
        }
        b.run_frame();
        if (!wav.empty()) {
            sample_acc += kRate / hz;
            const int n = int(sample_acc);
            sample_acc -= n;
            const size_t at = audio.size();
            audio.resize(at + 2 * size_t(n), 0.0f);
            b.mix_sound(audio.data() + at, n, kRate);
        }
        if (auto it = shots.find(f); it != shots.end())
            std::printf("frame %llu -> %s %s\n", (unsigned long long)f, it->second.c_str(),
                        write_ppm_rgb(it->second, b) ? "" : "(write failed)");
    }
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    std::printf("%s: %llu frames emulated in %.1f ms (%.3f ms/frame), refresh %.4f Hz, score %d, credits %d\n",
                b.info().id, (unsigned long long)frames, ms, ms / double(frames), hz, b.score(0), b.credits());
    if (!wav.empty())
        std::printf("audio -> %s (%zu stereo frames) %s\n", wav.c_str(), audio.size() / 2,
                    write_wav(wav, audio, kRate) ? "" : "(write failed)");
    return 0;
}

} // namespace

int main(int argc, char** argv) {
    // UTF-8 arguments, whatever the Windows code page (see core/path_utf8.h).
    const std::vector<std::string> args = ae::command_line_utf8(argc, argv);
    argc = int(args.size());
    if (argc < 2) {
        std::fprintf(stderr, "usage: %s <rom.zip|dir> [--frames N] [--shot FRAME:out.ppm]... [--play]\n", argv[0]);
        return 2;
    }
    uint64_t frames = 600;
    bool play = false;
    std::map<uint64_t, std::string> shots;
    std::string wav, game_id;
    int lang = 0;
    for (int i = 2; i < argc; ++i) {
        const std::string& a = args[size_t(i)];
        if (a == "--frames" && i + 1 < argc) frames = std::strtoull(args[size_t(++i)].c_str(), nullptr, 10);
        else if (a == "--play") play = true;
        else if (a == "--wav" && i + 1 < argc) wav = args[size_t(++i)];
        else if (a == "--game" && i + 1 < argc) game_id = args[size_t(++i)];
        else if (a == "--lang" && i + 1 < argc) lang = std::atoi(args[size_t(++i)].c_str());
        else if (a == "--shot" && i + 1 < argc) {
            std::string s = args[size_t(++i)];
            auto colon = s.find(':');
            if (colon != std::string::npos) shots[std::strtoull(s.c_str(), nullptr, 10)] = s.substr(colon + 1);
        }
    }

    // The game: --game, else the file name (pacman.zip...), else the first
    // one whose board loads the ROM.
    const ae::GameEntry* game = game_id.empty() ? ae::game_for_rom_name(ae::path_from_utf8(args[1]))
                                                : ae::find_game(game_id);
    if (!game_id.empty() && (!game || !game->available())) {
        std::fprintf(stderr, "unknown game: %s\n", game_id.c_str());
        return 2;
    }
    if (!game)
        for (const ae::GameEntry& g : ae::game_catalogue())
            if (g.available() && g.make()->load_roms(args[1]).ok) {
                game = &g;
                break;
            }
    if (game && game->info != &ae::Machine::kInfo) {
        std::unique_ptr<ae::Board> b = game->make();
        const ae::RomLoadResult r = b->load_roms(args[1]);
        for (const auto& msg : r.messages) std::printf("rom: %s\n", msg.c_str());
        if (!r.ok) return 1;
        b->set_text_language(lang);
        return run_board(*b, frames, play, shots, wav);
    }

    ae::RomLoadResult rom = ae::load_invaders_rom(args[1]);
    for (const auto& m : rom.messages) std::printf("rom: %s\n", m.c_str());
    if (!rom.ok) return 1;

    ae::Machine m;
    m.load_rom(rom.program);
    m.set_text_language(lang);

    constexpr int kRate = 48000;
    ae::SoundSynth synth(kRate);
    std::vector<float> audio;
    double sample_acc = 0.0;
    std::map<int, int> event_counts; // port*100 + bit -> rising edges
    uint8_t last3 = 0, last5 = 0;

    auto t0 = std::chrono::steady_clock::now();
    for (uint64_t f = 1; f <= frames; ++f) {
        if (play) scripted_inputs(f, m.inputs);
        m.run_frame();
        for (const auto& e : m.sound_events()) {
            uint8_t& last = e.port == 3 ? last3 : last5;
            uint8_t rise = uint8_t(e.value & ~last);
            for (int b = 0; b < 8; ++b)
                if (rise & (1 << b)) ++event_counts[e.port * 100 + b];
            last = e.value;
        }
        if (!wav.empty()) {
            sample_acc += kRate / ae::Machine::kRefreshHz;
            int n = int(sample_acc);
            sample_acc -= n;
            size_t at = audio.size();
            audio.resize(at + 2 * size_t(n));
            synth.set_positions(ae::read_sound_positions(m));
            synth.render_frame(m.sound_events(), ae::Machine::kCyclesPerFrame, audio.data() + at, n);
        }
        auto it = shots.find(f);
        if (it != shots.end()) {
            std::printf("frame %llu -> %s %s\n", (unsigned long long)f, it->second.c_str(),
                        write_ppm(it->second, m) ? "" : "(write failed)");
        }
    }
    double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    std::printf("%llu frames emulated in %.1f ms (%.3f ms/frame), refresh %.4f Hz, cpu cycles %llu\n",
                (unsigned long long)frames, ms, ms / double(frames), ae::Machine::kRefreshHz,
                (unsigned long long)m.cpu().cycles);
    for (const auto& [k, c] : event_counts) std::printf("sound port %d bit %d: %d trigger(s)\n", k / 100, k % 100, c);
    if (!wav.empty())
        std::printf("audio -> %s (%zu stereo frames) %s\n", wav.c_str(), audio.size() / 2,
                    write_wav(wav, audio, kRate) ? "" : "(write failed)");
    return 0;
}
