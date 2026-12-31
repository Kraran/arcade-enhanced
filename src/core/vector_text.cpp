#include "core/vector_text.h"

#include <algorithm>

namespace ae {

namespace {

// Cyrillic capitals without a Latin twin: polylines through points of a
// grid 4 wide and 6 high (two digits each, x then y from the bottom left).
struct Strokes {
    char32_t c;
    const char* s;
};
constexpr Strokes kCyrillic[] = {
    {U'Б', "460600404303"},
    {U'Г', "000646"},
    {U'Д', "00014140 11163631"},
    {U'Ж', "0046 4006 2026"},
    {U'З', "06464000 1343"},
    {U'И', "06004640"},
    {U'Й', "05004540 1636"},
    {U'Л', "0011164640"},
    {U'П', "00064640"},
    {U'У', "060343 464000"},
    {U'Ф', "0545420205 2026"},
    {U'Ц', "060131 36314140"},
    {U'Ч', "060343 4640"},
    {U'Ш', "06004046 2620"},
    {U'Щ', "06014146 2621 4140"},
    {U'Ъ', "061610404313"},
    {U'Ы', "0600202303 4640"},
    {U'Ь', "0600404303"},
    {U'Э', "063645413000 1343"},
    {U'Ю', "0006 0313 1646401016"},
    {U'Я', "4046060343 2300"},
};

const char* strokes(char32_t c) {
    for (const Strokes& s : kCyrillic)
        if (s.c == c) return s.s;
    return nullptr;
}

constexpr int kPad = 48;              // blank cells around a text, for a longer translation
constexpr int kAtX = 256, kAtY = 512; // where a letter is drawn to know it

} // namespace

bool VectorText::has_letter(char32_t c) {
    c = latin_twin(c);
    return c == U' ' || c == U'#' || (c >= U'0' && c <= U'9') || (c >= U'A' && c <= U'Z') || strokes(c);
}

void VectorText::set_font(const Letters& letters, Dvg::Reader read, const void* ctx) {
    letter_of_.clear();
    drawing_of_.clear();
    sizes_.clear();
    for (size_t i = 0; i < letters.size(); ++i) {
        const char32_t c = i == 0 ? U' ' : i <= 10 ? U'0' + char32_t(i - 1) : U'A' + char32_t(i - 11);
        letter_of_[letters[i]] = c; // O after 0, S after 5
        drawing_of_[c] = letters[i];
    }
    memory_.resize(0x2000);
    for (size_t i = 0; i < memory_.size(); ++i) memory_[i] = read(ctx, uint16_t(i));
}

const VectorText::Size& VectorText::size_of(int scale) {
    const auto known = sizes_.find(scale);
    if (known != sizes_.end()) return known->second;
    Size& size = sizes_[scale];
    // Each letter drawn alone by the generator, in the RAM's place.
    std::vector<uint8_t> mem = memory_;
    for (const auto& [c, drawing] : drawing_of_) {
        const uint16_t list[] = {uint16_t(0xA000 | kAtY), uint16_t(scale << 12 | kAtX), uint16_t(0xC000 | drawing),
                                 uint16_t(0xC000 | drawing), 0xB000};
        for (size_t i = 0; i < std::size(list); ++i) {
            mem[2 * i] = uint8_t(list[i]);
            mem[2 * i + 1] = uint8_t(list[i] >> 8);
        }
        VectorList lines;
        std::vector<DvgCall> calls;
        Dvg().run([](const void* ctx, uint16_t off) { return (*static_cast<const std::vector<uint8_t>*>(ctx))[off & 0x1FFF]; },
                  &mem, lines, &calls);
        if (calls.size() < 2) continue;
        if (c == U' ') size.advance = calls[1].x - calls[0].x;
        lines.resize(std::min(lines.size(), calls[1].line));
        for (VectorLine& l : lines) l.x0 -= kAtX, l.x1 -= kAtX, l.y0 -= kAtY, l.y1 -= kAtY;
        size.glyphs[c].lines = std::move(lines);
    }
    // The Cyrillic ones in the box and the light of an H.
    float w = 0.0f, h = 0.0f, light = 0.5f;
    for (const VectorLine& l : size.glyphs[U'H'].lines) {
        w = std::max({w, l.x0, l.x1});
        h = std::max({h, l.y0, l.y1});
        light = l.intensity;
    }
    for (const Strokes& s : kCyrillic) {
        Glyph& g = size.glyphs[s.c];
        for (const char* p = s.s; *p && p[1];) {
            if (p[2] == '\0') break;
            if (p[2] == ' ') {
                p += 3;
                continue;
            }
            auto x = [&](const char* q) { return float(*q - '0') * w / 4.0f; };
            auto y = [&](const char* q) { return float(*q - '0') * h / 6.0f; };
            g.lines.push_back({x(p), y(p + 1), x(p + 2), y(p + 3), light, 0xFFFFFF});
            p += 2;
        }
    }
    return size;
}

// Letters one after the other: called from the same place of the list, at
// the same size, each where the one before ends.
std::vector<VectorText::Run> VectorText::runs(const std::vector<DvgCall>& calls) const {
    std::vector<Run> out;
    int advance = 0;
    size_t before = 0; // the last letter, plus one
    for (size_t i = 0; i < calls.size(); ++i) {
        const auto letter = letter_of_.find(calls[i].target);
        if (letter == letter_of_.end()) continue;
        bool follows = false;
        if (before) {
            const DvgCall &a = calls[before - 1], &b = calls[i];
            const int step = b.x - a.x;
            follows = a.origin == b.origin && a.scale == b.scale && a.y == b.y && step > 0 && step < 128 &&
                      (out.back().text.size() == 1 || step == advance);
            if (follows) advance = step;
        }
        if (!follows) out.push_back({i, i, {}});
        out.back().last = i;
        out.back().text.push_back(letter->second);
        before = i + 1;
    }
    return out;
}

std::vector<std::string> VectorText::read(const std::vector<DvgCall>& calls) const {
    std::vector<std::string> out;
    for (const Run& r : runs(calls)) {
        std::string& plain = out.emplace_back();
        for (const char32_t c : r.text) plain += char(c);
    }
    return out;
}

void VectorText::translate(VectorList& lines, const std::vector<DvgCall>& calls, std::span<const GamePhrase> phrases,
                           int lang, int left, int right) {
    if (lang <= kGameEnglish || lang >= kGameLanguageCount || letter_of_.empty()) return;
    // The new lines, and those they take the place of, in the list's order.
    struct Change {
        size_t from, to;
        VectorList lines;
    };
    std::vector<Change> changes;
    for (const Run& r : runs(calls)) {
        std::u32string row(size_t(kPad), U' ');
        row += r.text;
        row.append(size_t(kPad), U' ');
        const DvgCall& at = calls[r.first];
        const std::vector<TextPlacement> found = translate_row(row, phrases, lang);
        if (found.empty()) continue;
        const Size& size = size_of(at.scale);
        if (size.advance <= 0) continue;
        // The run's calls, but the letters only (others may come between).
        std::vector<size_t> cell;
        for (size_t i = r.first; i <= r.last; ++i)
            if (letter_of_.count(calls[i].target)) cell.push_back(i);
        for (const TextPlacement& tp : found) {
            // The whole of it in the picture.
            const int first = tp.start - kPad, n = int(tp.text.size());
            int x = at.x + first * size.advance;
            x = std::max(std::min(x, right - n * size.advance), left);
            VectorList made;
            for (int k = 0; k < n; ++k) {
                const auto g = size.glyphs.find(latin_twin(tp.text[size_t(k)]));
                if (g == size.glyphs.end()) continue;
                for (VectorLine l : g->second.lines) {
                    const float dx = float(x + k * size.advance), dy = float(at.y);
                    l.x0 += dx, l.x1 += dx, l.y0 += dy, l.y1 += dy;
                    l.origin = at.origin;
                    made.push_back(l);
                }
            }
            for (int c = std::max(0, tp.clear_from - kPad); c < tp.clear_to - kPad && c < int(cell.size()); ++c) {
                const DvgCall& call = calls[cell[size_t(c)]];
                const auto g = size.glyphs.find(letter_of_.at(call.target));
                const size_t count = g == size.glyphs.end() ? 0 : g->second.lines.size();
                changes.push_back({call.line, std::min(call.line + count, lines.size()), std::move(made)});
                made.clear();
            }
        }
    }
    if (changes.empty()) return;
    std::stable_sort(changes.begin(), changes.end(), [](const Change& a, const Change& b) { return a.from < b.from; });
    VectorList out;
    out.reserve(lines.size() + 64);
    size_t done = 0;
    for (const Change& c : changes) {
        if (c.from > done) out.insert(out.end(), lines.begin() + long(done), lines.begin() + long(c.from));
        out.insert(out.end(), c.lines.begin(), c.lines.end());
        done = std::max(done, c.to);
    }
    out.insert(out.end(), lines.begin() + long(std::min(done, lines.size())), lines.end());
    lines.swap(out);
}

} // namespace ae
