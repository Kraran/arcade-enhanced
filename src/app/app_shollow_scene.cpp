#include "app.h"

// Satan's Hollow: read the painted landscapes off the presentation thread. The
// game shows its own until they are ready, or when a file is missing.

namespace ae::app {

namespace {

using Scene = ae::ShollowScene;

// Their folder, where the artwork is looked for.
fs::path find_scenes(const fs::path& artwork_dir, fs::path dir) {
    std::error_code ec;
    const char* first = Scene::file(Scene::Land::Valley, Scene::Sheet::Sun);
    if (!dir.has_filename()) dir = dir.parent_path();
    for (int up = 0; up < 4 && !dir.empty(); ++up) {
        const fs::path group = (up == 0 ? artwork_dir : dir / "artwork") / "shollow_hd";
        if (fs::exists(group / first, ec)) return group;
        const fs::path parent = dir.parent_path();
        if (parent == dir) break;
        dir = parent;
    }
    return {};
}

bool load_sheet(const fs::path& group, Scene& scene, Scene::Land land, Scene::Sheet sheet) {
    const fs::path file = group / Scene::file(land, sheet);
    SDL_Surface* raw = SDL_LoadPNG(path_str(file).c_str());
    SDL_Surface* s = raw ? SDL_ConvertSurface(raw, SDL_PIXELFORMAT_ARGB8888) : nullptr;
    SDL_DestroySurface(raw);
    const bool ok = s && s->pitch == s->w * 4 && scene.install(land, sheet, static_cast<const uint32_t*>(s->pixels), s->w, s->h);
    SDL_DestroySurface(s);
    if (!ok) SDL_Log("Satan's Hollow: %s cannot be used", path_str(file).c_str());
    return ok;
}

} // namespace

fs::path App::shollow_files() const { return find_scenes(artwork_dir, base_dir); }

bool App::shollow_scene() const { return shollow() && settings.gal_stars && sh_scene_state.load() == 3; }

void App::shollow_scene_poll() {
    const int state = sh_scene_state.load();
    if (state == 0 && shollow() && settings.gal_stars) {
        sh_scene_state = 1;
        sh_scene_thread = std::thread([this, group = shollow_files(), k = Scene::factor(settings.smoothing < 0 || settings.smoothing > 3 ? 0 : settings.smoothing)] {
            auto scene = std::make_unique<Scene>();
            bool ok = !group.empty();
            for (Scene::Land land : {Scene::Land::Valley, Scene::Land::Satan})
                for (int i = 0; ok && i < Scene::kSheets; ++i)
                    if (Scene::file(land, Scene::Sheet(i))) ok = load_sheet(group, *scene, land, Scene::Sheet(i));
            if (ok) {
                scene->prepare(k);
                sh_scene = std::move(scene);
            }
            sh_scene_state = ok ? 2 : 4;
        });
        return;
    }
    if (state == 2) {
        if (sh_scene_thread.joinable()) sh_scene_thread.join();
        sh_scene_state = 3;
        SDL_Log("shollow landscapes: ready");
    }
}

void App::release_shollow_scene() {
    if (sh_scene_thread.joinable()) sh_scene_thread.join();
    sh_scene.reset();
    sh_scene_state = 0;
}

} // namespace ae::app
