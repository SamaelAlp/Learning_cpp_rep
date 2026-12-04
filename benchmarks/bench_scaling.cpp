#include "sharded_store.hpp"
#include "std_engine.hpp"
#include "message.hpp"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

using namespace chat;
using Clock = std::chrono::steady_clock;

namespace {

constexpr int kRooms = 8;
constexpr int kTotalMessages = 100000;

class GlobalLockStore {
public:
    void create_room(const std::string& name) {
        std::lock_guard<std::mutex> lock(mutex_);
        engine_.create_room(name);
    }

    void add_message(const std::string& room, MessagePtr msg) {
        std::lock_guard<std::mutex> lock(mutex_);
        engine_.add_message(room, std::move(msg));
    }

private:
    StdEngine engine_;
    std::mutex mutex_;
};

MessagePtr make_message(int i) {
    return std::make_unique<TextMessage>(
        MessageId{static_cast<std::uint64_t>(i), Timestamp{}, "user"},
        "user", "msg");
}

template <typename Store>
long long run(Store& store, int threads) {
    for (int i = 0; i < kRooms; ++i) {
        store.create_room("room" + std::to_string(i));
    }

    const int per_thread = kTotalMessages / threads;
    std::vector<std::jthread> workers;
    workers.reserve(threads);

    const auto start = Clock::now();

    for (int w = 0; w < threads; ++w) {
        workers.emplace_back([&store, w, per_thread] {
            for (int i = 0; i < per_thread; ++i) {
                // Сообщение создаётся ВНЕ блокировки хранилища
                store.add_message(
                    "room" + std::to_string((w + i) % kRooms),
                    make_message(i));
            }
        });
    }
    for (auto& t : workers) {
        t.join();
    }

    const auto end = Clock::now();
    return std::chrono::duration_cast<std::chrono::milliseconds>(end - start).count();
}

double amdahl_p(double speedup, int n) {
    if (n <= 1 || speedup <= 0.0) return 0.0;
    return (1.0 - 1.0 / speedup) / (1.0 - 1.0 / static_cast<double>(n));
}

} 

int main() {
    const std::vector<int> thread_counts{1, 2, 4, 8};

    std::vector<long long> sharded_ms;
    std::vector<long long> global_ms;

    for (int n : thread_counts) {
        ShardedStore sharded(8);
        GlobalLockStore global;

        sharded_ms.push_back(run(sharded, n));
        global_ms.push_back(run(global, n));
    }

    std::cout << "threads,sharded_ms,global_ms,sharded_speedup,global_vs_sharded\n";
    for (std::size_t i = 0; i < thread_counts.size(); ++i) {
        const double s = sharded_ms[0] > 0
            ? static_cast<double>(sharded_ms[0]) / static_cast<double>(sharded_ms[i])
            : 0.0;
        const double g = sharded_ms[i] > 0
            ? static_cast<double>(global_ms[i]) / static_cast<double>(sharded_ms[i])
            : 0.0;
        std::cout << thread_counts[i] << ','
                  << sharded_ms[i] << ','
                  << global_ms[i] << ','
                  << std::fixed << std::setprecision(2) << s << ','
                  << g << '\n';
    }

    std::cout << "\n# Amdahl (sharded, baseline = 1 thread)\n";
    std::cout << "# N  speedup  P(parallel)  S_max\n";
    for (std::size_t i = 0; i < thread_counts.size(); ++i) {
        const int n = thread_counts[i];
        const double s = sharded_ms[i] > 0
            ? static_cast<double>(sharded_ms[0]) / static_cast<double>(sharded_ms[i])
            : 0.0;
        const double p = amdahl_p(s, n);
        std::cout << "# " << n << "  "
                  << std::fixed << std::setprecision(2) << s << "  "
                  << std::setprecision(3) << p << "  "
                  << (p < 1.0 ? 1.0 / (1.0 - p) : 0.0) << '\n';
    }

    return 0;
}