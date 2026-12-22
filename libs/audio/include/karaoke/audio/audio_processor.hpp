#pragma once

#include "karaoke/core/spsc_ring_buffer.hpp"

#include <atomic>
#include <array>
#include <cstddef>
#include <cstdint>

namespace karaoke::audio {

class AudioCallbackProcessor {
public:
    explicit AudioCallbackProcessor(core::SpscRingBuffer<float, 65'536>& capture_buffer) noexcept;

    void process(const float* input, float* output, std::size_t frame_count,
                 std::size_t input_channels, std::size_t output_channels,
                 std::uint32_t sample_rate) noexcept;
    void set_tone_enabled(bool enabled) noexcept;
    void set_monitor_enabled(bool enabled) noexcept;
    void request_loopback_click() noexcept;

    [[nodiscard]] float peak() const noexcept;
    [[nodiscard]] float rms() const noexcept;
    [[nodiscard]] std::uint64_t frame_count() const noexcept;
    [[nodiscard]] std::size_t capture_overflows() const noexcept;
    [[nodiscard]] double loopback_latency_ms(std::uint32_t sample_rate_hz) const noexcept;
    [[nodiscard]] double loopback_spread_ms(std::uint32_t sample_rate_hz) const noexcept;
    [[nodiscard]] bool loopback_timed_out() const noexcept;

private:
    core::SpscRingBuffer<float, 65'536>& capture_buffer_;
    std::atomic<float> peak_{};
    std::atomic<float> rms_{};
    std::atomic<std::uint64_t> frame_count_{};
    std::atomic<bool> tone_enabled_{};
    std::atomic<bool> monitor_enabled_{};
    std::atomic<bool> click_pending_{};
    std::atomic<std::int64_t> loopback_frames_{-1};
    std::atomic<std::int64_t> loopback_spread_frames_{};
    std::atomic<std::uint8_t> loopback_sample_count_{};
    std::atomic<bool> loopback_timed_out_{};
    float tone_phase_{};
    std::uint32_t click_frames_remaining_{};
    std::uint64_t click_start_frame_{};
    std::uint64_t loopback_elapsed_frames_{};
    std::uint64_t loopback_delay_remaining_{};
    std::uint8_t loopback_clicks_remaining_{};
    std::array<std::int64_t, 5> loopback_samples_{};
    bool loopback_measurement_active_{};
    bool loopback_armed_{};
};

} // namespace karaoke::audio