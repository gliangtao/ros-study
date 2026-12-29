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
// The day 02 "Done when" gate: tests covering success, timeout and
// cancellation of the NavigateToGoal action.
//
// FOR SOMEONE WHO HAS NEVER USED ROS 2 — OR NEVER WRITTEN A TEST:
//   These are GoogleTest (gtest) tests. Each TEST(Suite, Name) is a plain
//   function that arranges something, acts, and asserts. The interesting part
//   here is not the assertions but the *harness* around them: an action test
//   needs a real executor running, because actions are asynchronous by
//   definition. The helpers below exist to make that manageable:
//
//     ensure_rclcpp_init()  initialise the middleware exactly once
//     Spinner               run an executor on a background thread
//     wait_until()          poll a condition until a deadline
//     make_goal()           build a goal message
//     step_options()        inject parameters into a node
//     make_client()         connect a client to a server by name
//
// WHY EACH TEST USES ITS OWN NAMESPACE:
//   DDS discovery is global to the machine — two nodes with the same name in
//   the same namespace would find each other and interfere. Giving each server
//   a distinct namespace (/test_success, /test_cancel, /test_timeout) makes the
//   tests independent, so one cannot flake because of another.
// =============================================================================

#include <gtest/gtest.h>

#include <chrono>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include <rclcpp/rclcpp.hpp>
#include <rclcpp_action/rclcpp_action.hpp>

#include <goal_action_server_cpp/navigate_to_goal_server.hpp>
#include <sensor_interfaces/action/navigate_to_goal.hpp>

namespace
{

// Short aliases for the verbose generated/action-library types.
using NavigateToGoal = sensor_interfaces::action::NavigateToGoal;
using ResultCode = rclcpp_action::ResultCode;

// rclcpp::init() must be called before any node is created, and calling it
// twice is an error. std::once_flag + call_once guarantees it happens exactly
// once no matter how many tests run in this process.
void ensure_rclcpp_init()
{
  static std::once_flag flag;
  std::call_once(flag, []() {rclcpp::init(0, nullptr);});
}

// RAII harness: spins a MultiThreadedExecutor over the given nodes on a
// background thread, and stops/joins it in the destructor.
//
// Declaration order matters: a Spinner must be declared AFTER the nodes it
// spins, because its destructor joins the thread — if it were destroyed
// first, the executor could still be touching nodes that are being torn down.
class Spinner
{
public:
  explicit Spinner(const std::vector<rclcpp::Node::SharedPtr> & nodes)
  {
    executor_ = std::make_shared<rclcpp::executors::MultiThreadedExecutor>();
    for (const auto & node : nodes) {
      executor_->add_node(node);
    }
    thread_ = std::thread([this]() {executor_->spin();});
  }

  ~Spinner()
  {
    executor_->cancel();          // ask spin() to return
    if (thread_.joinable()) {
      thread_.join();             // wait for it to actually stop
    }
  }

