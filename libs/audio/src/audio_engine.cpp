#include "karaoke/audio/audio_engine.hpp"

#include "karaoke/core/spsc_ring_buffer.hpp"

#include <miniaudio.h>

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace karaoke::audio {
namespace {

[[nodiscard]] ma_backend to_miniaudio_backend(const AudioBackend backend) noexcept {
    switch (backend) {
    case AudioBackend::pulse_audio:
        return ma_backend_pulseaudio;
    case AudioBackend::alsa:
        return ma_backend_alsa;
    case AudioBackend::null_backend:
        return ma_backend_null;
    }
    return ma_backend_pulseaudio;
}

[[nodiscard]] const char* backend_name(const AudioBackend backend) noexcept {
    switch (backend) {
    case AudioBackend::pulse_audio:
        return "PulseAudio/PipeWire";
    case AudioBackend::alsa:
        return "ALSA";
    case AudioBackend::null_backend:
        return "Null";
    }
    return "Unknown";
}

} // namespace

struct AudioEngine::Impl {
    explicit Impl(AudioCallbackProcessor& callback_processor) : processor(callback_processor) {}

    AudioCallbackProcessor& processor;
    ma_context context{};
    ma_device device{};
    bool context_initialized{};
    bool device_initialized{};
    AudioBackend selected_backend{AudioBackend::pulse_audio};
    std::vector<AudioDeviceInfo> input_info;
    std::vector<AudioDeviceInfo> output_info;
    std::vector<ma_device_id> input_ids;
    std::vector<ma_device_id> output_ids;
    std::atomic<bool> running{};
    std::atomic<bool> disconnected{};
    double latency_offset_seconds{};
    std::uint32_t sample_rate_hz{48'000};
    std::uint32_t input_period_frames{};
    std::uint32_t output_period_frames{};
    std::string error;

    static void data_callback(ma_device* callback_device, void* output, const void* input,
                              const ma_uint32 frame_count) noexcept {
        auto* self = static_cast<Impl*>(callback_device->pUserData);
        self->processor.process(static_cast<const float*>(input), static_cast<float*>(output),
                                static_cast<std::size_t>(frame_count),
                                static_cast<std::size_t>(callback_device->capture.channels),
                                static_cast<std::size_t>(callback_device->playback.channels),
                                callback_device->sampleRate);
    }

    static void notification_callback(const ma_device_notification* notification) noexcept {
        if (notification->type == ma_device_notification_type_stopped) {
            auto* self = static_cast<Impl*>(notification->pDevice->pUserData);
            if (self->running.load(std::memory_order_relaxed)) {
                self->disconnected.store(true, std::memory_order_relaxed);
                self->running.store(false, std::memory_order_relaxed);
            }
        }
    }

    void clear_context() noexcept {
        if (device_initialized) {
            running.store(false, std::memory_order_relaxed);
            static_cast<void>(ma_device_stop(&device));
            ma_device_uninit(&device);
            device_initialized = false;
        }
        if (context_initialized) {
            ma_context_uninit(&context);
            context_initialized = false;
        }
        input_info.clear();
        output_info.clear();
        input_ids.clear();
        output_ids.clear();
    }

    [[nodiscard]] bool initialize_context(const AudioBackend backend) {
        clear_context();
        selected_backend = backend;
        const ma_backend ma_backend_value = to_miniaudio_backend(backend);
        const ma_result init_result = ma_context_init(&ma_backend_value, 1, nullptr, &context);
        if (init_result != MA_SUCCESS) {
            error = std::string{"Audio context initialization failed: "} + ma_result_description(init_result);
            return false;
        }
        context_initialized = true;

        ma_device_info* playback_infos = nullptr;
        ma_device_info* capture_infos = nullptr;
        ma_uint32 playback_count = 0;
        ma_uint32 capture_count = 0;
        const ma_result devices_result = ma_context_get_devices(
            &context, &playback_infos, &playback_count, &capture_infos, &capture_count);
        if (devices_result != MA_SUCCESS) {
            error = std::string{"Audio device enumeration failed: "} + ma_result_description(devices_result);
            return false;
        }
        for (ma_uint32 index = 0; index < capture_count; ++index) {
            input_info.push_back(AudioDeviceInfo{capture_infos[index].name,
                                                 capture_infos[index].isDefault == MA_TRUE});
            input_ids.push_back(capture_infos[index].id);
        }
        for (ma_uint32 index = 0; index < playback_count; ++index) {
            output_info.push_back(AudioDeviceInfo{playback_infos[index].name,
                                                  playback_infos[index].isDefault == MA_TRUE});
            output_ids.push_back(playback_infos[index].id);
        }
        error.clear();
        return true;
    }
};

AudioEngine::AudioEngine(AudioCallbackProcessor& processor)
    : impl_(std::make_unique<Impl>(processor)) {}

AudioEngine::~AudioEngine() { stop(); }

std::vector<AudioDeviceInfo> AudioEngine::input_devices(const AudioBackend backend) {
    if ((!impl_->context_initialized || impl_->selected_backend != backend) &&
        !impl_->initialize_context(backend)) {
        return {};
    }
    return impl_->input_info;
}

std::vector<AudioDeviceInfo> AudioEngine::output_devices(const AudioBackend backend) {
    if ((!impl_->context_initialized || impl_->selected_backend != backend) &&
        !impl_->initialize_context(backend)) {
        return {};
    }
    return impl_->output_info;
}

bool AudioEngine::start(const std::size_t input_index, const std::size_t output_index,
                        const AudioBackend backend) {
    if (!impl_->initialize_context(backend)) {
        return false;
    }
    if (backend != AudioBackend::null_backend &&
        (input_index >= impl_->input_ids.size() || output_index >= impl_->output_ids.size())) {
        impl_->error = "Selected audio input or output device is unavailable.";
        return false;
    }

    ma_device_config config = ma_device_config_init(ma_device_type_duplex);
    config.sampleRate = 48'000;
    config.periodSizeInFrames = 240;
    config.periods = 2;
    config.performanceProfile = ma_performance_profile_low_latency;
    config.dataCallback = &Impl::data_callback;
    config.notificationCallback = &Impl::notification_callback;
    config.pUserData = impl_.get();
    config.capture.format = ma_format_f32;
    config.capture.channels = 1;
    config.playback.format = ma_format_f32;
    config.playback.channels = 1;
    if (backend != AudioBackend::null_backend) {
        config.capture.pDeviceID = &impl_->input_ids[input_index];
        config.playback.pDeviceID = &impl_->output_ids[output_index];
    }

    const ma_result init_result = ma_device_init(&impl_->context, &config, &impl_->device);
    if (init_result != MA_SUCCESS) {
        impl_->error = std::string{"Audio device initialization failed: "} + ma_result_description(init_result);
        return false;
    }
    impl_->device_initialized = true;
    impl_->sample_rate_hz = impl_->device.sampleRate;
    impl_->input_period_frames = impl_->device.capture.internalPeriodSizeInFrames;
    impl_->output_period_frames = impl_->device.playback.internalPeriodSizeInFrames;
    const ma_result start_result = ma_device_start(&impl_->device);
    if (start_result != MA_SUCCESS) {
        impl_->error = std::string{"Audio device start failed: "} + ma_result_description(start_result);
        impl_->clear_context();
        return false;
    }
    impl_->disconnected.store(false, std::memory_order_relaxed);
    impl_->running.store(true, std::memory_order_relaxed);
    impl_->error.clear();
    return true;
}

void AudioEngine::stop() noexcept { impl_->clear_context(); }

bool AudioEngine::set_reference_track(const std::span<const core::Note> notes) noexcept {
    return impl_->processor.set_reference_track(notes);
}

void AudioEngine::start_transport() noexcept {
    impl_->processor.start_count_in(impl_->sample_rate_hz);
}

void AudioEngine::pause_transport() noexcept { impl_->processor.pause_transport(); }

void AudioEngine::resume_transport(const double rewind_seconds) noexcept {
    impl_->processor.resume_transport(rewind_seconds, impl_->sample_rate_hz);
}

void AudioEngine::stop_transport() noexcept { impl_->processor.stop_transport(); }

TransportState AudioEngine::transport_state() const noexcept {
    return impl_->processor.transport_state();
}

double AudioEngine::transport_anchor_seconds() const noexcept {
    return impl_->processor.transport_anchor_seconds(impl_->sample_rate_hz);
}

void AudioEngine::set_reference_muted(const bool muted) noexcept {
    impl_->processor.set_reference_muted(muted);
}

void AudioEngine::set_reference_volume(const float volume) noexcept {
    impl_->processor.set_reference_volume(volume);
}

void AudioEngine::set_latency_offset_seconds(const double offset) noexcept {
    impl_->latency_offset_seconds = offset;
}

double AudioEngine::song_position_seconds() const noexcept {
    if (impl_->processor.transport_was_started()) {
        return impl_->processor.transport_position_seconds(impl_->sample_rate_hz);
    }
    return static_cast<double>(impl_->processor.frame_count()) /
               static_cast<double>(impl_->sample_rate_hz) +
           impl_->latency_offset_seconds;
}

AudioSnapshot AudioEngine::snapshot() const {
    return AudioSnapshot{impl_->processor.peak(), impl_->processor.rms(),
                         impl_->processor.frame_count(), impl_->sample_rate_hz,
                         impl_->input_period_frames, impl_->output_period_frames,
                         impl_->processor.capture_overflows(),
                         impl_->running.load(std::memory_order_relaxed),
                         impl_->disconnected.load(std::memory_order_relaxed),
                         impl_->processor.loopback_latency_ms(impl_->sample_rate_hz),
                         impl_->processor.loopback_spread_ms(impl_->sample_rate_hz),
                         impl_->processor.loopback_timed_out(),
                         backend_name(impl_->selected_backend), impl_->error};
}

std::string AudioEngine::last_error() const { return impl_->error; }

} // namespace karaoke::audio