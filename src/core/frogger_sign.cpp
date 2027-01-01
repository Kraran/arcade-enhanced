#include "core/frogger_sign.h"

#include "core/blast_paint.h"
#include "core/game_text.h"
#include "core/konami_letters.h"
#include "core/sign_letters.h"

#include <algorithm>
#include <cmath>

namespace ae {

using namespace blast_paint;

namespace {

constexpr int kW = Frogger::kScreenWidth;
constexpr int kLeft = 2, kRight = 30; // the tiles in sight

// What the program writes, where, and the sign's words: en fr es pt de it da nl no pl ru sv tr.
struct Words {
    FroggerSign::Message is;
    int row, column;
    std::string_view own; // '#' is any digit
    const char* tr;
};
constexpr Words kWords[] = {
    {FroggerSign::Message::GameOver, 16, 12, "GAME OVER",
     "GAME OVER|FIN DE PARTIE|FIN DEL JUEGO|FIM DE JOGO|SPIELENDE|FINE PARTITA|SPIL SLUT|SPEL VOORBIJ|SPILL SLUTT|KONIEC GRY|КОНЕЦ ИГРЫ|SPELET SLUT|OYUN BİTTİ"},
    {FroggerSign::Message::TimeOver, 17, 13, "TIME OVER",
     "TIME OVER|TEMPS ÉCOULÉ|TIEMPO AGOTADO|TEMPO ESGOTADO|ZEIT ABGELAUFEN|TEMPO SCADUTO|TIDEN ER GÅET|TIJD OM|TIDEN ER UTE|KONIEC CZASU|ВРЕМЯ ВЫШЛО|TIDEN ÄR UTE|SÜRE BİTTİ"},
    {FroggerSign::Message::Time, 17, 13, "TIME ##", "TIME ##|TEMPS ##|TIEMPO ##|TEMPO ##|ZEIT ##|TEMPO ##|TID ##|TIJD ##|TID ##|CZAS ##|ВРЕМЯ ##|TID ##|SÜRE ##"},
    {FroggerSign::Message::Start, 17, 14, "START", "START|DÉPART|ADELANTE|COMECE|START|VIA|START|START|START|START|СТАРТ|START|BAŞLA"},
};

// The sign, in game pixels from its top left corner.
constexpr float kPlank = 12.5f, kMargin = 7.5f, kLetters = 9.2f, kFoot = 9.5f, kGap = 0.35f; // kFoot: that of the letters
constexpr float kMostWide = 130.0f;
constexpr int kFine = 3; // drawn that much finer, then averaged

float grain(int x, int y) {
    uint32_t h = uint32_t(x) * 374761393u + uint32_t(y) * 668265263u + 97u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return float((h ^ (h >> 16)) >> 8) / float(1 << 24);
}
float smooth_grain(float x, float y) {
    const int i = int(std::floor(x)), j = int(std::floor(y));
    float u = x - float(i), v = y - float(j);
    u = u * u * (3.0f - 2.0f * u);
    v = v * v * (3.0f - 2.0f * v);
    const float a = grain(i, j), b = grain(i + 1, j), c = grain(i, j + 1), d = grain(i + 1, j + 1);
    return a + (b - a) * u + (c - a + (a - b - c + d) * u) * v;
}

// As the program wrote it, from left to right.
uint8_t tile_at(const Frogger& s, int row, int column) { return s.peek(uint16_t(0xA800 + (31 - column) * 32 + row)); }
bool same_letter(uint8_t tile, char own) { return own == '#' ? tile <= 9 : tile == konami_tile(char32_t(own)); }

uint32_t scale(uint32_t c, uint32_t much) { // out of 255; no top byte
    much += much >> 7;
    return ((c & 0xFF00FFu) * much >> 8 & 0xFF00FFu) | ((c & 0xFF00u) * much >> 8 & 0xFF00u);
}

// The dots inside the letters, `s` of them a game pixel.
std::vector<uint8_t> painted(const std::u32string& text, int w, int h, float s) {
    std::vector<uint8_t> out(size_t(w) * size_t(h), 0);
    float at = kMargin;
    for (const char32_t c : text) {
        if (c == U' ') {
            at += 0.32f * kLetters;
            continue;
        }
        const SignLetter letter = sign_letter(c);
        for (int y = 0; y < h; ++y) {
            const float v = (kFoot - (float(y) + 0.5f) / s) / kLetters;
            std::vector<std::pair<float, int>> cuts;
            for (const auto& ring : letter.rings)
                for (size_t k = 0; k < ring.size(); ++k) {
                    const SignPoint a = ring[k], b = ring[(k + 1) % ring.size()];
                    if ((a.y <= v) != (b.y <= v)) cuts.push_back({(at + (a.x + (b.x - a.x) * (v - a.y) / (b.y - a.y)) * kLetters) * s, a.y <= v ? 1 : -1});
                }
            std::sort(cuts.begin(), cuts.end());
            for (size_t k = 0, turns = 0; k + 1 < cuts.size(); ++k) {
                turns += size_t(cuts[k].second); // goes round through 0
                if (!turns) continue;
                const int from = std::max(0, int(std::lround(cuts[k].first))), to = std::min(w, int(std::lround(cuts[k + 1].first)));
                for (int x = from; x < to; ++x) out[size_t(y) * size_t(w) + size_t(x)] = 1;
            }
        }
        at += letter.width * kLetters + kGap;
    }
    return out;
}

} // namespace

std::u32string FroggerSign::words(Message m, int number, int lang) {
    for (const Words& w : kWords) {
        if (w.is != m) continue;
        std::u32string text = utf8_to_u32(translation(w.tr, std::clamp(lang, 0, kGameLanguageCount - 1)));
        int tens = 10;
        for (char32_t& c : text)
            if (c == U'#') {
                c = char32_t(U'0' + number / tens % 10);
                tens = 1;
            }
        return text;
    }
    return {};
}

float FroggerSign::width(const std::u32string& text) {
    float w = 2.0f * kMargin - kGap;
    for (const char32_t c : text) w += c == U' ' ? 0.32f * kLetters : sign_letter(c).width * kLetters + kGap;
    return w;
}

std::vector<std::string> FroggerSign::problems() {
    std::vector<std::string> out;
    for (const Words& w : kWords) {
        const std::string_view all(w.tr);
        if (std::count(all.begin(), all.end(), '|') != kGameLanguageCount - 1) out.push_back(std::string(w.own) + ": translations");
        for (int lang = 0; lang < kGameLanguageCount; ++lang) {
            const std::u32string text = words(w.is, 48, lang);
            const std::string name = std::string(w.own) + ", language " + std::to_string(lang);
            if (text.empty() || width(text) > kMostWide) out.push_back(name + ": length");
            for (const char32_t c : text)
                if (c != U' ' && sign_letter(c).width <= 0.0f) out.push_back(name + ": letter");
        }
    }
    return out;
}

FroggerSign::Message FroggerSign::written(const Frogger& s, int& number) {
    for (const Words& w : kWords) {
        const int size = int(w.own.size());
        int digits = 0;
        bool same = !is_konami_letter(tile_at(s, w.row, w.column - 1)) && !is_konami_letter(tile_at(s, w.row, w.column + size));
        for (int k = 0; k < size && same; ++k) {
            const uint8_t t = tile_at(s, w.row, w.column + k);
            same = same_letter(t, w.own[size_t(k)]);
            if (w.own[size_t(k)] == '#') digits = digits * 10 + t;
        }
        if (!same) continue;
        if (w.is == Message::Time) number = digits;
        return w.is;
    }
    return Message::None;
}

void FroggerSign::update(const Frogger& s, bool follows) {
    int number = 0;
    const Message now = written(s, number);
    const double f = double(s.frame_count());
    for (int r = 0; r < kRows; ++r) {
        // All of its letters are a message's, even when the board has begun to rub it out.
        bool ours = false;
        for (const Words& w : kWords) {
            bool all = w.row == kFirstRow + r;
            for (int c = kLeft; c < kRight && all; ++c) {
                const uint8_t t = tile_at(s, kFirstRow + r, c);
                const int at = c - w.column;
                all = !is_konami_letter(t) || (at >= 0 && at < int(w.own.size()) && same_letter(t, w.own[size_t(at)]));
            }
            ours = ours || all;
        }
        bool letters = false;
        for (int c = kLeft; c < kRight; ++c) letters = letters || is_konami_letter(tile_at(s, kFirstRow + r, c));
        taken_[size_t(r)] = ours || !letters;
    }
    if (now != Message::None) {
        if (!follows || !there_ || now != message_ || number != number_) since_ = follows ? f : -1e9; // another one: a new sign
        message_ = now;
        number_ = number;
        there_ = true;
    } else if (there_ || !follows) {
        there_ = false;
        since_ = follows ? f : -1e9;
    }
    lang_ = s.own_texts() ? 0 : s.text_language();
}

float FroggerSign::up(double t) const {
    if (message_ == Message::None) return 0.0f;
    const float age = float(std::clamp(t - since_ + 1.0, 0.0, 1000.0));
    if (there_) {
        const float u = std::min(1.0f, age / kRise) - 1.0f;
        return 1.0f + 2.2f * u * u * u + 1.2f * u * u; // a little too high, then back
    }
    const float u = std::min(1.0f, age / kSink);
    return 1.0f - u * u;
}

void FroggerSign::make(int k) {
    if (made_ == message_ && made_number_ == number_ && made_lang_ == lang_ && k_ == k) return;
    made_ = message_;
    made_number_ = number_;
    made_lang_ = lang_;
    k_ = k;
    const std::u32string text = words(message_, number_, lang_);
    const float wide = width(text), s = float(k * kFine);
    wide_ = int(std::ceil(wide)) * k;
    high_ = kHigh * k;
    const int w = wide_ * kFine, h = high_ * kFine;
    const std::vector<uint8_t> ink = painted(text, w, h, s);
    const auto inked = [&](int x, int y) { return x >= 0 && y >= 0 && x < w && y < h && ink[size_t(y) * size_t(w) + size_t(x)]; };

    const bool alarm = message_ == Message::TimeOver; // a sign painted red
    const Rgb paint = alarm ? Rgb{255.0f, 241.0f, 216.0f} : message_ == Message::Start ? Rgb{200.0f, 244.0f, 122.0f} : message_ == Message::Time ? Rgb{255.0f, 224.0f, 112.0f} : Rgb{255.0f, 245.0f, 220.0f};
    const float post = std::max(8.0f, wide * 0.16f);
    // What is at a place, in game pixels; false: nothing.
    const auto look = [&](int i, int j, Rgb& c) {
        const float x = (float(i) + 0.5f) / s, y = (float(j) + 0.5f) / s;
        const float top = 0.25f + 0.65f * smooth_grain(x / 6.0f, 3.5f), end = kPlank - 0.25f - 0.65f * smooth_grain(x / 7.0f, 9.5f);
        const float side = 0.2f + 0.5f * std::abs(y - 4.0f) / 4.0f + 0.5f * smooth_grain(y / 1.3f, x < wide / 2.0f ? 20.5f : 30.5f);
        if (y < top || y > end || x < side || x > wide - side) { // its posts, in its shadow under it
            const float off = std::min(std::abs(x - post), std::abs(x - (wide - post)));
            if (off > 1.4f || y < end) return false;
            const float lit = 0.75f + 0.35f * smooth_grain(x * 3.0f, y / 5.0f) - 0.2f * off;
            c = mix({40.0f, 24.0f, 12.0f}, {126.0f, 82.0f, 46.0f}, std::clamp((y - end) / 1.6f, 0.15f, 1.0f) * lit);
            return true;
        }
        // The grain goes along the plank, around a few knots.
        const float bend = y + 0.9f * smooth_grain(x / 11.0f, y / 5.0f);
        float v = 0.60f + 0.26f * smooth_grain(x / 16.0f, bend * 2.3f) + 0.16f * smooth_grain(x / 5.0f, bend * 6.0f) - 0.10f * std::abs(y / kPlank - 0.35f);
        const float vein = smooth_grain(x / 22.0f, bend * 1.6f + 40.0f);
        v -= 0.16f * std::max(0.0f, 1.0f - std::abs(vein - 0.5f) * 14.0f);
        v += 0.28f * std::max(0.0f, 1.0f - (y - top) / 0.55f) - 0.34f * std::max(0.0f, 1.0f - (end - y) / 0.9f) - 0.18f * std::max(0.0f, 1.0f - std::min(x - side, wide - side - x) / 0.5f);
        c = alarm ? Rgb{214.0f * v, 42.0f * v, 24.0f * v} : Rgb{184.0f * v, 121.0f * v, 68.0f * v};
        for (const float nx : {3.0f, wide - 3.0f}) // the nails
            for (const float ny : {2.9f, kPlank - 2.9f}) {
                const float dx = x - nx, dy = y - ny, d = dx * dx + dy * dy;
                if (d < 0.75f * 0.75f) c = mix({56.0f, 50.0f, 47.0f}, {214.0f, 210.0f, 200.0f}, std::clamp(1.0f - std::hypot(dx + 0.22f, dy + 0.25f) / 0.6f, 0.0f, 1.0f));
                else if (d < 1.15f * 1.15f) c = mix(c, {20.0f, 10.0f, 6.0f}, 0.45f);
            }
        // The letters are carved, then painted: dark above, lit below.
        const int cut = int(std::lround(0.36f * s));
        if (inked(i, j)) c = mix(paint, {c.r, c.g, c.b}, 0.10f + 0.16f * smooth_grain(x * 1.5f, y * 4.0f));
        else if (inked(i + cut, j + cut)) c = mix(c, {26.0f, 12.0f, 6.0f}, 0.82f);
        else if (inked(i - cut, j - cut)) c = mix(c, {255.0f, 214.0f, 160.0f}, 0.4f);
        return true;
    };
    dots_.assign(size_t(wide_) * size_t(high_), 0);
    letter_.assign(dots_.size(), 0);
    for (int y = 0; y < high_; ++y)
        for (int x = 0; x < wide_; ++x) {
            uint32_t a = 0, r = 0, g = 0, b = 0;
            for (int j = 0; j < kFine; ++j)
                for (int i = 0; i < kFine; ++i)
                    if (Rgb c; look(x * kFine + i, y * kFine + j, c)) a += 255, r += clip(c.r), g += clip(c.g), b += clip(c.b);
            letter_[size_t(y) * size_t(wide_) + size_t(x)] = inked(x * kFine + kFine / 2, y * kFine + kFine / 2);
            constexpr uint32_t n = kFine * kFine;
            dots_[size_t(y) * size_t(wide_) + size_t(x)] = a / n << 24 | r / n << 16 | g / n << 8 | b / n;
        }
}

void FroggerSign::paint(double t, int k, FroggerGarden& garden, std::vector<uint32_t>& out, uint32_t mark, uint32_t text) {
    const float high = up(t);
    if (high <= 0.0f) return;
    make(k);
    const int w = kW * k, left = (w - wide_) / 2, top = int(std::lround((float(kGround) - float(kGround - kTop) * high) * float(k))), ground = kGround * k;
    // Its shadow, as the others' (FroggerMotion): a pixel to the right, two below.
    for (int pass = 0; pass < 2; ++pass)
        for (int y = 0; y < high_; ++y) {
            const int line = top + y + (pass ? 0 : 2 * k);
            if (line >= ground) break;
            for (int x = 0; x < wide_; ++x) {
                const uint32_t c = dots_[size_t(y) * size_t(wide_) + size_t(x)];
                if (!c) continue;
                uint32_t& to = out[size_t(line) * size_t(w) + size_t(left + x + (pass ? 0 : k))];
                to = pass ? ((c & 0xFFFFFFu) + scale(to, 255 - (c >> 24))) | (c >> 31 ? letter_[size_t(y) * size_t(wide_) + size_t(x)] ? text : mark : 0u) : scale(to, 255 - (c >> 24) * 9 / 16);
            }
        }
    garden.paint_front(t, k, left, left + wide_ + k, out);
}

} // namespace ae
