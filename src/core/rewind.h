// Rewind: the last seconds of play, one machine state per frame.
//
// Only the newest state is kept whole. Every older one is stored as the
// difference with the state that follows it (bytes XORed, runs of equal bytes
// skipped), a few hundred bytes for a frame of this game, so a minute of play
// takes a few megabytes. Stepping back undoes the newest difference.
#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <vector>

namespace ae {

class RewindBuffer {
public:
    // How many states can be stepped back at most (0: rewind off).
    void set_capacity(size_t frames);
    size_t capacity() const { return capacity_; }

    // Forgets everything (a new game, a state loaded...).
    void clear();

    // Records the state reached after a frame.
    void push(const std::vector<uint8_t>& state);

    // The state before the newest one, which it replaces. Null when there is
    // no older state: the oldest recorded state stays the newest.
    const std::vector<uint8_t>* step_back();

    // Number of times step_back() can still succeed.
    size_t depth() const { return deltas_.size(); }
    bool empty() const { return head_.empty(); }
    // Memory used by the recorded differences, in bytes.
    size_t bytes() const { return bytes_; }

private:
    size_t capacity_ = 0;
    std::vector<uint8_t> head_;
    std::deque<std::vector<uint8_t>> deltas_; // deltas_.back() leads from head_ to the state before
    size_t bytes_ = 0;
};

} // namespace ae
