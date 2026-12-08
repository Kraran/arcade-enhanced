// Runs Frank Cringle's Z80 instruction exercisers as CP/M programs against
// the Z80 core: zexdoc checks the documented flags, zexall every flag bit.
// The programs are not part of this repository (GPL, free to download):
// pass the directory that holds zexdoc.com and zexall.com.
//
// usage: ae_z80_tests <dir> [--quick]   (--quick: zexdoc only)

#include "../src/core/path_utf8.h"
#include "../src/core/z80.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace {

bool run(const std::string& path, const char* name) {
    std::ifstream f(ae::path_from_utf8(path), std::ios::binary);
    if (!f) {
        std::printf("[SKIP] %s not found\n", name);
        return true;
    }
    std::vector<uint8_t> prog((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    std::vector<uint8_t> mem(0x10000, 0);
    std::memcpy(&mem[0x100], prog.data(), std::min<size_t>(prog.size(), 0xFD00));
    mem[0x0000] = 0xD3; mem[0x0001] = 0x00;                     // OUT (0),A: warm boot, the program is over
    mem[0x0005] = 0xC3; mem[0x0006] = 0x00; mem[0x0007] = 0xFE; // JP 0xFE00 (the word at 6 is the top of memory)
    mem[0xFE00] = 0xD3; mem[0xFE01] = 0x01; mem[0xFE02] = 0xC9; // OUT (1),A ; RET: a BDOS call

    std::string output;
    bool done = false;
    ae::Z80* cpu_ptr = nullptr;
    ae::Z80 cpu(ae::Z80::Bus{
        [&](uint16_t a) { return mem[a]; },
        [&](uint16_t a, uint8_t v) { mem[a] = v; },
        [&](uint16_t) { return uint8_t(0xFF); },
        [&](uint16_t port, uint8_t) {
            if ((port & 0xFF) == 0) {
                done = true;
                return;
            }
            const ae::Z80& c = *cpu_ptr;
            std::string text;
            if (c.c == 9)
                for (uint16_t a = c.de(); mem[a] != '$'; ++a) text += char(mem[a]);
            else if (c.c == 2)
                text += char(c.e);
            output += text;
            std::fputs(text.c_str(), stdout);
            std::fflush(stdout);
        },
    });
    cpu_ptr = &cpu;
    cpu.reset();
    cpu.pc = 0x100;
    const auto t0 = std::chrono::steady_clock::now();
    while (!done) cpu.step();
    const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    const bool ok = output.find("Tests complete") != std::string::npos && output.find("ERROR") == std::string::npos;
    std::printf("\n[%s] %s  %llu T-states, %.1f s\n", ok ? " OK " : "FAIL", name, (unsigned long long)cpu.cycles, secs);
    return ok;
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: %s <dir with zexdoc.com and zexall.com> [--quick]\n", argv[0]);
        return 2;
    }
    const std::vector<std::string> args = ae::command_line_utf8(argc, argv); // UTF-8, see core/path_utf8.h
    if (args.size() < 2) return 2;
    const std::string dir = args[1];
    const bool quick = args.size() > 2 && args[2] == "--quick";
    bool ok = run(dir + "/zexdoc.com", "zexdoc.com");
    if (!quick) ok = run(dir + "/zexall.com", "zexall.com") && ok;
    return ok ? 0 : 1;
}
