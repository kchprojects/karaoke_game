#pragma once

#include "karaoke/ui_widgets/view_models.hpp"
#include "karaoke/ui_widgets/widget.hpp"

namespace karaoke::ui_widgets {

class PitchLaneWidget final : public IWidget {
public:
    PitchLaneWidget(const IAudioStatusViewModel& model, const IScoringViewModel& scoring) noexcept;
    [[nodiscard]] std::string_view name() const noexcept override { return "Pitch Lane"; }
    void draw() override;

private:
    const IAudioStatusViewModel& model_;
    const IScoringViewModel& scoring_;
    bool future_vertical_{};
    bool octave_folded_{true};
    int range_low_octave_{1};
    int range_high_octave_{6};
    float now_position_{0.25F};
    float confidence_threshold_{0.45F};
    float visible_seconds_{8.0F};
};

} // namespace karaoke::ui_widgets