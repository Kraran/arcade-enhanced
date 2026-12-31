// Atari Digital Vector Generator. See vector.h.
#include "core/vector.h"

#include <algorithm>
#include <cmath>

namespace ae {

namespace {

// Pulses of the two cascaded 7497 rate multipliers in `fin` clocks, for the
// 12-bit rate `m`: bit 11-b gives one pulse every 2^(b+1) clocks, the first
// at clock 2^b - 1 (they never fire on the same clock).
int pulses(int m, int fin) {
    int n = 0;
    for (int b = 0; b < 12; ++b) {
        if (!(m & (1 << (11 - b)))) continue;
        if (fin >= (1 << b)) n += ((fin - (1 << b)) >> (b + 1)) + 1;
    }
    return n;
}

// A 12-bit counter value as a signed position.
int signed12(int v) { return (v & 0x800) ? (v & 0xFFF) - 0x1000 : (v & 0xFFF); }

// Keeps the part of the segment inside 0..1023 on both axes (Liang-Barsky).
bool clip(double& x0, double& y0, double& x1, double& y1) {
    double t0 = 0.0, t1 = 1.0;
    const double dx = x1 - x0, dy = y1 - y0;
    const double p[4] = {-dx, dx, -dy, dy};
    const double q[4] = {x0, 1023.0 - x0, y0, 1023.0 - y0};
    for (int i = 0; i < 4; ++i) {
        if (p[i] == 0.0) {
            if (q[i] < 0.0) return false;
            continue;
        }
        const double r = q[i] / p[i];
        if (p[i] < 0.0) t0 = std::max(t0, r);
        else t1 = std::min(t1, r);
        if (t0 > t1) return false;
    }
    const double ax = x0 + t0 * dx, ay = y0 + t0 * dy;
    x1 = x0 + t1 * dx;
    y1 = y0 + t1 * dy;
    x0 = ax;
    y0 = ay;
    return true;
}

} // namespace

int Dvg::run(Reader read, const void* ctx, std::vector<VectorLine>& out, std::vector<DvgCall>* calls) {
    auto word = [&](int pc) {
        const uint16_t a = uint16_t((pc & 0xFFF) << 1);
        return uint16_t(read(ctx, a) | read(ctx, uint16_t(a + 1)) << 8);
    };
    int pc = 0, sp = 0;
    int stack[4] = {};
    int x = 0, y = 0, gscale = 0;
    uint32_t origin = 0;
    int clocks = 0;

    auto draw = [&](int dvx, int dvy, int scale, int intensity) {
        const int fin = (2 << (scale & 0xF)) & 0x7FF;
        clocks += 8 * fin;
        const int nx = pulses((dvx << 2) & 0xFFF, fin);
        const int ny = pulses((dvy << 2) & 0xFFF, fin);
        const int x1 = (x + ((dvx & 0x400) ? -nx : nx)) & 0xFFF;
        const int y1 = (y + ((dvy & 0x400) ? -ny : ny)) & 0xFFF;
        if (intensity > 0) {
            double ax = signed12(x), ay = signed12(y), bx = signed12(x1), by = signed12(y1);
            // A counter wrapping around 12 bits jumps far away: nothing drawn.
            if (std::abs(bx - ax) < 2048 && std::abs(by - ay) < 2048 && clip(ax, ay, bx, by))
                out.push_back({float(ax), float(ay), float(bx), float(by), float(intensity) / 15.0f, 0xFFFFFF, origin});
        }
        x = x1;
        y = y1;
    };

    // A display list never needs that many steps: a runaway one stops here.
    for (int guard = 0; guard < 0x4000; ++guard) {
        const uint16_t w0 = word(pc);
        const int op = w0 >> 12;
        switch (op) {
        case 0xA: { // LABS: absolute position, global scale
            const uint16_t w1 = word(pc + 1);
            y = w0 & 0xFFF;
            x = w1 & 0xFFF;
            gscale = w1 >> 12;
            origin = uint32_t(y) << 16 | uint32_t(x);
            pc += 2;
            clocks += 8 * 4;
            break;
        }
        case 0xB: // HALT
            return clocks + 8;
        case 0xC: // JSRL
            sp = (sp + 1) & 3;
            stack[sp] = pc + 1;
            pc = w0 & 0xFFF;
            if (calls) calls->push_back({uint16_t(pc), signed12(x), signed12(y), gscale, out.size(), origin});
            clocks += 8 * 2;
            break;
        case 0xD: // RTSL
            pc = stack[sp];
            sp = (sp - 1) & 3;
            clocks += 8 * 2;
            break;
        case 0xE: // JMPL
            pc = w0 & 0xFFF;
            clocks += 8 * 2;
            break;
        case 0xF: { // SVEC: short vector, two scale bits of its own
            const int dvy = ((w0 >> 8) & 0xF) << 8;
            const int dvx = (w0 & 0xF) << 8;
            const int intensity = (w0 >> 4) & 0xF;
            const int scale = gscale + ((dvy & 0x800) >> 11) + ((dvx & 0x800) ? 4 : 2);
            pc += 1;
            clocks += 8 * 4;
            draw(dvx & 0x7FF, dvy & 0x7FF, scale, intensity);
            break;
        }
        default: { // VCTR (opcode = its scale)
            const uint16_t w1 = word(pc + 1);
            pc += 2;
            clocks += 8 * 4;
            draw(w1 & 0x7FF, w0 & 0x7FF, gscale + op, w1 >> 12);
            break;
        }
        }
        pc &= 0xFFF;
    }
    return clocks;
}

void paint_line(VectorLine& l, uint32_t rgb, const float tint[3]) {
    constexpr float kLum[3] = {0.2126f, 0.7152f, 0.0722f};
    float c[3] = {float(rgb >> 16 & 0xFF) / 255.0f, float(rgb >> 8 & 0xFF) / 255.0f, float(rgb & 0xFF) / 255.0f};
    float top = 0.0f;
    for (int i = 0; i < 3; ++i) {
        c[i] /= std::max(tint[i], 0.2f);
        top = std::max(top, c[i]);
    }
    if (top <= 0.0f) return;
    float lum = 0.0f, white = 0.0f;
    for (int i = 0; i < 3; ++i) {
        c[i] /= top;
        lum += kLum[i] * c[i] * tint[i];
        white += kLum[i] * tint[i];
    }
    l.rgb = uint32_t(std::lround(c[0] * 255.0f)) << 16 | uint32_t(std::lround(c[1] * 255.0f)) << 8 |
            uint32_t(std::lround(c[2] * 255.0f));
    l.intensity *= std::clamp(white / std::max(lum, 1e-3f), 1.0f, 3.0f);
}

} // namespace ae
