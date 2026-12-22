#include "karaoke/core/logging.hpp"

#include <algorithm>
#include <deque>
#include <memory>
#include <mutex>

#include <spdlog/logger.h>
#include <spdlog/sinks/base_sink.h>
#include <spdlog/sinks/stdout_color_sinks.h>
#include <spdlog/spdlog.h>

namespace karaoke::core {
namespace {

class MemorySink final : public spdlog::sinks::base_sink<std::mutex> {
public:
    explicit MemorySink(const std::size_t capacity) : capacity_(capacity) {}

    [[nodiscard]] std::vector<std::string> snapshot() {
        std::lock_guard lock{mutex_};
        return {messages_.begin(), messages_.end()};
    }

protected:
    void sink_it_(const spdlog::details::log_msg& message) override {
        spdlog::memory_buf_t formatted;
        formatter_->format(message, formatted);
        messages_.emplace_back(formatted.data(), formatted.size());
        while (messages_.size() > capacity_) {
            messages_.pop_front();
        }
    }
    void flush_() override {}

private:
    std::size_t capacity_;
    std::deque<std::string> messages_;
};

std::shared_ptr<spdlog::logger> logger;
std::shared_ptr<MemorySink> memory_sink;
std::mutex logger_initialization_mutex;

void initialize_logging_locked(const std::size_t memory_capacity) {
    memory_sink = std::make_shared<MemorySink>(memory_capacity);
    auto console_sink = std::make_shared<spdlog::sinks::stdout_color_sink_mt>();
    logger = std::make_shared<spdlog::logger>("karaoke", spdlog::sinks_init_list{console_sink, memory_sink});
    logger->set_pattern("[%H:%M:%S] [%^%l%$] %v");
    logger->set_level(spdlog::level::info);
}

void ensure_logger() {
    std::lock_guard lock{logger_initialization_mutex};
    if (!logger) {
        initialize_logging_locked(256);
    }
}

} // namespace

void initialize_logging(const std::size_t memory_capacity) {
    std::lock_guard lock{logger_initialization_mutex};
    if (!logger) {
        initialize_logging_locked(memory_capacity);
    }
}

void log_info(const std::string& message) {
    ensure_logger();
    logger->info("{}", message);
}

void log_warning(const std::string& message) {
    ensure_logger();
    logger->warn("{}", message);
}

void log_error(const std::string& message) {
    ensure_logger();
    logger->error("{}", message);
}

std::vector<std::string> recent_logs() {
    ensure_logger();
    return memory_sink->snapshot();
}

} // namespace karaoke::core