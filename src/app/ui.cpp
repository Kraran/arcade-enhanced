#include "ui.h"

#include "assets.h"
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
    default: return "";
    }
}

TTF_Font* open_font(FontFile f, float px) {
    const assets::Blob* b = assets::find(font_file(f));
    if (!b) {
        SDL_Log("font missing: %s", font_file(f));
        return nullptr;
    }
    SDL_IOStream* io = SDL_IOFromConstMem(b->data, b->size);
    TTF_Font* font = TTF_OpenFontIO(io, true, std::max(6.0f, std::round(px)));
    if (!font) SDL_Log("font %s: %s", font_file(f), SDL_GetError());
    return font;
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

std::string upper_utf8(const std::string& s) {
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
        if (cp >= 'a' && cp <= 'z') cp -= 0x20;
        else if (cp >= 0xE0 && cp <= 0xFE && cp != 0xF7) cp -= 0x20;
        else if (cp == 0xFF) cp = 0x178;
        else if (cp == 0x153) cp = 0x152;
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
    clear_cache();
    for (auto*& f : fonts_) if (f) { TTF_CloseFont(f); f = nullptr; }
    for (auto*& f : symbol_) if (f) { TTF_CloseFont(f); f = nullptr; }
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
    for (auto*& f : fonts_) if (f) { TTF_CloseFont(f); f = nullptr; }
    for (auto*& f : symbol_) if (f) { TTF_CloseFont(f); f = nullptr; }
    const ThemeType& t = theme_->type;
    fonts_[size_t(Font::Title)] = open_font(t.title_font, t.title_px * scale);
    fonts_[size_t(Font::Heading)] = open_font(t.title_font, t.heading_px * scale);
    fonts_[size_t(Font::Body)] = open_font(t.body_font, t.body_px * scale);
    fonts_[size_t(Font::Small)] = open_font(t.body_font, t.small_px * scale);
    fonts_[size_t(Font::Score)] = open_font(t.score_font, t.score_px * scale);
    symbol_[0] = open_font(FontFile::Rajdhani, 25 * scale);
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
    TTF_SetTextColor(t, c.r, c.g, c.b, c.a);
    TTF_DrawRendererText(t, std::round(x), std::round(y));
    return float(w);
}

float Ui::text_shadowed(Font f, float x, float y, const std::string& s, Color c, Color shadow, float off, Align a) {
    if (off > 0.0f) text(f, x + off, y + off, s, shadow, a);
    return text(f, x, y, s, c, a);
}

float Ui::paragraph(Font f, float x, float y, float width, const std::string& s, Color c) {
    TTF_Text* t = cached(f, s, int(width));
    if (!t) return 0.0f;
    int w = 0, h = 0;
    TTF_GetTextSize(t, &w, &h);
    TTF_SetTextColor(t, c.r, c.g, c.b, c.a);
    TTF_DrawRendererText(t, std::round(x), std::round(y));
    return float(h);
}

std::string Ui::label(const std::string& s) const { return theme_->type.upper ? upper_utf8(s) : s; }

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

// Corners of a box slanted by skew (top edge shifted right by skew * h,
// bottom edge left) with each corner cut by cut pixels, clockwise on screen
// from the top-left. Convex. Returns the number of points (4 or 8).
int shape_points(const SDL_FRect& r, float skew, float cut, SDL_FPoint out[8]) {
    const float s = skew * r.h;
    const SDL_FPoint p[4] = {{r.x + s, r.y}, {r.x + r.w, r.y}, {r.x + r.w - s, r.y + r.h}, {r.x, r.y + r.h}};
    cut = std::min(cut, std::min(r.w, r.h) * 0.5f);
    if (cut <= 0.0f) {
        for (int i = 0; i < 4; ++i) out[i] = p[i];
        return 4;
    }
    int n = 0;
    for (int i = 0; i < 4; ++i) {
        const SDL_FPoint a = p[(i + 3) % 4], b = p[i], c = p[(i + 1) % 4];
        auto toward = [&](SDL_FPoint q) {
            const float dx = q.x - b.x, dy = q.y - b.y, len = std::sqrt(dx * dx + dy * dy);
            return len > 0.0f ? SDL_FPoint{b.x + dx / len * cut, b.y + dy / len * cut} : b;
        };
        out[n++] = toward(a);
        out[n++] = toward(c);
    }
    return n;
}

} // namespace

