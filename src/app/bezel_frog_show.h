// The frog of Frogger's bezel, as the application holds it: what it does is
// worked out with each picture, its looks on threads of their own (11 to 16 ms
// of work), so that the game never waits for it. app_bezel_frog.cpp.
#pragma once

#include "core/bezel_frog.h"

#include <SDL3/SDL.h>

#include <array>
#include <condition_variable>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace ae::app {

struct BezelFrogShow {
    struct Job {
        ae::FrogPose pose;
        float scale = 1, ox = 0, oy = 0; // FrogBody::draw()
        std::array<float, 3> bezel{};
        float grown = 1; // the picture is shown that much larger
    };
    struct Layer {
        SDL_Texture* texture = nullptr;
        SDL_FRect from{}, place{}; // place: on screen
        bool shown = false;
    };

    explicit BezelFrogShow(uint32_t seed);
    ~BezelFrogShow();
    BezelFrogShow(const BezelFrogShow&) = delete;
    BezelFrogShow& operator=(const BezelFrogShow&) = delete;

    // Hands the job over if the last one is done, whose picture then goes into
    // the textures. `now`: waits for this very job (videos).
    void draw(SDL_Renderer* r, const Job& job, bool now);
    // Off the bezel: what is still being drawn is dropped.
    void hide() { body.shown = fly.shown = keep_ = false; }
    // The wet print of a foot, for a frog drawn at this scale.
    SDL_Texture* print(SDL_Renderer* r, int foot, float scale);

    ae::BezelFrog frog;
    double stepped = -1.0; // App::seconds() at the last step
    std::vector<uint32_t> tones; // the bezel's colours, reduced
    std::string tones_of;        // the artwork they come from
    Layer body, fly;

private:
    enum class State { Idle, Asked, Done };
    void work();
    void take(SDL_Renderer* r);

    ae::FrogBody body_;
    ae::FrogBody::Image image_, fly_image_;
    Job job_;
    std::array<SDL_Texture*, 4> prints_{};
    ae::FrogKind prints_kind_ = ae::FrogKind::Green;
    int prints_size_ = 0;
    State state_ = State::Idle;
    bool keep_ = false; // the picture being made is still wanted
    bool stop_ = false;
    std::mutex m_;
    std::condition_variable changed_;
    std::thread thread_;
};

} // namespace ae::app
