#include "app.h"

// Defender: read the sceneries off the presentation thread. The game stays on
// its black sky until they are ready, or when a file is missing.

namespace ae::app {

namespace {

using Scene = ae::DefenderScene;

bool load_sheet(const fs::path& group, Scene& scene, Scene::World world, Scene::Sheet sheet) {
    const fs::path file = group / Scene::file(world, sheet);
    SDL_Surface* raw = SDL_LoadPNG(path_str(file).c_str());
    SDL_Surface* s = raw ? SDL_ConvertSurface(raw, SDL_PIXELFORMAT_ARGB8888) : nullptr;
    SDL_DestroySurface(raw);
    const bool ok = s && s->pitch == s->w * 4 && scene.install(world, sheet, static_cast<const uint32_t*>(s->pixels), s->w, s->h);
    SDL_DestroySurface(s);
    if (!ok) SDL_Log("Defender: %s cannot be used", path_str(file).c_str());
    return ok;
}

} // namespace

bool App::defender_scene() const { return defender() && settings.gal_stars && df_scene; }

void App::defender_scene_poll() {
    const int state = df_scene_state.load();
    if (state == 0 && defender() && settings.gal_stars) {
        df_scene_state = 1;
        df_scene_thread = std::thread([this, group = supplied_folder("defender_hd", Scene::file(Scene::World::Ice, Scene::Sheet::Sky)),
                                       k = ae::DefenderMotion::factor(settings.smoothing < 0 || settings.smoothing > 3 ? 0 : settings.smoothing)] {
            auto scene = std::make_unique<Scene>();
            bool ok = !group.empty();
            for (int w = 0; w < Scene::kWorlds; ++w)
                for (int i = 0; ok && i < Scene::kSheets; ++i)
                    if (Scene::file(Scene::World(w), Scene::Sheet(i))) ok = load_sheet(group, *scene, Scene::World(w), Scene::Sheet(i));
            if (ok) {
                scene->prepare(k);
                df_loaded = std::move(scene);
            }
            df_scene_state = ok ? 2 : 4;
        });
        return;
    }
    if (state == 2) {
        if (df_scene_thread.joinable()) df_scene_thread.join();
        df_scene = std::move(df_loaded);
        df_scene_state = 3;
        // A game has begun meanwhile, or is a paused one just opened.
        if (defender()) df_scene->update(static_cast<const ae::Defender&>(*seen_board), df_motion);
        SDL_Log("defender sceneries: ready");
    }
}

void App::release_defender_scene() {
    if (df_scene_thread.joinable()) df_scene_thread.join();
    df_loaded.reset();
    df_scene.reset();
    df_scene_state = 0;
}

} // namespace ae::app
