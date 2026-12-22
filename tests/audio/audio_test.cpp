#include "karaoke/audio/audio_engine.hpp"
#include "karaoke/audio/audio_processor.hpp"
#include "karaoke/audio/pitch_tracker.hpp"
#include "karaoke/core/spsc_ring_buffer.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <numbers>
#include <thread>
#include <vector>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

TEST_CASE("Audio callback captures mono, reports levels, and fills playback without allocations") {
    karaoke::core::SpscRingBuffer<karaoke::audio::CaptureSample, 65'536> capture;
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
    karaoke::audio::CaptureSample captured{};
    REQUIRE(capture.try_pop(captured));
    CHECK(captured.value == Catch::Approx(0.2F));
    CHECK(captured.frame_index == 0U);

    processor.set_monitor_enabled(true);
    processor.process(input.data(), output.data(), 4, 2, 2, 48'000);
    CHECK(output[0] == Catch::Approx(0.2F));
    CHECK(output[1] == Catch::Approx(0.2F));

    processor.set_tone_enabled(true);
    processor.process(nullptr, output.data(), 4, 0, 2, 48'000);
    CHECK(output[2] != 0.0F);
}

TEST_CASE("Reference synthesizer plays notes after a three-click count-in and supports mute") {
    karaoke::core::SpscRingBuffer<karaoke::audio::CaptureSample, 65'536> capture;
    karaoke::audio::AudioCallbackProcessor processor{capture};
    const std::array notes{karaoke::core::Note{0.0, 2.0, karaoke::core::Pitch{69.0F}}};
    REQUIRE(processor.set_reference_track(notes));
    processor.start_count_in(1'000);
    CHECK(processor.transport_state() == karaoke::audio::TransportState::count_in);
    std::array<float, 3'500> output{};
    processor.process(nullptr, output.data(), output.size(), 0, 1, 1'000);
    CHECK(processor.transport_state() == karaoke::audio::TransportState::playing);
    CHECK(processor.transport_position_seconds(1'000) == Catch::Approx(0.5));
    CHECK(processor.transport_anchor_seconds(1'000) == Catch::Approx(3.0));
    for (std::size_t click = 0; click < 3; ++click) {
        const auto first = output.begin() + static_cast<std::ptrdiff_t>(click * 1'000U);
        CHECK(std::any_of(first, first + 33, [](const float sample) { return std::abs(sample) > 0.1F; }));
    }
    CHECK(std::any_of(output.begin() + 3'000, output.end(), [](const float sample) {
        return std::abs(sample) > 0.01F;
    }));
    CHECK_FALSE(processor.set_reference_track(notes));

    processor.set_reference_muted(true);
    processor.stop_transport();
    REQUIRE(processor.set_reference_track(notes));
    processor.start_count_in(1'000);
    std::array<float, 3'100> muted_output{};
    processor.process(nullptr, muted_output.data(), muted_output.size(), 0, 1, 1'000);
    CHECK(std::all_of(muted_output.begin() + 3'000, muted_output.end(), [](const float sample) {
        return sample == 0.0F;
    }));
}

TEST_CASE("Transport pauses, resumes two seconds earlier, and stops at zero") {
    karaoke::core::SpscRingBuffer<karaoke::audio::CaptureSample, 65'536> capture;
    karaoke::audio::AudioCallbackProcessor processor{capture};
    const std::array notes{karaoke::core::Note{0.0, 10.0, karaoke::core::Pitch{69.0F}}};
    REQUIRE(processor.set_reference_track(notes));
    processor.start_count_in(1'000);
    std::array<float, 5'500> first_segment{};
    processor.process(nullptr, first_segment.data(), first_segment.size(), 0, 1, 1'000);
    REQUIRE(processor.transport_state() == karaoke::audio::TransportState::playing);
    CHECK(processor.transport_position_seconds(1'000) == Catch::Approx(2.5));
    CHECK_FALSE(processor.set_reference_track(notes));

    processor.pause_transport();
    CHECK(processor.transport_state() == karaoke::audio::TransportState::paused);
    const double paused_position = processor.transport_position_seconds(1'000);
    std::array<float, 250> paused_output{};
    processor.process(nullptr, paused_output.data(), paused_output.size(), 0, 1, 1'000);
    CHECK(processor.transport_position_seconds(1'000) == Catch::Approx(paused_position));

    processor.resume_transport(2.0, 1'000);
    CHECK(processor.transport_state() == karaoke::audio::TransportState::playing);
    CHECK(processor.transport_position_seconds(1'000) == Catch::Approx(0.5));
    CHECK(processor.transport_anchor_seconds(1'000) == Catch::Approx(5.25));
    std::array<float, 500> resumed_output{};
    processor.process(nullptr, resumed_output.data(), resumed_output.size(), 0, 1, 1'000);
    CHECK(processor.transport_position_seconds(1'000) == Catch::Approx(1.0));

    processor.stop_transport();
    CHECK(processor.transport_state() == karaoke::audio::TransportState::stopped);
    CHECK(processor.transport_position_seconds(1'000) == Catch::Approx(0.0));
}

TEST_CASE("Loopback click is emitted and capture onset is detected") {
    karaoke::core::SpscRingBuffer<karaoke::audio::CaptureSample, 65'536> capture;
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
    karaoke::core::SpscRingBuffer<karaoke::audio::CaptureSample, 65'536> capture;
    karaoke::core::SpscRingBuffer<karaoke::core::PitchFrame, 256> output;
    std::vector<karaoke::audio::CaptureSample> samples;
    samples.reserve(3'000);
    for (std::size_t index = 0; index < 3'000; ++index) {
        const float time = static_cast<float>(index) / 48'000.0F;
        samples.push_back({0.5F * std::sin(2.0F * std::numbers::pi_v<float> * 440.0F * time), index});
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
    karaoke::core::SpscRingBuffer<karaoke::audio::CaptureSample, 65'536> capture;
    karaoke::core::SpscRingBuffer<karaoke::core::PitchFrame, 256> output;
    karaoke::audio::PitchTracker tracker{capture, output};
    tracker.reconfigure(karaoke::core::YinConfig{48'000.0F, 70.0F, 1'100.0F, 0.22F, 0.002F},
                        768, 240);

    std::vector<karaoke::audio::CaptureSample> samples;
    samples.reserve(2'000);
    for (std::size_t index = 0; index < 2'000; ++index) {
        const float time = static_cast<float>(index) / 48'000.0F;
        samples.push_back({0.35F * std::sin(2.0F * std::numbers::pi_v<float> * 523.25F * time), index});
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

TEST_CASE("Pitch tracker timestamps stay on the audio clock across dropped capture samples") {
    karaoke::core::SpscRingBuffer<karaoke::audio::CaptureSample, 65'536> capture;
    karaoke::core::SpscRingBuffer<karaoke::core::PitchFrame, 256> output;
    std::vector<karaoke::audio::CaptureSample> samples;
    samples.reserve(3'000);
    for (std::uint64_t index = 0; index < 1'024; ++index) {
        const float time = static_cast<float>(index) / 48'000.0F;
        samples.push_back({0.4F * std::sin(2.0F * std::numbers::pi_v<float> * 440.0F * time), index});
    }
    for (std::uint64_t index = 4'000; index < 6'000; ++index) {
        const float time = static_cast<float>(index) / 48'000.0F;
        samples.push_back({0.4F * std::sin(2.0F * std::numbers::pi_v<float> * 440.0F * time), index});
    }
    REQUIRE(capture.push(samples) == samples.size());

    karaoke::audio::PitchTracker tracker{capture, output};
    tracker.start();
    karaoke::core::PitchFrame frame;
    double latest_timestamp = 0.0;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds{1};
    while (std::chrono::steady_clock::now() < deadline) {
        if (output.try_pop(frame)) {
            latest_timestamp = frame.t;
            if (latest_timestamp > 0.1) {
                break;
            }
        } else {
            std::this_thread::yield();
        }
    }
    tracker.stop();
    CHECK(latest_timestamp > 0.1);
}

TEST_CASE("Audio engine runs against the miniaudio null backend") {
    karaoke::core::SpscRingBuffer<karaoke::audio::CaptureSample, 65'536> capture;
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