#include "core/scoreboard.h"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <sstream>

namespace ae {

namespace {
constexpr int kMaxScore = 9999; // four digits on the game's screen
}

bool Scoreboard::qualifies(int score) const { return rank_for(score) >= 0; }

int Scoreboard::rank_for(int score) const {
    if (score <= 0 || score > kMaxScore) return -1;
    int rank = 0;
    while (rank < int(entries_.size()) && entries_[size_t(rank)].score >= score) ++rank;
    return rank < kSize ? rank : -1;
}

int Scoreboard::insert(const std::string& initials, int score) {
    const int rank = rank_for(score);
    if (rank < 0) return -1;
    entries_.insert(entries_.begin() + rank, ScoreEntry{initials, score});
    if (int(entries_.size()) > kSize) entries_.resize(kSize);
    return rank;
}

bool Scoreboard::valid_initials(const std::string& s) {
    if (s == "---") return true;
    if (s.size() != 3) return false;
    for (char c : s)
        if (!std::strchr(kAlphabet, c) || c == '\0') return false;
    return true;
}

std::string Scoreboard::serialize() const {
    std::ostringstream out;
    for (const ScoreEntry& e : entries_) out << e.initials << ' ' << e.score << '\n';
    return out.str();
}

void Scoreboard::parse(const std::string& text) {
    entries_.clear();
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
        std::istringstream ls(line);
        std::string initials;
        int score = 0;
        if (!(ls >> initials >> score)) continue;
        if (valid_initials(initials)) insert(initials, score);
    }
}

bool Scoreboard::load(const std::string& path) {
    std::ifstream f(path);
    if (!f) return false;
    std::ostringstream s;
    s << f.rdbuf();
    parse(s.str());
    return true;
}

bool Scoreboard::save(const std::string& path) const {
    std::ofstream f(path, std::ios::trunc);
    if (!f) return false;
    f << serialize();
    return bool(f);
}

// ------------------------------------------------------------ initials

InitialsInput::InitialsInput(const std::string& start) : text_("AAA") {
    if (start.size() == 3 && start != "---" && Scoreboard::valid_initials(start)) text_ = start;
}

void InitialsInput::change_letter(int dir) {
    const int n = int(std::strlen(Scoreboard::kAlphabet));
    const char* p = std::strchr(Scoreboard::kAlphabet, text_[size_t(cursor_)]);
    int i = p ? int(p - Scoreboard::kAlphabet) : 0;
    i = ((i + dir) % n + n) % n;
    text_[size_t(cursor_)] = Scoreboard::kAlphabet[i];
}

void InitialsInput::move(int dir) { cursor_ = ((cursor_ + dir) % 3 + 3) % 3; }

void InitialsInput::type(char c) {
    if (c >= 'a' && c <= 'z') c = char(c - 'a' + 'A');
    if (c < 'A' || c > 'Z') return;
    text_[size_t(cursor_)] = c;
    cursor_ = std::min(2, cursor_ + 1);
}

void InitialsInput::erase() { cursor_ = std::max(0, cursor_ - 1); }

bool InitialsInput::next() {
    if (cursor_ >= 2) return true;
    ++cursor_;
    return false;
}

bool InitialsInput::previous() {
    if (cursor_ == 0) return true;
    --cursor_;
    return false;
}

// ------------------------------------------------------------ end of a game

bool GameOverWatch::update(const Machine& m) {
    const bool running = m.peek(kGameMode) != 0;
    const bool ended = running_ && !running;
    running_ = running;
    if (!ended) return false;
    auto bcd = [](uint8_t v) { return (v >> 4) * 10 + (v & 0x0F); };
    auto score = [&](uint16_t a) { return bcd(m.peek(uint16_t(a + 1))) * 100 + bcd(m.peek(a)); };
    players_ = m.peek(kTwoPlayers) ? 2 : 1;
    scores_ = {score(kScore1), players_ == 2 ? score(kScore2) : 0};
    return true;
}

} // namespace ae
