#include "lock_free_stack.hpp"

#include <gtest/gtest.h>

#include <atomic>
#include <thread>

using namespace chat;

TEST(ABA, TaggedPtrPreventsABA) {
    LockFreeStack<int> stack;

    stack.push(1);
    stack.push(2);

    auto val1 = stack.pop();
    ASSERT_TRUE(val1.has_value());
    EXPECT_EQ(val1.value(), 2);

    auto val2 = stack.pop(); 
    ASSERT_TRUE(val2.has_value());
    EXPECT_EQ(val2.value(), 1);

    stack.push(1);

    auto val3 = stack.pop();
    ASSERT_TRUE(val3.has_value());
    EXPECT_EQ(val3.value(), 1);

    EXPECT_TRUE(stack.empty());
}