void Ui::shape_fill(const SDL_FRect& r, Color top, Color bottom, float skew, float cut) {
    SDL_FPoint p[8];
    const int n = shape_points(r, skew, cut, p);
    const SDL_FColor a = top.f(), b = bottom.f();
    SDL_Vertex v[8];
    for (int i = 0; i < n; ++i) {
        const float k = r.h > 0.0f ? std::clamp((p[i].y - r.y) / r.h, 0.0f, 1.0f) : 0.0f;
        v[i] = vtx(p[i].x, p[i].y,
                   SDL_FColor{a.r + (b.r - a.r) * k, a.g + (b.g - a.g) * k, a.b + (b.b - a.b) * k,
                              a.a + (b.a - a.a) * k});
    }
    int idx[18];
    int m = 0;
    for (int i = 1; i + 1 < n; ++i) {
        idx[m++] = 0;
        idx[m++] = i;
        idx[m++] = i + 1;
    }
    SDL_SetRenderDrawBlendMode(r_, SDL_BLENDMODE_BLEND);
    SDL_RenderGeometry(r_, nullptr, v, n, idx, m);
}

void Ui::shape_outline(const SDL_FRect& r, Color c, float t, float skew, float cut) {
    if (skew == 0.0f && cut <= 0.0f) {
        outline(r, c, t); // pixel-exact edges for plain rectangles
        return;
    }
    SDL_FPoint o[8];
    const int n = shape_points(r, skew, cut, o);
    // Inner ring: each corner moved inwards so that every edge is t thick
    // (mitred). Points run clockwise on screen, so the inward normal of an
    // edge (dx, dy) is (-dy, dx).
    SDL_FPoint in[8];
    for (int i = 0; i < n; ++i) {
        const SDL_FPoint a = o[(i + n - 1) % n], b = o[i], c2 = o[(i + 1) % n];
        auto normal = [](SDL_FPoint p0, SDL_FPoint p1) {
            const float dx = p1.x - p0.x, dy = p1.y - p0.y, len = std::sqrt(dx * dx + dy * dy);
            return len > 0.0f ? SDL_FPoint{-dy / len, dx / len} : SDL_FPoint{0, 0};
        };
        const SDL_FPoint n1 = normal(a, b), n2 = normal(b, c2);
        const float d = std::max(0.2f, 1.0f + n1.x * n2.x + n1.y * n2.y);
        in[i] = {b.x + (n1.x + n2.x) * t / d, b.y + (n1.y + n2.y) * t / d};
    }
    const SDL_FColor col = c.f();
    SDL_Vertex v[16];
    for (int i = 0; i < n; ++i) {
        v[i] = vtx(o[i].x, o[i].y, col);
        v[n + i] = vtx(in[i].x, in[i].y, col);
    }
    int idx[48];
    int m = 0;
    for (int i = 0; i < n; ++i) {
        const int j = (i + 1) % n;
        const int q[6] = {i, j, n + j, i, n + j, n + i};
        for (int e : q) idx[m++] = e;
    }
    SDL_SetRenderDrawBlendMode(r_, SDL_BLENDMODE_BLEND);
    SDL_RenderGeometry(r_, nullptr, v, 2 * n, idx, m);
}

