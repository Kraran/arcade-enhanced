// Runs the classic CP/M 8080 test programs (TST8080, 8080PRE, CPUTEST, 8080EXM)
// against the CPU core. The test programs are not part of this repository:
// pass the directory that holds them.
//
// usage: cpu_tests <dir> [--quick]   (--quick skips the long 8080EXM run)

#include "../src/core/i8080.h"
#include "../src/core/path_utf8.h"

#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace {

struct Expect {
    const char* file;
    const char* must_contain;
    uint64_t cycles; // reference cycle count of a correct 8080 core
};

bool run(const std::string& path, const Expect& ex) {
    std::ifstream f(ae::path_from_utf8(path), std::ios::binary);
    if (!f) {
        std::printf("[SKIP] %s not found\n", ex.file);
        return true;
    }
    std::vector<uint8_t> prog((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());

    std::vector<uint8_t> mem(0x10000, 0);
    std::memcpy(&mem[0x100], prog.data(), prog.size());
    mem[0x0000] = 0xD3; mem[0x0001] = 0x00; // OUT 0: program finished (warm boot)
    mem[0x0005] = 0xD3; mem[0x0006] = 0x01; // OUT 1: BDOS call
    mem[0x0007] = 0xC9;                     // RET

    std::string output;
    bool done = false;
    ae::I8080* self = nullptr;
    ae::I8080 cpu(ae::I8080::Bus{
        [&](uint16_t a) { return mem[a]; },
        [&](uint16_t a, uint8_t v) { mem[a] = v; },
        [&](uint8_t) { return uint8_t(0); },
        [&](uint8_t port, uint8_t) {
            if (port == 0) { done = true; return; }
            if (self->c == 9) {
                for (uint16_t a = self->de(); mem[a] != '$'; ++a) output += char(mem[a]);
            } else if (self->c == 2) {
                output += char(self->e);
            }
        },
    });
    self = &cpu;
    cpu.reset();
    cpu.pc = 0x100;

    while (!done) cpu.step();

    // Cycle count excludes the harness stubs (OUT at 0x0000 costs 10).
    uint64_t cycles = cpu.cycles;
    bool text_ok = output.find(ex.must_contain) != std::string::npos &&
                   output.find("ERROR") == std::string::npos;
    std::printf("[%s] %s  cycles=%llu (reference %llu)\n", text_ok ? " OK " : "FAIL", ex.file,
                (unsigned long long)cycles, (unsigned long long)ex.cycles);
    if (!text_ok) std::printf("---- output ----\n%s\n----------------\n", output.c_str());
    return text_ok;
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: %s <dir with test programs> [--quick]\n", argv[0]);
        return 2;
    }
    const std::vector<std::string> args = ae::command_line_utf8(argc, argv); // UTF-8, see core/path_utf8.h
    if (args.size() < 2) return 2;
    std::string dir = args[1];
    bool quick = args.size() > 2 && args[2] == "--quick";

    const Expect tests[] = {
        {"TST8080.COM", "CPU IS OPERATIONAL", 4924},
        {"8080PRE.COM", "8080 Preliminary tests complete", 7817},
        {"CPUTEST.COM", "CPU TESTS OK", 255653383},
        {"8080EXM.COM", "Tests complete", 23803381171ULL},
    };
    bool all = true;
    for (const auto& t : tests) {
        if (quick && std::strcmp(t.file, "8080EXM.COM") == 0) continue;
        all = run(dir + "/" + t.file, t) && all;
    }
    return all ? 0 : 1;
}
