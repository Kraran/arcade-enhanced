// Zilog Z80 CTC: four counters or timers that interrupt a Z80, each with its
// vector, the first one before the others.
// Original implementation for Arcade Enhanced, following MAME's documented
// behaviour (z80ctc.cpp by Wilbert Pol: BSD-3-Clause, see THIRD-PARTY.txt).
#pragma once

#include <array>
#include <cstdint>

namespace ae {

class Z80Ctc {
public:
    struct Channel {
        uint8_t mode = kReset;
        uint8_t external = 0;  // the level of its trigger input
        uint8_t waiting = 0;   // a timer set to start on its trigger
        uint8_t asks = 0, served = 0; // interrupt wanted, being answered
        uint16_t constant = 0x100, count = 0x100;
        int64_t due = -1;      // when it next reaches zero, in cycles; -1 when it does not run by itself
    };

    void reset() { *this = {}; }
    void write(int k, uint8_t v, int64_t now);
    uint8_t read(int k, int64_t now) const;
    // A change of a channel's trigger input.
    void trigger(int k, bool level, int64_t now);
    // Runs the timers up to a time. Channel 0 also clocks channel 1.
    void run_to(int64_t now);

    // An interrupt is asked for, and none of a higher channel is under way.
    bool irq() const;
    uint8_t acknowledge(); // the vector
    void reti();

    // Each field, for the saved states of the board: ar.number(field, bytes).
    template <class Ar> void visit(Ar& ar) {
        ar.number(vector_, 1);
        for (Channel& c : channels_) {
            for (uint8_t* v : {&c.mode, &c.external, &c.waiting, &c.asks, &c.served}) ar.number(*v, 1);
            ar.number(c.constant, 2);
            ar.number(c.count, 2);
            ar.number(c.due, 8);
        }
    }
    // Every running timer is about to end, at most one period from `now`.
    bool possible(int64_t now) const {
        for (const Channel& c : channels_)
            if (c.constant < 1 || c.constant > 0x100 || (c.due >= 0 && (c.due < now - 256 || c.due > now + 0x10000 + 256))) return false;
        return true;
    }
    const std::array<Channel, 4>& channels() const { return channels_; }

private:
    static constexpr uint8_t kInterrupt = 0x80, kCounter = 0x40, kBy256 = 0x20, kRising = 0x10, kOnTrigger = 0x08,
                             kConstantNext = 0x04, kReset = 0x02, kControl = 0x01;
    static int64_t clock(const Channel& c) { return c.mode & kBy256 ? 256 : 16; }
    static int64_t period(const Channel& c) { return clock(c) * c.constant; }
    void zero(int k, int64_t now);

    std::array<Channel, 4> channels_{};
    uint8_t vector_ = 0;
};

inline uint8_t Z80Ctc::read(int k, int64_t now) const {
    const Channel& c = channels_[size_t(k)];
    if (c.due < 0) return uint8_t(c.count);
    return uint8_t((c.due - now) / clock(c) + 1);
}

inline void Z80Ctc::write(int k, uint8_t v, int64_t now) {
    Channel& c = channels_[size_t(k)];
    if (c.mode & kConstantNext) {
        c.constant = c.count = v ? v : 0x100;
        c.mode &= uint8_t(~(kConstantNext | kReset));
        if (!(c.mode & kCounter)) {
            if (c.mode & kOnTrigger) c.waiting = 1;
            else c.due = now + period(c);
        }
    } else if (!(v & kControl)) {
        if (k == 0) vector_ = v & 0xF8;
    } else {
        if ((v & kReset) || (v & kCounter)) {
            c.count = read(k, now);
            c.due = -1;
        }
        c.mode = v;
        c.waiting = 0;
        if (!(v & kInterrupt)) c.asks = 0;
    }
}

inline void Z80Ctc::zero(int k, int64_t now) {
    Channel& c = channels_[size_t(k)];
    if (c.mode & kInterrupt) c.asks = 1;
    c.count = c.constant;
    if (k == 0) {
        trigger(1, true, now);
        trigger(1, false, now);
    }
}

inline void Z80Ctc::trigger(int k, bool level, int64_t now) {
    Channel& c = channels_[size_t(k)];
    if (bool(c.external) == level) return;
    c.external = level;
    if (bool(c.mode & kRising) != level) return;
    if (c.mode & kCounter) {
        if (!(c.mode & kReset) && --c.count == 0) zero(k, now);
    } else if (c.waiting) {
        c.waiting = 0;
        c.due = now + period(c);
    }
}

inline void Z80Ctc::run_to(int64_t now) {
    for (int k = 0; k < 4; ++k) {
        Channel& c = channels_[size_t(k)];
        while (c.due >= 0 && c.due <= now) {
            const int64_t at = c.due;
            c.due += period(c);
            zero(k, at);
        }
    }
}

inline bool Z80Ctc::irq() const {
    for (const Channel& c : channels_) {
        if (c.served) return false;
        if (c.asks) return true;
    }
    return false;
}

inline uint8_t Z80Ctc::acknowledge() {
    for (int k = 0; k < 4; ++k) {
        Channel& c = channels_[size_t(k)];
        if (!c.asks) continue;
        c.asks = 0;
        c.served = 1;
        return uint8_t(vector_ + 2 * k);
    }
    return vector_;
}

inline void Z80Ctc::reti() {
    for (Channel& c : channels_)
        if (c.served) {
            c.served = 0;
            return;
        }
}

} // namespace ae
