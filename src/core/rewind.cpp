#include "rewind.h"

namespace ae {
namespace {

void put_varint(std::vector<uint8_t>& out, size_t v) {
    while (v >= 0x80) {
        out.push_back(uint8_t(v | 0x80));
        v >>= 7;
    }
    out.push_back(uint8_t(v));
}

size_t get_varint(const std::vector<uint8_t>& in, size_t& pos) {
    size_t v = 0;
    for (int shift = 0; pos < in.size(); shift += 7) {
        const uint8_t b = in[pos++];
        v |= size_t(b & 0x7F) << shift;
        if (!(b & 0x80)) break;
    }
    return v;
}

// a XOR b, as pairs (bytes equal, then bytes that differ and their XOR).
std::vector<uint8_t> encode(const std::vector<uint8_t>& a, const std::vector<uint8_t>& b) {
    std::vector<uint8_t> out;
    const size_t n = a.size();
    size_t i = 0;
    while (i < n) {
        size_t same = i;
        while (same < n && a[same] == b[same]) ++same;
        if (same == n) break;
        // A difference runs on until 4 equal bytes in a row (cheaper as a skip).
        size_t end = same, quiet = 0;
        while (end < n && quiet < 4) {
            quiet = a[end] == b[end] ? quiet + 1 : 0;
            ++end;
        }
        end -= quiet;
        put_varint(out, same - i);
        put_varint(out, end - same);
        for (size_t k = same; k < end; ++k) out.push_back(uint8_t(a[k] ^ b[k]));
        i = end;
    }
    return out;
}

void apply_delta(std::vector<uint8_t>& state, const std::vector<uint8_t>& delta) {
    size_t pos = 0, at = 0;
    while (pos < delta.size()) {
        at += get_varint(delta, pos);
        const size_t len = get_varint(delta, pos);
        for (size_t k = 0; k < len && at < state.size() && pos < delta.size(); ++k) state[at++] ^= delta[pos++];
    }
}

} // namespace

void RewindBuffer::set_capacity(size_t frames) {
    capacity_ = frames;
    while (deltas_.size() > capacity_) {
        bytes_ -= deltas_.front().size();
        deltas_.pop_front();
    }
    if (capacity_ == 0) clear();
}

void RewindBuffer::clear() {
    head_.clear();
    deltas_.clear();
    bytes_ = 0;
}

void RewindBuffer::push(const std::vector<uint8_t>& state) {
    if (capacity_ == 0) return;
    if (!head_.empty() && head_.size() == state.size()) {
        deltas_.push_back(encode(state, head_));
        bytes_ += deltas_.back().size();
        while (deltas_.size() > capacity_) {
            bytes_ -= deltas_.front().size();
            deltas_.pop_front();
        }
    } else {
        deltas_.clear(); // another kind of state: older ones no longer apply
        bytes_ = 0;
    }
    head_ = state;
}

const std::vector<uint8_t>* RewindBuffer::step_back() {
    if (deltas_.empty()) return nullptr;
    apply_delta(head_, deltas_.back());
    bytes_ -= deltas_.back().size();
    deltas_.pop_back();
    return &head_;
}

} // namespace ae
