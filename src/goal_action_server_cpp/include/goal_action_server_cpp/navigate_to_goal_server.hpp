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
// NavigateToGoalServer — the ACTION pattern, with a bounded thread pool.
//
// FOR SOMEONE WHO HAS NEVER USED ROS 2:
//   An *action* is a long-running job with three channels:
//     Goal      — what the caller wants (sent once, up front)
//     Feedback  — progress while it runs (sent many times)
//     Result    — the final outcome (sent once, at the end)
//   Sending a goal returns immediately; the caller is not blocked. The goal
//   can also be cancelled, and the server is expected to honour that.
//
//   This is the answer to day 02's scenario ("should 'drive to goal' be a
//   service?"). No: a drive is long, the caller wants progress, and it may be
//   called off. A service call would block the caller for the whole drive and
//   could not be cancelled.
//
// WHY THIS IS A HEADER, NOT A .cpp:
//   The gtest in ../test/test_navigate_to_goal.cpp constructs this class
//   in-process, so it needs the definition, not just a declaration. Putting
//   the class in a header lets both the executable (src/main.cpp) and the
//   test include the same code — one implementation, no duplication.
//
// THE SIMULATED MOTION:
//   There is no real robot here. A goal "completes" after num_steps steps of
//   step_duration_ms each; every step publishes one feedback message, and a
//   cancellation request is honoured between steps. That is enough to exercise
//   the full action lifecycle — which is what the gate tests check.
//
// -----------------------------------------------------------------------------
// TWO DESIGN DECISIONS WORTH LEARNING FROM (see notes.md for the full story):
//
//   1. BOUNDED THREAD POOL, NOT DETACHED THREADS.
//      The first version did `std::thread(...).detach()` per goal. That has
//      four problems: nothing can join the thread (so node destruction can
//      race with a running goal that captured `this`); the thread count is
//      unbounded (a goal flood exhausts the machine); shutdown does not wait
//      for in-flight goals; and a detached thread outliving its node is
//      undefined behaviour waiting to happen. Here, workers are owned
//      std::thread objects, joined in the destructor, fed by a bounded queue
//      behind a condition_variable. Concurrency is capped at `max_workers`,
//      goals queue up to `max_queue_size` (rejecting excess goals at admission
//      for real backpressure), and destruction is deterministic.
//
//   2. PARAMETERS ARE AN IMMUTABLE SNAPSHOT PER GOAL.
//      step_duration_ms_ / num_steps_ used to be plain members read by every
//      running goal. If they were ever made mutable (a parameter callback, a
//      `ros2 param set`), a goal in flight would read torn values. Now the
//      parameters live in a small immutable Config struct, validated all-or-
//      nothing on a staged copy, swapped atomically under a mutex, and each
//      goal takes its own snapshot at start. Changing a parameter therefore
//      affects *future* goals only — a well-defined, documented behaviour
//      instead of a latent race.
// =============================================================================

#ifndef GOAL_ACTION_SERVER_CPP__NAVIGATE_TO_GOAL_SERVER_HPP_
#define GOAL_ACTION_SERVER_CPP__NAVIGATE_TO_GOAL_SERVER_HPP_

#include <chrono>              // std::chrono::milliseconds for the step delay
#include <cmath>               // std::sqrt for the distance
#include <condition_variable>  // to wake/sleep pool workers
#include <memory>              // std::make_shared / shared_ptr
#include <mutex>               // std::mutex, std::lock_guard, std::unique_lock
#include <queue>               // the bounded goal queue
#include <string>
#include <thread>              // std::thread, std::jthread-free C++17 portability
#include <vector>              // the worker threads

#include <geometry_msgs/msg/pose.hpp>   // the goal's position/orientation type
#include <rclcpp/rclcpp.hpp>
#include <rclcpp_action/rclcpp_action.hpp>  // the action client library

#include <sensor_interfaces/action/navigate_to_goal.hpp>  // generated from
                                // src/sensor_interfaces/action/*.action

namespace goal_action_server_cpp
{

// Type aliases keep the verbose generated names readable. rclcpp_action wraps
// each action type in a template; these two aliases are used throughout.
using NavigateToGoal = sensor_interfaces::action::NavigateToGoal;
using GoalHandle = rclcpp_action::ServerGoalHandle<NavigateToGoal>;

class NavigateToGoalServer : public rclcpp::Node
{
public:
  // ---------------------------------------------------------------------------
  // Configuration: an immutable snapshot handed to each goal.
  //
  // Why a struct and not two int members? Because a goal must not observe a
  // parameter change half-way through. Taking a copy at goal start makes the
  // semantics obvious: "the settings in effect when this goal was accepted".
  // ---------------------------------------------------------------------------
  struct Config
  {
    int step_duration_ms{100};
    int num_steps{10};
  };

