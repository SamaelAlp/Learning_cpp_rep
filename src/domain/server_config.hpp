#pragma once

#include <atomic>
#include <cstdint>
#include <memory>
#include <chrono>

namespace chat {

struct Config {
    std::size_t max_message_size = 4096;
    std::chrono::seconds idle_timeout{300};
    std::size_t max_rooms = 1000;
};

class ServerConfig {
public:
    ServerConfig() : config_(std::make_shared<Config>()) {}

    void set(std::shared_ptr<Config> new_config) {
        config_.store(new_config, std::memory_order_release);
    }

    [[nodiscard]] std::shared_ptr<Config> get() const {
        return config_.load(std::memory_order_acquire);
    }

private:
    std::atomic<std::shared_ptr<Config>> config_;
};

} // namespace chat