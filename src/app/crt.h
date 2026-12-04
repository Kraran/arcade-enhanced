// CRT look for the game picture, built with plain SDL renderer calls:
// scanlines, an RGB phosphor mask, a soft glow and an optional curved
// screen (a distorted mesh). No shader is needed.
#pragma once

#include <SDL3/SDL.h>

namespace ae {

class Crt {
public:
    enum Level { Off = 0, Light = 1, Strong = 2 };

    // Draws `game` (the 224x256 frame, nearest filtering) into `dst`.
    void draw(SDL_Renderer* r, SDL_Texture* game, int game_w, int game_h, const SDL_FRect& dst, Level level,
              bool curved);
    void release();

private:
    bool ensure(SDL_Renderer* r, int game_w, int game_h, int factor);

    SDL_Texture* big_ = nullptr;   // game upscaled by an integer factor, scanlines and mask applied
    SDL_Texture* half_ = nullptr;  // blurred copies for the glow
    SDL_Texture* quarter_ = nullptr;
    SDL_Texture* mask_ = nullptr;  // 3x1 RGB stripes
    SDL_Texture* mask_light_ = nullptr;
    int factor_ = 0, w_ = 0, h_ = 0;
};

} // namespace ae
