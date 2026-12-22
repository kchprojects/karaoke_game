#pragma once

#include "karaoke/core/pitch.hpp"

#include <algorithm>
#include <cmath>

namespace karaoke::ui_widgets {

enum class LaneOrientation { time_horizontal, future_vertical };

struct LaneRect {
    float left{};
    float top{};
    float width{};
    float height{};
};

struct LanePoint {
    float x{};
    float y{};
};

class LaneTransform {
public:
    static constexpr double a0_midi = 21.0;

    [[nodiscard]] static constexpr double midi_for_a_octave(const int octave) noexcept {
        return a0_midi + 12.0 * static_cast<double>(octave);
    }

    [[nodiscard]] static double fold_pitch(const core::Pitch& pitch) noexcept {
        double folded = std::fmod(static_cast<double>(pitch.midi()), 12.0);
        return folded < 0.0 ? folded + 12.0 : folded;
    }

    [[nodiscard]] static double pitch_fraction(const core::Pitch& pitch,
                                               const bool octave_folded,
                                               const double range_min_midi = midi_for_a_octave(1),
                                               const double range_max_midi = midi_for_a_octave(6)) noexcept {
        if (octave_folded) {
            return (fold_pitch(pitch) + 0.5) / 12.0;
        }
        const double range = std::max(range_max_midi - range_min_midi, 1.0e-6);
        return std::clamp((static_cast<double>(pitch.midi()) - range_min_midi) / range,
                          0.0, 1.0);
    }

    [[nodiscard]] static float now_coordinate(const LaneRect& rect, const double now_position,
                                              const LaneOrientation orientation) noexcept {
        const float fraction = static_cast<float>(std::clamp(now_position, 0.0, 1.0));
        return orientation == LaneOrientation::time_horizontal
            ? rect.left + rect.width * fraction
            : rect.top + rect.height * (1.0F - fraction);
    }

    [[nodiscard]] static LanePoint to_screen(const double time_seconds, const core::Pitch& pitch,
                                             const double now_seconds, const LaneRect& rect,
                                             const double visible_seconds,
                                             const LaneOrientation orientation,
                                                 const double now_position = 0.25,
                                             const bool octave_folded = true,
                                             const double range_min_midi = midi_for_a_octave(1),
                                             const double range_max_midi = midi_for_a_octave(6)) noexcept {
        const double safe_visible_seconds = std::max(visible_seconds, 1.0e-6);
        const float pitch_position = static_cast<float>(
            pitch_fraction(pitch, octave_folded, range_min_midi, range_max_midi));
        const float time_delta = static_cast<float>((time_seconds - now_seconds) / safe_visible_seconds);
        const float now_fraction = static_cast<float>(std::clamp(now_position, 0.0, 1.0));
        if (orientation == LaneOrientation::time_horizontal) {
            return {rect.left + rect.width * (now_fraction + time_delta),
                                    rect.top + rect.height * (1.0F - pitch_position)};
        }
                            return {rect.left + rect.width * pitch_position,
                rect.top + rect.height * (1.0F - now_fraction - time_delta)};
    }

    [[nodiscard]] static bool should_split_trail(const core::Pitch& previous,
                                                 const core::Pitch& current,
                                                 const bool octave_folded = true) noexcept {
                            return octave_folded && std::abs(fold_pitch(previous) - fold_pitch(current)) > 6.0;
    }

    [[nodiscard]] static bool passes_confidence_gate(const core::PitchFrame& frame,
                                                    const float threshold) noexcept {
        return frame.pitch.has_value() && frame.confidence >= threshold;
    }
};

} // namespace karaoke::ui_widgets