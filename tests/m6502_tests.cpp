// Runs Klaus Dormann's 6502 functional test against the 6502 core: every
// documented instruction, addressing mode and flag, decimal mode included.
// The test binary is not part of this repository (GPL, free to download
// from github.com/Klaus2m5/6502_65C02_functional_tests, bin_files/):
// pass the directory that holds 6502_functional_test.bin.
//
// usage: ae_m6502_tests <dir>

#include "../src/core/m6502.h"
#include "../src/core/path_utf8.h"

#include <chrono>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace {

// The program traps in a "JMP *" loop: at this address when every test passed
// (the default build of the binary, code at 0400).
constexpr uint16_t kSuccess = 0x3469;

bool run_functional(const std::string& path) {
    std::ifstream f(ae::path_from_utf8(path), std::ios::binary);
    if (!f) {
        std::printf("[SKIP] 6502_functional_test.bin not found\n");
        return true;
    }
    std::vector<uint8_t> mem((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    if (mem.size() != 0x10000) {
        std::printf("[FAIL] 6502_functional_test.bin: %zu bytes, 65536 expected\n", mem.size());
        return false;
    }
    ae::M6502 cpu(ae::M6502::Bus{
        [&](uint16_t a) { return mem[a]; },
        [&](uint16_t a, uint8_t v) { mem[a] = v; },
    });
    cpu.reset();
    cpu.pc = 0x0400;
    const auto t0 = std::chrono::steady_clock::now();
    uint16_t last = 0xFFFF;
    for (;;) {
        const uint16_t at = cpu.pc;
        cpu.step();
        if (cpu.pc == at && at == last) break; // a trap: JMP * or a branch to itself
        last = at;
        if (cpu.cycles > 200'000'000ULL) break;
    }
    const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    const bool ok = cpu.pc == kSuccess;
    std::printf("[%s] 6502_functional_test  trap at %04X (test %02X), %llu cycles, %.1f s\n", ok ? " OK " : "FAIL",
                cpu.pc, mem[0x0200], (unsigned long long)cpu.cycles, secs);
    return ok;
}

// Cycle counts the Atari games depend on for their timing (page crossing,
// taken branches), checked one by one.
bool run_timing() {
    std::vector<uint8_t> mem(0x10000, 0);
    ae::M6502 cpu(ae::M6502::Bus{
        [&](uint16_t a) { return mem[a]; },
        [&](uint16_t a, uint8_t v) { mem[a] = v; },
    });
    struct Case {
        std::vector<uint8_t> code;
        uint8_t x, y;
        int cycles;
        const char* what;
    };
    const Case cases[] = {
        {{0xBD, 0x00, 0x20}, 0x10, 0, 4, "LDA abs,X same page"},
        {{0xBD, 0xF8, 0x20}, 0x10, 0, 5, "LDA abs,X page crossed"},
        {{0x9D, 0x00, 0x20}, 0x10, 0, 5, "STA abs,X"},
        {{0xB1, 0x80}, 0, 0x10, 5, "LDA (zp),Y same page"},
        {{0xB1, 0x82}, 0, 0x10, 6, "LDA (zp),Y page crossed"},
        {{0x91, 0x82}, 0, 0x10, 6, "STA (zp),Y"},
        {{0xFE, 0x00, 0x20}, 0x10, 0, 7, "INC abs,X"},
        {{0xD0, 0x02}, 0, 0, 3, "BNE taken"},
        {{0xF0, 0x02}, 0, 0, 2, "BEQ not taken"},
        {{0xD0, 0x7F}, 0, 0, 4, "BNE taken to another page"},
    };
    bool ok = true;
    for (const Case& c : cases) {
        std::fill(mem.begin(), mem.end(), 0);
        mem[0x80] = 0x00; mem[0x81] = 0x30; // (80) = 3000
        mem[0x82] = 0xF8; mem[0x83] = 0x30; // (82) = 30F8
        std::memcpy(&mem[0x0290], c.code.data(), c.code.size());
        cpu.pc = 0x0290;
        cpu.x = c.x;
        cpu.y = c.y;
        cpu.p = 0x24; // Z clear
        const int n = cpu.step();
        if (n != c.cycles) {
            std::printf("[FAIL] %s: %d cycles, %d expected\n", c.what, n, c.cycles);
            ok = false;
        }
    }
    std::printf("[%s] cycle counts (%zu cases)\n", ok ? " OK " : "FAIL", std::size(cases));
    return ok;
}

} // namespace

int main(int argc, char** argv) {
    const std::vector<std::string> args = ae::command_line_utf8(argc, argv); // UTF-8, see core/path_utf8.h
    bool ok = run_timing();
    if (args.size() >= 2) ok = run_functional(args[1] + "/6502_functional_test.bin") && ok;
    return ok ? 0 : 1;
}
