#include "karaoke/ui_widgets/scoring_widgets.hpp"

#include <imgui.h>

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <system_error>
#include <string>

namespace karaoke::ui_widgets {

ScoringTransportWidget::ScoringTransportWidget(IScoringViewModel& model,
                                               IScoringCommands& commands,
                                               CommandQueue& queue) noexcept
    : model_(model), commands_(commands), queue_(queue) {
    std::error_code error;
    if (const char* home = std::getenv("HOME")) {
        current_directory_ = std::filesystem::path{home};
        const auto downloads = current_directory_ / "Downloads";
        if (std::filesystem::is_directory(downloads, error) && !error) {
            current_directory_ = downloads;
        }
    } else {
        current_directory_ = std::filesystem::current_path(error);
        if (error) {
            current_directory_ = std::filesystem::path{"."};
        }
    }
    refresh_midi_directory();
}

void ScoringTransportWidget::refresh_midi_directory() {
    directory_entries_.clear();
    dialog_error_.clear();
    std::error_code error;
    std::filesystem::directory_iterator entry{current_directory_, error};
    if (error) {
        dialog_error_ = "Cannot open directory: " + error.message();
        return;
    }
    const std::filesystem::directory_iterator end;
    while (entry != end) {
        const auto candidate = *entry;
        std::error_code entry_error;
        const bool is_directory = candidate.is_directory(entry_error);
        const auto extension = candidate.path().extension().string();
        std::string lowercase_extension = extension;
        std::transform(lowercase_extension.begin(), lowercase_extension.end(),
                       lowercase_extension.begin(), [](const unsigned char character) {
                           return static_cast<char>(std::tolower(character));
                       });
        if (!entry_error && (is_directory || lowercase_extension == ".mid" ||
                             lowercase_extension == ".midi")) {
            directory_entries_.push_back(candidate);
        }
        entry.increment(error);
        if (error) {
            dialog_error_ = "Directory listing stopped: " + error.message();
            break;
        }
    }
    std::sort(directory_entries_.begin(), directory_entries_.end(), [](const auto& lhs, const auto& rhs) {
        std::error_code lhs_error;
        std::error_code rhs_error;
        const bool lhs_directory = lhs.is_directory(lhs_error);
        const bool rhs_directory = rhs.is_directory(rhs_error);
        if (lhs_directory != rhs_directory) {
            return lhs_directory;
        }
        return lhs.path().filename().string() < rhs.path().filename().string();
    });
}

void ScoringTransportWidget::draw_midi_file_dialog() {
    constexpr const char* popup_name = "Choose MIDI file";
    if (ImGui::BeginPopupModal(popup_name, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextWrapped("Select a MIDI file (.mid or .midi).");
        ImGui::TextWrapped("%s", current_directory_.string().c_str());
        if (ImGui::Button("Parent directory")) {
            const auto parent = current_directory_.parent_path();
            if (!parent.empty() && parent != current_directory_) {
                current_directory_ = parent;
                refresh_midi_directory();
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Refresh")) {
            refresh_midi_directory();
        }
        ImGui::BeginChild("MIDI file list", ImVec2(520.0F, 320.0F), true);
        for (const auto& entry : directory_entries_) {
            const auto path = entry.path();
            std::error_code error;
            const bool is_directory = entry.is_directory(error);
            std::string label = path.filename().string();
            if (is_directory) {
                label += "/";
            }
            const bool is_selected = !is_directory && path == selected_file_;
            if (ImGui::Selectable(label.c_str(), is_selected)) {
                if (is_directory) {
                    current_directory_ = path;
                    selected_file_.clear();
                    refresh_midi_directory();
                    break;
                }
                selected_file_ = path;
            }
        }
        ImGui::EndChild();
        if (!dialog_error_.empty()) {
            ImGui::TextWrapped("%s", dialog_error_.c_str());
        }
        if (!selected_file_.empty()) {
            ImGui::TextWrapped("Selected: %s", selected_file_.string().c_str());
        }
        const bool can_open = !selected_file_.empty() &&
                              selected_file_.parent_path() == current_directory_;
        if (!can_open) {
            ImGui::BeginDisabled();
        }
        if (ImGui::Button("Open") && can_open) {
            const auto path = selected_file_.string();
            queue_.post([this, path] { commands_.load_midi_reference(path); });
            ImGui::CloseCurrentPopup();
        }
        if (!can_open) {
            ImGui::EndDisabled();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel")) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}

void ScoringTransportWidget::draw() {
    constexpr const char* references[]{"C major scale", "Short melody"};
    if (ImGui::Combo("Built-in reference", &reference_index_, references, 2)) {
        const auto selected = static_cast<std::size_t>(reference_index_);
        queue_.post([this, selected] { commands_.select_builtin_reference(selected); });
    }
    if (ImGui::Button("Load MIDI file...")) {
        selected_file_.clear();
        refresh_midi_directory();
        ImGui::OpenPopup("Choose MIDI file");
    }
    draw_midi_file_dialog();
    const auto midi_parts = model_.midi_parts();
    if (!midi_parts.empty()) {
        const auto selected = model_.selected_midi_part();
        const std::string preview = selected < midi_parts.size()
            ? midi_parts[selected].title : std::string{"Choose MIDI part"};
        if (ImGui::BeginCombo("MIDI part", preview.c_str())) {
            for (const auto& part : midi_parts) {
                const bool is_selected = part.index == selected;
                if (ImGui::Selectable(part.title.c_str(), is_selected)) {
                    const auto index = part.index;
                    queue_.post([this, index] { commands_.select_midi_part(index); });
                }
                if (is_selected) {
                    ImGui::SetItemDefaultFocus();
                }
            }
            ImGui::EndCombo();
        }
    }
    ImGui::Text("Reference: %.*s", static_cast<int>(model_.reference_title().size()),
                model_.reference_title().data());

    const auto state = model_.transport_state();
    if (state == ScoringTransportState::stopped) {
        if (ImGui::Button("Start")) {
            queue_.post([this] { commands_.start_scoring(); });
        }
    } else {
        if (state == ScoringTransportState::playing && ImGui::Button("Pause")) {
            queue_.post([this] { commands_.pause_scoring(); });
        }
        if (state == ScoringTransportState::paused && ImGui::Button("Resume (2 s rewind)")) {
            queue_.post([this] { commands_.resume_scoring(); });
        }
        ImGui::SameLine();
        if (ImGui::Button("Stop")) {
            queue_.post([this] { commands_.stop_scoring(); });
        }
        ImGui::SameLine();
        if (ImGui::Button("Restart")) {
            queue_.post([this] { commands_.stop_scoring(); commands_.start_scoring(); });
        }
    }
    ImGui::SameLine();
    const char* state_label = state == ScoringTransportState::count_in ? "Count-in" :
        state == ScoringTransportState::playing ? "Playing" :
        state == ScoringTransportState::paused ? "Paused" : "Stopped";
    ImGui::Text("%s  |  %.2f s", state_label, model_.song_position_seconds());

    bool muted = model_.reference_muted();
    if (ImGui::Checkbox("Mute reference", &muted)) {
        queue_.post([this, muted] { commands_.set_reference_muted(muted); });
    }
    float volume = model_.reference_volume();
    if (ImGui::SliderFloat("Reference volume", &volume, 0.0F, 1.0F, "%.2f")) {
        queue_.post([this, volume] { commands_.set_reference_volume(volume); });
    }
    float tolerance = model_.tolerance_cents();
    if (ImGui::SliderFloat("Tolerance", &tolerance, 20.0F, 200.0F, "%.0f cents")) {
        queue_.post([this, tolerance] { commands_.set_tolerance_cents(tolerance); });
    }
    float latency_offset = model_.manual_latency_offset_ms();
    if (ImGui::SliderFloat("Manual latency offset", &latency_offset, -200.0F, 200.0F,
                           "%.0f ms")) {
        queue_.post([this, latency_offset] {
            commands_.set_manual_latency_offset_ms(latency_offset);
        });
    }
    ImGui::Text("Automatic input estimate: %.1f ms", model_.automatic_latency_ms());
    const auto status = model_.scoring_status();
    if (!status.empty()) {
        ImGui::TextWrapped("%.*s", static_cast<int>(status.size()), status.data());
    }
}

LiveScoreWidget::LiveScoreWidget(const IScoringViewModel& model) noexcept : model_(model) {}

void LiveScoreWidget::draw() {
    const float score = std::clamp(static_cast<float>(model_.live_score_percent()), 0.0F, 100.0F);
    const auto notes = model_.reference_note_status();
    const bool final_score = !notes.empty() && model_.transport_state() == ScoringTransportState::stopped &&
        std::all_of(notes.begin(), notes.end(), [](const auto& note) { return note.finished; });
    ImGui::Text("%s: %.1f%%", final_score ? "Final score" : "Score", score);
    ImGui::ProgressBar(score / 100.0F, ImVec2(-1.0F, 0.0F), "Finished notes");
    std::size_t finished = 0;
    for (const auto& note : notes) {
        finished += note.finished ? 1U : 0U;
    }
    ImGui::Text("Notes scored: %zu / %zu", finished, notes.size());
}

} // namespace karaoke::ui_widgets