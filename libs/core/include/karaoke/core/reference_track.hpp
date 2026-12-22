#pragma once

#include "karaoke/core/pitch.hpp"

#include <string>
#include <vector>

namespace karaoke::core {

struct Note {
    double start_seconds{};
    double duration_seconds{};
    Pitch pitch{0.0F};

    [[nodiscard]] double end_seconds() const noexcept {
        return start_seconds + duration_seconds;
    }
};

struct ReferenceTrack {
    std::string title;
    std::vector<Note> notes;
};

} // namespace karaoke::core