// Copyright 2026 Liangtao Gao
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

// =============================================================================
// Tests for RecentCounter (LeetCode 933 semantics).
//
// FOR SOMEONE WHO HAS NEVER USED ROS 2 — OR NEVER WRITTEN A TEST:
//   These are GoogleTest (gtest) unit tests. A TEST(Suite, Name) block is a
//   plain function: arrange some input, act, then assert what came out.
//   EXPECT_EQ(a, b) fails the test if a != b but keeps running; ASSERT_* stops
//   the test immediately. Because RecentCounter is pure C++ (no ROS), these
//   tests need no middleware, no executor and no DDS — they run in
//   microseconds.
//
//   The semantics being pinned down: ping(t) returns the number of events in
//   the *inclusive* window [t - 3000, t], with t strictly increasing. That
//   definition came from fetching the official problem statement, not from
//   memory — my first three expectations were wrong, and the tests caught it.
// =============================================================================

#include <gtest/gtest.h>

#include <rate_monitor_cpp/recent_counter.hpp>

TEST(RecentCounter, LeetCodeExample1)
{
  // The official worked example: ping(1), ping(100), ping(3001), ping(3002)
  // must return 1, 2, 3, 3. Starting from the published example is the
  // cheapest way to check that your understanding of a problem matches.
  rate_monitor_cpp::RecentCounter counter;
  EXPECT_EQ(counter.ping(1), 1);
  EXPECT_EQ(counter.ping(100), 2);
  EXPECT_EQ(counter.ping(3001), 3);
  EXPECT_EQ(counter.ping(3002), 3);
}

TEST(RecentCounter, WindowBoundariesAreInclusive)
{
  // The window [t - 3000, t] includes BOTH endpoints. This is where off-by-one
  // errors live, so each boundary is tested explicitly rather than assumed.
  rate_monitor_cpp::RecentCounter counter;
  EXPECT_EQ(counter.ping(0), 1);       // window [-3000, 0]
  EXPECT_EQ(counter.ping(3000), 2);    // window [0, 3000]: 0 still in
  EXPECT_EQ(counter.ping(3001), 2);    // window [1, 3001]: 0 dropped
  EXPECT_EQ(counter.ping(6000), 3);    // window [3000, 6000]: 3000 still in
  EXPECT_EQ(counter.ping(6001), 3);    // window [3001, 6001]: 3000 out, 6001 in
}

TEST(RecentCounter, SaturatesAtWindowCapacity)
{
  // One event per millisecond, forever. Once t >= 3000 the window always holds
  // exactly 3001 events (t-3000 .. t inclusive) — the count stops growing.
  // This checks the pruning loop actually evicts, rather than just appending.
  rate_monitor_cpp::RecentCounter counter;
  for (int t = 0; t <= 4999; ++t) {
    const int expected = (t < 3000) ? (t + 1) : 3001;
    EXPECT_EQ(counter.ping(t), expected) << "at t=" << t;
  }
}

TEST(RecentCounter, CountAtPeekDoesNotRecordEvents)
{
  // The rate-monitor extension: count_at() must observe without recording.
  // If it recorded, the reporting timer would inflate the very count it
  // reports — a measurement that disturbs what it measures.
  rate_monitor_cpp::RecentCounter counter;
  EXPECT_EQ(counter.ping(0), 1);
  EXPECT_EQ(counter.ping(10), 2);
  for (int i = 0; i < 5; ++i) {
    EXPECT_EQ(counter.count_at(10), 2);   // repeated peeks change nothing
  }
  // count_at() must not affect subsequent ping() results either. (count_at is
  // only contracted for non-decreasing t — peeking at an older t than the
  // newest event is out of contract.)
  EXPECT_EQ(counter.ping(3005), 2);    // window [5, 3005]: {10, 3005}
  EXPECT_EQ(counter.ping(3011), 2);    // window [11, 3011]: {3005, 3011}
  EXPECT_EQ(counter.count_at(3011), 2);
}
