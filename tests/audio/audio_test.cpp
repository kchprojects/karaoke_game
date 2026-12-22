#include "karaoke/audio/audio_engine.hpp"
#include "karaoke/audio/audio_processor.hpp"
#include "karaoke/audio/pitch_tracker.hpp"
#include "karaoke/core/spsc_ring_buffer.hpp"

#include <array>
#include <chrono>
#include <cmath>
#include <numbers>
#include <thread>
#include <vector>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

TEST_CASE("Audio callback captures mono, reports levels, and fills playback without allocations") {
    karaoke::core::SpscRingBuffer<float, 65'536> capture;
    karaoke::audio::AudioCallbackProcessor processor{capture};
    const std::array<float, 8> input{0.2F, 0.2F, -0.4F, -0.4F,
                                     0.1F, 0.1F, -0.3F, -0.3F};
    std::array<float, 16> output{};

    processor.process(input.data(), output.data(), 4, 2, 2, 48'000);
    CHECK(processor.peak() == Catch::Approx(0.4F));
    CHECK(processor.rms() == Catch::Approx(std::sqrt(0.075F)).margin(0.001F));
    CHECK(processor.frame_count() == 4);
    for (const float sample : output) {
        CHECK(sample == 0.0F);
    }
    float captured = 0.0F;
    REQUIRE(capture.try_pop(captured));
    CHECK(captured == Catch::Approx(0.2F));

    processor.set_monitor_enabled(true);
    processor.process(input.data(), output.data(), 4, 2, 2, 48'000);
    CHECK(output[0] == Catch::Approx(0.2F));
    CHECK(output[1] == Catch::Approx(0.2F));

    processor.set_tone_enabled(true);
    processor.process(nullptr, output.data(), 4, 0, 2, 48'000);
    CHECK(output[2] != 0.0F);
}

TEST_CASE("Loopback click is emitted and capture onset is detected") {
    karaoke::core::SpscRingBuffer<float, 65'536> capture;
    karaoke::audio::AudioCallbackProcessor processor{capture};
    std::array<float, 256> input{};
    std::array<float, 256> output{};
    processor.request_loopback_click();
    for (std::size_t sample = 0; sample < 5; ++sample) {
        if (sample == 0) {
            processor.process(input.data(), output.data(), input.size(), 1, 1, 48'000);
            CHECK(output[0] == Catch::Approx(0.8F));
        } else {
            for (std::size_t block = 0; block < 47; ++block) {
                processor.process(input.data(), output.data(), input.size(), 1, 1, 48'000);
            }
        }
        processor.process(input.data(), output.data(), input.size(), 1, 1, 48'000);
        processor.process(input.data(), output.data(), input.size(), 1, 1, 48'000);
        input.fill(0.0F);
        input[0] = 0.2F;
        processor.process(input.data(), output.data(), input.size(), 1, 1, 48'000);
        input[0] = 0.0F;
    }
    CHECK(processor.loopback_latency_ms(48'000) > 10.0);
    CHECK(processor.loopback_spread_ms(48'000) >= 0.0);
    CHECK_FALSE(processor.loopback_timed_out());
}

TEST_CASE("Pitch tracker drains capture samples and publishes pitch frames") {
    karaoke::core::SpscRingBuffer<float, 65'536> capture;
    karaoke::core::SpscRingBuffer<karaoke::core::PitchFrame, 256> output;
    std::array<float, 3'000> samples{};
    for (std::size_t index = 0; index < samples.size(); ++index) {
        const float time = static_cast<float>(index) / 48'000.0F;
        samples[index] = 0.5F * std::sin(2.0F * std::numbers::pi_v<float> * 440.0F * time);
    }
    REQUIRE(capture.push(samples) == samples.size());

    karaoke::audio::PitchTracker tracker{capture, output};
    tracker.start();
    karaoke::core::PitchFrame frame;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds{1};
    while (!output.try_pop(frame) && std::chrono::steady_clock::now() < deadline) {
        std::this_thread::yield();
    }
    tracker.stop();
    REQUIRE(frame.pitch.has_value());
    CHECK(frame.pitch->hz() == Catch::Approx(440.0F).margin(1.0F));
}

TEST_CASE("Pitch tracker safely applies custom window, hop, and YIN sensitivity") {
    karaoke::core::SpscRingBuffer<float, 65'536> capture;
    karaoke::core::SpscRingBuffer<karaoke::core::PitchFrame, 256> output;
    karaoke::audio::PitchTracker tracker{capture, output};
    tracker.reconfigure(karaoke::core::YinConfig{48'000.0F, 70.0F, 1'100.0F, 0.22F, 0.002F},
                        768, 240);

    std::array<float, 2'000> samples{};
    for (std::size_t index = 0; index < samples.size(); ++index) {
        const float time = static_cast<float>(index) / 48'000.0F;
        samples[index] = 0.35F * std::sin(2.0F * std::numbers::pi_v<float> * 523.25F * time);
    }
    REQUIRE(capture.push(samples) == samples.size());
    tracker.start();
    karaoke::core::PitchFrame frame;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds{1};
    while (!output.try_pop(frame) && std::chrono::steady_clock::now() < deadline) {
        std::this_thread::yield();
    }
    tracker.stop();
    REQUIRE(frame.pitch.has_value());
    CHECK(frame.pitch->hz() == Catch::Approx(523.25F).margin(2.0F));
}

TEST_CASE("Audio engine runs against the miniaudio null backend") {
    karaoke::core::SpscRingBuffer<float, 65'536> capture;
    karaoke::audio::AudioCallbackProcessor processor{capture};
    karaoke::audio::AudioEngine engine{processor};
    REQUIRE(engine.start(0, 0, karaoke::audio::AudioBackend::null_backend));
    CHECK(engine.snapshot().running);

    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds{1};
    while (processor.frame_count() == 0 && std::chrono::steady_clock::now() < deadline) {
        std::this_thread::yield();
    }
    CHECK(processor.frame_count() > 0);
    CHECK(engine.song_position_seconds() > 0.0);
    engine.stop();
    CHECK_FALSE(engine.snapshot().running);
}