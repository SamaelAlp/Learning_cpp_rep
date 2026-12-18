#include "server_config.hpp"

#include <gtest/gtest.h>

#include <thread>

using namespace chat;

TEST(ServerConfig, PublishAndRead) {
    ServerConfig config;

    auto initial = config.get();
    EXPECT_EQ(initial->max_message_size, 4096u);

    auto new_config = std::make_shared<Config>();
    new_config->max_message_size = 8192;
    new_config->idle_timeout = std::chrono::seconds{600};

    config.set(new_config);

    auto read_config = config.get();
    EXPECT_EQ(read_config->max_message_size, 8192u);
    EXPECT_EQ(read_config->idle_timeout, std::chrono::seconds{600});
}

TEST(ServerConfig, ConcurrentReads) {
    ServerConfig config;
    const int num_readers = 8;

    std::vector<std::jthread> readers;
    for (int i = 0; i < num_readers; ++i) {
        readers.emplace_back([&] {
            for (int j = 0; j < 1000; ++j) {
                auto cfg = config.get();
                (void)cfg->max_message_size;
            }
        });
    }

    for (int i = 0; i < 100; ++i) {
        auto new_config = std::make_shared<Config>();
        new_config->max_message_size = 4096 + i;
        config.set(new_config);
    }

    for (auto& r : readers) {
        r.join();
    }
}