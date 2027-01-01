#include "core/replay.h"

#include "core/atomic_file.h"
#include "core/path_utf8.h"

#include <miniz.h>

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <sstream>

namespace ae {

namespace fs = std::filesystem;

namespace {

// File: "AER1", a version, the size of the header, the header (what the lists
// show, not compressed), then the rest deflated.
constexpr uint32_t kMagic = 0x31524541; // "AER1"
constexpr uint16_t kVersion = 1;
constexpr size_t kMaxUnpacked = size_t(1) << 30; // a damaged file must not ask for more

struct Writer {
    std::vector<uint8_t> out;
    void uint(uint64_t v, int bytes) {
        for (int k = 0; k < bytes; ++k) out.push_back(uint8_t(v >> (8 * k)));
    }
    void text(const std::string& s) {
        uint(s.size(), 4);
        out.insert(out.end(), s.begin(), s.end());
    }
};

struct Reader {
    const std::vector<uint8_t>& in;
    size_t pos = 0;
    size_t end = in.size();
    bool ok = true;
    bool room(size_t n) {
        if (n > end - pos) ok = false;
        return ok;
    }
    uint64_t uint(int bytes) {
        if (!room(size_t(bytes))) return 0;
        uint64_t v = 0;
        for (int k = 0; k < bytes; ++k) v |= uint64_t(in[pos++]) << (8 * k);
        return v;
    }
    std::string text() {
        const size_t n = size_t(uint(4));
        if (!room(n)) return {};
        std::string s(in.begin() + std::ptrdiff_t(pos), in.begin() + std::ptrdiff_t(pos + n));
        pos += n;
        return s;
    }
};

std::vector<uint8_t> read_all(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    return {(std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>()};
}

bool read_header(const std::vector<uint8_t>& data, Replay::Summary& s, size_t& body) {
    Reader r{data};
    if (r.uint(4) != kMagic || r.uint(2) != kVersion) return false;
    const size_t size = size_t(r.uint(2));
    if (!r.ok || r.pos + size > data.size()) return false;
    body = r.pos + size;
    r.end = body;
    s.game = r.text();
    s.date = r.text();
    s.players = int(r.uint(1));
    for (int& v : s.score) v = int(int32_t(r.uint(4)));
    const uint64_t flags = r.uint(1);
    s.rewound = flags & 1;
    s.rules_changed = flags & 2;
    s.from_start = flags & 4;
    s.frames = uint32_t(r.uint(4));
    return r.ok;
}

} // namespace

// ---------------------------------------------------------------- rules, inputs

std::string ReplayRules::text() const {
    std::ostringstream o;
    o << "language=" << language << "\nbest=" << best << "\nscored=" << int(scored) << "\nlives=" << lives
      << "\nbonus_at_1000=" << int(bonus_at_1000) << "\npac_lives=" << pac_lives << "\npac_bonus=" << pac_bonus
      << "\npac_hard=" << int(pac_hard) << "\npac_alt_names=" << int(pac_alt_names) << "\ngal_lives=" << gal_lives
      << "\ngal_bonus=" << gal_bonus << "\ndk_lives=" << dk_lives << "\ndk_bonus=" << dk_bonus
      << "\ndk_level22=" << int(dk_level22) << "\ngorf_quick=" << int(gorf_quick) << "\ngorf_clock=" << int(gorf_clock) << "\ngorf_texts=" << int(gorf_texts) << "\nspiders_texts=" << int(spiders_texts) << "\nast_texts=" << int(ast_texts) << "\nspiders_skip=" << spiders_skip << "\nquick=" << int(quick) << "\nspiders_quick=" << int(spiders_quick) << "\ndefender_quick=" << int(defender_quick) << "\ndefender_world=" << defender_world << "\nll_fuel_bonus=" << ll_fuel_bonus << "\n";
    for (const ScoreEntry& e : scores) o << "score=" << e.score << " " << e.initials << "\n";
    return o.str();
}

ReplayRules ReplayRules::parse(const std::string& text) {
    ReplayRules r;
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
        const size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string k = line.substr(0, eq), v = line.substr(eq + 1);
        const int n = std::atoi(v.c_str());
        if (k == "language") r.language = n;
        else if (k == "best") r.best = n;
        else if (k == "scored") r.scored = n != 0;
        else if (k == "lives") r.lives = n;
        else if (k == "bonus_at_1000") r.bonus_at_1000 = n != 0;
        else if (k == "pac_lives") r.pac_lives = n;
        else if (k == "pac_bonus") r.pac_bonus = n;
        else if (k == "pac_hard") r.pac_hard = n != 0;
        else if (k == "pac_alt_names") r.pac_alt_names = n != 0;
        else if (k == "gal_lives") r.gal_lives = n;
        else if (k == "gal_bonus") r.gal_bonus = n;
        else if (k == "dk_lives") r.dk_lives = n;
        else if (k == "dk_bonus") r.dk_bonus = n;
        else if (k == "dk_level22") r.dk_level22 = n != 0;
        else if (k == "gorf_quick") r.gorf_quick = n != 0;
        else if (k == "gorf_clock") r.gorf_clock = n != 0;
        else if (k == "gorf_texts") r.gorf_texts = n != 0;
        else if (k == "spiders_texts") r.spiders_texts = n != 0;
        else if (k == "ast_texts") r.ast_texts = n != 0;
        else if (k == "spiders_skip") r.spiders_skip = std::clamp(n, 0, 2);
        else if (k == "quick") r.quick = n != 0;
        else if (k == "spiders_quick") r.spiders_quick = n != 0;
        else if (k == "defender_quick") r.defender_quick = n != 0;
        else if (k == "defender_world") r.defender_world = std::clamp(n, -1, 2);
        else if (k == "ll_fuel_bonus") r.ll_fuel_bonus = n;
        else if (k == "score") {
            const size_t sp = v.find(' ');
            r.scores.push_back({sp == std::string::npos ? "---" : v.substr(sp + 1), n});
        }
    }
    return r;
}

uint32_t pack_inputs(const Inputs& in) {
    const bool bits[] = {in.coin,       in.start1,     in.start2,     in.p1_left,    in.p1_right, in.p1_fire,
                         in.p2_left,    in.p2_right,   in.p2_fire,    in.p1_up,      in.p1_down,  in.p2_up,
                         in.p2_down,    in.p1_button2, in.p1_button3, in.p2_button2, in.p2_button3, in.tilt,
                         in.p1_button4, in.p1_button5};
    uint32_t v = 0;
    for (size_t i = 0; i < std::size(bits); ++i) v |= uint32_t(bits[i]) << i;
    return v | uint32_t(std::clamp(in.pedal, -1, 255) + 1) << 20;
}

Inputs unpack_inputs(uint32_t v) {
    Inputs in;
    bool* const bits[] = {&in.coin,       &in.start1,     &in.start2,     &in.p1_left,    &in.p1_right, &in.p1_fire,
                          &in.p2_left,    &in.p2_right,   &in.p2_fire,    &in.p1_up,      &in.p1_down,  &in.p2_up,
                          &in.p2_down,    &in.p1_button2, &in.p1_button3, &in.p2_button2, &in.p2_button3, &in.tilt,
                          &in.p1_button4, &in.p1_button5};
    for (size_t i = 0; i < std::size(bits); ++i) *bits[i] = (v >> i & 1) != 0;
    in.pedal = int(v >> 20 & 0x1FF) - 1;
    return in;
}

uint32_t picture_hash(const Board& b) {
    std::vector<uint32_t> px(size_t(b.info().width) * size_t(b.info().height));
    b.render_rgb(px.data());
    uint32_t h = 2166136261u;
    for (uint32_t p : px) h = (h ^ (p & 0xFFFFFFu)) * 16777619u;
    return h;
}

// ---------------------------------------------------------------- file

std::vector<uint8_t> Replay::serialize() const {
    Writer head;
    head.text(game);
    head.text(date);
    head.uint(uint64_t(players), 1);
    for (int v : score) head.uint(uint32_t(v), 4);
    head.uint(uint64_t((rewound ? 1 : 0) | (rules_changed ? 2 : 0) | (from_start ? 4 : 0)), 1);
    head.uint(inputs.size(), 4);

    Writer w;
    // The inputs, as runs: most frames repeat the one before.
    std::vector<std::pair<uint32_t, uint32_t>> runs;
    for (uint32_t v : inputs) {
        if (runs.empty() || runs.back().first != v) runs.push_back({v, 0});
        ++runs.back().second;
    }
    w.uint(runs.size(), 4);
    for (const auto& [v, n] : runs) {
        w.uint(v, 4);
        w.uint(n, 4);
    }
    w.uint(changes.size(), 4);
    for (const Change& c : changes) {
        w.uint(c.at, 4);
        w.text(c.rules.text());
    }
    // The keys, each as its difference with the one before: mostly zeros.
    w.uint(keys.size(), 4);
    const std::vector<uint8_t>* before = nullptr;
    for (const Key& k : keys) {
        w.uint(k.at, 4);
        w.uint(k.picture, 4);
        w.uint(k.state.size(), 4);
        const bool same = before && before->size() == k.state.size();
        for (size_t i = 0; i < k.state.size(); ++i) w.out.push_back(same ? uint8_t(k.state[i] ^ (*before)[i]) : k.state[i]);
        before = &k.state;
    }

    mz_ulong packed = mz_compressBound(mz_ulong(w.out.size()));
    std::vector<uint8_t> z(packed);
    if (mz_compress2(z.data(), &packed, w.out.data(), mz_ulong(w.out.size()), 6) != MZ_OK) return {};
    z.resize(packed);

    Writer f;
    f.uint(kMagic, 4);
    f.uint(kVersion, 2);
    f.uint(head.out.size(), 2);
    f.out.insert(f.out.end(), head.out.begin(), head.out.end());
    f.uint(w.out.size(), 8);
    f.out.insert(f.out.end(), z.begin(), z.end());
    return std::move(f.out);
}

std::optional<Replay::Summary> Replay::summary(const std::vector<uint8_t>& data) {
    Summary s;
    size_t body = 0;
    if (!read_header(data, s, body)) return std::nullopt;
    return s;
}

bool Replay::parse(const std::vector<uint8_t>& data, Replay& out) {
    Summary s;
    size_t body = 0;
    if (!read_header(data, s, body)) return false;
    Reader top{data, body};
    const uint64_t size = top.uint(8);
    if (!top.ok || size > kMaxUnpacked) return false;
    std::vector<uint8_t> raw(static_cast<size_t>(size));
    mz_ulong got = mz_ulong(raw.size());
    if (mz_uncompress(raw.data(), &got, data.data() + top.pos, mz_ulong(data.size() - top.pos)) != MZ_OK || got != raw.size())
        return false;

    Replay r;
    r.game = s.game;
    r.date = s.date;
    r.players = s.players;
    r.score[0] = s.score[0];
    r.score[1] = s.score[1];
    r.rewound = s.rewound;
    r.rules_changed = s.rules_changed;
    r.from_start = s.from_start;
    Reader in{raw};
    for (uint64_t n = in.uint(4); n > 0 && in.ok; --n) {
        const uint32_t v = uint32_t(in.uint(4)), count = uint32_t(in.uint(4));
        if (count > s.frames - r.inputs.size()) return false;
        r.inputs.insert(r.inputs.end(), count, v);
    }
    for (uint64_t n = in.uint(4); n > 0 && in.ok; --n) {
        Change c;
        c.at = uint32_t(in.uint(4));
        c.rules = ReplayRules::parse(in.text());
        r.changes.push_back(std::move(c));
    }
    for (uint64_t n = in.uint(4); n > 0 && in.ok; --n) {
        Key k;
        k.at = uint32_t(in.uint(4));
        k.picture = uint32_t(in.uint(4));
        const size_t bytes = size_t(in.uint(4));
        if (!in.room(bytes)) return false;
        k.state.assign(raw.begin() + std::ptrdiff_t(in.pos), raw.begin() + std::ptrdiff_t(in.pos + bytes));
        in.pos += bytes;
        if (!r.keys.empty()) {
            if (k.at <= r.keys.back().at) return false;
            const std::vector<uint8_t>& before = r.keys.back().state;
            if (before.size() == bytes)
                for (size_t i = 0; i < bytes; ++i) k.state[i] ^= before[i];
        }
        r.keys.push_back(std::move(k));
    }
    if (!in.ok || r.inputs.size() != s.frames || r.keys.empty() || r.keys.front().at != 0 || r.changes.empty() ||
        r.changes.front().at != 0)
        return false;
    out = std::move(r);
    return true;
}

// ---------------------------------------------------------------- recording

void ReplayRecorder::clear() {
    replay_ = {};
    interval_ = kKeyFrames;
}

void ReplayRecorder::begin(const Board& b, bool from_start) {
    clear();
    replay_.game = b.info().id;
    replay_.from_start = from_start;
    first_frame_ = b.frame_count();
    add_key(b);
}

void ReplayRecorder::add_key(const Board& b) {
    const uint32_t at = replay_.frames();
    if (!replay_.keys.empty() && replay_.keys.back().at == at) return;
    replay_.keys.push_back({at, picture_hash(b), b.save_state()});
    if (replay_.keys.size() <= kMaxKeys) return;
    std::vector<Replay::Key> half;
    for (size_t i = 0; i < replay_.keys.size(); i += 2) half.push_back(std::move(replay_.keys[i]));
    replay_.keys = std::move(half);
    interval_ *= 2;
}

void ReplayRecorder::before_frame(const Board& b, const ReplayRules& rules) {
    if (!active()) return;
    if (replay_.changes.empty() || !(replay_.changes.back().rules == rules)) replay_.changes.push_back({replay_.frames(), rules});
    replay_.inputs.push_back(pack_inputs(b.inputs));
}

void ReplayRecorder::after_frame(const Board& b) {
    if (active() && replay_.frames() - replay_.keys.back().at >= interval_) add_key(b);
}

void ReplayRecorder::rewound_to(const Board& b) {
    if (!active()) return;
    const uint64_t now = b.frame_count();
    if (now < first_frame_ || now - first_frame_ > replay_.inputs.size()) { // not a place of this recording
        begin(b, false);
        return;
    }
    const uint32_t at = uint32_t(now - first_frame_);
    replay_.inputs.resize(at);
    while (replay_.keys.size() > 1 && replay_.keys.back().at > at) replay_.keys.pop_back();
    while (replay_.changes.size() > 1 && replay_.changes.back().at >= at) replay_.changes.pop_back();
}

Replay ReplayRecorder::finish(const Board& b) {
    if (!active()) return {};
    Replay r = replay_;
    // On the state itself, for resume().
    if (r.keys.back().at != r.frames()) r.keys.push_back({r.frames(), picture_hash(b), b.save_state()});
    return r;
}

bool ReplayRecorder::resume(Replay r, const Board& b) {
    clear();
    if (r.keys.empty() || r.game != b.info().id || r.keys.back().at != r.frames() || r.keys.back().state != b.save_state() ||
        b.frame_count() < r.frames())
        return false;
    replay_ = std::move(r);
    first_frame_ = b.frame_count() - replay_.frames();
    while (kMaxKeys * size_t(interval_) < replay_.frames()) interval_ *= 2;
    return true;
}

// ---------------------------------------------------------------- playing

bool ReplayPlayer::start(Replay r, Board& b) {
    stop();
    corrections_ = 0;
    if (r.keys.empty() || r.changes.empty() || r.game != b.info().id || !b.load_state(r.keys.front().state)) return false;
    replay_ = std::move(r);
    return true;
}

const ReplayRules& ReplayPlayer::rules() const {
    size_t i = replay_.changes.size() - 1;
    while (i > 0 && replay_.changes[i].at > pos_) --i;
    return replay_.changes[i].rules;
}

Inputs ReplayPlayer::inputs() const { return ended() ? Inputs{} : unpack_inputs(replay_.inputs[pos_]); }

bool ReplayPlayer::after_frame(Board& b) {
    ++pos_;
    const auto k = std::lower_bound(replay_.keys.begin(), replay_.keys.end(), pos_,
                                    [](const Replay::Key& key, uint32_t at) { return key.at < at; });
    if (k == replay_.keys.end() || k->at != pos_ || k->picture == picture_hash(b)) return false;
    ++corrections_;
    return b.load_state(k->state);
}

bool ReplayPlayer::jump(uint32_t frame, Board& b) {
    if (!active()) return false;
    auto k = std::upper_bound(replay_.keys.begin(), replay_.keys.end(), frame,
                              [](uint32_t at, const Replay::Key& key) { return at < key.at; });
    --k; // the first key is at 0
    if (!b.load_state(k->state)) return false;
    pos_ = k->at;
    return true;
}

// ---------------------------------------------------------------- folder

std::optional<Replay> load_replay(const fs::path& p) {
    Replay r;
    if (!Replay::parse(read_all(p), r)) return std::nullopt;
    return r;
}

std::vector<ReplayFile> list_replays(const fs::path& dir, const std::string& game) {
    std::vector<ReplayFile> list;
    std::error_code ec;
    for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
        if (it->path().extension() != ".aereplay") continue;
        const auto s = Replay::summary(read_all(it->path()));
        if (s && s->game == game) list.push_back({it->path(), *s});
    }
    // Names begin with the date: the older first between equal scores.
    std::sort(list.begin(), list.end(), [](const ReplayFile& a, const ReplayFile& b) {
        if (a.info.best_score() != b.info.best_score()) return a.info.best_score() > b.info.best_score();
        return a.path.filename() < b.path.filename();
    });
    return list;
}

