// What brings Satan's Hollow's 21:9 bezel to life, as the application holds
// it: its pictures, read in the background, and its flames, drawn on a thread
// of their own so that the game never waits for them. app_shollow_bezel.cpp.
#pragma once

#include "core/shollow_bezel.h"
#include "core/shollow_flames.h"

#include <SDL3/SDL.h>

#include <array>
#include <condition_variable>
#include <filesystem>
#include <mutex>
#include <thread>
#include <vector>

namespace ae::app {

class ShollowBezelShow {
public:
    explicit ShollowBezelShow(std::filesystem::path folder);
    ~ShollowBezelShow();
    ShollowBezelShow(const ShollowBezelShow&) = delete;
    ShollowBezelShow& operator=(const ShollowBezelShow&) = delete;

    // The corners without their drawn flames, and the reliefs lit from the
    // side, from below and from above.
    enum Picture { Corners, Side, Below, Above, kPictures };
    static constexpr float kWidth = 7768.0f, kHeight = 3329.0f; // the bezel, in its units
    static constexpr float kCornerWide = 1884.0f, kCornerTop = 2597.0f;

    struct Job {
        double t = -1.0;
        float scale = 0.0f, heat = 0.0f;
        bool operator==(const Job&) const = default;
    };
    // Hands the flames over if the last ones are done, which then go into
    // their texture. `now`: waits for these very ones (videos).
    void burn(SDL_Renderer* r, const Job& job, bool now);
    // A picture's texture at a time goes to the graphics card. True: all there.
    bool ready(SDL_Renderer* r);

    std::array<SDL_Texture*, size_t(kPictures)> pictures{};
    SDL_Texture* flames = nullptr;
    int flames_w = 0, flames_h = 0;
    ae::ShollowGlow glow;

private:
    enum class State { Reading, Idle, Asked, Done };
    void work(const std::filesystem::path& folder);
    void take(SDL_Renderer* r);

    std::array<SDL_Surface*, size_t(kPictures)> read_{};
    bool broken_ = false; // a file is missing: the bezel stays as it is
    ae::ShollowFlames body_;
    std::vector<uint32_t> image_;
    int w_ = 0, h_ = 0;
    Job job_, shown_;
    State state_ = State::Reading;
    bool stop_ = false;
    std::mutex m_;
    std::condition_variable changed_;
    std::thread thread_;
};

} // namespace ae::app
