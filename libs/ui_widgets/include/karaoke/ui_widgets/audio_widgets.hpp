#pragma once

#include "karaoke/ui_widgets/view_models.hpp"
#include "karaoke/ui_widgets/widget.hpp"
#include "karaoke/ui_widgets/widget_registry.hpp"

namespace karaoke::ui_widgets {

class AudioDeviceWidget final : public IWidget {
public:
    AudioDeviceWidget(IAudioStatusViewModel& model, IAudioCommands& commands,
                      CommandQueue& queue) noexcept;
    [[nodiscard]] std::string_view name() const noexcept override { return "Audio Device"; }
    void draw() override;

private:
    IAudioStatusViewModel& model_;
    IAudioCommands& commands_;
    CommandQueue& queue_;
};

class LevelMeterWidget final : public IWidget {
public:
    explicit LevelMeterWidget(const IAudioStatusViewModel& model) noexcept;
    [[nodiscard]] std::string_view name() const noexcept override { return "Input Level"; }
    void draw() override;

private:
    const IAudioStatusViewModel& model_;
};

class RawPitchTraceWidget final : public IWidget {
public:
    explicit RawPitchTraceWidget(const IAudioStatusViewModel& model) noexcept;
    [[nodiscard]] std::string_view name() const noexcept override { return "Raw Pitch Trace"; }
    void draw() override;

private:
    const IAudioStatusViewModel& model_;
};

class LatencyWidget final : public IWidget {
public:
    LatencyWidget(IAudioStatusViewModel& model, IAudioCommands& commands,
                  CommandQueue& queue) noexcept;
    [[nodiscard]] std::string_view name() const noexcept override { return "Latency"; }
    void draw() override;

private:
    IAudioStatusViewModel& model_;
    IAudioCommands& commands_;
    CommandQueue& queue_;
};

class PitchDetectorWidget final : public IWidget {
public:
    PitchDetectorWidget(IAudioStatusViewModel& model, IAudioCommands& commands,
                        CommandQueue& queue) noexcept;
    [[nodiscard]] std::string_view name() const noexcept override { return "Pitch Detector"; }
    void draw() override;

private:
    IAudioStatusViewModel& model_;
    IAudioCommands& commands_;
    CommandQueue& queue_;
    PitchDetectorSettings draft_{};
    bool initialized_{};
};

} // namespace karaoke::ui_widgets