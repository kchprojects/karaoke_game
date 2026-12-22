#pragma once

#include "karaoke/core/reference_track.hpp"

#include <cstddef>
#include <filesystem>
#include <vector>

namespace karaoke::scoring {

// Splits a Standard MIDI File into one reference per non-drum channel.
[[nodiscard]] std::vector<core::ReferenceTrack> load_midi_parts(
    const std::filesystem::path& path, std::size_t max_file_bytes = 16U * 1024U * 1024U);

// Loads exactly one melodic part. Files above max_file_bytes are rejected.
[[nodiscard]] core::ReferenceTrack load_midi_file(
    const std::filesystem::path& path, std::size_t max_file_bytes = 16U * 1024U * 1024U);

} // namespace karaoke::scoring