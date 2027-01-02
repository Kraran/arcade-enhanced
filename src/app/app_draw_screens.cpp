#include "app.h"

// Drawing (full screens and entry point): game emblems, About dialog and
// draw(). The game selector is in app_draw_selector.cpp.

namespace ae::app {

void App::draw_game_emblem(const ae::GameInfo& g, const SDL_FRect& r, bool lit, double t) {
    const ae::Theme& th = ui.th();
    const float vis = lit ? 1.0f : 0.78f;
    const ae::Color c = th.accent.alpha(vis);
    const ae::Color hi = th.title.alpha(vis);
    const float cx = r.x + r.w * 0.5f, cy = r.y + r.h * 0.5f;
    const float u = std::min(r.w, r.h) / 10.0f;
    const std::string_view id(g.id);

    auto stars = [&](int count, float speed, ae::Color col) {
        const float dot = std::max(1.3f, u * 0.11f);
        for (int k = 0; k < count; ++k) {
            const float sx = r.x + r.w * (0.04f + 0.92f * float((k * 37 + 13) % 97) / 97.0f);
            const float sy0 = float((k * 53 + 29) % 89) / 89.0f;
            const float drift = (lit && speed > 0.0f) ? float(std::fmod(t * speed + k * 0.13, 1.0)) : 0.0f;
            const float sy = r.y + r.h * (0.05f + 0.90f * std::fmod(sy0 + drift, 1.0f));
            const float tw = (k % 3 == 0 && lit) ? (0.55f + 0.45f * float(std::sin(t * 4.0 + k))) : 0.65f;
            ui.fill({sx, sy, dot, dot}, col.alpha(tw * vis));
        }
    };

    auto vec_line = [&](SDL_FPoint a, SDL_FPoint b, float w, ae::Color col) {
        ui.line(a, b, w * 2.5f, col.alpha(lit ? 0.24f : 0.14f));
        ui.line(a, b, w, col);
    };

    auto vec_poly = [&](const SDL_FPoint* pts, int n, float w, ae::Color col, bool closed) {
        for (int i = 0; i + 1 < n; ++i) vec_line(pts[i], pts[i + 1], w, col);
        if (closed && n >= 3) vec_line(pts[n - 1], pts[0], w, col);
    };

    if (id == "invaders") {
        // Classic stylized pixel-art alien rows, notched shields, laser cannon and saucer.
        stars(10, 0.0f, th.muted);
        static const char* const kSquid[5] = {
            "..XXX..",
            ".XXXXX.",
            "XX.X.XX",
            "XXXXXXX",
            ".X...X.",
        };
        static const char* const kCrab[5] = {
            ".X...X.",
            "..XXX..",
            "XXXXXXX",
            "XX.X.XX",
            "X.....X",
        };
        static const char* const kOcto[5] = {
            "..XXX..",
            "XXXXXXX",
            "X.XXX.X",
            "XXXXXXX",
            "X..X..X",
        };
        static const char* const kSaucer[3] = {
            "..XXXXX..",
            "XXXXXXXXX",
            ".X..X..X.",
        };
        const float cell = std::max(1.5f, std::min(r.w / 72.0f, u * 0.21f));
        const float spx = std::min(r.w * 0.115f, cell * 10.5f);
        const float step = lit ? (std::fmod(t * 1.6, 2.0) < 1.0 ? -cell * 1.5f : cell * 1.5f) : 0.0f;
        const ae::Color saucer_col = ae::Color{255, 82, 92, 255}.alpha(vis);
        const float ufo_x = lit ? (r.x + r.w * (0.14f + 0.72f * float(std::fmod(t * 0.22, 1.0)))) : (r.x + r.w * 0.76f);
        ui.pixels(kSaucer, 3, ufo_x - cell * 4.5f, r.y + u * 0.65f, cell * 0.85f, saucer_col);

        const char* const* sprites[3] = {kSquid, kCrab, kOcto};
        const ae::Color row_cols[3] = {hi, c, c.alpha(0.85f * vis)};
        for (int row = 0; row < 3; ++row) {
            const float y = r.y + u * (1.75f + float(row) * 1.45f);
            for (int col = 0; col < 7; ++col) {
                const float x = cx + (float(col) - 3.0f) * spx + step - cell * 3.5f;
                ui.pixels(sprites[row], 5, x, y, cell, row_cols[row]);
            }
        }
        // Four notched defense shields.
        const ae::Color bunker = ae::Color{82, 232, 130, 255}.alpha(vis * 0.88f);
        const float by = r.y + r.h - u * 2.85f;
        const float bw = u * 1.35f, bh = u * 0.78f;
        for (int k = 0; k < 4; ++k) {
            const float bx = cx + (float(k) - 1.5f) * (r.w * 0.21f) - bw * 0.5f;
            ui.fill({bx, by, bw, bh * 0.58f}, bunker);
            ui.fill({bx, by + bh * 0.55f, bw * 0.30f, bh * 0.45f}, bunker);
            ui.fill({bx + bw * 0.70f, by + bh * 0.55f, bw * 0.30f, bh * 0.45f}, bunker);
        }
        // Player cannon + laser bolt + baseline.
        const float px = cx + (lit ? float(std::sin(t * 1.4)) * r.w * 0.16f : 0.0f);
        const float gy = r.y + r.h - u * 0.7f;
        ui.fill({r.x + u * 0.8f, gy, r.w - u * 1.6f, std::max(1.2f, u * 0.12f)}, bunker.alpha(0.55f));
        ui.fill({px - u * 0.85f, gy - u * 0.62f, u * 1.7f, u * 0.45f}, bunker);
        ui.fill({px - u * 0.22f, gy - u * 1.0f, u * 0.44f, u * 0.42f}, bunker);
        if (lit) {
            const float sy = gy - u * 1.4f - float(std::fmod(t * 2.6, 1.0)) * (r.h * 0.56f);
            ui.fill({px - u * 0.09f, sy, u * 0.18f, u * 0.75f}, hi);
        }
        return;
    }

    if (id == "pacman") {
        // Blue-walled arcade maze corridor, pellets, chomping yellow Pac-Man and two ghosts.
        const ae::Color wall = ae::Color{48, 118, 255, 255}.alpha(vis * 0.92f);
        const ae::Color dot_col = ae::Color{255, 224, 170, 255}.alpha(vis);
        const ae::Color pac_col = ae::Color{255, 222, 42, 255}.alpha(vis);
        const ae::Color bg_col{6, 10, 18, 255};
        const float lw = std::max(2.0f, u * 0.24f);
        const float x0 = r.x + r.w * 0.06f, x1 = r.x + r.w * 0.94f;
        const float y0 = r.y + u * 0.85f, y1 = r.y + r.h - u * 0.85f;
        // Outer maze walls with side tunnel gaps.
        const float gap = u * 1.8f;
        ui.fill({x0, y0, x1 - x0, lw}, wall);
        ui.fill({x0, y1 - lw, x1 - x0, lw}, wall);
        ui.fill({x0, y0, lw, (cy - gap * 0.5f) - y0}, wall);
        ui.fill({x0, cy + gap * 0.5f, lw, y1 - (cy + gap * 0.5f)}, wall);
        ui.fill({x1 - lw, y0, lw, (cy - gap * 0.5f) - y0}, wall);
        ui.fill({x1 - lw, cy + gap * 0.5f, lw, y1 - (cy + gap * 0.5f)}, wall);
        // Inner corridor rails framing the middle lane.
        const float lane_h = u * 2.5f;
        const float rx0 = x0 + r.w * 0.16f, rx1 = x1 - r.w * 0.16f;
        const float ry_top = cy - lane_h * 0.5f, ry_bot = cy + lane_h * 0.5f;
        ui.fill({rx0, ry_top - lw, (rx1 - rx0) * 0.36f, lw}, wall);
        ui.fill({rx1 - (rx1 - rx0) * 0.36f, ry_top - lw, (rx1 - rx0) * 0.36f, lw}, wall);
        ui.fill({rx0, ry_bot, (rx1 - rx0) * 0.36f, lw}, wall);
        ui.fill({rx1 - (rx1 - rx0) * 0.36f, ry_bot, (rx1 - rx0) * 0.36f, lw}, wall);

        // Top & bottom pellet rows + pulsing power pellets.
        const float top_lane = (y0 + ry_top) * 0.5f;
        const float bot_lane = (y1 + ry_bot) * 0.5f;
        for (int k = 0; k < 9; ++k) {
            const float dx = x0 + u * 1.4f + float(k) * (x1 - x0 - u * 2.8f) / 8.0f;
            ui.circle(dx, top_lane, u * 0.18f, dot_col);
            ui.circle(dx, bot_lane, u * 0.18f, dot_col);
        }
        const float pulse = lit ? (0.76f + 0.24f * float(std::sin(t * 6.5))) : 0.90f;
        ui.circle(x0 + u * 1.25f, top_lane, u * 0.46f * pulse, dot_col);
        ui.circle(x1 - u * 1.25f, bot_lane, u * 0.46f * pulse, dot_col);

        // Middle lane pellets ahead of Pac-Man.
        const float travel = lit ? float(std::fmod(t * 0.24, 1.0)) : 0.28f;
        const float pac_x = x0 + u * 2.0f + travel * (x1 - x0 - u * 4.4f);
        for (int k = 0; k < 9; ++k) {
            const float dx = x0 + u * 1.4f + float(k) * (x1 - x0 - u * 2.8f) / 8.0f;
            if (dx > pac_x + u * 0.7f) ui.circle(dx, cy, u * 0.20f, dot_col);
        }

        // Stylized chomping Pac-Man.
        const float pr = u * 0.95f;
        ui.circle(pac_x, cy, pr, pac_col);
        const float mouth = lit ? (0.18f + 0.48f * std::abs(float(std::sin(t * 9.0)))) : 0.48f;
        ui.triangle({pac_x - pr * 0.05f, cy}, {pac_x + pr * 1.15f, cy - pr * mouth},
                    {pac_x + pr * 1.15f, cy + pr * mouth}, bg_col);

        // Two stylized ghosts (red & cyan) patrolling.
        auto ghost = [&](float gx, float gy, ae::Color gcol) {
            const float gr = u * 0.80f;
            ui.circle(gx, gy - gr * 0.15f, gr, gcol);
            ui.fill({gx - gr, gy - gr * 0.15f, gr * 2.0f, gr * 0.95f}, gcol);
            // Wavy skirt notches.
            for (int i = 0; i < 3; ++i) {
                const float nx = gx - gr * 0.65f + float(i) * gr * 0.65f;
                ui.triangle({nx - gr * 0.22f, gy + gr * 0.82f}, {nx + gr * 0.22f, gy + gr * 0.82f},
                            {nx, gy + gr * 0.45f}, bg_col);
            }
            // Eyes.
            const ae::Color white = ae::Color{255, 255, 255, 255}.alpha(vis);
            const ae::Color pupil = ae::Color{24, 56, 180, 255}.alpha(vis);
            ui.circle(gx - gr * 0.34f, gy - gr * 0.18f, gr * 0.26f, white);
            ui.circle(gx + gr * 0.34f, gy - gr * 0.18f, gr * 0.26f, white);
            ui.circle(gx - gr * 0.24f, gy - gr * 0.18f, gr * 0.12f, pupil);
            ui.circle(gx + gr * 0.44f, gy - gr * 0.18f, gr * 0.12f, pupil);
        };
        const float gbob = lit ? float(std::sin(t * 5.0)) * u * 0.14f : 0.0f;
        const float g1x = x0 + u * 2.0f + std::fmod(travel + 0.38f, 1.0f) * (x1 - x0 - u * 4.4f);
        const float g2x = x0 + u * 2.0f + std::fmod(travel + 0.62f, 1.0f) * (x1 - x0 - u * 4.4f);
        ghost(g1x, cy + gbob, ae::Color{255, 68, 72, 255}.alpha(vis));
        ghost(g2x, cy - gbob, ae::Color{64, 224, 255, 255}.alpha(vis));
        return;
    }

    if (id == "galaxian") {
        // Wide colorful winged formation over scrolling stars, swooping diver and player starfighter.
        stars(18, 0.12f, th.muted);
        auto alien = [&](float x, float y, float s, ae::Color wings, ae::Color core) {
            ui.triangle({x - s * 1.15f, y - s * 0.35f}, {x - s * 0.15f, y + s * 0.45f}, {x - s * 0.25f, y - s * 0.15f},
                        wings);
            ui.triangle({x + s * 1.15f, y - s * 0.35f}, {x + s * 0.15f, y + s * 0.45f}, {x + s * 0.25f, y - s * 0.15f},
                        wings);
            ui.fill({x - s * 0.22f, y - s * 0.45f, s * 0.44f, s * 0.85f}, core);
        };
        const float sway = lit ? float(std::sin(t * 1.8)) * r.w * 0.045f : 0.0f;
        const float s = u * 0.62f;
        const float spx = std::min(r.w * 0.105f, u * 2.05f);
        const ae::Color gold = ae::Color{255, 214, 64, 255}.alpha(vis);
        const ae::Color red = ae::Color{255, 78, 92, 255}.alpha(vis);
        const ae::Color blue = ae::Color{76, 178, 255, 255}.alpha(vis);
        const int counts[3] = {3, 5, 7};
        const ae::Color wcols[3] = {gold, red, blue};
        for (int row = 0; row < 3; ++row) {
            const int cnt = counts[row];
            const float y = r.y + u * (1.55f + float(row) * 1.45f);
            for (int col = 0; col < cnt; ++col) {
                if (row == 1 && col == cnt - 1 && lit) continue; // diving right now
                const float x = cx + sway + (float(col) - float(cnt - 1) * 0.5f) * spx;
                alien(x, y, s, wcols[row], hi);
            }
        }
        // Swooping diver along the right flank.
        if (lit) {
            const float p = float(std::fmod(t * 0.55, 1.0));
            const float dx = cx + r.w * 0.24f + float(std::sin(p * 3.14159f * 1.8f)) * r.w * 0.14f;
            const float dy = r.y + u * 2.5f + p * (r.h - u * 4.2f);
            alien(dx, dy, s * 1.05f, red, gold);
        }
        // Player starfighter + laser.
        const float shipx = cx + (lit ? float(std::sin(t * 1.25)) * r.w * 0.18f : 0.0f);
        const float base = r.y + r.h - u * 0.85f;
        ui.triangle({shipx - u * 1.05f, base}, {shipx + u * 1.05f, base}, {shipx, base - u * 1.35f}, hi);
        ui.triangle({shipx - u * 0.55f, base - u * 0.1f}, {shipx + u * 0.55f, base - u * 0.1f},
                    {shipx, base - u * 0.85f}, red);
        ui.fill({shipx - u * 0.10f, base - u * 1.65f, u * 0.20f, u * 0.45f}, gold);
        if (lit) {
            const float sy = base - u * 2.0f - float(std::fmod(t * 2.7, 1.0)) * (r.h * 0.52f);
            ui.fill({shipx - u * 0.08f, sy, u * 0.16f, u * 0.72f}, gold);
        }
        return;
    }

    if (id == "mouncrst") {
        // Crescent moon, round one-eyed aliens, the three-stage rocket docking (stage 3 coming down).
        stars(18, 0.10f, th.muted);
        const ae::Color moon_c = ae::Color{255, 226, 120, 255}.alpha(vis);
        ui.circle(r.x + r.w * 0.80f, r.y + u * 1.9f, u * 1.25f, moon_c);
        ui.circle(r.x + r.w * 0.80f + u * 0.55f, r.y + u * 1.6f, u * 1.1f, ae::Color{6, 10, 18, 255}.alpha(vis));
        // Cold Eyes: round bodies with a big eye, swaying.
        const ae::Color eye_body = ae::Color{86, 210, 255, 255}.alpha(vis);
        const ae::Color pupil = ae::Color{255, 70, 90, 255}.alpha(vis);
        for (int k = 0; k < 4; ++k) {
            const float sway = lit ? float(std::sin(t * 2.2 + k * 1.3)) * u * 0.55f : 0.0f;
            const float ex = r.x + r.w * (0.16f + 0.18f * float(k)) + sway, ey = r.y + u * (1.5f + float(k % 2) * 1.1f);
            ui.circle(ex, ey, u * 0.55f, eye_body);
            ui.circle(ex, ey, u * 0.22f, ae::Color{255, 255, 255, 255}.alpha(vis));
            ui.circle(ex, ey, u * 0.11f, pupil);
        }
        // The rocket: stage 1 (base, wide fins), stage 2 on it, stage 3 lowering to dock.
        const ae::Color hull = ae::Color{236, 240, 255, 255}.alpha(vis);
        const ae::Color fin = ae::Color{255, 96, 72, 255}.alpha(vis);
        const ae::Color glow = ae::Color{255, 214, 64, 255}.alpha(vis);
        const float rx = cx - r.w * 0.06f + (lit ? float(std::sin(t * 1.1)) * r.w * 0.12f : 0.0f);
        const float base = r.y + r.h - u * 0.9f, w = u * 0.95f;
        // Stage 1.
        ui.fill({rx - w * 0.5f, base - u * 1.3f, w, u * 1.3f}, hull);
        ui.triangle({rx - w * 0.5f, base - u * 0.9f}, {rx - w * 1.15f, base}, {rx - w * 0.5f, base}, fin);
        ui.triangle({rx + w * 0.5f, base - u * 0.9f}, {rx + w * 1.15f, base}, {rx + w * 0.5f, base}, fin);
        // Stage 2.
        ui.fill({rx - w * 0.42f, base - u * 2.35f, w * 0.84f, u * 1.0f}, hull);
        ui.fill({rx - w * 0.75f, base - u * 2.0f, w * 1.5f, u * 0.22f}, fin);
        // Stage 3 coming down to dock (its gap opens and closes).
        const float gap = lit ? (0.35f + 0.35f * float(std::sin(t * 1.6))) * u * 1.4f : u * 0.5f;
        const float top = base - u * 2.35f - gap;
        ui.fill({rx - w * 0.32f, top - u * 0.85f, w * 0.64f, u * 0.85f}, hull);
        ui.triangle({rx - w * 0.32f, top - u * 0.85f}, {rx + w * 0.32f, top - u * 0.85f}, {rx, top - u * 1.55f}, fin);
        if (lit) ui.fill({rx - w * 0.12f, top, w * 0.24f, gap * 0.6f}, glow.alpha(0.7f * vis));
        return;
    }

    if (id == "phoenix") {
        // The great firebird flapping its wings over two small birds, the
        // player's cannon below under its dome-shaped shield.
        stars(18, 0.12f, th.muted);
        const ae::Color flame = ae::Color{255, 120, 48, 255}.alpha(vis);
        const ae::Color pink = ae::Color{255, 76, 170, 255}.alpha(vis);
        const ae::Color gold = ae::Color{255, 214, 64, 255}.alpha(vis);
        const ae::Color cyan = ae::Color{80, 220, 255, 255}.alpha(vis);
        const float flap = lit ? float(std::sin(t * 3.2)) : 0.3f;
        const float bx = cx, by = r.y + r.h * 0.36f, s = u * 1.25f;
        // Wings: three feathers each side, their tips rising and falling.
        for (int side = -1; side <= 1; side += 2) {
            for (int k = 0; k < 3; ++k) {
                const float reach = s * (2.6f - 0.55f * float(k));
                const float tip_y = by - s * (0.35f + 0.55f * flap) + s * 0.32f * float(k);
                const ae::Color col = k == 0 ? flame : (k == 1 ? pink : gold);
                ui.triangle({bx + float(side) * s * 0.3f, by - s * 0.25f}, {bx + float(side) * reach, tip_y},
                            {bx + float(side) * s * 0.3f, by + s * 0.45f}, col);
            }
        }
        // Body, head and tail.
        ui.fill({bx - s * 0.28f, by - s * 0.55f, s * 0.56f, s * 1.25f}, pink);
        ui.circle(bx, by - s * 0.72f, s * 0.3f, gold);
        ui.triangle({bx - s * 0.32f, by + s * 0.68f}, {bx + s * 0.32f, by + s * 0.68f}, {bx, by + s * 1.45f}, flame);
        // Two small birds.
        auto bird = [&](float x, float y, float w) {
            const float f2 = lit ? float(std::sin(t * 6.0 + x)) * 0.35f : 0.0f;
            ui.triangle({x, y}, {x - w, y - w * (0.5f + f2)}, {x - w * 0.3f, y + w * 0.25f}, gold);
            ui.triangle({x, y}, {x + w, y - w * (0.5f + f2)}, {x + w * 0.3f, y + w * 0.25f}, gold);
            ui.circle(x, y, w * 0.22f, pink);
        };
        bird(r.x + r.w * 0.16f, r.y + r.h * 0.18f, u * 0.6f);
        bird(r.x + r.w * 0.84f, r.y + r.h * 0.22f, u * 0.6f);
        // The cannon, under its shield now and then.
        const float px = cx + (lit ? float(std::sin(t * 1.3)) * r.w * 0.2f : 0.0f);
        const float base = r.y + r.h - u * 0.8f;
        ui.fill({px - u * 0.9f, base - u * 0.45f, u * 1.8f, u * 0.45f}, hi);
        ui.fill({px - u * 0.18f, base - u * 1.15f, u * 0.36f, u * 0.75f}, hi);
        if (lit && std::fmod(t, 3.0) < 1.0) {
            for (int k = 0; k < 7; ++k) {
                const float a = 3.14159f * (0.08f + 0.84f * float(k) / 6.0f);
                ui.circle(px + std::cos(a) * u * 1.5f, base - std::sin(a) * u * 1.5f, u * 0.16f, cyan);
            }
        } else if (lit) {
            const float sy = base - u * 1.4f - float(std::fmod(t * 2.4, 1.0)) * (r.h * 0.4f);
            ui.fill({px - u * 0.07f, sy, u * 0.14f, u * 0.55f}, cyan);
        }
        return;
    }

    if (id == "defender") {
        // The ship over the mountains, its laser, a lander leaving with a
        // human, and the scanner above it all.
        const ae::Color ground = ae::Color{205, 110, 50, 255}.alpha(vis);
        const ae::Color frame = ae::Color{70, 80, 240, 255}.alpha(vis);
        const ae::Color green = ae::Color{90, 225, 90, 255}.alpha(vis);
        const ae::Color gold = ae::Color{255, 205, 70, 255}.alpha(vis);
        const ae::Color pink = ae::Color{240, 90, 210, 255}.alpha(vis);
        const ae::Color red = ae::Color{245, 80, 70, 255}.alpha(vis);
        const float time = lit ? float(t) : 0.4f;
        const float x0 = r.x + u * 0.5f, x1 = r.x + r.w - u * 0.5f, wide = x1 - x0;
        const float thin = std::max(1.0f, u * 0.12f);
        // The scanner.
        const float sw = wide * 0.5f, sh = u * 1.5f, sx = cx - sw * 0.5f, sy = r.y + u * 0.4f;
        ui.fill({x0, sy + sh, wide, thin}, frame);
        ui.fill({sx, sy, thin, sh}, frame);
        ui.fill({sx + sw - thin, sy, thin, sh}, frame);
        ui.fill({sx, sy, sw, thin}, frame);
        const auto mountain = [](float at) { // a period of 1, 0 to 1 high
            const float p = (at - std::floor(at)) * 4.0f;
            static constexpr std::array<float, 9> kHigh = {0.1f, 0.15f, 0.9f, 0.3f, 0.45f, 0.1f, 0.6f, 0.15f, 0.1f};
            const int k = std::clamp(int(p * 2.0f), 0, 7);
            return kHigh[size_t(k)] + (kHigh[size_t(k + 1)] - kHigh[size_t(k)]) * (p * 2.0f - float(k));
        };
        const float gone = time * 0.16f;
        constexpr int kSteps = 48;
        for (int k = 0; k < kSteps; ++k) {
            const float a = float(k) / kSteps, b = float(k + 1) / kSteps, low = r.y + r.h - u * 0.7f;
            ui.line({x0 + a * wide, low - mountain(a + gone) * u * 2.0f}, {x0 + b * wide, low - mountain(b + gone) * u * 2.0f}, thin, ground);
            if (k % 2 == 0)
                ui.line({sx + a * sw, sy + sh - u * 0.15f - mountain(a * 3.0f + gone) * u * 0.4f},
                        {sx + (a + b) * 0.5f * sw + sw / kSteps, sy + sh - u * 0.15f - mountain(b * 3.0f + gone) * u * 0.4f}, std::max(1.0f, thin * 0.6f), ground);
        }
        for (int k = 0; k < 4; ++k) {
            const float at = float(k) * 0.27f + 0.1f - gone * 0.4f;
            ui.circle(sx + (at - std::floor(at)) * sw, sy + sh * (0.25f + 0.12f * float(k % 3)), thin * 0.8f, k == 2 ? pink : green);
        }
        // The lander rises with its human, and is blown up now and then.
        const float round = std::fmod(time, 3.2f), rise = std::min(round / 2.4f, 1.0f);
        const float lx = x0 + wide * 0.78f, ly = r.y + r.h - u * 1.6f - rise * (r.h * 0.34f);
        const float s = u * 0.55f;
        const float py = r.y + r.h * 0.5f + std::sin(time * 1.7f) * u * 0.25f, px = x0 + wide * 0.22f;
        const bool hit = round > 2.4f;
        if (!hit) {
            ui.circle(lx, ly, s * 0.75f, green);
            ui.circle(lx, ly, s * 0.3f, gold);
            for (const float side : {-1.0f, 0.0f, 1.0f})
                ui.line({lx + side * s * 0.4f, ly + s * 0.5f}, {lx + side * s * 1.1f, ly + s * 1.4f}, std::max(1.0f, s * 0.22f), green);
        } else {
            for (int k = 0; k < 10; ++k) {
                const float a = float(k) * 0.6283f, d = (round - 2.4f) * u * 3.2f + s * 0.3f;
                ui.circle(lx + std::cos(a) * d, ly + std::sin(a) * d, std::max(1.0f, s * 0.2f * (1.2f - (round - 2.4f))), k % 2 ? gold : green);
            }
        }
        const float fall = hit ? (round - 2.4f) * (round - 2.4f) * u * 3.0f : 0.0f;
        ui.fill({lx - s * 0.18f, ly + s * 1.45f + fall, s * 0.36f, s * 0.8f}, pink);
        ui.circle(lx, ly + s * 1.4f + fall, s * 0.24f, gold);
        // The laser, then the ship.
        if (round > 2.15f && round < 2.6f) {
            const float head = std::min((round - 2.15f) / 0.25f, 1.0f), tail = std::max((round - 2.35f) / 0.25f, 0.0f);
            const float from = px + u * 1.7f, reach = lx - from;
            ui.fill({from + reach * tail, py, std::max(0.0f, reach * (head - tail)), std::max(1.0f, u * 0.14f)}, red);
        }
        ui.triangle({px + u * 1.7f, py + u * 0.1f}, {px - u * 1.0f, py - u * 0.45f}, {px - u * 1.0f, py + u * 0.4f}, hi);
        ui.triangle({px - u * 0.3f, py - u * 0.25f}, {px - u * 1.3f, py - u * 0.9f}, {px - u * 1.1f, py - u * 0.1f}, pink);
        ui.fill({px - u * 0.9f, py + u * 0.1f, u * 1.5f, std::max(1.0f, u * 0.16f)}, pink);
        const float flame = u * (0.7f + 0.3f * std::sin(time * 31.0f));
        ui.triangle({px - u * 1.05f, py - u * 0.25f}, {px - u * 1.05f, py + u * 0.25f}, {px - u * 1.05f - flame, py}, gold);
        return;
    }

    if (id == "frogger") {
        // The river and its logs, the road and its cars, and the frog that
        // hops from one bank to the other.
        const ae::Color water = ae::Color{30, 70, 190, 255}.alpha(vis * 0.75f);
        const ae::Color bank = ae::Color{150, 80, 235, 255}.alpha(vis);
        const ae::Color wood = ae::Color{200, 120, 70, 255}.alpha(vis);
        const ae::Color grain = ae::Color{120, 65, 40, 255}.alpha(vis);
        const ae::Color skin = ae::Color{90, 220, 90, 255}.alpha(vis);
        const ae::Color belly = ae::Color{215, 240, 90, 255}.alpha(vis);
        const ae::Color red = ae::Color{240, 80, 70, 255}.alpha(vis);
        const ae::Color gold = ae::Color{255, 205, 70, 255}.alpha(vis);
        const ae::Color dark = ae::Color{15, 20, 30, 255}.alpha(vis);
        const float time = lit ? float(t) : 0.35f;
        const float x0 = r.x + u * 0.6f, x1 = r.x + r.w - u * 0.6f, wide = x1 - x0;
        const float lane = (r.h - u) / 7.0f, top = r.y + u * 0.5f; // a bank, two of water, a bank, two of road, a bank
        auto middle = [&](int k) { return top + (float(k) + 0.5f) * lane; };
        // A piece that goes round, cut at the edges.
        auto piece = [&](float left, float w, float y, float h, const ae::Color& c) {
            const float a = std::max(left, x0), b = std::min(left + w, x1);
            if (b > a) ui.fill({a, y - h * 0.5f, b - a, h}, c);
        };
        auto passing = [&](float speed, float gap, float start, float w) { // the left of the first one
            const float at = time * speed * u + start * u;
            return x0 - w + at - std::floor(at / (gap * u)) * (gap * u) - gap * u;
        };
        ui.fill({x0, top + lane, wide, lane * 2.0f}, water);
        for (int k : {0, 3, 6}) ui.fill({x0, middle(k) - lane * 0.36f, wide, lane * 0.72f}, bank);
        for (int k = 0; k < 2; ++k) {
            const float w = u * (k ? 3.4f : 4.6f), gap = k ? 6.0f : 7.4f, h = lane * 0.6f;
            for (float x = passing(k ? -1.1f : 1.5f, gap, k ? 1.0f : 3.0f, w); x < x1; x += gap * u) {
                piece(x, w, middle(1 + k), h, wood);
                piece(x + w * 0.12f, w * 0.5f, middle(1 + k) - h * 0.18f, std::max(1.0f, h * 0.12f), grain);
                piece(x + w * 0.4f, w * 0.45f, middle(1 + k) + h * 0.2f, std::max(1.0f, h * 0.12f), grain);
            }
        }
        for (int k = 0; k < 2; ++k) {
            const float w = u * 1.5f, gap = k ? 5.2f : 6.4f, h = lane * 0.5f;
            for (float x = passing(k ? 2.6f : -2.1f, gap, k ? 0.5f : 2.5f, w); x < x1; x += gap * u) {
                for (const float wheel : {0.12f, 0.66f}) piece(x + w * wheel, w * 0.22f, middle(4 + k), h * 1.4f, hi);
                piece(x, w, middle(4 + k), h, k ? gold : red);
                piece(x + w * 0.35f, w * 0.28f, middle(4 + k), h * 0.7f, dark);
            }
        }
        // A hop every so often, from the bank below to the one above, then again.
        const float hop = std::fmod(time * 1.6f, 8.0f), done = std::floor(hop);
        const float leap = std::clamp((hop - done) * 2.6f, 0.0f, 1.0f);
        const float row = std::max(6.0f - done - (leap < 1.0f ? leap : 1.0f), 0.0f);
        const float air = row > 0.0f && leap < 1.0f ? std::sin(leap * 3.14159f) : 0.0f;
        const float fy = top + (row + 0.5f) * lane - air * lane * 0.2f, s = std::min(lane * 0.42f, u * 0.62f) * (1.0f + air * 0.3f);
        for (const float side : {-1.0f, 1.0f}) {
            const float back = s * (0.75f + air * 0.75f), width = std::max(1.0f, s * 0.28f);
            ui.line({cx + side * s * 0.5f, fy + s * 0.3f}, {cx + side * s * 1.15f, fy + back}, width, skin);
            ui.line({cx + side * s * 0.5f, fy - s * 0.2f}, {cx + side * s * 1.1f, fy - s * (0.5f + air * 0.6f)}, width, skin);
        }
        ui.circle(cx, fy + s * 0.15f, s * 0.8f, skin);
        ui.circle(cx, fy - s * 0.4f, s * 0.6f, skin);
        ui.circle(cx, fy + s * 0.2f, s * 0.38f, belly);
        for (const float side : {-1.0f, 1.0f}) {
            ui.circle(cx + side * s * 0.45f, fy - s * 0.75f, s * 0.27f, red);
            ui.circle(cx + side * s * 0.45f, fy - s * 0.8f, s * 0.12f, dark);
        }
        return;
    }

    if (id == "scramble") {
        // The jet over the hills, its bombs falling, the rockets that rise
        // from the ground and the fuel tanks between them.
        const ae::Color ground = ae::Color{150, 80, 235, 255}.alpha(vis);
        const ae::Color ridge = ae::Color{235, 120, 60, 255}.alpha(vis);
        const ae::Color rocket = ae::Color{90, 220, 120, 255}.alpha(vis);
        const ae::Color flame = ae::Color{255, 170, 50, 255}.alpha(vis);
        const ae::Color jet = ae::Color{110, 190, 255, 255}.alpha(vis);
        const float time = lit ? float(t) : 0.0f;
        const float x0 = r.x + u * 0.6f, x1 = r.x + r.w - u * 0.6f, wide = x1 - x0;
        const float floor = r.y + r.h - u * 0.5f;
        // The ground goes by: peaks and flats of a loop, cut at the edges.
        constexpr int kLoop = 12;
        static constexpr float kHeight[kLoop] = {1.0f, 1.0f, 2.2f, 1.6f, 1.6f, 0.9f, 0.9f, 1.9f, 2.7f, 1.3f, 1.3f, 1.3f};
        const float cell = wide / 8.0f, along = float(std::fmod(double(time) * 0.9, double(kLoop)));
        auto height = [&](float at) {
            const float p = at - std::floor(at / float(kLoop)) * float(kLoop);
            const int k = int(p) % kLoop;
            return u * (kHeight[k] + (kHeight[(k + 1) % kLoop] - kHeight[k]) * (p - std::floor(p)));
        };
        constexpr int kSlices = 64;
        SDL_FPoint last{x0, floor - height(along)};
        for (int i = 1; i <= kSlices; ++i) {
            const float x = x0 + wide * float(i) / float(kSlices);
            const SDL_FPoint now{x, floor - height(along + (x - x0) / cell)};
            ui.triangle(last, now, {last.x, floor}, ground);
            ui.triangle(now, {now.x, floor}, {last.x, floor}, ground);
            ui.line(last, now, std::max(1.0f, u * 0.14f), ridge);
            last = now;
        }
        // On the flats: a tank, a rocket waiting, one on its way up.
        for (int k = 0; k < kLoop; ++k) {
            if (kHeight[k] != kHeight[(k + 1) % kLoop]) continue;
            float at = float(k) + 0.5f - along;
            if (at < 0.0f) at += float(kLoop);
            const float x = x0 + at * cell;
            if (x < x0 + u * 0.5f || x > x1 - u * 0.5f) continue;
            float base = floor - kHeight[k] * u;
            if (k % 3 == 0) {
                ui.fill({x - u * 0.45f, base - u * 0.6f, u * 0.9f, u * 0.6f}, hi);
                ui.fill({x - u * 0.3f, base - u * 0.4f, u * 0.6f, u * 0.2f}, ridge);
                continue;
            }
            const float rise = lit ? std::clamp((5.0f - at) * 0.9f, 0.0f, 3.2f) * u : (k == 3 ? u * 1.6f : 0.0f);
            base -= rise;
            ui.fill({x - u * 0.2f, base - u * 0.8f, u * 0.4f, u * 0.8f}, rocket);
            ui.triangle({x - u * 0.2f, base - u * 0.8f}, {x + u * 0.2f, base - u * 0.8f}, {x, base - u * 1.25f}, rocket);
            ui.triangle({x - u * 0.45f, base}, {x + u * 0.45f, base}, {x, base - u * 0.5f}, rocket);
            if (rise > 0.0f)
                ui.triangle({x - u * 0.17f, base}, {x + u * 0.17f, base}, {x, base + u * (0.5f + 0.2f * std::sin(time * 30.0f))}, flame);
        }
        // The jet, its shot, its bomb.
        const float jx = x0 + wide * 0.26f, jy = r.y + u * 1.9f + std::sin(time * 1.4f) * u * 0.5f;
        ui.triangle({jx - u * 1.1f, jy - u * 0.32f}, {jx - u * 1.1f, jy + u * 0.32f}, {jx + u * 1.5f, jy + u * 0.08f}, jet);
        ui.triangle({jx - u * 1.2f, jy - u * 0.95f}, {jx - u * 1.1f, jy}, {jx - u * 0.3f, jy - u * 0.1f}, jet);
        ui.triangle({jx - u * 0.8f, jy + u * 0.7f}, {jx - u * 0.4f, jy + u * 0.1f}, {jx + u * 0.4f, jy + u * 0.1f}, hi);
        ui.triangle({jx - u * 1.1f, jy - u * 0.2f}, {jx - u * 1.1f, jy + u * 0.2f}, {jx - u * (1.7f + 0.25f * std::sin(time * 28.0f)), jy}, flame);
        const float shot = float(std::fmod(double(time) * 1.7 + 0.4, 1.0));
        ui.fill({jx + u * 1.8f + shot * (x1 - jx - u * 2.6f), jy, u * 0.6f, std::max(1.0f, u * 0.12f)}, hi);
        const float fall = float(std::fmod(double(time) * 0.8 + 0.5, 1.0));
        ui.circle(jx + u * (0.2f + fall * 1.3f), jy + u * (0.6f + fall * fall * 3.0f), u * 0.2f, hi);
        return;
    }

    if (id == "shollow") {
        // A horned demon flies over a river of fire, the bridge half built,
        // the castle and its flags on the far side, the cannon below.
        const ae::Color violet = ae::Color{150, 70, 230, 255}.alpha(vis);
        const ae::Color red = ae::Color{235, 60, 60, 255}.alpha(vis);
        const ae::Color fire = ae::Color{255, 150, 50, 255}.alpha(vis);
        const ae::Color stone = ae::Color{150, 140, 175, 255}.alpha(vis);
        const float time = lit ? float(t) : 0.0f;
        const float ground = r.y + r.h - u * 1.3f;
        // The castle: a keep between two towers with pointed roofs.
        const float kx = r.x + r.w * 0.8f;
        ui.fill({kx - u * 0.9f, ground - u * 2.0f, u * 1.8f, u * 2.0f}, stone);
        for (int side = -1; side <= 1; side += 2) {
            const float tx = kx + float(side) * u * 1.0f;
            ui.fill({tx - u * 0.4f, ground - u * 2.9f, u * 0.8f, u * 2.9f}, stone);
            ui.triangle({tx - u * 0.6f, ground - u * 2.9f}, {tx + u * 0.6f, ground - u * 2.9f}, {tx, ground - u * 4.1f}, violet);
            ui.fill({tx - u * 0.12f, ground - u * 2.4f, u * 0.24f, u * 0.45f}, fire);
        }
        const float mast = ground - u * 3.8f, wave = std::sin(time * 4.0f) * u * 0.1f;
        ui.line({kx, ground - u * 2.0f}, {kx, mast}, std::max(1.0f, u * 0.08f), hi);
        ui.triangle({kx, mast}, {kx, mast + u * 0.6f}, {kx - u * 0.9f, mast + u * 0.3f + wave}, hi);
        // The river of fire, and what is built of the bridge.
        const float left = r.x + r.w * 0.12f, bank = r.x + r.w * 0.36f, shore = r.x + r.w * 0.64f, right = r.x + r.w * 0.94f;
        ui.fill({left, ground, bank - left, u * 0.35f}, violet);
        ui.fill({shore, ground, right - shore, u * 0.35f}, violet);
        constexpr int kFlames = 7;
        for (int i = 0; i < kFlames; ++i) {
            const float w = (shore - bank) / float(kFlames), x = bank + w * float(i);
            const float h = u * (0.55f + 0.25f * std::sin(time * 6.0f + float(i) * 2.3f));
            ui.triangle({x, ground + u * 0.95f}, {x + w, ground + u * 0.95f}, {x + w * 0.5f, ground + u * 0.95f - h}, i % 2 ? fire : red);
        }
        const float built = (shore - bank) * 0.55f, thin = std::max(1.0f, u * 0.09f);
        ui.line({bank, ground + u * 0.05f}, {bank + built, ground + u * 0.05f}, thin, hi);
        ui.line({bank, ground + u * 0.35f}, {bank + built, ground + u * 0.35f}, thin, hi);
        for (int i = 0; i < 4; ++i) {
            const float w = built / 4.0f, x = bank + w * float(i);
            ui.line({x, ground + u * 0.35f}, {x + w * 0.5f, ground + u * 0.05f}, thin, hi);
            ui.line({x + w * 0.5f, ground + u * 0.05f}, {x + w, ground + u * 0.35f}, thin, hi);
        }
        // The demon: bat's wings, two horns, burning eyes.
        const float dx = r.x + r.w * 0.36f + std::sin(time * 0.9f) * r.w * 0.09f, dy = r.y + u * 2.0f + std::cos(time * 1.3f) * u * 0.3f;
        const float flap = u * (0.75f + 0.45f * std::sin(time * 7.0f));
        for (int side = -1; side <= 1; side += 2) {
            const float d = float(side);
            const SDL_FPoint tip{dx + d * u * 2.5f, dy - flap}, elbow{dx + d * u * 1.3f, dy - flap * 0.75f - u * 0.2f};
            ui.triangle({dx + d * u * 0.3f, dy - u * 0.1f}, elbow, {dx + d * u * 1.0f, dy + u * 0.55f}, red);
            ui.triangle(elbow, tip, {dx + d * u * 1.0f, dy + u * 0.55f}, red);
            ui.triangle({dx + d * u * 0.12f, dy - u * 0.55f}, {dx + d * u * 0.5f, dy - u * 0.35f}, {dx + d * u * 0.7f, dy - u * 1.15f}, hi);
        }
        ui.circle(dx, dy, u * 0.65f, red);
        ui.circle(dx - u * 0.24f, dy - u * 0.08f, u * 0.14f, hi);
        ui.circle(dx + u * 0.24f, dy - u * 0.08f, u * 0.14f, hi);
        // The cannon and its shot.
        const float px = left + u * 0.9f + (lit ? (std::sin(time * 1.2f) + 1.0f) * 0.5f * std::max(0.0f, bank - left - u * 1.8f) : 0.0f);
        ui.fill({px - u * 0.7f, ground - u * 0.4f, u * 1.4f, u * 0.4f}, fire);
        ui.triangle({px - u * 0.4f, ground - u * 0.4f}, {px + u * 0.4f, ground - u * 0.4f}, {px, ground - u * 1.15f}, fire);
        if (lit) {
            const float sy = ground - u * 1.4f - float(std::fmod(t * 2.2, 1.0)) * u * 2.0f;
            ui.fill({px - u * 0.07f, sy, u * 0.14f, u * 0.5f}, hi);
        }
        return;
    }

    if (id == "spiders") {
        // A web across the sky, spiders hanging from it by their thread, the
        // cannon below.
        const ae::Color silk = ae::Color{150, 200, 255, 255}.alpha(vis);
        const ae::Color violet = ae::Color{220, 90, 255, 255}.alpha(vis);
        const ae::Color green = ae::Color{96, 230, 120, 255}.alpha(vis);
        const ae::Color red = ae::Color{255, 84, 84, 255}.alpha(vis);
        const float wx = cx, wy = r.y + u * 0.6f, thin = std::max(1.0f, u * 0.07f);
        constexpr int kSpokes = 9, kTurns = 4;
        auto spoke = [&](int i, float reach) {
            const float a = 3.14159f * float(i) / float(kSpokes - 1);
            return SDL_FPoint{wx + std::cos(a) * reach * 1.35f, wy + std::sin(a) * reach};
        };
        for (int i = 0; i < kSpokes; ++i) ui.line({wx, wy}, spoke(i, u * 5.0f), thin, silk.alpha(0.55f));
        for (int k = 1; k <= kTurns; ++k)
            for (int i = 0; i + 1 < kSpokes; ++i)
                ui.line(spoke(i, u * 1.2f * float(k)), spoke(i + 1, u * 1.2f * float(k)), thin, silk.alpha(0.7f));
        auto spider = [&](float x, float y, float s, ae::Color body, float step) {
            for (int side = -1; side <= 1; side += 2)
                for (int leg = 0; leg < 4; ++leg) {
                    const float d = float(side), up = (float(leg) - 1.5f) * 0.55f + std::sin(step + float(leg) * 1.7f) * 0.14f;
                    const SDL_FPoint knee{x + d * s * 1.05f, y + s * (up - 0.35f)};
                    ui.line({x + d * s * 0.3f, y + s * up * 0.3f}, knee, s * 0.16f, body);
                    ui.line(knee, {x + d * s * 1.55f, y + s * (up + 0.35f)}, s * 0.16f, body);
                }
            ui.circle(x, y - s * 0.25f, s * 0.6f, body);
            ui.circle(x, y + s * 0.42f, s * 0.36f, body);
            ui.circle(x - s * 0.15f, y + s * 0.5f, s * 0.1f, hi);
            ui.circle(x + s * 0.15f, y + s * 0.5f, s * 0.1f, hi);
        };
        const float time = lit ? float(t) : 0.0f;
        const ae::Color colours[3] = {violet, green, red};
        for (int k = 0; k < 3; ++k) {
            const float x = cx + (float(k) - 1.0f) * r.w * 0.27f;
            const float y = wy + u * (k == 1 ? 3.9f : 2.6f) + std::sin(time * 1.1f + float(k) * 2.1f) * u * 0.55f;
            ui.line({x, wy}, {x, y - u * 0.5f}, thin, silk);
            spider(x, y, u * 0.72f, colours[k], time * 5.0f + float(k));
        }
        const float px = cx + std::sin(time * 1.2f) * r.w * 0.2f, base = r.y + r.h - u * 0.8f;
        ui.fill({px - u * 0.95f, base - u * 0.45f, u * 1.9f, u * 0.45f}, hi);
        ui.triangle({px - u * 0.6f, base - u * 0.45f}, {px + u * 0.6f, base - u * 0.45f}, {px, base - u * 1.35f}, hi);
        if (lit) {
            const float sy = base - u * 1.6f - float(std::fmod(t * 2.2, 1.0)) * u * 2.4f;
            ui.fill({px - u * 0.07f, sy, u * 0.14f, u * 0.5f}, red);
        }
        return;
    }

    if (id == "gorf") {
        // A space warp: rings of light opening out from a far point, a small
        // dart of a ship below, five lamps lit one mission after the other.
        stars(22, 0.12f, th.muted);
        const ae::Color violet = ae::Color{168, 96, 255, 255}.alpha(vis);
        const ae::Color cyan = ae::Color{80, 220, 255, 255}.alpha(vis);
        const ae::Color amber = ae::Color{255, 190, 64, 255}.alpha(vis);
        const ae::Color red = ae::Color{255, 84, 84, 255}.alpha(vis);
        const float wx = cx, wy = r.y + r.h * 0.36f;
        constexpr int kRings = 5, kDots = 14;
        const float flow = lit ? float(std::fmod(t * 0.35, 1.0)) : 0.5f;
        for (int k = 0; k < kRings; ++k) {
            const float p = (float(k) + flow) / float(kRings); // 0 at the centre, 1 at the edge
            const float reach = p * p * u * 4.2f + u * 0.25f;
            const float turn = (lit ? float(t) * 0.5f : 0.0f) + p * 2.4f;
            const float glow = std::min(1.0f, 3.0f * p) * std::min(1.0f, 5.0f * (1.0f - p));
            for (int i = 0; i < kDots; ++i) {
                const float a = turn + 6.28318f * float(i) / float(kDots);
                ui.circle(wx + std::cos(a) * reach * 1.35f, wy + std::sin(a) * reach * 0.8f, u * (0.06f + 0.16f * p),
                          (i % 2 ? violet : cyan).alpha(glow));
            }
        }
        ui.circle(wx, wy, u * 0.2f, hi);
        // The ship, drifting from side to side, and its shot flying to the warp.
        const float sx = cx + (lit ? float(std::sin(t * 1.2)) * r.w * 0.16f : 0.0f);
        const float base = r.y + r.h - u * 1.75f;
        ui.triangle({sx - u * 0.75f, base}, {sx, base - u * 0.35f}, {sx, base - u * 1.5f}, cyan);
        ui.triangle({sx + u * 0.75f, base}, {sx, base - u * 0.35f}, {sx, base - u * 1.5f}, hi);
        if (lit) {
            const float f = float(std::fmod(t * 1.8, 1.0)), from = base - u * 1.7f;
            ui.circle(sx + (wx - sx) * f * 0.5f, from + (wy + u * 0.5f - from) * f, u * 0.14f, amber);
        }
        // The missions: five lamps, the last one the flagship's.
        const int done = lit ? int(std::fmod(t * 0.8, 6.0)) : 3;
        for (int i = 0; i < 5; ++i) {
            const float lx = cx + (float(i) - 2.0f) * u * 1.05f, ly = r.y + r.h - u * 0.75f;
            ui.circle(lx, ly, u * 0.3f, (i == 4 ? red : amber).alpha(i < done ? 1.0f : 0.25f));
        }
        return;
    }

    if (id == "dkong") {
        // A building site: slanting girders and their ladders, barrels
        // rolling down, a burning oil drum at the foot.
        const ae::Color steel = ae::Color{236, 60, 140, 255}.alpha(vis);
        const ae::Color dark = ae::Color{150, 24, 60, 255}.alpha(vis);
        const ae::Color rung = ae::Color{96, 222, 255, 255}.alpha(vis);
        const ae::Color wood = ae::Color{240, 146, 56, 255}.alpha(vis);
        const ae::Color band = ae::Color{70, 96, 220, 255}.alpha(vis);
        constexpr int kFloors = 4;
        const float left = r.x + r.w * 0.10f, right = r.x + r.w * 0.90f, open = r.w * 0.10f;
        const float drop = u * 0.9f, thick = u * 0.42f, line = std::max(1.0f, u * 0.13f);
        // Floor k from the top: its two ends, and its height at x. The first
        // goes down to the right, the next one to the left...
        auto x0 = [&](int k) { return k % 2 && k < kFloors - 1 ? left + open : left; };
        auto x1 = [&](int k) { return k % 2 || k == kFloors - 1 ? right : right - open; };
        auto y_at = [&](int k, float x) {
            const float top = r.y + r.h * (0.20f + 0.21f * float(k));
            const float along = (x - left) / (right - left);
            return top + drop * (k % 2 ? 1.0f - along : along);
        };
        for (int k = 0; k + 1 < kFloors; ++k) {
            const float lx = k % 2 ? left + r.w * 0.17f : right - r.w * 0.17f, lw = u * 0.55f;
            const float a = y_at(k, lx) + thick, b = y_at(k + 1, lx);
            ui.fill({lx - lw, a, line, b - a}, rung);
            ui.fill({lx + lw, a, line, b - a}, rung);
            for (float y = a + u * 0.3f; y < b; y += std::max(3.0f, u * 0.42f)) ui.fill({lx - lw, y, lw * 2.0f, line}, rung);
        }
        constexpr int kPieces = 8;
        for (int k = 0; k < kFloors; ++k) {
            const float w = (x1(k) - x0(k)) / float(kPieces);
            for (int i = 0; i < kPieces; ++i) {
                const float x = x0(k) + w * float(i), y = y_at(k, x + w * 0.5f);
                ui.fill({x, y, w + 1.0f, thick}, steel);
                ui.triangle({x + w * 0.15f, y + thick * 0.8f}, {x + w * 0.85f, y + thick * 0.8f},
                            {x + w * 0.5f, y + thick * 0.2f}, dark);
            }
        }
        // The barrels: along each floor in turn, falling to the next one.
        const float size = u * 0.52f;
        for (int n = 0; n < 3; ++n) {
            const float way = float(std::fmod((lit ? t * 0.45 : 0.55) + double(n) * kFloors / 3.0, double(kFloors)));
            const int k = std::min(int(way), kFloors - 1);
            const float f = way - float(k), roll = std::min(1.0f, f / 0.88f);
            const float from = k == 0 ? left + open : (k % 2 ? right - open * 0.5f : left + open * 0.5f);
            const float to = k % 2 ? left + open * 0.5f : right - open * 0.5f;
            const float x = from + (to - from) * roll;
            float y = y_at(k, x) - size;
            if (f > 0.88f && k + 1 < kFloors) y += (y_at(k + 1, x) - y_at(k, x)) * (f - 0.88f) / 0.12f;
            const float turn = float(k % 2 ? -1 : 1) * x / size;
            ui.circle(x, y, size, wood);
            ui.circle(x, y, size * 0.55f, band);
            ui.circle(x + std::cos(turn) * size * 0.55f, y + std::sin(turn) * size * 0.55f, size * 0.22f, hi);
        }
        // The drum and its flames.
        const float dx = left + u * 0.9f, dy = y_at(kFloors - 1, dx) + 1.0f, dw = u * 0.65f, dh = u * 1.25f;
        ui.fill({dx - dw, dy - dh, dw * 2.0f, dh}, band);
        ui.fill({dx - dw, dy - dh * 0.65f, dw * 2.0f, line}, rung);
        ui.fill({dx - dw, dy - dh * 0.3f, dw * 2.0f, line}, rung);
        for (int i = 0; i < 3; ++i) {
            const float h = u * (0.6f + (lit ? 0.3f * float(std::sin(t * 9.0 + i * 2.1)) : 0.1f * float(i)));
            const float fx = dx + dw * (float(i) - 1.0f) * 0.6f;
            ui.triangle({fx - dw * 0.4f, dy - dh}, {fx + dw * 0.4f, dy - dh}, {fx, dy - dh - h},
                        (i == 1 ? ae::Color{255, 214, 64, 255} : ae::Color{255, 120, 48, 255}).alpha(vis));
        }
        return;
    }

    if (id == "galaga") {
        // Boss Galaga casting a wide luminous tractor beam, flanked by wingmen, over a twin-style fighter.
        stars(18, 0.15f, th.muted);
        const ae::Color boss_g = ae::Color{72, 232, 146, 255}.alpha(vis);
        const ae::Color boss_y = ae::Color{255, 214, 68, 255}.alpha(vis);
        const ae::Color bee_r = ae::Color{255, 86, 108, 255}.alpha(vis);
        const ae::Color beam_c = ae::Color{82, 224, 255, 255}.alpha(vis);

        auto draw_boss = [&](float x, float y, float s, ae::Color wing_c, ae::Color core_c) {
            ui.triangle({x - s * 1.55f, y - s * 0.25f}, {x - s * 0.22f, y + s * 0.58f},
                        {x - s * 0.35f, y - s * 0.72f}, wing_c);
            ui.triangle({x + s * 1.55f, y - s * 0.25f}, {x + s * 0.22f, y + s * 0.58f},
                        {x + s * 0.35f, y - s * 0.72f}, wing_c);
            ui.circle(x, y, s * 0.52f, core_c);
            ui.circle(x, y - s * 0.08f, s * 0.24f, hi);
        };
        const float top = r.y + u * 1.75f;
        const float sway = lit ? float(std::sin(t * 2.1)) * u * 0.35f : 0.0f;
        draw_boss(cx, top, u * 1.05f, boss_g, boss_y);
        // Four flanking escorts filling the width gracefully.
        draw_boss(cx - r.w * 0.24f + sway, top + u * 0.55f, u * 0.62f, bee_r, boss_y);
        draw_boss(cx + r.w * 0.24f - sway, top + u * 0.55f, u * 0.62f, bee_r, boss_y);
        draw_boss(cx - r.w * 0.37f + sway * 0.7f, top + u * 2.25f, u * 0.50f, c, hi);
        draw_boss(cx + r.w * 0.37f - sway * 0.7f, top + u * 2.25f, u * 0.50f, c, hi);

        // Cascading tractor beam.
        const float beam0 = top + u * 1.05f, beam1 = r.y + r.h - u * 2.35f;
        const float phase = lit ? float(std::fmod(t * 1.35, 1.0)) : 0.0f;
        for (int k = 0; k < 6; ++k) {
            const float p = std::fmod(float(k) / 6.0f + phase, 1.0f);
            const float by = beam0 + p * (beam1 - beam0);
            const float bw = u * (0.95f + p * 3.8f);
            const float bh = std::max(2.0f, u * 0.24f);
            ui.fill({cx - bw * 0.5f, by, bw, bh}, beam_c.alpha((0.28f + 0.62f * p) * vis));
        }

        // Player starfighter at bottom.
        const float fx = cx + (lit ? float(std::sin(t * 1.6)) * u * 0.65f : 0.0f);
        const float base = r.y + r.h - u * 0.75f;
        ui.triangle({fx - u * 1.05f, base}, {fx + u * 1.05f, base}, {fx, base - u * 1.45f}, hi);
        ui.fill({fx - u * 1.25f, base - u * 0.45f, u * 2.5f, u * 0.24f}, hi);
        ui.fill({fx - u * 0.32f, base - u * 0.75f, u * 0.64f, u * 0.36f}, bee_r);
        ui.fill({fx - u * 1.18f, base - u * 0.72f, u * 0.18f, u * 0.34f}, bee_r);
        ui.fill({fx + u * 1.00f, base - u * 0.72f, u * 0.18f, u * 0.34f}, bee_r);
        return;
    }

    if (id == "berzerkf") {
        // High-contrast electric maze room, humanoid firing laser at three cyclops robots + Evil Otto.
        const ae::Color wall = ae::Color{64, 132, 255, 255}.alpha(vis * 0.92f);
        const ae::Color hero_c = ae::Color{82, 238, 128, 255}.alpha(vis);
        const ae::Color rob_c = ae::Color{240, 244, 255, 255}.alpha(vis);
        const ae::Color visor_c = ae::Color{255, 64, 72, 255}.alpha(vis);
        const ae::Color otto_c = ae::Color{255, 220, 48, 255}.alpha(vis);
        const float lw = std::max(2.2f, u * 0.26f);
        const float x0 = r.x + r.w * 0.06f, x1 = r.x + r.w * 0.94f;
        const float y0 = r.y + u * 0.8f, y1 = r.y + r.h - u * 0.8f;
        const float gap = u * 2.0f;
        ui.fill({x0, y0, (x1 - x0 - gap) * 0.5f, lw}, wall);
        ui.fill({x0 + (x1 - x0 + gap) * 0.5f, y0, (x1 - x0 - gap) * 0.5f, lw}, wall);
        ui.fill({x0, y1 - lw, x1 - x0, lw}, wall);
        ui.fill({x0, y0, lw, (y1 - y0 - gap) * 0.5f}, wall);
        ui.fill({x0, y0 + (y1 - y0 + gap) * 0.5f, lw, (y1 - y0 - gap) * 0.5f}, wall);
        ui.fill({x1 - lw, y0, lw, y1 - y0}, wall);
        // Interior partition pillar.
        ui.fill({cx + r.w * 0.05f, y0, lw, (y1 - y0) * 0.42f}, wall);

        auto man = [&](float x, float y, float s) {
            ui.circle(x, y - s * 1.15f, s * 0.34f, hero_c);
            ui.fill({x - s * 0.14f, y - s * 0.82f, s * 0.28f, s * 0.98f}, hero_c);
            ui.fill({x - s * 0.14f, y - s * 0.58f, s * 0.88f, s * 0.20f}, hero_c);
            ui.fill({x - s * 0.42f, y + s * 0.14f, s * 0.20f, s * 0.72f}, hero_c);
            ui.fill({x + s * 0.22f, y + s * 0.14f, s * 0.20f, s * 0.72f}, hero_c);
        };
        auto robot = [&](float x, float y, float s, ae::Color body) {
            ui.fill({x - s * 0.44f, y - s * 1.32f, s * 0.88f, s * 0.52f}, body);
            ui.fill({x - s * 0.28f, y - s * 1.14f, s * 0.56f, s * 0.18f}, visor_c);
            ui.fill({x - s * 0.66f, y - s * 0.75f, s * 1.32f, s * 0.86f}, body);
            ui.fill({x - s * 0.46f, y + s * 0.12f, s * 0.26f, s * 0.68f}, body);
            ui.fill({x + s * 0.20f, y + s * 0.12f, s * 0.26f, s * 0.68f}, body);
        };
        const float s = u * 0.95f;
        const float mx = x0 + r.w * 0.22f, my = cy + u * 0.45f;
        man(mx, my, s);
        const float bob = lit ? float(std::sin(t * 5.2)) * u * 0.12f : 0.0f;
        robot(x1 - r.w * 0.14f, cy - u * 1.1f + bob, s, rob_c);
        robot(x1 - r.w * 0.28f, y1 - u * 1.6f - bob, s, rob_c.alpha(0.88f * vis));
        robot(cx - r.w * 0.04f, y0 + u * 2.15f + bob * 0.7f, s * 0.88f, rob_c.alpha(0.92f * vis));
        // Laser bolt shooting across the room.
        const float p = lit ? float(std::fmod(t * 1.7, 1.0)) : 0.35f;
        const float sx = mx + s * 0.85f + p * (x1 - r.w * 0.22f - mx - s);
        ui.fill({sx, my - s * 0.54f, u * 1.15f, std::max(2.0f, u * 0.16f)}, otto_c);
        // Evil Otto bouncing in near the left doorway.
        const float hop = lit ? std::abs(float(std::sin(t * 4.2))) * u * 1.15f : 0.0f;
        const float ox = x0 + r.w * 0.075f, oy = y1 - u * 1.45f - hop;
        ui.circle(ox, oy, u * 0.72f, otto_c);
        ui.circle(ox - u * 0.24f, oy - u * 0.16f, u * 0.11f, ae::Color{0, 0, 0, 255});
        ui.circle(ox + u * 0.24f, oy - u * 0.16f, u * 0.11f, ae::Color{0, 0, 0, 255});
        ui.fill({ox - u * 0.30f, oy + u * 0.16f, u * 0.60f, std::max(1.5f, u * 0.12f)}, ae::Color{0, 0, 0, 255});
        return;
    }

    if (id == "astdelux") {
        // Glowing CRT vector scene: jagged asteroids, triangular ship with Deluxe hexagonal shield, saucer & shots.
        stars(14, 0.0f, ae::Color{170, 225, 255, 255});
        const ae::Color vec_c = ae::Color{150, 232, 255, 255}.alpha(vis);
        const ae::Color ship_c = ae::Color{240, 252, 255, 255}.alpha(vis);
        const ae::Color shield_c = ae::Color{96, 212, 255, 255}.alpha(vis);
        const ae::Color rock_c = ae::Color{178, 228, 255, 255}.alpha(vis * 0.92f);
        const ae::Color flame_c = ae::Color{255, 196, 86, 255}.alpha(vis);
        const float lw = std::max(1.5f, u * 0.17f);

        auto draw_rock = [&](float rx, float ry, float rad, float ang, int seed) {
            constexpr int N = 9;
            static const float kShape[2][N] = {
                {1.00f, 0.76f, 1.08f, 0.84f, 0.96f, 0.68f, 1.04f, 0.80f, 0.92f},
                {0.92f, 1.08f, 0.72f, 0.98f, 0.82f, 1.06f, 0.76f, 0.94f, 0.78f},
            };
            SDL_FPoint pts[N];
            const float* sh = kShape[seed & 1];
            for (int i = 0; i < N; ++i) {
                const float a = ang + float(i) * (6.283185f / float(N));
                pts[i] = {rx + std::cos(a) * rad * sh[i], ry + std::sin(a) * rad * sh[i]};
            }
            vec_poly(pts, N, lw, rock_c, true);
        };

        const float rot = lit ? float(t * 0.55) : 0.35f;
        // Large asteroid left, medium bottom-right, small upper-middle.
        draw_rock(r.x + r.w * 0.17f, cy - u * 0.35f, u * 2.35f, rot * 0.7f, 0);
        draw_rock(r.x + r.w * 0.82f, cy + u * 1.35f, u * 1.85f, -rot * 0.9f, 1);
        draw_rock(r.x + r.w * 0.58f, r.y + u * 1.95f, u * 1.15f, rot * 1.3f, 0);

        // Vector flying saucer top-right.
        const float ux = r.x + r.w * 0.81f + (lit ? float(std::sin(t * 1.3)) * u * 0.45f : 0.0f);
        const float uy = r.y + u * 1.95f;
        const float us = u * 1.35f;
        const SDL_FPoint ufo_mid[4] = {
            {ux - us, uy}, {ux - us * 0.52f, uy - us * 0.36f}, {ux + us * 0.52f, uy - us * 0.36f}, {ux + us, uy}};
        const SDL_FPoint ufo_bot[4] = {
            {ux - us, uy}, {ux - us * 0.52f, uy + us * 0.34f}, {ux + us * 0.52f, uy + us * 0.34f}, {ux + us, uy}};
        const SDL_FPoint ufo_dome[4] = {{ux - us * 0.42f, uy - us * 0.36f},
                                        {ux - us * 0.22f, uy - us * 0.72f},
                                        {ux + us * 0.22f, uy - us * 0.72f},
                                        {ux + us * 0.42f, uy - us * 0.36f}};
        vec_poly(ufo_mid, 4, lw * 0.95f, vec_c, false);
        vec_poly(ufo_bot, 4, lw * 0.95f, vec_c, false);
        vec_line({ux - us, uy}, {ux + us, uy}, lw * 0.85f, vec_c);
        vec_poly(ufo_dome, 4, lw * 0.95f, vec_c, false);

        // Player vector ship near center-left, angled toward the upper-right asteroids.
        const float sx = cx - r.w * 0.05f, sy = cy + u * 0.55f;
        const float sa = -0.58f + (lit ? float(std::sin(t * 1.1)) * 0.14f : 0.0f);
        const float cs = std::cos(sa), sn = std::sin(sa);
        auto xform = [&](float lx, float ly) -> SDL_FPoint {
            return {sx + lx * cs - ly * sn, sy + lx * sn + ly * cs};
        };
        const float ss = u * 1.35f;
        const SDL_FPoint ship[4] = {
            xform(ss * 1.15f, 0.0f), xform(-ss * 0.85f, -ss * 0.72f), xform(-ss * 0.48f, 0.0f),
            xform(-ss * 0.85f, ss * 0.72f)};
        vec_poly(ship, 4, lw * 1.15f, ship_c, true);

        // Flickering rear thruster flame when selected.
        if (lit && std::fmod(t * 10.0, 2.0) < 1.35) {
            const float fl = ss * (0.75f + 0.32f * float(std::sin(t * 22.0)));
            const SDL_FPoint flame[3] = {
                xform(-ss * 0.62f, -ss * 0.28f), xform(-ss * 0.62f - fl, 0.0f), xform(-ss * 0.62f, ss * 0.28f)};
            vec_poly(flame, 3, lw, flame_c, false);
        }

        // Signature Deluxe hexagonal shield around the ship.
        const float sh_pulse = lit ? (0.55f + 0.45f * float(std::sin(t * 4.5))) : 0.42f;
        SDL_FPoint hex[6];
        const float hrad = ss * 1.62f;
        for (int i = 0; i < 6; ++i) {
            const float a = float(i) * (6.283185f / 6.0f) + (lit ? float(t * 0.35) : 0.0f);
            hex[i] = {sx + std::cos(a) * hrad, sy + std::sin(a) * hrad};
        }
        vec_poly(hex, 6, lw * 0.85f, shield_c.alpha(sh_pulse * vis), true);

        // Two crisp laser shots zipping ahead of the ship.
        for (int k = 0; k < 2; ++k) {
            const float p = lit ? float(std::fmod(t * 1.35 + k * 0.5, 1.0)) : (0.35f + k * 0.4f);
            const SDL_FPoint shot = xform(ss * 1.45f + p * u * 3.8f, 0.0f);
            ui.circle(shot.x, shot.y, std::max(1.8f, u * 0.19f), ship_c);
        }
        return;
    }

    if (id == "llander") {
        // Glowing CRT vector lunar horizon, craggy craters, 2X landing pad and descending Lunar Module.
        stars(16, 0.0f, ae::Color{235, 245, 255, 255});
        const ae::Color terr_c = ae::Color{200, 232, 255, 255}.alpha(vis * 0.92f);
        const ae::Color pad_c = ae::Color{96, 242, 168, 255}.alpha(vis);
        const ae::Color lm_c = ae::Color{245, 250, 255, 255}.alpha(vis);
        const ae::Color flame_c = ae::Color{255, 188, 72, 255}.alpha(vis);
        const float lw = std::max(1.5f, u * 0.17f);

        // Mountainous lunar terrain spanning the full width with a flat valley landing pad.
        const float x0 = r.x + r.w * 0.03f, x1 = r.x + r.w * 0.97f, tw = x1 - x0;
        const float base_y = r.y + r.h - u * 1.55f;
        const float pad_y = base_y - u * 0.25f;
        const SDL_FPoint terrain[13] = {
            {x0 + tw * 0.00f, base_y - u * 2.1f},
            {x0 + tw * 0.08f, base_y - u * 3.8f},
            {x0 + tw * 0.16f, base_y - u * 2.6f},
            {x0 + tw * 0.24f, base_y - u * 4.4f},
            {x0 + tw * 0.33f, base_y - u * 1.9f},
            {x0 + tw * 0.40f, pad_y},
            {x0 + tw * 0.60f, pad_y},
            {x0 + tw * 0.68f, base_y - u * 2.2f},
            {x0 + tw * 0.76f, base_y - u * 4.1f},
            {x0 + tw * 0.84f, base_y - u * 2.7f},
            {x0 + tw * 0.91f, base_y - u * 3.6f},
            {x0 + tw * 0.96f, base_y - u * 2.4f},
            {x0 + tw * 1.00f, base_y - u * 2.8f},
        };
        vec_poly(terrain, 13, lw, terr_c, false);

        // Highlighted flat landing pad + crisp "2X" beacon underneath.
        const float pad_pulse = lit ? (0.72f + 0.28f * float(std::sin(t * 5.0))) : 0.88f;
        vec_line(terrain[5], terrain[6], lw * 1.6f, pad_c.alpha(pad_pulse * vis));
        const float pad_cx = (terrain[5].x + terrain[6].x) * 0.5f;
        // Crisp vector "2X" beacon strictly inside the viewport under the pad.
        const ae::Color bc = pad_c.alpha(pad_pulse * vis);
        const float by0 = pad_y + u * 0.34f, bh = u * 0.88f, bw = u * 0.56f;
        const float x2 = pad_cx - bw * 1.15f, xx = pad_cx + bw * 0.25f;
        const SDL_FPoint dig2[6] = {{x2, by0},
                                    {x2 + bw, by0},
                                    {x2 + bw, by0 + bh * 0.5f},
                                    {x2, by0 + bh * 0.5f},
                                    {x2, by0 + bh},
                                    {x2 + bw, by0 + bh}};
        vec_poly(dig2, 6, lw * 0.85f, bc, false);
        vec_line({xx, by0}, {xx + bw, by0 + bh}, lw * 0.85f, bc);
        vec_line({xx + bw, by0}, {xx, by0 + bh}, lw * 0.85f, bc);

        // Iconic Lunar Module (LM) descending gently toward the landing pad.
        const float hover = lit ? float(std::sin(t * 1.8)) * u * 0.55f : 0.0f;
        const float tilt = lit ? float(std::sin(t * 1.1)) * 0.09f : 0.0f;
        const float lmx = pad_cx + (lit ? float(std::sin(t * 0.9)) * u * 0.45f : 0.0f);
        const float lmy = r.y + r.h * 0.36f + hover;
        const float cs = std::cos(tilt), sn = std::sin(tilt);
        auto pt = [&](float lx, float ly) -> SDL_FPoint {
            return {lmx + lx * cs - ly * sn, lmy + lx * sn + ly * cs};
        };
        const float s = u * 1.15f;
        // Octagonal ascent cabin.
        const SDL_FPoint cabin[8] = {
            pt(-s * 0.45f, -s * 1.25f), pt(s * 0.45f, -s * 1.25f), pt(s * 0.82f, -s * 0.85f),
            pt(s * 0.82f, -s * 0.28f),  pt(s * 0.45f, s * 0.05f),  pt(-s * 0.45f, s * 0.05f),
            pt(-s * 0.82f, -s * 0.28f), pt(-s * 0.82f, -s * 0.85f)};
        vec_poly(cabin, 8, lw * 1.05f, lm_c, true);
        // Cabin window detail.
        vec_line(pt(-s * 0.30f, -s * 0.72f), pt(s * 0.30f, -s * 0.72f), lw * 0.85f, lm_c);
        // Descent stage base.
        const SDL_FPoint stage[4] = {
            pt(-s * 1.05f, s * 0.05f), pt(s * 1.05f, s * 0.05f), pt(s * 0.88f, s * 0.52f), pt(-s * 0.88f, s * 0.52f)};
        vec_poly(stage, 4, lw * 1.05f, lm_c, true);
        // Landing legs + footpads.
        vec_line(pt(-s * 0.82f, s * 0.52f), pt(-s * 1.38f, s * 1.32f), lw, lm_c);
        vec_line(pt(-s * 1.62f, s * 1.32f), pt(-s * 1.14f, s * 1.32f), lw, lm_c);
        vec_line(pt(s * 0.82f, s * 0.52f), pt(s * 1.38f, s * 1.32f), lw, lm_c);
        vec_line(pt(s * 1.14f, s * 1.32f), pt(s * 1.62f, s * 1.32f), lw, lm_c);
        // Engine nozzle.
        const SDL_FPoint nozzle[4] = {
            pt(-s * 0.30f, s * 0.52f), pt(s * 0.30f, s * 0.52f), pt(s * 0.44f, s * 0.85f), pt(-s * 0.44f, s * 0.85f)};
        vec_poly(nozzle, 4, lw * 0.95f, lm_c, true);
        // Flickering thruster plume.
        const float fl = s * (lit ? (0.85f + 0.55f * std::abs(float(std::sin(t * 16.0)))) : 0.72f);
        const SDL_FPoint plume[3] = {pt(-s * 0.34f, s * 0.86f), pt(0.0f, s * 0.86f + fl), pt(s * 0.34f, s * 0.86f)};
        vec_poly(plume, 3, lw * 1.05f, flame_c, false);
        return;
    }

    ui.ring(cx, cy, u * 2.5f, std::max(2.0f, u * 0.2f), c);
}
void App::draw_about() {
    const ae::Theme& th = ui.th();
    const double t = seconds();
    const ae::Color solid = th.panel.with_alpha(255);
    const float lw = layout.w, lh = layout.h;
    hits.push_back({{0, 0, lw, lh}, kHitAboutVeil});
    ui.fill({0, 0, lw, lh}, th.backdrop_edge.with_alpha(200));

    const float margin = ui.px(40), gap = ui.px(36);
    const float ww = std::min(ui.px(1240), lw - ui.px(40));
    const float photo_w = std::round(std::min(ui.px(250), ww * 0.27f)), photo_h = std::round(photo_w * 1.425f);
    const float info_w = ww - 2 * margin - photo_w - gap;
    const float small = ui.line_height(ae::Font::Small);
    auto measure_par = [&](const std::string& s, float width) {
        return ui.paragraph(ae::Font::Small, -10000, -10000, width, s, th.text);
    };
    const std::string desc = T("Versions PC natives des plus grands jeux d'arcade : émulateurs, sons, synchro "
                               "écran et menus écrits pour le projet.",
                               "Native PC versions of the greatest arcade games: emulators, sound, display sync "
                               "and menus written for the project.");
    const std::string note = T("Créé pour retrouver le plaisir de l’arcade.",
                               "Created to bring back the joy of arcade games.");
    const std::string legal =
        std::string(T("Les ROM, noms et graphismes des jeux d'origine appartiennent à leurs ayants droit ; "
                      "les ROM et graphismes ne sont pas fournis.",
                      "The ROMs, names and artwork of the original games belong to their owners; the ROMs and "
                      "artwork are not included.")) +
        " " + T("Polices : ", "Fonts: ") +
        "Orbitron, Rajdhani, Bebas Neue, Teko, Press Start 2P, VT323, Russo One, Exo 2, Oswald "
        "(SIL Open Font License 1.1).";
    const int sdl = SDL_GetVersion();
    const std::string engine = "C++20 · SDL " + std::to_string(SDL_VERSIONNUM_MAJOR(sdl)) + "." +
                               std::to_string(SDL_VERSIONNUM_MINOR(sdl)) + "." +
                               std::to_string(SDL_VERSIONNUM_MICRO(sdl));
    const std::string link = "github.com/Kraran/arcade-enhanced";
    struct Row { std::string label, value; };
    const Row rows[] = {{T("Version", "Version"), AE_VERSION},
                        {T("Création", "Created by"), kAuthorName},
                        {T("Moteur", "Engine"), engine},
                        {T("Projet", "Project"), link}};

    // Heights first, to centre the window.
    const float logo_h = ui.line_height(ae::Font::Title) + ui.line_height(ae::Font::Heading) + ui.px(6);
    const float desc_h = measure_par(desc, info_w);
    const float row_h = small + ui.px(6);
    const float note_in = ui.px(14);
    const float note_h = measure_par(note, info_w - 2 * note_in - ui.px(6)) + 2 * note_in;
    const float info_h = logo_h + ui.px(14) + desc_h + ui.px(14) + 4 * row_h + ui.px(14) + note_h;
    const float caption_h = small + ui.px(10);
    const float body_h = std::max(photo_h + caption_h, info_h);
    const float legal_h = measure_par(legal, ww - 2 * margin);
    const float title_h = ui.line_height(ae::Font::Title);
    const float bh = std::max(ui.px(56), ui.line_height(ae::Font::Body) + ui.px(10));
    const float wh = margin + title_h + ui.px(24) + body_h + ui.px(22) + legal_h + ui.px(22) + bh + margin;
    const SDL_FRect win{std::round((lw - ww) / 2), std::round(std::max(ui.px(20), (lh - wh) / 2)), ww, wh};
    hits.push_back({win, kHitAboutWindow});

    // The window: drop shadow, an opaque base, then the theme's panel.
    if (th.shape.shadow_offset > 0.0f) {
        const float o = ui.px(th.shape.shadow_offset) * 2;
        ui.box({win.x + o, win.y + o, win.w, win.h}, ae::Color{0, 0, 0, 150}, ae::Color{0, 0, 0, 0}, 0);
    }
    ui.box(win, solid, ae::Color{0, 0, 0, 0}, 0);
    ui.panel_box(win);
    const float x = win.x + margin;
    float y = win.y + margin;

    // Title, underlined in the accent colour.
    ui.text_shadowed(ae::Font::Title, x, y, ui.label(T("À propos", "About")), th.title, th.title_shadow,
                     ui.px(th.shape.shadow_offset));
    ui.fill({x, y + title_h + ui.px(4), ui.px(96), std::max(2.0f, ui.px(4))}, th.accent);
    y += title_h + ui.px(24);

    // The photo, fading into the window on its right, in the theme's corners.
    const SDL_FRect ph{x, y, photo_w, photo_h};
    const bool photo_focus = *about == 0, photo_hover = hover_item == kHitAboutPhoto;
    if (!ui.picture("about_author", ph)) ui.fill(ph, th.field_dim);
    ui.hgradient({ph.x + ph.w * 0.6f, ph.y, ph.w * 0.4f + 1, ph.h}, solid.with_alpha(0), solid);
    const float cut = std::min(ui.px(th.shape.panel_corner) * 0.7f, photo_w * 0.2f);
    ui.mask_corners(ph, cut, solid);
    const ae::Frame frame = th.shape.panel_frame == ae::Frame::Brackets ? ae::Frame::Brackets : ae::Frame::Line;
    if (photo_focus) {
        if (th.decor.focus == ae::FocusMark::Glow && th.shape.glow > 0.0f) {
            const float glow = ui.px(th.shape.glow) * (0.8f + 0.2f * float(std::sin(t * 4.0)));
            ui.shape_outline({ph.x - glow, ph.y - glow, ph.w + 2 * glow, ph.h + 2 * glow}, th.focus_glow, glow,
                             0.0f, cut > 0.0f ? cut + glow * 0.41f : 0.0f);
        }
        ui.frame_shape(ph, cut, th.focus_border, std::max(2.0f, ui.px(3)), frame, ui.px(22));
    } else {
        ui.frame_shape(ph, cut, photo_hover ? th.hover_border : th.panel_border,
                       std::max(1.0f, ui.px(th.shape.border)), frame, ui.px(22));
    }
    // Under the photo, where it leads (Swarm shows it as a tooltip).
    const bool lit = photo_focus || photo_hover;
    std::string caption = "github.com/Kraran";
    if (th.decor.focus == ae::FocusMark::Cursor && photo_focus) caption = "> " + caption;
    ui.text_fit(ae::Font::Small, ph.x + ph.w / 2, ph.y + ph.h + ui.px(8), ph.w - ui.px(8), caption,
                lit ? th.accent : th.muted, ae::Align::Center);
    hits.push_back({{ph.x, ph.y, ph.w, ph.h + caption_h}, kHitAboutPhoto});

    // Beside it: logo, description, facts, note.
    const float ix = x + photo_w + gap;
    float iy = y;
    ui.logo(ix, iy, info_w, t);
    iy += logo_h + ui.px(14);
    iy += ui.paragraph(ae::Font::Small, ix, iy, info_w, desc, th.text) + ui.px(14);
    float label_w = 0;
    for (const Row& r : rows) label_w = std::max(label_w, ui.measure(ae::Font::Small, ui.label(r.label)).x);
    label_w += ui.px(24);
    for (const Row& r : rows) {
        ui.text(ae::Font::Small, ix, iy, ui.label(r.label), th.muted);
        const float val_w = std::max(ui.px(80), info_w - label_w);
        if (&r == &rows[3]) {
            const bool hl = hover_item == kHitAboutLink;
            const float tw = ui.text_fit(ae::Font::Small, ix + label_w, iy, val_w, r.value, hl ? th.title : th.accent);
            ui.fill({ix + label_w, iy + small - ui.px(3), tw, std::max(1.0f, ui.px(hl ? 2.0f : 1.0f))},
                    hl ? th.title : th.accent.alpha(0.6f));
            hits.push_back({{ix + label_w, iy, tw, small}, kHitAboutLink});
        } else {
            ui.text_fit(ae::Font::Small, ix + label_w, iy, val_w, r.value, th.text);
        }
        iy += row_h;
    }
    iy += ui.px(14);
    const SDL_FRect nb{ix, iy, info_w, note_h};
    ui.field_box(nb);
    float nx = ix + note_in;
    if (th.shape.box_stripe) {
        const float c2 = std::min(ui.px(th.shape.panel_corner), note_h / 2);
        ui.fill({ix, iy + c2, ui.px(4), note_h - 2 * c2}, th.accent);
        nx += ui.px(6);
    }
    ui.paragraph(ae::Font::Small, nx, iy + note_in, info_w - (nx - ix) - note_in, note, th.muted);
    y += body_h + ui.px(22);

    // The legal line, a separator, the three buttons.
    ui.paragraph(ae::Font::Small, x, y, ww - 2 * margin, legal, th.muted.alpha(0.85f));
    y += legal_h + ui.px(11);
    ui.fill({x, y, ww - 2 * margin, std::max(1.0f, ui.px(1.5f))}, th.panel_border);
    y += ui.px(11);
    const float bgap = ui.px(16), bw = (ww - 2 * margin - 2 * bgap) / 3;
    const char* labels[3] = {T("Profil GitHub", "GitHub profile"), T("Projet GitHub", "GitHub project"),
                             T("Fermer", "Close")};
    const int codes[3] = {kHitAboutProfile, kHitAboutProject, kHitAboutClose};
    for (int i = 0; i < 3; ++i) {
        const SDL_FRect r{x + float(i) * (bw + bgap), y, bw, bh};
        ae::Ui::ButtonState st;
        st.focused = *about == i + 1;
        st.hovered = hover_item == codes[i];
        ui.button(r, labels[i], "", ae::Glyph{}, st, t);
        hits.push_back({r, codes[i]});
    }
}

void App::draw() {
    const uint64_t draw_begin = cmd.perf_log ? SDL_GetTicksNS() : 0;
    const auto compose_before = perf.img_compose, colour_before = perf.img_colour, upload_before = perf.img_upload;
    if (rom_loaded && game_started && interpolating() && !selecting) upload_frame();
    const uint64_t t_render = SDL_GetTicksNS();
    if (capture_pending) osd_until = 0; // no old message in the capture
    begin_frame();
    compute_layout();
    ui.language = settings.language;
    hits.clear();
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
    SDL_RenderClear(renderer);
    flash = std::max(0.0f, flash - 0.025f);
    if (selecting) {
        ui.backdrop(layout.w, layout.h, seconds(), 0.0f);
        draw_selector();
    } else {
        release_emblems(); // several megabytes, only used by the selector
        if (demo_card >= 0) release_demo();
        // With an artwork, the bezel is the backdrop: the rest stays black.
        if (!(game_started && artwork_active())) ui.backdrop(layout.w, layout.h, seconds(), flash);
        draw_game_area();
        draw_panel();
        draw_announcement();
    }
    if (about) draw_about();
    if (!cmd.shot.empty() && seconds() >= cmd.shot_after) {
        save_shot(cmd.shot);
        running = false;
    }
    if (!test_shot.empty()) {
        save_shot(test_shot);
        test_shot.clear();
    }
    if (!test_view_shot.empty()) {
        save_shot(test_view_shot);
        test_view_shot.clear();
    }
    if (capture_pending) {
        capture_pending = false;
        take_capture();
    }
    if (capture_failed.exchange(false)) notify(T("Échec de la capture d'écran", "Screenshot failed"));
    const uint64_t t_present = SDL_GetTicksNS();
    perf.render += t_present - t_render;
    present_frame();
    uint64_t now = SDL_GetTicksNS();
    perf.present += now - t_present;
    if (hands_at) perf.hands += now - hands_at;
    if (perf.last_present) {
        const uint64_t gap = now - perf.last_present;
        perf.worst = std::max(perf.worst, gap);
        if (vsync && pacer.refresh > 0.0f && double(gap) > 1.5e9 / double(pacer.refresh)) {
            ++perf.missed;
            if (cmd.perf_log && phoenix() && interpolating()) {
                SDL_Log("Phoenix late: gap %.2f ms, pre-draw %.2f, compose %.2f, effects %.2f, upload %.2f, render %.2f, present %.2f",
                        double(gap) / 1e6, double(draw_begin - perf.last_present) / 1e6,
                        double(perf.img_compose - compose_before) / 1e6, double(perf.img_colour - colour_before) / 1e6,
                        double(perf.img_upload - upload_before) / 1e6, double(t_present - t_render) / 1e6, double(now - t_present) / 1e6);
            }
        }
    }
    perf.last_present = now;
    ++perf.draws;
    update_hover();

    bool want_cursor = (!menu_folded && (in_menu || paused)) || selecting || !game_started || now - mouse_moved_at < 2'000'000'000ull;
    if (want_cursor != cursor_visible) {
        cursor_visible = want_cursor;
        if (want_cursor) SDL_ShowCursor();
        else SDL_HideCursor();
    }
    if (stat_t0 == 0) stat_t0 = now;
    if (now - stat_t0 >= 1'000'000'000ull) {
        measured_fps = stat_frames * 1e9 / double(now - stat_t0);
        stat_frames = 0;
        stat_t0 = now;
        perf.roll();
        if (cmd.perf_log)
            SDL_Log("perf: game %.2f/s, %d draws/s, %d missed, per draw: emulate %.2f ms, picture %.2f ms, "
                    "render %.2f ms, present %.2f ms, worst gap %.1f ms",
                    measured_fps, perf.draws_per_s, perf.missed_per_s, perf.emulate_ms, perf.image_ms,
                    perf.render_ms, perf.present_ms, perf.worst_ms);
        if (cmd.perf_log)
            SDL_Log("perf: hands read %.1f ms after the refresh (margin %.1f ms, longest picture %.1f ms), on screen %.1f ms later, %s, picture %d frame(s) ahead", late_ms,
                    double(late.margin()) / 1e6, double(late.worst()) / 1e6, perf.hands_ms, late_on() && late.sync() ? "no driver queue" : "driver queue",
                    seen_board == board ? 0 : ae::frames_ahead(info().id));
        if (cmd.perf_log)
            SDL_Log("perf: picture = compose %.2f + colour and afterglow %.2f + upload %.2f ms",
                    perf.compose_ms, perf.colour_ms, perf.upload_ms);
    }
}

} // namespace ae::app
