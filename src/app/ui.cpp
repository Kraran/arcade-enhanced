#include "ui.h"

#include "assets.h"
#include "lang.h"
#include "settings.h"

#include <cmath>
#include <vector>

namespace ae {

namespace {

constexpr float kPi = 3.14159265358979f;

const char* font_file(FontFile f) {
    switch (f) {
    case FontFile::Orbitron: return "Orbitron-ExtraBold";
    case FontFile::Rajdhani: return "Rajdhani-SemiBold";
    case FontFile::Bebas: return "BebasNeue-Regular";
    case FontFile::Teko: return "Teko-SemiBold";
    case FontFile::PressStart: return "PressStart2P-Regular";
    case FontFile::VT323: return "VT323-Regular";
    default: return "";
    }
}

TTF_Font* open_blob(const char* name, float px) {
    const assets::Blob* b = assets::find(name);
    if (!b) {
        SDL_Log("font missing: %s", name);
        return nullptr;
    }
    SDL_IOStream* io = SDL_IOFromConstMem(b->data, b->size);
    TTF_Font* font = TTF_OpenFontIO(io, true, std::max(6.0f, std::round(px)));
    if (!font) SDL_Log("font %s: %s", name, SDL_GetError());
    return font;
}

// A font in the same spirit for the letters a theme font lacks (Cyrillic,
// some Polish and Turkish letters), scaled to the same capital height.
struct Fallback {
    const char* name;
    float scale;
};
Fallback fallback_of(FontFile f) {
    switch (f) {
    case FontFile::Orbitron: return {"RussoOne-Regular", 1.03f};
    case FontFile::Bebas: return {"RussoOne-Regular", 1.0f};
    case FontFile::Rajdhani: return {"Exo2-SemiBold", 0.93f};
    case FontFile::Teko: return {"Oswald-Medium", 0.79f};
    case FontFile::VT323: return {"PressStart2P-Regular", 0.52f};
    default: return {nullptr, 1.0f};
    }
}

// Appends one code point as UTF-8.
void put_utf8(std::string& out, uint32_t cp) {
    if (cp < 0x80) {
        out += char(cp);
    } else if (cp < 0x800) {
        out += char(0xC0 | (cp >> 6));
        out += char(0x80 | (cp & 0x3F));
    } else {
        out += char(0xE0 | (cp >> 12));
        out += char(0x80 | ((cp >> 6) & 0x3F));
        out += char(0x80 | (cp & 0x3F));
    }
}

// Capitals for the scripts the interface languages use: Latin-1, Latin
// Extended-A (Polish, Turkish, Czech...) and Cyrillic. Turkish has its own
// dotted capital I.
std::string upper_utf8(const std::string& s, bool turkish) {
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size();) {
        unsigned char c = static_cast<unsigned char>(s[i]);
        uint32_t cp;
        size_t len;
        if (c < 0x80) { cp = c; len = 1; }
        else if ((c & 0xE0) == 0xC0 && i + 1 < s.size()) { cp = ((c & 0x1Fu) << 6) | (s[i + 1] & 0x3Fu); len = 2; }
        else if ((c & 0xF0) == 0xE0 && i + 2 < s.size()) {
            cp = ((c & 0x0Fu) << 12) | ((s[i + 1] & 0x3Fu) << 6) | (s[i + 2] & 0x3Fu);
            len = 3;
        } else { out += s.substr(i); break; }
        if (cp == 'i' && turkish) cp = 0x130;
        else if (cp >= 'a' && cp <= 'z') cp -= 0x20;
        else if (cp >= 0xE0 && cp <= 0xFE && cp != 0xF7) cp -= 0x20;
        else if (cp == 0xFF) cp = 0x178;
        else if (cp == 0x131) cp = 'I'; // dotless i
        else if ((cp >= 0x100 && cp <= 0x137) || (cp >= 0x14A && cp <= 0x177)) cp &= ~1u;
        else if ((cp >= 0x139 && cp <= 0x148) || (cp >= 0x179 && cp <= 0x17E)) cp -= (cp & 1u) ? 0 : 1;
        else if (cp >= 0x430 && cp <= 0x44F) cp -= 0x20;
        else if (cp >= 0x450 && cp <= 0x45F) cp -= 0x50;
        put_utf8(out, cp);
        i += len;
    }
    return out;
}

SDL_Vertex vtx(float x, float y, SDL_FColor c) { return SDL_Vertex{{x, y}, c, {0, 0}}; }

} // namespace

// ---------------------------------------------------------------- setup

bool Ui::init(SDL_Renderer* renderer) {
    r_ = renderer;
    if (!TTF_Init()) {
        SDL_Log("TTF_Init: %s", SDL_GetError());
        return false;
    }
    engine_ = TTF_CreateRendererTextEngine(renderer);
    theme_ = &theme(0);
    return engine_ != nullptr;
}

void Ui::shutdown() {
    for (auto& [k, v] : pictures_) if (v) SDL_DestroyTexture(v);
    pictures_.clear();
    clear_cache();
    close_fonts();
    if (engine_) TTF_DestroyRendererTextEngine(engine_);
    engine_ = nullptr;
    TTF_Quit();
}

void Ui::configure(int theme_index, float scale) {
    scale = std::max(0.3f, scale);
    if (theme_index == theme_index_ && std::fabs(scale - scale_) < 0.01f) return;
    theme_index_ = theme_index;
    scale_ = scale;
    theme_ = &theme(theme_index);
    clear_cache();
    close_fonts();
    const ThemeType& t = theme_->type;
    fonts_[size_t(Font::Title)] = open_font(t.title_font, t.title_px * scale);
    fonts_[size_t(Font::Heading)] = open_font(t.title_font, t.heading_px * scale);
    fonts_[size_t(Font::Body)] = open_font(t.body_font, t.body_px * scale);
    fonts_[size_t(Font::Small)] = open_font(t.body_font, t.small_px * scale);
    fonts_[size_t(Font::Score)] = open_font(t.score_font, t.score_px * scale);
    symbol_[0] = open_font(FontFile::Rajdhani, 25 * scale);
}

TTF_Font* Ui::open_font(FontFile f, float px) {
    TTF_Font* font = open_blob(font_file(f), px);
    const Fallback fb = fallback_of(f);
    if (font && fb.name) {
        if (TTF_Font* extra = open_blob(fb.name, px * fb.scale)) {
            TTF_AddFallbackFont(font, extra);
            fallbacks_.push_back(extra);
        }
    }
    return font;
}

void Ui::close_fonts() {
    for (auto*& f : fonts_) if (f) { TTF_CloseFont(f); f = nullptr; }
    for (auto*& f : symbol_) if (f) { TTF_CloseFont(f); f = nullptr; }
    for (auto& [k, f] : scaled_fonts_) if (f) TTF_CloseFont(f);
    scaled_fonts_.clear();
    for (auto& [k, f] : ink_fonts_) if (f) TTF_CloseFont(f);
    ink_fonts_.clear();
    for (TTF_Font* f : fallbacks_) TTF_CloseFont(f);
    fallbacks_.clear();
}

void Ui::clear_cache() {
    for (auto& [k, v] : cache_) TTF_DestroyText(v);
    cache_.clear();
}

// ---------------------------------------------------------------- text

TTF_Text* Ui::cached(Font f, const std::string& s, int wrap) {
    TTF_Font* font = f == Font::Count ? symbol_[0] : fonts_[size_t(f)];
    if (!font || !engine_ || s.empty()) return nullptr;
    std::string key;
    key.reserve(s.size() + 8);
    key += char('A' + int(f));
    key += std::to_string(wrap);
    key += '\x1f';
    key += s;
    auto it = cache_.find(key);
    if (it != cache_.end()) return it->second;
    if (cache_.size() > 600) clear_cache();
    TTF_Text* t = TTF_CreateText(engine_, font, s.c_str(), 0);
    if (!t) return nullptr;
    if (wrap > 0) TTF_SetTextWrapWidth(t, wrap);
    cache_.emplace(std::move(key), t);
    return t;
}

SDL_FPoint Ui::measure(Font f, const std::string& s) {
    TTF_Text* t = cached(f, s);
    int w = 0, h = 0;
    if (t) TTF_GetTextSize(t, &w, &h);
    return {float(w), float(h)};
}

namespace {
// The string cut into its UTF-8 characters.
std::vector<std::string> utf8_chars(const std::string& s) {
    std::vector<std::string> out;
    for (size_t i = 0; i < s.size();) {
        size_t n = 1;
        const unsigned char b = static_cast<unsigned char>(s[i]);
        if (b >= 0xF0) n = 4;
        else if (b >= 0xE0) n = 3;
        else if (b >= 0xC0) n = 2;
        n = std::min(n, s.size() - i);
        out.push_back(s.substr(i, n));
        i += n;
    }
    return out;
}
bool is_digit(const std::string& ch) { return ch.size() == 1 && ch[0] >= '0' && ch[0] <= '9'; }
} // namespace

float Ui::tabular_width(Font f, const std::string& s) {
    float digit = 0.0f;
    for (char d = '0'; d <= '9'; ++d) digit = std::max(digit, measure(f, std::string(1, d)).x);
    float w = 0.0f;
    for (const std::string& ch : utf8_chars(s)) w += is_digit(ch) ? digit : measure(f, ch).x;
    return w;
}

float Ui::text_tabular(Font f, float x, float y, const std::string& s, Color c, Align a, float max_w) {
    if (s.empty()) return 0.0f;
    const float w = tabular_width(f, s);
    // Too wide for its column: the plain shrinking text is better than overflowing.
    if (max_w > 0.0f && w > max_w) return text_fit(f, x, y, max_w, s, c, a);
    if (a == Align::Center) x -= w / 2.0f;
    else if (a == Align::Right) x -= w;
    float digit = 0.0f;
    for (char d = '0'; d <= '9'; ++d) digit = std::max(digit, measure(f, std::string(1, d)).x);
    for (const std::string& ch : utf8_chars(s)) {
        if (is_digit(ch)) {
            text(f, x + digit / 2.0f, y, ch, c, Align::Center);
            x += digit;
        } else {
            text(f, x, y, ch, c);
            x += measure(f, ch).x;
        }
    }
    return w;
}

float Ui::line_height(Font f) {
    TTF_Font* font = f == Font::Count ? symbol_[0] : fonts_[size_t(f)];
    return font ? float(TTF_GetFontHeight(font)) : 16.0f;
}

float Ui::text(Font f, float x, float y, const std::string& s, Color c, Align a) {
    TTF_Text* t = cached(f, s);
    if (!t) return 0.0f;
    int w = 0, h = 0;
    TTF_GetTextSize(t, &w, &h);
    if (a == Align::Center) x -= float(w) / 2.0f;
    else if (a == Align::Right) x -= float(w);
    glow_text(t, x, y, c);
    TTF_SetTextColor(t, c.r, c.g, c.b, c.a);
    TTF_DrawRendererText(t, std::round(x), std::round(y));
    return float(w);
}

// The theme's halo: four faint copies around the text.
void Ui::glow_text(TTF_Text* t, float x, float y, Color c) {
    const Color g = theme_->decor.text_glow;
    if (g.a == 0 || c.a < 60) return;
    const Color k = g.alpha(float(c.a) / 255.0f);
    TTF_SetTextColor(t, k.r, k.g, k.b, k.a);
    const float o = std::max(1.0f, px(1.6f));
    const float d[4][2] = {{-o, 0}, {o, 0}, {0, -o}, {0, o}};
    for (const auto& q : d) TTF_DrawRendererText(t, std::round(x + q[0]), std::round(y + q[1]));
}

float Ui::text_shadowed(Font f, float x, float y, const std::string& s, Color c, Color shadow, float off, Align a) {
    if (off > 0.0f && shadow.a > 0) text(f, x + off, y + off, s, shadow, a);
    return text(f, x, y, s, c, a);
}

TTF_Font* Ui::scaled_font(Font f, int pct) {
    if (pct >= 100 || f == Font::Count) return f == Font::Count ? symbol_[0] : fonts_[size_t(f)];
    const int key = (int(f) << 8) | pct;
    auto it = scaled_fonts_.find(key);
    if (it != scaled_fonts_.end()) return it->second;
    const ThemeType& t = theme_->type;
    FontFile ff = t.body_font;
    float base = t.body_px;
    switch (f) {
    case Font::Title: ff = t.title_font; base = t.title_px; break;
    case Font::Heading: ff = t.title_font; base = t.heading_px; break;
    case Font::Body: ff = t.body_font; base = t.body_px; break;
    case Font::Small: ff = t.body_font; base = t.small_px; break;
    case Font::Score: ff = t.score_font; base = t.score_px; break;
    default: break;
    }
    TTF_Font* font = open_font(ff, std::max(8.0f, base * scale_ * (float(pct) / 100.0f)));
    scaled_fonts_.emplace(key, font);
    return font;
}

