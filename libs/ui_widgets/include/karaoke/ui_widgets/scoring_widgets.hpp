#pragma once

#include "karaoke/ui_widgets/view_models.hpp"
#include "karaoke/ui_widgets/widget.hpp"
#include "karaoke/ui_widgets/widget_registry.hpp"

#include <filesystem>
#include <string>
#include <vector>

namespace karaoke::ui_widgets {

class ScoringTransportWidget final : public IWidget {
public:
    ScoringTransportWidget(IScoringViewModel& model, IScoringCommands& commands,
                           CommandQueue& queue) noexcept;
    [[nodiscard]] std::string_view name() const noexcept override { return "Reference & Transport"; }
    void draw() override;

private:
    IScoringViewModel& model_;
    IScoringCommands& commands_;
    CommandQueue& queue_;
    std::filesystem::path current_directory_;
    std::filesystem::path selected_file_;
    std::vector<std::filesystem::directory_entry> directory_entries_;
    std::string dialog_error_;
    int reference_index_{};

    void refresh_midi_directory();
    void draw_midi_file_dialog();
};

class LiveScoreWidget final : public IWidget {
public:
    explicit LiveScoreWidget(const IScoringViewModel& model) noexcept;
    [[nodiscard]] std::string_view name() const noexcept override { return "Live Score"; }
    void draw() override;

private:
    const IScoringViewModel& model_;
};

} // namespace karaoke::ui_widgets