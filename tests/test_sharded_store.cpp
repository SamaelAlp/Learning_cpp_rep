#include "sharded_store.hpp"

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <thread>
#include <vector>

using namespace chat;

TEST(ShardedStore, ConcurrentWrites) {
    ShardedStore store(8);
    for (int i = 0; i < 8; ++i) {
        store.create_room("room" + std::to_string(i));
    }

    std::atomic<int> total_messages{0};
    std::vector<std::jthread> threads;


    for (int t = 0; t < 8; ++t) {
        threads.emplace_back([&, t] {
            for (int i = 0; i < 10000; ++i) {
                std::string room = "room" + std::to_string((t + i) % 8);
                store.add_message(room, std::make_unique<TextMessage>(
                    MessageId{static_cast<uint64_t>(i), Timestamp{}, "user"},
                    "user", "msg"));
                ++total_messages;
            }
        });
    }

    for (auto& t : threads) t.join();

    EXPECT_EQ(total_messages.load(), 80000);
    EXPECT_EQ(store.room_count(), 8u);
}

TEST(ShardedStore, ScalingWithThreads) {

}