#include "karaoke/core/pitch.hpp"
#include "karaoke/core/pitch_detector.hpp"
#include "karaoke/core/logging.hpp"
#include "karaoke/core/spsc_ring_buffer.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <string>
#include <thread>
#include <vector>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

TEST_CASE("Pitch converts frequency and names the nearest note") {
    const auto concert_a = karaoke::core::Pitch::from_hz(440.0F);
    REQUIRE(concert_a.has_value());
    CHECK(concert_a->midi() == Catch::Approx(69.0F));
    CHECK(concert_a->hz() == Catch::Approx(440.0F));
    CHECK(concert_a->pitch_class() == 9);
    CHECK(concert_a->note_name() == "A4");
    CHECK(concert_a->cents() == Catch::Approx(0.0F));
    CHECK_FALSE(karaoke::core::Pitch::from_hz(0.0F).has_value());
}

TEST_CASE("Unvoiced pitch frames and in-memory logging retain explicit state") {
    const auto unvoiced = karaoke::core::PitchFrame::unvoiced(1.25);
    CHECK(unvoiced.t == Catch::Approx(1.25));
    CHECK_FALSE(unvoiced.pitch.has_value());
    CHECK(unvoiced.confidence == 0.0F);

    karaoke::core::initialize_logging(2);
    karaoke::core::log_info("first message");
    karaoke::core::log_warning("second message");
    karaoke::core::log_error("third message");
    const auto lines = karaoke::core::recent_logs();
    REQUIRE(lines.size() == 2);
    CHECK(lines[0].find("second message") != std::string::npos);
    CHECK(lines[1].find("third message") != std::string::npos);
}

TEST_CASE("SPSC ring buffer supports bulk operations and reports overflow") {
    karaoke::core::SpscRingBuffer<int, 4> buffer;
    const std::array<int, 5> input{1, 2, 3, 4, 5};
    CHECK(buffer.push(input) == 4);
    CHECK(buffer.overflow_count() == 1);

    std::array<int, 3> output{};
    CHECK(buffer.pop(output) == 3);
    CHECK((output == std::array<int, 3>{1, 2, 3}));
    int last = 0;
    REQUIRE(buffer.try_pop(last));
    CHECK(last == 4);
    CHECK_FALSE(buffer.try_pop(last));
}

TEST_CASE("SPSC ring buffer preserves order between two threads") {
    constexpr std::uint64_t item_count = 100'000;
    karaoke::core::SpscRingBuffer<std::uint64_t, 1024> buffer;
    std::jthread producer([&buffer] {
        for (std::uint64_t value = 0; value < item_count; ++value) {
            while (!buffer.try_push(value)) {
                std::this_thread::yield();
            }
        }
    });
    std::uint64_t expected = 0;
    while (expected < item_count) {
        std::uint64_t value = 0;
        if (buffer.try_pop(value)) {
            REQUIRE(value == expected);
            ++expected;
        } else {
            std::this_thread::yield();
        }
    }
    producer.join();
}

TEST_CASE("YIN detects notes across the configured range") {
    constexpr float sample_rate = 48'000.0F;
    std::vector<float> samples(1024);
    karaoke::core::YinDetector detector;
    for (const float frequency : {82.41F, 110.0F, 220.0F, 440.0F, 880.0F, 1'046.5F}) {
        for (std::size_t index = 0; index < samples.size(); ++index) {
            const float time = static_cast<float>(index) / sample_rate;
            samples[index] = std::sin(2.0F * std::numbers::pi_v<float> * frequency * time);
        }
        const auto frame = detector.detect(samples, 0.125);
        REQUIRE(frame.pitch.has_value());
        const float expected_midi = 69.0F + 12.0F * std::log2(frequency / 440.0F);
        const float cents_error = std::abs(frame.pitch->midi() - expected_midi) * 100.0F;
        CHECK(cents_error < 5.0F);
        CHECK(frame.confidence > 0.8F);
    }
}

TEST_CASE("YIN rejects silence, noise, and catches harmonic fundamentals") {
    karaoke::core::YinDetector detector;
    std::vector<float> samples(1024, 0.0F);
    CHECK_FALSE(detector.detect(samples, 0.0).pitch.has_value());

    std::uint32_t state = 0x12345678U;
    for (auto& sample : samples) {
        state = state * 1'664'525U + 1'013'904'223U;
        sample = (static_cast<float>(state >> 8U) / 16'777'216.0F - 0.5F) * 0.5F;
    }
    CHECK_FALSE(detector.detect(samples, 0.1).pitch.has_value());

    constexpr float frequency = 196.0F;
    for (std::size_t index = 0; index < samples.size(); ++index) {
        const float time = static_cast<float>(index) / 48'000.0F;
        const float phase = 2.0F * std::numbers::pi_v<float> * frequency * time;
        samples[index] = 0.55F * std::sin(phase) + 0.30F * std::sin(2.0F * phase) +
                         0.15F * std::sin(3.0F * phase);
    }
    const auto frame = detector.detect(samples, 0.2);
    REQUIRE(frame.pitch.has_value());
    CHECK(frame.pitch->hz() == Catch::Approx(frequency).margin(1.0F));
}