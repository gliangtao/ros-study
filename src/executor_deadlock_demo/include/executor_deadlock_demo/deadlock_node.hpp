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
// DeadlockNode — day 04's Build/Scenario item, in one class.
//
// THE BUG THIS CLASS CAN REPRODUCE (day 04 Scenario):
//   A timer callback makes a SYNCHRONOUS service call on a node whose
//   executor is single-threaded. The timer callback blocks the only thread;
//   the service response callback needs that same thread to run; the thread
//   is blocked waiting for the response. Nothing can make progress — the node
//   freezes. This is the classic "waiting callback blocks the response
//   callback" deadlock the plan's Check-after-answering names.
//
// THE THREE FIXES, selectable at runtime (see DeadlockMode):
//   1. kAsyncServiceCall — the timer callback sends the request ASYNC and
//      returns; a result callback (or a future) delivers the answer later.
//      The thread is never blocked, so no deadlock is possible. This is the
//      fix the plan prefers ("Prefer async with a callback").
//   2. kSeparateGroupsMte — keep the synchronous call, but put the timer and
//      the service client on DIFFERENT callback groups and run a
//      MultiThreadedExecutor. The response callback then has its own thread.
//   3. kSyncSingleThreaded — the broken configuration, kept deliberately so
//      the demo can reproduce the freeze on demand.
//
// WHY THE CLASS IS HEADER-ONLY:
//   Same reason as goal_action_server_cpp (day 02): the gtest constructs it
//   in-process, so it needs the definition, not just a declaration.
//
// MEASURING LATENCY (the Build item's second half):
//   Each mode stamps a start time when the timer fires and records the elapsed
//   time when the response arrives. run_latency_benchmark() sweeps the modes
//   and prints a table — that table IS the Done-when evidence ("compare
//   single- and multi-threaded execution").
// =============================================================================

#ifndef EXECUTOR_DEADLOCK_DEMO__DEADLOCK_NODE_HPP_
#define EXECUTOR_DEADLOCK_DEMO__DEADLOCK_NODE_HPP_

#include <atomic>
#include <chrono>
#include <cinttypes>
#include <memory>
#include <string>
#include <vector>

#include <rclcpp/rclcpp.hpp>
#include <rclcpp/executors/events_cbg_executor/events_cbg_executor.hpp>
#include <example_interfaces/srv/add_two_ints.hpp>

namespace executor_deadlock_demo
{

// The four configurations the demo can run. kSyncSingleThreaded is the broken
// one; the others are fixes. Keeping all four in one enum makes the benchmark
// table honest: same workload, only the configuration changes.
enum class DeadlockMode
{
  kSyncSingleThreaded,    // BROKEN: sync call on a single-threaded executor
  kAsyncSingleThreaded,   // FIX 1: async call, single-threaded executor
  kSyncMultiThreaded,     // FIX 2a: sync call, MTE, same group (still risky)
  kSyncMultiThreadedGroups,  // FIX 2b: sync call, MTE, separate callback groups
  kEventsCBG                 // FIX 3: sync call, EventsCBGExecutor, separate groups
};

// Defined inline in the header (not a separate .cpp) so the header-only class
// stays self-contained for the gtest, same pattern as the day-02 action server.
inline const char * mode_name(DeadlockMode mode)
{
  switch (mode) {
    case DeadlockMode::kSyncSingleThreaded:
      return "sync_single_threaded (BROKEN)";
    case DeadlockMode::kAsyncSingleThreaded:
      return "async_single_threaded (fix 1)";
    case DeadlockMode::kSyncMultiThreaded:
      return "sync_multi_threaded (fix 2a)";
    case DeadlockMode::kSyncMultiThreadedGroups:
      return "sync_multi_threaded_groups (fix 2b)";
    case DeadlockMode::kEventsCBG:
      return "events_cbg (fix 3)";
  }
  return "unknown";
}

class DeadlockNode : public rclcpp::Node
{
public:
  explicit DeadlockNode(
    DeadlockMode mode,
    const rclcpp::NodeOptions & options = rclcpp::NodeOptions(),
    const std::string & node_name = "deadlock_node")
  : Node(node_name, options), mode_(mode)
  {
    timer_period_ms_ = declare_parameter<int>("timer_period_ms", 100);
    service_name_ = declare_parameter<std::string>("service_name", "add_two_ints");
    // Executor thread pool size, used by the multi-threaded modes. Exposed as a
    // parameter so the "groups, not threads" finding can be swept at runtime
    // (day-04 notes: 2 MutuallyExclusive groups need exactly 2 threads).
    threads_ = declare_parameter<int>("threads", 4);

    switch (mode_) {
      case DeadlockMode::kSyncSingleThreaded:
      case DeadlockMode::kAsyncSingleThreaded:
      // Single-threaded executor is the default when you call spin() on a node
      // without an explicit executor; we create one explicitly for clarity.
        executor_ = std::make_shared<rclcpp::executors::SingleThreadedExecutor>();
        executor_->add_node(get_node_base_interface());
        break;
      case DeadlockMode::kSyncMultiThreaded:
      case DeadlockMode::kSyncMultiThreadedGroups:
        executor_ = std::make_shared<rclcpp::executors::MultiThreadedExecutor>(
        rclcpp::ExecutorOptions(), threads_);
        executor_->add_node(get_node_base_interface());
        break;
      case DeadlockMode::kEventsCBG:
        // Lyrical's callback-group-aware executor (day-03 Q6): schedules work
        // by callback group rather than by node. Same thread pool as the MTE
        // modes; the group split below is what makes it work, same as fix 2b.
        executor_ = std::make_shared<rclcpp::executors::EventsCBGExecutor>(
        rclcpp::ExecutorOptions(), threads_);
        executor_->add_node(get_node_base_interface());
        break;
    }

    // Callback groups: the "separate groups" modes (2b and 3) split them;
    // the others leave everything on the node's default (mutually exclusive)
    // group. That split is the whole difference between fix 2a (freezes) and
    // fixes 2b/3 (work) — see the day-04 notes.
    if (mode_ == DeadlockMode::kSyncMultiThreadedGroups ||
      mode_ == DeadlockMode::kEventsCBG)
    {
      timer_group_ = create_callback_group(
        rclcpp::CallbackGroupType::MutuallyExclusive);
      client_group_ = create_callback_group(
        rclcpp::CallbackGroupType::MutuallyExclusive);
    }

    make_interfaces();

    RCLCPP_INFO(
      get_logger(), "mode=%s timer=%dms service=%s",
      mode_name(mode_), timer_period_ms_, service_name_.c_str());
  }

