#pragma once

#include "karaoke/core/pitch.hpp"

#include <span>

namespace karaoke::core {

class IPitchDetector {
public:
    virtual ~IPitchDetector() = default;
    [[nodiscard]] virtual PitchFrame detect(std::span<const float> samples,
                                            double timestamp_seconds) noexcept = 0;
};

struct YinConfig {
    float sample_rate_hz{48'000.0F};
    float minimum_hz{70.0F};
    float maximum_hz{1'100.0F};
    float threshold{0.15F};
    float silence_rms{0.003F};
};

class YinDetector final : public IPitchDetector {
public:
    explicit YinDetector(YinConfig config = {}, std::size_t window_size = 1024);
    [[nodiscard]] PitchFrame detect(std::span<const float> samples,
                                    double timestamp_seconds) noexcept override;

private:
    YinConfig config_;
    std::size_t window_size_;
    std::size_t minimum_tau_;
    std::size_t maximum_tau_;
    std::vector<float> difference_;
    std::vector<float> cumulative_mean_normalized_difference_;
};

} // namespace karaoke::core