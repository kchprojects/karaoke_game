#include "karaoke/scoring/midi_loader.hpp"

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

namespace {

[[nodiscard]] std::filesystem::path write_midi(const std::vector<std::uint8_t>& bytes,
                                               const char* suffix) {
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto path = std::filesystem::temp_directory_path() /
        (std::string{"karaoke_"} + suffix + "_" + std::to_string(stamp) + ".mid");
    std::ofstream output(path, std::ios::binary);
    output.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    return path;
}

[[nodiscard]] std::vector<std::uint8_t> midi_file(const std::vector<std::uint8_t>& events) {
    std::vector<std::uint8_t> bytes{
        'M','T','h','d', 0,0,0,6, 0,0, 0,1, 1,0xE0,
        'M','T','r','k', 0,0,0,static_cast<std::uint8_t>(events.size())};
    bytes.insert(bytes.end(), events.begin(), events.end());
    return bytes;
}

} // namespace

TEST_CASE("MIDI loader reads a valid single-part track") {
    const auto path = write_midi(midi_file({
        0x00, 0x90, 60, 100, 0x83, 0x60, 0x80, 60, 0,
        0x00, 0xFF, 0x2F, 0x00}), "valid");
    try {
        const auto track = karaoke::scoring::load_midi_file(path);
        REQUIRE(track.notes.size() == 1);
        CHECK(track.notes[0].pitch.midi() == Catch::Approx(60.0F));
        CHECK(track.notes[0].start_seconds == Catch::Approx(0.0));
        CHECK(track.notes[0].duration_seconds == Catch::Approx(0.5));
    } catch (...) {
        std::filesystem::remove(path);
        throw;
    }
    std::filesystem::remove(path);
}

TEST_CASE("MIDI loader keeps the louder pitch during overlap") {
    const auto path = write_midi(midi_file({
        0x00, 0x90, 60, 80,
        0x60, 0x90, 64, 100,
        0x60, 0x80, 64, 0,
        0x60, 0x80, 60, 0,
        0x00, 0xFF, 0x2F, 0x00}), "overlap");
    try {
        const auto track = karaoke::scoring::load_midi_file(path);
        REQUIRE(track.notes.size() == 3);
        CHECK(track.notes[0].pitch.midi() == Catch::Approx(60.0F));
        CHECK(track.notes[1].pitch.midi() == Catch::Approx(64.0F));
        CHECK(track.notes[2].pitch.midi() == Catch::Approx(60.0F));
    } catch (...) {
        std::filesystem::remove(path);
        throw;
    }
    std::filesystem::remove(path);
}

TEST_CASE("MIDI loader rejects empty, corrupt, multi-part, and oversized files") {
    const auto empty_path = write_midi({}, "empty");
    CHECK_THROWS_AS(karaoke::scoring::load_midi_file(empty_path), std::runtime_error);
    std::filesystem::remove(empty_path);

    const auto corrupt_path = write_midi({0, 1, 2, 3}, "corrupt");
    CHECK_THROWS_AS(karaoke::scoring::load_midi_file(corrupt_path), std::runtime_error);
    std::filesystem::remove(corrupt_path);

    auto two_parts = midi_file({0, 0x90, 60, 100, 0x60, 0x80, 60, 0,
                                0x60, 0x91, 64, 100, 0x60, 0x81, 64, 0,
                                0, 0xFF, 0x2F, 0});
    const auto parts_path = write_midi(two_parts, "parts");
    CHECK_THROWS_AS(karaoke::scoring::load_midi_file(parts_path), std::runtime_error);
    const auto split_parts = karaoke::scoring::load_midi_parts(parts_path);
    REQUIRE(split_parts.size() == 2);
    REQUIRE(split_parts[0].notes.size() == 1);
    REQUIRE(split_parts[1].notes.size() == 1);
    CHECK(split_parts[0].notes[0].pitch.midi() == Catch::Approx(60.0F));
    CHECK(split_parts[1].notes[0].pitch.midi() == Catch::Approx(64.0F));
    CHECK(split_parts[0].title.find("Channel 1") != std::string::npos);
    CHECK(split_parts[1].title.find("Channel 2") != std::string::npos);
    std::filesystem::remove(parts_path);

    const auto oversized_path = write_midi(midi_file({0, 0x90, 60, 100, 0x60, 0x80, 60, 0}), "large");
    CHECK_THROWS_AS(karaoke::scoring::load_midi_file(oversized_path, 8), std::runtime_error);
    std::filesystem::remove(oversized_path);
}