  // Run the executor on a background thread; returns once stopped.
  void spin() {executor_->spin();}
  void stop() {executor_->cancel();}

  // Fire N timer callbacks synchronously from the calling thread and report
  // how many completed. Used by the benchmark to drive the timer without an
  // executor of its own.
  int fire_timer_callbacks(int count)
  {
    int fired = 0;
    for (int i = 0; i < count && rclcpp::ok(); ++i) {
      on_timer();
      ++fired;
    }
    return fired;
  }

  // Number of service responses received so far.
  int64_t responses_received() const {return responses_.load();}

  // Elapsed microseconds for the most recent completed round trip, or -1.
  int64_t last_latency_us() const {return last_latency_us_.load();}

private:
  void make_interfaces()
  {
    // The timer: fires every timer_period_ms_ and makes the service call.
    // The callback group it lands on depends on the mode (see constructor).
    const bool split_groups =
      (mode_ == DeadlockMode::kSyncMultiThreadedGroups) ||
      (mode_ == DeadlockMode::kEventsCBG);
    rclcpp::CallbackGroup::SharedPtr timer_group =
      split_groups ? timer_group_ : nullptr;
    timer_ = create_wall_timer(
      std::chrono::milliseconds(timer_period_ms_),
      [this]() {on_timer();},
      timer_group);

    // The service client. In the async mode the call is non-blocking; in the
    // sync modes it blocks the calling thread until the response arrives.
    rclcpp::CallbackGroup::SharedPtr client_group =
      split_groups ? client_group_ : nullptr;
    client_ = create_client<example_interfaces::srv::AddTwoInts>(
      service_name_, rclcpp::ServicesQoS(), client_group);
  }

  void on_timer()
  {
    const auto t0 = std::chrono::steady_clock::now();

    auto request =
      std::make_shared<example_interfaces::srv::AddTwoInts::Request>();
    request->a = 2;
    request->b = 3;

    if (!client_->service_is_ready()) {
      // In the broken mode this is exactly where the freeze shows up: the
      // timer keeps firing but no response ever arrives, because the thread
      // that would deliver the response is the thread running this callback.
      return;
    }

    if (mode_ == DeadlockMode::kAsyncSingleThreaded) {
      // FIX 1: send async, attach a result callback. The callback runs on the
      // executor thread when the response arrives — but because the timer
      // callback returned immediately, the thread is free to run it.
      // CallbackType is std::function<void(SharedFuture)> where SharedFuture
      // is std::shared_future<SharedResponse> (client.hpp:411-414). The
      // callback fires on the executor thread when the response arrives.
      client_->async_send_request(
        request,
        [this, t0](
          rclcpp::Client<example_interfaces::srv::AddTwoInts>::SharedFuture)
        {
          record_latency(t0);
        });
      return;
    }

    // Sync modes: block until the response arrives. In kSyncSingleThreaded
    // this blocks the ONLY thread, so the response callback can never run —
    // the deadlock. In the MTE modes the response has (hopefully) another
    // thread to run on.
    auto future = client_->async_send_request(request);
    auto status = future.wait_for(std::chrono::seconds(2));
    if (status == std::future_status::ready) {
      record_latency(t0);
    }
  }

  void record_latency(const std::chrono::steady_clock::time_point & t0)
  {
    const auto us = std::chrono::duration_cast<std::chrono::microseconds>(
      std::chrono::steady_clock::now() - t0).count();
    last_latency_us_.store(static_cast<int64_t>(us));
    responses_.fetch_add(1);
  }

  DeadlockMode mode_;
  std::shared_ptr<rclcpp::Executor> executor_;
  rclcpp::CallbackGroup::SharedPtr timer_group_;
  rclcpp::CallbackGroup::SharedPtr client_group_;
  rclcpp::TimerBase::SharedPtr timer_;
  rclcpp::Client<example_interfaces::srv::AddTwoInts>::SharedPtr client_;
  std::atomic<int64_t> responses_{0};
  std::atomic<int64_t> last_latency_us_{-1};
  int timer_period_ms_{100};
  int threads_{4};
  std::string service_name_;
};

}  // namespace executor_deadlock_demo

#endif  // EXECUTOR_DEADLOCK_DEMO__DEADLOCK_NODE_HPP_
