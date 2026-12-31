// A game's own demo (its attract mode) for the game selection screen: a
// separate board, loaded and run on a thread of its own. The screen only
// picks up finished pictures, so neither the ROM's loading, nor its boot, nor
// the emulation ever holds the display back. The board of the game being
// played is not touched, nothing is saved, and there is no sound.
#pragma once

#include "core/board.h"
#include "core/games.h"

#include <array>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace ae {

class VectorRenderer;

class AttractDemo {
public:
    struct Request {
        const GameEntry* game = nullptr;
        std::string rom;                  // the player's ROM set
        int language = 0;                 // of the game's texts
        bool own_texts = false;           // the program's, whatever their language
        std::vector<uint32_t> colour_map; // Space Invaders: a colour per pixel of its picture
        int vector_height = 480;          // vector games are drawn at this height
        float vector_glow = 0.35f;
        bool vector_colors = true;
        bool varied_rocks = true;         // Asteroids Deluxe
        std::string start1, start2;       // the keys shown by the games that name them
    };
    // The picture seen from afar, for a soft light around it.
    static constexpr int kGlow = 16;
    struct Frame {
        int w = 0, h = 0;
        std::vector<uint32_t> pixels;                // XRGB8888, upright
        std::array<uint32_t, kGlow * kGlow> glow{};
    };

    // `on_thread`: called once on the new thread (its priority...).
    explicit AttractDemo(std::function<void()> on_thread = {});
    ~AttractDemo();
    AttractDemo(const AttractDemo&) = delete;
    AttractDemo& operator=(const AttractDemo&) = delete;

    // Both return at once: the thread drops the demo it was running.
    void start(Request r);
    void stop();
    // The next picture, swapped with `f` (whose memory is used again). False
    // when none is ready. The thread keeps a few pictures ahead and then
    // sleeps: the demo runs at the pace of these calls.
    bool take(Frame& f);
    // No demo for this ROM: it does not load.
    bool failed() const { return failed_; }

private:
    static constexpr size_t kAhead = 3;
    void run();
    bool load(const Request& r, unsigned job); // false: dropped, or a bad ROM
    void find_action(unsigned job);
    void draw(const Request& r, Frame& f);
    bool dropped(unsigned job) const { return job_ != job; }

    std::function<void()> on_thread_;
    std::mutex m_;
    std::condition_variable wake_;
    Request request_;
    std::vector<Frame> ready_, spare_;
    std::atomic<unsigned> job_{0};
    std::atomic<bool> failed_{false};
    bool quit_ = false;

    // The thread's own.
    std::unique_ptr<Board> board_;
    std::unique_ptr<VectorRenderer> lines_;
    std::array<float, size_t(kGlow) * kGlow * 3> light_{};
    bool light_set_ = false;

    std::thread thread_; // last: started once the rest is ready
};

} // namespace ae
