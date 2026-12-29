#include "gh/ring_buffer.hpp"

#include <gtest/gtest.h>

using gh::RingBuffer;

TEST(RingBuffer, FifoOrder) {
  RingBuffer<int, 4> rb;
  EXPECT_TRUE(rb.empty());
  for (int i = 1; i <= 3; i++) rb.push(i);
  EXPECT_EQ(rb.size(), 3u);
  EXPECT_EQ(rb.front(), 1);
  EXPECT_EQ(rb.at(2), 3);
  rb.pop();
  EXPECT_EQ(rb.front(), 2);
}

TEST(RingBuffer, FullDropsTheOldestAndCountsIt) {
  RingBuffer<int, 3> rb;
  for (int i = 1; i <= 5; i++) rb.push(i);
  EXPECT_EQ(rb.size(), 3u);
  EXPECT_EQ(rb.dropped(), 2u);
  EXPECT_EQ(rb.front(), 3);
  EXPECT_EQ(rb.at(2), 5);
}

TEST(RingBuffer, WrapsManyTimes) {
  RingBuffer<int, 5> rb;
  int next_out = 0;
  for (int i = 0; i < 1000; i++) {
    rb.push(i);
    if (i % 3 == 0) {  // drain slower than filling: it stays near full and drops
      EXPECT_GE(rb.front(), next_out);
      next_out = rb.front() + 1;
      rb.pop();
    }
    ASSERT_LE(rb.size(), 5u);
  }
  // Pushed 1000, popped 334: the rest either still held or counted as dropped.
  EXPECT_EQ(1000u, 334u + rb.size() + rb.dropped());
}

TEST(RingBuffer, PopOnEmptyIsHarmless) {
  RingBuffer<int, 2> rb;
  rb.pop();
  rb.push(7);
  EXPECT_EQ(rb.front(), 7);
}
