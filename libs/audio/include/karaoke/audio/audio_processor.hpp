#pragma once

#include "karaoke/core/reference_track.hpp"
#include "karaoke/core/spsc_ring_buffer.hpp"

#include <atomic>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace karaoke::audio {

enum class TransportState : std::uint8_t { stopped, count_in, playing, paused };

struct CaptureSample {
    float value{};
    std::uint64_t frame_index{};
};

class AudioCallbackProcessor {
public:
    static constexpr std::size_t max_reference_notes = 4096;

    explicit AudioCallbackProcessor(core::SpscRingBuffer<CaptureSample, 65'536>& capture_buffer) noexcept;

    void process(const float* input, float* output, std::size_t frame_count,
                 std::size_t input_channels, std::size_t output_channels,
                 std::uint32_t sample_rate) noexcept;
    void set_tone_enabled(bool enabled) noexcept;
    void set_monitor_enabled(bool enabled) noexcept;
    void request_loopback_click() noexcept;
    [[nodiscard]] bool set_reference_track(std::span<const core::Note> notes) noexcept;
    void start_count_in(std::uint32_t sample_rate_hz) noexcept;
    void pause_transport() noexcept;
    void resume_transport(double rewind_seconds, std::uint32_t sample_rate_hz) noexcept;
    void stop_transport() noexcept;
    void set_reference_muted(bool muted) noexcept;
    void set_reference_volume(float volume) noexcept;

    [[nodiscard]] float peak() const noexcept;
    [[nodiscard]] float rms() const noexcept;
    [[nodiscard]] std::uint64_t frame_count() const noexcept;
    [[nodiscard]] std::size_t capture_overflows() const noexcept;
    [[nodiscard]] double loopback_latency_ms(std::uint32_t sample_rate_hz) const noexcept;
    [[nodiscard]] double loopback_spread_ms(std::uint32_t sample_rate_hz) const noexcept;
    [[nodiscard]] bool loopback_timed_out() const noexcept;
    [[nodiscard]] TransportState transport_state() const noexcept;
    [[nodiscard]] bool transport_was_started() const noexcept;
    [[nodiscard]] double transport_position_seconds(std::uint32_t sample_rate_hz) const noexcept;
    [[nodiscard]] double transport_anchor_seconds(std::uint32_t sample_rate_hz) const noexcept;
    [[nodiscard]] bool reference_muted() const noexcept;
    [[nodiscard]] float reference_volume() const noexcept;

private:
    struct SynthNote {
        double start_seconds{};
        double end_seconds{};
        float frequency_hz{};
    };

    core::SpscRingBuffer<CaptureSample, 65'536>& capture_buffer_;
    std::atomic<float> peak_{};
    std::atomic<float> rms_{};
    std::atomic<std::uint64_t> frame_count_{};
    std::atomic<bool> tone_enabled_{};
    std::atomic<bool> monitor_enabled_{};
    std::atomic<bool> reference_muted_{};
    std::atomic<float> reference_volume_{0.18F};
    std::atomic<TransportState> transport_state_{TransportState::stopped};
    std::atomic<bool> transport_was_started_{};
    std::atomic<std::uint64_t> transport_position_frames_{};
    std::atomic<std::uint64_t> transport_anchor_frame_{};
    std::atomic<std::uint32_t> count_in_sample_rate_{48'000};
    std::atomic<std::uint32_t> active_reference_buffer_{};
    std::atomic<std::uint32_t> callback_readers_{};
    std::array<std::array<SynthNote, max_reference_notes>, 2> reference_buffers_{};
    std::array<std::size_t, 2> reference_note_counts_{};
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
    std::uint64_t count_in_elapsed_frames_{};
    bool count_in_click_active_{};
    float count_in_click_phase_{};
    std::uint32_t synth_buffer_index_{};
    std::size_t synth_note_index_{};
    float reference_phase_{};
};

} // namespace karaoke::audio