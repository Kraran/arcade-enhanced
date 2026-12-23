// The ffmpeg command, on the systems without Media Foundation. The pictures go
// through its input; the sound waits in a file beside the video, joined to
// it at the end.
#include "video_file.h"

#include "../core/path_utf8.h"

#include <cstdio>

namespace ae {
namespace {

class FfmpegEncoder : public VideoEncoder {
public:
    ~FfmpegEncoder() override { drop(); }

    bool open(const std::filesystem::path& file, const VideoFormat& f) override {
        file_ = path_to_utf8(file);
        picture_ = file_ + ".picture.mp4";
        sound_ = file_ + ".sound.raw";
        rate_ = std::to_string(f.audio_rate);
        const std::string size = std::to_string(f.width) + "x" + std::to_string(f.height), fps = std::to_string(f.fps);
        const char* args[] = {"ffmpeg", "-loglevel", "error", "-y", "-f", "rawvideo", "-pix_fmt", "nv12", "-s", size.c_str(),
                              "-r", fps.c_str(), "-color_range", "tv", "-colorspace", "bt709", "-i", "-", "-c:v", "libx264",
                              "-preset", "veryfast", "-crf", "17", "-pix_fmt", "yuv420p", "-color_range", "tv", "-colorspace",
                              "bt709", "-color_primaries", "bt709", "-color_trc", "bt709", picture_.c_str(), nullptr};
        const SDL_PropertiesID p = SDL_CreateProperties();
        SDL_SetPointerProperty(p, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, const_cast<char**>(args));
        SDL_SetNumberProperty(p, SDL_PROP_PROCESS_CREATE_STDIN_NUMBER, SDL_PROCESS_STDIO_APP);
        SDL_SetNumberProperty(p, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, SDL_PROCESS_STDIO_NULL);
        process_ = SDL_CreateProcessWithProperties(p);
        SDL_DestroyProperties(p);
        if (!process_) {
            error_ = std::string("ffmpeg: ") + SDL_GetError();
            return false;
        }
        pcm_ = open_file(path_from_utf8(sound_), "wb");
        if (!pcm_) error_ = "cannot write " + sound_;
        return pcm_ != nullptr;
    }

    bool video(const std::vector<uint8_t>& nv12, int64_t) override {
        SDL_IOStream* in = SDL_GetProcessInput(process_);
        size_t at = 0;
        while (in && at < nv12.size()) {
            const size_t n = SDL_WriteIO(in, nv12.data() + at, nv12.size() - at);
            at += n;
            if (n == 0) {
                if (SDL_GetIOStatus(in) != SDL_IO_STATUS_NOT_READY) break;
                SDL_DelayNS(200'000);
            }
        }
        if (at < nv12.size()) error_ = "ffmpeg stopped reading";
        return at == nv12.size();
    }

    bool audio(const std::vector<int16_t>& pcm, int64_t) override {
        const bool ok = std::fwrite(pcm.data(), sizeof(int16_t), pcm.size(), pcm_) == pcm.size();
        if (!ok) error_ = "cannot write " + sound_;
        return ok;
    }

    bool close() override {
        int code = -1;
        SDL_CloseIO(SDL_GetProcessInput(process_));
        bool ok = SDL_WaitProcess(process_, true, &code) && code == 0;
        SDL_DestroyProcess(process_);
        process_ = nullptr;
        ok = std::fclose(pcm_) == 0 && ok;
        pcm_ = nullptr;
        if (ok) {
            const char* args[] = {"ffmpeg", "-loglevel", "error", "-y", "-i", picture_.c_str(), "-f", "s16le", "-ar",
                                  rate_.c_str(), "-ac", "2", "-i", sound_.c_str(), "-c:v", "copy", "-c:a", "aac", "-b:a", "192k",
                                  "-movflags", "+faststart", file_.c_str(), nullptr};
            SDL_Process* join = SDL_CreateProcess(args, false);
            ok = join && SDL_WaitProcess(join, true, &code) && code == 0;
            SDL_DestroyProcess(join);
        }
        if (!ok) error_ = "ffmpeg failed";
        drop();
        return ok;
    }

private:
    void drop() {
        if (process_) {
            SDL_KillProcess(process_, true);
            SDL_WaitProcess(process_, true, nullptr);
            SDL_DestroyProcess(process_);
            process_ = nullptr;
        }
        if (pcm_) std::fclose(pcm_);
        pcm_ = nullptr;
        std::error_code ec;
        for (const std::string& f : {picture_, sound_})
            if (!f.empty()) std::filesystem::remove(path_from_utf8(f), ec);
    }

    std::string file_, picture_, sound_, rate_;
    SDL_Process* process_ = nullptr;
    std::FILE* pcm_ = nullptr;
};

} // namespace

std::unique_ptr<VideoEncoder> make_video_encoder() { return std::make_unique<FfmpegEncoder>(); }

} // namespace ae
