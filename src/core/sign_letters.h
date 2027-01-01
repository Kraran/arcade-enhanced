// The letters painted on Frogger's wooden sign (frogger_sign.h), as outlines:
// made from Russo One by tools/sign_letters.py.
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace ae {

struct SignPoint {
    float x, y; // y upwards from the foot of the letters; a capital is 0.7 high
};
struct SignLetter {
    float width = 0.0f; // to the next one; 0: there is no such letter
    std::vector<std::vector<SignPoint>> rings; // non-zero winding
};
SignLetter sign_letter(char32_t c);

} // namespace ae
