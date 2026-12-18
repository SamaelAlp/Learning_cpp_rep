#include "lock_free_stack.hpp"

#include <chrono>
#include <iostream>
#include <mutex>
#include <stack>
#include <thread>
#include <vector>

using namespace chat;

template <typename Queue>
long long bench(Queue& queue, int threads, int items_per_thread) {
    std::vector<std::jthread> producers;
    std::vector<std::jthread> consumers;

    auto start = std::chrono::high_resolution_clock::now();

    for (int t = 0; t < threads; ++t) {
        producers.emplace_back([&, t] {
            for (int i = 0; i < items_per_thread; ++i) {
                queue.push(t * items_per_thread + i);
            }
        });
    }

    for (int t = 0; t < threads; ++t) {
        consumers.emplace_back([&] {
            int consumed = 0;
            while (consumed < threads * items_per_thread / threads) {
                if (queue.pop().has_value()) {
                    ++consumed;
                }
            }
        });
    }

    for (auto& p : producers) p.join();
    for (auto& c : consumers) c.join();

    auto end = std::chrono::high_resolution_clock::now();
    return std::chrono::duration_cast<std::chrono::milliseconds>(end - start).count();
}

// Обёртка над std::stack с мьютексом
template <typename T>
class MutexStack {
public:
    void push(T value) {
        std::lock_guard<std::mutex> lock(mutex_);
        stack_.push(std::move(value));
    }

    std::optional<T> pop() {
        std::lock_guard<std::mutex> lock(mutex_);
        if (stack_.empty()) return std::nullopt;
        T value = std::move(stack_.top());
        stack_.pop();
        return value;
    }

private:
    std::stack<T> stack_;
    std::mutex mutex_;
};

int main() {
    const int items_per_thread = 100000;

    std::cout << "threads,lock_free_ms,mutex_ms,speedup\n";

    for (int threads : {2, 4, 8}) {
        LockFreeStack<int> lock_free;
        MutexStack<int> mutex_stack;

        long long lock_free_ms = bench(lock_free, threads, items_per_thread);
        long long mutex_ms = bench(mutex_stack, threads, items_per_thread);

        double speedup = static_cast<double>(mutex_ms) / static_cast<double>(lock_free_ms);

        std::cout << threads << ','
                  << lock_free_ms << ','
                  << mutex_ms << ','
                  << speedup << '\n';
    }

    return 0;
}