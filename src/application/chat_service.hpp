#pragma once

#include "metrics.hpp"
#include "ichat_store.hpp"
#include "iclock.hpp"
#include "ilog_sink.hpp"
#include "ievent_publisher.hpp"
#include "server_config.hpp"

#include <memory>
#include <string>

namespace chat::application {

class ChatService {
public:
    ChatService(std::unique_ptr<IChatStore> store,
                const IClock& clock,
                ILogSink& log,
                std::unique_ptr<IEventPublisher> publisher);

    std::string set_nickname(const std::string& nickname);
    std::string join_room(const std::string& room);
    std::string leave_room(const std::string& room);
    std::string post_message(const std::string& room, std::string text);
    std::string broadcast(const std::string& text);

    [[nodiscard]] const std::string& current_user() const noexcept {
        return current_user_;
    }

    [[nodiscard]] const Metrics& metrics() const noexcept { return metrics_; }

    [[nodiscard]] IChatStore& store() noexcept { return *store_; }
    [[nodiscard]] const IChatStore& store() const noexcept { return *store_; }

    [[nodiscard]] ServerConfig& config() noexcept { return config_; }
    [[nodiscard]] const ServerConfig& config() const noexcept { return config_; }

private:
    Metrics metrics_;
    ServerConfig config_; 
    std::unique_ptr<IChatStore> store_;
    const IClock& clock_;
    ILogSink& log_;
    std::unique_ptr<IEventPublisher> publisher_;
    std::string current_user_;
};

}