Ui::Ink Ui::ink(FontFile f, int pixels, const std::string& s) {
    Ink ink;
    const auto [it, fresh] = ink_fonts_.try_emplace(int(f) << 16 | pixels, nullptr);
    if (fresh) it->second = open_font(f, float(pixels));
    SDL_Surface* raw = it->second ? TTF_RenderText_Blended(it->second, s.c_str(), 0, {255, 255, 255, 255}) : nullptr;
    SDL_Surface* full = raw ? SDL_ConvertSurface(raw, SDL_PIXELFORMAT_ARGB8888) : nullptr;
    SDL_DestroySurface(raw);
    if (!full) return ink;
    const auto at = [&](int x, int y) { return uint8_t(reinterpret_cast<const uint32_t*>(static_cast<const uint8_t*>(full->pixels) + y * full->pitch)[x] >> 24); };
    int x0 = full->w, y0 = full->h, x1 = -1, y1 = -1;
    for (int y = 0; y < full->h; ++y)
        for (int x = 0; x < full->w; ++x)
            if (at(x, y)) {
                x0 = std::min(x0, x);
                x1 = std::max(x1, x);
                y0 = std::min(y0, y);
                y1 = std::max(y1, y);
            }
    if (x1 >= x0) {
        ink.w = x1 - x0 + 1;
        ink.h = y1 - y0 + 1;
        ink.v.reserve(size_t(ink.w) * size_t(ink.h));
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x) ink.v.push_back(at(x, y));
    }
    SDL_DestroySurface(full);
    return ink;
}

TTF_Text* Ui::cached_scaled(Font f, int pct, const std::string& s) {
    if (pct >= 100) return cached(f, s);
    TTF_Font* font = scaled_font(f, pct);
    if (!font || !engine_ || s.empty()) return nullptr;
    std::string key;
    key.reserve(s.size() + 10);
    key += char('a' + int(f));
    key += std::to_string(pct);
    key += '';
    key += s;
    auto it = cache_.find(key);
    if (it != cache_.end()) return it->second;
    if (cache_.size() > 600) clear_cache();
    TTF_Text* t = TTF_CreateText(engine_, font, s.c_str(), 0);
    if (!t) return nullptr;
    cache_.emplace(std::move(key), t);
    return t;
}

float Ui::text_fit(Font f, float x, float y, float max_w, const std::string& s, Color c, Align a, float ref_h) {
    if (s.empty()) return 0.0f;
    if (max_w <= 0.0f) return text(f, x, y, s, c, a);
    const SDL_FPoint full = measure(f, s);
    if (full.x <= max_w) return text(f, x, y, s, c, a);
    if (ref_h <= 0.0f) ref_h = line_height(f);
    int pct = std::clamp(int(std::floor((max_w / full.x) * 98.0f / 5.0f)) * 5, 50, 95);
    TTF_Text* t = cached_scaled(f, pct, s);
    int w = 0, h = 0;
    if (t) TTF_GetTextSize(t, &w, &h);
    while (t && float(w) > max_w && pct > 50) {
        pct -= 5;
        t = cached_scaled(f, pct, s);
        if (t) TTF_GetTextSize(t, &w, &h);
    }
    std::string clipped;
    if (t && float(w) > max_w) {
        // Extreme case: even at 50% it exceeds max_w, trim cleanly at UTF-8 codepoint boundaries.
        std::string cur = s;
        while (!cur.empty()) {
            cur.pop_back();
            while (!cur.empty() && (static_cast<unsigned char>(cur.back()) & 0xC0) == 0x80) cur.pop_back();
            clipped = cur + "…";
            t = cached_scaled(f, pct, clipped);
            if (!t) break;
            TTF_GetTextSize(t, &w, &h);
            if (float(w) <= max_w) break;
        }
    }
    if (!t) return 0.0f;
    float dx = x;
    if (a == Align::Center) dx -= float(w) / 2.0f;
    else if (a == Align::Right) dx -= float(w);
    const float dy = y + (ref_h - float(h)) / 2.0f;
    glow_text(t, dx, dy, c);
    TTF_SetTextColor(t, c.r, c.g, c.b, c.a);
    TTF_DrawRendererText(t, std::round(dx), std::round(dy));
    return float(w);
}

float Ui::text_fit_shadowed(Font f, float x, float y, float max_w, const std::string& s, Color c, Color shadow,
                            float off, Align a, float ref_h) {
    if (off > 0.0f && shadow.a > 0) text_fit(f, x + off, y + off, max_w, s, shadow, a, ref_h);
    return text_fit(f, x, y, max_w, s, c, a, ref_h);
}

float Ui::paragraph(Font f, float x, float y, float width, const std::string& s, Color c) {
    TTF_Text* t = cached(f, s, int(width));
    if (!t) return 0.0f;
    int w = 0, h = 0;
    TTF_GetTextSize(t, &w, &h);
    if (x > -5000.0f) glow_text(t, x, y, c);
    TTF_SetTextColor(t, c.r, c.g, c.b, c.a);
    TTF_DrawRendererText(t, std::round(x), std::round(y));
    return float(h);
}

std::string Ui::label(const std::string& s) const {
    return theme_->type.upper ? upper_utf8(s, language == kTurkish) : s;
}

const char* Ui::T(const char* fr, const char* en) const { return translate(language, fr, en); }

// ---------------------------------------------------------------- shapes

