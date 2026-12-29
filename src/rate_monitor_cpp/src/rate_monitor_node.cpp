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
// rate_monitor — LeetCode 933 turned into a real ROS 2 node.
//
// FOR SOMEONE WHO HAS NEVER USED ROS 2:
//   This node subscribes to a topic and reports how fast messages are
//   arriving. It is the ROS-shaped version of the algorithm in
//   include/rate_monitor_cpp/recent_counter.hpp: every incoming message is
//   an "event" fed to RecentCounter::ping(), and a timer periodically asks
//   for the current window count.
//
//   Worth knowing: `ros2 topic hz <topic>` is the built-in CLI version of
//   exactly this monitor. This node exists to show how you would write one
//   yourself — the mechanics are identical, the numbers are the same.
//
//   Run it with:
//     ros2 run rate_monitor_cpp rate_monitor --ros-args
//       -p topic:=sensor_reading -p report_interval_ms:=1000
// =============================================================================

#include <chrono>
#include <memory>
#include <string>

#include <rclcpp/rclcpp.hpp>

#include <rate_monitor_cpp/recent_counter.hpp>
#include <sensor_interfaces/msg/sensor_reading.hpp>

class RateMonitor : public rclcpp::Node
{
public:
  RateMonitor()
  : Node("rate_monitor")
  {
    // Two settings, both settable from the command line without recompiling:
    // which topic to watch, and how often to report.
    topic_ = declare_parameter<std::string>("topic", "sensor_reading");
    report_interval_ms_ = declare_parameter<int>("report_interval_ms", 1000);

    start_time_ = now();   // t = 0 for the counter; see elapsed_ms()

    // --- THE SUBSCRIPTION (the "ping" side) --------------------------------
    // Every message that arrives calls on_message(), which records its arrival
    // time. Note the callback ignores the message payload entirely — a rate
    // monitor only cares that something arrived, not what it said.
    subscription_ = create_subscription<sensor_interfaces::msg::SensorReading>(
      topic_, rclcpp::SystemDefaultsQoS(),
      [this](std::shared_ptr<const sensor_interfaces::msg::SensorReading>)
      {
        on_message();
      });

    // --- THE TIMER (the "report" side) -------------------------------------
    // Fires every report_interval_ms_ and logs the current window count.
    report_timer_ = create_wall_timer(
      std::chrono::milliseconds(report_interval_ms_),
      [this]() {report();});

    RCLCPP_INFO(
      get_logger(), "Monitoring '%s' with a %d ms sliding window",
      topic_.c_str(), rate_monitor_cpp::RecentCounter::kWindowMs);
  }

private:
  // Called once per incoming message. This is the LeetCode 933 entry point:
  // record the event, get back the window count (which we discard — the
  // timer is what reports it).
  void on_message()
  {
    counter_.ping(elapsed_ms());
  }

  // Called by the timer, report_interval_ms_ times per second.
  void report()
  {
    // count_at() *peeks* without recording. If this called ping() instead,
    // every report would itself become an event and inflate the count being
    // measured — a measurement that disturbs what it measures. The gtest
    // CountAtPeekDoesNotRecordEvents pins this down.
    const int count = counter_.count_at(elapsed_ms());
    const double window_s = rate_monitor_cpp::RecentCounter::kWindowMs / 1000.0;
    RCLCPP_INFO(
      get_logger(), "'%s': %d messages in last %.1f s (%.2f msg/s)",
      topic_.c_str(), count, window_s,
      static_cast<double>(count) / window_s);
  }

  // Milliseconds since the node started. Two reasons for using elapsed time
  // rather than an absolute clock:
  //   1. The numbers stay small (int milliseconds, not epoch nanoseconds).
  //   2. It is non-decreasing, which is the monotonicity RecentCounter's
  //      sorted-deque invariant depends on. (Wall-clock steps backwards would
  //      violate it; ROS time is monotonic by construction.)
  int elapsed_ms() const
  {
    return static_cast<int>((now() - start_time_).nanoseconds() / 1000000);
  }

  // Members, not locals: the subscription, timer and counter must outlive the
  // callbacks that use them.
  rate_monitor_cpp::RecentCounter counter_;
  rclcpp::Subscription<sensor_interfaces::msg::SensorReading>::SharedPtr
    subscription_;
  rclcpp::TimerBase::SharedPtr report_timer_;
  rclcpp::Time start_time_;
  std::string topic_;
  int report_interval_ms_{1000};
};

int main(int argc, char ** argv)
{
  rclcpp::init(argc, argv);
  rclcpp::spin(std::make_shared<RateMonitor>());
  rclcpp::shutdown();
  return 0;
}
