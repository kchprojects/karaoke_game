#include "karaoke/core/pitch_detector.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace karaoke::core {

YinDetector::YinDetector(YinConfig config, const std::size_t window_size)
    : config_(config), window_size_(window_size),
      minimum_tau_(static_cast<std::size_t>(std::floor(config.sample_rate_hz / config.maximum_hz))),
      maximum_tau_(static_cast<std::size_t>(std::ceil(config.sample_rate_hz / config.minimum_hz))),
      difference_(maximum_tau_ + 1),
      cumulative_mean_normalized_difference_(maximum_tau_ + 1) {
    if (window_size_ < 16 || config_.sample_rate_hz <= 0.0F || config_.minimum_hz <= 0.0F ||
        config_.maximum_hz <= config_.minimum_hz || config_.threshold <= 0.0F ||
        config_.threshold >= 1.0F || maximum_tau_ + 2 >= window_size_) {
        throw std::invalid_argument("Invalid YIN detector configuration");
    }
    minimum_tau_ = std::max<std::size_t>(minimum_tau_, 2);
}

PitchFrame YinDetector::detect(const std::span<const float> samples,
                               const double timestamp_seconds) noexcept {
    if (samples.size() < window_size_) {
        return PitchFrame::unvoiced(timestamp_seconds);
    }

    double energy = 0.0;
    for (std::size_t index = 0; index < window_size_; ++index) {
        const double sample = static_cast<double>(samples[index]);
        energy += sample * sample;
    }
    const double rms = std::sqrt(energy / static_cast<double>(window_size_));
    if (!std::isfinite(rms) || rms < static_cast<double>(config_.silence_rms)) {
        return PitchFrame::unvoiced(timestamp_seconds);
    }

    for (std::size_t tau = 0; tau <= maximum_tau_; ++tau) {
        difference_[tau] = 0.0F;
    }
    for (std::size_t tau = 1; tau <= maximum_tau_; ++tau) {
        double sum = 0.0;
        const std::size_t limit = window_size_ - tau;
        for (std::size_t index = 0; index < limit; ++index) {
            const double delta = static_cast<double>(samples[index]) -
                                 static_cast<double>(samples[index + tau]);
            sum += delta * delta;
        }
        difference_[tau] = static_cast<float>(sum);
    }

    cumulative_mean_normalized_difference_[0] = 1.0F;
    double running_sum = 0.0;
    for (std::size_t tau = 1; tau <= maximum_tau_; ++tau) {
        running_sum += static_cast<double>(difference_[tau]);
        cumulative_mean_normalized_difference_[tau] = running_sum > 0.0
            ? static_cast<float>(static_cast<double>(difference_[tau]) * static_cast<double>(tau) /
                                 running_sum)
            : 1.0F;
    }

    std::size_t selected_tau = 0;
    for (std::size_t tau = minimum_tau_; tau <= maximum_tau_; ++tau) {
        if (cumulative_mean_normalized_difference_[tau] < config_.threshold) {
            selected_tau = tau;
            while (selected_tau < maximum_tau_ &&
                   cumulative_mean_normalized_difference_[selected_tau + 1] <
                       cumulative_mean_normalized_difference_[selected_tau]) {
                ++selected_tau;
            }
            break;
        }
    }
    if (selected_tau == 0) {
        return PitchFrame::unvoiced(timestamp_seconds);
    }

    float refined_tau = static_cast<float>(selected_tau);
    if (selected_tau > 1 && selected_tau < maximum_tau_) {
        const float left = cumulative_mean_normalized_difference_[selected_tau - 1];
        const float center = cumulative_mean_normalized_difference_[selected_tau];
        const float right = cumulative_mean_normalized_difference_[selected_tau + 1];
        const float denominator = left - 2.0F * center + right;
        if (std::abs(denominator) > 1.0e-8F) {
            refined_tau += 0.5F * (left - right) / denominator;
        }
    }

    const float frequency = config_.sample_rate_hz / refined_tau;
    const float confidence = std::clamp(
        1.0F - cumulative_mean_normalized_difference_[selected_tau], 0.0F, 1.0F);
    const auto pitch = Pitch::from_hz(frequency);
    if (!pitch || frequency < config_.minimum_hz || frequency > config_.maximum_hz) {
        return PitchFrame::unvoiced(timestamp_seconds);
    }
    return PitchFrame{timestamp_seconds, pitch, confidence};
}

} // namespace karaoke::core