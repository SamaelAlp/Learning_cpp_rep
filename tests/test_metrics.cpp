#include "metrics.hpp"

#include <gtest/gtest.h>

#include <thread>
#include <vector>

using namespace chat;

TEST(Metrics, ConcurrentIncrements) {
    Metrics metrics;
    const int num_threads = 8;
    const int increments_per_thread = 10000;

    std::vector<std::jthread> threads;
    for (int i = 0; i < num_threads; ++i) {
        threads.emplace_back([&] {
            for (int j = 0; j < increments_per_thread; ++j) {
                metrics.increment_messages_delivered();
            }
        });
    }

    for (auto& t : threads) {
        t.join();
    }

    EXPECT_EQ(metrics.messages_delivered(), num_threads * increments_per_thread);
}

TEST(Metrics, IndependentCounters) {
    Metrics metrics;

    metrics.increment_messages_delivered();
    metrics.increment_messages_delivered();
    metrics.increment_rooms_created();
    metrics.increment_active_connections();
    metrics.decrement_active_connections();

    EXPECT_EQ(metrics.messages_delivered(), 2u);
    EXPECT_EQ(metrics.rooms_created(), 1u);
    EXPECT_EQ(metrics.active_connections(), 0u);
}