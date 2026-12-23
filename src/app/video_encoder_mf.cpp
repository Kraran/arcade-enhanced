// Windows: the H.264 and AAC encoders of the system, through Media Foundation's
// sink writer. Its DLLs are loaded when a video is made (delay loaded): the
// "N" editions of Windows do not have them, and the program must start there.
#include "video_file.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <codecapi.h>
#include <mfapi.h>
#include <mferror.h>
#include <mfidl.h>
#include <mfreadwrite.h>

#include <cmath>
#include <cstring>

namespace ae {
namespace {

// Just enough of a COM pointer.
template <typename T> class Com {
public:
    Com() = default;
    Com(const Com&) = delete;
    Com& operator=(const Com&) = delete;
    ~Com() { reset(); }
    void reset() {
        if (p_) p_->Release();
        p_ = nullptr;
    }
    T** out() {
        reset();
        return &p_;
    }
    T* get() const { return p_; }
    T* operator->() const { return p_; }

private:
    T* p_ = nullptr;
};

class MediaFoundationEncoder : public VideoEncoder {
public:
    ~MediaFoundationEncoder() override {
        writer_.reset();
        if (started_) MFShutdown();
        if (com_) CoUninitialize();
    }

    bool open(const std::filesystem::path& file, const VideoFormat& f) override {
        format_ = f;
        com_ = SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED));
        if (!LoadLibraryW(L"mfplat.dll") || !LoadLibraryW(L"mfreadwrite.dll")) {
            error_ = "Media Foundation is not installed";
            return false;
        }
        if (!check(MFStartup(MF_VERSION, MFSTARTUP_LITE), "MFStartup")) return false;
        started_ = true;
        // The encoder set for an even quality: the size of the file follows
        // what the picture needs. An encoder that refuses it is asked for a rate.
        return create(file, true) || create(file, false);
    }

    bool video(const std::vector<uint8_t>& nv12, int64_t index) override {
        auto time = [this](int64_t i) { return LONGLONG(std::llround(double(i) * 1e7 / format_.fps)); };
        return write(video_, nv12.data(), nv12.size(), time(index), time(index + 1) - time(index), "picture");
    }

    bool audio(const std::vector<int16_t>& pcm, int64_t at) override {
        auto time = [this](int64_t i) { return LONGLONG(i * 10'000'000 / format_.audio_rate); };
        const int64_t n = int64_t(pcm.size() / 2);
        return write(audio_, pcm.data(), pcm.size() * sizeof(int16_t), time(at), time(at + n) - time(at), "sound");
    }

    bool close() override {
        const bool ok = check(writer_->Finalize(), "Finalize");
        writer_.reset();
        return ok;
    }

private:
    bool check(HRESULT hr, const char* what) {
        if (SUCCEEDED(hr)) return true;
        char buf[96];
        SDL_snprintf(buf, sizeof buf, "%s: error 0x%08lX", what, static_cast<unsigned long>(hr));
        error_ = buf;
        return false;
    }

    static void colours(IMFMediaType* t) {
        t->SetUINT32(MF_MT_YUV_MATRIX, MFVideoTransferMatrix_BT709);
        t->SetUINT32(MF_MT_VIDEO_PRIMARIES, MFVideoPrimaries_BT709);
        t->SetUINT32(MF_MT_TRANSFER_FUNCTION, MFVideoTransFunc_709);
        t->SetUINT32(MF_MT_VIDEO_NOMINAL_RANGE, MFNominalRange_16_235);
    }

