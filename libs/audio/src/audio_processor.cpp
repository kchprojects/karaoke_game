#include "karaoke/audio/audio_processor.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <cstdint>
#include <thread>

namespace karaoke::audio {

AudioCallbackProcessor::AudioCallbackProcessor(
    core::SpscRingBuffer<CaptureSample, 65'536>& capture_buffer) noexcept
    : capture_buffer_(capture_buffer) {}

void AudioCallbackProcessor::process(const float* input, float* output,
                                     const std::size_t frame_count,
                                     const std::size_t input_channels,
                                     const std::size_t output_channels,
                                     const std::uint32_t sample_rate) noexcept {
    callback_readers_.fetch_add(1, std::memory_order_acquire);
    double sum_squares = 0.0;
    float max_peak = 0.0F;
    const bool tone = tone_enabled_.load(std::memory_order_relaxed);
    const bool monitor = monitor_enabled_.load(std::memory_order_relaxed);
    if (click_pending_.exchange(false, std::memory_order_acq_rel)) {
        loopback_measurement_active_ = true;
        loopback_clicks_remaining_ = static_cast<std::uint8_t>(loopback_samples_.size());
        loopback_sample_count_.store(0, std::memory_order_relaxed);
        loopback_delay_remaining_ = 0;
        click_frames_remaining_ = 0;
        loopback_armed_ = false;
        loopback_frames_.store(-1, std::memory_order_relaxed);
        loopback_spread_frames_.store(0, std::memory_order_relaxed);
        loopback_timed_out_.store(false, std::memory_order_relaxed);
    }
    const std::uint64_t callback_start_frame = frame_count_.load(std::memory_order_relaxed);
    const float increment = 2.0F * std::numbers::pi_v<float> * 440.0F /
                            static_cast<float>(std::max(sample_rate, 1U));
    const auto active_buffer = active_reference_buffer_.load(std::memory_order_acquire);
    if (active_buffer != synth_buffer_index_) {
        synth_buffer_index_ = active_buffer;
        synth_note_index_ = 0;
        reference_phase_ = 0.0F;
    }
    auto transport = transport_state_.load(std::memory_order_acquire);
    auto previous_transport = transport;
    auto song_frame = transport_position_frames_.load(std::memory_order_relaxed);
    const auto count_in_rate = std::max(count_in_sample_rate_.load(std::memory_order_relaxed), 1U);
    const auto count_in_total_frames = static_cast<std::uint64_t>(count_in_rate) * 3U;

    for (std::size_t frame = 0; frame < frame_count; ++frame) {
        transport = transport_state_.load(std::memory_order_relaxed);
        if (transport == TransportState::playing && previous_transport != TransportState::playing) {
            song_frame = transport_position_frames_.load(std::memory_order_relaxed);
        }
        if (transport == TransportState::count_in) {
            if (count_in_elapsed_frames_ < count_in_total_frames &&
                count_in_elapsed_frames_ % count_in_rate == 0U) {
                click_frames_remaining_ = std::max(sample_rate / 30U, 1U);
                count_in_click_active_ = true;
                count_in_click_phase_ = 0.0F;
            }
            ++count_in_elapsed_frames_;
            if (count_in_elapsed_frames_ >= count_in_total_frames) {
                song_frame = 0;
                transport_position_frames_.store(0, std::memory_order_relaxed);
                transport_anchor_frame_.store(callback_start_frame +
                    static_cast<std::uint64_t>(frame) + 1U, std::memory_order_relaxed);
                transport_state_.store(TransportState::playing, std::memory_order_release);
                transport = TransportState::count_in;
            }
        }
        if (loopback_measurement_active_ && !loopback_armed_ && click_frames_remaining_ == 0U) {
            if (loopback_delay_remaining_ > 0U) {
                --loopback_delay_remaining_;
            } else {
                click_frames_remaining_ = std::max(sample_rate / 200U, 1U);
                click_start_frame_ = callback_start_frame + static_cast<std::uint64_t>(frame);
                loopback_elapsed_frames_ = 0;
                loopback_armed_ = true;
            }
        }
        float mono_input = 0.0F;
        if (input != nullptr && input_channels > 0) {
            for (std::size_t channel = 0; channel < input_channels; ++channel) {
                mono_input += input[frame * input_channels + channel];
            }
            mono_input /= static_cast<float>(input_channels);
        }
        static_cast<void>(capture_buffer_.try_push(CaptureSample{
            mono_input, callback_start_frame + static_cast<std::uint64_t>(frame)}));
        if (loopback_armed_) {
            ++loopback_elapsed_frames_;
            const auto minimum_delay = static_cast<std::uint64_t>(sample_rate / 100U);
            if (loopback_elapsed_frames_ >= minimum_delay && std::abs(mono_input) >= 0.15F) {
                const auto measured_frames = static_cast<std::int64_t>(
                    callback_start_frame + static_cast<std::uint64_t>(frame) - click_start_frame_);
                const auto sample_index = static_cast<std::size_t>(
                    loopback_samples_.size() - loopback_clicks_remaining_);
                loopback_samples_[sample_index] = measured_frames;
                loopback_armed_ = false;
                --loopback_clicks_remaining_;
                loopback_sample_count_.store(
                    static_cast<std::uint8_t>(sample_index + 1), std::memory_order_release);
                if (loopback_clicks_remaining_ == 0U) {
                    auto sorted_samples = loopback_samples_;
                    std::sort(sorted_samples.begin(), sorted_samples.end());
                    loopback_frames_.store(sorted_samples[sorted_samples.size() / 2],
                                           std::memory_order_release);
                    loopback_spread_frames_.store(sorted_samples.back() - sorted_samples.front(),
                                                  std::memory_order_release);
                    loopback_measurement_active_ = false;
                } else {
                    loopback_delay_remaining_ = static_cast<std::uint64_t>(sample_rate / 4U);
                }
            } else if (loopback_elapsed_frames_ >= static_cast<std::uint64_t>(sample_rate) * 2U) {
                loopback_timed_out_.store(true, std::memory_order_relaxed);
                loopback_armed_ = false;
                loopback_measurement_active_ = false;
            }
        }
        max_peak = std::max(max_peak, std::abs(mono_input));
        sum_squares += static_cast<double>(mono_input) * static_cast<double>(mono_input);

        float sample = 0.0F;
        if (tone) {
            sample += 0.2F * std::sin(tone_phase_);
            tone_phase_ += increment;
            if (tone_phase_ >= 2.0F * std::numbers::pi_v<float>) {
                tone_phase_ -= 2.0F * std::numbers::pi_v<float>;
            }
        }
        if (monitor) {
            sample += mono_input;
        }
        if (transport == TransportState::playing && !reference_muted_.load(std::memory_order_relaxed)) {
            const double song_seconds = static_cast<double>(song_frame) /
                                        static_cast<double>(std::max(sample_rate, 1U));
            const auto note_count = reference_note_counts_[synth_buffer_index_];
            while (synth_note_index_ < note_count &&
                   song_seconds >= reference_buffers_[synth_buffer_index_][synth_note_index_].end_seconds) {
                ++synth_note_index_;
                reference_phase_ = 0.0F;
            }
            if (synth_note_index_ < note_count) {
                const auto& note = reference_buffers_[synth_buffer_index_][synth_note_index_];
                if (song_seconds >= note.start_seconds && song_seconds < note.end_seconds) {
                    const float synth_increment = 2.0F * std::numbers::pi_v<float> * note.frequency_hz /
                                                  static_cast<float>(std::max(sample_rate, 1U));
                    sample += reference_volume_.load(std::memory_order_relaxed) *
                              std::sin(reference_phase_);
                    reference_phase_ += synth_increment;
                    if (reference_phase_ >= 2.0F * std::numbers::pi_v<float>) {
                        reference_phase_ -= 2.0F * std::numbers::pi_v<float>;
                    }
                }
            }
        }
        if (click_frames_remaining_ > 0U) {
            if (count_in_click_active_) {
                const float progress = static_cast<float>(click_frames_remaining_) /
                                       static_cast<float>(std::max(sample_rate / 30U, 1U));
                sample += 0.55F * progress * std::sin(count_in_click_phase_);
                count_in_click_phase_ += 2.0F * std::numbers::pi_v<float> * 1'600.0F /
                                         static_cast<float>(std::max(sample_rate, 1U));
                if (count_in_click_phase_ >= 2.0F * std::numbers::pi_v<float>) {
                    count_in_click_phase_ -= 2.0F * std::numbers::pi_v<float>;
                }
            } else {
                sample += 0.8F;
            }
            --click_frames_remaining_;
            if (click_frames_remaining_ == 0U) {
                count_in_click_active_ = false;
            }
        }
        sample = std::clamp(sample, -1.0F, 1.0F);
        if (output != nullptr) {
            for (std::size_t channel = 0; channel < output_channels; ++channel) {
                output[frame * output_channels + channel] = sample;
            }
        }
        if (transport == TransportState::playing) {
            ++song_frame;
        }
        previous_transport = transport;
    }

    const float rms_value = frame_count > 0
        ? static_cast<float>(std::sqrt(sum_squares / static_cast<double>(frame_count)))
        : 0.0F;
    peak_.store(max_peak, std::memory_order_relaxed);
    rms_.store(rms_value, std::memory_order_relaxed);
    frame_count_.fetch_add(static_cast<std::uint64_t>(frame_count), std::memory_order_relaxed);
    const auto final_transport = transport_state_.load(std::memory_order_relaxed);
    if (final_transport == TransportState::playing || final_transport == TransportState::paused) {
        transport_position_frames_.store(song_frame, std::memory_order_relaxed);
    }
    callback_readers_.fetch_sub(1, std::memory_order_release);
}

void AudioCallbackProcessor::set_tone_enabled(const bool enabled) noexcept {
    tone_enabled_.store(enabled, std::memory_order_relaxed);
}

void AudioCallbackProcessor::set_monitor_enabled(const bool enabled) noexcept {
    monitor_enabled_.store(enabled, std::memory_order_relaxed);
}

void AudioCallbackProcessor::request_loopback_click() noexcept {
    click_pending_.store(true, std::memory_order_release);
}

bool AudioCallbackProcessor::set_reference_track(const std::span<const core::Note> notes) noexcept {
    if (transport_state_.load(std::memory_order_acquire) != TransportState::stopped ||
        notes.size() > max_reference_notes) {
        return false;
    }
    while (callback_readers_.load(std::memory_order_acquire) != 0U) {
        std::this_thread::yield();
    }
    if (transport_state_.load(std::memory_order_acquire) != TransportState::stopped) {
        return false;
    }
    const auto current = active_reference_buffer_.load(std::memory_order_relaxed);
    const auto target = 1U - current;
    double previous_end = 0.0;
    for (std::size_t index = 0; index < notes.size(); ++index) {
        const auto& note = notes[index];
        if (note.start_seconds < previous_end || note.start_seconds < 0.0 ||
            note.duration_seconds <= 0.0 || !std::isfinite(note.start_seconds) ||
            !std::isfinite(note.duration_seconds) || !std::isfinite(note.pitch.midi())) {
            return false;
        }
        previous_end = note.end_seconds();
        reference_buffers_[target][index] = SynthNote{note.start_seconds, note.end_seconds(), note.pitch.hz()};
    }
    reference_note_counts_[target] = notes.size();
    active_reference_buffer_.store(target, std::memory_order_release);
    return true;
}

void AudioCallbackProcessor::start_count_in(const std::uint32_t sample_rate_hz) noexcept {
    if (transport_state_.load(std::memory_order_acquire) != TransportState::stopped) {
        return;
    }
    count_in_sample_rate_.store(std::max(sample_rate_hz, 1U), std::memory_order_relaxed);
    count_in_elapsed_frames_ = 0;
    transport_position_frames_.store(0, std::memory_order_relaxed);
    transport_was_started_.store(true, std::memory_order_relaxed);
    transport_state_.store(TransportState::count_in, std::memory_order_release);
}

void AudioCallbackProcessor::pause_transport() noexcept {
    auto expected = TransportState::playing;
    static_cast<void>(transport_state_.compare_exchange_strong(
        expected, TransportState::paused, std::memory_order_acq_rel));
}

void AudioCallbackProcessor::resume_transport(const double rewind_seconds,
                                              const std::uint32_t sample_rate_hz) noexcept {
    if (transport_state_.load(std::memory_order_acquire) != TransportState::paused) {
        return;
    }
    const auto rewind_frames = static_cast<std::uint64_t>(
        std::max(rewind_seconds, 0.0) * static_cast<double>(std::max(sample_rate_hz, 1U)));
    auto position = transport_position_frames_.load(std::memory_order_relaxed);
    position = position > rewind_frames ? position - rewind_frames : 0U;
    transport_position_frames_.store(position, std::memory_order_relaxed);
    const auto capture_frame = frame_count_.load(std::memory_order_relaxed);
    transport_anchor_frame_.store(capture_frame > position ? capture_frame - position : 0U,
                                  std::memory_order_relaxed);
    transport_state_.store(TransportState::playing, std::memory_order_release);
}

void AudioCallbackProcessor::stop_transport() noexcept {
    transport_state_.store(TransportState::stopped, std::memory_order_release);
    transport_position_frames_.store(0, std::memory_order_relaxed);
}

void AudioCallbackProcessor::set_reference_muted(const bool muted) noexcept {
    reference_muted_.store(muted, std::memory_order_relaxed);
}

void AudioCallbackProcessor::set_reference_volume(const float volume) noexcept {
    reference_volume_.store(std::clamp(volume, 0.0F, 1.0F), std::memory_order_relaxed);
}

float AudioCallbackProcessor::peak() const noexcept { return peak_.load(std::memory_order_relaxed); }
float AudioCallbackProcessor::rms() const noexcept { return rms_.load(std::memory_order_relaxed); }
std::uint64_t AudioCallbackProcessor::frame_count() const noexcept {
    return frame_count_.load(std::memory_order_relaxed);
}
std::size_t AudioCallbackProcessor::capture_overflows() const noexcept {
    return capture_buffer_.overflow_count();
}
double AudioCallbackProcessor::loopback_latency_ms(const std::uint32_t sample_rate_hz) const noexcept {
    const auto frames = loopback_frames_.load(std::memory_order_relaxed);
    return frames < 0 || sample_rate_hz == 0U
        ? -1.0
        : static_cast<double>(frames) * 1000.0 / static_cast<double>(sample_rate_hz);
}
double AudioCallbackProcessor::loopback_spread_ms(const std::uint32_t sample_rate_hz) const noexcept {
    if (sample_rate_hz == 0U || loopback_sample_count_.load(std::memory_order_acquire) == 0U) {
        return -1.0;
    }
    return static_cast<double>(loopback_spread_frames_.load(std::memory_order_acquire)) * 1000.0 /
           static_cast<double>(sample_rate_hz);
}
bool AudioCallbackProcessor::loopback_timed_out() const noexcept {
    return loopback_timed_out_.load(std::memory_order_relaxed);
}
TransportState AudioCallbackProcessor::transport_state() const noexcept {
    return transport_state_.load(std::memory_order_acquire);
}
bool AudioCallbackProcessor::transport_was_started() const noexcept {
    return transport_was_started_.load(std::memory_order_relaxed);
}
double AudioCallbackProcessor::transport_position_seconds(const std::uint32_t sample_rate_hz) const noexcept {
    return static_cast<double>(transport_position_frames_.load(std::memory_order_relaxed)) /
           static_cast<double>(std::max(sample_rate_hz, 1U));
}
double AudioCallbackProcessor::transport_anchor_seconds(const std::uint32_t sample_rate_hz) const noexcept {
    return static_cast<double>(transport_anchor_frame_.load(std::memory_order_relaxed)) /
           static_cast<double>(std::max(sample_rate_hz, 1U));
}
bool AudioCallbackProcessor::reference_muted() const noexcept {
    return reference_muted_.load(std::memory_order_relaxed);
}
float AudioCallbackProcessor::reference_volume() const noexcept {
    return reference_volume_.load(std::memory_order_relaxed);
}

} // namespace karaoke::audio