  // A harness that owns a thread must not be copied.
  Spinner(const Spinner &) = delete;
  Spinner & operator=(const Spinner &) = delete;

private:
  std::shared_ptr<rclcpp::executors::MultiThreadedExecutor> executor_;
  std::thread thread_;
};

// Poll a condition until it becomes true or the timeout expires. Returns
// whether it became true. Used instead of a fixed sleep, so the tests are
// both faster and less flaky: they wait for the state they care about.
template<typename Predicate>
bool wait_until(Predicate predicate, std::chrono::milliseconds timeout)
{
  const auto deadline = std::chrono::steady_clock::now() + timeout;
  while (std::chrono::steady_clock::now() < deadline) {
    if (predicate()) {
      return true;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
  return predicate();   // one last check after the deadline
}

// async_send_goal takes the goal *by const reference*, not by shared
// an API shape worth knowing, because it differs from what you might expect.
NavigateToGoal::Goal make_goal(double x, double y)
{
  NavigateToGoal::Goal goal;
  goal.goal_pose.position.x = x;
  goal.goal_pose.position.y = y;
  return goal;
}

// Parameters are how a node is configured. NodeOptions::parameter_overrides
// injects them programmatically — the equivalent of passing
// `--ros-args -p step_duration_ms:=200 -p num_steps:=100` on the command
// line, but without spawning a process.
rclcpp::NodeOptions step_options(int step_duration_ms, int num_steps)
{
  rclcpp::NodeOptions options;
  options.parameter_overrides(
    {
      rclcpp::Parameter("step_duration_ms", step_duration_ms),
      rclcpp::Parameter("num_steps", num_steps),
    });
  return options;
}

// Action names resolve namespace-scopically (no node-name element, unlike
// services): a server in namespace N exposes /N/navigate_to_goal. That is why
// each test's server gets its own namespace. get_name()/get_namespace()
// return const char*, so the string must be built via std::string.
rclcpp_action::Client<NavigateToGoal>::SharedPtr make_client(
  const rclcpp::Node::SharedPtr & client_node,
  const rclcpp::Node::SharedPtr & server)
{
  return rclcpp_action::create_client<NavigateToGoal>(
    client_node,
    std::string(server->get_namespace()) + "/navigate_to_goal");
}

}  // namespace

// -----------------------------------------------------------------------------
// GATE 1 — success: a goal runs to completion and reports SUCCEEDED.
// -----------------------------------------------------------------------------
TEST(NavigateToGoalAction, GoalSucceeds)
{
  ensure_rclcpp_init();
  // 5 steps of 10 ms: fast enough to keep the test quick, slow enough that
  // the asynchronous path is genuinely exercised.
  auto server = std::make_shared<goal_action_server_cpp::NavigateToGoalServer>(
    step_options(10, 5), "srv_success", "/test_success");
  auto client_node = std::make_shared<rclcpp::Node>("cli_success");
  Spinner spinner({server, client_node});   // declared after the nodes
  auto client = make_client(client_node, server);

  // async_send_goal returns a future that resolves when the server accepts
  // (or rejects) the goal. wait_for() avoids hanging forever if something is
  // wrong — a test that cannot finish is worse than one that fails.
  auto send_future = client->async_send_goal(make_goal(3.0, 4.0));
  ASSERT_EQ(
    send_future.wait_for(std::chrono::seconds(10)),
    std::future_status::ready);
  auto goal_handle = send_future.get();
  ASSERT_NE(goal_handle, nullptr);   // nullptr would mean the goal was rejected

  // async_get_result returns a future that resolves when the goal reaches a
  // terminal state (succeeded, canceled or aborted).
  auto result_future = client->async_get_result(goal_handle);
  ASSERT_EQ(
    result_future.wait_for(std::chrono::seconds(15)),
    std::future_status::ready);
  const auto wrapped = result_future.get();
  EXPECT_EQ(wrapped.code, ResultCode::SUCCEEDED);
  ASSERT_NE(wrapped.result, nullptr);
  EXPECT_TRUE(wrapped.result->success);
  // 3-4-5 triangle: the distance from the origin is exactly 5. A chosen value
  // with a known answer, so the assertion is meaningful, not tautological.
  EXPECT_NEAR(wrapped.result->distance_travelled, 5.0, 1e-6);
}

// -----------------------------------------------------------------------------
// GATE 2 — cancellation: a cancel request is honoured and the goal ends
// CANCELED, not SUCCEEDED.
// -----------------------------------------------------------------------------
TEST(NavigateToGoalAction, GoalIsCanceled)
{
  ensure_rclcpp_init();
  // 100 steps * 200 ms = 20 s if it is never canceled. The test must cancel
  // it well before that, or it would hang.
  auto server = std::make_shared<goal_action_server_cpp::NavigateToGoalServer>(
    step_options(200, 100), "srv_cancel", "/test_cancel");
  auto client_node = std::make_shared<rclcpp::Node>("cli_cancel");
  Spinner spinner({server, client_node});
  auto client = make_client(client_node, server);

  auto send_future = client->async_send_goal(make_goal(1.0, 1.0));
  ASSERT_EQ(
    send_future.wait_for(std::chrono::seconds(10)),
    std::future_status::ready);
  auto goal_handle = send_future.get();
  ASSERT_NE(goal_handle, nullptr);

  auto result_future = client->async_get_result(goal_handle);
  // Let the goal get a few steps in, so the cancellation is genuinely
  // mid-flight rather than before execution starts.
  std::this_thread::sleep_for(std::chrono::milliseconds(400));
  auto cancel_future = client->async_cancel_goal(goal_handle);
  ASSERT_EQ(
    cancel_future.wait_for(std::chrono::seconds(5)),
    std::future_status::ready);

  // The goal must reach the CANCELED terminal state. wait_until polls instead
  // of sleeping a fixed amount, so the test is both faster and less flaky.
  ASSERT_TRUE(wait_until(
      [goal_handle]() {
        return goal_handle->get_status() ==
               static_cast<int8_t>(ResultCode::CANCELED);
    }, std::chrono::seconds(5)));
  EXPECT_EQ(
    goal_handle->get_status(), static_cast<int8_t>(ResultCode::CANCELED));
}

// -----------------------------------------------------------------------------
// GATE 3 — timeout: a client that stops waiting does not hang, and the goal
// can still be cleaned up afterwards.
// -----------------------------------------------------------------------------
TEST(NavigateToGoalAction, ClientTimesOutWaitingForResult)
{
  ensure_rclcpp_init();
  // 100000 steps * 100 ms ≈ 2.8 h — far beyond the test's patience, but
  // step is short enough that a cancel is honoured promptly afterwards.
  auto server = std::make_shared<goal_action_server_cpp::NavigateToGoalServer>(
    step_options(100, 100000), "srv_timeout", "/test_timeout");
  auto client_node = std::make_shared<rclcpp::Node>("cli_timeout");
  Spinner spinner({server, client_node});
  auto client = make_client(client_node, server);

  auto send_future = client->async_send_goal(make_goal(0.0, 0.0));
  ASSERT_EQ(
    send_future.wait_for(std::chrono::seconds(10)),
    std::future_status::ready);
  auto goal_handle = send_future.get();
  ASSERT_NE(goal_handle, nullptr);

  auto result_future = client->async_get_result(goal_handle);
  // The point of this test: waiting must be *bounded*. A client that gives up
  // after 300 ms should see a timeout, not a hang.
  EXPECT_EQ(
    result_future.wait_for(std::chrono::milliseconds(300)),
    std::future_status::timeout);

  // Cleanup: cancel so the server's execute thread ends before the test
  // tears down. Without this, a detached thread would outlive its node.
  client->async_cancel_goal(goal_handle);
  EXPECT_TRUE(wait_until(
      [goal_handle]() {
        return goal_handle->get_status() ==
               static_cast<int8_t>(ResultCode::CANCELED);
    }, std::chrono::seconds(5)));
}
