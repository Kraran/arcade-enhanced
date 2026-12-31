// The game selection screen's demos. See attract_demo.h.
#include "core/attract_demo.h"

#include "core/astdelux.h"
#include "core/dkong.h"
#include "core/frogger.h"
#include "core/gorf.h"
#include "core/scramble.h"
#include "core/shollow.h"
#include "core/spiders.h"
#include "core/game_text.h"
#include "core/launcher.h"
#include "core/llander.h"
#include "core/machine.h"
#include "core/phoenix.h"
#include "core/vector_render.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <utility>

namespace ae {

namespace {

// Something to look at: the first seconds after power on are often black.
bool lit(const Board& b, std::vector<uint32_t>& scratch) {
    if (const VectorList* v = b.vectors()) return v->size() >= 8;
    scratch.resize(size_t(b.info().width) * size_t(b.info().height));
    b.render_rgb(scratch.data());
    const auto n = std::count_if(scratch.begin(), scratch.end(), [](uint32_t c) { return (c & 0xFFFFFF) != 0; });
    return size_t(n) > scratch.size() / 200;
}

} // namespace

AttractDemo::AttractDemo(std::function<void()> on_thread)
    : on_thread_(std::move(on_thread)), thread_([this] { run(); }) {}

AttractDemo::~AttractDemo() {
    {
        std::lock_guard<std::mutex> lock(m_);
        quit_ = true;
        ++job_;
    }
    wake_.notify_all();
    thread_.join();
}

void AttractDemo::start(Request r) {
    {
        std::lock_guard<std::mutex> lock(m_);
        request_ = std::move(r);
        while (!ready_.empty()) {
            spare_.push_back(std::move(ready_.back()));
            ready_.pop_back();
        }
        failed_ = false;
        ++job_;
    }
    wake_.notify_all();
}

void AttractDemo::stop() { start({}); }

bool AttractDemo::take(Frame& f) {
    {
        std::lock_guard<std::mutex> lock(m_);
        if (ready_.empty()) return false;
        std::swap(f, ready_.front());
        spare_.push_back(std::move(ready_.front()));
        ready_.erase(ready_.begin());
    }
    wake_.notify_all();
    return true;
}

void AttractDemo::run() {
    if (on_thread_) on_thread_();
    Request r;
    unsigned job = 0;
    for (;;) {
        Frame f;
        bool fresh = false;
        {
            std::unique_lock<std::mutex> lock(m_);
            wake_.wait(lock, [&] { return quit_ || job_ != job || (board_ && ready_.size() < kAhead); });
            if (quit_) return;
            if (job_ != job) {
                job = job_;
                r = std::move(request_);
                request_ = {};
                fresh = true;
            }
            if (!spare_.empty()) {
                f = std::move(spare_.back());
                spare_.pop_back();
            }
        }
        if (fresh) {
            board_.reset();
            light_set_ = false;
            if (r.game && !load(r, job)) {
                board_.reset();
                if (!dropped(job)) failed_ = true;
            }
        }
        if (!board_) continue;
        board_->run_frame();
        draw(r, f);
        std::lock_guard<std::mutex> lock(m_);
        (job_ == job ? ready_ : spare_).push_back(std::move(f));
    }
}

bool AttractDemo::load(const Request& r, unsigned job) {
    if (!r.game->available()) return false;
    board_ = r.game->make();
    if (auto* m = dynamic_cast<Machine*>(board_.get())) m->dips.coin_info = false;
    if (!board_->load_roms(r.rom).ok) return false;
    board_->set_text_language(r.language);
    board_->set_own_texts(r.own_texts);
    if (auto* g = dynamic_cast<Gorf*>(board_.get())) g->set_start_key(r.start1);
    if (auto* s = dynamic_cast<Spiders*>(board_.get())) s->set_start_key(r.start1);
    if (auto* s = dynamic_cast<SatansHollow*>(board_.get())) s->set_start_key(r.start1);
    if (auto* s = dynamic_cast<Frogger*>(board_.get())) s->set_start_key(r.start1);
    board_->reset();
    for (int i = 0; i < 60 * 30 && board_->booting(); ++i) {
        if (dropped(job)) return false;
        board_->run_frame();
    }
    std::vector<uint32_t> scratch;
    for (int i = 0; i < 60 * 15; ++i) {
        if (dropped(job)) return false;
        if (i % 4 == 0 && lit(*board_, scratch)) break;
        board_->run_frame();
    }
    find_action(job);
    return !dropped(job);
}

// The demos open on a title or a table of points that can last 20 seconds,
// more than anyone waits on a card: looks ahead, and starts at the moment
// where the most things move, usually the game playing by itself. Any other
// moment does too, so the search stops when it has taken long enough.
void AttractDemo::find_action(unsigned job) {
    constexpr int kStep = 10, kBlock = 12, kBlocks = 24; // 24 blocks of 2 seconds
    constexpr auto kPatience = std::chrono::milliseconds(1000);
    const auto begin = std::chrono::steady_clock::now();
    const size_t n = size_t(board_->info().width) * size_t(board_->info().height);
    std::vector<uint32_t> now(n), before(n);
    std::vector<std::vector<uint8_t>> states;
    std::vector<size_t> moves;
    board_->render_rgb(before.data());
    for (int b = 0; b < kBlocks && std::chrono::steady_clock::now() - begin < kPatience; ++b) {
        states.push_back(board_->save_state());
        size_t moved = 0, steps = 0;
        for (int s = 0; s < kBlock; ++s) {
            if (dropped(job)) return;
            for (int i = 0; i < kStep; ++i) board_->run_frame();
            board_->render_rgb(now.data());
            size_t changed = 0;
            for (size_t i = 0; i < n; ++i) changed += now[i] != before[i];
            moved += std::min(changed, n / 25); // a page being changed is not action
            steps += changed > 0;
            std::swap(now, before);
        }
        moves.push_back(moved * steps / kBlock); // nor is a title that comes, then stands still
    }
    // Two blocks in a row, so that the action lasts, then back to where it began.
    size_t best = 0, most = 0;
    for (size_t b = 0; b + 1 < moves.size(); ++b)
        if (moves[b] + moves[b + 1] > most) {
            most = moves[b] + moves[b + 1];
            best = b;
        }
    while (best > 0 && moves[best - 1] >= most / 4) --best;
    if (!states.empty()) board_->load_state(states[best]);
}

void AttractDemo::draw(const Request& r, Frame& f) {
    const GameInfo& info = board_->info();
    if (const VectorList* v = board_->vectors()) {
        f.h = std::clamp(r.vector_height, 64, 720);
        f.w = std::max(16, int(std::lround(double(f.h) * info.width / info.height)));
        f.pixels.resize(size_t(f.w) * size_t(f.h));
        VectorList lines = *v;
        if (auto* a = dynamic_cast<AsteroidsDeluxe*>(board_.get())) {
            a->varied_rocks = r.varied_rocks;
            a->vary_rocks(lines, 1.0f, true);
        }
        if (r.vector_colors) {
            if (auto* a = dynamic_cast<AsteroidsDeluxe*>(board_.get())) {
                a->colors = true;
                a->colorize(lines);
            } else if (auto* l = dynamic_cast<LunarLander*>(board_.get())) {
                l->colors = true;
                l->colorize(lines);
            }
        }
        // On this thread alone: the other cores stay free for the display.
        if (!lines_) lines_ = std::make_unique<VectorRenderer>(0);
        VectorRenderer::Style style;
        style.glow = r.vector_glow;
        lines_->render(lines, float(info.width), float(info.height), f.pixels.data(), f.w, f.h, style);
    } else {
        f.w = info.width;
        f.h = info.height;
        f.pixels.resize(size_t(f.w) * size_t(f.h));
        if (auto* m = dynamic_cast<Machine*>(board_.get())) {
            std::array<uint8_t, size_t(Machine::kScreenWidth) * Machine::kScreenHeight> mono;
            m->render_mono(mono);
            Launcher::hide_credit_counter(mono.data());
            Launcher::hide_insert_coin(*m, mono.data());
            translate_invaders(*m, mono.data(), m->text_language());
            const bool map = r.colour_map.size() == mono.size();
            for (size_t i = 0; i < mono.size(); ++i) f.pixels[i] = !mono[i] ? 0u : map ? r.colour_map[i] : 0xFFFFFFu;
        } else {
            if (auto* p = dynamic_cast<Phoenix*>(board_.get())) {
                if (p->start_prompt()) p->set_start_keys(r.start1, r.start2);
            } else if (auto* d = dynamic_cast<DonkeyKong*>(board_.get())) {
                if (d->start_prompt()) d->set_start_keys(r.start1, r.start2);
            }
            board_->render_rgb(f.pixels.data());
        }
    }

    // The light around: averages of the picture, which follow it slowly so
    // that a flash in the game does not make the whole card blink.
    constexpr float kFollow = 0.06f;
    for (int gy = 0; gy < kGlow; ++gy)
        for (int gx = 0; gx < kGlow; ++gx) {
            const int x0 = gx * f.w / kGlow, x1 = (gx + 1) * f.w / kGlow;
            const int y0 = gy * f.h / kGlow, y1 = (gy + 1) * f.h / kGlow;
            uint32_t sum[3] = {};
            for (int y = y0; y < y1; ++y)
                for (int x = x0; x < x1; ++x) {
                    const uint32_t c = f.pixels[size_t(y) * size_t(f.w) + size_t(x)];
                    sum[0] += (c >> 16) & 0xFF;
                    sum[1] += (c >> 8) & 0xFF;
                    sum[2] += c & 0xFF;
                }
            const float n = float(std::max(1, (x1 - x0) * (y1 - y0)));
            uint32_t out = 0;
            for (int k = 0; k < 3; ++k) {
                float& l = light_[size_t(gy * kGlow + gx) * 3 + size_t(k)];
                const float now = float(sum[k]) / n;
                l = light_set_ ? l + (now - l) * kFollow : now;
                out = out << 8 | uint32_t(std::clamp(l, 0.0f, 255.0f));
            }
            f.glow[size_t(gy) * kGlow + size_t(gx)] = out;
        }
    light_set_ = true;
}

} // namespace ae
