#include "karaoke/core/version.hpp"
#include "karaoke/core/logging.hpp"
#include "karaoke/audio/audio_engine.hpp"
#include "karaoke/audio/pitch_tracker.hpp"
#include "karaoke/scoring/midi_loader.hpp"
#include "karaoke/scoring/scoring.hpp"
#include "karaoke/ui_widgets/audio_widgets.hpp"
#include "karaoke/ui_widgets/pitch_lane_widget.hpp"
#include "karaoke/ui_widgets/scoring_widgets.hpp"
#include "karaoke/ui_widgets/log_widget.hpp"
#include "karaoke/ui_widgets/synthetic_tone_widget.hpp"
#include "karaoke/ui_widgets/widget_registry.hpp"

#include <GL/glew.h>
#include <GLFW/glfw3.h>
#include <imgui.h>
#include <implot.h>
#include <backends/imgui_impl_glfw.h>
#include <backends/imgui_impl_opengl3.h>

#include <memory>
#include <algorithm>
#include <array>
#include <span>
#include <string_view>
#include <string>
#include <vector>
#include <iostream>
#include <exception>
#include <cmath>

namespace {

class AppAudioModel final : public karaoke::ui_widgets::IAudioStatusViewModel,
                            public karaoke::ui_widgets::IAudioCommands,
                            public karaoke::ui_widgets::IScoringViewModel,
                            public karaoke::ui_widgets::IScoringCommands {
public:
    AppAudioModel(karaoke::audio::AudioEngine& engine,
                  karaoke::audio::AudioCallbackProcessor& processor,
                  karaoke::audio::PitchTracker& tracker,
                  karaoke::core::SpscRingBuffer<karaoke::core::PitchFrame, 256>& pitch_frames)
        : engine_(engine), processor_(processor), tracker_(tracker), pitch_frames_(pitch_frames) {
        reference_ = karaoke::scoring::make_c_major_scale();
        scorer_.load_reference(reference_);
        static_cast<void>(engine_.set_reference_track(reference_.notes));
        update_note_status();
        load_devices();
    }

    void poll() {
        karaoke::core::PitchFrame frame;
        while (pitch_frames_.try_pop(frame)) {
            if (pitch_count_ == pitch_history_.size()) {
                std::move(pitch_history_.begin() + 1, pitch_history_.end(), pitch_history_.begin());
                --pitch_count_;
            }
            pitch_history_[pitch_count_++] = frame;
            if (engine_.transport_state() == karaoke::audio::TransportState::playing) {
                consume_scoring_frame(frame);
            }
        }
        if (engine_.transport_state() == karaoke::audio::TransportState::playing) {
            const double position = engine_.song_position_seconds();
            scorer_.advance_to(position);
            if (!reference_.notes.empty() && position >= reference_.notes.back().end_seconds()) {
                engine_.stop_transport();
                finished_ = true;
                scoring_status_ = "Finished. Final score is shown below.";
            }
        }
        update_note_status();
        const auto snapshot = engine_.snapshot();
        metrics_ = {snapshot.peak, snapshot.rms, snapshot.frame_count, snapshot.sample_rate_hz,
                    snapshot.input_period_frames, snapshot.output_period_frames,
                    snapshot.capture_overflows, snapshot.running, snapshot.disconnected,
                    compute_latency_ms(snapshot, detector_settings_), snapshot.loopback_latency_ms,
                    snapshot.loopback_spread_ms,
                    snapshot.loopback_timed_out, snapshot.backend, snapshot.error};
        if (snapshot.disconnected) {
            status_ = "Audio device disconnected";
        } else if (!snapshot.error.empty()) {
            status_ = snapshot.error;
        } else {
            status_ = snapshot.running ? "Running" : "Stopped";
        }
        if (snapshot.loopback_latency_ms >= 0.0) {
            loopback_status_ = "Loopback measured";
        } else if (snapshot.loopback_timed_out) {
            loopback_status_ = "Click not detected";
        }
    }

    [[nodiscard]] std::string_view audio_status() const noexcept override { return status_; }
    [[nodiscard]] karaoke::ui_widgets::AudioMetrics audio_metrics() const override { return metrics_; }
    [[nodiscard]] std::span<const karaoke::ui_widgets::AudioDeviceOption> input_devices() const noexcept override {
        return input_devices_;
    }
    [[nodiscard]] std::span<const karaoke::ui_widgets::AudioDeviceOption> output_devices() const noexcept override {
        return output_devices_;
    }
    [[nodiscard]] std::size_t selected_input() const noexcept override { return selected_input_; }
    [[nodiscard]] std::size_t selected_output() const noexcept override { return selected_output_; }
    [[nodiscard]] bool tone_enabled() const noexcept override { return tone_enabled_; }
    [[nodiscard]] bool monitor_enabled() const noexcept override { return monitor_enabled_; }
    [[nodiscard]] bool using_alsa_backend() const noexcept override { return use_alsa_backend_; }
    [[nodiscard]] std::span<const karaoke::core::PitchFrame> pitch_history() const noexcept override {
        return {pitch_history_.data(), pitch_count_};
    }
    [[nodiscard]] std::string_view loopback_status() const noexcept override { return loopback_status_; }
    [[nodiscard]] karaoke::ui_widgets::PitchDetectorSettings pitch_detector_settings() const noexcept override {
        return detector_settings_;
    }

    [[nodiscard]] std::string_view reference_title() const noexcept override { return reference_.title; }
    [[nodiscard]] std::span<const karaoke::ui_widgets::MidiPartOption> midi_parts() const noexcept override {
        return midi_part_options_;
    }
    [[nodiscard]] std::size_t selected_midi_part() const noexcept override {
        return selected_midi_part_;
    }
    [[nodiscard]] std::span<const karaoke::ui_widgets::ReferenceNoteStatus>
    reference_note_status() const noexcept override { return note_status_; }
    [[nodiscard]] std::span<const karaoke::core::PitchFrame>
    compensated_pitch_history() const noexcept override {
        return {compensated_history_.data(), compensated_count_};
    }
    [[nodiscard]] double song_position_seconds() const noexcept override {
        if (finished_ && !reference_.notes.empty()) {
            return reference_.notes.back().end_seconds();
        }
        return engine_.song_position_seconds();
    }
    [[nodiscard]] double live_score_percent() const noexcept override {
        return scorer_.running_score_percent();
    }
    [[nodiscard]] karaoke::ui_widgets::ScoringTransportState transport_state() const noexcept override {
        switch (engine_.transport_state()) {
        case karaoke::audio::TransportState::count_in:
            return karaoke::ui_widgets::ScoringTransportState::count_in;
        case karaoke::audio::TransportState::playing:
            return karaoke::ui_widgets::ScoringTransportState::playing;
        case karaoke::audio::TransportState::paused:
            return karaoke::ui_widgets::ScoringTransportState::paused;
        case karaoke::audio::TransportState::stopped:
            return karaoke::ui_widgets::ScoringTransportState::stopped;
        }
        return karaoke::ui_widgets::ScoringTransportState::stopped;
    }
    [[nodiscard]] bool reference_muted() const noexcept override { return processor_.reference_muted(); }
    [[nodiscard]] float reference_volume() const noexcept override { return processor_.reference_volume(); }
    [[nodiscard]] float tolerance_cents() const noexcept override { return scorer_.config().tolerance_cents; }
    [[nodiscard]] float manual_latency_offset_ms() const noexcept override {
        return manual_latency_offset_ms_;
    }
    [[nodiscard]] float automatic_latency_ms() const noexcept override { return automatic_latency_ms_; }
    [[nodiscard]] std::string_view scoring_status() const noexcept override { return scoring_status_; }

    void select_input(const std::size_t index) override { selected_input_ = index; }
    void select_output(const std::size_t index) override { selected_output_ = index; }
    void start_audio() override {
        const auto backend = use_alsa_backend_
            ? karaoke::audio::AudioBackend::alsa
            : karaoke::audio::AudioBackend::pulse_audio;
        if (engine_.start(selected_input_, selected_output_, backend)) {
            tracker_.start();
        }
        poll();
    }
    void stop_audio() override {
        engine_.stop_transport();
        scorer_.reset();
        finished_ = false;
        tracker_.stop();
        engine_.stop();
        pitch_count_ = 0;
        compensated_count_ = 0;
        poll();
    }
    void set_tone(const bool enabled) override {
        tone_enabled_ = enabled;
        processor_.set_tone_enabled(enabled);
    }
    void set_monitor(const bool enabled) override {
        monitor_enabled_ = enabled;
        processor_.set_monitor_enabled(enabled);
    }
    void set_alsa_backend(const bool enabled) override {
        use_alsa_backend_ = enabled;
        load_devices();
    }
    void start_loopback_measurement() override {
        if (metrics_.running) {
            loopback_status_ = "Playing click; waiting for microphone onset";
            processor_.request_loopback_click();
        } else {
            loopback_status_ = "Start audio before measuring";
        }
    }
    void apply_pitch_detector_settings(
        const karaoke::ui_widgets::PitchDetectorSettings settings) override {
        const bool restart_audio = metrics_.running;
        if (engine_.transport_state() != karaoke::audio::TransportState::stopped) {
            engine_.stop_transport();
            scorer_.reset();
            finished_ = false;
            compensated_count_ = 0;
            scoring_status_ = "Scoring stopped because the pitch detector was reconfigured.";
        }
        if (restart_audio) {
            engine_.stop();
        }
        const karaoke::core::YinConfig detector_config{
            48'000.0F, 70.0F, 1'100.0F, settings.yin_threshold, settings.silence_rms};
        try {
            tracker_.reconfigure(detector_config,
                                 static_cast<std::size_t>(settings.window_samples),
                                 static_cast<std::size_t>(settings.hop_samples));
            detector_settings_ = settings;
            pitch_count_ = 0;
            compensated_count_ = 0;
        } catch (const std::exception& exception) {
            status_ = exception.what();
            if (restart_audio && engine_.start(selected_input_, selected_output_, selected_backend())) {
                tracker_.start();
            }
            poll();
            return;
        }
        if (restart_audio) {
            if (engine_.start(selected_input_, selected_output_, selected_backend())) {
                tracker_.start();
            }
        }
        poll();
    }

    void select_builtin_reference(const std::size_t index) override {
        if (engine_.transport_state() != karaoke::audio::TransportState::stopped) {
            scoring_status_ = "Stop the current session before changing its reference.";
            return;
        }
        auto next = index == 0 ? karaoke::scoring::make_c_major_scale()
                               : karaoke::scoring::make_short_melody();
        midi_parts_.clear();
        midi_part_options_.clear();
        selected_midi_part_ = 0;
        install_reference(std::move(next));
    }

    void load_midi_reference(std::string path) override {
        if (engine_.transport_state() != karaoke::audio::TransportState::stopped) {
            scoring_status_ = "Stop the current session before changing its reference.";
            return;
        }
        try {
            auto parts = karaoke::scoring::load_midi_parts(path);
            midi_parts_ = std::move(parts);
            midi_part_options_.clear();
            midi_part_options_.reserve(midi_parts_.size());
            for (std::size_t index = 0; index < midi_parts_.size(); ++index) {
                midi_part_options_.push_back({midi_parts_[index].title, index});
            }
            selected_midi_part_ = 0;
            if (midi_parts_.size() == 1U) {
                install_reference(midi_parts_.front());
                scoring_status_ = "Single MIDI part loaded.";
            } else {
                scoring_status_ = "Split MIDI into " + std::to_string(midi_parts_.size()) +
                                  " melodic parts. Choose the part to load.";
            }
        } catch (const std::exception& exception) {
            scoring_status_ = exception.what();
        }
    }

    void select_midi_part(const std::size_t index) override {
        if (engine_.transport_state() != karaoke::audio::TransportState::stopped) {
            scoring_status_ = "Stop the current session before changing its reference.";
            return;
        }
        if (index >= midi_parts_.size()) {
            scoring_status_ = "Selected MIDI part is unavailable.";
            return;
        }
        install_reference(midi_parts_[index]);
        selected_midi_part_ = index;
        scoring_status_ = "MIDI part loaded: " + midi_parts_[index].title;
    }

    void start_scoring() override {
        if (engine_.transport_state() != karaoke::audio::TransportState::stopped) {
            return;
        }
        if (!metrics_.running) {
            start_audio();
        }
        if (!metrics_.running || !engine_.set_reference_track(reference_.notes)) {
            scoring_status_ = "Start audio and select a valid reference before playing.";
            return;
        }
        scorer_.reset();
        finished_ = false;
        compensated_count_ = 0;
        engine_.start_transport();
        scoring_status_ = "Count-in: three clicks.";
    }

    void pause_scoring() override { engine_.pause_transport(); }

    void resume_scoring() override {
        if (engine_.transport_state() != karaoke::audio::TransportState::paused) {
            return;
        }
        scorer_.break_frame_continuity();
        engine_.resume_transport(2.0);
    }

    void stop_scoring() override {
        engine_.stop_transport();
        scorer_.reset();
        finished_ = false;
        compensated_count_ = 0;
        scoring_status_ = "Stopped.";
        update_note_status();
    }

    void set_reference_muted(const bool muted) override { engine_.set_reference_muted(muted); }
    void set_reference_volume(const float volume) override { engine_.set_reference_volume(volume); }

    void set_tolerance_cents(const float tolerance) override {
        auto config = scorer_.config();
        config.tolerance_cents = tolerance;
        try {
            scorer_.set_config(config);
        } catch (const std::exception& exception) {
            scoring_status_ = exception.what();
        }
    }

    void set_manual_latency_offset_ms(const float offset) override {
        manual_latency_offset_ms_ = offset;
    }

private:
    void install_reference(karaoke::core::ReferenceTrack next) {
        if (!engine_.set_reference_track(next.notes)) {
            scoring_status_ = "Reference could not be installed (too many notes or invalid ordering).";
            return;
        }
        reference_ = std::move(next);
        scorer_.load_reference(reference_);
        finished_ = false;
        update_note_status();
        scoring_status_.clear();
    }

    void consume_scoring_frame(const karaoke::core::PitchFrame& frame) {
        const double sample_rate = static_cast<double>(std::max(metrics_.sample_rate_hz, 1U));
        const double period_ms = static_cast<double>(metrics_.output_period_frames) * 1000.0 / sample_rate;
        const double input_latency_seconds = metrics_.loopback_latency_ms >= 0.0
            ? std::max(0.0, metrics_.loopback_latency_ms - period_ms) / 1000.0
            : static_cast<double>(metrics_.input_period_frames) / sample_rate;
        automatic_latency_ms_ = static_cast<float>(input_latency_seconds * 1000.0);
        const double analysis_center_seconds =
            static_cast<double>(detector_settings_.window_samples) / (2.0 * sample_rate);
        const double song_time = frame.t - engine_.transport_anchor_seconds() - input_latency_seconds -
                                 analysis_center_seconds -
                                 static_cast<double>(manual_latency_offset_ms_) / 1000.0;
        if (song_time < 0.0) {
            return;
        }
        auto compensated = frame;
        compensated.t = song_time;
        scorer_.consume(compensated);
        if (compensated_count_ == compensated_history_.size()) {
            std::move(compensated_history_.begin() + 1, compensated_history_.end(),
                      compensated_history_.begin());
            --compensated_count_;
        }
        compensated_history_[compensated_count_++] = compensated;
    }

    void update_note_status() {
        note_status_.clear();
        const auto notes = scorer_.reference_notes();
        note_status_.reserve(notes.size());
        for (std::size_t index = 0; index < notes.size(); ++index) {
            const auto progress = scorer_.progress_for_note(index).value_or(0.0F);
            float score = 0.0F;
            bool finished = false;
            for (const auto& event : scorer_.score_events()) {
                if (event.note_index == index) {
                    score = event.score_percent;
                    finished = true;
                    break;
                }
            }
            note_status_.push_back({notes[index], progress, finished, score});
        }
    }

    [[nodiscard]] karaoke::audio::AudioBackend selected_backend() const noexcept {
        return use_alsa_backend_ ? karaoke::audio::AudioBackend::alsa
                                  : karaoke::audio::AudioBackend::pulse_audio;
    }

    void load_devices() {
        input_devices_.clear();
        output_devices_.clear();
        selected_input_ = 0;
        selected_output_ = 0;
        const auto backend = use_alsa_backend_
            ? karaoke::audio::AudioBackend::alsa
            : karaoke::audio::AudioBackend::pulse_audio;
        for (const auto& device : engine_.input_devices(backend)) {
            input_devices_.push_back({device.name, device.is_default});
            if (device.is_default) {
                selected_input_ = input_devices_.size() - 1;
            }
        }
        for (const auto& device : engine_.output_devices(backend)) {
            output_devices_.push_back({device.name, device.is_default});
            if (device.is_default) {
                selected_output_ = output_devices_.size() - 1;
            }
        }
    }

    [[nodiscard]] static double compute_latency_ms(
        const karaoke::audio::AudioSnapshot& snapshot,
        const karaoke::ui_widgets::PitchDetectorSettings& settings) {
        if (snapshot.input_period_frames == 0U || snapshot.output_period_frames == 0U) {
            return 0.0;
        }
        const double sample_rate = static_cast<double>(std::max(snapshot.sample_rate_hz, 1U));
        const double output_period_ms = static_cast<double>(snapshot.output_period_frames) * 1000.0 / sample_rate;
        const double estimated_input_ms = snapshot.loopback_latency_ms >= 0.0
            ? std::max(0.0, snapshot.loopback_latency_ms - output_period_ms)
            : static_cast<double>(snapshot.input_period_frames) * 1000.0 / sample_rate;
        const double detector_ms = (static_cast<double>(settings.window_samples) / 2.0 +
                        static_cast<double>(settings.hop_samples) / 2.0) *
                       1000.0 / sample_rate + 1.0;
        const double ui_and_display_ms = 2.0 * 1000.0 / 60.0;
        return estimated_input_ms + detector_ms + ui_and_display_ms;
    }

    karaoke::audio::AudioEngine& engine_;
    karaoke::audio::AudioCallbackProcessor& processor_;
    karaoke::audio::PitchTracker& tracker_;
    karaoke::core::SpscRingBuffer<karaoke::core::PitchFrame, 256>& pitch_frames_;
    karaoke::scoring::DefaultScoringStrategy scorer_;
    karaoke::core::ReferenceTrack reference_;
    std::vector<karaoke::core::ReferenceTrack> midi_parts_;
    std::vector<karaoke::ui_widgets::MidiPartOption> midi_part_options_;
    std::vector<karaoke::ui_widgets::ReferenceNoteStatus> note_status_;
    std::vector<karaoke::ui_widgets::AudioDeviceOption> input_devices_;
    std::vector<karaoke::ui_widgets::AudioDeviceOption> output_devices_;
    std::array<karaoke::core::PitchFrame, 256> pitch_history_{};
    std::array<karaoke::core::PitchFrame, 256> compensated_history_{};
    std::size_t pitch_count_{};
    std::size_t compensated_count_{};
    std::size_t selected_input_{};
    std::size_t selected_output_{};
    std::size_t selected_midi_part_{};
    bool tone_enabled_{};
    bool monitor_enabled_{};
    bool use_alsa_backend_{};
    bool finished_{};
    float manual_latency_offset_ms_{};
    float automatic_latency_ms_{};
    karaoke::ui_widgets::PitchDetectorSettings detector_settings_{};
    karaoke::ui_widgets::AudioMetrics metrics_{};
    std::string status_{"Stopped"};
    std::string loopback_status_{"Not measured"};
    std::string scoring_status_;
};

} // namespace

