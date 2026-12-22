#pragma once

#include "karaoke/core/pitch_detector.hpp"
#include "karaoke/ui_widgets/widget.hpp"

#include <array>

namespace karaoke::ui_widgets {

class SyntheticToneWidget final : public IWidget {
public:
    SyntheticToneWidget();
    [[nodiscard]] std::string_view name() const noexcept override { return "Synthetic Tone Demo"; }
    void draw() override;

private:
    float frequency_hz_{440.0F};
    std::array<float, 1024> samples_{};
    core::YinDetector detector_;
};

} // namespace karaoke::ui_widgets