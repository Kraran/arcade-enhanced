// Writing a video: H.264 picture and AAC sound in an MP4 file.
//
// The encoder is the system's: Media Foundation on Windows (nothing to
// install, nothing added to the program), the ffmpeg command elsewhere when it
// is installed. It works on a thread of its own, fed through a short queue.
#pragma once

#include <SDL3/SDL.h>

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace ae {

struct VideoFormat {
    int width = 1920, height = 1080; // even numbers
    double fps = 60.0;
    int audio_rate = 48000;          // stereo
};

// One system's encoder. Every call comes from the same thread. False: failed,
// error() says why (for the log, in English).
class VideoEncoder {
public:
    virtual ~VideoEncoder() = default;
    virtual bool open(const std::filesystem::path& file, const VideoFormat& f) = 0;
    // A picture in NV12 (BT.709, 16 to 235), `index` counted from 0.
    virtual bool video(const std::vector<uint8_t>& nv12, int64_t index) = 0;
    // Stereo samples, interleaved; `at` samples (of each side) came before.
    virtual bool audio(const std::vector<int16_t>& pcm, int64_t at) = 0;
    virtual bool close() = 0; // the file is only whole after this
    const std::string& error() const { return error_; }

protected:
    std::string error_;
};
std::unique_ptr<VideoEncoder> make_video_encoder();

// XRGB8888 pixels (`pitch` bytes per row) to NV12.
void xrgb_to_nv12(const uint8_t* pixels, int pitch, int w, int h, std::vector<uint8_t>& out);

class VideoFile {
public:
    ~VideoFile() { cancel(); }

    void start(const std::filesystem::path& file, const VideoFormat& f);
    // Takes the surface over. Waits while the encoder is behind.
    void push(SDL_Surface* picture, std::vector<float> sound);
    // Waits for the last pictures. True when the file is whole.
    bool finish();
    // Drops everything and removes the file.
    void cancel();
    bool failed() const { return failed_; }
    std::string error() const { return failed_ ? error_ : std::string(); }

private:
    struct Item {
        SDL_Surface* picture;
        std::vector<float> sound;
    };
    static constexpr size_t kQueue = 6;
    void run();
    void stop(bool drop);

    std::filesystem::path file_;
    VideoFormat format_;
    std::thread thread_;
    std::mutex m_;
    std::condition_variable wake_, room_;
    std::deque<Item> queue_;
    bool ending_ = false, dropped_ = false;
    std::string error_; // written before failed_
    std::atomic<bool> failed_{false};
};

} // namespace ae