void Ui::fill(const SDL_FRect& r, Color c) {
    SDL_SetRenderDrawBlendMode(r_, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(r_, c.r, c.g, c.b, c.a);
    SDL_RenderFillRect(r_, &r);
}

void Ui::outline(const SDL_FRect& r, Color c, float t) {
    fill({r.x, r.y, r.w, t}, c);
    fill({r.x, r.y + r.h - t, r.w, t}, c);
    fill({r.x, r.y + t, t, r.h - 2 * t}, c);
    fill({r.x + r.w - t, r.y + t, t, r.h - 2 * t}, c);
}

void Ui::gradient(const SDL_FRect& r, Color top, Color bottom, float skew) { shape_fill(r, top, bottom, skew, 0.0f); }

void Ui::slanted_outline(const SDL_FRect& r, Color c, float t, float skew) { shape_outline(r, c, t, skew, 0.0f); }

namespace {

using Points = std::vector<SDL_FPoint>;

// Outline of a box slanted by skew (top edge shifted right by skew * h,
// bottom edge left), its corners cut or rounded by cut pixels, clockwise on
// screen from the top-left. Convex.
Points shape_points(const SDL_FRect& r, float skew, float cut, Corner style) {
    const float s = skew * r.h;
    cut = std::min(cut, std::min(r.w - s, r.h) * 0.5f);
    Points out;
    if (cut <= 0.0f) {
        out = {{r.x + s, r.y}, {r.x + r.w, r.y}, {r.x + r.w - s, r.y + r.h}, {r.x, r.y + r.h}};
        return out;
    }
    if (style == Corner::Round) {
        // A rounded rectangle as wide as the slanted box, then sheared.
        const float w = r.w - s;
        const int n = std::clamp(int(cut * 0.5f), 4, 12);
        const float cx[4] = {r.x + cut, r.x + w - cut, r.x + w - cut, r.x + cut};
        const float cy[4] = {r.y + cut, r.y + cut, r.y + r.h - cut, r.y + r.h - cut};
        for (int c = 0; c < 4; ++c) {
            const float a0 = kPi * (1.0f + 0.5f * float(c));
            for (int i = 0; i <= n; ++i) {
                const float a = a0 + 0.5f * kPi * float(i) / float(n);
                const float y = cy[c] + std::sin(a) * cut;
                out.push_back({cx[c] + std::cos(a) * cut + skew * (r.y + r.h - y), y});
            }
        }
        return out;
    }
    const SDL_FPoint p[4] = {{r.x + s, r.y}, {r.x + r.w, r.y}, {r.x + r.w - s, r.y + r.h}, {r.x, r.y + r.h}};
    for (int i = 0; i < 4; ++i) {
        const SDL_FPoint a = p[(i + 3) % 4], b = p[i], c = p[(i + 1) % 4];
        auto toward = [&](SDL_FPoint q) {
            const float dx = q.x - b.x, dy = q.y - b.y, len = std::sqrt(dx * dx + dy * dy);
            return len > 0.0f ? SDL_FPoint{b.x + dx / len * cut, b.y + dy / len * cut} : b;
        };
        out.push_back(toward(a));
        out.push_back(toward(c));
    }
    return out;
}

// A box with two pixel steps cut out of each corner, as three overlapping
// rectangles (wide, middle, tall). Not slanted.
void step_rects(const SDL_FRect& r, float cut, SDL_FRect out[3]) {
    const float st = std::max(1.0f, std::round(std::min(cut, std::min(r.w, r.h) * 0.25f) / 2.0f));
    out[0] = {r.x + 2 * st, r.y, r.w - 4 * st, r.h};
    out[1] = {r.x + st, r.y + st, r.w - 2 * st, r.h - 2 * st};
    out[2] = {r.x, r.y + 2 * st, r.w, r.h - 4 * st};
}

SDL_FColor lerp(SDL_FColor a, SDL_FColor b, float k) {
    return {a.r + (b.r - a.r) * k, a.g + (b.g - a.g) * k, a.b + (b.b - a.b) * k, a.a + (b.a - a.a) * k};
}

} // namespace

void Ui::shape_fill(const SDL_FRect& r, Color top, Color bottom, float skew, float cut) {
    shape_fill(r, top, bottom, skew, cut, theme_->shape.corner);
}

void Ui::shape_outline(const SDL_FRect& r, Color c, float t, float skew, float cut) {
    shape_outline(r, c, t, skew, cut, theme_->shape.corner);
}

void Ui::shape_fill(const SDL_FRect& r, Color top, Color bottom, float skew, float cut, Corner style) {
    const SDL_FColor a = top.f(), b = bottom.f();
    auto colour_at = [&](float y) {
        return lerp(a, b, r.h > 0.0f ? std::clamp((y - r.y) / r.h, 0.0f, 1.0f) : 0.0f);
    };
    SDL_SetRenderDrawBlendMode(r_, SDL_BLENDMODE_BLEND);
    if (style == Corner::Steps && cut > 0.0f) {
        // Disjoint bands so translucent fills do not add up.
        SDL_FRect q[3];
        step_rects(r, cut, q);
        const float st = q[1].y - r.y;
        const SDL_FRect bands[5] = {{q[0].x, r.y, q[0].w, st},
                                    {q[1].x, r.y + st, q[1].w, st},
                                    {r.x, r.y + 2 * st, r.w, r.h - 4 * st},
                                    {q[1].x, r.y + r.h - 2 * st, q[1].w, st},
                                    {q[0].x, r.y + r.h - st, q[0].w, st}};
        for (const SDL_FRect& f : bands) {
            if (f.w <= 0 || f.h <= 0) continue;
            const SDL_FColor c0 = colour_at(f.y), c1 = colour_at(f.y + f.h);
            SDL_Vertex v[4] = {vtx(f.x, f.y, c0), vtx(f.x + f.w, f.y, c0), vtx(f.x + f.w, f.y + f.h, c1),
                               vtx(f.x, f.y + f.h, c1)};
            const int idx[6] = {0, 1, 2, 0, 2, 3};
            SDL_RenderGeometry(r_, nullptr, v, 4, idx, 6);
        }
        return;
    }
    const Points p = shape_points(r, skew, cut, style);
    std::vector<SDL_Vertex> v;
    v.reserve(p.size());
    for (const SDL_FPoint& q : p) v.push_back(vtx(q.x, q.y, colour_at(q.y)));
    std::vector<int> idx;
    for (int i = 1; i + 1 < int(p.size()); ++i) idx.insert(idx.end(), {0, i, i + 1});
    SDL_RenderGeometry(r_, nullptr, v.data(), int(v.size()), idx.data(), int(idx.size()));
}

void Ui::shape_outline(const SDL_FRect& r, Color c, float t, float skew, float cut, Corner style) {
    if (skew == 0.0f && cut <= 0.0f) {
        outline(r, c, t); // pixel-exact edges for plain rectangles
        return;
    }
    if (style == Corner::Steps && cut > 0.0f) {
        // Each straight run of the staircase, t thick, without overlaps.
        SDL_FRect q[3];
        step_rects(r, cut, q);
        const float st = q[1].y - r.y;
        t = std::min(t, st);
        fill({q[0].x, r.y, q[0].w, t}, c);                          // top
        fill({q[0].x, r.y + r.h - t, q[0].w, t}, c);                // bottom
        fill({r.x, q[2].y, t, q[2].h}, c);                          // left
        fill({r.x + r.w - t, q[2].y, t, q[2].h}, c);                // right
        for (int side = 0; side < 2; ++side) {
            const float x0 = side == 0 ? r.x : r.x + r.w;           // outer edge
            const float dir = side == 0 ? 1.0f : -1.0f;
            auto rect = [&](float x, float y, float w, float h) { fill({dir > 0 ? x : x - w, y, w, h}, c); };
            // Top corner: ledges at y + 2st and y + st, risers at st and 2st.
            rect(x0, r.y + 2 * st, st + t, t);
            rect(x0 + dir * st, r.y + st, t, st + t);
            rect(x0 + dir * st, r.y + st, st + t, t);
            rect(x0 + dir * 2 * st, r.y, t, st + t);
            // Bottom corner, mirrored.
            rect(x0, r.y + r.h - 2 * st - t, st + t, t);
            rect(x0 + dir * st, r.y + r.h - 2 * st - t, t, st + t);
            rect(x0 + dir * st, r.y + r.h - st - t, st + t, t);
            rect(x0 + dir * 2 * st, r.y + r.h - st - t, t, st + t);
        }
        return;
    }
    const Points o = shape_points(r, skew, cut, style);
    const int n = int(o.size());
    // Inner ring: each corner moved inwards so that every edge is t thick
    // (mitred). Points run clockwise on screen, so the inward normal of an
    // edge (dx, dy) is (-dy, dx).
    std::vector<SDL_Vertex> v(size_t(2 * n));
    const SDL_FColor col = c.f();
    for (int i = 0; i < n; ++i) {
        const SDL_FPoint a = o[size_t((i + n - 1) % n)], b = o[size_t(i)], c2 = o[size_t((i + 1) % n)];
        auto normal = [](SDL_FPoint p0, SDL_FPoint p1) {
            const float dx = p1.x - p0.x, dy = p1.y - p0.y, len = std::sqrt(dx * dx + dy * dy);
            return len > 0.0f ? SDL_FPoint{-dy / len, dx / len} : SDL_FPoint{0, 0};
        };
        SDL_FPoint n1 = normal(a, b), n2 = normal(b, c2);
        if (n1.x == 0 && n1.y == 0) n1 = n2;
        if (n2.x == 0 && n2.y == 0) n2 = n1;
        const float d = std::max(0.2f, 1.0f + n1.x * n2.x + n1.y * n2.y);
        v[size_t(i)] = vtx(b.x, b.y, col);
        v[size_t(n + i)] = vtx(b.x + (n1.x + n2.x) * t / d, b.y + (n1.y + n2.y) * t / d, col);
    }
    std::vector<int> idx;
    idx.reserve(size_t(6 * n));
    for (int i = 0; i < n; ++i) {
        const int j = (i + 1) % n;
        idx.insert(idx.end(), {i, j, n + j, i, n + j, n + i});
    }
    SDL_SetRenderDrawBlendMode(r_, SDL_BLENDMODE_BLEND);
    SDL_RenderGeometry(r_, nullptr, v.data(), int(v.size()), idx.data(), int(idx.size()));
}

void Ui::round_fill(const SDL_FRect& r, float radius, Color c) {
    radius = std::clamp(radius, 0.0f, std::min(r.w, r.h) * 0.5f);
    if (radius <= 0.0f) {
        fill(r, c);
        return;
    }
    const Points p = shape_points(r, 0.0f, radius, Corner::Round);
    const SDL_FColor col = c.f();
    std::vector<SDL_Vertex> v;
    v.reserve(p.size());
    for (const SDL_FPoint& q : p) v.push_back(vtx(q.x, q.y, col));
    std::vector<int> idx;
    for (int i = 1; i + 1 < int(p.size()); ++i) idx.insert(idx.end(), {0, i, i + 1});
    SDL_SetRenderDrawBlendMode(r_, SDL_BLENDMODE_BLEND);
    SDL_RenderGeometry(r_, nullptr, v.data(), int(v.size()), idx.data(), int(idx.size()));
}

void Ui::mask_corners(const SDL_FRect& r, float cut, Color c) {
    cut = std::min(cut, std::min(r.w, r.h) * 0.5f);
    if (cut <= 0.0f) return;
    const Corner style = theme_->shape.corner;
    const float x0 = r.x, y0 = r.y, x1 = r.x + r.w, y1 = r.y + r.h;
    // Corner points, and the directions pointing into the box from each.
    const SDL_FPoint corner[4] = {{x0, y0}, {x1, y0}, {x1, y1}, {x0, y1}};
    const float dx[4] = {1, -1, -1, 1}, dy[4] = {1, 1, -1, -1};
    if (style == Corner::Steps) {
        SDL_FRect q[3];
        step_rects(r, cut, q);
        const float st = q[1].y - r.y;
        for (int i = 0; i < 4; ++i) {
            const float cx = corner[i].x, cy = corner[i].y;
            auto rect = [&](float ox, float oy, float w, float h) {
                fill({dx[i] > 0 ? cx + ox : cx - ox - w, dy[i] > 0 ? cy + oy : cy - oy - h, w, h}, c);
            };
            rect(0, 0, 2 * st, st);
            rect(0, st, st, st);
        }
        return;
    }
    const SDL_FColor col = c.f();
    SDL_SetRenderDrawBlendMode(r_, SDL_BLENDMODE_BLEND);
    for (int i = 0; i < 4; ++i) {
        const SDL_FPoint p = corner[i];
        std::vector<SDL_Vertex> v{vtx(p.x, p.y, col)};
        if (style == Corner::Round) {
            // Quarter circle centred cut pixels inside the corner.
            const float ccx = p.x + dx[i] * cut, ccy = p.y + dy[i] * cut;
            const int n = std::clamp(int(cut * 0.5f), 4, 16);
            for (int k = 0; k <= n; ++k) {
                const float a = 0.5f * kPi * float(k) / float(n);
                v.push_back(vtx(ccx - dx[i] * cut * std::cos(a), ccy - dy[i] * cut * std::sin(a), col));
            }
        } else {
            v.push_back(vtx(p.x + dx[i] * cut, p.y, col));
            v.push_back(vtx(p.x, p.y + dy[i] * cut, col));
        }
        std::vector<int> idx;
        for (int k = 1; k + 1 < int(v.size()); ++k) idx.insert(idx.end(), {0, k, k + 1});
        SDL_RenderGeometry(r_, nullptr, v.data(), int(v.size()), idx.data(), int(idx.size()));
    }
}

void Ui::frame_shape(const SDL_FRect& r, float cut, Color c, float t, Frame frame, float bracket) {
    if (t <= 0.0f || c.a == 0) return;
    if (frame == Frame::Line) shape_outline(r, c, t, 0.0f, cut);
    else if (frame == Frame::Brackets) brackets(r, c, t, bracket);
}

void Ui::brackets(const SDL_FRect& r, Color c, float t, float len) {
    len = std::min(len, std::min(r.w, r.h) * 0.5f);
    const float x1 = r.x + r.w, y1 = r.y + r.h;
    fill({r.x, r.y, len, t}, c);
    fill({r.x, r.y + t, t, len - t}, c);
    fill({x1 - len, r.y, len, t}, c);
    fill({x1 - t, r.y + t, t, len - t}, c);
    fill({r.x, y1 - t, len, t}, c);
    fill({r.x, y1 - len, t, len - t}, c);
    fill({x1 - len, y1 - t, len, t}, c);
    fill({x1 - t, y1 - len, t, len - t}, c);
}

void Ui::framed(const SDL_FRect& r, Color fill_c, Color border, float t, Frame frame, float bracket) {
    const float cut = px(theme_->shape.panel_corner);
    if (fill_c.a > 0) {
        if (cut <= 0.0f) fill(r, fill_c);
        else shape_fill(r, fill_c, fill_c, 0.0f, cut);
    }
    if (t <= 0.0f || border.a == 0) return;
    if (frame == Frame::Line) shape_outline(r, border, t, 0.0f, cut);
    else if (frame == Frame::Brackets) brackets(r, border, t, bracket);
}

void Ui::box(const SDL_FRect& r, Color fill_c, Color border, float t) {
    framed(r, fill_c, border, t, theme_->shape.panel_frame, px(26));
}

void Ui::pixels(const char* const* rows, int n, float x, float y, float cell, Color c) {
    // Whole pixels and one box per run of dots: no seam between the dots.
    for (int j = 0; j < n; ++j) {
        const float y0 = std::round(y + float(j) * cell), y1 = std::round(y + float(j + 1) * cell);
        for (int i = 0; rows[j][i]; ++i) {
            if (rows[j][i] != 'X') continue;
            const int from = i;
            while (rows[j][i + 1] == 'X') ++i;
            const float x0 = std::round(x + float(from) * cell), x1 = std::round(x + float(i + 1) * cell);
            fill({x0, y0, x1 - x0, y1 - y0}, c);
        }
    }
}

void Ui::hgradient(const SDL_FRect& r, Color left, Color right) {
    const SDL_FColor a = left.f(), b = right.f();
    const SDL_Vertex v[4] = {vtx(r.x, r.y, a), vtx(r.x + r.w, r.y, b), vtx(r.x + r.w, r.y + r.h, b),
                             vtx(r.x, r.y + r.h, a)};
    const int idx[6] = {0, 1, 2, 0, 2, 3};
    SDL_SetRenderDrawBlendMode(r_, SDL_BLENDMODE_BLEND);
    SDL_RenderGeometry(r_, nullptr, v, 4, idx, 6);
}

bool Ui::picture(const char* asset, const SDL_FRect& r) {
    auto it = pictures_.find(asset);
    if (it == pictures_.end()) {
        SDL_Texture* tex = nullptr;
        if (const assets::Blob* b = assets::find(asset)) {
            if (SDL_IOStream* io = SDL_IOFromConstMem(b->data, b->size)) {
                if (SDL_Surface* s = SDL_LoadPNG_IO(io, true)) {
                    tex = SDL_CreateTextureFromSurface(r_, s);
                    SDL_DestroySurface(s);
                }
            }
        }
        if (tex) SDL_SetTextureScaleMode(tex, SDL_SCALEMODE_LINEAR);
        else SDL_Log("picture %s: %s", asset, SDL_GetError());
        it = pictures_.emplace(asset, tex).first;
    }
    SDL_Texture* tex = it->second;
    if (!tex || r.w <= 0 || r.h <= 0) return false;
    float tw = 0, th = 0;
    SDL_GetTextureSize(tex, &tw, &th);
    // Cover: crop the side that is too long.
    SDL_FRect src{0, 0, tw, th};
    if (tw / th > r.w / r.h) {
        src.w = th * r.w / r.h;
        src.x = (tw - src.w) / 2;
    } else {
        src.h = tw * r.h / r.w;
        src.y = (th - src.h) / 2;
    }
    SDL_RenderTexture(r_, tex, &src, &r);
    return true;
}

void Ui::circle(float cx, float cy, float radius, Color c) {
    const int n = std::clamp(int(radius * 0.8f), 12, 48);
    std::vector<SDL_Vertex> v;
    std::vector<int> idx;
    SDL_FColor col = c.f();
    v.push_back(vtx(cx, cy, col));
    for (int i = 0; i <= n; ++i) {
        float a = 2 * kPi * float(i) / float(n);
        v.push_back(vtx(cx + radius * std::cos(a), cy + radius * std::sin(a), col));
        if (i > 0) {
            idx.push_back(0);
            idx.push_back(i);
            idx.push_back(i + 1);
        }
    }
    SDL_SetRenderDrawBlendMode(r_, SDL_BLENDMODE_BLEND);
    SDL_RenderGeometry(r_, nullptr, v.data(), int(v.size()), idx.data(), int(idx.size()));
}

void Ui::ring(float cx, float cy, float radius, float t, Color c) {
    const int n = std::clamp(int(radius * 0.8f), 12, 48);
    std::vector<SDL_Vertex> v;
    std::vector<int> idx;
    SDL_FColor col = c.f();
    for (int i = 0; i <= n; ++i) {
        float a = 2 * kPi * float(i) / float(n);
        float ca = std::cos(a), sa = std::sin(a);
        v.push_back(vtx(cx + radius * ca, cy + radius * sa, col));
        v.push_back(vtx(cx + (radius - t) * ca, cy + (radius - t) * sa, col));
        if (i > 0) {
            int b = 2 * i;
            int q[6] = {b - 2, b - 1, b, b - 1, b + 1, b};
            idx.insert(idx.end(), q, q + 6);
        }
    }
    SDL_SetRenderDrawBlendMode(r_, SDL_BLENDMODE_BLEND);
    SDL_RenderGeometry(r_, nullptr, v.data(), int(v.size()), idx.data(), int(idx.size()));
}

void Ui::triangle(SDL_FPoint a, SDL_FPoint b, SDL_FPoint c, Color col) {
    SDL_FColor f = col.f();
    SDL_Vertex v[3] = {vtx(a.x, a.y, f), vtx(b.x, b.y, f), vtx(c.x, c.y, f)};
    SDL_SetRenderDrawBlendMode(r_, SDL_BLENDMODE_BLEND);
    SDL_RenderGeometry(r_, nullptr, v, 3, nullptr, 0);
}

void Ui::polygon(const SDL_FPoint* pts, int n, Color c) {
    for (int i = 1; i + 1 < n; ++i) triangle(pts[0], pts[i], pts[i + 1], c);
}

void Ui::line(SDL_FPoint a, SDL_FPoint b, float thickness, Color c) {
    const float dx = b.x - a.x, dy = b.y - a.y;
    const float len = std::hypot(dx, dy);
    if (len < 1e-4f || thickness <= 0.0f) return;
    const float nx = -dy / len * (thickness * 0.5f);
    const float ny = dx / len * (thickness * 0.5f);
    const SDL_FPoint pts[4] = {
        {a.x + nx, a.y + ny}, {b.x + nx, b.y + ny}, {b.x - nx, b.y - ny}, {a.x - nx, a.y - ny}};
    polygon(pts, 4, c);
}

// ---------------------------------------------------------------- widgets

// Animated background, in the theme's style. Entirely procedural.
void Ui::backdrop(float w, float h, double t, float flash) {
    switch (theme_->decor.backdrop) {
    case Backdrop::Radial: backdrop_radial(w, h, t); break;
    case Backdrop::Debris: backdrop_debris(w, h, t); break;
    case Backdrop::Radar: backdrop_radar(w, h, t); break;
    case Backdrop::NightSky: backdrop_night(w, h, t); break;
    case Backdrop::Tube: backdrop_tube(w, h, t); break;
    }
    const Color a = theme_->accent;
    if (flash > 0.0f) fill({0, 0, w, h}, Color{a.r, a.g, a.b, uint8_t(90.0f * std::min(1.0f, flash))});
}

// Radial glow, slowly turning rays and a scrolling line screen.
void Ui::backdrop_radial(float w, float h, double t) {
    const Theme& th = *theme_;
    const float cx = w * 0.5f, cy = h * 0.45f;
    const float R = std::sqrt(w * w + h * h) * 0.6f;
    const int n = 48;
    float breathe = 1.0f + 0.04f * float(std::sin(t * 0.7));
    std::vector<SDL_Vertex> v;
    std::vector<int> idx;
    v.push_back(vtx(cx, cy, th.backdrop_center.f()));
    for (int i = 0; i < n; ++i) {
        float a = 2 * kPi * float(i) / float(n);
        v.push_back(vtx(cx + std::cos(a) * R * 0.42f * breathe, cy + std::sin(a) * R * 0.42f * breathe,
                        th.backdrop_mid.f()));
    }
    for (int i = 0; i < n; ++i) {
        float a = 2 * kPi * float(i) / float(n);
        v.push_back(vtx(cx + std::cos(a) * R * 1.2f, cy + std::sin(a) * R * 1.2f, th.backdrop_edge.f()));
    }
    for (int i = 0; i < n; ++i) {
        int a = 1 + i, b = 1 + (i + 1) % n;
        int A = 1 + n + i, B = 1 + n + (i + 1) % n;
        int q[9] = {0, a, b, a, A, B, a, B, b};
        idx.insert(idx.end(), q, q + 9);
    }
    SDL_SetRenderDrawBlendMode(r_, SDL_BLENDMODE_BLEND);
    SDL_RenderGeometry(r_, nullptr, v.data(), int(v.size()), idx.data(), int(idx.size()));

    // Rays.
    const int rays = th.decor.rays;
    float rot = float(std::fmod(t * 0.05, 2.0 * kPi));
    SDL_FColor rc = th.rays.f();
    SDL_FColor rc0 = rc;
    rc0.a = 0.0f;
    for (int i = 0; i < rays; ++i) {
        float a0 = rot + 2 * kPi * float(i) / float(rays);
        float a1 = a0 + 0.11f;
        SDL_Vertex tri[3] = {vtx(cx, cy, rc), vtx(cx + std::cos(a0) * R * 1.3f, cy + std::sin(a0) * R * 1.3f, rc0),
                             vtx(cx + std::cos(a1) * R * 1.3f, cy + std::sin(a1) * R * 1.3f, rc0)};
        SDL_RenderGeometry(r_, nullptr, tri, 3, nullptr, 0);
    }

    // Scrolling line screen.
    if (th.decor.line_step > 0.0f) {
        float step = std::max(4.0f, px(th.decor.line_step));
        float off = float(std::fmod(t * px(th.decor.line_speed), double(step)));
        Color hl = th.halftone.alpha(0.45f);
        for (float y = off - step; y < h; y += step) fill({0, y, w, std::max(1.0f, px(1.5f))}, hl);
    }

}

namespace {

// Repeatable pseudo-random numbers in [0, 1) for procedural decor.
float hash01(uint32_t i) {
    i ^= i >> 16;
    i *= 0x7feb352dU;
    i ^= i >> 15;
    i *= 0x846ca68bU;
    i ^= i >> 16;
    return float(i & 0xFFFFFF) / float(0x1000000);
}

// Original pixel sprites (not taken from any game).
const char* const kShelter[] = {"...XXXXXXXX...", ".XXXXXXXXXXXX.", "XXXXXXXXXXXXXX", "XXX.XXXXXX.XXX",
                                "XXXX......XXXX", "XXX........XXX"};
const char* const kShelterHit[] = {"...XX.XXXXX...", ".XXXXXXX.XXXX.", "XX.XXXXXXXXXXX", "XXX.XXXXXX..XX",
                                   "XXXX......XXXX", "XX.........XXX"};
const char* const kInvader[] = {"...XXXXX...", ".XXXXXXXXX.", "XX.XX.XX.XX", "XXXXXXXXXXX", ".X.X...X.X.",
                                "X.........X"};
const char* const kCannon[] = {".XXXX....", "XXXXXX...", "XXXXXXXXX", "XXXXXX...", ".XXXX...."}; // aims right

} // namespace

// Debris falling on a dark field, a ground line with worn shelters.
void Ui::backdrop_debris(float w, float h, double t) {
    const Theme& th = *theme_;
    fill({0, 0, w, h}, th.backdrop_edge);
    // A low glow rising from the ground.
    const float cx = w * 0.5f, cy = h * 1.05f, R = std::max(w, h) * 0.9f;
    const int n = 40;
    std::vector<SDL_Vertex> v{vtx(cx, cy, th.backdrop_center.f())};
    std::vector<int> idx;
    for (int i = 0; i <= n; ++i) {
        const float a = kPi + kPi * float(i) / float(n);
        v.push_back(vtx(cx + std::cos(a) * R, cy + std::sin(a) * R * 0.8f, th.backdrop_edge.f()));
        if (i > 0) idx.insert(idx.end(), {0, i, i + 1});
    }
    SDL_SetRenderDrawBlendMode(r_, SDL_BLENDMODE_BLEND);
    SDL_RenderGeometry(r_, nullptr, v.data(), int(v.size()), idx.data(), int(idx.size()));

    const float ground = h * 0.93f;
    for (uint32_t i = 0; i < 70; ++i) {
        const float x = hash01(i * 3 + 1) * w;
        const float speed = px(14.0f + 30.0f * hash01(i * 3 + 2));
        const float y = float(std::fmod(double(hash01(i * 3 + 3)) * ground + t * speed, double(ground)));
        const float s = std::round(px(hash01(i * 7 + 5) < 0.5f ? 4.0f : 6.0f));
        const float fade = std::min(1.0f, (ground - y) / px(80.0f));
        fill({std::round(x), std::round(y), s, s}, th.rays.alpha(fade));
    }
    fill({0, ground, w, std::max(2.0f, px(4))}, th.halftone);
    const float cell = std::max(2.0f, std::round(px(5)));
    const float sw = 14 * cell, gap = (w - 4 * sw) / 5;
    for (int k = 0; k < 4; ++k)
        pixels(k % 2 ? kShelterHit : kShelter, 6, gap + float(k) * (sw + gap), ground - 6 * cell, cell,
               th.halftone.alpha(0.8f));
}

// Grid, range rings and a slowly turning radar sweep.
void Ui::backdrop_radar(float w, float h, double t) {
    const Theme& th = *theme_;
    const float cx = w * 0.5f, cy = h * 0.5f;
    // Soft centre glow.
    {
        const int n = 40;
        const float R = std::sqrt(w * w + h * h) * 0.55f;
        std::vector<SDL_Vertex> v{vtx(cx, cy, th.backdrop_center.f())};
        std::vector<int> idx;
        for (int i = 0; i <= n; ++i) {
            const float a = 2 * kPi * float(i) / float(n);
            v.push_back(vtx(cx + std::cos(a) * R, cy + std::sin(a) * R, th.backdrop_edge.f()));
            if (i > 0) idx.insert(idx.end(), {0, i, i + 1});
        }
        fill({0, 0, w, h}, th.backdrop_edge);
        SDL_SetRenderDrawBlendMode(r_, SDL_BLENDMODE_BLEND);
        SDL_RenderGeometry(r_, nullptr, v.data(), int(v.size()), idx.data(), int(idx.size()));
    }
    const float step = std::max(12.0f, px(40));
    const float line = std::max(1.0f, px(1));
    for (float x = std::fmod(cx, step); x < w; x += step) fill({x, 0, line, h}, th.halftone);
    for (float y = std::fmod(cy, step); y < h; y += step) fill({0, y, w, line}, th.halftone);
    const float R = std::min(w, h) * 0.46f;
    for (int k = 1; k <= 3; ++k) ring(cx, cy, R * float(k) / 3.0f, std::max(1.0f, px(1.5f)), th.rays);
    // Sweep: a fan that fades behind the leading edge.
    const float head = float(std::fmod(t * 0.6, 2.0 * kPi));
    const int seg = 24;
    const float span = 0.9f;
    SDL_FColor c = th.rays.f();
    for (int i = 0; i < seg; ++i) {
        const float a0 = head - span * float(i) / float(seg), a1 = head - span * float(i + 1) / float(seg);
        SDL_FColor c0 = c, c1 = c;
        c0.a *= 1.6f * (1.0f - float(i) / float(seg));
        c1.a *= 1.6f * (1.0f - float(i + 1) / float(seg));
        SDL_FColor cc = c0;
        SDL_Vertex tri[3] = {vtx(cx, cy, cc), vtx(cx + std::cos(a0) * R, cy + std::sin(a0) * R, c0),
                             vtx(cx + std::cos(a1) * R, cy + std::sin(a1) * R, c1)};
        SDL_RenderGeometry(r_, nullptr, tri, 3, nullptr, 0);
    }
    // Blips the sweep has just passed.
    for (uint32_t i = 0; i < 6; ++i) {
        const float a = 2 * kPi * hash01(i * 5 + 11), d = R * (0.25f + 0.7f * hash01(i * 5 + 12));
        float since = std::fmod(head - a + 4 * kPi, 2 * kPi);
        const float k = std::max(0.0f, 1.0f - since / 2.5f);
        if (k > 0.0f) circle(cx + std::cos(a) * d, cy + std::sin(a) * d, px(4), th.accent.alpha(k));
    }
}

// Night gradient, twinkling stars, a large moon and mountains.
void Ui::backdrop_night(float w, float h, double t) {
    const Theme& th = *theme_;
    gradient({0, 0, w, h * 0.6f}, th.backdrop_edge, th.backdrop_mid);
    gradient({0, h * 0.6f, w, h * 0.4f + 1}, th.backdrop_mid, th.backdrop_center);
    for (uint32_t i = 0; i < 140; ++i) {
        const float x = hash01(i * 4 + 1) * w, y = hash01(i * 4 + 2) * h * 0.8f;
        const float tw = 0.55f + 0.45f * float(std::sin(t * (0.8 + 2.0 * hash01(i * 4 + 3)) + 6.28 * hash01(i)));
        const float s = std::max(1.0f, px(hash01(i * 4 + 4) < 0.85f ? 2.0f : 3.0f));
        fill({x, y, s, s}, th.rays.alpha(tw * (0.4f + 0.6f * hash01(i * 9))));
    }
    // Moon with a soft halo.
    const float mr = h * 0.13f, mx = w * 0.84f, my = h * 0.17f;
    for (int k = 4; k >= 1; --k) circle(mx, my, mr * (1.0f + 0.22f * float(k)), Color{255, 240, 220, uint8_t(10)});
    circle(mx, my, mr, hex("#e9d9c4"));
    circle(mx - mr * 0.12f, my - mr * 0.12f, mr * 0.86f, hex("#fff4e4"));
    circle(mx + mr * 0.3f, my + mr * 0.25f, mr * 0.14f, hex("#e2cfb8"));
    circle(mx - mr * 0.35f, my + mr * 0.1f, mr * 0.09f, hex("#e8d6c0"));
    // Mountains: a ridge of quads down to the bottom edge.
    const float base = h * 0.80f;
    const int n = 18;
    std::vector<SDL_FPoint> ridge;
    for (int i = 0; i <= n; ++i) {
        const float k = float(i) / float(n);
        const float hh = (0.35f + 0.65f * hash01(uint32_t(i) * 13 + 7)) * h * (i % 2 ? 0.07f : 0.13f);
        ridge.push_back({k * w, base - hh});
    }
    const SDL_FColor mc = th.halftone.f();
    for (int i = 0; i < n; ++i) {
        SDL_Vertex q[4] = {vtx(ridge[size_t(i)].x, ridge[size_t(i)].y, mc), vtx(ridge[size_t(i + 1)].x, ridge[size_t(i + 1)].y, mc),
                           vtx(ridge[size_t(i + 1)].x, h, mc), vtx(ridge[size_t(i)].x, h, mc)};
        const int idx[6] = {0, 1, 2, 0, 2, 3};
        SDL_RenderGeometry(r_, nullptr, q, 4, idx, 6);
    }
}

// A dark tube glowing in the middle, scan lines, a slow rolling band.
void Ui::backdrop_tube(float w, float h, double t) {
    const Theme& th = *theme_;
    const float cx = w * 0.5f, cy = h * 0.45f;
    const float R = std::sqrt(w * w + h * h) * 0.6f;
    const int n = 40;
    std::vector<SDL_Vertex> v{vtx(cx, cy, th.backdrop_center.f())};
    std::vector<int> idx;
    for (int i = 0; i < n; ++i) {
        const float a = 2 * kPi * float(i) / float(n);
        v.push_back(vtx(cx + std::cos(a) * R * 0.5f, cy + std::sin(a) * R * 0.5f, th.backdrop_mid.f()));
    }
    for (int i = 0; i < n; ++i) {
        const float a = 2 * kPi * float(i) / float(n);
        v.push_back(vtx(cx + std::cos(a) * R * 1.2f, cy + std::sin(a) * R * 1.2f, th.backdrop_edge.f()));
    }
    for (int i = 0; i < n; ++i) {
        const int a = 1 + i, b = 1 + (i + 1) % n, A = 1 + n + i, B = 1 + n + (i + 1) % n;
        idx.insert(idx.end(), {0, a, b, a, A, B, a, B, b});
    }
    SDL_SetRenderDrawBlendMode(r_, SDL_BLENDMODE_BLEND);
    SDL_RenderGeometry(r_, nullptr, v.data(), int(v.size()), idx.data(), int(idx.size()));
    // Rolling band.
    const float bh = h * 0.18f;
    const float by = float(std::fmod(t * double(h) / 9.0, double(h + bh))) - bh;
    gradient({0, by, w, bh * 0.5f}, th.rays.with_alpha(0), th.rays);
    gradient({0, by + bh * 0.5f, w, bh * 0.5f}, th.rays, th.rays.with_alpha(0));
    // Scan lines.
    const float step = std::max(3.0f, std::round(px(4)));
    for (float y = 0; y < h; y += step) fill({0, y, w, std::max(1.0f, std::round(step / 2))}, th.halftone);
}

void Ui::panel_box(const SDL_FRect& r) {
    const Theme& th = *theme_;
    box(r, th.panel, th.panel_border, std::max(1.0f, px(th.shape.border)));
    if (th.decor.panel_scanlines) {
        const float cut = px(th.shape.panel_corner);
        const float step = std::max(3.0f, std::round(px(4)));
        const float inset = std::max(1.0f, px(th.shape.border));
        for (float y = r.y + step; y < r.y + r.h - step; y += step) {
            // Keep inside the rounded corners.
            float d = 0.0f;
            const float top = y - r.y, bottom = r.y + r.h - y;
            const float e = std::min(top, bottom);
            if (e < cut) d = cut - std::sqrt(std::max(0.0f, cut * cut - (cut - e) * (cut - e)));
            fill({r.x + inset + d, y, r.w - 2 * (inset + d), std::max(1.0f, std::round(step / 2))},
                 Color{0, 0, 0, 70});
        }
    }
}

void Ui::field_box(const SDL_FRect& r) {
    const Theme& th = *theme_;
    framed(r, th.field_dim, th.panel_border, std::max(1.0f, px(th.shape.box_border)), th.shape.box_frame, px(12));
}

void Ui::dialog_box(const SDL_FRect& r) {
    const Theme& th = *theme_;
    Color fill_c = th.panel.with_alpha(250);
    framed(r, fill_c, th.accent, std::max(1.0f, px(th.shape.border)),
           th.shape.panel_frame == Frame::None ? Frame::Line : th.shape.panel_frame, px(20));
}

// The theme's emblem, then the name in two lines.
void Ui::logo(float x, float y, float w, double t) {
    const Theme& th = *theme_;
    float lh = line_height(Font::Title);
    float size = lh * 0.95f;
    float cy = y + lh * 0.55f;
    if (th.decor.emblem != Emblem::Diamonds) {
        // Drawn emblems fill the height of both lines, at least 64 pixels.
        const float block = lh * 1.04f + line_height(Font::Heading);
        const bool sprite = th.decor.emblem == Emblem::Shelter || th.decor.emblem == Emblem::Invader;
        size = std::max(size, sprite ? px(64) : std::min(px(64), block));
        cy = y + block / 2;
    }
    const float cx = x + size * 0.5f;
    switch (th.decor.emblem) {
    case Emblem::Diamonds: emblem_diamonds(cx, cy, size, t); break;
    case Emblem::Shelter: emblem_pixels(cx, cy, size, kShelter, 6, th.accent); break;
    case Emblem::Crosshair: emblem_crosshair(cx, cy, size); break;
    case Emblem::Moon: emblem_moon(cx, cy, size); break;
    case Emblem::Invader: emblem_pixels(cx, cy, size, kInvader, 6, th.accent); break;
    }

    float tx = x + size + px(18);
    float off = px(th.shape.shadow_offset);
    text_shadowed(Font::Title, tx, y, label("Arcade"), th.title, th.title_shadow, std::max(off, px(3)));
    const std::string sub = th.type.subtitle;
    const float sy = y + lh * 1.04f + px(th.type.subtitle_gap);
    const float sw = text(Font::Heading, tx + px(2), sy, sub, th.accent);
    if (th.decor.focus == FocusMark::Cursor && std::fmod(t, 1.0) < 0.55) {
        const float hh = line_height(Font::Heading);
        fill({tx + px(8) + sw, sy + hh * 0.18f, hh * 0.45f, hh * 0.62f}, th.accent);
    }
    (void)w;
}

// Three nested diamonds, the outer one pulsing (original design).
void Ui::emblem_diamonds(float cx, float cy, float size, double t) {
    const Theme& th = *theme_;
    float pulse = 0.85f + 0.15f * float(std::sin(t * 2.0));
    SDL_FPoint outer[4] = {{cx, cy - size / 2}, {cx + size / 2, cy}, {cx, cy + size / 2}, {cx - size / 2, cy}};
    polygon(outer, 4, th.accent.alpha(pulse));
    float s2 = size * 0.36f;
    SDL_FPoint mid[4] = {{cx, cy - s2}, {cx + s2, cy}, {cx, cy + s2}, {cx - s2, cy}};
    polygon(mid, 4, Color{th.panel.r, th.panel.g, th.panel.b, 255});
    float s3 = size * 0.16f;
    SDL_FPoint in[4] = {{cx, cy - s3}, {cx + s3, cy}, {cx, cy + s3}, {cx - s3, cy}};
    polygon(in, 4, th.title);
}

// A pixel sprite fitted in the emblem square.
void Ui::emblem_pixels(float cx, float cy, float size, const char* const* rows, int n, Color c) {
    const int cols = int(SDL_strlen(rows[0]));
    const float cell = std::max(1.0f, std::floor(size / float(cols)));
    pixels(rows, n, std::round(cx - cell * float(cols) / 2), std::round(cy - cell * float(n) / 2), cell, c);
}

// A gun sight: a ring and a cross that overshoots it.
void Ui::emblem_crosshair(float cx, float cy, float size) {
    const Theme& th = *theme_;
    const float r = size * 0.42f, t = std::max(1.5f, px(2.5f));
    ring(cx, cy, r, t, th.accent);
    fill({cx - t / 2, cy - r - size * 0.12f, t, 2 * r + size * 0.24f}, th.accent);
    fill({cx - r - size * 0.12f, cy - t / 2, 2 * r + size * 0.24f, t}, th.accent);
    circle(cx, cy, t * 1.2f, th.title);
}

// A crescent moon holding a small invader.
void Ui::emblem_moon(float cx, float cy, float size) {
    const Theme& th = *theme_;
    const Color moon = th.decor.emblem2.a ? th.decor.emblem2 : th.accent;
    const float r = size * 0.48f;
    circle(cx, cy, r, moon);
    circle(cx - r * 0.38f, cy - r * 0.12f, r * 0.92f, Color{th.panel.r, th.panel.g, th.panel.b, 255});
    const float cell = std::max(1.0f, std::floor(size * 0.045f));
    pixels(kInvader, 6, std::round(cx - r * 0.62f - cell * 5.5f), std::round(cy - cell * 3), cell, th.accent);
}

void Ui::button(const SDL_FRect& r, const std::string& txt, const std::string& value, const Glyph& g,
                ButtonState s, double t) {
    const Theme& th = *theme_;
    const ThemeShape& sh = th.shape;
    const float skew = sh.skew;
    const float sk = skew * r.h;
    const float cut = px(sh.button_corner);
    const float border = std::max(1.0f, px(sh.border));
    const FocusMark mark = th.decor.focus;
    // Cannon: a lane on the left where the cannon sits, the box after it.
    // Scaled down on narrow grid cells so labels keep enough breathing room.
    const float lane = mark == FocusMark::Cannon ? std::round(std::min(px(70), r.w * 0.14f)) : 0.0f;
    const SDL_FRect b{r.x + lane, r.y, r.w - lane, r.h};
    if (sh.shadow_offset > 0.0f && (s.focused || sh.idle == ButtonFill::Solid)) {
        float o = px(sh.shadow_offset);
        shape_fill({b.x + o, b.y + o, b.w, b.h}, Color{0, 0, 0, 150}, Color{0, 0, 0, 150}, skew, cut);
    }
    if (s.focused) {
        if (mark == FocusMark::Glow && sh.glow > 0.0f) {
            float glow = px(sh.glow) * (0.8f + 0.2f * float(std::sin(t * 4.0)));
            SDL_FRect halo{b.x - glow, b.y - glow, b.w + 2 * glow, b.h + 2 * glow};
            shape_outline(halo, th.focus_glow, glow, skew, cut > 0.0f ? cut + glow * 0.41f : 0.0f);
        }
        shape_fill(b, th.focus_top, th.focus_bottom, skew, cut);
        if (sh.panel_frame == Frame::Brackets && mark == FocusMark::Cannon)
            brackets(b, th.focus_border, border, px(14));
        else if (mark != FocusMark::Cursor)
            shape_outline(b, th.focus_border, border, skew, cut);
        if (mark == FocusMark::Cannon) {
            // The cannon, then a beam that pulses towards the box.
            const float cell = std::max(1.0f, std::floor(std::min(px(4), (lane - px(10)) / 9.0f)));
            const float cy0 = r.y + r.h / 2;
            pixels(kCannon, 5, r.x, std::round(cy0 - cell * 2.5f), cell, th.accent);
            const float bx = r.x + cell * 9 + px(3), bw = std::max(0.0f, b.x - bx - px(3));
            if (bw > 1.0f) {
                const float pulse = 0.55f + 0.45f * float(std::sin(t * 9.0));
                const float bt = std::max(1.0f, px(2));
                fill({bx, cy0 - bt * 1.5f, bw, bt * 3}, th.focus_glow.alpha(pulse));
                fill({bx, cy0 - bt / 2, bw, bt}, th.accent);
            }
        }
    } else if (sh.idle == ButtonFill::Solid) {
        shape_fill(b, th.button_top, th.button_bottom, skew, cut);
        shape_outline(b, s.hovered && s.enabled ? th.hover_border : th.button_border, border, skew, cut);
    } else if (sh.idle == ButtonFill::Underline) {
        const float u = std::max(1.0f, px(1.5f));
        fill({b.x, b.y + b.h - u, b.w, u}, s.hovered && s.enabled ? th.hover_border : th.button_border);
    } else if (s.hovered && s.enabled) {
        shape_outline(b, th.hover_border.alpha(0.5f), std::max(1.0f, px(1.5f)), skew, cut);
    }
    Color tc = s.focused ? th.focus_text : th.button_text;
    if (!s.enabled) tc = th.muted.alpha(0.6f);
    const float pad = std::min(px(22), std::max(px(12), b.w * 0.055f));
    const float lh = line_height(Font::Body);
    const float ty = r.y + (r.h - lh) / 2.0f + px(1);
    float tx = b.x + sk + pad;
    if (mark == FocusMark::Cursor) {
        const float pw = measure(Font::Body, "> ").x;
        if (s.focused) text(Font::Body, tx, ty, ">", tc);
        tx += pw;
    }
    const float fh = std::round(std::min(r.h * 0.46f, lh * 0.8f)), fw = std::round(fh * 1.5f);
    if (!s.flag.empty()) {
        flag({std::round(tx), std::round(r.y + (r.h - fh) / 2), fw, fh}, s.flag);
        tx += fw + std::min(px(14), pad * 0.7f);
    }

    float right = b.x + b.w - pad - sk * 0.5f;
    Color vc = s.focused ? th.focus_text : th.accent;
    if (!s.enabled) vc = th.muted.alpha(0.6f);
    const float arrow = px(9);
    const float cy = r.y + r.h / 2.0f;
    if (s.submenu) {
        // A chevron at the right end, the value before it.
        const float c = px(7), w2 = std::max(1.5f, px(2.5f));
        const SDL_FPoint a1[4] = {{right - c - w2, cy - c}, {right - c, cy - c}, {right, cy}, {right - w2, cy}};
        const SDL_FPoint a2[4] = {{right - w2, cy}, {right, cy}, {right - c, cy + c}, {right - c - w2, cy + c}};
        polygon(a1, 4, vc);
        polygon(a2, 4, vc);
        right -= c + w2 + px(14);
    }
    if (s.checked) {
        // The current choice: a dot in a ring.
        const float rr = px(8);
        circle(right - rr, cy, rr, s.focused ? th.focus_text : th.accent);
        circle(right - rr, cy, px(3.5f), s.focused ? th.focus_bottom : th.button_bottom);
        right -= 2 * rr + px(12);
    }

    const std::string ltxt = label(txt);
    const float cursor_w = (mark == FocusMark::Cursor && s.focused) ? (px(6) + lh * 0.42f) : 0.0f;
    auto draw_cursor = [&](float lw) {
        if (mark == FocusMark::Cursor && s.focused && std::fmod(t, 1.0) < 0.55)
            fill({tx + lw + px(6), ty + lh * 0.16f, lh * 0.42f, lh * 0.66f}, tc);
    };

    if (s.slider >= 0.0f) {
        // Value on the right, a bar with a knob between the label and the value.
        const SDL_FRect tr = slider_track(r);
        const float label_max = std::max(px(40), tr.x - tx - px(16) - cursor_w);
        const float lw = text_fit(Font::Body, tx, ty, label_max, ltxt, tc, Align::Left, lh);
        draw_cursor(lw);
        const float val_max = std::max(px(30), right - (tr.x + tr.w) - px(10));
        text_fit(Font::Body, right, ty, val_max, label(value), vc, Align::Right, lh);
        const float k = std::clamp(s.slider, 0.0f, 1.0f);
        const float bar = std::max(2.0f, px(6));
        Color empty = s.focused ? th.focus_text.alpha(0.25f) : th.field_dim;
        Color full = s.enabled ? (s.focused ? th.focus_text : th.accent) : th.muted.alpha(0.6f);
        fill({tr.x, cy - bar / 2, tr.w, bar}, empty);
        fill({tr.x, cy - bar / 2, tr.w * k, bar}, full);
        const float knob = px(s.focused ? 12.0f : 10.0f);
        if (s.focused) circle(tr.x + tr.w * k, cy, knob + px(3), th.focus_glow);
        circle(tr.x + tr.w * k, cy, knob, full);
        return;
    }

    const float gap = px(18);
    const float arrows_r = s.adjustable ? arrow * 2.4f : 0.0f;
    const float arrows_l = s.adjustable ? arrow * 2.0f : 0.0f;
    float vw = 0.0f;
    if (g.kind != Glyph::None) {
        const float gh = r.h * 0.62f;
        vw = glyph_width(gh, g);
        const float label_max = std::max(px(40), right - arrows_r - vw - arrows_l - gap - tx - cursor_w);
        const float lw = text_fit(Font::Body, tx, ty, label_max, ltxt, tc, Align::Left, lh);
        draw_cursor(lw);
        glyph(right - vw - arrows_r, cy, gh, g, !s.enabled);
    } else if (!value.empty()) {
        const std::string vtxt = label(value);
        const float vflag_w = !s.value_flag.empty() ? (fw + px(12)) : 0.0f;
        const float avail = std::max(px(60), right - arrows_r - arrows_l - vflag_w - gap - tx - cursor_w);
        const float lw0 = measure(Font::Body, ltxt).x;
        const float vw0 = measure(Font::Body, vtxt).x;
        float lmax = avail, vmax = avail;
        if (lw0 + vw0 > avail) {
            // Keep the shorter side untouched when possible; if both are long, split fairly.
            const float min_side = avail * 0.35f;
            if (vw0 <= avail - min_side) {
                vmax = vw0;
                lmax = avail - vmax;
            } else if (lw0 <= avail - min_side) {
                lmax = lw0;
                vmax = avail - lmax;
            } else {
                lmax = avail * 0.54f;
                vmax = avail - lmax;
            }
        }
        const float lw = text_fit(Font::Body, tx, ty, lmax, ltxt, tc, Align::Left, lh);
        draw_cursor(lw);
        vw = text_fit(Font::Body, right - arrows_r, ty, vmax, vtxt, vc, Align::Right, lh);
        if (!s.value_flag.empty()) {
            const float fx = right - arrows_r - vw - px(12) - fw;
            flag({std::round(fx), std::round(r.y + (r.h - fh) / 2), fw, fh}, s.value_flag);
            vw += fw + px(12);
        }
    } else {
        const float label_max = std::max(px(40), right - tx - cursor_w);
        const float lw = text_fit(Font::Body, tx, ty, label_max, ltxt, tc, Align::Left, lh);
        draw_cursor(lw);
    }
    if (s.adjustable && s.focused && vw > 0.0f) {
        const float xr = right;
        triangle({xr - arrow, cy - arrow}, {xr, cy}, {xr - arrow, cy + arrow}, vc);
        const float xl = right - arrows_r - vw - arrows_l;
        triangle({xl + arrow, cy - arrow}, {xl + arrow, cy + arrow}, {xl, cy}, vc);
    }
}

void Ui::profile_icon(int profile, float cx, float cy, float size, Color c, float lit, double t) {
    if (profile == 0) {
        // Original: square pixels.
        static const char* const kPixels[] = {"..X.....X..", "...X...X...", "..XXXXXXX..", ".XX.XXX.XX.",
                                              "XXXXXXXXXXX", "X.XXXXXXX.X", "X.X.....X.X", "...XX.XX..."};
        const float cell = std::max(1.0f, std::round(size / 11.0f));
        pixels(kPixels, 8, std::round(cx - cell * 5.5f), std::round(cy - cell * 4.0f), cell, c);
        return;
    }
    if (profile == 1) {
        // Enhanced: a star and its small companion, twinkling once chosen.
        auto star = [&](float x, float y, float rad) {
            const float in = rad * 0.26f;
            for (int i = 0; i < 4; ++i) {
                const float a = kPi * 0.5f * float(i), b = a + kPi * 0.25f, e = a - kPi * 0.25f;
                const SDL_FPoint q[4] = {{x, y}, {x + std::cos(e) * in, y + std::sin(e) * in},
                                         {x + std::cos(a) * rad, y + std::sin(a) * rad},
                                         {x + std::cos(b) * in, y + std::sin(b) * in}};
                polygon(q, 4, c);
            }
        };
        const float k = lit * float(std::sin(t * 3.2));
        star(cx - size * 0.08f, cy + size * 0.06f, size * (0.46f + 0.05f * k));
        star(cx + size * 0.36f, cy - size * 0.32f, size * (0.20f - 0.06f * k));
        return;
    }
    // Custom: three sliders, their knobs moving once chosen.
    static const float kRest[3] = {0.68f, 0.30f, 0.58f};
    const float w = size * 0.92f, bar = std::max(1.0f, px(2.2f)), knob = size * 0.13f;
    for (int i = 0; i < 3; ++i) {
        const float y = cy + (float(i) - 1.0f) * size * 0.32f;
        const float k = kRest[i] + lit * 0.16f * float(std::sin(t * 1.7 + 2.1 * i));
        fill({cx - w / 2, y - bar / 2, w, bar}, c.alpha(0.55f));
        circle(cx - w / 2 + w * k, y, knob, c);
    }
}

void Ui::profile_switch(const SDL_FRect& r, const std::vector<std::string>& labels, const SwitchState& s, double t) {
    const Theme& th = *theme_;
    const ThemeShape& sh = th.shape;
    const int n = int(labels.size());
    if (n == 0) return;
    // A pill, but for the themes made of pixel steps or of straight brackets.
    const Corner style = sh.corner == Corner::Steps ? Corner::Steps : Corner::Round;
    auto corner = [&](const SDL_FRect& b) {
        return style == Corner::Steps ? px(sh.button_corner) : sh.panel_frame == Frame::Brackets ? 0.0f : b.h * 0.5f;
    };
    auto grown = [](const SDL_FRect& b, float d) { return SDL_FRect{b.x - d, b.y - d, b.w + 2 * d, b.h + 2 * d}; };
    const float border = std::max(1.0f, px(sh.border));

    // The track, hollow.
    const Color well_top{0, 0, 0, 150}, well_bottom{0, 0, 0, 70};
    shape_fill(r, well_top, well_bottom, 0.0f, corner(r), style);
    shape_outline(r, s.focused ? th.accent : th.panel_border, border, 0.0f, corner(r), style);

    // The thumb: longer and thinner while it runs, pressed against the ends
    // of the track when its spring carries it past them.
    const float pad = border + px(4), seg = (r.w - 2 * pad) / float(n);
    const float run = std::min(1.0f, std::abs(s.speed) / 9.0f);
    const float centre = r.x + pad + seg * (s.position + 0.5f), half = seg * (0.5f + 0.10f * run);
    const float x0 = std::max(r.x + pad, centre - half), x1 = std::min(r.x + r.w - pad, centre + half);
    const float thin = px(3) * run;
    const SDL_FRect b{x0, r.y + pad + thin, std::max(1.0f, x1 - x0), r.h - 2 * (pad + thin)};
    if (s.since_change < 0.5f) { // a ring of light spreads from it
        const float k = s.since_change / 0.5f, d = px(16) * (1.0f - (1.0f - k) * (1.0f - k));
        const SDL_FRect ring = grown(b, d);
        shape_outline(ring, th.accent.alpha(0.7f * (1.0f - k)), std::max(1.0f, px(3) * (1.0f - k)), 0.0f, corner(ring), style);
    }
    const float breath = 0.5f + 0.5f * float(std::sin(t * 4.0));
    for (int i = 3; i >= 1; --i) { // its glow, stronger when the switch has the focus
        const SDL_FRect halo = grown(b, px(2.5f) * float(i));
        const Color c = th.accent.alpha(s.focused ? 0.13f + 0.07f * breath : 0.07f);
        shape_fill(halo, c, c, 0.0f, corner(halo), style);
    }
    // Some themes focus with a mere tint: under it the thumb needs a body.
    const bool tint = th.focus_top.a < 200;
    const Color top = tint ? th.accent : th.focus_top, bottom = tint ? th.accent.alpha(0.78f) : th.focus_bottom;
    const Color on_thumb = tint ? th.panel.with_alpha(255) : th.focus_text;
    shape_fill(b, top, bottom, 0.0f, corner(b), style);
    if (style == Corner::Round) { // light on its upper half
        const float g = std::max(1.0f, px(3));
        const SDL_FRect shine{b.x + g, b.y + g, b.w - 2 * g, b.h * 0.42f};
        shape_fill(shine, Color{255, 255, 255, 70}, Color{255, 255, 255, 10}, 0.0f, std::min(corner(shine), shine.h * 0.5f), style);
    }
    shape_outline(b, tint ? th.accent : th.focus_border, std::max(1.0f, px(1.5f)), 0.0f, corner(b), style);
    // Enhanced: now and then a gleam runs along the thumb.
    const float enhanced = std::clamp(1.0f - 2.0f * std::abs(s.position - 1.0f), 0.0f, 1.0f);
    const float sweep = float(std::fmod(t, 3.0)) / 0.8f;
    if (enhanced > 0.0f && sweep < 1.0f) {
        const float gw = px(26), in = style == Corner::Round ? corner(b) * 0.6f : px(6);
        const float gx = b.x + in + (b.w - 2 * in - 2 * gw) * sweep;
        const Color hi = Color{255, 255, 255, 255}.alpha(0.5f * enhanced * std::sin(kPi * sweep));
        const float gy = b.y + px(2), gh = b.h - px(4);
        hgradient({gx, gy, gw, gh}, hi.with_alpha(0), hi);
        hgradient({gx + gw, gy, gw, gh}, hi, hi.with_alpha(0));
    }

    const float lh = line_height(Font::Small), icon = std::min(px(23), b.h * 0.55f);
    const float gap = px(8), room = seg - 2 * px(15) - icon - gap;
    float fit = 1.0f; // one size for all the labels: the longest one's
    for (const std::string& l : labels) fit = std::min(fit, room / std::max(1.0f, measure(Font::Small, label(l)).x));
    for (int i = 0; i < n; ++i) {
        // The colours cross as the thumb passes.
        const float k = std::clamp(1.0f - std::abs(s.position - float(i)) * 1.6f, 0.0f, 1.0f);
        const Color off = i == s.hovered ? th.text : th.muted;
        auto mix = [k](uint8_t p, uint8_t q) { return uint8_t(float(p) + (float(q) - float(p)) * k); };
        const Color c{mix(off.r, on_thumb.r), mix(off.g, on_thumb.g), mix(off.b, on_thumb.b), 255};
        const std::string txt = label(labels[size_t(i)]);
        const float sx = r.x + pad + seg * float(i);
        const float tw = measure(Font::Small, txt).x * fit;
        const float x = sx + (seg - icon - gap - tw) / 2;
        profile_icon(i, x + icon / 2, r.y + r.h / 2, icon, c, k, t);
        text_fit(Font::Small, x + icon + gap, r.y + (r.h - lh) / 2 + px(1), tw + 0.5f, txt, c, Align::Left, lh);
    }
}

SDL_FRect Ui::slider_track(const SDL_FRect& r) {
    const float sk = theme_->shape.skew * r.h;
    const float lane = theme_->decor.focus == FocusMark::Cannon ? std::round(std::min(px(70), r.w * 0.14f)) : 0.0f;
    const float bx = r.x + lane, bw = r.w - lane;
    const float pad = std::min(px(22), std::max(px(12), bw * 0.055f));
    const float right = bx + bw - pad - sk * 0.5f;
    const float x1 = right - measure(Font::Body, label("100 %")).x - px(26);
    const float x0 = std::min(x1 - px(60), bx + bw * 0.42f);
    return {x0, r.y, std::max(px(40), x1 - x0), r.h};
}

// ---------------------------------------------------------------- flags

// Small flags drawn with shapes, one per language (no image), as in Swarm
// Attack. English uses the United Kingdom flag.
void Ui::flag(const SDL_FRect& r, const std::string& id) {
    const Color white{255, 255, 255, 255};
    auto vertical = [&](std::initializer_list<Color> cs) {
        const float w = r.w / float(cs.size());
        int i = 0;
        for (Color c : cs) fill({r.x + w * float(i++), r.y, w + 0.5f, r.h}, c);
    };
    auto horizontal = [&](std::initializer_list<Color> cs) {
        const float h = r.h / float(cs.size());
        int i = 0;
        for (Color c : cs) fill({r.x, r.y + h * float(i++), r.w, h + 0.5f}, c);
    };
    // Scandinavian cross, an inner cross when inner is opaque.
    auto nordic = [&](Color field, Color cross, Color inner) {
        fill(r, field);
        const float unit = r.h / 8.0f;
        const float x = r.x + r.w * 0.36f, cy = r.y + r.h / 2;
        fill({x - unit * 1.2f, r.y, unit * 2.4f, r.h}, cross);
        fill({r.x, cy - unit * 1.2f, r.w, unit * 2.4f}, cross);
        if (inner.a > 0) {
            fill({x - unit * 0.6f, r.y, unit * 1.2f, r.h}, inner);
            fill({r.x, cy - unit * 0.6f, r.w, unit * 1.2f}, inner);
        }
    };
    // A thick straight line (a quad), for the Union Jack's diagonals.
    auto band = [&](SDL_FPoint a, SDL_FPoint b, float width, Color c) {
        const float dx = b.x - a.x, dy = b.y - a.y, len = std::sqrt(dx * dx + dy * dy);
        const float nx = -dy / len * width / 2, ny = dx / len * width / 2;
        const SDL_FPoint q[4] = {{a.x + nx, a.y + ny}, {b.x + nx, b.y + ny}, {b.x - nx, b.y - ny}, {a.x - nx, a.y - ny}};
        polygon(q, 4, c);
    };

    if (id == "fr") vertical({hex("#0055a4"), white, hex("#ef4135")});
    else if (id == "it") vertical({hex("#009246"), white, hex("#ce2b37")});
    else if (id == "de") horizontal({hex("#000000"), hex("#dd0000"), hex("#ffce00")});
    else if (id == "nl") horizontal({hex("#ae1c28"), white, hex("#21468b")});
    else if (id == "ru") horizontal({white, hex("#0039a6"), hex("#d52b1e")});
    else if (id == "pl") horizontal({white, hex("#dc143c")});
    else if (id == "es") horizontal({hex("#aa151b"), hex("#f1bf00"), hex("#f1bf00"), hex("#aa151b")});
    else if (id == "pt") {
        fill(r, hex("#da291c"));
        fill({r.x, r.y, r.w * 0.4f, r.h}, hex("#046a38"));
        const float cx = r.x + r.w * 0.4f, cy = r.y + r.h / 2;
        circle(cx, cy, r.h * 0.24f, hex("#ffe000"));
        circle(cx, cy, r.h * 0.15f, hex("#da291c"));
        fill({cx - r.h * 0.07f, cy - r.h * 0.09f, r.h * 0.14f, r.h * 0.18f}, white);
    } else if (id == "da") nordic(hex("#c8102e"), white, Color{0, 0, 0, 0});
    else if (id == "no") nordic(hex("#ba0c2f"), white, hex("#00205b"));
    else if (id == "sv") nordic(hex("#006aa7"), hex("#fecc00"), Color{0, 0, 0, 0});
    else if (id == "tr") {
        const Color red = hex("#e30a17");
        fill(r, red);
        const float h = r.h, cx = r.x + r.w * 0.36f, cy = r.y + h / 2;
        circle(cx, cy, h * 0.25f, white);
        circle(cx + h * 0.0625f, cy, h * 0.2f, red);
        // Five-pointed star, as a fan around its centre.
        const float sx = cx + h * 0.29f;
        SDL_FPoint pts[10];
        for (int i = 0; i < 10; ++i) {
            const float rad = h * (i % 2 == 0 ? 0.12f : 0.05f);
            const float ang = kPi + float(i) * 2 * kPi / 10;
            pts[i] = {sx + std::cos(ang) * rad, cy + std::sin(ang) * rad};
        }
        for (int i = 0; i < 10; ++i) triangle({sx, cy}, pts[i], pts[(i + 1) % 10], white);
    } else if (id == "en") {
        const Color blue = hex("#012169"), red = hex("#c8102e");
        fill(r, blue);
        // The diagonals overrun the corners: clip them to the flag.
        SDL_Rect old{};
        const bool clipped = SDL_RenderClipEnabled(r_);
        if (clipped) SDL_GetRenderClipRect(r_, &old);
        const SDL_Rect clip{int(std::floor(r.x)), int(std::floor(r.y)), int(std::ceil(r.w)), int(std::ceil(r.h))};
        SDL_SetRenderClipRect(r_, &clip);
        const SDL_FPoint a{r.x, r.y}, b{r.x + r.w, r.y + r.h}, c{r.x, r.y + r.h}, d{r.x + r.w, r.y};
        const float diag = r.h * 0.2f;
        band(a, b, diag, white);
        band(c, d, diag, white);
        band(a, b, diag * 0.4f, red);
        band(c, d, diag * 0.4f, red);
        SDL_SetRenderClipRect(r_, clipped ? &old : nullptr);
        const float unit = r.h / 30.0f, cx = r.x + r.w / 2, cy = r.y + r.h / 2;
        fill({cx - unit * 5, r.y, unit * 10, r.h}, white);
        fill({r.x, cy - unit * 5, r.w, unit * 10}, white);
        fill({cx - unit * 3, r.y, unit * 6, r.h}, red);
        fill({r.x, cy - unit * 3, r.w, unit * 6}, red);
    } else {
        fill(r, hex("#7d93a8"));
    }
    outline(r, Color{0, 0, 0, 115}, std::max(1.0f, px(1)));
}

// ---------------------------------------------------------------- glyphs

std::string Ui::key_name(SDL_Scancode sc) const {
    switch (sc) {
    case SDL_SCANCODE_SPACE: return T("Espace", "Space");
    case SDL_SCANCODE_RETURN: return T("Entrée", "Enter");
    case SDL_SCANCODE_KP_ENTER: return T("Entrée", "Enter");
    case SDL_SCANCODE_ESCAPE: return T("Échap", "Esc");
    case SDL_SCANCODE_BACKSPACE: return T("Retour", "Backspace");
    case SDL_SCANCODE_TAB: return "Tab";
    case SDL_SCANCODE_LSHIFT: return T("Maj", "Shift");
    case SDL_SCANCODE_RSHIFT: return T("Maj d", "R Shift");
    case SDL_SCANCODE_LCTRL: return "Ctrl";
    case SDL_SCANCODE_RCTRL: return T("Ctrl d", "R Ctrl");
    case SDL_SCANCODE_LALT: return "Alt";
    case SDL_SCANCODE_RALT: return "Alt Gr";
    default: break;
    }
    const char* n = SDL_GetScancodeName(sc);
    return (n && *n) ? n : "?";
}

PadFamily pad_family_of(SDL_GamepadType type) {
    switch (type) {
    case SDL_GAMEPAD_TYPE_PS3:
    case SDL_GAMEPAD_TYPE_PS4: return PadFamily::PlayStation;
    case SDL_GAMEPAD_TYPE_PS5: return PadFamily::PlayStation5;
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_PRO:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_LEFT:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_RIGHT:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_PAIR:
    case SDL_GAMEPAD_TYPE_GAMECUBE: return PadFamily::Nintendo;
    default: return PadFamily::Xbox;
    }
}

std::string Ui::button_name(SDL_GamepadButton b) const {
    const bool ps = pad_family == PadFamily::PlayStation || pad_family == PadFamily::PlayStation5;
    const bool ps5 = pad_family == PadFamily::PlayStation5;
    const bool nin = pad_family == PadFamily::Nintendo;
    const bool left_jc = pad_type == SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_LEFT;
    const bool pair = pad_type == SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_PAIR;
    if (b == kPadLeftTrigger) return ps ? "L2" : nin ? "ZL" : "LT";
    if (b == kPadRightTrigger) return ps ? "R2" : nin ? "ZR" : "RT";
    switch (b) {
    case SDL_GAMEPAD_BUTTON_START: return ps ? "Options" : nin ? (left_jc ? "−" : "+") : "Menu";
    case SDL_GAMEPAD_BUTTON_BACK: return ps5 ? "Create" : ps ? "Share" : nin ? "−" : T("Vue", "View");
    case SDL_GAMEPAD_BUTTON_GUIDE: return ps ? "PS" : nin ? (left_jc ? "Capture" : "Home") : "Xbox";
    // A single Joy-Con held sideways: its rail buttons are the shoulders.
    case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: return single_joycon() ? "SL" : ps ? "L1" : nin ? "L" : "LB";
    case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: return single_joycon() ? "SR" : ps ? "R1" : nin ? "R" : "RB";
    case SDL_GAMEPAD_BUTTON_LEFT_STICK: return ps ? "L3" : "LS";
    case SDL_GAMEPAD_BUTTON_RIGHT_STICK: return ps ? "R3" : "RS";
    case SDL_GAMEPAD_BUTTON_TOUCHPAD: return T("Pavé", "Touch pad");
    case SDL_GAMEPAD_BUTTON_MISC1:
        return ps5 ? T("Micro", "Mic") : nin ? "Capture" : T("Partage", "Share");
    // Joy-Con rails (pair or single), back paddles elsewhere.
    case SDL_GAMEPAD_BUTTON_RIGHT_PADDLE1: return nin ? (pair ? "SR d" : "SR") : "P1";
    case SDL_GAMEPAD_BUTTON_LEFT_PADDLE1: return nin ? (pair ? "SL g" : "SL") : "P3";
    case SDL_GAMEPAD_BUTTON_RIGHT_PADDLE2: return nin ? (pair ? "SL d" : "SL") : "P2";
    case SDL_GAMEPAD_BUTTON_LEFT_PADDLE2: return nin ? (pair ? "SR g" : "SR") : "P4";
    default: break;
    }
    const char* n = SDL_GetGamepadStringForButton(b);
    return n ? n : "?";
}

namespace {

bool is_arrow(SDL_Scancode sc) {
    return sc == SDL_SCANCODE_LEFT || sc == SDL_SCANCODE_RIGHT || sc == SDL_SCANCODE_UP || sc == SDL_SCANCODE_DOWN;
}

bool is_face(SDL_GamepadButton b) {
    return b == SDL_GAMEPAD_BUTTON_SOUTH || b == SDL_GAMEPAD_BUTTON_EAST || b == SDL_GAMEPAD_BUTTON_WEST ||
           b == SDL_GAMEPAD_BUTTON_NORTH;
}

bool is_dpad(SDL_GamepadButton b) {
    return b == SDL_GAMEPAD_BUTTON_DPAD_UP || b == SDL_GAMEPAD_BUTTON_DPAD_DOWN ||
           b == SDL_GAMEPAD_BUTTON_DPAD_LEFT || b == SDL_GAMEPAD_BUTTON_DPAD_RIGHT;
}

bool is_shoulder(SDL_GamepadButton b) {
    return b == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER || b == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER || is_pad_trigger(b);
}

} // namespace

// How a gamepad button is drawn, from its kind and the pad family.
enum class ButtonShape { Face, Dpad, Round, Shoulder, Trigger, Pill };

static ButtonShape shape_of(SDL_GamepadButton b, PadFamily fam) {
    if (is_face(b)) return ButtonShape::Face;
    if (is_dpad(b)) return ButtonShape::Dpad;
    if (is_pad_trigger(b)) return ButtonShape::Trigger;
    if (is_shoulder(b)) return ButtonShape::Shoulder;
    const bool ps = fam == PadFamily::PlayStation || fam == PadFamily::PlayStation5;
    // Small round buttons with a drawn symbol: Nintendo + − Home, Xbox Menu and View.
    if ((b == SDL_GAMEPAD_BUTTON_START || b == SDL_GAMEPAD_BUTTON_BACK) && !ps) return ButtonShape::Round;
    if (b == SDL_GAMEPAD_BUTTON_GUIDE && fam == PadFamily::Nintendo) return ButtonShape::Round;
    return ButtonShape::Pill;
}

float Ui::glyph_width(float h, const Glyph& g) {
    auto text_w = [&](const std::string& s) {
        int w = 0, hh = 0;
        if (TTF_Text* t = cached(Font::Count, s)) TTF_GetTextSize(t, &w, &hh);
        return float(w);
    };
    switch (g.kind) {
    case Glyph::Key:
        if (is_arrow(g.key)) return h;
        return std::max(h, text_w(key_name(g.key)) + h * 0.55f);
    case Glyph::Button:
        switch (shape_of(g.button, pad_family)) {
        case ButtonShape::Face:
        case ButtonShape::Dpad:
        case ButtonShape::Round: return h;
        case ButtonShape::Shoulder:
        case ButtonShape::Trigger: return std::max(h * 1.5f, text_w(button_name(g.button)) + h * 0.8f);
        default: return std::max(h * 1.4f, text_w(button_name(g.button)) + h * 0.8f);
        }
    case Glyph::DpadHorizontal:
    case Glyph::DpadVertical:
    case Glyph::Stick: return h;
    case Glyph::JoyButton: return std::max(h, text_w(std::to_string(g.joy_button + 1)) + h * 0.6f);
    default: return 0.0f;
    }
}

float Ui::glyph(float x, float cy, float h, const Glyph& g, bool dim) {
    const float w = glyph_width(h, g);
    const float k = dim ? 0.45f : 1.0f;
    const float y = cy - h / 2.0f;
    auto sym_text = [&](const std::string& s, float centre_x, Color c) {
        if (TTF_Text* t = cached(Font::Count, s)) {
            int tw = 0, th = 0;
            TTF_GetTextSize(t, &tw, &th);
            TTF_SetTextColor(t, c.r, c.g, c.b, c.a);
            TTF_DrawRendererText(t, std::round(centre_x - float(tw) / 2.0f), std::round(cy - float(th) / 2.0f));
        }
    };
    // A thick segment, as a quad.
    auto stroke = [&](SDL_FPoint p0, SDL_FPoint p1, float t, Color col) {
        float dx = p1.x - p0.x, dy = p1.y - p0.y, len = std::sqrt(dx * dx + dy * dy);
        if (len <= 0.0f) return;
        float nx = -dy / len * t / 2, ny = dx / len * t / 2;
        SDL_FPoint q[4] = {{p0.x + nx, p0.y + ny}, {p1.x + nx, p1.y + ny}, {p1.x - nx, p1.y - ny}, {p0.x - nx, p0.y - ny}};
        polygon(q, 4, col);
    };
    auto pill = [&](float px0, float py0, float pw, float ph, Color col) {
        float rad = std::min(pw, ph) / 2;
        circle(px0 + rad, py0 + ph / 2, rad, col);
        circle(px0 + pw - rad, py0 + ph / 2, rad, col);
        fill({px0 + rad, py0, pw - 2 * rad, ph}, col);
    };
    // Rectangle with rounded top corners (bumpers) or a rounded top (triggers).
    auto top_rounded = [&](float px0, float py0, float pw, float ph, float rad, Color col) {
        circle(px0 + rad, py0 + rad, rad, col);
        circle(px0 + pw - rad, py0 + rad, rad, col);
        fill({px0 + rad, py0, pw - 2 * rad, rad}, col);
        fill({px0, py0 + rad, pw, ph - rad}, col);
    };
    auto dpad = [&](int lit) { // lit: 0 horizontal, 1 vertical, or a button
        Color base = Color{70, 78, 92, 255}.alpha(k), on = Color{235, 240, 248, 255}.alpha(k);
        float a = h * 0.34f, cx = x + w / 2.0f;
        fill({cx - a / 2, y, a, h}, base);
        fill({x + (w - h) / 2, cy - a / 2, h, a}, base);
        auto arm = [&](int dir) {
            switch (dir) {
            case 0: fill({x + (w - h) / 2, cy - a / 2, (h - a) / 2, a}, on); break;     // left
            case 1: fill({cx + a / 2, cy - a / 2, (h - a) / 2, a}, on); break;          // right
            case 2: fill({cx - a / 2, y, a, (h - a) / 2}, on); break;                   // up
            case 3: fill({cx - a / 2, cy + a / 2, a, (h - a) / 2}, on); break;          // down
            }
        };
        if (lit == 0) { arm(0); arm(1); }
        else if (lit == 1) { arm(2); arm(3); }
        else if (lit == SDL_GAMEPAD_BUTTON_DPAD_LEFT) arm(0);
        else if (lit == SDL_GAMEPAD_BUTTON_DPAD_RIGHT) arm(1);
        else if (lit == SDL_GAMEPAD_BUTTON_DPAD_UP) arm(2);
        else arm(3);
    };
    const Color white = Color{245, 245, 245, 255}.alpha(k);
    const Color body = Color{48, 54, 68, 255}.alpha(k);

    switch (g.kind) {
    case Glyph::Key: {
        Color cap = Color{232, 238, 246, 255}.alpha(k), edge = Color{120, 132, 150, 255}.alpha(k);
        Color ink = Color{14, 20, 32, 255}.alpha(k);
        fill({x, y, w, h}, edge);
        fill({x + px(1), y + px(1), w - px(2), h - h * 0.14f}, cap);
        if (is_arrow(g.key)) {
            float a = h * 0.2f, cx = x + w / 2, c2 = cy - h * 0.04f;
            switch (g.key) {
            case SDL_SCANCODE_LEFT: triangle({cx - a, c2}, {cx + a, c2 - a}, {cx + a, c2 + a}, ink); break;
            case SDL_SCANCODE_RIGHT: triangle({cx + a, c2}, {cx - a, c2 + a}, {cx - a, c2 - a}, ink); break;
            case SDL_SCANCODE_UP: triangle({cx, c2 - a}, {cx + a, c2 + a}, {cx - a, c2 + a}, ink); break;
            default: triangle({cx, c2 + a}, {cx - a, c2 - a}, {cx + a, c2 - a}, ink); break;
            }
        } else {
            sym_text(key_name(g.key), x + w / 2, ink);
        }
        break;
    }
    case Glyph::Button: {
        const float cx = x + w / 2, rad = h / 2;
        switch (shape_of(g.button, pad_family)) {
        case ButtonShape::Dpad: dpad(int(g.button)); break;
        case ButtonShape::Face: {
            if (single_joycon()) {
                // A Joy-Con held sideways: its four buttons have no fixed letter
                // for each place, so the place itself is drawn, lit.
                const float d = h * 0.3f, r = h * 0.17f;
                const SDL_FPoint at[4] = {{cx, cy + d}, {cx + d, cy}, {cx - d, cy}, {cx, cy - d}}; // S E W N
                for (int i = 0; i < 4; ++i) {
                    const bool on = int(g.button) == i;
                    circle(at[i].x, at[i].y, r, on ? white : Color{78, 86, 100, 255}.alpha(k));
                }
                break;
            }
            SDL_GamepadButtonLabel lab = SDL_GetGamepadButtonLabelForType(pad_type, g.button);
            switch (lab) {
            case SDL_GAMEPAD_BUTTON_LABEL_CROSS:
            case SDL_GAMEPAD_BUTTON_LABEL_CIRCLE:
            case SDL_GAMEPAD_BUTTON_LABEL_SQUARE:
            case SDL_GAMEPAD_BUTTON_LABEL_TRIANGLE: {
                // DualShock 4: coloured symbols. DualSense: light grey, as printed on it.
                Color col = pad_family == PadFamily::PlayStation5          ? hex("#d9dde4")
                            : lab == SDL_GAMEPAD_BUTTON_LABEL_CROSS    ? hex("#82aef0")
                            : lab == SDL_GAMEPAD_BUTTON_LABEL_CIRCLE   ? hex("#ee7a72")
                            : lab == SDL_GAMEPAD_BUTTON_LABEL_SQUARE   ? hex("#df90d0")
                                                                       : hex("#4fcfa6");
                col = col.alpha(k);
                circle(cx, cy, rad, Color{30, 34, 44, 255}.alpha(k));
                float a = rad * 0.45f, t = std::max(1.5f, rad * 0.16f);
                if (lab == SDL_GAMEPAD_BUTTON_LABEL_CIRCLE) {
                    ring(cx, cy, a, t, col);
                } else if (lab == SDL_GAMEPAD_BUTTON_LABEL_SQUARE) {
                    outline({cx - a * 0.85f, cy - a * 0.85f, a * 1.7f, a * 1.7f}, col, t);
                } else if (lab == SDL_GAMEPAD_BUTTON_LABEL_TRIANGLE) {
                    SDL_FPoint p[3] = {{cx, cy - a}, {cx + a * 0.95f, cy + a * 0.7f}, {cx - a * 0.95f, cy + a * 0.7f}};
                    for (int i = 0; i < 3; ++i) stroke(p[i], p[(i + 1) % 3], t, col);
                } else { // cross: two thick diagonals
                    float c = a * 0.8f;
                    stroke({cx - c, cy - c}, {cx + c, cy + c}, t, col);
                    stroke({cx + c, cy - c}, {cx - c, cy + c}, t, col);
                }
                break;
            }
            default: {
                const char* letter = lab == SDL_GAMEPAD_BUTTON_LABEL_A   ? "A"
                                     : lab == SDL_GAMEPAD_BUTTON_LABEL_B ? "B"
                                     : lab == SDL_GAMEPAD_BUTTON_LABEL_X ? "X"
                                                                         : "Y";
                Color col;
                if (pad_type == SDL_GAMEPAD_TYPE_GAMECUBE)
                    col = letter[0] == 'A' ? hex("#2fb38a") : letter[0] == 'B' ? hex("#d8443c") : Color{150, 156, 168, 255};
                else if (pad_family == PadFamily::Nintendo) col = Color{60, 64, 74, 255};
                else col = letter[0] == 'A' ? hex("#5ec84b") : letter[0] == 'B' ? hex("#e5443b")
                         : letter[0] == 'X' ? hex("#3d8eef") : hex("#f0c02c");
                circle(cx, cy, rad, col.alpha(k));
                if (pad_family == PadFamily::Nintendo) ring(cx, cy, rad * 0.9f, std::max(1.0f, h * 0.04f), Color{120, 126, 140, 255}.alpha(k));
                sym_text(letter, cx, white);
                break;
            }
            }
            break;
        }
        case ButtonShape::Round: {
            circle(cx, cy, rad, body);
            const float t = std::max(1.5f, h * 0.09f), a = h * 0.22f;
            if (pad_family == PadFamily::Nintendo && g.button == SDL_GAMEPAD_BUTTON_GUIDE) {
                // Home: a small house.
                SDL_FPoint roof[3] = {{cx, cy - a * 1.05f}, {cx + a * 1.05f, cy - a * 0.05f}, {cx - a * 1.05f, cy - a * 0.05f}};
                polygon(roof, 3, white);
                fill({cx - a * 0.7f, cy - a * 0.1f, a * 1.4f, a * 1.0f}, white);
                fill({cx - a * 0.2f, cy + a * 0.35f, a * 0.4f, a * 0.55f}, body);
            } else if (pad_family == PadFamily::Nintendo) {
                // + and −, drawn so they keep their size in every font.
                stroke({cx - a, cy}, {cx + a, cy}, t, white);
                if (button_name(g.button) == "+") stroke({cx, cy - a}, {cx, cy + a}, t, white);
            } else if (g.button == SDL_GAMEPAD_BUTTON_START) {
                // Menu: three lines.
                for (int i = -1; i <= 1; ++i) stroke({cx - a, cy + i * a * 0.75f}, {cx + a, cy + i * a * 0.75f}, t * 0.8f, white);
            } else {
                // View: two overlapping windows.
                const float s = a * 1.15f, lt = std::max(1.0f, t * 0.6f);
                outline({cx - a * 0.9f, cy - a * 0.75f, s, s * 0.8f}, white, lt);
                fill({cx - a * 0.25f, cy - a * 0.15f, s, s * 0.8f}, body);
                outline({cx - a * 0.25f, cy - a * 0.15f, s, s * 0.8f}, white, lt);
            }
            break;
        }
        case ButtonShape::Shoulder:
            top_rounded(x, y + h * 0.12f, w, h * 0.76f, h * 0.3f, body);
            sym_text(button_name(g.button), cx, white);
            break;
        case ButtonShape::Trigger:
            top_rounded(x, y, w, h, h * 0.45f, body);
            fill({x, y + h - std::max(1.0f, h * 0.08f), w, std::max(1.0f, h * 0.08f)}, Color{110, 118, 134, 255}.alpha(k));
            sym_text(button_name(g.button), cx, white);
            break;
        default:
            if (g.button == SDL_GAMEPAD_BUTTON_TOUCHPAD) {
                fill({x, y + h * 0.1f, w, h * 0.8f}, body);
                outline({x, y + h * 0.1f, w, h * 0.8f}, Color{110, 118, 134, 255}.alpha(k), std::max(1.0f, h * 0.05f));
            } else {
                pill(x, y, w, h, body);
            }
            sym_text(button_name(g.button), cx, Color{240, 240, 240, 255}.alpha(k));
            break;
        }
        break;
    }
    case Glyph::DpadHorizontal: dpad(0); break;
    case Glyph::DpadVertical: dpad(1); break;
    case Glyph::Stick: {
        float cx = x + w / 2;
        circle(cx, cy, h / 2, Color{48, 54, 68, 255}.alpha(k));
        ring(cx, cy, h * 0.36f, std::max(1.5f, h * 0.08f), Color{200, 206, 216, 255}.alpha(k));
        sym_text("L", cx, Color{240, 240, 240, 255}.alpha(k));
        break;
    }
    case Glyph::JoyButton: {
        // Round arcade button with its number: red, the colour of a stick's fire button.
        Color button = Color{196, 52, 46, 255}.alpha(k);
        float rad = h / 2;
        circle(x + rad, cy, rad, button);
        circle(x + w - rad, cy, rad, button);
        fill({x + rad, y, w - 2 * rad, h}, button);
        ring(x + rad, cy, rad * 0.86f, std::max(1.0f, h * 0.05f), Color{255, 150, 140, 255}.alpha(k * 0.6f));
        if (w > h) ring(x + w - rad, cy, rad * 0.86f, std::max(1.0f, h * 0.05f), Color{255, 150, 140, 255}.alpha(k * 0.6f));
        sym_text(std::to_string(g.joy_button + 1), x + w / 2, Color{255, 255, 255, 255}.alpha(k));
        break;
    }
    default: break;
    }
    return w;
}

} // namespace ae
