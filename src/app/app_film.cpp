#include "app.h"

#include <cctype>

// Videos of the replays: the game played again off the screen, one picture of
// the video per frame, encoded by the system (video_file.h).

namespace ae::app {

namespace {
constexpr int kFilmHeight = 1080, kFilmWidth = 1920;
constexpr uint64_t kSlice = 120'000'000ull;  // work between two looks at the events
constexpr uint64_t kShown = 240'000'000ull;  // between two pictures of the progress
} // namespace

void App::open_videos_folder() {
    beep(UiSound::Select);
    open_link(("file:///" + path_str(videos_dir)).c_str());
}

void App::start_film(int i) {
    if (filming() || i < 0 || i >= int(replays.size())) return;
    std::error_code ec;
    fs::create_directories(videos_dir, ec);
    if (!fs::is_directory(videos_dir, ec)) {
        notify(T("Impossible de créer le dossier des vidéos", "Cannot create the videos folder"));
        beep(UiSound::Error);
        return;
    }
    const ae::Replay::Summary s = replays[size_t(i)].info;
    if (!start_replay(i)) return;
    audio.pause(true); // made for the file, not heard

    auto f = std::make_unique<Film>();
    f->game_only = settings.video_game_only;
    f->format.height = kFilmHeight;
    f->format.width = f->game_only ? int(std::lround(double(kFilmHeight) * pic_w() / pic_h() / 2.0)) * 2 : kFilmWidth;
    f->format.fps = info().refresh_hz;
    f->format.audio_rate = kAudioRate;
    std::string name;
    for (const char* c = info().title; *c; ++c)
        if (std::isalnum(static_cast<unsigned char>(*c)) || *c == ' ' || *c == '-') name += *c;
    name += " " + std::to_string(s.best_score()) + " " + s.date;
    std::replace(name.begin(), name.end(), ':', '-');
    f->final_path = videos_dir / path_of(name + ".mp4");
    for (int n = 2; fs::exists(f->final_path, ec) && n < 1000; ++n)
        f->final_path = videos_dir / path_of(name + " (" + std::to_string(n) + ").mp4");
    f->path = f->final_path; // named so until it is whole
    f->path.replace_extension(".part.mp4");
    f->target = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_TARGET, f->format.width, f->format.height);
    if (!f->target) {
        SDL_Log("video: %s", SDL_GetError());
        leave_replay();
        notify(T("Échec de l'enregistrement de la vidéo", "The video could not be saved"));
        return;
    }
    SDL_SetTextureBlendMode(f->target, SDL_BLENDMODE_NONE);
    f->began_at = SDL_GetTicksNS();
    f->file.start(f->path, f->format);
    film_clock = f->began_at;
    film = std::move(f);
    // Nothing of the screen's own picture stays in the video's.
    afterglow_ns = vec_drawn_ns = sky_ticks = 0;
    trail.clear();
    trail_rest.clear();
    announcements.clear();
    announce_since = bonus_since = -1.0;
    upload_all = true;
    SDL_Log("video: %s, %d x %d, %.2f pictures/s", path_str(film->path).c_str(), film->format.width, film->format.height,
            film->format.fps);
}

void App::film_picture() {
    film_clock += uint64_t(1e9 / film->format.fps);
    play_frame(true);
    SDL_SetRenderTarget(renderer, film->target);
    hits.clear();
    ui.language = settings.language;
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
    SDL_RenderClear(renderer);
    flash = std::max(0.0f, flash - 0.025f);
    if (film->game_only) {
        layout.game = {0, 0, float(film->format.width), float(film->format.height)};
        layout.w = layout.game.w;
        layout.h = layout.game.h;
        draw_game_texture();
    } else {
        compute_layout();
        if (!artwork_active()) ui.backdrop(layout.w, layout.h, seconds(), flash);
        draw_game_area();
    }
    SDL_Surface* px = SDL_RenderReadPixels(renderer, nullptr);
    SDL_SetRenderTarget(renderer, nullptr);
    film->file.push(px, std::move(film->sound));
    film->sound.clear();
    ++film->pictures;
}

void App::film_tick() {
    const uint64_t begin = SDL_GetTicksNS();
    while (SDL_GetTicksNS() - begin < kSlice) {
        if (film->file.failed() || replayer.position() >= replay_end()) {
            end_film(true);
            return;
        }
        film_picture();
    }
    if (SDL_GetTicksNS() - film->drawn_at >= kShown) draw_film_progress();
}

