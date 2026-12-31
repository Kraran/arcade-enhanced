// The colours of the boards of Galaxian's family.
#pragma once

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace ae {

// Colour of a palette PROM byte: three resistor weighted bits for red and
// green (1 k, 470, 220 ohms), two for blue (470, 220), scaled so that all
// bits give full brightness.
inline uint32_t prom_colour(uint8_t v) {
    constexpr std::array<double, 3> kWeights = {1.0 / 1000, 1.0 / 470, 1.0 / 220};
    auto level = [&](int bits, size_t first) {
        double sum = 0, total = 0;
        for (size_t k = first; k < kWeights.size(); ++k, bits >>= 1) {
            total += kWeights[k];
            if (bits & 1) sum += kWeights[k];
        }
        return uint32_t(std::lround(255.0 * sum / total));
    };
    return level(v, 0) << 16 | level(v >> 3, 0) << 8 | level(v >> 6, 1);
}

} // namespace ae
