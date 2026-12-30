// Draws a MAME-style artwork view (see core/layout.h) around the game
// screen: backdrops, bezels, colour overlays and instruction cards supplied
// by the user. Images are decoded on demand and kept as textures.
#pragma once

#include "core/layout.h"

#include <SDL3/SDL.h>

#include <array>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace ae {

class Artwork {
public:
    // Opens a zip or folder holding a .lay file. False with a reason on error.
    bool open(const std::string& path, std::string& error);
    bool loaded() const { return !lay_.views.empty(); }
    const std::string& path() const { return files_.path(); }
    std::vector<std::string> view_names() const;
    const layout::View* view(const std::string& name) const { return lay_.view(name); }

    struct Options {
        std::string view;
        std::vector<std::string> hidden; // collections not drawn
        int zoom = 2;                    // 0 whole view, 1 fit the screen opening, 2 fit the game itself
        float screen_size = 1.0f;        // game size within the visible screen opening (0.88 = 88 %)
        float margin = 0.0f;             // with zoom: art kept above and below (0.06 = 6 % per side)
        int fill_sides = 0;              // empty space at the sides: 0 left black, 1 blurred art, 2 mirrored edges
        uint32_t port = 0;               // drives element states (inputtag)
        float dim = 1.0f;                // how bright its pictures are, 0 to 1 (not the game, nor the filled sides)
        std::string undimmed;            // the collection `dim` leaves alone
        SDL_FPoint shift{0, 0};          // its pictures moved by this, in view units (not the game): the bezel shakes
        std::function<int(const std::string&)> output; // the board's lamps, by name (-1: none)
    };
    // Draws the view into `region`. `screen` draws the game into a rectangle.
    // Returns false when the view is missing (nothing drawn).
    bool draw(SDL_Renderer* r, const SDL_FRect& region, const Options& o,
              const std::function<void(const SDL_FRect&)>& screen);
    // Where the last view drawn is: view units to pixels, x = origin.x + units * scale.
    struct Placing {
        SDL_FPoint origin{0, 0};
        float scale = 0.0f;
    };
    const Placing& placing() const { return placing_; }
    // Lights a part of the view's picture, as a lamp in it would: the picture
    // drawn there once more, `amount` times, over itself. Black stays black.
    // `part` is in view units. After draw(), with the same options.
    void light(SDL_Renderer* r, const SDL_FRect& region, const Options& o, const layout::Rect& part, float amount, const std::array<float, 3>& color);
    // The same with a light that changes from place to place: `color` gives it
    // at a point in view units, asked on a grid of columns x rows cells.
    void light(SDL_Renderer* r, const SDL_FRect& region, const Options& o, const layout::Rect& part, int columns, int rows,
               const std::function<std::array<float, 3>(float, float)>& color);
    // The view's picture (as for light()) reduced to columns x rows colours,
    // 0xRRGGBB, row by row; empty when it can't be read back.
    std::vector<uint32_t> tones(SDL_Renderer* r, const SDL_FRect& region, const Options& o, const layout::Rect& part, int columns, int rows);
    // The colour the view's multiply overlays lay over the middle of its
    // screen (1, 1, 1 when none): a vector game's colours go through it.
    std::array<float, 3> screen_tint(const Options& o) const;
    void release(); // textures only
    void close();

    // Each picture of the view that holds `part`, set to be added, with that
    // part of it (0..1) and its place on screen. After draw(), as light().
    void each_picture(SDL_Renderer* r, const SDL_FRect& region, const Options& o, const layout::Rect& part,
                      const std::function<void(SDL_Texture*, const SDL_FRect&, const SDL_FRect&)>& draw);

private:
    SDL_Texture* texture(SDL_Renderer* r, const layout::Component& c);
    SDL_Surface* surface(const layout::Component& c); // RGBA, alphafile applied; caller frees
    // The part of the view's screen not hidden by the opaque art drawn over it.
    layout::Rect opening(const layout::View& v, const Options& o);

    ArtworkFiles files_;
    layout::Layout lay_;
    std::map<std::string, SDL_Texture*> textures_; // key: file|alphafile
    std::map<std::string, bool> failed_;
    std::map<std::string, layout::Rect> openings_; // key: view, state, hidden collections
    // The art without the game, drawn once, for the mirrored side extensions.
    SDL_Texture* sides_ = nullptr;
    SDL_Texture* blur1_ = nullptr; // left and right edges, reduced, for the blurred sides
    SDL_Texture* blur2_ = nullptr;
    std::string sides_key_;
    Placing placing_;
    bool draw_view(SDL_Renderer* r, const SDL_FRect& region, const Options& o,
                   const std::function<void(const SDL_FRect&)>* screen, SDL_FRect* drawn);
    void fill_sides(SDL_Renderer* r, const SDL_FRect& region, const Options& o, const SDL_FRect& drawn);
};

} // namespace ae
