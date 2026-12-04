#include "fake_clock.hpp"
#include "session_reaper.hpp"
#include "std_engine.hpp"

#include <gtest/gtest.h>

#include <chrono>

using namespace chat;
using namespace std::chrono_literals;

TEST(SessionReaper, ReapsInactiveUsers) {
    StdEngine store;
    FakeClock clock;
    clock.set(Timestamp{} + 1000s);

    store.create_room("general");
    auto user = store.create_user("alice");
    store.room("general")->add_participant(user, clock.now());

    SessionReaper reaper(store, clock, 60s, 1s);
    reaper.start();

    EXPECT_EQ(store.room("general")->participant_count(), 1u);

    clock.advance(120s);
    reaper.reap_now();

    EXPECT_EQ(store.room("general")->participant_count(), 0u);
    EXPECT_GE(reaper.reaped_count(), 1u);

    reaper.stop();
}

TEST(SessionReaper, BalkingPattern) {
    StdEngine store;
    FakeClock clock;
    SessionReaper reaper(store, clock, 60s, 1s);
    reaper.start();

    EXPECT_TRUE(reaper.reap_now());

    reaper.stop();
}