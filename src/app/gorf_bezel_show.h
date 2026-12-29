// What brings a supplied 21:9 bezel to life, as the application holds it: its
// pictures, read in the background, and the light on its reliefs. Then
// Gorf's: its dashboard at work (core/gorf_panel.h). app_gorf_bezel.cpp.
#pragma once

#include "core/bezel_light.h"
#include "core/gorf_panel.h"

#include <SDL3/SDL.h>

#include <array>
#include <atomic>
#include <filesystem>
#include <functional>
#include <string>
#include <thread>
#include <vector>

namespace ae::app {

// Pictures of a folder, read on a thread of their own.
class BezelPictures {
public:
    BezelPictures(const std::filesystem::path& folder, std::vector<std::string> files);
    ~BezelPictures();
    BezelPictures(const BezelPictures&) = delete;
    BezelPictures& operator=(const BezelPictures&) = delete;
    // A picture's texture at a time goes to the graphics card. True: all
    // there. Never when a file is missing.
    bool ready(SDL_Renderer* r);
    SDL_Texture* at(size_t i) const { return textures_[i]; }

private:
    enum State { Reading, Read, Broken };
    std::vector<SDL_Surface*> read_;
    std::vector<SDL_Texture*> textures_;
    std::atomic<int> state_{Reading};
    std::atomic<bool> stop_{false};
    std::thread thread_;
};

// Adds pictures of a bezel's reliefs, each lit from a side, over the bezel:
// `all` is where it is drawn, its size in its own units, `glass` its opening
// (nothing is added in its middle).
class BezelShine {
public:
    static constexpr int kColumns = 44, kRows = 19, kAcross = kColumns + 1;
    // The light at each knot of a mesh, asked for by place in the bezel's units.
    BezelShine(float width, float height, const SDL_FRect& glass, const std::function<ae::BezelLight(float x, float y)>& at);
    void draw(SDL_Renderer* r, const SDL_FRect& all, SDL_Texture* t, ae::BezelLight::Rgb ae::BezelLight::*from) const;

private:
    float width_, height_;
    SDL_FRect glass_;
    std::array<ae::BezelLight, size_t(kAcross * (kRows + 1))> lit_;
};

struct GorfBezelShow {
    enum Picture { Side, Below, Above, Lit };
    explicit GorfBezelShow(const std::filesystem::path& folder)
        : pictures(folder, {"tableau-cote.png", "tableau-bas.png", "tableau-haut.png", "tableau-allume.png"}) {}
    BezelPictures pictures;
};

} // namespace ae::app
