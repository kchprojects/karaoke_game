#include "karaoke/scoring/midi_loader.hpp"

#include <algorithm>
#include <fstream>
#include <iterator>
#include <map>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace karaoke::scoring {
namespace {

struct MidiEvent {
    std::uint64_t tick{};
    std::uint8_t channel{};
    std::uint8_t pitch{};
    std::uint8_t velocity{};
    bool note_on{};
};

struct TempoEvent {
    std::uint64_t tick{};
    std::uint32_t microseconds_per_quarter{500'000};
};

struct TimedNote {
    std::uint64_t start_tick{};
    std::uint64_t end_tick{};
    std::uint8_t pitch{};
    std::uint8_t velocity{};
};

class MidiReader {
public:
    explicit MidiReader(const std::vector<std::uint8_t>& bytes) : bytes_(bytes) {}

    [[nodiscard]] std::uint16_t read_u16() {
        require(2);
        const auto value = static_cast<std::uint16_t>(
            (static_cast<std::uint16_t>(bytes_[position_]) << 8U) |
            static_cast<std::uint16_t>(bytes_[position_ + 1U]));
        position_ += 2U;
        return value;
    }

    [[nodiscard]] std::uint32_t read_u32() {
        require(4);
        const auto value = (static_cast<std::uint32_t>(bytes_[position_]) << 24U) |
                           (static_cast<std::uint32_t>(bytes_[position_ + 1U]) << 16U) |
                           (static_cast<std::uint32_t>(bytes_[position_ + 2U]) << 8U) |
                           static_cast<std::uint32_t>(bytes_[position_ + 3U]);
        position_ += 4U;
        return value;
    }

    [[nodiscard]] std::uint8_t read_u8() {
        require(1);
        return bytes_[position_++];
    }

    [[nodiscard]] std::uint32_t read_vlq() {
        std::uint32_t result = 0;
        for (int count = 0; count < 4; ++count) {
            const auto value = read_u8();
            result = (result << 7U) | static_cast<std::uint32_t>(value & 0x7FU);
            if ((value & 0x80U) == 0U) {
                return result;
            }
        }
        throw std::runtime_error("MIDI contains an invalid variable-length quantity");
    }

    void skip(const std::size_t count) {
        require(count);
        position_ += count;
    }

    [[nodiscard]] std::size_t position() const noexcept { return position_; }
    [[nodiscard]] std::size_t size() const noexcept { return bytes_.size(); }
    void seek(const std::size_t position) {
        if (position > bytes_.size()) {
            throw std::runtime_error("MIDI track extends past end of file");
        }
        position_ = position;
    }

private:
    void require(const std::size_t count) const {
        if (count > bytes_.size() - position_) {
            throw std::runtime_error("MIDI file is truncated or corrupt");
        }
    }

    const std::vector<std::uint8_t>& bytes_;
    std::size_t position_{};
};

[[nodiscard]] bool has_id(const std::vector<std::uint8_t>& bytes, const std::size_t offset,
                          const char (&id)[5]) noexcept {
    return offset + 4U <= bytes.size() && bytes[offset] == static_cast<std::uint8_t>(id[0]) &&
           bytes[offset + 1U] == static_cast<std::uint8_t>(id[1]) &&
           bytes[offset + 2U] == static_cast<std::uint8_t>(id[2]) &&
           bytes[offset + 3U] == static_cast<std::uint8_t>(id[3]);
}

} // namespace

std::vector<core::ReferenceTrack> load_midi_parts(const std::filesystem::path& path,
                                                  const std::size_t max_file_bytes) {
    std::ifstream input(path, std::ios::binary | std::ios::ate);
    if (!input) {
        throw std::runtime_error("Could not open MIDI file: " + path.string());
    }
    const auto file_size = input.tellg();
    if (file_size <= 0) {
        throw std::runtime_error("MIDI file is empty");
    }
    if (static_cast<std::uintmax_t>(file_size) > max_file_bytes) {
        throw std::runtime_error("MIDI file exceeds the configured size limit");
    }
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(file_size));
    input.seekg(0);
    input.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    if (!input) {
        throw std::runtime_error("Could not read MIDI file completely");
    }
    if (!has_id(bytes, 0, "MThd")) {
        throw std::runtime_error("MIDI header chunk is missing");
    }

