#pragma once

#include <string>
#include <cstddef>
#include <vector>

namespace karaoke::core {

void initialize_logging(std::size_t memory_capacity = 256);
void log_info(const std::string& message);
void log_warning(const std::string& message);
void log_error(const std::string& message);
[[nodiscard]] std::vector<std::string> recent_logs();

} // namespace karaoke::core