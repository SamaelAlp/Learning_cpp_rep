#pragma once

#include <atomic>
#include <cstdint>

namespace chat {

class Metrics {
public:
    void increment_messages_delivered() noexcept {
        messages_delivered_.fetch_add(1, std::memory_order_relaxed);
    }

    void increment_active_connections() noexcept {
        active_connections_.fetch_add(1, std::memory_order_relaxed);
    }

    void decrement_active_connections() noexcept {
        active_connections_.fetch_sub(1, std::memory_order_relaxed);
    }

    void increment_rooms_created() noexcept {
        rooms_created_.fetch_add(1, std::memory_order_relaxed);
    }

    void increment_sessions_timed_out() noexcept {
        sessions_timed_out_.fetch_add(1, std::memory_order_relaxed);
    }

    [[nodiscard]] std::uint64_t messages_delivered() const noexcept {
        return messages_delivered_.load(std::memory_order_relaxed);
    }

    [[nodiscard]] std::uint64_t active_connections() const noexcept {
        return active_connections_.load(std::memory_order_relaxed);
    }

    [[nodiscard]] std::uint64_t rooms_created() const noexcept {
        return rooms_created_.load(std::memory_order_relaxed);
    }

    [[nodiscard]] std::uint64_t sessions_timed_out() const noexcept {
        return sessions_timed_out_.load(std::memory_order_relaxed);
    }

private:
    std::atomic<std::uint64_t> messages_delivered_{0};
    std::atomic<std::uint64_t> active_connections_{0};
    std::atomic<std::uint64_t> rooms_created_{0};
    std::atomic<std::uint64_t> sessions_timed_out_{0};
};

} // namespace chat