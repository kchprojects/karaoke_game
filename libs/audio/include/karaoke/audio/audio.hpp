#pragma once

#include <string_view>

namespace karaoke::audio {

[[nodiscard]] std::string_view module_name() noexcept;

} // namespace karaoke::audio