    bool create(const std::filesystem::path& file, bool by_quality) {
        const UINT32 w = UINT32(format_.width), h = UINT32(format_.height);
        const UINT32 fps_n = UINT32(std::lround(format_.fps * 1000.0)), fps_d = 1000;
        const UINT32 rate = UINT32(format_.audio_rate);
        writer_.reset();
        Com<IMFAttributes> options;
        if (!check(MFCreateAttributes(options.out(), 2), "MFCreateAttributes")) return false;
        // The queue in front of the encoder already holds the game back.
        options->SetUINT32(MF_SINK_WRITER_DISABLE_THROTTLING, TRUE);
        options->SetGUID(MF_TRANSCODE_CONTAINERTYPE, MFTranscodeContainerType_MPEG4);
        if (!check(MFCreateSinkWriterFromURL(file.c_str(), nullptr, options.get(), writer_.out()), "MFCreateSinkWriterFromURL"))
            return false;

        Com<IMFMediaType> v_out, v_in, a_out, a_in;
        if (!check(MFCreateMediaType(v_out.out()), "MFCreateMediaType") || !check(MFCreateMediaType(v_in.out()), "MFCreateMediaType") ||
            !check(MFCreateMediaType(a_out.out()), "MFCreateMediaType") || !check(MFCreateMediaType(a_in.out()), "MFCreateMediaType"))
            return false;
        v_out->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
        v_out->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_H264);
        v_out->SetUINT32(MF_MT_AVG_BITRATE, UINT32(double(w) * double(h) * format_.fps * 0.1)); // 12 Mbit/s at 1080p60
        v_out->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
        v_out->SetUINT32(MF_MT_MPEG2_PROFILE, eAVEncH264VProfile_High);
        MFSetAttributeSize(v_out.get(), MF_MT_FRAME_SIZE, w, h);
        MFSetAttributeRatio(v_out.get(), MF_MT_FRAME_RATE, fps_n, fps_d);
        MFSetAttributeRatio(v_out.get(), MF_MT_PIXEL_ASPECT_RATIO, 1, 1);
        colours(v_out.get());
        if (!check(writer_->AddStream(v_out.get(), &video_), "H.264 stream")) return false;

        v_in->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
        v_in->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_NV12);
        v_in->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
        v_in->SetUINT32(MF_MT_DEFAULT_STRIDE, w);
        v_in->SetUINT32(MF_MT_ALL_SAMPLES_INDEPENDENT, TRUE);
        MFSetAttributeSize(v_in.get(), MF_MT_FRAME_SIZE, w, h);
        MFSetAttributeRatio(v_in.get(), MF_MT_FRAME_RATE, fps_n, fps_d);
        MFSetAttributeRatio(v_in.get(), MF_MT_PIXEL_ASPECT_RATIO, 1, 1);
        colours(v_in.get());
        Com<IMFAttributes> coding;
        if (by_quality) {
            if (!check(MFCreateAttributes(coding.out(), 2), "MFCreateAttributes")) return false;
            coding->SetUINT32(CODECAPI_AVEncCommonRateControlMode, eAVEncCommonRateControlMode_Quality);
            coding->SetUINT32(CODECAPI_AVEncCommonQuality, 80);
        }
        if (!check(writer_->SetInputMediaType(video_, v_in.get(), coding.get()), "H.264 encoder")) return false;

        a_out->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
        a_out->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_AAC);
        a_out->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
        a_out->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, rate);
        a_out->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, 2);
        a_out->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, 24000); // 192 kbit/s, its highest
        if (!check(writer_->AddStream(a_out.get(), &audio_), "AAC stream")) return false;
        a_in->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
        a_in->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_PCM);
        a_in->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
        a_in->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, rate);
        a_in->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, 2);
        a_in->SetUINT32(MF_MT_AUDIO_BLOCK_ALIGNMENT, 4);
        a_in->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, rate * 4);
        a_in->SetUINT32(MF_MT_ALL_SAMPLES_INDEPENDENT, TRUE);
        if (!check(writer_->SetInputMediaType(audio_, a_in.get(), nullptr), "AAC encoder")) return false;
        return check(writer_->BeginWriting(), "BeginWriting");
    }

    bool write(DWORD stream, const void* data, size_t size, LONGLONG at, LONGLONG length, const char* what) {
        Com<IMFMediaBuffer> buffer;
        Com<IMFSample> sample;
        BYTE* to = nullptr;
        if (!check(MFCreateMemoryBuffer(DWORD(size), buffer.out()), what) || !check(buffer->Lock(&to, nullptr, nullptr), what))
            return false;
        std::memcpy(to, data, size);
        buffer->Unlock();
        buffer->SetCurrentLength(DWORD(size));
        if (!check(MFCreateSample(sample.out()), what) || !check(sample->AddBuffer(buffer.get()), what)) return false;
        sample->SetSampleTime(at);
        sample->SetSampleDuration(length);
        return check(writer_->WriteSample(stream, sample.get()), what);
    }

    VideoFormat format_;
    Com<IMFSinkWriter> writer_;
    DWORD video_ = 0, audio_ = 0;
    bool com_ = false, started_ = false;
};

} // namespace

std::unique_ptr<VideoEncoder> make_video_encoder() { return std::make_unique<MediaFoundationEncoder>(); }

} // namespace ae
