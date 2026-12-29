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
// RecentCounter — LeetCode 933 "Number of Recent Calls", as plain C++.
//
// FOR SOMEONE WHO HAS NEVER USED ROS 2:
//   This file is deliberately free of ROS. It is the algorithm half of day
//   02's Code item, written as an ordinary header-only C++ class so it can be
//   unit-tested without a middleware in the loop. The ROS wiring lives in
//   ../src/rate_monitor_node.cpp, which feeds this class with real message
//   arrival times.
//
// THE PROBLEM (semantics verified against the official statement, fetched
// from leetcode.cn on 2026-12-27 — do not trust memory or blog summaries):
//   ping(t) records an event at time t (milliseconds) and returns how many
//   events fall in the *inclusive* window [t - 3000, t]. The problem
//   guarantees t is strictly increasing.
//
// THE IDEA:
//   Because t only ever increases, the arrival times are already sorted. A
//   std::deque therefore works as a sliding window: append the new time at
//   the back, then discard from the front everything older than the window.
//   Each event is pushed once and popped at most once, so the whole sequence
//   is O(n) — O(1) amortised per ping. No searching, no sorting, no map.
//
// WHY A HEADER-ONLY CLASS:
//   The gtest (../test/test_recent_counter.cpp) includes this file directly
//   and needs no ROS linkage at all. Keeping the algorithm in a header makes
//   that trivial and keeps the ROS-dependent code in exactly one place.
// =============================================================================

#ifndef RATE_MONITOR_CPP__RECENT_COUNTER_HPP_
#define RATE_MONITOR_CPP__RECENT_COUNTER_HPP_

#include <algorithm>   // std::lower_bound
#include <deque>       // the sliding window

namespace rate_monitor_cpp
{

class RecentCounter
{
public:
  // Record an event at time t (ms) and return the number of events in the
  // inclusive window [t - 3000, t]. This is the LeetCode 933 entry point.
  int ping(int t)
  {
    // 1. Append. Times arrive in increasing order, so the deque stays
    //    sorted for free — no insertion sort needed.
    calls_.push_back(t);

    // 2. Prune the front. Anything strictly older than t - 3000 has left the
    //    window. Note the comparison: "< t - kWindowMs" keeps the event at
    //    exactly t - 3000, because the window is inclusive at both ends.
    //    Getting this boundary wrong is the classic off-by-one here — my
    //    first three test expectations were wrong in exactly this way.
    while (calls_.front() < t - kWindowMs) {
      calls_.pop_front();
    }

    // 3. Answer. The window is a contiguous prefix of the deque, so its
    //    size *is* the count. O(1).
    return static_cast<int>(calls_.size());
  }

  // NOT part of LeetCode 933 — this is the rate-monitor extension.
  //
  // It answers "how many events are in the window ending at t?" *without*
  // recording an event. That distinction matters: the reporting timer in
  // rate_monitor_node.cpp calls this every second, and if it called ping()
  // instead, every report would itself become an event and inflate the count
  // it was measuring. The test CountAtPeekDoesNotRecordEvents exists purely
  // to pin that behaviour down.
  //
  // Contract: t must be non-decreasing (same assumption as ping — the deque
  // is sorted, and binary search on unsorted data is meaningless). Peeking
  // at an older t than the newest event is out of contract.
  int count_at(int t) const
  {
    // std::lower_bound finds the first arrival time >= t - 3000, i.e. the
    // first element still inside the window. Everything from there to the end
    // is in the window, so the count is the distance between the two.
    const auto first_in_window = std::lower_bound(
      calls_.begin(), calls_.end(), t - kWindowMs);
    return static_cast<int>(calls_.end() - first_in_window);
  }

  // The window width, in milliseconds. constexpr so it is a compile-time
  // constant; public so the node can log/report it without duplicating the
  // number (one source of truth).
  static constexpr int kWindowMs = 3000;

private:
  // Arrival times, kept in increasing order. A deque gives O(1) push_back and
  // O(1) pop_front; a vector would make the front pops O(n).
  std::deque<int> calls_;
};

}  // namespace rate_monitor_cpp

#endif  // RATE_MONITOR_CPP__RECENT_COUNTER_HPP_
