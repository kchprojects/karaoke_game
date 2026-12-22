#pragma once

#include <string_view>

namespace karaoke::ingest {

[[nodiscard]] std::string_view module_name() noexcept;

} // namespace karaoke::ingest