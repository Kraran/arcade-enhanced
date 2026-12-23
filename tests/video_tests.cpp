// The system's video encoder: two seconds written, then read back.
//
//   ae_video_tests [folder for the file]
//
// 77 (skipped) when this system has no encoder: ffmpeg is not installed, or
// Windows is an "N" edition without its media pack.
#include "../src/app/video_file.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#endif

namespace fs = std::filesystem;

namespace {
int failures = 0;
void check(bool ok, const char* what) {
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) ++failures;
}
bool close_to(int a, int b, int by) { return std::abs(a - b) <= by; }

constexpr int kW = 640, kH = 360, kFrames = 120, kRate = 48000;
constexpr double kFps = 60.606; // no whole number, as the games

void test_colours() {
    // Four rows: white, black, red, red.
    constexpr int w = 8, h = 4, pitch = w * 4 + 16;
    const uint32_t rows[h] = {0xFFFFFF, 0x000000, 0xFF0000, 0xFF0000};
    std::vector<uint8_t> px(size_t(pitch) * h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            uint8_t* p = &px[size_t(y * pitch + x * 4)];
            p[0] = uint8_t(rows[y]);
            p[1] = uint8_t(rows[y] >> 8);
            p[2] = uint8_t(rows[y] >> 16);
        }
    std::vector<uint8_t> out;
    ae::xrgb_to_nv12(px.data(), pitch, w, h, out);
    check(out.size() == size_t(w * h * 3 / 2), "NV12 size");
    check(close_to(out[0], 235, 1) && close_to(out[w], 16, 1), "white 235, black 16");
    check(close_to(out[2 * w], 63, 2), "red's light (BT.709)");
    const uint8_t* uv = &out[size_t(w * h)];
    check(close_to(uv[0], 128, 1) && close_to(uv[1], 128, 1), "grey has no colour");
    check(close_to(uv[w], 102, 2) && close_to(uv[w + 1], 240, 2), "red's colour");
}

bool write(const fs::path& path, std::string& error) {
    ae::VideoFile v;
    v.start(path, {kW, kH, kFps, kRate});
    double due = 0.0;
    long long made = 0;
    for (int i = 0; i < kFrames && !v.failed(); ++i) {
        SDL_Surface* s = SDL_CreateSurface(kW, kH, SDL_PIXELFORMAT_XRGB8888);
        SDL_FillSurfaceRect(s, nullptr, i < kFrames / 2 ? 0xC02020u : 0x2020C0u);
        due += kRate / kFps;
        std::vector<float> sound;
        for (; double(made) < due; ++made) {
            const float a = 0.3f * float(std::sin(double(made) * 440.0 * 6.283185307 / kRate));
            sound.push_back(a);
            sound.push_back(a);
        }
        v.push(s, std::move(sound));
    }
    const bool ok = v.finish();
    error = v.error();
    return ok;
}

