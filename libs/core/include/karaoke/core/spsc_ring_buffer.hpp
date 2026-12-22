#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <span>

namespace karaoke::core {

template <typename T, std::size_t Capacity>
class SpscRingBuffer {
    static_assert(Capacity >= 2 && (Capacity & (Capacity - 1)) == 0,
                  "SPSC capacity must be a power of two and at least two");
    static_assert(std::atomic<std::size_t>::is_always_lock_free,
                  "SPSC indices require lock-free size_t atomics");

public:
    [[nodiscard]] bool try_push(const T& value) noexcept {
        const auto head = head_.load(std::memory_order_relaxed);
        const auto tail = tail_.load(std::memory_order_acquire);
        if (head - tail == Capacity) {
            overflows_.fetch_add(1, std::memory_order_relaxed);
            return false;
        }
        storage_[head & mask] = value;
        head_.store(head + 1, std::memory_order_release);
        return true;
    }

    [[nodiscard]] std::size_t push(std::span<const T> values) noexcept {
        std::size_t written = 0;
        for (const auto& value : values) {
            if (!try_push(value)) {
                break;
            }
            ++written;
        }
        return written;
    }

    [[nodiscard]] bool try_pop(T& value) noexcept {
        const auto tail = tail_.load(std::memory_order_relaxed);
        const auto head = head_.load(std::memory_order_acquire);
        if (tail == head) {
            return false;
        }
        value = storage_[tail & mask];
        tail_.store(tail + 1, std::memory_order_release);
        return true;
    }

    [[nodiscard]] std::size_t pop(std::span<T> values) noexcept {
        std::size_t read = 0;
        while (read < values.size() && try_pop(values[read])) {
            ++read;
        }
        return read;
    }

    // Call only after the producer and consumer have stopped.
    void clear() noexcept {
        const auto head = head_.load(std::memory_order_relaxed);
        tail_.store(head, std::memory_order_relaxed);
    }

    [[nodiscard]] std::size_t size() const noexcept {
        return head_.load(std::memory_order_acquire) - tail_.load(std::memory_order_acquire);
    }
    [[nodiscard]] constexpr std::size_t capacity() const noexcept { return Capacity; }
    [[nodiscard]] std::size_t overflow_count() const noexcept {
        return overflows_.load(std::memory_order_relaxed);
    }

private:
    static constexpr std::size_t mask = Capacity - 1;
    alignas(64) std::array<T, Capacity> storage_{};
    alignas(64) std::atomic<std::size_t> head_{};
    alignas(64) std::atomic<std::size_t> tail_{};
    std::atomic<std::size_t> overflows_{};
};

} // namespace karaoke::core