  // Action names resolve *namespace*-scopically, not node-scopically — this
  // surprised me on day 02 and is worth knowing:
  //   - a service on node "foo" is exposed as /foo/<service_name>
  //   - an action on a node in namespace N is exposed as /N/<action_name>
  // (no node-name element). Verified live with `ros2 action list`. The tests
  // exploit this by giving each server its own namespace.
  explicit NavigateToGoalServer(
    const rclcpp::NodeOptions & options = rclcpp::NodeOptions(),
    const std::string & node_name = "navigate_to_goal_server",
    const std::string & namespace_ = "/",
    size_t max_workers = 4,
    size_t max_queue_size = 16)
  : Node(node_name, namespace_, options),
    max_workers_(max_workers > 0 ? max_workers : 1),
    max_queue_size_(max_queue_size > 0 ? max_queue_size : 1)
  {
    // --- parameters -----------------------------------------------------
    // Declared here so they are introspectable (`ros2 param list`) and
    // settable at launch. The *values* are stored in config_ below (and
    // max_queue_size_ for admission backpressure); these declarations only
    // register the names with the parameter system.
    declare_parameter<int>("step_duration_ms", config_.step_duration_ms);
    declare_parameter<int>("num_steps", config_.num_steps);
    declare_parameter<int>("max_workers", static_cast<int>(max_workers_));
    declare_parameter<int>("max_queue_size", static_cast<int>(max_queue_size_));

    // Read the declared values into the immutable config. get_parameter throws
    // if a declaration is missing, which is the behaviour we want at startup.
    config_.step_duration_ms =
      static_cast<int>(get_parameter("step_duration_ms").as_int());
    config_.num_steps = static_cast<int>(get_parameter("num_steps").as_int());

    // Clamp non-positive launch overrides so the queue always has a valid bound.
    const auto declared_queue_size =
      static_cast<int>(get_parameter("max_queue_size").as_int());
    if (declared_queue_size > 0) {
      max_queue_size_ = static_cast<size_t>(declared_queue_size);
    }

    // --- parameter change callback ----------------------------------------
    // Validates the entire batch atomically before mutating state. A goal in
    // flight keeps its own snapshot, so a change affects future goals only.
    param_callback_handle_ = add_on_set_parameters_callback(
      [this](const std::vector<rclcpp::Parameter> & params)
      {
        return on_parameters(params);
      });

    // --- the bounded worker pool ------------------------------------------
    // Workers block on the condition variable until a goal arrives or shutdown
    // is requested. Bounded by max_workers_: concurrency is capped, and excess
    // goals queue (up to max_queue_size_) rather than spawning unbounded threads.
    for (size_t i = 0; i < max_workers_; ++i) {
      workers_.emplace_back([this]() {worker_loop();});
    }

    // --- the action server ------------------------------------------------
    // create_server<ActionType>(node, action_name, on_goal, on_cancel,
    // on_execute) registers the action. The three callbacks are the three
    // questions an action server must answer:
    //   1. a goal arrived      -> accept it, or reject it?
    //   2. a cancel arrived    -> accept the cancellation, or refuse?
    //   3. an accepted goal    -> do the work (this is the long part)
    action_server_ = rclcpp_action::create_server<NavigateToGoal>(
      this, "navigate_to_goal",
      [this](const rclcpp_action::GoalUUID &,
      std::shared_ptr<const NavigateToGoal::Goal>)
      {
        // Enforce bounded-queue backpressure at admission: if shutdown is in
        // progress or the queue is already at max_queue_size_, REJECT before
        // accepting the goal. A real server would also check reachability and
        // robot health here.
        std::lock_guard<std::mutex> lock(queue_mutex_);
        if (shutdown_ || goals_.size() >= max_queue_size_) {
          RCLCPP_WARN(
            get_logger(),
            "Goal rejected due to backpressure (shutdown=%d, queue=%zu/%zu)",
            static_cast<int>(shutdown_), goals_.size(), max_queue_size_);
          return rclcpp_action::GoalResponse::REJECT;
        }
        RCLCPP_INFO(get_logger(), "Goal accepted");
        return rclcpp_action::GoalResponse::ACCEPT_AND_EXECUTE;
      },
      [](const std::shared_ptr<GoalHandle>)
      {
        // Accept every cancellation request. The server is still obliged to
        // *honour* it — see execute() below, which checks is_canceling().
        return rclcpp_action::CancelResponse::ACCEPT;
      },
      [this](const std::shared_ptr<GoalHandle> goal_handle)
      {
        // Enqueue instead of spawning a thread. If another goal filled the
        // queue in the race window between handle_goal and handle_accepted,
        // abort cleanly so the caller still receives a terminal goal state.
        if (!try_enqueue_goal(goal_handle)) {
          auto result = std::make_shared<NavigateToGoal::Result>();
          result->success = false;
          result->distance_travelled = 0.0;
          goal_handle->abort(result);
          RCLCPP_WARN(get_logger(), "Goal aborted: bounded queue full");
        }
      });
  }

