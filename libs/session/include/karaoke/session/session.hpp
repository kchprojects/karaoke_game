#pragma once

#include <string_view>

namespace karaoke::session {

[[nodiscard]] std::string_view module_name() noexcept;

} // namespace karaoke::session