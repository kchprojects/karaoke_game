#include "karaoke/ui_widgets/widget_registry.hpp"

#include <imgui.h>

#include <stdexcept>
#include <utility>

namespace karaoke::ui_widgets {

void CommandQueue::post(std::function<void()> command) {
    std::lock_guard lock{mutex_};
    commands_.push(std::move(command));
}

void CommandQueue::drain() {
    std::queue<std::function<void()>> pending;
    {
        std::lock_guard lock{mutex_};
        pending.swap(commands_);
    }
    while (!pending.empty()) {
        pending.front()();
        pending.pop();
    }
}

void WidgetRegistry::add(std::unique_ptr<IWidget> widget) {
    if (!widget) {
        throw std::invalid_argument("Cannot register a null widget");
    }
    widgets_.push_back(Entry{std::move(widget), true});
}

void WidgetRegistry::draw_menu() {
    if (!ImGui::BeginMainMenuBar()) {
        return;
    }
    if (ImGui::BeginMenu("Widgets")) {
        for (auto& entry : widgets_) {
            const std::string label{entry.widget->name()};
            ImGui::MenuItem(label.c_str(), nullptr, &entry.visible);
        }
        ImGui::EndMenu();
    }
    ImGui::EndMainMenuBar();
}

void WidgetRegistry::draw_visible() {
    for (auto& entry : widgets_) {
        if (!entry.visible) {
            continue;
        }
        const std::string title{entry.widget->name()};
        if (ImGui::Begin(title.c_str(), &entry.visible)) {
            entry.widget->draw();
        }
        ImGui::End();
    }
}

} // namespace karaoke::ui_widgets