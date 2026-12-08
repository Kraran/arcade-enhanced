// Headless runner: executes the machine without a window, for tests and CI.
//
// usage: headless <rom.zip|dir> [--frames N] [--shot FRAME:out.ppm]... [--play]
//   --play   inserts a coin, starts a game and moves/fires automatically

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
#include <string>
#include <vector>

namespace {

bool write_ppm(const std::string& path, const ae::Machine& m) {
    std::array<uint8_t, ae::Machine::kScreenWidth * ae::Machine::kScreenHeight> px{};
    m.render_mono(px);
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
    std::string wav;
    for (int i = 2; i < argc; ++i) {
        const std::string& a = args[size_t(i)];
        if (a == "--frames" && i + 1 < argc) frames = std::strtoull(args[size_t(++i)].c_str(), nullptr, 10);
        else if (a == "--play") play = true;
        else if (a == "--wav" && i + 1 < argc) wav = args[size_t(++i)];
        else if (a == "--shot" && i + 1 < argc) {
            std::string s = args[size_t(++i)];
            auto colon = s.find(':');
            if (colon != std::string::npos) shots[std::strtoull(s.c_str(), nullptr, 10)] = s.substr(colon + 1);
        }
    }

    ae::RomLoadResult rom = ae::load_invaders_rom(args[1]);
    for (const auto& m : rom.messages) std::printf("rom: %s\n", m.c_str());
    if (!rom.ok) return 1;

    ae::Machine m;
    m.load_rom(rom.program);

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
