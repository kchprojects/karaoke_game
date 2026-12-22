#include "karaoke/audio/audio_processor.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <cstdint>

namespace karaoke::audio {

AudioCallbackProcessor::AudioCallbackProcessor(
    core::SpscRingBuffer<float, 65'536>& capture_buffer) noexcept
    : capture_buffer_(capture_buffer) {}

void AudioCallbackProcessor::process(const float* input, float* output,
                                     const std::size_t frame_count,
                                     const std::size_t input_channels,
                                     const std::size_t output_channels,
                                     const std::uint32_t sample_rate) noexcept {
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

    for (std::size_t frame = 0; frame < frame_count; ++frame) {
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
        static_cast<void>(capture_buffer_.try_push(mono_input));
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
        if (click_frames_remaining_ > 0U) {
            sample += 0.8F;
            --click_frames_remaining_;
        }
        sample = std::clamp(sample, -1.0F, 1.0F);
        if (output != nullptr) {
            for (std::size_t channel = 0; channel < output_channels; ++channel) {
                output[frame * output_channels + channel] = sample;
            }
        }
    }

    const float rms_value = frame_count > 0
        ? static_cast<float>(std::sqrt(sum_squares / static_cast<double>(frame_count)))
        : 0.0F;
    peak_.store(max_peak, std::memory_order_relaxed);
    rms_.store(rms_value, std::memory_order_relaxed);
    frame_count_.fetch_add(static_cast<std::uint64_t>(frame_count), std::memory_order_relaxed);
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

} // namespace karaoke::audio