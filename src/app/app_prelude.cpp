#include "app_prelude.h"

#include "../core/atomic_file.h"
#include "../core/path_utf8.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>

namespace ae::app {


CmdLine parse_cmdline(int argc, char** argv) {
    CmdLine o;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        auto value = [&](const char* key) -> const char* {
            size_t n = std::strlen(key);
            return a.compare(0, n, key) == 0 ? a.c_str() + n : nullptr;
        };
        if (const char* v = value("--sync=")) o.exact_sync = std::string(v) == "exact";
        else if (const char* d = value("--frame-delay=")) o.frame_delay_ms = std::clamp(std::atoi(d), 0, 12);
        else if (const char* vol = value("--volume=")) o.volume = std::clamp(std::atoi(vol), 0, 100);
        else if (a == "--mono") o.mono = true;
        else if (a == "--fullscreen") o.fullscreen = true;
        else if (a == "--no-vsync") o.vsync = false;
        else if (const char* mo = value("--motion=")) o.motion = std::string(mo) != "off";
        else if (a == "--perf-log") o.perf_log = true;
        else if (const char* f = value("--shot=")) o.shot = f;
        else if (const char* t = value("--shot-after=")) o.shot_after = std::atof(t);
        else if (const char* ls = value("--load-state=")) o.load_state = ls;
        else if (a.rfind("--", 0) == 0) o.unknown.push_back(a);
        else if (o.rom.empty()) o.rom = a;
        else o.unknown.push_back(a); // a second ROM
    }
    return o;
}

uint32_t band_color(int x, int y) {
    const uint32_t white = 0xFFFFFF, red = 0xFF3030, green = 0x30FF50;
    if (y >= 32 && y < 64) return red;
    if (y >= 184 && y < 240) return green;
    if (y >= 240 && x >= 16 && x < 134) return green;
    return white;
}

uint32_t rgb(float r, float g, float b) {
    auto c = [](float v) { return uint32_t(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f); };
    return (c(r) << 16) | (c(g) << 8) | c(b);
}

// Hue 0..1 to a bright colour.
uint32_t hue_color(float h) {
    h = h - std::floor(h);
    float r = std::fabs(h * 6 - 3) - 1, g = 2 - std::fabs(h * 6 - 2), b = 2 - std::fabs(h * 6 - 4);
    auto lift = [](float v) { return 0.35f + 0.65f * std::clamp(v, 0.0f, 1.0f); };
    return rgb(lift(r), lift(g), lift(b));
}

// Colour of a lit pixel at (x, y) of the 224x256 picture.
uint32_t palette_color(int palette, int x, int y) {
    const float t = float(y) / float(H - 1);
    switch (palette) {
    case 1: return 0xFFFFFF;
    case kPaletteUnderOverlay: return y == kGroundLine ? 0x30FF50 : 0xFFFFFF;
    case 2: return 0x40FF70; // green phosphor
    case 3: return 0xFFB43C; // amber phosphor
    case 4: return hue_color(0.83f - 0.83f * t); // rainbow, magenta at the top to red at the bottom
    case 5: return rgb(0.25f + 0.75f * t, 0.95f - 0.6f * t, 1.0f); // neon, cyan to magenta
    default: return band_color(x, y);
    }
}

// Paths held in a std::string are UTF-8 (SDL's convention, and ours: see
// core/path_utf8.h). Never p.string() or fs::path(std::string) directly: on
// Windows they go through the ANSI code page.
std::string path_str(const fs::path& p) { return ae::path_to_utf8(p); }
fs::path path_of(const std::string& utf8) { return ae::path_from_utf8(utf8); }

std::optional<std::vector<uint8_t>> read_file(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    if (!f) return std::nullopt;
    return std::vector<uint8_t>((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

// Atomic (core/atomic_file.h): a crash in the middle keeps the previous file.
bool write_file(const fs::path& p, const std::vector<uint8_t>& data) {
    return ae::write_file_atomic(p, data.data(), data.size());
}

} // namespace ae::app
