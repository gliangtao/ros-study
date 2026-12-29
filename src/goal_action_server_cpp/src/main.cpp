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
// main() for the action server.
//
// The node class itself lives in the header
// (include/goal_action_server_cpp/navigate_to_goal_server.hpp) so that the
// gtest can construct it in-process. This file is only the executable's
// entry point — the same three lines every rclcpp program has:
//
//   init     set up the middleware for this process
//   spin     run the node's callbacks until shutdown is requested
//   shutdown clean up
//
// Run it with:
//   ros2 run goal_action_server_cpp navigate_to_goal_server
// and drive it with:
//   ros2 action send_goal /navigate_to_goal
//     sensor_interfaces/action/NavigateToGoal
//     "{goal_pose: {position: {x: 3.0, y: 4.0, z: 0.0}}}" --feedback
// =============================================================================

#include <memory>

#include <rclcpp/rclcpp.hpp>

#include <goal_action_server_cpp/navigate_to_goal_server.hpp>

int main(int argc, char ** argv)
{
  rclcpp::init(argc, argv);
  auto server =
    std::make_shared<goal_action_server_cpp::NavigateToGoalServer>();
  rclcpp::spin(server);
  rclcpp::shutdown();
  return 0;
}
