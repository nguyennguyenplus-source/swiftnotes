#include "platform/win32/win32_audio.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <mmsystem.h>

#include <array>
#include <atomic>
#include <cstring>
#include <mutex>
#include <vector>

namespace swiftnote {

namespace {
constexpr uint32_t kRecSampleRate = 16000u;
constexpr uint16_t kRecChannels = 1u;
constexpr size_t   kNumBuffers = 4;
constexpr size_t   kSamplesPerBuf = 2048; // ~128 ms per buffer at 16 kHz mono
} // namespace

struct Win32AudioEngine::Impl {
    HWAVEIN                                        hwi = nullptr;
    std::atomic<bool>                              recording{false};
    std::mutex                                     rec_mtx;
    std::vector<int16_t>                           recorded;
    std::array<WAVEHDR, kNumBuffers>               headers{};
    std::array<std::vector<int16_t>, kNumBuffers>  buffers{};
    std::vector<uint8_t>                           play_wav_buf;
    bool                                           playing = false;

    static void CALLBACK wave_in_proc(
        HWAVEIN hwi_in,
        UINT uMsg,
        DWORD_PTR dwInstance,
        DWORD_PTR dwParam1,
        DWORD_PTR /*dwParam2*/
    ) {
        if (uMsg != WIM_DATA) return;
        auto* self = reinterpret_cast<Impl*>(dwInstance);
        auto* hdr = reinterpret_cast<WAVEHDR*>(dwParam1);
        if (!self || !hdr) return;

        if (hdr->dwBytesRecorded >= 2) {
            const size_t n = hdr->dwBytesRecorded / sizeof(int16_t);
            const auto* src = reinterpret_cast<const int16_t*>(hdr->lpData);
            std::lock_guard<std::mutex> lock(self->rec_mtx);
            // Cap single clip at ~60 minutes of 16 kHz mono PCM16 (~115 MB RAM ceiling)
            if (self->recorded.size() + n <= static_cast<size_t>(kRecSampleRate) * 3600u) {
                self->recorded.insert(self->recorded.end(), src, src + n);
            }
        }
        if (self->recording.load(std::memory_order_acquire)) {
            waveInAddBuffer(hwi_in, hdr, sizeof(WAVEHDR));
        }
    }
};

Win32AudioEngine::Win32AudioEngine() : impl_(new Impl()) {}

Win32AudioEngine::~Win32AudioEngine() {
    if (!impl_) return;
    if (impl_->recording.load(std::memory_order_acquire)) {
        uint32_t sr = 0;
        uint16_t ch = 0;
        (void)stop_record(sr, ch);
    }
    stop_playback();
    delete impl_;
    impl_ = nullptr;
}

bool Win32AudioEngine::start_record() {
    if (!impl_) return false;
    if (impl_->recording.load(std::memory_order_acquire)) return true;

    WAVEFORMATEX wfx{};
    wfx.wFormatTag = WAVE_FORMAT_PCM;
    wfx.nChannels = kRecChannels;
    wfx.nSamplesPerSec = kRecSampleRate;
    wfx.wBitsPerSample = 16;
    wfx.nBlockAlign = static_cast<WORD>((wfx.nChannels * wfx.wBitsPerSample) / 8);
    wfx.nAvgBytesPerSec = wfx.nSamplesPerSec * wfx.nBlockAlign;

    {
        std::lock_guard<std::mutex> lock(impl_->rec_mtx);
        impl_->recorded.clear();
        impl_->recorded.reserve(kRecSampleRate * 10u);
    }

    MMRESULT res = waveInOpen(
        &impl_->hwi,
        WAVE_MAPPER,
        &wfx,
        reinterpret_cast<DWORD_PTR>(&Impl::wave_in_proc),
        reinterpret_cast<DWORD_PTR>(impl_),
        CALLBACK_FUNCTION
    );
    if (res != MMSYSERR_NOERROR || !impl_->hwi) {
        impl_->hwi = nullptr;
        return false;
    }

    impl_->recording.store(true, std::memory_order_release);
    for (size_t i = 0; i < kNumBuffers; ++i) {
        impl_->buffers[i].assign(kSamplesPerBuf, 0);
        std::memset(&impl_->headers[i], 0, sizeof(WAVEHDR));
        impl_->headers[i].lpData = reinterpret_cast<LPSTR>(impl_->buffers[i].data());
        impl_->headers[i].dwBufferLength = static_cast<DWORD>(kSamplesPerBuf * sizeof(int16_t));
        waveInPrepareHeader(impl_->hwi, &impl_->headers[i], sizeof(WAVEHDR));
        waveInAddBuffer(impl_->hwi, &impl_->headers[i], sizeof(WAVEHDR));
    }

    if (waveInStart(impl_->hwi) != MMSYSERR_NOERROR) {
        uint32_t sr = 0;
        uint16_t ch = 0;
        (void)stop_record(sr, ch);
        return false;
    }
    return true;
}

std::vector<int16_t> Win32AudioEngine::stop_record(uint32_t& out_sample_rate, uint16_t& out_channels) {
    out_sample_rate = kRecSampleRate;
    out_channels = kRecChannels;
    if (!impl_) return {};

    impl_->recording.store(false, std::memory_order_release);
    if (impl_->hwi) {
        waveInStop(impl_->hwi);
        waveInReset(impl_->hwi);
        for (size_t i = 0; i < kNumBuffers; ++i) {
            waveInUnprepareHeader(impl_->hwi, &impl_->headers[i], sizeof(WAVEHDR));
        }
        waveInClose(impl_->hwi);
        impl_->hwi = nullptr;
    }

    std::lock_guard<std::mutex> lock(impl_->rec_mtx);
    std::vector<int16_t> out = std::move(impl_->recorded);
    impl_->recorded.clear();
    return out;
}

bool Win32AudioEngine::play_wav(const uint8_t* wav_bytes, size_t wav_len) {
    if (!impl_ || !wav_bytes || wav_len < 44) return false;
    stop_playback();
    impl_->play_wav_buf.assign(wav_bytes, wav_bytes + wav_len);
    const BOOL ok = PlaySoundW(
        reinterpret_cast<LPCWSTR>(impl_->play_wav_buf.data()),
        nullptr,
        SND_MEMORY | SND_ASYNC | SND_NODEFAULT
    );
    impl_->playing = (ok != FALSE);
    return impl_->playing;
}

void Win32AudioEngine::stop_playback() {
    if (!impl_) return;
    if (impl_->playing) {
        PlaySoundW(nullptr, nullptr, 0);
        impl_->playing = false;
    }
    impl_->play_wav_buf.clear();
}

} // namespace swiftnote
