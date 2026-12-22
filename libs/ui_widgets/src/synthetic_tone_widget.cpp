#include "karaoke/ui_widgets/synthetic_tone_widget.hpp"

#include <imgui.h>

#include <cmath>
#include <numbers>

namespace karaoke::ui_widgets {

SyntheticToneWidget::SyntheticToneWidget() = default;

void SyntheticToneWidget::draw() {
    ImGui::TextUnformatted("YIN detector self-check (generated 48 kHz tone)");
    ImGui::SliderFloat("Frequency", &frequency_hz_, 70.0F, 1'100.0F, "%.1f Hz");
    for (std::size_t index = 0; index < samples_.size(); ++index) {
        const float time = static_cast<float>(index) / 48'000.0F;
        samples_[index] = 0.5F * std::sin(2.0F * std::numbers::pi_v<float> * frequency_hz_ * time);
    }
    const auto frame = detector_.detect(samples_, 0.0);
    if (frame.pitch) {
        const auto note_name = frame.pitch->note_name();
        ImGui::Text("Detected: %s  |  %.2f Hz  |  %+0.1f cents  |  confidence %.2f",
                    note_name.c_str(), frame.pitch->hz(), frame.pitch->cents(), frame.confidence);
    } else {
        ImGui::TextUnformatted("No pitch detected");
    }
}

} // namespace karaoke::ui_widgets