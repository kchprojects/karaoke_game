#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace karaoke::core {

class Pitch {
public:
    explicit constexpr Pitch(float midi_value) noexcept : midi_(midi_value) {}

    [[nodiscard]] static std::optional<Pitch> from_hz(float frequency_hz) noexcept;
    [[nodiscard]] constexpr float midi() const noexcept { return midi_; }
    [[nodiscard]] float hz() const noexcept;
    [[nodiscard]] int pitch_class() const noexcept;
    [[nodiscard]] std::string note_name() const;
    [[nodiscard]] float cents() const noexcept;

private:
    float midi_;
};

struct PitchFrame {
    double t{};
    std::optional<Pitch> pitch{};
    float confidence{};

    [[nodiscard]] static PitchFrame unvoiced(double timestamp) noexcept;
};

struct SongMetadata {
    std::string title;
    std::string artist;
    double duration_seconds{};
};

struct SongAnalysis {
    SongMetadata metadata;
    std::vector<PitchFrame> contour;
    std::string analysis_version;
};

class IClock {
public:
    virtual ~IClock() = default;
    [[nodiscard]] virtual double song_position_seconds() const noexcept = 0;
};

} // namespace karaoke::core