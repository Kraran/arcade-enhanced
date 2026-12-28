// CRT look for the game picture, built with plain SDL renderer calls:
// scanlines, an RGB phosphor mask, a soft glow and an optional curved
// screen (a distorted mesh). No shader is needed.
#pragma once

#include <SDL3/SDL.h>

#include <vector>

namespace ae {

// Each effect has its own strength, 0 (off) to 10.
struct CrtParams {
    int scanlines = 5;
    int mask = 4;     // phosphor stripes
    int glow = 4;     // halo
    int curve = 3;    // curved screen
    int vignette = 4; // darker edges
    bool additive = false; // add the picture over what is already drawn (a background)
    int factor = 0;        // working copy at this multiple of the picture; 0: 3 to 8, from the screen
    int fineness = 1;      // picture lines to a line of the tube
};

class Crt {
public:
    // Draws `game` (the 224x256 frame, nearest filtering) into `dst`.
    void draw(SDL_Renderer* r, SDL_Texture* game, int game_w, int game_h, const SDL_FRect& dst,
              const CrtParams& p);
    // What leaves the picture (premultiplied, k times larger than the game's
    // pixels, `margin` game pixels wider on each side), drawn round the picture
    // draw() has just drawn, with the same look: its lines, its stripes and its
    // glow go on, bent with it. Only `box` of `spill` is meant, in its pixels.
    // False when nothing could be drawn.
    bool draw_around(SDL_Renderer* r, SDL_Texture* spill, const SDL_Rect& box, int margin, int k, const SDL_FRect& dst,
                     float bright, const CrtParams& p);
    void release();

private:
    bool ensure(SDL_Renderer* r, int game_w, int game_h, int factor, int one);

    SDL_Texture* big_ = nullptr;   // game upscaled by an integer factor, scanlines and mask applied
    SDL_Texture* half_ = nullptr;  // blurred copies for the glow
    SDL_Texture* quarter_ = nullptr;
    SDL_Texture* mask_ = nullptr;  // RGB stripes, one column each, repeated over a tile
    SDL_Texture* around_ = nullptr;       // the same three for what leaves the picture
    SDL_Texture* hide_ = nullptr;         // how much it hides what is under
    SDL_Texture* around_half_ = nullptr;
    SDL_Texture* around_quarter_ = nullptr;
    int around_margin_ = 0, around_k_ = 0;
    int mask_level_ = -1;
    int factor_ = 0, w_ = 0, h_ = 0, one_ = 1;

    // Kept from one draw to the next: the scanlines and the curved mesh only
    // change with their inputs.
    std::vector<SDL_FRect> lines_;
    int lines_h_ = 0, lines_w_ = 0, lines_factor_ = 0;
    float lines_dark_ = 0.0f;
    std::vector<SDL_Vertex> mesh_;
    std::vector<int> mesh_idx_;
    SDL_FRect mesh_dst_{};
    float mesh_c_ = -1.0f;
};

} // namespace ae
