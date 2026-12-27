// Moon Cresta: the shadow the supplied 21:9 bezel casts on its screen, so the
// screen sits back from the cockpit's frame. The glass behind the game is a
// night blue (a shadow cannot show on black), darker under the frame's top and
// left sides: the light comes from above, on the right. The app adds it
// to the game's picture, which keeps its shapes and its brightness.
#pragma once

#include <cstdint>
#include <vector>

namespace ae {

class ScreenShade {
public:
    // The bezel picture's opening (Moon_Cresta_21:9), in the bezel's pixels,
    // a little of it under the frame's inner edge.
    static constexpr float kX = 801.0f, kY = 371.0f, kWidth = 525.0f, kHeight = 516.0f;
    // The glass's colour in full light.
    static constexpr int kRed = 25, kGreen = 35, kBlue = 78;

    // The glass, w x h pixels over the whole opening: opaque ARGB.
    static std::vector<uint32_t> render(int w, int h);
};

} // namespace ae
