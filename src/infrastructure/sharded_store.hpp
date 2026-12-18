#pragma once

#include "ichat_store.hpp"
#include "monitor.hpp"
#include "std_engine.hpp"

#include <cstddef>
#include <deque>
#include <functional>
#include <future>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace chat {

class ShardedStore : public IChatStore {
public:
    explicit ShardedStore(std::size_t shard_count);

    void create_room(const std::string& name) override;
    Room* room(const std::string& name) override;
    const Room* room(const std::string& name) const override;
    std::size_t room_count() const noexcept override;

    void for_each_room_name(
        const std::function<void(const std::string&)>& f) const override;
    void for_each_room_mut(
        const std::function<void(const std::string&, Room&)>& f) override;

    UserPtr create_user(const std::string& nickname) override;
    UserPtr find_user(const std::string& nickname) const override;
    void remove_user(const std::string& nickname) override;

    void add_message(const std::string& room, MessagePtr msg) override;

    std::future<std::string> archive(const std::string& room,
                                      const std::string& path) override;

    [[nodiscard]] std::size_t shard_count() const noexcept {
        return shards_.size();
    }
private:
    using Shard = Monitor<StdEngine>;
    std::deque<Shard> shards_;

    Monitor<std::map<std::string, UserPtr>> users_;

    std::size_t shard_for(const std::string& name) const {
        return std::hash<std::string>{}(name) % shards_.size();
    }
};



} // namespace chat
