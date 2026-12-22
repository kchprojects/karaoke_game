#pragma once

#include <string_view>

namespace karaoke::ui_widgets {

class IWidget {
public:
    virtual ~IWidget() = default;
    [[nodiscard]] virtual std::string_view name() const noexcept = 0;
    virtual void draw() = 0;
};

} // namespace karaoke::ui_widgets