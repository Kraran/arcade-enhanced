#include "video_file.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace ae {

void xrgb_to_nv12(const uint8_t* pixels, int pitch, int w, int h, std::vector<uint8_t>& out) {
    // BT.709, limited range, in 16 bit fixed point.
    out.resize(size_t(w) * size_t(h) * 3 / 2);
    for (int y = 0; y < h; ++y) {
        const uint32_t* p = reinterpret_cast<const uint32_t*>(pixels + size_t(y) * size_t(pitch));
        uint8_t* o = out.data() + size_t(y) * size_t(w);
        for (int x = 0; x < w; ++x) {
            const int r = int(p[x] >> 16 & 255), g = int(p[x] >> 8 & 255), b = int(p[x] & 255);
            o[x] = uint8_t((11966 * r + 40254 * g + 4064 * b + (16 << 16) + 32768) >> 16);
        }
    }
    uint8_t* chroma = out.data() + size_t(w) * size_t(h);
    for (int y = 0; y + 1 < h; y += 2) {
        const uint32_t* p = reinterpret_cast<const uint32_t*>(pixels + size_t(y) * size_t(pitch));
        const uint32_t* q = reinterpret_cast<const uint32_t*>(pixels + size_t(y + 1) * size_t(pitch));
        uint8_t* o = chroma + size_t(y / 2) * size_t(w);
        for (int x = 0; x + 1 < w; x += 2) {
            auto sum = [&](int s) {
                return int((p[x] >> s & 255) + (p[x + 1] >> s & 255) + (q[x] >> s & 255) + (q[x + 1] >> s & 255));
            };
            const int r = sum(16), g = sum(8), b = sum(0); // four pixels: 18 bit fixed point
            o[x] = uint8_t((-6596 * r - 22189 * g + 28784 * b + (128 << 18) + 131072) >> 18);
            o[x + 1] = uint8_t((28784 * r - 26145 * g - 2639 * b + (128 << 18) + 131072) >> 18);
        }
    }
}

void VideoFile::start(const std::filesystem::path& file, const VideoFormat& f) {
    cancel();
    file_ = file;
    format_ = f;
    ending_ = dropped_ = false;
    failed_ = false;
    error_.clear();
    thread_ = std::thread([this] { run(); });
}

void VideoFile::push(SDL_Surface* picture, std::vector<float> sound) {
    std::unique_lock<std::mutex> lock(m_);
    room_.wait(lock, [this] { return queue_.size() < kQueue || failed_; });
    if (failed_) {
        SDL_DestroySurface(picture);
        return;
    }
    queue_.push_back({picture, std::move(sound)});
    wake_.notify_one();
}

void VideoFile::stop(bool drop) {
    if (!thread_.joinable()) return;
    {
        std::lock_guard<std::mutex> lock(m_);
        ending_ = true;
        dropped_ = drop;
    }
    wake_.notify_one();
    thread_.join();
    for (Item& i : queue_) SDL_DestroySurface(i.picture);
    queue_.clear();
}

bool VideoFile::finish() {
    if (!thread_.joinable()) return false;
    stop(false);
    if (!failed_) return true;
    std::error_code ec;
    std::filesystem::remove(file_, ec);
    return false;
}

void VideoFile::cancel() {
    if (!thread_.joinable()) return;
    stop(true);
    std::error_code ec;
    std::filesystem::remove(file_, ec);
}

void VideoFile::run() {
    std::unique_ptr<VideoEncoder> enc = make_video_encoder();
    auto fail = [&] {
        std::lock_guard<std::mutex> lock(m_);
        error_ = enc->error().empty() ? "unknown error" : enc->error();
        failed_ = true;
        room_.notify_all();
    };
    if (!enc->open(file_, format_)) {
        fail();
        return;
    }
    std::vector<uint8_t> nv12;
    std::vector<int16_t> pcm;
    int64_t pictures = 0, samples = 0;
    for (;;) {
        Item item{};
        {
            std::unique_lock<std::mutex> lock(m_);
            wake_.wait(lock, [this] { return ending_ || !queue_.empty(); });
            if (dropped_ || queue_.empty()) break;
            item = std::move(queue_.front());
            queue_.pop_front();
            room_.notify_one();
        }
        bool ok = true;
        if (item.picture && item.picture->format != SDL_PIXELFORMAT_XRGB8888 && item.picture->format != SDL_PIXELFORMAT_ARGB8888) {
            SDL_Surface* same = SDL_ConvertSurface(item.picture, SDL_PIXELFORMAT_XRGB8888);
            SDL_DestroySurface(item.picture);
            item.picture = same;
        }
        if (item.picture && item.picture->w >= format_.width && item.picture->h >= format_.height) {
            xrgb_to_nv12(static_cast<const uint8_t*>(item.picture->pixels), item.picture->pitch, format_.width,
                         format_.height, nv12);
            ok = enc->video(nv12, pictures++);
        }
        SDL_DestroySurface(item.picture);
        if (ok && !item.sound.empty()) {
            pcm.resize(item.sound.size());
            for (size_t i = 0; i < pcm.size(); ++i)
                pcm[i] = int16_t(std::lround(std::clamp(item.sound[i], -1.0f, 1.0f) * 32767.0f));
            ok = enc->audio(pcm, samples);
            samples += int64_t(pcm.size() / 2);
        }
        if (!ok) {
            fail();
            return;
        }
    }
    if (!dropped_ && !enc->close()) fail();
}

} // namespace ae