void App::end_film(bool keep) {
    if (!film) return;
    std::string error;
    bool ok = false;
    if (keep) {
        ok = film->file.finish();
        error = film->file.error();
        std::error_code ec;
        if (ok) fs::rename(film->path, film->final_path, ec);
        if (ec) {
            ok = false;
            error = ec.message();
        }
    } else {
        film->file.cancel();
    }
    const std::string name = path_str(film->final_path.filename());
    SDL_Log("video: %s, %u pictures in %.1f s%s%s", ok ? "saved" : keep ? "failed" : "cancelled", film->pictures,
            double(SDL_GetTicksNS() - film->began_at) / 1e9, error.empty() ? "" : ", ", error.c_str());
    SDL_DestroyTexture(film->target);
    film.reset();
    film_clock = 0;
    afterglow_ns = vec_drawn_ns = sky_ticks = panel_slide_at = 0;
    trail.clear();
    trail_rest.clear();
    bonus_since = -1.0;
    upload_all = true;
    leave_replay();
    if (ok) notify(std::string(T("Vidéo enregistrée : ", "Video saved: ")) + "videos/" + name);
    else if (keep) notify(T("Échec de l'enregistrement de la vidéo", "The video could not be saved"));
    else notify(T("Enregistrement de la vidéo annulé", "Video cancelled"));
}

void App::draw_film_progress() {
    film->drawn_at = SDL_GetTicksNS();
    begin_frame();
    int ow = 0, oh = 0;
    SDL_GetCurrentRenderOutputSize(renderer, &ow, &oh);
    const float w = float(ow), h = float(oh);
    ui.configure(settings.theme, w >= h ? std::min(w / 1920.0f, h / 1080.0f) : std::min(w / 1080.0f, h / 1920.0f));
    const ae::Theme& th = ui.th();
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
    SDL_RenderClear(renderer);
    hits.clear();
    ui.backdrop(w, h, seconds(), 0.0f);

    const float title_h = ui.line_height(ae::Font::Heading), small = ui.line_height(ae::Font::Small), gap = ui.px(18);
    const float bar = std::max(4.0f, ui.px(14)), bh = ui.px(58), under = gap + bar + gap * 0.6f + small + gap + bh;
    // The picture being made, as large as it fits between the title and the bar.
    const float aw = w * 0.8f, ah = h - 4 * gap - title_h - under;
    const float k = std::min(aw / float(film->format.width), ah / float(film->format.height));
    const float pw = float(film->format.width) * k, ph = float(film->format.height) * k;
    float y = 1.5f * gap;
    ui.text(ae::Font::Heading, w / 2, y, ui.label(T("Enregistrement de la vidéo", "Saving the video")), th.title, ae::Align::Center);
    y += title_h + gap;
    const SDL_FRect r{std::floor((w - pw) / 2), std::floor(y), pw, ph};
    SDL_RenderTexture(renderer, film->target, nullptr, &r);
    ui.outline({r.x - ui.px(2), r.y - ui.px(2), r.w + ui.px(4), r.h + ui.px(4)}, th.panel_border, std::max(1.0f, ui.px(2)));
    y += ph + gap;
    const float bw = std::min(w * 0.8f, ui.px(1100)), x = (w - bw) / 2;
    const double done = std::clamp(double(replayer.position()) / double(std::max(1u, replay_end())), 0.0, 1.0);
    ui.fill({x, y, bw, bar}, th.field_dim);
    ui.fill({x, y, bw * float(done), bar}, th.accent);
    y += bar + gap * 0.6f;
    const double spent = double(film->drawn_at - film->began_at) / 1e9;
    ui.text(ae::Font::Small, x, y, std::to_string(int(done * 100.0)) + " %", th.text);
    if (spent > 1.0 && done > 0.01)
        ui.text(ae::Font::Small, x + bw, y,
                std::string(T("Temps restant : ", "Time left: ")) + time_text(spent * (1.0 - done) / done + 0.5), th.muted,
                ae::Align::Right);
    y += small + gap;
    const float cw = ui.px(320);
    const SDL_FRect b{(w - cw) / 2, y, cw, bh};
    ae::Ui::ButtonState st;
    st.focused = true;
    ui.button(b, T("Annuler", "Cancel"), "", show_joy()   ? joy_glyph(ae::JoyRole::Back)
                                              : show_pad() ? pad_glyph(cancel_button())
                                                           : key_glyph(SDL_SCANCODE_ESCAPE),
              st, seconds());
    hits.push_back({b, kHitFilmCancel});
    if (!test_shot.empty()) {
        save_shot(test_shot);
        test_shot.clear();
    }
    present_frame();
}

void App::film_event(const SDL_Event& ev) {
    bool stop = false;
    switch (ev.type) {
    case SDL_EVENT_KEY_DOWN: stop = ev.key.key == SDLK_ESCAPE; break;
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN: stop = SDL_GamepadButton(ev.gbutton.button) == cancel_button(); break;
    case SDL_EVENT_JOYSTICK_BUTTON_DOWN: stop = joy && SDL_GetJoystickID(joy) == ev.jbutton.which && joy_is(ev.jbutton.button, ae::JoyRole::Back); break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN: {
        const float d = SDL_GetWindowPixelDensity(window);
        const SDL_FPoint p = to_canvas(ev.button.x * d, ev.button.y * d);
        const Hit* h = hit_at(p.x, p.y);
        stop = h && h->item == kHitFilmCancel;
        break;
    }
    default: break;
    }
    if (stop) end_film(false);
}

} // namespace ae::app