#ifdef _WIN32
void read_back(const fs::path& path) {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    MFStartup(MF_VERSION);
    IMFAttributes* at = nullptr;
    MFCreateAttributes(&at, 1);
    at->SetUINT32(MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING, TRUE);
    IMFSourceReader* rd = nullptr;
    const HRESULT hr = MFCreateSourceReaderFromURL(path.c_str(), at, &rd);
    check(SUCCEEDED(hr), "the file opens");
    if (FAILED(hr)) return;
    const DWORD video = DWORD(MF_SOURCE_READER_FIRST_VIDEO_STREAM), sound = DWORD(MF_SOURCE_READER_FIRST_AUDIO_STREAM);
    IMFMediaType* t = nullptr;
    MFCreateMediaType(&t);
    t->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
    t->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_RGB32);
    check(SUCCEEDED(rd->SetCurrentMediaType(video, nullptr, t)), "the picture decodes");
    t->Release();
    MFCreateMediaType(&t);
    t->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
    t->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_PCM);
    check(SUCCEEDED(rd->SetCurrentMediaType(sound, nullptr, t)), "the sound decodes");
    t->Release();

    int frames = 0;
    uint32_t first = 0, last = 0;
    LONGLONG end = 0;
    for (;;) {
        DWORD flags = 0;
        LONGLONG time = 0;
        IMFSample* s = nullptr;
        if (FAILED(rd->ReadSample(video, 0, nullptr, &flags, &time, &s))) break;
        if (s) {
            IMFMediaBuffer* b = nullptr;
            BYTE* p = nullptr;
            DWORD len = 0;
            if (SUCCEEDED(s->ConvertToContiguousBuffer(&b)) && SUCCEEDED(b->Lock(&p, nullptr, &len))) {
                const size_t mid = size_t(kH / 2 * kW + kW / 2) * 4;
                if (len > mid + 4) last = uint32_t(p[mid] | p[mid + 1] << 8 | p[mid + 2] << 16);
                if (!frames) first = last;
                b->Unlock();
            }
            if (b) b->Release();
            s->Release();
            ++frames;
            end = time;
        }
        if (flags & MF_SOURCE_READERF_ENDOFSTREAM) break;
    }
    std::printf("%d pictures, first %06X, last %06X, the last at %.3f s\n", frames, first, last, double(end) / 1e7);
    check(frames == kFrames, "every picture is there");
    check(close_to(int(first >> 16 & 255), 0xC0, 12) && close_to(int(first & 255), 0x20, 12), "the first one is red");
    check(close_to(int(last & 255), 0xC0, 12) && close_to(int(last >> 16 & 255), 0x20, 12), "the last one is blue");
    check(std::fabs(double(end) / 1e7 - (kFrames - 1) / kFps) < 0.02, "at the game's own pace");

    double bytes = 0;
    int peak = 0;
    for (;;) {
        DWORD flags = 0;
        IMFSample* s = nullptr;
        if (FAILED(rd->ReadSample(sound, 0, nullptr, &flags, nullptr, &s))) break;
        if (s) {
            IMFMediaBuffer* b = nullptr;
            BYTE* p = nullptr;
            DWORD len = 0;
            if (SUCCEEDED(s->ConvertToContiguousBuffer(&b)) && SUCCEEDED(b->Lock(&p, nullptr, &len))) {
                bytes += len;
                for (DWORD i = 0; i + 1 < len; i += 2) peak = (std::max)(peak, std::abs(int(int16_t(p[i] | p[i + 1] << 8))));
                b->Unlock();
            }
            if (b) b->Release();
            s->Release();
        }
        if (flags & MF_SOURCE_READERF_ENDOFSTREAM) break;
    }
    const double secs = bytes / (kRate * 4.0);
    std::printf("sound %.3f s, peak %d\n", secs, peak);
    check(std::fabs(secs - kFrames / kFps) < 0.1, "the sound is as long");
    check(peak > 7000 && peak < 13000, "at its own volume");
    rd->Release();
    at->Release();
    MFShutdown();
}
#else
void read_back(const fs::path& path) {
    const std::string cmd = "ffmpeg -v error -i '" + path.string() + "' -f null - 2>&1";
    check(std::system(cmd.c_str()) == 0, "the file decodes");
}
#endif
} // namespace

int main(int argc, char** argv) {
    test_colours();
    const fs::path path = fs::path(argc > 1 ? argv[1] : ".") / "ae_video_test.mp4";
    std::string error;
    if (!write(path, error)) {
        std::printf("no video: %s\n", error.c_str());
        // On a machine that builds the releases, a missing encoder is a bug.
        const char* must = std::getenv("AE_VIDEO_REQUIRED");
        return failures || (must && *must) ? 1 : 77;
    }
    std::error_code ec;
    check(fs::file_size(path, ec) > 2000, "the file has something in it");
    read_back(path);

    // One that is given up leaves nothing.
    const fs::path other = path.parent_path() / "ae_video_cancelled.mp4";
    {
        ae::VideoFile v;
        v.start(other, {kW, kH, kFps, kRate});
        for (int i = 0; i < 10; ++i) v.push(SDL_CreateSurface(kW, kH, SDL_PIXELFORMAT_XRGB8888), std::vector<float>(1600));
        v.cancel();
    }
    check(!fs::exists(other), "a cancelled video is removed");
    std::printf("%s\n", failures ? "FAILED" : "all good");
    return failures ? 1 : 0;
}
