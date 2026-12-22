#pragma once

#include "karaoke/ui_widgets/widget.hpp"

namespace karaoke::ui_widgets {

class LogWidget final : public IWidget {
public:
    [[nodiscard]] std::string_view name() const noexcept override { return "Log"; }
    void draw() override;
};

} // namespace karaoke::ui_widgets