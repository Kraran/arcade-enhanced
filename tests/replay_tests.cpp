// Replays (core/replay.h): what is recorded plays again exactly.
//   ae_replay_tests             an invented board, the file format, the folder
//   ae_replay_tests GAME ROM    a real game, played at random by a robot
#include "core/games.h"
#include "core/launcher.h"
#include "core/replay.h"
#include "core/rewind.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>
#include <random>

namespace fs = std::filesystem;

static int g_failed = 0;
#define CHECK(c)                                                          \
    do {                                                                  \
        if (!(c)) {                                                       \
            std::printf("FAILED line %d: %s\n", __LINE__, #c);            \
            ++g_failed;                                                   \
        }                                                                 \
    } while (0)

namespace {

// A "game" whose memory mixes everything it is given: one wrong input or
// rule and every later picture differs.
class FakeBoard : public ae::Board {
public:
    static constexpr ae::GameInfo kInfo{"fake", "Fake", "Nobody", 1980, 1, 16, 16, 60.0, false, 1, 9999};
    uint64_t frames = 0, mix = 1;
    std::vector<uint8_t> ram = std::vector<uint8_t>(256, 0);
    uint64_t version = 0; // another emulation: the same inputs give something else

    const ae::GameInfo& info() const override { return kInfo; }
    ae::RomLoadResult load_roms(const std::string&) override { return {}; }
    void reset() override { *this = FakeBoard(); }
    void run_frame() override {
        ++frames;
        mix = mix * 6364136223846793005ull + ae::pack_inputs(inputs) + uint64_t(text_language_) * 77 + version;
        ram[size_t(mix >> 56)] = uint8_t(mix >> 32);
    }
    uint64_t frame_count() const override { return frames; }
    std::vector<uint8_t> save_state() const override {
        std::vector<uint8_t> s = ram;
        for (uint64_t v : {frames, mix})
            for (int k = 0; k < 8; ++k) s.push_back(uint8_t(v >> (8 * k)));
        return s;
    }
    bool load_state(const std::vector<uint8_t>& d) override {
        if (d.size() != 272) return false;
        ram.assign(d.begin(), d.begin() + 256);
        frames = mix = 0;
        for (size_t k = 0; k < 8; ++k) {
            frames |= uint64_t(d[256 + k]) << (8 * k);
            mix |= uint64_t(d[264 + k]) << (8 * k);
        }
        return true;
    }
    void render_rgb(uint32_t* out) const override {
        for (size_t i = 0; i < 256; ++i) out[i] = ram[i];
    }
    bool game_running() const override { return true; }
    int credits() const override { return 0; }
    int players() const override { return 1; }
    int current_player() const override { return 0; }
    int score(int) const override { return int(mix % 1000); }
    int lives() const override { return 1; }
    int high_score() const override { return 0; }
    void set_high_score(int) override {}
};

ae::Inputs random_inputs(std::mt19937& rng) {
    ae::Inputs in = ae::unpack_inputs(rng() & 0xFFFF8u); // no coin, no start
    in.pedal = int(rng() % 256);
    return in;
}

void record_frame(ae::ReplayRecorder& rec, ae::Board& b, const ae::ReplayRules& rules, const ae::Inputs& in) {
    b.inputs = in;
    rec.before_frame(b, rules);
    b.run_frame();
    rec.after_frame(b);
}

void test_inputs() {
    std::mt19937 rng(1);
    for (int i = 0; i < 1000; ++i) {
        ae::Inputs in = ae::unpack_inputs(rng() & 0xFFFFFu);
        in.pedal = int(rng() % 257) - 1;
        const uint32_t v = ae::pack_inputs(in);
        CHECK(ae::pack_inputs(ae::unpack_inputs(v)) == v);
        CHECK(ae::unpack_inputs(v).pedal == in.pedal);
    }
    CHECK(ae::unpack_inputs(ae::pack_inputs({})).pedal == -1);
}

void test_rules() {
    ae::ReplayRules r;
    r.language = 3;
    r.best = 12340;
    r.scored = false;
    r.dk_level22 = false;
    r.gorf_quick = true;
    r.gorf_clock = true;
    r.gorf_texts = r.spiders_texts = r.ast_texts = true;
    r.spiders_skip = 2;
    r.defender_world = 1;
    r.quick = true;
    r.pac_alt_names = true;
    r.scores = {{"ABC", 12340}, {"---", 50}};
    CHECK(ae::ReplayRules::parse(r.text()) == r);
    CHECK(!(ae::ReplayRules::parse(r.text()) == ae::ReplayRules{}));
    CHECK(!ae::ReplayRules::parse("language=1\n").gorf_quick); // recorded before it was there
    CHECK(!ae::ReplayRules::parse("gorf_quick=1\n").gorf_clock); // recorded before the cabinet's clock
    CHECK(!ae::ReplayRules::parse("gorf_clock=1\n").gorf_texts); // recorded before the translated texts
    CHECK(!ae::ReplayRules::parse("spiders_texts=1\n").ast_texts); // recorded before Asteroids Deluxe's texts were put right
    CHECK(ae::ReplayRules::parse("spiders_texts=1\n").spiders_skip == 0); // recorded before the instructions could be skipped
    CHECK(ae::ReplayRules::parse("spiders_skip=1\n").spiders_skip == 1); // the first ones only, then all
    CHECK(ae::ReplayRules::parse("spiders_skip=99\n").spiders_skip == 2);
    CHECK(ae::ReplayRules::parse("quick=1\n").defender_world == -1); // recorded before the sceneries: any of them
    CHECK(ae::ReplayRules::parse("defender_world=9\n").defender_world == 2);
    CHECK(!ae::ReplayRules::parse("gorf_quick=1\n").quick); // version 1.4.0: Gorf only
}

void test_fake() {
    std::mt19937 rng(2);
    FakeBoard b;
    for (int i = 0; i < 50; ++i) b.run_frame(); // the recording does not begin at frame 0
    ae::ReplayRecorder rec;
    CHECK(!rec.active());
    rec.begin(b, true);
    ae::RewindBuffer back;
    back.set_capacity(1000);
    back.push(b.save_state());
    ae::ReplayRules rules;
    auto play = [&](int n) {
        for (int i = 0; i < n; ++i) {
            rules.language = i / 700 % 3;
            b.set_text_language(rules.language); // changed in the menu during the game
            record_frame(rec, b, rules, random_inputs(rng));
            back.push(b.save_state());
        }
    };
    play(2000);
    for (int i = 0; i < 650; ++i) { // the player goes back in time, past two keys
        const auto* s = back.step_back();
        CHECK(s && b.load_state(*s));
        rec.rewound_to(b);
    }
    play(1500);
    ae::Replay r = rec.finish(b);
    CHECK(r.frames() == 2850);
    r.date = "2026-12-23 17:05";
    r.score[0] = 420;

    // The file, whole, then damaged.
    const std::vector<uint8_t> file = r.serialize();
    ae::Replay read;
    CHECK(ae::Replay::parse(file, read));
    CHECK(read.inputs == r.inputs && read.keys.size() == r.keys.size() && read.changes.size() == r.changes.size());
    CHECK(read.keys.back().state == r.keys.back().state && read.date == r.date && read.best_score() == 420);
    for (size_t cut = 0; cut < file.size(); cut += 97) {
        ae::Replay bad;
        CHECK(!ae::Replay::parse({file.begin(), file.begin() + std::ptrdiff_t(cut)}, bad));
    }
    for (int i = 0; i < 300; ++i) { // must not crash
        std::vector<uint8_t> bad = file;
        bad[rng() % bad.size()] ^= uint8_t(1 + rng() % 255);
        ae::Replay out;
        ae::Replay::parse(bad, out);
    }

    // Played on another board.
    const std::vector<uint8_t> end = b.save_state();
    FakeBoard c;
    ae::ReplayPlayer p;
    auto run = [&](FakeBoard& on) {
        while (!p.ended()) {
            on.set_text_language(p.rules().language);
            on.inputs = p.inputs();
            on.run_frame();
            p.after_frame(on);
        }
    };
    CHECK(p.start(read, c));
    run(c);
    CHECK(p.corrections() == 0 && c.save_state() == end);
    // Jumps, backwards and forwards, end the same way.
    for (uint32_t to : {1234u, 0u, 2849u, 300u}) {
        CHECK(p.jump(to, c) && p.position() <= to && to - p.position() < 700);
        run(c);
        CHECK(p.corrections() == 0 && c.save_state() == end);
    }
    // A board that no longer does the same is put back at each key.
    FakeBoard other;
    other.version = 5;
    CHECK(p.start(read, other));
    run(other);
    CHECK(p.corrections() == int(read.keys.size()) - 1 && other.save_state() == end);

    // A saved game and its recording, taken up later.
    FakeBoard d;
    CHECK(d.load_state(end));
    ae::ReplayRecorder again;
    CHECK(again.resume(read, d));
    record_frame(again, d, rules, {});
    CHECK(again.finish(d).frames() == 2851);
    d.run_frame();
    CHECK(!again.resume(read, d) && !again.active());

    // A very long game keeps a bounded number of keys.
    FakeBoard e;
    ae::ReplayRecorder longer;
    longer.begin(e, true);
    for (uint32_t i = 0; i < ae::ReplayRecorder::kMaxKeys * ae::ReplayRecorder::kKeyFrames * 3; ++i)
        record_frame(longer, e, rules, {});
    const ae::Replay l = longer.finish(e);
    CHECK(l.keys.size() <= ae::ReplayRecorder::kMaxKeys + 1 && l.keys.front().at == 0);
}

void test_folder() {
    const fs::path dir = fs::temp_directory_path() / ("ae_replay_" + std::to_string(std::random_device{}()));
    FakeBoard b;
    ae::ReplayRecorder rec;
    rec.begin(b, true);
    record_frame(rec, b, {}, {});
    ae::Replay r = rec.finish(b);
    r.date = "2026-12-23 17:05";
    auto store = [&](int score, bool rewound = false) {
        r.score[0] = score;
        r.rewound = rewound;
        CHECK(!ae::store_replay(dir, r, 3).empty());
    };
    auto scores = [&] {
        std::vector<int> v;
        for (const auto& f : ae::list_replays(dir, "fake")) v.push_back(f.info.best_score());
        return v;
    };
    for (int s : {100, 400, 200, 300, 50}) store(s);
    CHECK((scores() == std::vector<int>{400, 300, 200, 50})); // the three best, and the last game
    store(9000, true);                                        // rewound: only kept as the last game
    CHECK((scores() == std::vector<int>{9000, 400, 300, 200}));
    CHECK(ae::latest_replay(ae::list_replays(dir, "fake")) == 0);
    r.date = "2026-12-23 16:00"; // the clock was set back
    store(10);
    CHECK((scores() == std::vector<int>{400, 300, 200, 10}));
    CHECK(ae::latest_replay(ae::list_replays(dir, "fake")) == 3);
    CHECK(ae::list_replays(dir, "other").empty());
    { std::ofstream(dir / "junk.aereplay") << "junk"; }
    CHECK(scores().size() == 4);
    std::error_code ec;
    fs::remove_all(dir, ec);
}

void test_game(const std::string& id, const std::string& rom) {
    const ae::GameEntry* g = ae::find_game(id);
    if (!g || !g->available()) {
        std::printf("no game %s\n", id.c_str());
        ++g_failed;
        return;
    }
    std::unique_ptr<ae::Board> b = g->make();
    CHECK(b->load_roms(rom).ok);
    if (g_failed) return;
    b->reset();
    for (int i = 0; i < 1800 && b->booting(); ++i) b->run_frame();
    ae::Launcher launcher;
    launcher.request(1, b->missions() ? 0 : -1);
    for (int i = 0; i < 3000 && !b->game_running(); ++i) {
        ae::Inputs in;
        launcher.drive(*b, in);
        b->inputs = in;
        b->run_frame();
    }
    CHECK(b->game_running());

    std::mt19937 rng(3);
    ae::ReplayRecorder rec;
    rec.begin(*b, true);
    ae::RewindBuffer back;
    back.set_capacity(400);
    ae::ReplayRules rules;
    ae::Inputs in;
    std::vector<float> sound(2 * 1300);
    int highest = 0;
    for (int i = 0; i < 12000 && b->game_running(); ++i) {
        if (i % 12 == 0) in = random_inputs(rng);
        record_frame(rec, *b, rules, in);
        b->mix_sound(sound.data(), 800, 48000);
        back.push(b->save_state());
        if (i == 1000)
            for (int k = 0; k < 350; ++k) {
                const auto* s = back.step_back();
                CHECK(s && b->load_state(*s));
                rec.rewound_to(*b);
            }
        highest = std::max(highest, b->score(0));
    }
    const ae::Replay r = rec.finish(*b);
    const std::vector<uint8_t> file = r.serialize(), end = b->save_state();
    ae::Replay read;
    CHECK(ae::Replay::parse(file, read));

    // Another board, just powered on; its sound mixed at another pace.
    std::unique_ptr<ae::Board> c = g->make();
    CHECK(c->load_roms(rom).ok);
    c->reset();
    ae::ReplayPlayer p;
    CHECK(p.start(read, *c));
    auto run = [&](uint32_t to) {
        while (p.position() < to) {
            c->inputs = p.inputs();
            c->run_frame();
            c->mix_sound(sound.data(), 1200, 48000);
            if (p.after_frame(*c)) std::printf("%s: strayed at frame %u\n", id.c_str(), p.position());
        }
    };
    run(p.length());
    CHECK(p.corrections() == 0);
    CHECK(c->score(0) == b->score(0) && c->lives() == b->lives() && ae::picture_hash(*c) == ae::picture_hash(*b));
    CHECK(p.jump(p.length() / 2, *c));
    run(p.length());
    CHECK(p.corrections() == 0 && ae::picture_hash(*c) == ae::picture_hash(*b));
    std::printf("%s: %u frames, score %d, %zu keys, %zu bytes, state %s\n", id.c_str(), r.frames(), highest, r.keys.size(),
                file.size(), c->save_state() == end ? "identical" : "differs outside the picture");
}

} // namespace

int main(int argc, char** argv) {
    if (argc == 3) {
        test_game(argv[1], argv[2]);
    } else {
        test_inputs();
        test_rules();
        test_fake();
        test_folder();
    }
    std::printf(g_failed ? "%d failure(s)\n" : "replay tests passed\n", g_failed);
    return g_failed ? 1 : 0;
}
