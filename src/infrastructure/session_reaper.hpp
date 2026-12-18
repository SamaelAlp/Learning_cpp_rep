#pragma once

#include "iclock.hpp"
#include "ichat_store.hpp"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>

namespace chat {

class SessionReaper {
public:
    SessionReaper(IChatStore& store,
                  const IClock& clock,
                  std::chrono::seconds idle_timeout,
                  std::chrono::seconds check_interval = std::chrono::seconds{1});

    ~SessionReaper();

    SessionReaper(const SessionReaper&) = delete;
    SessionReaper& operator=(const SessionReaper&) = delete;

    void start();

    void stop();

    bool reap_now();

    [[nodiscard]] std::size_t reaped_count() const noexcept {
        return reaped_count_.load();
    }
private:
    IChatStore& store_;
    const IClock& clock_;
    std::chrono::seconds idle_timeout_;
    std::chrono::seconds check_interval_;

    std::jthread thread_;
    std::mutex mutex_;
    std::condition_variable cv_;
    std::atomic<bool> reaping_in_progress_{false};
    std::atomic<std::size_t> reaped_count_{0};
    std::atomic<bool> running_{false};

    void worker_loop(std::stop_token stop);
    void do_reap();
};



} // namespace chat
