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
// sensor_publisher — the TOPIC pattern, in its simplest form.
//
// FOR SOMEONE WHO HAS NEVER USED ROS 2:
//   A *node* is one running program. A *topic* is a named bus that nodes
//   exchange messages over. A node that sends on a topic is a *publisher*;
//   a node that receives is a *subscriber*. Publishing is fire-and-forget:
//   the sender does not know, and does not care, who is listening, whether
//   anyone is listening at all, or whether a message was delivered.
//
//   This file is the publisher half. It emits a synthetic sine wave on the
//   topic "sensor_reading" so that other nodes (sensor_processor,
//   rate_monitor) have something realistic to consume.
//
//   Run it with:
//     ros2 run sensor_publisher_cpp sensor_publisher --ros-args
//       -p rate_hz:=10.0 -p sensor_id:=imu
//
// THE FOUR IDEAS THIS FILE DEMONSTRATES:
//   1. Subclassing rclcpp::Node — every ROS program is a node.
//   2. declare_parameter — configuration from the command line.
//   3. create_publisher + publish — sending messages.
//   4. create_wall_timer — "do this every N seconds", without a sleep loop.
// =============================================================================

#include <chrono>     // std::chrono::duration — the timer's period type
#include <cmath>      // std::sin
#include <string>

#include <rclcpp/rclcpp.hpp>   // the ROS 2 C++ client library

// The generated header for our custom message. Note the include path is
// snake_case even though the file on disk is SensorReading.msg:
//   src/sensor_interfaces/msg/SensorReading.msg
//   -> #include <sensor_interfaces/msg/sensor_reading.hpp>
// The type inside is still PascalCase: sensor_interfaces::msg::SensorReading.
#include <sensor_interfaces/msg/sensor_reading.hpp>

class SensorPublisher : public rclcpp::Node
{
public:
  SensorPublisher()
  : Node("sensor_publisher")   // the node's name; shows up in `ros2 node list`
  {
    // --- 1. PARAMETERS ---------------------------------------------------
    // declare_parameter<T>(name, default) reads a setting from the command
    // line (--ros-args -p rate_hz:=10.0) and falls back to the default.
    // Declaring here, rather than reading argv by hand, is what makes a node
    // configurable without recompiling — and what makes it inspectable with
    // `ros2 param list`.
    rate_hz_ = declare_parameter<double>("rate_hz", 2.0);
    frequency_hz_ = declare_parameter<double>("frequency_hz", 0.5);
    amplitude_ = declare_parameter<double>("amplitude", 1.0);
    sensor_id_ = declare_parameter<std::string>("sensor_id", "sensor_0");
    unit_ = declare_parameter<std::string>("unit", "unknown");

    // --- 2. THE PUBLISHER ------------------------------------------------
    // create_publisher<MessageType>(topic_name, qos) registers this node as a
    // source on the named topic. The message type is a template argument, so
    // the compiler checks that what you publish matches the topic's contract.
    //
    // rclcpp::SystemDefaultsQoS() = "use whatever the middleware defaults
    // are". QoS (Quality of Service) controls reliability, history depth and
    // durability; the defaults are RELIABLE / KEEP_LAST / VOLATILE, which is
    // what `ros2 topic info -v` reports for this topic.
    reading_pub_ = create_publisher<sensor_interfaces::msg::SensorReading>(
      "sensor_reading", rclcpp::SystemDefaultsQoS());

    // --- 3. THE TIMER ----------------------------------------------------
    // create_wall_timer(period, callback) calls the callback every period.
    // 1.0 / rate_hz_ seconds = one publication per requested hertz.
    //
    // A timer is the ROS way of expressing "repeat forever" — no sleep loop,
    // no busy wait, and it participates properly in shutdown (see main()).
    start_time_ = now();   // reference point so t starts at 0
    timer_ = create_wall_timer(
      std::chrono::duration<double>(1.0 / rate_hz_),
      [this]() {publish_reading();});

    RCLCPP_INFO(
      get_logger(), "Publishing '%s' on 'sensor_reading' at %.2f Hz",
      sensor_id_.c_str(), rate_hz_);
  }

private:
  // Called by the timer, rate_hz_ times per second.
  void publish_reading()
  {
    // Build a message. Message types are plain structs: default-construct,
    // fill fields, publish. There is no serializer to call — that is hidden.
    auto msg = sensor_interfaces::msg::SensorReading();
    msg.header.stamp = now();          // when this sample was taken
    msg.header.frame_id = sensor_id_;  // reusing frame_id as a sensor label
    const double t = (now() - start_time_).seconds();
    msg.value = amplitude_ * std::sin(2.0 * kPi * frequency_hz_ * t);
    msg.sensor_id = sensor_id_;
    msg.unit = unit_;

    // publish() hands the message to the middleware. It returns immediately:
    // there is no acknowledgment, no delivery guarantee the caller can see,
    // and a subscriber that starts later simply misses these samples. That is
    // exactly what makes a topic "asynchronous data distribution".
    reading_pub_->publish(msg);

    RCLCPP_DEBUG(
      get_logger(), "published %s value=%.6f", sensor_id_.c_str(), msg.value);
  }

  static constexpr double kPi = 3.14159265358979323846;

  // --- MEMBER VARIABLES --------------------------------------------------
  // The *_SharedPtr handles must outlive the callbacks that use them, so they
  // are members, not locals. If the publisher object were destroyed, the topic
  // would silently stop having a source.
  rclcpp::Publisher<sensor_interfaces::msg::SensorReading>::SharedPtr
    reading_pub_;
  rclcpp::TimerBase::SharedPtr timer_;
  rclcpp::Time start_time_;
  double rate_hz_{0.0};
  double frequency_hz_{0.0};
  double amplitude_{0.0};
  std::string sensor_id_;
  std::string unit_;
};

// =============================================================================
// main() — the same three lines every rclcpp program has:
//   init   -> set up the middleware for this process
//   spin   -> run the node's callbacks (timers, subscriptions) until shutdown
//   shutdown -> clean up
//
// spin() blocks. Before it returns, something must ask for shutdown — in a
// real program that is a signal handler or a condition; here, Ctrl-C.
// =============================================================================
int main(int argc, char ** argv)
{
  rclcpp::init(argc, argv);
  rclcpp::spin(std::make_shared<SensorPublisher>());
  rclcpp::shutdown();
  return 0;
}
