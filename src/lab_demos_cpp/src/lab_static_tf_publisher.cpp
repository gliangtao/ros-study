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
// lab_static_tf_publisher — publishes one static coordinate-frame transform.
//
// FOR SOMEONE WHO HAS NEVER USED ROS 2:
//   "TF" (transform library) is ROS 2's system for relating coordinate frames
//   to each other: where is the laser relative to the robot base? Rather than
//   every node computing that itself, one node publishes the relationship and
//   everyone else looks it up.
//
//   A *static* transform is one that never changes — the laser is bolted to
//   the base, so its offset is constant. This node publishes it ONCE and then
//   does nothing else. That single publish is the interesting part, and the
//   answer to the day's lab question about QoS durability (see below).
//
//   Run it with:
//     ros2 run lab_demos_cpp lab_static_tf_publisher --ros-args
//       -p x:=0.2 -p y:=0.0 -p z:=0.1
// =============================================================================

#include <memory>
#include <string>

#include <rclcpp/rclcpp.hpp>
#include <tf2_ros/static_transform_broadcaster.hpp>  // the publisher helper

#include <geometry_msgs/msg/transform_stamped.hpp>  // the message type

class LabStaticTfPublisher : public rclcpp::Node
{
public:
  LabStaticTfPublisher()
  : Node("lab_static_tf_publisher")
  {
    // Five parameters, all settable from the command line. The defaults
    // reproduce the day's lab command exactly: x=0.2, y=0, z=0.1, and the
    // frames base_link -> laser.
    const double x = declare_parameter<double>("x", 0.2);
    const double y = declare_parameter<double>("y", 0.0);
    const double z = declare_parameter<double>("z", 0.1);
    const std::string frame_id =
      declare_parameter<std::string>("frame_id", "base_link");
    const std::string child_frame_id =
      declare_parameter<std::string>("child_frame_id", "laser");

    // StaticTransformBroadcaster wraps a publisher on the /tf_static topic.
    // It applies the correct QoS for static data automatically — see the note
    // below about why that matters.
    broadcaster_ = std::make_shared<tf2_ros::StaticTransformBroadcaster>(
      tf2_ros::StaticTransformBroadcaster::RequiredInterfaces(*this));

    // Build the transform message. A TransformStamped carries:
    //   header.stamp        when it was published
    //   header.frame_id     the parent frame ("base_link")
    //   child_frame_id      the child frame ("laser")
    //   transform           translation (x,y,z) + rotation (quaternion)
    geometry_msgs::msg::TransformStamped transform;
    transform.header.stamp = now();
    transform.header.frame_id = frame_id;
    transform.child_frame_id = child_frame_id;
    transform.transform.translation.x = x;
    transform.transform.translation.y = y;
    transform.transform.translation.z = z;
    transform.transform.rotation.w = 1.0;  // identity quaternion (no rotation)
    broadcaster_->sendTransform(transform);

    RCLCPP_INFO(
      get_logger(), "Published static transform %s -> %s "
      "(x=%.3f y=%.3f z=%.3f)",
      frame_id.c_str(), child_frame_id.c_str(), x, y, z);
  }

private:
  // Member, not local: the broadcaster owns the publisher, and it must outlive
  // this node's constructor.
  std::shared_ptr<tf2_ros::StaticTransformBroadcaster> broadcaster_;
};

// =============================================================================
// WHY STATIC TRANSFORMS USE TRANSIENT_LOCAL DURABILITY (the lab's question):
//
//   A static transform is published exactly once and never repeated. With the
//   default VOLATILE durability, a subscriber that joins *after* that single
//   publish would never see it — the message is gone. transient_local tells
//   the middleware to keep the last sample and hand it to late joiners, so a
//   node that starts later still gets the transform immediately.
//
//   tf2_ros::StaticBroadcasterQoS is QoS(1).transient_local() — verified in
//   /opt/ros/lyrical/include/tf2_ros/tf2_ros/qos.hpp on 2026-12-27, and
//   proven live: lab_tf_echo started 2 seconds after this node published and
//   still read [0.200, 0.000, 0.100].
//
//   Dynamic transforms (a moving arm, a wheel odometry frame) use VOLATILE
//   instead, because they are republished continuously anyway — a late joiner
//   picks up the next sample within milliseconds.
// =============================================================================
int main(int argc, char ** argv)
{
  rclcpp::init(argc, argv);
  rclcpp::spin(std::make_shared<LabStaticTfPublisher>());
  rclcpp::shutdown();
  return 0;
}
