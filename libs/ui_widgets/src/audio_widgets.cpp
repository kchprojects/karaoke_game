#include "karaoke/ui_widgets/audio_widgets.hpp"

#include <imgui.h>
#include <implot.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <string>

namespace karaoke::ui_widgets {
namespace {

bool draw_device_combo(const char* label, const std::span<const AudioDeviceOption> devices,
                       const std::size_t selected, const bool input,
                       IAudioCommands& commands, CommandQueue& queue) {
    std::string preview = devices.empty() ? "No devices" : devices.front().name;
    if (selected < devices.size()) {
        preview = devices[selected].name;
    }
    bool changed = false;
    if (ImGui::BeginCombo(label, preview.c_str())) {
        for (std::size_t index = 0; index < devices.size(); ++index) {
            const bool is_selected = index == selected;
            if (ImGui::Selectable(devices[index].name.c_str(), is_selected)) {
                changed = true;
                if (input) {
                    queue.post([&commands, index] { commands.select_input(index); });
                } else {
                    queue.post([&commands, index] { commands.select_output(index); });
                }
            }
            if (is_selected) {
                ImGui::SetItemDefaultFocus();
            }
        }
        ImGui::EndCombo();
    }
    return changed;
}

} // namespace

AudioDeviceWidget::AudioDeviceWidget(IAudioStatusViewModel& model, IAudioCommands& commands,
                                     CommandQueue& queue) noexcept
    : model_(model), commands_(commands), queue_(queue) {}

void AudioDeviceWidget::draw() {
    static_cast<void>(draw_device_combo("Microphone input", model_.input_devices(),
                                        model_.selected_input(), true, commands_, queue_));
    static_cast<void>(draw_device_combo("Headphone output", model_.output_devices(),
                                        model_.selected_output(), false, commands_, queue_));

    const auto metrics = model_.audio_metrics();
    if (metrics.running) {
        if (ImGui::Button("Stop audio")) {
            queue_.post([this] { commands_.stop_audio(); });
        }
    } else if (ImGui::Button("Start audio")) {
        queue_.post([this] { commands_.start_audio(); });
    }
    ImGui::SameLine();
    bool tone_enabled = model_.tone_enabled();
    if (ImGui::Checkbox("Test tone", &tone_enabled)) {
        queue_.post([this, tone_enabled] { commands_.set_tone(tone_enabled); });
    }
    bool monitor_enabled = model_.monitor_enabled();
    if (ImGui::Checkbox("Mic monitor", &monitor_enabled)) {
        queue_.post([this, monitor_enabled] { commands_.set_monitor(monitor_enabled); });
    }
    bool use_alsa = model_.using_alsa_backend();
    if (ImGui::Checkbox("Use ALSA (default: PulseAudio/PipeWire)", &use_alsa)) {
        queue_.post([this, use_alsa] { commands_.set_alsa_backend(use_alsa); });
    }
    ImGui::TextWrapped("Bluetooth headphone monitoring is audibly delayed; use a wired, USB, or laptop mic.");
    ImGui::Text("Status: %.*s", static_cast<int>(model_.audio_status().size()),
                model_.audio_status().data());
    if (!metrics.error.empty()) {
        ImGui::TextWrapped("Audio error: %s", metrics.error.c_str());
    }
}

LevelMeterWidget::LevelMeterWidget(const IAudioStatusViewModel& model) noexcept : model_(model) {}

void LevelMeterWidget::draw() {
    const auto metrics = model_.audio_metrics();
    ImGui::Text("Peak: %.3f    RMS: %.3f", metrics.peak, metrics.rms);
    const float level = std::clamp(metrics.rms * 3.0F, 0.0F, 1.0F);
    ImGui::ProgressBar(level, ImVec2(-1.0F, 0.0F), "Input RMS");
}

RawPitchTraceWidget::RawPitchTraceWidget(const IAudioStatusViewModel& model) noexcept : model_(model) {}

void RawPitchTraceWidget::draw() {
    const auto frames = model_.pitch_history();
    if (!ImPlot::BeginPlot("Detected MIDI pitch", ImVec2(-1.0F, 220.0F))) {
        return;
    }
    ImPlot::SetupAxes("time (s)", "MIDI");
    ImPlot::SetupAxisLimits(ImAxis_Y1, 24.0, 96.0, ImGuiCond_Always);
    std::array<double, 256> times{};
    std::array<double, 256> midi{};
    const std::size_t count = std::min(frames.size(), times.size());
    const std::size_t first = frames.size() - count;
    for (std::size_t index = 0; index < count; ++index) {
        const auto& frame = frames[first + index];
        times[index] = frame.t;
        midi[index] = frame.pitch
            ? static_cast<double>(frame.pitch->midi())
            : std::numeric_limits<double>::quiet_NaN();
    }
    if (count > 0) {
        ImPlot::PlotLine("Pitch", times.data(), midi.data(), static_cast<int>(count));
    }
    ImPlot::EndPlot();
}

LatencyWidget::LatencyWidget(IAudioStatusViewModel& model, IAudioCommands& commands,
                             CommandQueue& queue) noexcept
    : model_(model), commands_(commands), queue_(queue) {}

void LatencyWidget::draw() {
    const auto metrics = model_.audio_metrics();
    ImGui::Text("Backend: %s | Sample rate: %u Hz", metrics.backend.c_str(), metrics.sample_rate_hz);
    ImGui::Text("Input period: %u frames | Output period: %u frames",
                metrics.input_period_frames, metrics.output_period_frames);
    const auto detector_settings = model_.pitch_detector_settings();
    ImGui::Text("Analysis window: %d (%.2f ms) | Hop: %d (%.2f ms)",
                detector_settings.window_samples,
                static_cast<float>(detector_settings.window_samples) * 1000.0F /
                    static_cast<float>(metrics.sample_rate_hz),
                detector_settings.hop_samples,
                static_cast<float>(detector_settings.hop_samples) * 1000.0F /
                    static_cast<float>(metrics.sample_rate_hz));
    ImGui::Text("Capture overflows: %zu", metrics.capture_overflows);
    if (metrics.computed_latency_ms > 0.0) {
        ImGui::Text("Computed mic-to-screen estimate: %.2f ms", metrics.computed_latency_ms);
    } else {
        ImGui::TextUnformatted("Computed mic-to-screen estimate: start audio to measure");
    }
    if (ImGui::Button("Measure speaker-to-mic loopback")) {
        queue_.post([this] { commands_.start_loopback_measurement(); });
    }
    ImGui::SameLine();
    const auto status = model_.loopback_status();
    ImGui::TextUnformatted(status.data(), status.data() + status.size());
    if (metrics.loopback_latency_ms >= 0.0) {
        ImGui::Text("Loopback median: %.2f ms | spread: %.2f ms (5 clicks)",
                    metrics.loopback_latency_ms, metrics.loopback_spread_ms);
    } else if (metrics.loopback_timed_out) {
        ImGui::TextUnformatted("Click was not detected. Check the selected microphone and speakers.");
    }
}

} // namespace karaoke::ui_widgets