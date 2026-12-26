#include "core/paced_axis.h"

#include <algorithm>

namespace ae {

void PacedAxis::start(int v) {
    at.fill(v);
    pace = 1.0;
}

// A jump cut (glide false) moves the whole past with it: what is left of the
// earlier glide goes on, as for the other sprites of the same character.
void PacedAxis::move(int d, bool glide) {
    const int next = at[0] + d;
    if (!glide)
        for (int& v : at) v += d;
    std::copy_backward(at.begin(), at.end() - 1, at.end());
    at[0] = next;
    if (const int aim = target()) pace += std::clamp(double(aim) - pace, -kPaceChange, kPaceChange);
}

void PacedAxis::amend(int d, bool glide) {
    if (glide) at[0] += d;
    else
        for (int& v : at) v += d;
}

int PacedAxis::target() const {
    auto step = [&](int k) { return at[size_t(k)] - at[size_t(k + 1)]; };
    // The same steps again and again: how many frames before they repeat?
    for (const int n : {1, 2, 3, 4, 5, kMaxPace}) {
        const int checked = std::max(n, 4);
        bool same = true, moves = false;
        for (int k = 0; k < checked && same; ++k) {
            same = step(k) == step(k + n);
            moves = moves || step(k) != 0;
        }
        if (same && moves) return n;
        if (same) return 0; // still
    }
    // Uneven steps (a jump, a start): the longest wait between two of them.
    int last = -1, wait = 0;
    for (int k = 0; k < kMaxPace; ++k) {
        if (step(k) == 0) continue;
        if (last >= 0) wait = std::max(wait, k - last);
        last = k;
    }
    return std::min(wait, 5);
}

// The mean of the places from `age` frames ago to `pace` frames before that.
double PacedAxis::mean(double age) const {
    const double end = age + pace;
    double sum = 0.0;
    for (int k = int(age); k < end && k < kPast; ++k) {
        const double part = std::min(end, k + 1.0) - std::max(age, double(k));
        sum += part * (at[size_t(k)] - at[0]);
    }
    return at[0] + sum / pace;
}

} // namespace ae
