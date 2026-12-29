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
// lab_talker — the simplest possible ROS 2 node: a topic publisher.
//
// FOR SOMEONE WHO HAS NEVER USED ROS 2:
//   This is the "hello world" of ROS 2, and the best first file to read in
//   this repository. It is a rewrite of demo_nodes_cpp's `talker`, written
//   from scratch to show the minimum machinery a publishing node needs:
//
//     1. a class derived from rclcpp::Node   — the node itself
//     2. create_publisher(...)               — the outgoing channel
//     3. create_wall_timer(...)               — "do this every N seconds"
//     4. main(): init / spin / shutdown      — the program skeleton
//
//   Nothing else. No custom message type (it uses the built-in
//   example_interfaces/msg/String), no QoS tuning, no parameters beyond one.
//
// WHAT THE DAY'S LAB ASKED FOR:
//   "rewrite each demo yourself in C++" — this is the topic half of that.
//   Verified against the real demo on 2026-12-27: same topic name ("chatter"),
//   same message type, same QoS profile (RELIABLE / KEEP_LAST(7) / VOLATILE),
//   and the same rate — Lyrical's talker publishes at 1 Hz, measured with
//   `ros2 topic hz`, not the 10 Hz of ROS 1-era talkers.
//
//   Run it with:  ros2 run lab_demos_cpp lab_talker
//   Watch it with: ros2 topic echo /chatter
// =============================================================================

#include <chrono>     // std::chrono::duration — the timer's period type
#include <memory>     // std::make_shared
#include <string>

#include <rclcpp/rclcpp.hpp>   // the ROS 2 C++ client library

// A message type that already exists — no custom .msg file needed. The
// include path is snake_case (<pkg>/msg/<type>.hpp) while the type itself is
// PascalCase (example_interfaces::msg::String).
#include <example_interfaces/msg/string.hpp>

class LabTalker : public rclcpp::Node
{
public:
  LabTalker()
  : Node("lab_talker")   // the node's name; appears in `ros2 node list`
  {
    // declare_parameter<T>(name, default): configuration from the command
    // line (--ros-args -p rate_hz:=5.0) with a fallback. Declaring it here is
    // what makes the node adjustable without recompiling.
    rate_hz_ = declare_parameter<double>("rate_hz", 1.0);

    // create_publisher<MessageType>(topic_name, qos) registers this node as a
    // source on "chatter". rclcpp::QoS(7) sets the history depth to 7 — the
    // same profile the official demo uses, which is why `ros2 topic info -v`
    // reports KEEP_LAST (7) for both.
    chatter_pub_ = create_publisher<example_interfaces::msg::String>(
      "chatter", rclcpp::QoS(7));

    // create_wall_timer(period, callback) calls the callback every period.
    // 1.0 / rate_hz_ seconds = one publication per requested hertz. This is
    // the ROS way of expressing "repeat forever": no sleep loop, no busy wait,
    // and it shuts down cleanly with the node.
    timer_ = create_wall_timer(
      std::chrono::duration<double>(1.0 / rate_hz_),
      [this]() {publish();});

    RCLCPP_INFO(get_logger(), "Publishing 'chatter' at %.2f Hz", rate_hz_);
  }

private:
  // Called by the timer, rate_hz_ times per second.
  void publish()
  {
    // Message types are plain structs: default-construct, fill the fields,
    // publish. Serialisation is hidden from you.
    auto msg = example_interfaces::msg::String();
    msg.data = "Hello World " + std::to_string(count_++);
    chatter_pub_->publish(msg);   // fire-and-forget: no acknowledgment
    RCLCPP_DEBUG(get_logger(), "published: %s", msg.data.c_str());
  }

  // Members, not locals: these handles must outlive the callbacks that use
  // them. If the publisher or timer were destroyed, the topic would silently
  // stop having a source.
  rclcpp::Publisher<example_interfaces::msg::String>::SharedPtr chatter_pub_;
  rclcpp::TimerBase::SharedPtr timer_;
  double rate_hz_{1.0};
  int count_{0};
};

// =============================================================================
// The three lines every rclcpp program has:
//   init     set up the middleware for this process
//   spin     run the node's callbacks until shutdown is requested (blocks)
//   shutdown clean up
//
// spin() does not return on its own — Ctrl-C triggers the shutdown that ends
// it. A real robot program would install a signal handler or use a condition
// variable instead of relying on Ctrl-C.
// =============================================================================
int main(int argc, char ** argv)
{
  rclcpp::init(argc, argv);
  rclcpp::spin(std::make_shared<LabTalker>());
  rclcpp::shutdown();
  return 0;
}
