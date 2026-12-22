#pragma once

#include <string_view>

namespace karaoke::analysis_core {

[[nodiscard]] std::string_view module_name() noexcept;

} // namespace karaoke::analysis_core