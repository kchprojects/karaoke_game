#pragma once

#include <string_view>

namespace karaoke::core {

[[nodiscard]] std::string_view module_name() noexcept;

} // namespace karaoke::core