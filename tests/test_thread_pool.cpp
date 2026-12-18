#include "thread_pool.hpp"

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <future>

using namespace chat;
using namespace std::chrono_literals;

TEST(ThreadPool, SubmitReturnsResult) {
    ThreadPool pool(2);
    auto future = pool.submit([] { return 42; });
    EXPECT_EQ(future.get(), 42);
}

TEST(ThreadPool, MultipleTasksExecute) {
    ThreadPool pool(4);
    std::atomic<int> counter{0};

    std::vector<std::future<void>> futures;
    for (int i = 0; i < 100; ++i) {
        futures.push_back(pool.submit([&] { ++counter; }));
    }

    for (auto& f : futures) f.get();
    EXPECT_EQ(counter.load(), 100);
}

TEST(ThreadPool, ShutdownWaitsForTasks) {
    std::atomic<int> counter{0};
    {
        ThreadPool pool(2);
        for (int i = 0; i < 10; ++i) {
            pool.submit([&] {
                std::this_thread::sleep_for(10ms);
                ++counter;
            });
        }
    }
    EXPECT_EQ(counter.load(), 10);
}

TEST(ThreadPool, RejectsAfterShutdown) {
    ThreadPool pool(2);
    pool.shutdown();

    EXPECT_THROW(pool.submit([] { return 42; }), std::runtime_error);
}