  // ---------------------------------------------------------------------------
  // Destructor: stop ingress, stop the pool, and join every worker.
  //
  // Resetting action_server_ first stops new action callbacks from entering
  // while teardown runs. With detached threads there is no moment at which
  // "the node is gone and nothing is running" is true; here, after this
  // returns, every worker has finished and been joined, so `this` is safe to
  // destroy.
  // ---------------------------------------------------------------------------
  ~NavigateToGoalServer() override
  {
    action_server_.reset();

    {
      std::lock_guard<std::mutex> lock(queue_mutex_);
      shutdown_ = true;
      // Wake every worker so none is left blocked on the condition variable.
      queue_cv_.notify_all();
    }
    for (auto & worker : workers_) {
      if (worker.joinable()) {
        worker.join();
      }
    }
  }

  // A node owns OS threads; copying one would double-join or leak.
  NavigateToGoalServer(const NavigateToGoalServer &) = delete;
  NavigateToGoalServer & operator=(const NavigateToGoalServer &) = delete;

private:
  // ---------------------------------------------------------------------------
  // Parameter handling: validate the full batch, then swap atomically.
  //
  // Stages every change onto local copies (`staged` and `staged_max_queue_size`)
  // first. If any parameter in a multi-parameter set_parameters call fails
  // type or range validation, we return early without touching `config_` or
  // `max_queue_size_` — true all-or-nothing semantics.
  // ---------------------------------------------------------------------------
  rcl_interfaces::msg::SetParametersResult on_parameters(
    const std::vector<rclcpp::Parameter> & params)
  {
    rcl_interfaces::msg::SetParametersResult result;
    result.successful = true;

    Config staged = current_config();
    size_t staged_max_queue_size = 0;
    bool queue_size_changed = false;
    {
      std::lock_guard<std::mutex> lock(queue_mutex_);
      staged_max_queue_size = max_queue_size_;
    }

    for (const auto & param : params) {
      if (param.get_name() == "step_duration_ms") {
        if (param.get_type() != rclcpp::ParameterType::PARAMETER_INTEGER) {
          result.successful = false;
          result.reason = "step_duration_ms must be an integer";
          return result;
        }
        const auto value = static_cast<int>(param.as_int());
        if (value <= 0) {
          result.successful = false;
          result.reason = "step_duration_ms must be > 0";
          return result;
        }
        staged.step_duration_ms = value;
      } else if (param.get_name() == "num_steps") {
        if (param.get_type() != rclcpp::ParameterType::PARAMETER_INTEGER) {
          result.successful = false;
          result.reason = "num_steps must be an integer";
          return result;
        }
        const auto value = static_cast<int>(param.as_int());
        if (value <= 0) {
          result.successful = false;
          result.reason = "num_steps must be > 0";
          return result;
        }
        staged.num_steps = value;
      } else if (param.get_name() == "max_queue_size") {
        if (param.get_type() != rclcpp::ParameterType::PARAMETER_INTEGER) {
          result.successful = false;
          result.reason = "max_queue_size must be an integer";
          return result;
        }
        const auto value = param.as_int();
        if (value <= 0) {
          result.successful = false;
          result.reason = "max_queue_size must be > 0";
          return result;
        }
        staged_max_queue_size = static_cast<size_t>(value);
        queue_size_changed = true;
      }
    }

    // All parameters in the batch passed; commit both snapshots under their
    // respective mutexes so readers never see partial or torn state.
    {
      std::lock_guard<std::mutex> lock(config_mutex_);
      config_ = staged;
    }
    if (queue_size_changed) {
      std::lock_guard<std::mutex> lock(queue_mutex_);
      max_queue_size_ = staged_max_queue_size;
    }
    return result;
  }

  // Current configuration snapshot. Taken under the mutex, copied out, so a
  // goal never reads a half-updated Config.
  Config current_config() const
  {
    std::lock_guard<std::mutex> lock(config_mutex_);
    return config_;
  }

