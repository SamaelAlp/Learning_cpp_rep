#pragma once

#pragma once

#include "iclock.hpp"
#include "message.hpp"
#include "ring_buffer.hpp" 
#include "history_iterator.hpp" 
#include "user.hpp"


#include <functional>
#include <algorithm>
#include <cstddef>
#include <ranges>
#include <string>
#include <utility>
#include <vector>

namespace chat {

class Room {
public:
    static constexpr std::size_t HISTORY_CAPACITY = 1000;

    struct ParticipantInfo {
        std::weak_ptr<User> user;
        Timestamp last_activity;
    };

    void add_message(MessagePtr msg) {
        messages_.push_back(std::move(msg));
    }

    void post_message(const IClock& clock, const std::string& author, std::string text) {
        auto msg = make_text_message(
            clock,
            MessageId{static_cast<std::uint64_t>(messages_.size()), clock.now(), author},
            author,
            std::move(text)
        );
        messages_.push_back(std::move(msg));
    }

    [[nodiscard]] const RingBuffer<MessagePtr, HISTORY_CAPACITY>& messages() const noexcept {
        return messages_;
    }

    [[nodiscard]] IMessage* message_at(std::size_t index) {
        if (index >= messages_.size()) return nullptr;
        return messages_[index].get();
    }

    void add_participant(UserPtr user, Timestamp now) {
        for (auto& p : participants_) {
            if (auto sp = p.user.lock(); sp && sp.get() == user.get()) {
                p.last_activity = now;
                return;
            }
        }
        participants_.push_back({user, now});
    }

    void update_activity(const UserPtr& user, Timestamp now) {
        for (auto& p : participants_) {
            if (auto sp = p.user.lock(); sp && sp.get() == user.get()) {
                p.last_activity = now;
                return;
            }
        }
    }

    void cleanup_inactive(Timestamp now, std::chrono::seconds timeout) {
        std::erase_if(participants_, [&](const ParticipantInfo& p) {
            if (p.user.expired()) return true;
            auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(now - p.last_activity);
            return elapsed > timeout;
        });
    }

    [[nodiscard]] std::size_t participant_count() const {
        std::size_t count = 0;
        for (const auto& p : participants_) {
            if (!p.user.expired()) ++count;
        }
        return count;
    }

private:
    RingBuffer<MessagePtr, HISTORY_CAPACITY> messages_;
    std::vector<ParticipantInfo> participants_;
};


} 
