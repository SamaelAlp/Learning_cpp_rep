#pragma once

#include <condition_variable>
#include <mutex>

namespace chat {

template <typename T>
class Monitor {
public:
    template <typename F>
    auto locked(F&& f) {
        std::lock_guard<std::mutex> lock(mutex_);
        return std::forward<F>(f)(data_);
    }
    template <typename F>
    auto locked(F&& f) const {
        std::lock_guard<std::mutex> lock(mutex_);
        return std::forward<F>(f)(data_);
    }
    std::mutex& mutex() noexcept { return mutex_; }
    T& data() noexcept { return data_; }
    const T& data() const noexcept { return data_; }

    std::condition_variable& cv() noexcept { return cv_; }

private:
    mutable std::mutex mutex_;
    std::condition_variable cv_;
    T data_;
};



} // namespace chat
