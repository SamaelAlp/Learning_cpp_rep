#include "spin_lock.hpp"

#include <gtest/gtest.h>

#include <thread>
#include <vector>

using namespace chat;

TEST(SpinLock, BasicLockUnlock) {
    SpinLock lock;
    int counter = 0;

    lock.lock();
    counter = 42;
    lock.unlock();

    EXPECT_EQ(counter, 42);
}

TEST(SpinLock, TryLock) {
    SpinLock lock;

    EXPECT_TRUE(lock.try_lock());
    EXPECT_FALSE(lock.try_lock());

    lock.unlock();
    EXPECT_TRUE(lock.try_lock());
    lock.unlock();
}

TEST(SpinLock, ConcurrentAccess) {
    SpinLock lock;
    int counter = 0;
    const int num_threads = 8;
    const int increments = 10000;

    std::vector<std::jthread> threads;
    for (int i = 0; i < num_threads; ++i) {
        threads.emplace_back([&] {
            for (int j = 0; j < increments; ++j) {
                lock.lock();
                ++counter;
                lock.unlock();
            }
        });
    }

    for (auto& t : threads) {
        t.join();
    }

    EXPECT_EQ(counter, num_threads * increments);
}