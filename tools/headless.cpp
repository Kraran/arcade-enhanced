// Headless runner: executes the machine without a window, for tests and CI.
//
// usage: headless <rom.zip|dir> [--frames N] [--shot FRAME:out.ppm]... [--play]
//   --play   inserts a coin, starts a game and moves/fires automatically

#include "../src/core/machine.h"
#include "../src/core/rom.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>

namespace {

bool write_ppm(const std::string& path, const ae::Machine& m) {
    std::array<uint8_t, ae::Machine::kScreenWidth * ae::Machine::kScreenHeight> px{};
    m.render_mono(px);
    FILE* f = std::fopen(path.c_str(), "wb");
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
    if (argc < 2) {
        std::fprintf(stderr, "usage: %s <rom.zip|dir> [--frames N] [--shot FRAME:out.ppm]... [--play]\n", argv[0]);
        return 2;
    }
    uint64_t frames = 600;
    bool play = false;
    std::map<uint64_t, std::string> shots;
    for (int i = 2; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--frames" && i + 1 < argc) frames = std::strtoull(argv[++i], nullptr, 10);
        else if (a == "--play") play = true;
        else if (a == "--shot" && i + 1 < argc) {
            std::string s = argv[++i];
            auto colon = s.find(':');
            if (colon != std::string::npos) shots[std::strtoull(s.c_str(), nullptr, 10)] = s.substr(colon + 1);
        }
    }

    ae::RomLoadResult rom = ae::load_invaders_rom(argv[1]);
    for (const auto& m : rom.messages) std::printf("rom: %s\n", m.c_str());
    if (!rom.ok) return 1;

    ae::Machine m;
    m.load_rom(rom.program);

    auto t0 = std::chrono::steady_clock::now();
    for (uint64_t f = 1; f <= frames; ++f) {
        if (play) scripted_inputs(f, m.inputs);
        m.run_frame();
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
    return 0;
}
