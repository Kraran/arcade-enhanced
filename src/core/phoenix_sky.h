// A painted sky for Phoenix: a tall picture of the space the game scrolls
// through in waves 1 and 2 (its stars, planets, comets, galaxies and
// nebulae, as they come one after the other), drawn in high definition and
// shown in place of the game's own background, scrolled with it.
//
// The game's background is a 256-line layer that loops, scrolled down one
// line at a time; as it goes, the game draws the next stars and objects in
// it, so the sky is one long strip. Its place (Phoenix::sky_rows): the lines
// scrolled since the background was last put back (a jump of the scroll).
// The picture is that strip, oldest line at the bottom, as it passed the
// screen's line 128: line z of the strip (0 at the bottom) is on the screen
// at y = 128 + rows - z - 1 (one line further down at each step).
//
// Below the picture's first line (the lower half of the screen as a wave
// begins) the picture is mirrored; past its last line it loops back to line
// kLoopFrom, its top kSeam lines fading into the ones above that line.
#pragma once

#include <cstdint>
#include <vector>

namespace ae {

class PhoenixSky {
public:
    static constexpr int kWidth = 208;   // the game's picture, game pixels
    static constexpr int kLines = 256;   // the screen's height
    static constexpr int kMiddle = 128;  // the screen line the strip was taken at
    static constexpr int kPreroll = 128; // mirrored lines under the first one
    static constexpr int kLoopFrom = 256, kSeam = 128;

    // From a picture kWidth * s pixels wide (s whole, 1 or more), 4 bytes a
    // pixel in any order of channels, its first line at the top; brought
    // to `scale` pixels per game pixel (0: kept) by averaging. False if the
    // size does not fit (or the strip is too short to loop).
    bool build(const uint32_t* pixels, int w, int h, int scale = 0);
    void release() { *this = PhoenixSky{}; }
    bool ready() const { return length_ > 0; }

    int scale() const { return scale_; }
    int length() const { return length_; }   // the strip's lines (game pixels)
    int rows() const { return (length_ + kPreroll) * scale_; } // the built picture's lines
    int width() const { return kWidth * scale_; }
    const std::vector<uint32_t>& pixels() const { return pixels_; }

    // What the screen shows with the strip scrolled `rows` lines (fractions
    // for the glide between steps): pieces of the built picture (its line,
    // counted in game pixels from its top) and where they go (screen line),
    // top to bottom, kLines in all.
    struct Span {
        double src, lines, dst;
    };
    static std::vector<Span> spans(double rows, int length);

    // Overlays are premultiplied ARGB before area filtering. Both must
    // be installed before switching away from single-picture scrolling.
    enum class Layer { Stars, Foreground };
    bool install(Layer layer, const PhoenixSky& source, uint32_t seed = 0);
    bool parallax() const { return !stars_.offsets.empty() && !front_.offsets.empty(); }
    void paint(uint32_t* dst, const uint8_t* mask, double position, double frame = 0) const {
        paint_rows(dst, mask, position, frame, 0, kLines * scale_);
    }
    // Full-frame buffers; only [first,last) is touched.
    void paint_rows(uint32_t* dst, const uint8_t* mask, double position, double frame, int first, int last) const;

private:
    struct Overlay {
        struct Sample { int x; uint32_t a, b; uint8_t pulse = 0; };
        std::vector<std::size_t> offsets;
        std::vector<Sample> samples;
        void blend(uint32_t* line, int row, uint32_t fraction, const uint32_t* pulses = nullptr) const;
    };
    Overlay stars_, front_;
    struct Comet {
        static constexpr int side = 84;
        std::vector<uint32_t> sprite;
        uint32_t seed = 0;
        struct Flight {
            double x = 0, y = 0, cosine = 0, sine = 0;
            int direction = 0;
        };
        struct Centre { int x, y; };
        static constexpr Centre centres[] = {{688, 132}, {288, 6788}, {224, 10372}};
        Flight flight(double position, int length) const;
        void blend(uint32_t* line, int y, const Flight& flight) const;
    } comet_;
    int scale_ = 0, length_ = 0;
    std::vector<uint32_t> pixels_;
};

} // namespace ae