  // ---------------------------------------------------------------------------
  // The pool: a bounded queue plus fixed workers.
  // ---------------------------------------------------------------------------
  bool try_enqueue_goal(const std::shared_ptr<GoalHandle> goal_handle)
  {
    {
      std::lock_guard<std::mutex> lock(queue_mutex_);
      if (shutdown_ || goals_.size() >= max_queue_size_) {
        return false;
      }
      goals_.push(goal_handle);
    }
    queue_cv_.notify_one();   // wake one idle worker
    return true;
  }

  // Runs on each worker thread for the lifetime of the node. Exits only once
  // shutdown_ is set AND queued goals are drained — which the destructor
  // guarantees before joining.
  void worker_loop()
  {
    while (true) {
      std::shared_ptr<GoalHandle> goal_handle;
      {
        std::unique_lock<std::mutex> lock(queue_mutex_);
        queue_cv_.wait(lock, [this]() {return shutdown_ || !goals_.empty();});
        if (shutdown_ && goals_.empty()) {
          return;
        }
        goal_handle = goals_.front();
        goals_.pop();
      }
      // Outside the lock: the goal's work may block (sleeps between steps).
      execute(goal_handle, current_config());
    }
  }

  // The work itself. Runs on a pool worker thread. `config` is a snapshot
  // taken when the goal was dequeued, so a parameter change mid-goal cannot
  // affect it.
  void execute(
    const std::shared_ptr<GoalHandle> goal_handle, const Config & config)
  {
    const auto goal = goal_handle->get_goal();
    auto feedback = std::make_shared<NavigateToGoal::Feedback>();
    auto result = std::make_shared<NavigateToGoal::Result>();

    const int steps = config.num_steps > 0 ? config.num_steps : 1;
    const auto step = std::chrono::milliseconds(config.step_duration_ms);

    // The main loop: one iteration per "step" of the simulated drive.
    // rclcpp::ok() is checked so that Ctrl-C / shutdown stops the loop
    // instead of leaving a thread running after the node is gone.
    for (int i = 1; i <= steps && rclcpp::ok(); ++i) {
      // Cancellation is cooperative: the server decides when to stop. A
      // cancel request sets a flag; is_canceling() reads it. Nothing forces
      // the goal to stop mid-step — that is why the check is at the top.
      if (goal_handle->is_canceling()) {
        result->success = false;
        result->distance_travelled = 0.0;
        goal_handle->canceled(result);   // terminal state: CANCELED
        RCLCPP_INFO(
          get_logger(), "Goal canceled after %d of %d steps", i - 1, steps);
        return;
      }
      feedback->percent_complete = 100.0 * i / steps;
      goal_handle->publish_feedback(feedback);   // Feedback channel
      std::this_thread::sleep_for(step);
    }

    if (!rclcpp::ok()) {
      return;  // Shutdown requested mid-goal; leave the goal state alone.
    }
    result->success = true;
    result->distance_travelled = distance_from_origin(goal->goal_pose);
    goal_handle->succeed(result);   // terminal state: SUCCEEDED
    RCLCPP_INFO(
      get_logger(), "Goal succeeded, distance=%.3f",
      result->distance_travelled);
  }

  // Euclidean distance from the origin — the "how far did we travel" figure
  // reported in the Result. A 3-4-5 goal yields exactly 5.0, which is what
  // the success test asserts.
  static double distance_from_origin(const geometry_msgs::msg::Pose & pose)
  {
    const double x = pose.position.x;
    const double y = pose.position.y;
    const double z = pose.position.z;
    return std::sqrt(x * x + y * y + z * z);
  }

  rclcpp_action::Server<NavigateToGoal>::SharedPtr action_server_;
  rclcpp::node_interfaces::OnSetParametersCallbackHandle::SharedPtr
    param_callback_handle_;

  // --- pool state ---------------------------------------------------------
  // queue_mutex_ guards goals_, max_queue_size_, and shutdown_;
  // config_mutex_ guards config_. Two mutexes on purpose: a parameter change
  // must not block goal dispatch, and a busy queue must not block a parameter
  // read (except when max_queue_size itself is read/updated).
  std::mutex queue_mutex_;
  std::condition_variable queue_cv_;
  std::queue<std::shared_ptr<GoalHandle>> goals_;
  bool shutdown_{false};
  std::vector<std::thread> workers_;
  size_t max_workers_;
  size_t max_queue_size_;

  mutable std::mutex config_mutex_;
  Config config_;
};

}  // namespace goal_action_server_cpp

#endif  // GOAL_ACTION_SERVER_CPP__NAVIGATE_TO_GOAL_SERVER_HPP_
