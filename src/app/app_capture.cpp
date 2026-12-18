#include "app.h"

namespace ae::app {

fs::path App::next_capture_path() const {
    const auto now = std::chrono::system_clock::now();
    const std::time_t t = std::chrono::system_clock::to_time_t(now);
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &t);
#else
    localtime_r(&t, &tm);
#endif
    char stamp[64];
    std::strftime(stamp, sizeof stamp, "%Y-%m-%d_%H-%M-%S", &tm);
    const std::string base = std::string("ArcadeEnhanced_") + stamp;
    std::error_code ec;
    fs::path p = captures_dir / (base + ".png");
    for (int n = 2; fs::exists(p, ec) && n < 1000; ++n)
        p = captures_dir / (base + "_" + std::to_string(n) + ".png");
    return p;
}

void App::take_capture() {
    std::error_code ec;
    fs::create_directories(captures_dir, ec);
    if (!fs::is_directory(captures_dir, ec)) {
        SDL_Log("capture: cannot create %s", path_str(captures_dir).c_str());
        notify(T("Échec de la capture d'écran", "Screenshot failed"));
        return;
    }
    SDL_Surface* px = SDL_RenderReadPixels(renderer, nullptr);
    if (!px) {
        SDL_Log("capture: %s", SDL_GetError());
        notify(T("Échec de la capture d'écran", "Screenshot failed"));
        return;
    }
    const fs::path file = next_capture_path();
    // A placeholder, so that two quick presses never pick the same name.
    { std::ofstream reserve(file, std::ios::binary); }
    capture_workers.emplace_back([this, px, name = path_str(file)] {
        if (!SDL_SavePNG(px, name.c_str())) {
            SDL_Log("capture: %s", SDL_GetError());
            capture_failed = true;
        }
        SDL_DestroySurface(px);
    });
    SDL_Log("capture: %s", path_str(file).c_str());
    notify(std::string(T("Capture enregistrée : ", "Screenshot saved: ")) + "captures/" + path_str(file.filename()));
}

void App::finish_captures() {
    for (std::thread& w : capture_workers)
        if (w.joinable()) w.join();
    capture_workers.clear();
}

} // namespace ae::app
