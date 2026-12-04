#include "spin_lock.hpp"

#include <chrono>
#include <iostream>
#include <mutex>
#include <thread>
#include <vector>

using namespace chat;
using Clock = std::chrono::steady_clock;

template <typename Lock>
long long bench(Lock& lock, int threads, int iterations, bool long_section) {
    int counter = 0;

    auto start = Clock::now();

    std::vector<std::jthread> workers;
    workers.reserve(threads);
    for (int t = 0; t < threads; ++t) {
        workers.emplace_back([&] {
            for (int i = 0; i < iterations; ++i) {
                lock.lock();
                ++counter;
                if (long_section) {
                    volatile int dummy = 0;
                    for (int k = 0; k < 1000; ++k) dummy += k;
                }
                lock.unlock();
            }
        });
    }

    for (auto& w : workers) w.join();

    auto end = Clock::now();
    return std::chrono::duration_cast<std::chrono::microseconds>(end - start).count();
}

int main() {
    const int iterations = 100000;

    std::cout << "=== SpinLock vs Mutex ===\n\n";

    std::cout << "threads,spin_short_us,mutex_short_us,spin_long_us,mutex_long_us\n";

    for (int threads : {1, 2, 4, 8}) {
        SpinLock spin;
        std::mutex mtx;

        long long spin_short = bench(spin, threads, iterations, false);
        long long mtx_short  = bench(mtx,  threads, iterations, false);
        long long spin_long  = bench(spin, threads, iterations, true);
        long long mtx_long   = bench(mtx,  threads, iterations, true);

        std::cout << threads << ','
                  << spin_short << ','
                  << mtx_short << ','
                  << spin_long << ','
                  << mtx_long << '\n';
    }

    return 0;
}