    MidiReader reader{bytes};
    reader.skip(4);
    const auto header_length = reader.read_u32();
    if (header_length < 6U || header_length > bytes.size() - reader.position()) {
        throw std::runtime_error("MIDI header length is invalid");
    }
    const auto format = reader.read_u16();
    const auto track_count = reader.read_u16();
    const auto division = reader.read_u16();
    if (format > 1U || track_count == 0U || division == 0U || (division & 0x8000U) != 0U) {
        throw std::runtime_error("MIDI must be format 0 or 1 with PPQ timing");
    }
    reader.skip(static_cast<std::size_t>(header_length - 6U));

    std::vector<MidiEvent> note_events;
    std::vector<TempoEvent> tempo_events{{0, 500'000}};
    for (std::uint16_t track = 0; track < track_count; ++track) {
        if (!has_id(bytes, reader.position(), "MTrk")) {
            throw std::runtime_error("MIDI track chunk is missing or corrupt");
        }
        reader.skip(4);
        const auto track_length = reader.read_u32();
        const auto track_end = reader.position() + track_length;
        if (track_end > reader.size()) {
            throw std::runtime_error("MIDI track extends past end of file");
        }
        std::uint64_t tick = 0;
        std::uint8_t running_status = 0;
        while (reader.position() < track_end) {
            tick += reader.read_vlq();
            auto status = reader.read_u8();
            bool has_first_data = false;
            std::uint8_t first_data = 0;
            if (status < 0x80U) {
                if (running_status < 0x80U || running_status >= 0xF0U) {
                    throw std::runtime_error("MIDI uses invalid running status");
                }
                first_data = status;
                has_first_data = true;
                status = running_status;
            }
            if (status == 0xFFU) {
                running_status = 0;
                const auto type = reader.read_u8();
                const auto length = reader.read_vlq();
                if (type == 0x51U && length == 3U) {
                    const auto tempo = (static_cast<std::uint32_t>(reader.read_u8()) << 16U) |
                                       (static_cast<std::uint32_t>(reader.read_u8()) << 8U) |
                                       static_cast<std::uint32_t>(reader.read_u8());
                    if (tempo == 0U) {
                        throw std::runtime_error("MIDI tempo cannot be zero");
                    }
                    tempo_events.push_back(TempoEvent{tick, tempo});
                } else {
                    reader.skip(length);
                }
                continue;
            }
            if (status == 0xF0U || status == 0xF7U) {
                running_status = 0;
                reader.skip(reader.read_vlq());
                continue;
            }
            if (status < 0x80U || status >= 0xF0U) {
                throw std::runtime_error("MIDI contains an unsupported system event");
            }
            running_status = status;
            const auto kind = static_cast<std::uint8_t>(status & 0xF0U);
            const auto channel = static_cast<std::uint8_t>(status & 0x0FU);
            const auto data1 = has_first_data ? first_data : reader.read_u8();
            const auto data2 = (kind == 0xC0U || kind == 0xD0U)
                ? static_cast<std::uint8_t>(0U) : reader.read_u8();
            if (kind == 0x90U || kind == 0x80U) {
                const bool on = kind == 0x90U && data2 != 0U;
                note_events.push_back(MidiEvent{tick, channel, data1, data2, on});
            }
        }
        reader.seek(track_end);
    }
    if (note_events.empty()) {
        throw std::runtime_error("MIDI contains no notes");
    }
    std::stable_sort(tempo_events.begin(), tempo_events.end(), [](const auto& lhs, const auto& rhs) {
        return lhs.tick < rhs.tick;
    });
    std::sort(note_events.begin(), note_events.end(), [](const auto& lhs, const auto& rhs) {
        return lhs.tick == rhs.tick ? lhs.note_on < rhs.note_on : lhs.tick < rhs.tick;
    });

    std::vector<std::uint8_t> melodic_channels;
    for (const auto& event : note_events) {
        if (event.channel != 9U &&
            std::find(melodic_channels.begin(), melodic_channels.end(), event.channel) == melodic_channels.end()) {
            melodic_channels.push_back(event.channel);
        }
    }
    if (melodic_channels.empty()) {
        throw std::runtime_error("MIDI contains no non-drum melodic part");
    }

    std::vector<core::ReferenceTrack> parts;
    for (const auto channel : melodic_channels) {
        std::map<std::uint8_t, std::vector<std::pair<std::uint64_t, std::uint8_t>>> active;
        std::vector<TimedNote> timed_notes;
        for (const auto& event : note_events) {
            if (event.channel != channel) {
                continue;
            }
            auto& pending = active[event.pitch];
            if (event.note_on) {
                pending.emplace_back(event.tick, event.velocity);
            } else if (!pending.empty()) {
                const auto onset = pending.front();
                pending.erase(pending.begin());
                if (event.tick > onset.first) {
                    timed_notes.push_back(TimedNote{onset.first, event.tick, event.pitch, onset.second});
                }
            }
        }
        if (timed_notes.empty()) {
            continue;
        }

        const auto tick_to_seconds = [&](const std::uint64_t target_tick) {
            std::uint64_t last_tick = 0;
            std::uint32_t tempo = 500'000;
            double result = 0.0;
            for (const auto& event : tempo_events) {
                if (event.tick > target_tick) {
                    break;
                }
                if (event.tick >= last_tick) {
                    result += static_cast<double>(event.tick - last_tick) * static_cast<double>(tempo) /
                              (static_cast<double>(division) * 1'000'000.0);
                    last_tick = event.tick;
                    tempo = event.microseconds_per_quarter;
                }
            }
            result += static_cast<double>(target_tick - last_tick) * static_cast<double>(tempo) /
                      (static_cast<double>(division) * 1'000'000.0);
            return result;
        };

        struct Boundary { double time{}; bool start{}; const TimedNote* note{}; };
        std::vector<Boundary> boundaries;
        boundaries.reserve(timed_notes.size() * 2U);
        for (const auto& note : timed_notes) {
            boundaries.push_back({tick_to_seconds(note.start_tick), true, &note});
            boundaries.push_back({tick_to_seconds(note.end_tick), false, &note});
        }
        std::sort(boundaries.begin(), boundaries.end(), [](const auto& lhs, const auto& rhs) {
            return lhs.time == rhs.time ? lhs.start < rhs.start : lhs.time < rhs.time;
        });
        core::ReferenceTrack reference{
            path.stem().string() + " - Channel " +
                std::to_string(static_cast<unsigned int>(channel) + 1U), {}};
        std::vector<const TimedNote*> active_notes;
        double previous_time = boundaries.front().time;
        for (const auto& boundary : boundaries) {
            if (boundary.time > previous_time && !active_notes.empty()) {
                const auto best = *std::max_element(active_notes.begin(), active_notes.end(),
                    [](const auto* lhs, const auto* rhs) {
                        return lhs->velocity == rhs->velocity ? lhs->pitch < rhs->pitch
                                                              : lhs->velocity < rhs->velocity;
                    });
                const double duration = boundary.time - previous_time;
                if (!reference.notes.empty() && reference.notes.back().pitch.midi() == best->pitch &&
                    std::abs(reference.notes.back().end_seconds() - previous_time) < 1e-9) {
                    reference.notes.back().duration_seconds += duration;
                } else {
                    reference.notes.push_back(core::Note{previous_time, duration,
                        core::Pitch{static_cast<float>(best->pitch)}});
                }
            }
            if (boundary.start) {
                active_notes.push_back(boundary.note);
            } else {
                const auto found = std::find(active_notes.begin(), active_notes.end(), boundary.note);
                if (found != active_notes.end()) {
                    active_notes.erase(found);
                }
            }
            previous_time = boundary.time;
        }
        if (!reference.notes.empty()) {
            parts.push_back(std::move(reference));
        }
    }
    if (parts.empty()) {
        throw std::runtime_error("MIDI contains no complete playable notes");
    }
    return parts;
}

core::ReferenceTrack load_midi_file(const std::filesystem::path& path,
                                    const std::size_t max_file_bytes) {
    auto parts = load_midi_parts(path, max_file_bytes);
    if (parts.size() != 1U) {
        throw std::runtime_error("MIDI contains multiple melodic parts; load it with the part selector");
    }
    return std::move(parts.front());
}

} // namespace karaoke::scoring