int main(const int argc, char** argv) {
    if (argc > 1 && std::string_view{argv[1]} == "--version") {
        std::cout << "karaoke_game " << karaoke::core::version << '\n';
        return 0;
    }

    karaoke::core::initialize_logging();
    glfwInitHint(GLFW_PLATFORM, GLFW_PLATFORM_X11);
    if (glfwInit() != GLFW_TRUE) {
        karaoke::core::log_error("GLFW initialization failed; ensure an X11/XWayland display is available.");
        return 1;
    }
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 0);
    glfwWindowHint(GLFW_VISIBLE, GLFW_TRUE);
    GLFWwindow* window = glfwCreateWindow(1280, 800, "karaoke_game — Live Tone", nullptr, nullptr);
    if (window == nullptr) {
        karaoke::core::log_error("Could not create the application window.");
        glfwTerminate();
        return 1;
    }
    glfwMakeContextCurrent(window);
    glfwSwapInterval(1);
    if (glewInit() != GLEW_OK) {
        karaoke::core::log_error("GLEW initialization failed.");
        glfwDestroyWindow(window);
        glfwTerminate();
        return 1;
    }

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImPlot::CreateContext();
    auto& imgui_io = ImGui::GetIO();
    imgui_io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
    imgui_io.FontGlobalScale = 2.0F;
    ImGui::StyleColorsDark();
    ImGui::GetStyle().ScaleAllSizes(1.3F);
    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init("#version 130");

    karaoke::core::SpscRingBuffer<karaoke::audio::CaptureSample, 65'536> capture_buffer;
    karaoke::core::SpscRingBuffer<karaoke::core::PitchFrame, 256> pitch_frames;
    karaoke::audio::AudioCallbackProcessor audio_processor{capture_buffer};
    karaoke::audio::AudioEngine audio_engine{audio_processor};
    karaoke::audio::PitchTracker pitch_tracker{capture_buffer, pitch_frames};
    AppAudioModel audio_model{audio_engine, audio_processor, pitch_tracker, pitch_frames};

    karaoke::ui_widgets::WidgetRegistry widgets;
    widgets.add(std::make_unique<karaoke::ui_widgets::SyntheticToneWidget>());
    widgets.add(std::make_unique<karaoke::ui_widgets::LogWidget>());
    widgets.add(std::make_unique<karaoke::ui_widgets::AudioDeviceWidget>(
        audio_model, audio_model, widgets.commands()));
    widgets.add(std::make_unique<karaoke::ui_widgets::LevelMeterWidget>(audio_model));
    widgets.add(std::make_unique<karaoke::ui_widgets::RawPitchTraceWidget>(audio_model));
    widgets.add(std::make_unique<karaoke::ui_widgets::LatencyWidget>(
        audio_model, audio_model, widgets.commands()));
    widgets.add(std::make_unique<karaoke::ui_widgets::ScoringTransportWidget>(
        audio_model, audio_model, widgets.commands()));
    widgets.add(std::make_unique<karaoke::ui_widgets::LiveScoreWidget>(audio_model));
    widgets.add(std::make_unique<karaoke::ui_widgets::PitchLaneWidget>(audio_model, audio_model));
    widgets.add(std::make_unique<karaoke::ui_widgets::PitchDetectorWidget>(
        audio_model, audio_model, widgets.commands()));

    while (glfwWindowShouldClose(window) == GLFW_FALSE) {
        glfwPollEvents();
        widgets.commands().drain();
        audio_model.poll();
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();

        ImGui::DockSpaceOverViewport(0, ImGui::GetMainViewport());
        widgets.draw_menu();
        widgets.draw_visible();

        ImGui::Render();
        int width = 0;
        int height = 0;
        glfwGetFramebufferSize(window, &width, &height);
        glViewport(0, 0, width, height);
        glClearColor(0.055F, 0.065F, 0.085F, 1.0F);
        glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        glfwSwapBuffers(window);
    }

    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImPlot::DestroyContext();
    ImGui::DestroyContext();
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}