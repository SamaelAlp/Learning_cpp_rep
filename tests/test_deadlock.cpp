#include "sharded_store.hpp"

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <future>
#include <thread>

using namespace chat;
using namespace std::chrono_literals;

TEST(Deadlock, BroadcastDoesNotDeadlock) {
    ShardedStore store(2);
    store.create_room("r1");
    store.create_room("r2");

    std::atomic<bool> done{false};
    std::atomic<int> count{0};

    auto t1 = std::jthread([&] {
        for (int i = 0; i < 100; ++i) {
            store.for_each_room_mut([&](const std::string&, Room& r) {
                r.add_message(std::make_unique<TextMessage>(
                    MessageId{0, Timestamp{}, "a"}, "a", "hello"));
            });
            ++count;
        }
        done = true;
    });

    auto t2 = std::jthread([&] {
        for (int i = 0; i < 100; ++i) {
            store.for_each_room_mut([&](const std::string&, Room& r) {
                r.add_message(std::make_unique<TextMessage>(
                    MessageId{0, Timestamp{}, "b"}, "b", "world"));
            });
        }
    });

    auto start = std::chrono::steady_clock::now();
    while (!done && std::chrono::steady_clock::now() - start < 5s) {
        std::this_thread::sleep_for(10ms);
    }

    EXPECT_TRUE(done.load()) << "Deadlock detected!";
    EXPECT_EQ(count.load(), 100);
}

TEST(Deadlock, SameShardDoesNotDoubleLock) {
    ShardedStore store(1);
    store.create_room("r1");
    store.create_room("r2");

    std::atomic<bool> done{false};
    auto t = std::jthread([&] {
        for (int i = 0; i < 100; ++i) {
            store.for_each_room_mut([&](const std::string&, Room&) {});
        }
        done = true;
    });

    auto start = std::chrono::steady_clock::now();
    while (!done && std::chrono::steady_clock::now() - start < 5s) {
        std::this_thread::sleep_for(10ms);
    }

    EXPECT_TRUE(done.load()) << "Double-lock detected!";
}