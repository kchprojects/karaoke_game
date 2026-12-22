#include "karaoke/audio/pitch_tracker.hpp"

#include <algorithm>
#include <stdexcept>
#include <utility>

namespace karaoke::audio {

PitchTracker::PitchTracker(core::SpscRingBuffer<float, 65'536>& input,
                           core::SpscRingBuffer<core::PitchFrame, 256>& output,
                           const float sample_rate_hz, const std::size_t window_size,
                           const std::size_t hop_size)
    : input_(input), output_(output), sample_rate_hz_(sample_rate_hz),
      window_size_(window_size), hop_size_(hop_size),
      detector_(core::YinConfig{sample_rate_hz}, window_size) {
    if (window_size_ > window_.size() || hop_size_ == 0 || sample_rate_hz_ <= 0.0F) {
        throw std::invalid_argument("Invalid pitch tracker configuration");
    }
}

PitchTracker::~PitchTracker() { stop(); }

void PitchTracker::start() {
    if (!worker_.joinable()) {
        worker_ = std::jthread([this](const std::stop_token token) { run(token); });
    }
}

void PitchTracker::stop() noexcept {
    if (worker_.joinable()) {
        worker_.request_stop();
        worker_.join();
    }
}

void PitchTracker::reconfigure(core::YinConfig detector_config, const std::size_t window_size,
                               const std::size_t hop_size) {
    stop();
    if (window_size > window_.size() || hop_size == 0 || detector_config.sample_rate_hz <= 0.0F) {
        throw std::invalid_argument("Invalid pitch tracker configuration");
    }
    core::YinDetector next_detector{detector_config, window_size};
    input_.clear();
    output_.clear();
    detector_ = std::move(next_detector);
    sample_rate_hz_ = detector_config.sample_rate_hz;
    window_size_ = window_size;
    hop_size_ = hop_size;
    samples_since_analysis_ = 0;
    filled_samples_ = 0;
    write_index_ = 0;
    window_.fill(0.0F);
    ordered_.fill(0.0F);
}

std::uint64_t PitchTracker::processed_frames() const noexcept {
    return processed_frames_.load(std::memory_order_relaxed);
}

void PitchTracker::run(const std::stop_token stop_token) noexcept {
    std::uint64_t capture_index = 0;
    while (!stop_token.stop_requested()) {
        float sample = 0.0F;
        if (!input_.try_pop(sample)) {
            std::this_thread::yield();
            continue;
        }
        window_[write_index_] = sample;
        write_index_ = (write_index_ + 1) % window_size_;
        filled_samples_ = std::min(filled_samples_ + 1, window_size_);
        ++capture_index;
        ++samples_since_analysis_;

        if (filled_samples_ == window_size_ && samples_since_analysis_ >= hop_size_) {
            for (std::size_t index = 0; index < window_size_; ++index) {
                ordered_[index] = window_[(write_index_ + index) % window_size_];
            }
            const double timestamp = static_cast<double>(capture_index) /
                                     static_cast<double>(sample_rate_hz_);
            const auto pitch_frame = detector_.detect(
                std::span<const float>{ordered_.data(), window_size_}, timestamp);
            static_cast<void>(output_.try_push(pitch_frame));
            processed_frames_.fetch_add(1, std::memory_order_relaxed);
            samples_since_analysis_ = 0;
        }
    }
}

} // namespace karaoke::audio