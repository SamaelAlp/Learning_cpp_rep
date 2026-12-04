#pragma once

#include "room.hpp"
#include "user.hpp"
#include "message.hpp"

#include <cstddef>
#include <functional>
#include <future>
#include <memory>
#include <string>
#include <vector>

namespace chat {

class IChatStore {
public:
    virtual ~IChatStore() = default;

    virtual void create_room(const std::string& name) = 0;
    virtual Room* room(const std::string& name) = 0;
    virtual const Room* room(const std::string& name) const = 0;
    virtual std::size_t room_count() const noexcept = 0;

    virtual void for_each_room_name(
        const std::function<void(const std::string&)>& f) const = 0;
    virtual void for_each_room_mut(
        const std::function<void(const std::string&, Room&)>& f) = 0;

    virtual UserPtr create_user(const std::string& nickname) = 0;
    virtual UserPtr find_user(const std::string& nickname) const = 0;
    virtual void remove_user(const std::string& nickname) = 0;

    virtual void add_message(const std::string& room, MessagePtr msg) = 0;

    virtual std::future<std::string> archive(const std::string& room,
                                              const std::string& path) = 0;

    template <typename F>
    void for_each_room_sorted(F&& f) const {
        std::vector<std::string> names;
        for_each_room_name([&](const std::string& name) {
            names.push_back(name);
        });
        std::sort(names.begin(), names.end());
        for (const auto& name : names) {
            if (const Room* r = room(name)) {
                std::invoke(std::forward<F>(f), name, *r);
            }
        }
    }
};



} // namespace chat
