#pragma once

#include "karaoke/core/pitch.hpp"

#include <optional>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>

namespace karaoke::ui_widgets {

struct AudioDeviceOption {
    std::string name;
    bool is_default{};
};

struct AudioMetrics {
    float peak{};
    float rms{};
    std::uint64_t frame_count{};
    std::uint32_t sample_rate_hz{48'000};
    std::uint32_t input_period_frames{};
    std::uint32_t output_period_frames{};
    std::size_t capture_overflows{};
    bool running{};
    bool disconnected{};
    double computed_latency_ms{};
    double loopback_latency_ms{-1.0};
    double loopback_spread_ms{-1.0};
    bool loopback_timed_out{};
    std::string backend;
    std::string error;
};

struct PitchDetectorSettings {
    int window_samples{1024};
    int hop_samples{480};
    float yin_threshold{0.15F};
    float silence_rms{0.003F};

    [[nodiscard]] bool operator==(const PitchDetectorSettings&) const noexcept = default;
};

class IPitchViewModel {
public:
    virtual ~IPitchViewModel() = default;
    [[nodiscard]] virtual std::optional<core::PitchFrame> latest_pitch() const noexcept = 0;
};

class IAudioStatusViewModel {
public:
    virtual ~IAudioStatusViewModel() = default;
    [[nodiscard]] virtual std::string_view audio_status() const noexcept = 0;
    [[nodiscard]] virtual AudioMetrics audio_metrics() const = 0;
    [[nodiscard]] virtual std::span<const AudioDeviceOption> input_devices() const noexcept = 0;
    [[nodiscard]] virtual std::span<const AudioDeviceOption> output_devices() const noexcept = 0;
    [[nodiscard]] virtual std::size_t selected_input() const noexcept = 0;
    [[nodiscard]] virtual std::size_t selected_output() const noexcept = 0;
    [[nodiscard]] virtual bool tone_enabled() const noexcept = 0;
    [[nodiscard]] virtual bool monitor_enabled() const noexcept = 0;
    [[nodiscard]] virtual bool using_alsa_backend() const noexcept = 0;
    [[nodiscard]] virtual std::span<const core::PitchFrame> pitch_history() const noexcept = 0;
    [[nodiscard]] virtual std::string_view loopback_status() const noexcept = 0;
    [[nodiscard]] virtual PitchDetectorSettings pitch_detector_settings() const noexcept = 0;
};

class IAudioCommands {
public:
    virtual ~IAudioCommands() = default;
    virtual void select_input(std::size_t index) = 0;
    virtual void select_output(std::size_t index) = 0;
    virtual void start_audio() = 0;
    virtual void stop_audio() = 0;
    virtual void set_tone(bool enabled) = 0;
    virtual void set_monitor(bool enabled) = 0;
    virtual void set_alsa_backend(bool enabled) = 0;
    virtual void start_loopback_measurement() = 0;
    virtual void apply_pitch_detector_settings(PitchDetectorSettings settings) = 0;
};

} // namespace karaoke::ui_widgets