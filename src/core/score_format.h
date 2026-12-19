// Scores as the interface shows them: digits grouped by thousands.
#pragma once

#include <string>

namespace ae {

// The thousands separator: a no-break space (U+00A0). Every embedded font
// has it (none has the narrow U+202F, only one the thin U+2009), and it
// never lets a score wrap between two groups.
inline constexpr const char* kThousandsSeparator = "\xC2\xA0";

// v with at least min_digits digits (zeros in front), its digits grouped by
// three from the right once it reaches 1000: 50 -> "0050", 12345 -> "12 345".
inline std::string format_score(long long v, int min_digits = 1) {
    const bool negative = v < 0;
    unsigned long long u = negative ? 0ull - static_cast<unsigned long long>(v) : static_cast<unsigned long long>(v);
    std::string digits = std::to_string(u);
    if (int(digits.size()) < min_digits) digits.insert(0, size_t(min_digits) - digits.size(), '0');
    std::string out;
    if (u >= 1000) {
        const size_t n = digits.size();
        for (size_t i = 0; i < n; ++i) {
            if (i > 0 && (n - i) % 3 == 0) out += kThousandsSeparator;
            out += digits[i];
        }
    } else {
        out = digits;
    }
    return negative ? "-" + out : out;
}

} // namespace ae
