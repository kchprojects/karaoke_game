#include "karaoke/core/pitch.hpp"

#include <array>
#include <cmath>

namespace karaoke::core {
namespace {

constexpr std::array<std::string_view, 12> names{
    "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};

} // namespace

std::optional<Pitch> Pitch::from_hz(const float frequency_hz) noexcept {
    if (!std::isfinite(frequency_hz) || frequency_hz <= 0.0F) {
        return std::nullopt;
    }
    return Pitch{69.0F + 12.0F * std::log2(frequency_hz / 440.0F)};
}

float Pitch::hz() const noexcept {
    return 440.0F * std::exp2((midi_ - 69.0F) / 12.0F);
}

int Pitch::pitch_class() const noexcept {
    const auto midi_note = static_cast<int>(std::lround(midi_));
    return ((midi_note % 12) + 12) % 12;
}

std::string Pitch::note_name() const {
    const auto midi_note = static_cast<int>(std::lround(midi_));
    const auto pitch_class_value = ((midi_note % 12) + 12) % 12;
    const auto octave = midi_note / 12 - 1;
    return std::string{names[static_cast<std::size_t>(pitch_class_value)]} + std::to_string(octave);
}

float Pitch::cents() const noexcept {
    return (midi_ - std::round(midi_)) * 100.0F;
}

PitchFrame PitchFrame::unvoiced(const double timestamp) noexcept {
    return PitchFrame{timestamp, std::nullopt, 0.0F};
}

} // namespace karaoke::core