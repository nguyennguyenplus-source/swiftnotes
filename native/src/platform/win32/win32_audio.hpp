#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace swiftnote {

class Win32AudioEngine {
public:
    Win32AudioEngine();
    ~Win32AudioEngine();

    Win32AudioEngine(const Win32AudioEngine&) = delete;
    Win32AudioEngine& operator=(const Win32AudioEngine&) = delete;

    bool start_record();
    std::vector<int16_t> stop_record(uint32_t& out_sample_rate, uint16_t& out_channels);

    bool play_wav(const uint8_t* wav_bytes, size_t wav_len);
    void stop_playback();

private:
    struct Impl;
    Impl* impl_ = nullptr;
};

} // namespace swiftnote
