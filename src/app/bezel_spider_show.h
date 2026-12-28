// The spider of Spiders' bezel, as the application holds it: what it does is
// worked out with each picture, its looks on a thread of their own (6 to 10 ms
// of work), so that the game never waits for it. app_bezel_spider.cpp.
#pragma once

#include "core/bezel_spider.h"

#include <SDL3/SDL.h>

#include <condition_variable>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace ae::app {

struct BezelSpiderShow {
    struct Job {
        ae::SpiderPose pose;
        float scale = 1, ox = 0, oy = 0; // SpiderBody::draw()
        ae::SpiderBody::Light light;
    };

    explicit BezelSpiderShow(uint32_t seed);
    ~BezelSpiderShow();
    BezelSpiderShow(const BezelSpiderShow&) = delete;
    BezelSpiderShow& operator=(const BezelSpiderShow&) = delete;

    // Hands the job over if the last one is done, whose picture then goes into
    // the texture. `now`: waits for this very job (videos).
    void draw(SDL_Renderer* r, const Job& job, bool now);
    // Off the bezel: what is still being drawn is dropped.
    void hide() { shown = keep_ = false; }

    ae::BezelSpider spider;
    double stepped = -1.0; // App::seconds() at the last step
    bool in_game = false;
    std::vector<uint32_t> tones; // the bezel's colours, reduced
    std::string tones_of;        // the artwork they come from

    SDL_Texture* texture = nullptr;
    SDL_FRect place{}; // on screen
    bool shown = false;

private:
    enum class State { Idle, Asked, Done };
    void work();
    bool take(SDL_Renderer* r);

    ae::SpiderBody body_;
    ae::SpiderBody::Image image_;
    Job job_;
    State state_ = State::Idle;
    bool keep_ = false; // the picture being made is still wanted
    bool stop_ = false;
    std::mutex m_;
    std::condition_variable changed_;
    std::thread thread_;
};

} // namespace ae::app
