#pragma once

#include "karaoke/core/pitch.hpp"
#include "karaoke/core/reference_track.hpp"

#include <optional>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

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

enum class ScoringTransportState { stopped, count_in, playing, paused };

struct ReferenceNoteStatus {
    core::Note note{0.0, 0.0, core::Pitch{0.0F}};
    float in_tune_fraction{};
    bool finished{};
    float score_percent{};
};

struct MidiPartOption {
    std::string title;
    std::size_t index{};
};

class IScoringViewModel {
public:
    virtual ~IScoringViewModel() = default;
    [[nodiscard]] virtual std::string_view reference_title() const noexcept = 0;
    [[nodiscard]] virtual std::span<const MidiPartOption> midi_parts() const noexcept = 0;
    [[nodiscard]] virtual std::size_t selected_midi_part() const noexcept = 0;
    [[nodiscard]] virtual std::span<const ReferenceNoteStatus> reference_note_status() const noexcept = 0;
    [[nodiscard]] virtual std::span<const core::PitchFrame> compensated_pitch_history() const noexcept = 0;
    [[nodiscard]] virtual double song_position_seconds() const noexcept = 0;
    [[nodiscard]] virtual double live_score_percent() const noexcept = 0;
    [[nodiscard]] virtual ScoringTransportState transport_state() const noexcept = 0;
    [[nodiscard]] virtual bool reference_muted() const noexcept = 0;
    [[nodiscard]] virtual float reference_volume() const noexcept = 0;
    [[nodiscard]] virtual float tolerance_cents() const noexcept = 0;
    [[nodiscard]] virtual float manual_latency_offset_ms() const noexcept = 0;
    [[nodiscard]] virtual float automatic_latency_ms() const noexcept = 0;
    [[nodiscard]] virtual std::string_view scoring_status() const noexcept = 0;
};

class IScoringCommands {
public:
    virtual ~IScoringCommands() = default;
    virtual void select_builtin_reference(std::size_t index) = 0;
    virtual void load_midi_reference(std::string path) = 0;
    virtual void select_midi_part(std::size_t index) = 0;
    virtual void start_scoring() = 0;
    virtual void pause_scoring() = 0;
    virtual void resume_scoring() = 0;
    virtual void stop_scoring() = 0;
    virtual void set_reference_muted(bool muted) = 0;
    virtual void set_reference_volume(float volume) = 0;
    virtual void set_tolerance_cents(float tolerance) = 0;
    virtual void set_manual_latency_offset_ms(float offset) = 0;
};

} // namespace karaoke::ui_widgets