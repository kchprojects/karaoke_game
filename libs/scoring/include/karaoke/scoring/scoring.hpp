#pragma once

#include <string_view>

namespace karaoke::scoring {

[[nodiscard]] std::string_view module_name() noexcept;

} // namespace karaoke::scoring