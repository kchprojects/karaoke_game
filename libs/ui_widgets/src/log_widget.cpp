#include "karaoke/ui_widgets/log_widget.hpp"

#include "karaoke/core/logging.hpp"

#include <imgui.h>

namespace karaoke::ui_widgets {

void LogWidget::draw() {
    if (ImGui::BeginChild("log output", ImVec2(0.0F, 0.0F), ImGuiChildFlags_None,
                          ImGuiWindowFlags_HorizontalScrollbar)) {
        for (const auto& line : core::recent_logs()) {
            ImGui::TextUnformatted(line.c_str());
        }
    }
    ImGui::EndChild();
}

} // namespace karaoke::ui_widgets