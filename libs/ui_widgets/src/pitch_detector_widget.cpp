#include "karaoke/ui_widgets/audio_widgets.hpp"

#include <imgui.h>

#include <array>
#include <cstdio>

namespace karaoke::ui_widgets {
namespace {

constexpr std::array<int, 4> window_sizes{768, 1024, 1536, 2048};
constexpr std::array<int, 4> hop_sizes{120, 240, 480, 960};

} // namespace

PitchDetectorWidget::PitchDetectorWidget(IAudioStatusViewModel& model, IAudioCommands& commands,
                                         CommandQueue& queue) noexcept
    : model_(model), commands_(commands), queue_(queue) {}

void PitchDetectorWidget::draw() {
    if (!initialized_) {
        draft_ = model_.pitch_detector_settings();
        initialized_ = true;
    }

    std::array<char, 64> window_label{};
    std::snprintf(window_label.data(), window_label.size(), "%d samples (%.1f ms)",
                  draft_.window_samples, static_cast<float>(draft_.window_samples) / 48.0F);
    if (ImGui::BeginCombo("Analysis window", window_label.data())) {
        for (const int samples : window_sizes) {
            const bool selected = samples == draft_.window_samples;
            std::array<char, 64> label{};
            std::snprintf(label.data(), label.size(), "%d samples (%.1f ms)", samples,
                          static_cast<float>(samples) / 48.0F);
            if (ImGui::Selectable(label.data(), selected)) {
                draft_.window_samples = samples;
            }
            if (selected) {
                ImGui::SetItemDefaultFocus();
            }
        }
        ImGui::EndCombo();
    }

    int hop_index = 2;
    for (std::size_t index = 0; index < hop_sizes.size(); ++index) {
        if (hop_sizes[index] == draft_.hop_samples) {
            hop_index = static_cast<int>(index);
            break;
        }
    }
    constexpr std::array<const char*, 4> hop_labels{
        "120 samples (2.5 ms)", "240 samples (5 ms)",
        "480 samples (10 ms)", "960 samples (20 ms)"};
    if (ImGui::Combo("Update hop", &hop_index, hop_labels.data(),
                     static_cast<int>(hop_labels.size()))) {
        draft_.hop_samples = hop_sizes[static_cast<std::size_t>(hop_index)];
    }

    ImGui::SliderFloat("YIN sensitivity", &draft_.yin_threshold, 0.08F, 0.35F, "%.2f");
    ImGui::SetItemTooltip("Higher values accept weaker/noisier periodic signals, but can create false notes.");
    ImGui::SliderFloat("Silence gate (RMS)", &draft_.silence_rms, 0.0005F, 0.02F,
                       "%.4f", ImGuiSliderFlags_Logarithmic);
    ImGui::SetItemTooltip("Lower values detect quieter singing but may also detect room noise.");

    const auto applied = model_.pitch_detector_settings();
    const bool dirty = !(draft_ == applied);
    ImGui::BeginDisabled(!dirty);
    if (ImGui::Button("Apply settings")) {
        const auto settings = draft_;
        queue_.post([this, settings] { commands_.apply_pitch_detector_settings(settings); });
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::TextUnformatted(dirty ? "Changes apply after a brief audio restart." : "Settings applied");
    ImGui::TextWrapped("Shorter windows respond faster but make low pitches less reliable; smaller hops update more often and use more CPU.");
}

} // namespace karaoke::ui_widgets
