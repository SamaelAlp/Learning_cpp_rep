#include "session_reaper.hpp"

namespace chat {

SessionReaper::SessionReaper(IChatStore& store,
                             const IClock& clock,
                             std::chrono::seconds idle_timeout,
                             std::chrono::seconds check_interval)
    : store_(store)
    , clock_(clock)
    , idle_timeout_(idle_timeout)
    , check_interval_(check_interval)
{}

SessionReaper::~SessionReaper() {
    stop();
}

void SessionReaper::start() {
    if (running_) return;
    running_ = true;
    thread_ = std::jthread([this](std::stop_token stop) {
        worker_loop(stop);
    });
}

void SessionReaper::stop() {
    if (!running_) return;
    running_ = false;
    if (thread_.joinable()) {
        thread_.request_stop();
        cv_.notify_all();
        thread_.join();
    }
}

bool SessionReaper::reap_now() {
    bool expected = false;
    if (!reaping_in_progress_.compare_exchange_strong(expected, true)) {
        return false;
    }

    do_reap();
    reaping_in_progress_ = false;
    cv_.notify_all();
    return true;
}

void SessionReaper::worker_loop(std::stop_token stop) {
    while (!stop.stop_requested()) {
        {
            std::unique_lock<std::mutex> lock(mutex_);
            cv_.wait_for(lock, check_interval_, [&] {
                return stop.stop_requested();
            });
        }

        if (stop.stop_requested()) break;

        bool expected = false;
        if (!reaping_in_progress_.compare_exchange_strong(expected, true)) {
            continue;
        }

        do_reap();
        reaping_in_progress_ = false;
    }
}

void SessionReaper::do_reap() {
    auto now = clock_.now();
    store_.for_each_room_mut([&](const std::string&, Room& room) {
        room.cleanup_inactive(now, idle_timeout_);
    });
    ++reaped_count_;
}

} 