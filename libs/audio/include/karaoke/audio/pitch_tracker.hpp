#pragma once

#include "karaoke/core/pitch_detector.hpp"
#include "karaoke/core/spsc_ring_buffer.hpp"
#include "karaoke/audio/audio_processor.hpp"

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <thread>

namespace karaoke::audio {

class PitchTracker {
public:
    PitchTracker(core::SpscRingBuffer<CaptureSample, 65'536>& input,
                 core::SpscRingBuffer<core::PitchFrame, 256>& output,
                 float sample_rate_hz = 48'000.0F, std::size_t window_size = 1024,
                 std::size_t hop_size = 480);
    ~PitchTracker();
    PitchTracker(const PitchTracker&) = delete;
    PitchTracker& operator=(const PitchTracker&) = delete;

    void start();
    void stop() noexcept;
    void reconfigure(core::YinConfig detector_config, std::size_t window_size,
                     std::size_t hop_size);
    [[nodiscard]] std::uint64_t processed_frames() const noexcept;
    [[nodiscard]] std::uint64_t dropped_output_frames() const noexcept;

private:
    void run(std::stop_token stop_token) noexcept;

    core::SpscRingBuffer<CaptureSample, 65'536>& input_;
    core::SpscRingBuffer<core::PitchFrame, 256>& output_;
    float sample_rate_hz_;
    std::size_t window_size_;
    std::size_t hop_size_;
    std::size_t samples_since_analysis_{};
    std::size_t filled_samples_{};
    std::size_t write_index_{};
    std::array<float, 2048> window_{};
    std::array<float, 2048> ordered_{};
    core::YinDetector detector_;
    std::atomic<std::uint64_t> processed_frames_{};
    std::atomic<std::uint64_t> dropped_output_frames_{};
    std::jthread worker_;
};

} // namespace karaoke::audio