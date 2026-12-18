#include "sharded_store.hpp"

#include <algorithm>

namespace chat {

ShardedStore::ShardedStore(std::size_t shard_count) {
    if (shard_count == 0) shard_count = 1;
    // std::deque::resize не требует перемещения — просто создаёт новые элементы
    shards_.resize(shard_count);
}

void ShardedStore::create_room(const std::string& name) {
    auto id = shard_for(name);
    shards_[id].locked([&](StdEngine& engine) {
        engine.create_room(name);
    });
}

Room* ShardedStore::room(const std::string& name) {
    auto id = shard_for(name);
    return shards_[id].locked([&](StdEngine& engine) -> Room* {
        return engine.room(name);
    });
}

const Room* ShardedStore::room(const std::string& name) const {
    auto id = shard_for(name);
    return shards_[id].locked([&](const StdEngine& engine) -> const Room* {
        return engine.room(name);
    });
}

std::size_t ShardedStore::room_count() const noexcept {
    std::size_t total = 0;
    for (const auto& shard : shards_) {
        total += shard.locked([](const StdEngine& e) {
            return e.room_count();
        });
    }
    return total;
}

void ShardedStore::for_each_room_name(
    const std::function<void(const std::string&)>& f) const
{
    for (const auto& shard : shards_) {
        shard.locked([&](const StdEngine& e) {
            e.for_each_room_name(f);
        });
    }
}

void ShardedStore::for_each_room_mut(
    const std::function<void(const std::string&, Room&)>& f)
{
    std::vector<std::unique_lock<std::mutex>> locks;
    locks.reserve(shards_.size());
    for (auto& shard : shards_) {
        locks.emplace_back(shard.mutex());
    }

    for (auto& shard : shards_) {
        shard.data().for_each_room_mut(f);
    }
}

UserPtr ShardedStore::create_user(const std::string& nickname) {
    return users_.locked([&](std::map<std::string, UserPtr>& map) -> UserPtr {
        auto it = map.find(nickname);
        if (it != map.end()) return it->second;
        auto user = std::make_shared<User>(nickname);
        map.emplace(nickname, user);
        return user;
    });
}

UserPtr ShardedStore::find_user(const std::string& nickname) const {
    return users_.locked([&](const std::map<std::string, UserPtr>& map) -> UserPtr {
        auto it = map.find(nickname);
        return it != map.end() ? it->second : nullptr;
    });
}

void ShardedStore::remove_user(const std::string& nickname) {
    users_.locked([&](std::map<std::string, UserPtr>& map) {
        map.erase(nickname);
    });
}

void ShardedStore::add_message(const std::string& room_name, MessagePtr msg) {
    auto id = shard_for(room_name);
    shards_[id].locked([&](StdEngine& engine) {
        engine.add_message(room_name, std::move(msg));
    });
}

std::future<std::string> ShardedStore::archive(const std::string& room_name,
                                                const std::string& path) {
    auto id = shard_for(room_name);
    return shards_[id].locked([&](StdEngine& engine) {
        return engine.archive(room_name, path);
    });
}

} 