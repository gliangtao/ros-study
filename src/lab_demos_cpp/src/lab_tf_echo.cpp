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
// lab_tf_echo — looks up one transform and prints it, like the tf2_echo CLI.
//
// FOR SOMEONE WHO HAS NEVER USED ROS 2:
//   This is the *consumer* side of the TF system: it does not publish
//   anything, it asks "where is frame B relative to frame A?" and reports the
//   answer. Two objects do the work:
//
//     tf2_ros::Buffer            caches the transforms it has heard about
//     tf2_ros::TransformListener subscribes to /tf and /tf_static and feeds
//                                 the buffer
//
//   The lookup itself (buffer_->lookupTransform) can throw if the frames are
//   not connected — that is normal, not a bug, and the catch below turns it
//   into a warning rather than a crash.
//
//   The day's lab pass criterion: for base_link -> laser the translation must
//   read [0.200, 0.000, 0.100]. Verified 2026-12-27.
//
//   Run it with:
//     ros2 run lab_demos_cpp lab_tf_echo --ros-args
//       -p target_frame:=base_link -p source_frame:=laser
// =============================================================================

#include <chrono>
#include <memory>
#include <string>

#include <rclcpp/rclcpp.hpp>
#include <tf2_ros/buffer.hpp>
#include <tf2_ros/transform_listener.hpp>

#include <tf2/exceptions.hpp>   // tf2::TransformException
#include <tf2/time.hpp>         // tf2::TimePointZero

class LabTfEcho : public rclcpp::Node
{
public:
  LabTfEcho()
  : Node("lab_tf_echo")
  {
    // Which two frames to relate. Defaults reproduce the lab command.
    target_frame_ = declare_parameter<std::string>("target_frame", "base_link");
    source_frame_ = declare_parameter<std::string>("source_frame", "laser");
    rate_hz_ = declare_parameter<double>("rate_hz", 1.0);

    // The Buffer is the cache of known transforms. get_clock() ties it to the
    // node's clock so timestamps are consistent.
    buffer_ = std::make_shared<tf2_ros::Buffer>(get_clock());

    // The TransformListener subscribes to /tf and /tf_static and stores what
    // it hears in the buffer. The third argument (spin_thread = false) means
    // "do not create your own thread" — the subscriptions ride on *this*
    // interfaces, so the node's own executor services them. Passing true would
    // spawn a hidden thread, which is more machinery than this demo needs.
    listener_ = std::make_shared<tf2_ros::TransformListener>(
      *buffer_, tf2_ros::TransformListener::RequiredInterfaces(*this),
      false);

    // Report once per second. A timer, not a sleep loop: it participates in
    // shutdown and keeps the node responsive.
    timer_ = create_wall_timer(
      std::chrono::duration<double>(1.0 / rate_hz_),
      [this]() {echo();});
  }

private:
  // Called by the timer. Looks up the transform and prints it.
  void echo()
  {
    try {
      // tf2::TimePointZero means "the latest available transform" — the
      // common case when you just want to know where something is now.
      const geometry_msgs::msg::TransformStamped transform =
        buffer_->lookupTransform(
        target_frame_, source_frame_, tf2::TimePointZero);
      RCLCPP_INFO(
        get_logger(), "%s -> %s Translation: [%.3f, %.3f, %.3f]",
        target_frame_.c_str(), source_frame_.c_str(),
        transform.transform.translation.x,
        transform.transform.translation.y,
        transform.transform.translation.z);
    } catch (const tf2::TransformException & ex) {
      // "Could not transform" is the normal state before the two frames are
      // connected (or if the publisher is not running yet). Warning, not
      // crash: the node keeps trying on the next timer tick.
      RCLCPP_WARN(
        get_logger(), "Could not transform %s -> %s: %s",
        target_frame_.c_str(), source_frame_.c_str(), ex.what());
    }
  }

  // Members, not locals: the buffer and listener must outlive the callbacks
  // that use them.
  std::shared_ptr<tf2_ros::Buffer> buffer_;
  std::shared_ptr<tf2_ros::TransformListener> listener_;
  rclcpp::TimerBase::SharedPtr timer_;
  std::string target_frame_;
  std::string source_frame_;
  double rate_hz_{1.0};
};

int main(int argc, char ** argv)
{
  rclcpp::init(argc, argv);
  rclcpp::spin(std::make_shared<LabTfEcho>());
  rclcpp::shutdown();
  return 0;
}
