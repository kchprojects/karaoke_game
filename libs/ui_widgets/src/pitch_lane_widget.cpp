#include "karaoke/ui_widgets/pitch_lane_widget.hpp"

#include "karaoke/ui_widgets/lane_transform.hpp"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <string_view>

namespace karaoke::ui_widgets {
namespace {

constexpr std::array<std::string_view, 12> pitch_names{
    "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
constexpr ImU32 grid_color = IM_COL32(75, 88, 106, 170);
constexpr ImU32 now_color = IM_COL32(255, 207, 89, 255);
constexpr ImU32 trail_color = IM_COL32(90, 211, 191, 230);

} // namespace

PitchLaneWidget::PitchLaneWidget(const IAudioStatusViewModel& model,
                                 const IScoringViewModel& scoring) noexcept
    : model_(model), scoring_(scoring) {}

void PitchLaneWidget::draw() {
    ImGui::Checkbox("Future on top", &future_vertical_);
    ImGui::SameLine();
    ImGui::Checkbox("Fold pitch to one octave", &octave_folded_);
    if (!octave_folded_) {
        ImGui::SliderInt("Lowest A octave", &range_low_octave_, 0, 7, "A%d");
        range_high_octave_ = std::max(range_high_octave_, range_low_octave_ + 1);
        ImGui::SliderInt("Highest A octave", &range_high_octave_, range_low_octave_ + 1, 8, "A%d");
        ImGui::Text("Visible range: A%d–A%d (%d octaves)", range_low_octave_, range_high_octave_,
                    range_high_octave_ - range_low_octave_);
    }
    ImGui::SliderFloat("Now position", &now_position_, 0.05F, 0.95F, "%.2f");
    ImGui::SliderFloat("Confidence threshold", &confidence_threshold_, 0.0F, 1.0F, "%.2f");
    ImGui::SliderFloat("Visible seconds", &visible_seconds_, 2.0F, 20.0F, "%.1f s");

    const ImVec2 canvas_size = ImGui::GetContentRegionAvail();
    if (canvas_size.x < 80.0F || canvas_size.y < 80.0F) {
        return;
    }
    const ImVec2 canvas_origin = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton("pitch lane canvas", canvas_size);
    const LaneRect rect{canvas_origin.x, canvas_origin.y, canvas_size.x, canvas_size.y};
    const LaneOrientation orientation = future_vertical_
        ? LaneOrientation::future_vertical
        : LaneOrientation::time_horizontal;
    auto* draw_list = ImGui::GetWindowDrawList();
    draw_list->AddRectFilled(canvas_origin,
                             ImVec2(canvas_origin.x + canvas_size.x,
                                    canvas_origin.y + canvas_size.y),
                             IM_COL32(20, 27, 38, 255), 6.0F);
    draw_list->PushClipRect(canvas_origin,
                            ImVec2(canvas_origin.x + canvas_size.x,
                                   canvas_origin.y + canvas_size.y), true);

    if (octave_folded_) {
        for (std::size_t note = 0; note < pitch_names.size(); ++note) {
            const float fraction = static_cast<float>(note) / 12.0F;
            if (orientation == LaneOrientation::time_horizontal) {
                const float y = rect.top + rect.height * (1.0F - fraction);
                draw_list->AddLine(ImVec2(rect.left, y), ImVec2(rect.left + rect.width, y), grid_color);
                const float label_y = rect.top + rect.height *
                                      (1.0F - (static_cast<float>(note) + 0.5F) / 12.0F);
                draw_list->AddText(ImVec2(rect.left + 5.0F, label_y - ImGui::GetTextLineHeight() / 2.0F),
                                   IM_COL32(205, 215, 228, 230), pitch_names[note].data(),
                                   pitch_names[note].data() + pitch_names[note].size());
            } else {
                const float x = rect.left + rect.width * fraction;
                draw_list->AddLine(ImVec2(x, rect.top), ImVec2(x, rect.top + rect.height), grid_color);
                const float label_x = rect.left + rect.width *
                                      (static_cast<float>(note) + 0.5F) / 12.0F;
                draw_list->AddText(ImVec2(label_x - 8.0F, rect.top + 5.0F),
                                   IM_COL32(205, 215, 228, 230), pitch_names[note].data(),
                                   pitch_names[note].data() + pitch_names[note].size());
            }
        }
    } else {
        const double range_min_midi = LaneTransform::midi_for_a_octave(range_low_octave_);
        const double range_max_midi = LaneTransform::midi_for_a_octave(range_high_octave_);
        const int semitones = static_cast<int>(range_max_midi - range_min_midi);
        for (int step = 0; step <= semitones; ++step) {
            const float fraction = static_cast<float>(step) / static_cast<float>(semitones);
            const float pitch_midi = static_cast<float>(range_min_midi) + static_cast<float>(step);
            const bool octave_line = core::Pitch{pitch_midi}.pitch_class() == 9;
            const ImU32 line_color = octave_line ? grid_color : IM_COL32(75, 88, 106, 70);
            if (orientation == LaneOrientation::time_horizontal) {
                const float y = rect.top + rect.height * (1.0F - fraction);
                draw_list->AddLine(ImVec2(rect.left, y), ImVec2(rect.left + rect.width, y), line_color);
                if (octave_line) {
                    const auto label = core::Pitch{pitch_midi}.note_name();
                    draw_list->AddText(ImVec2(rect.left + 5.0F, y - ImGui::GetTextLineHeight() / 2.0F),
                                       IM_COL32(205, 215, 228, 230), label.c_str());
                }
            } else {
                const float x = rect.left + rect.width * fraction;
                draw_list->AddLine(ImVec2(x, rect.top), ImVec2(x, rect.top + rect.height), line_color);
                if (octave_line) {
                    const auto label = core::Pitch{pitch_midi}.note_name();
                    draw_list->AddText(ImVec2(x + 4.0F, rect.top + 5.0F),
                                       IM_COL32(205, 215, 228, 230), label.c_str());
                }
            }
        }
    }

    const auto raw_frames = model_.pitch_history();
    const auto compensated_frames = scoring_.compensated_pitch_history();
    const auto frames = compensated_frames.empty() ? raw_frames : compensated_frames;
    const double now_seconds = scoring_.transport_state() == ScoringTransportState::stopped
        ? (frames.empty() ? 0.0 : frames.back().t)
        : scoring_.song_position_seconds();
    const float now = LaneTransform::now_coordinate(rect, now_position_, orientation);
    if (orientation == LaneOrientation::time_horizontal) {
        draw_list->AddLine(ImVec2(now, rect.top), ImVec2(now, rect.top + rect.height), now_color, 2.0F);
    } else {
        draw_list->AddLine(ImVec2(rect.left, now), ImVec2(rect.left + rect.width, now), now_color, 2.0F);
    }

    const auto reference_notes = scoring_.reference_note_status();
    const double range_min_midi = LaneTransform::midi_for_a_octave(range_low_octave_);
    const double range_max_midi = LaneTransform::midi_for_a_octave(range_high_octave_);
    for (const auto& reference : reference_notes) {
        const auto start = LaneTransform::to_screen(
            reference.note.start_seconds, reference.note.pitch, now_seconds, rect, visible_seconds_,
            orientation, now_position_, octave_folded_, range_min_midi, range_max_midi);
        const auto end = LaneTransform::to_screen(
            reference.note.end_seconds(), reference.note.pitch, now_seconds, rect, visible_seconds_,
            orientation, now_position_, octave_folded_, range_min_midi, range_max_midi);
        const float thickness = orientation == LaneOrientation::time_horizontal
            ? std::max(5.0F, rect.height / (octave_folded_ ? 14.0F :
                static_cast<float>(std::max(range_high_octave_ - range_low_octave_, 1) * 12)))
            : std::max(5.0F, rect.width / (octave_folded_ ? 14.0F :
                static_cast<float>(std::max(range_high_octave_ - range_low_octave_, 1) * 12)));
        const ImU32 base_color = reference.finished
            ? (reference.score_percent >= 70.0F ? IM_COL32(48, 170, 105, 220)
                                               : IM_COL32(190, 75, 82, 220))
            : IM_COL32(86, 112, 145, 180);
        if (orientation == LaneOrientation::time_horizontal) {
            const float top = start.y - thickness * 0.5F;
            draw_list->AddRectFilled(ImVec2(start.x, top), ImVec2(end.x, top + thickness), base_color, 3.0F);
            if (!reference.finished && reference.in_tune_fraction > 0.0F) {
                const float fill_end = start.x + (end.x - start.x) * reference.in_tune_fraction;
                draw_list->AddRectFilled(ImVec2(start.x, top), ImVec2(fill_end, top + thickness),
                                         IM_COL32(72, 218, 132, 245), 3.0F);
            }
        } else {
            const float left = start.x - thickness * 0.5F;
            draw_list->AddRectFilled(ImVec2(left, end.y), ImVec2(left + thickness, start.y), base_color, 3.0F);
            if (!reference.finished && reference.in_tune_fraction > 0.0F) {
                const float fill_start = start.y - (start.y - end.y) * reference.in_tune_fraction;
                draw_list->AddRectFilled(ImVec2(left, fill_start), ImVec2(left + thickness, start.y),
                                         IM_COL32(72, 218, 132, 245), 3.0F);
            }
        }
    }

    bool previous_valid = false;
    core::Pitch previous_pitch{0.0F};
    LanePoint previous_point{};
    ImU32 previous_color = trail_color;
    for (const auto& frame : frames) {
        if (!LaneTransform::passes_confidence_gate(frame, confidence_threshold_)) {
            previous_valid = false;
            continue;
        }
        const LanePoint point = LaneTransform::to_screen(
            frame.t, *frame.pitch, now_seconds, rect, visible_seconds_, orientation, now_position_,
            octave_folded_, LaneTransform::midi_for_a_octave(range_low_octave_),
            LaneTransform::midi_for_a_octave(range_high_octave_));
        if (previous_valid && !LaneTransform::should_split_trail(
                                  previous_pitch, *frame.pitch, octave_folded_)) {
            draw_list->AddLine(ImVec2(previous_point.x, previous_point.y),
                               ImVec2(point.x, point.y), previous_color, 2.5F);
        }
        previous_color = IM_COL32(90, 211, 191, 230);
        for (const auto& reference : reference_notes) {
            if (frame.t >= reference.note.start_seconds && frame.t < reference.note.end_seconds()) {
                float semitones = std::fmod(std::abs(frame.pitch->midi() - reference.note.pitch.midi()), 12.0F);
                semitones = std::min(semitones, 12.0F - semitones);
                previous_color = semitones * 100.0F <= scoring_.tolerance_cents()
                    ? IM_COL32(72, 218, 132, 240) : IM_COL32(245, 91, 100, 240);
                break;
            }
        }
        previous_valid = true;
        previous_pitch = *frame.pitch;
        previous_point = point;
    }

    if (!frames.empty() && LaneTransform::passes_confidence_gate(
                               frames.back(), confidence_threshold_)) {
        const auto& latest = frames.back();
        const LanePoint point = LaneTransform::to_screen(
            latest.t, *latest.pitch, now_seconds, rect, visible_seconds_, orientation, now_position_,
            octave_folded_, LaneTransform::midi_for_a_octave(range_low_octave_),
            LaneTransform::midi_for_a_octave(range_high_octave_));
        draw_list->AddCircleFilled(ImVec2(point.x, point.y), 6.0F, IM_COL32(255, 112, 145, 255));
        const auto note_name = latest.pitch->note_name();
        const std::string label = note_name + " " +
                                  (latest.pitch->cents() >= 0.0F ? "+" : "") +
                                  std::to_string(static_cast<int>(latest.pitch->cents())) + " cents";
        draw_list->AddText(ImVec2(point.x + 9.0F, point.y - 9.0F),
                           IM_COL32(255, 226, 232, 255), label.c_str());
    }

    draw_list->PopClipRect();
}

} // namespace karaoke::ui_widgets