#pragma once

#include "karaoke/audio/audio_processor.hpp"
#include "karaoke/core/pitch.hpp"

#include <cstddef>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace karaoke::audio {

enum class AudioBackend { pulse_audio, alsa, null_backend };

struct AudioDeviceInfo {
    std::string name;
    bool is_default{};
};

struct AudioSnapshot {
    float peak{};
    float rms{};
    std::uint64_t frame_count{};
    std::uint32_t sample_rate_hz{48'000};
    std::uint32_t input_period_frames{};
    std::uint32_t output_period_frames{};
    std::size_t capture_overflows{};
    bool running{};
    bool disconnected{};
    double loopback_latency_ms{-1.0};
    double loopback_spread_ms{-1.0};
    bool loopback_timed_out{};
    std::string backend;
    std::string error;
};

class AudioEngine final : public core::IClock {
public:
    explicit AudioEngine(AudioCallbackProcessor& processor);
    ~AudioEngine() override;
    AudioEngine(const AudioEngine&) = delete;
    AudioEngine& operator=(const AudioEngine&) = delete;

    [[nodiscard]] std::vector<AudioDeviceInfo> input_devices(
        AudioBackend backend = AudioBackend::pulse_audio);
    [[nodiscard]] std::vector<AudioDeviceInfo> output_devices(
        AudioBackend backend = AudioBackend::pulse_audio);
    [[nodiscard]] bool start(std::size_t input_index = 0, std::size_t output_index = 0,
                             AudioBackend backend = AudioBackend::pulse_audio);
    void stop() noexcept;
    [[nodiscard]] bool set_reference_track(std::span<const core::Note> notes) noexcept;
    void start_transport() noexcept;
    void pause_transport() noexcept;
    void resume_transport(double rewind_seconds = 2.0) noexcept;
    void stop_transport() noexcept;
    [[nodiscard]] TransportState transport_state() const noexcept;
    [[nodiscard]] double transport_anchor_seconds() const noexcept;
    void set_reference_muted(bool muted) noexcept;
    void set_reference_volume(float volume) noexcept;
    void set_latency_offset_seconds(double offset) noexcept;
    [[nodiscard]] double song_position_seconds() const noexcept override;
    [[nodiscard]] AudioSnapshot snapshot() const;
    [[nodiscard]] std::string last_error() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace karaoke::audio