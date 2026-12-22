#pragma once

#include "karaoke/ui_widgets/widget.hpp"

#include <functional>
#include <memory>
#include <mutex>
#include <queue>
#include <vector>

namespace karaoke::ui_widgets {

class CommandQueue {
public:
    void post(std::function<void()> command);
    void drain();

private:
    std::mutex mutex_;
    std::queue<std::function<void()>> commands_;
};

class WidgetRegistry {
public:
    void add(std::unique_ptr<IWidget> widget);
    void draw_menu();
    void draw_visible();
    [[nodiscard]] CommandQueue& commands() noexcept { return commands_; }

private:
    struct Entry {
        std::unique_ptr<IWidget> widget;
        bool visible{true};
    };
    std::vector<Entry> widgets_;
    CommandQueue commands_;
};

} // namespace karaoke::ui_widgets