int latest_replay(const std::vector<ReplayFile>& list) {
    int at = -1;
    for (size_t i = 0; i < list.size(); ++i)
        if (at < 0 || list[size_t(at)].path.filename() < list[i].path.filename()) at = int(i);
    return at;
}

fs::path store_replay(const fs::path& dir, const Replay& r, size_t keep) {
    std::error_code ec;
    fs::create_directories(dir, ec);
    const std::vector<uint8_t> data = r.serialize();
    if (data.empty()) return {};
    std::string stamp = r.date;
    std::replace(stamp.begin(), stamp.end(), ' ', '_');
    std::replace(stamp.begin(), stamp.end(), ':', '-');
    // After every replay already there, even within the same minute
    const std::vector<ReplayFile> before = list_replays(dir, r.game);
    const int last = latest_replay(before);
    const std::string newest = last < 0 ? std::string() : path_to_utf8(before[size_t(last)].path.stem());
    // (a clock set back does not make this one older than the others).
    if (newest.size() > stamp.size() && stamp < newest.substr(0, stamp.size())) stamp = newest.substr(0, stamp.size());
    std::string name;
    for (int n = 0; n < 1000; ++n) {
        const std::string count = std::to_string(1000 + n).substr(1);
        name = stamp + "_" + count;
        if (name > newest && !fs::exists(dir / path_from_utf8(name + ".aereplay"), ec)) break;
    }
    const fs::path path = dir / path_from_utf8(name + ".aereplay");
    if (!write_file_atomic(path, data.data(), data.size())) return {};
    size_t best = 0;
    for (const ReplayFile& f : list_replays(dir, r.game)) {
        const bool kept = f.info.counts() && best < keep;
        if (kept) ++best;
        else if (f.path != path) fs::remove(f.path, ec);
    }
    return path;
}

} // namespace ae
