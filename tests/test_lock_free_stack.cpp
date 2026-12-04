#include "lock_free_stack.hpp"

#include <gtest/gtest.h>

#include <set>
#include <thread>
#include <vector>

using namespace chat;

TEST(LockFreeStack, PushAndPop) {
    LockFreeStack<int> stack;

    stack.push(1);
    stack.push(2);
    stack.push(3);

    EXPECT_EQ(stack.pop(), 3);
    EXPECT_EQ(stack.pop(), 2);
    EXPECT_EQ(stack.pop(), 1);
    EXPECT_EQ(stack.pop(), std::nullopt);
}

TEST(LockFreeStack, EmptyOnConstruction) {
    LockFreeStack<int> stack;
    EXPECT_TRUE(stack.empty());
    EXPECT_EQ(stack.pop(), std::nullopt);
}

TEST(LockFreeStack, ConcurrentPushPop) {
    LockFreeStack<int> stack;
    const int num_producers = 4;
    const int num_consumers = 4;
    const int items_per_producer = 1000;

    std::vector<std::jthread> producers;
    for (int i = 0; i < num_producers; ++i) {
        producers.emplace_back([&, i] {
            for (int j = 0; j < items_per_producer; ++j) {
                stack.push(i * items_per_producer + j);
            }
        });
    }

    std::vector<std::jthread> consumers;
    std::vector<std::set<int>> consumed(num_consumers);

    for (int i = 0; i < num_consumers; ++i) {
        consumers.emplace_back([&, i] {
            while (true) {
                auto val = stack.pop();
                if (!val.has_value()) {
                    // Проверяем, все ли продюсеры закончили
                    bool all_done = true;
                    for (auto& p : producers) {
                        if (p.joinable()) {
                            all_done = false;
                            break;
                        }
                    }
                    if (all_done && stack.empty()) break;
                    continue;
                }
                consumed[i].insert(val.value());
            }
        });
    }

    for (auto& p : producers) p.join();
    for (auto& c : consumers) c.join();

    std::set<int> all_consumed;
    for (const auto& s : consumed) {
        for (int v : s) {
            EXPECT_TRUE(all_consumed.insert(v).second) << "Duplicate: " << v;
        }
    }

    EXPECT_EQ(all_consumed.size(), num_producers * items_per_producer);
}