void Ui::box(const SDL_FRect& r, Color fill_c, Color border, float t) {
    const float cut = px(theme_->shape.panel_corner);
    if (cut <= 0.0f) fill(r, fill_c);
    else shape_fill(r, fill_c, fill_c, 0.0f, cut);
    if (t > 0.0f) shape_outline(r, border, t, 0.0f, cut);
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

// ---------------------------------------------------------------- widgets

// Animated background, in the theme's style. Entirely procedural.
void Ui::backdrop(float w, float h, double t, float flash) {
    switch (theme_->decor.backdrop) {
    case Backdrop::Radial: backdrop_radial(w, h, t); break;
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

void Ui::panel_box(const SDL_FRect& r) {
    const Theme& th = *theme_;
    box(r, th.panel, th.panel_border, std::max(1.0f, px(th.shape.border)));
}

void Ui::field_box(const SDL_FRect& r) {
    const Theme& th = *theme_;
    box(r, th.field_dim, th.panel_border, std::max(1.0f, px(th.shape.box_border)));
}

void Ui::dialog_box(const SDL_FRect& r) {
    const Theme& th = *theme_;
    box(r, th.panel.with_alpha(250), th.accent, std::max(1.0f, px(th.shape.border)));
}

// The theme's emblem, then the name in two lines.
void Ui::logo(float x, float y, float w, double t) {
    const Theme& th = *theme_;
    float lh = line_height(Font::Title);
    float size = lh * 0.95f;
    switch (th.decor.emblem) {
    case Emblem::Diamonds: emblem_diamonds(x + size * 0.5f, y + lh * 0.55f, size, t); break;
    }

    float tx = x + size + px(18);
    float off = px(th.shape.shadow_offset);
    text_shadowed(Font::Title, tx, y, label("Arcade"), th.title, th.title_shadow, std::max(off, px(3)));
    const std::string sub = th.type.subtitle;
    text(Font::Heading, tx + px(2), y + lh * 1.04f, sub, th.accent);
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

void Ui::button(const SDL_FRect& r, const std::string& txt, const std::string& value, const Glyph& g,
                ButtonState s, double t) {
    const Theme& th = *theme_;
    const ThemeShape& sh = th.shape;
    const float skew = sh.skew;
    const float sk = skew * r.h;
    const float cut = px(sh.button_corner);
    const float border = std::max(1.0f, px(sh.border));
    if (sh.shadow_offset > 0.0f) {
        float o = px(sh.shadow_offset);
        shape_fill({r.x + o, r.y + o, r.w, r.h}, Color{0, 0, 0, 150}, Color{0, 0, 0, 150}, skew, cut);
    }
    if (s.focused) {
        if (th.decor.focus == FocusMark::Glow && sh.glow > 0.0f) {
            float glow = px(sh.glow) * (0.8f + 0.2f * float(std::sin(t * 4.0)));
            SDL_FRect halo{r.x - glow, r.y - glow, r.w + 2 * glow, r.h + 2 * glow};
            shape_outline(halo, th.focus_glow, glow, skew, cut > 0.0f ? cut + glow * 0.41f : 0.0f);
        }
        shape_fill(r, th.focus_top, th.focus_bottom, skew, cut);
        shape_outline(r, th.focus_border, border, skew, cut);
    } else {
        shape_fill(r, th.button_top, th.button_bottom, skew, cut);
        shape_outline(r, s.hovered && s.enabled ? th.hover_border : th.button_border, border, skew, cut);
    }
    Color tc = s.focused ? th.focus_text : th.button_text;
    if (!s.enabled) tc = th.muted.alpha(0.6f);
    float lh = line_height(Font::Body);
    float ty = r.y + (r.h - lh) / 2.0f + px(1);
    text(Font::Body, r.x + sk + px(22), ty, label(txt), tc);

    float right = r.x + r.w - px(22) - sk * 0.5f;
    Color vc = s.focused ? th.focus_text : th.accent;
    if (!s.enabled) vc = th.muted.alpha(0.6f);
    float arrow = px(9);
    float cy = r.y + r.h / 2.0f;
    float vw = 0.0f;
    if (s.slider >= 0.0f) {
        // Value on the right, a bar with a knob between the label and the value.
        text(Font::Body, right, ty, label(value), vc, Align::Right);
        const SDL_FRect tr = slider_track(r);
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
    if (g.kind != Glyph::None) {
        float gh = r.h * 0.62f;
        vw = glyph_width(gh, g);
        glyph(right - vw - (s.adjustable ? arrow * 2.4f : 0.0f), cy, gh, g, !s.enabled);
    } else if (!value.empty()) {
        vw = measure(Font::Body, label(value)).x;
        text(Font::Body, right - (s.adjustable ? arrow * 2.4f : 0.0f), ty, label(value), vc, Align::Right);
    }
    if (s.adjustable && s.focused && vw > 0.0f) {
        float xr = right;
        triangle({xr - arrow, cy - arrow}, {xr, cy}, {xr - arrow, cy + arrow}, vc);
        float xl = right - arrow * 2.4f - vw - arrow * 2.0f;
        triangle({xl + arrow, cy - arrow}, {xl + arrow, cy + arrow}, {xl, cy}, vc);
    }
}

SDL_FRect Ui::slider_track(const SDL_FRect& r) {
    const float sk = theme_->shape.skew * r.h;
    const float right = r.x + r.w - px(22) - sk * 0.5f;
    const float x1 = right - measure(Font::Body, label("100 %")).x - px(26);
    const float x0 = std::min(x1 - px(60), r.x + r.w * 0.40f);
    return {x0, r.y, x1 - x0, r.h};
}

// ---------------------------------------------------------------- glyphs

std::string Ui::key_name(SDL_Scancode sc) const {
    switch (sc) {
    case SDL_SCANCODE_SPACE: return french ? "Espace" : "Space";
    case SDL_SCANCODE_RETURN: return french ? "Entrée" : "Enter";
    case SDL_SCANCODE_KP_ENTER: return french ? "Entrée" : "Enter";
    case SDL_SCANCODE_ESCAPE: return french ? "Échap" : "Esc";
    case SDL_SCANCODE_BACKSPACE: return french ? "Retour" : "Backspace";
    case SDL_SCANCODE_TAB: return "Tab";
    case SDL_SCANCODE_LSHIFT: return french ? "Maj" : "Shift";
    case SDL_SCANCODE_RSHIFT: return french ? "Maj d" : "R Shift";
    case SDL_SCANCODE_LCTRL: return "Ctrl";
    case SDL_SCANCODE_RCTRL: return french ? "Ctrl d" : "R Ctrl";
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
    case SDL_GAMEPAD_BUTTON_BACK: return ps5 ? "Create" : ps ? "Share" : nin ? "−" : (french ? "Vue" : "View");
    case SDL_GAMEPAD_BUTTON_GUIDE: return ps ? "PS" : nin ? (left_jc ? "Capture" : "Home") : "Xbox";
    // A single Joy-Con held sideways: its rail buttons are the shoulders.
    case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: return single_joycon() ? "SL" : ps ? "L1" : nin ? "L" : "LB";
    case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: return single_joycon() ? "SR" : ps ? "R1" : nin ? "R" : "RB";
    case SDL_GAMEPAD_BUTTON_LEFT_STICK: return ps ? "L3" : "LS";
    case SDL_GAMEPAD_BUTTON_RIGHT_STICK: return ps ? "R3" : "RS";
    case SDL_GAMEPAD_BUTTON_TOUCHPAD: return french ? "Pavé" : "Touch pad";
    case SDL_GAMEPAD_BUTTON_MISC1:
        return ps5 ? (french ? "Micro" : "Mic") : nin ? "Capture" : (french ? "Partage" : "Share");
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
        Color body = Color{196, 52, 46, 255}.alpha(k);
        float rad = h / 2;
        circle(x + rad, cy, rad, body);
        circle(x + w - rad, cy, rad, body);
        fill({x + rad, y, w - 2 * rad, h}, body);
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
