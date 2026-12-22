#pragma once

#include <string_view>

namespace karaoke::library {

[[nodiscard]] std::string_view module_name() noexcept;

} // namespace karaoke::library