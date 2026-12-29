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
// lab_add_two_ints_server — the SERVICE pattern: a remote function call.
//
// FOR SOMEONE WHO HAS NEVER USED ROS 2:
//   A *service* is a request/response pair. One node offers it (the server —
//   this file), another calls it (the client), and the caller *waits* for
//   exactly one answer. It is the right tool for short work and the wrong
//   tool for long work — that is what actions are for.
//
//   The service type comes from example_interfaces, so no custom .srv file is
//   needed here: AddTwoInts has two int64 fields (a, b) in the Request and
//   one (sum) in the Response. The "---" line in a .srv file is what splits
//   those two halves; this built-in type already has that shape.
//
//   The day's lab pass criterion: calling it with {a: 2, b: 3} must return
//   sum 5. Verified 2026-12-27 against both this rewrite and the official
//   demo_nodes_cpp server.
//
//   Run it with:  ros2 run lab_demos_cpp lab_add_two_ints_server
//   Call it with:  ros2 service call /add_two_ints
//                    example_interfaces/srv/AddTwoInts "{a: 2, b: 3}"
// =============================================================================

#include <cinttypes>   // PRId64 — the portable format macro for int64_t
#include <memory>

#include <rclcpp/rclcpp.hpp>

#include <example_interfaces/srv/add_two_ints.hpp>

class LabAddTwoIntsServer : public rclcpp::Node
{
public:
  LabAddTwoIntsServer()
  : Node("lab_add_two_ints_server")
  {
    // create_service<ServiceType>(name, callback) registers the service.
    // The callback receives BOTH a Request and a Response as shared pointers:
    // you read the request, fill in the response, and the framework sends it
    // back. That two-argument shape is the entire difference between a service
    // callback and a subscription callback (which takes one message).
    service_ = create_service<example_interfaces::srv::AddTwoInts>(
      "add_two_ints",
      [this](
        std::shared_ptr<example_interfaces::srv::AddTwoInts::Request> request,
        std::shared_ptr<example_interfaces::srv::AddTwoInts::Response>
        response)
      {
        handle(request, response);
      });

    RCLCPP_INFO(get_logger(), "Service 'add_two_ints' ready");
  }

private:
  // The service implementation. Keep it short: this runs on the node's
  // executor thread, so anything slow here also stalls the node's other
  // callbacks. "What is 2 + 3?" is instantaneous; a database query would not
  // be, and would belong in an action instead.
  void handle(
    std::shared_ptr<example_interfaces::srv::AddTwoInts::Request> request,
    std::shared_ptr<example_interfaces::srv::AddTwoInts::Response> response)
  {
    // PRId64 is the portable way to print an int64_t. request->a and
    // request->b are already int64_t (the .srv's int64 fields), so no cast
    // is needed — casting to a C type like `long long` trips cpplint, which
    // is recorded as a day-02 pitfall.
    RCLCPP_INFO(
      get_logger(), ">>> Request: (%" PRId64 " + %" PRId64 ")",
      request->a, request->b);
    response->sum = request->a + request->b;
  }

  // Member, not local: the service handle must outlive the callbacks that
  // use it, or the service would silently disappear.
  rclcpp::Service<example_interfaces::srv::AddTwoInts>::SharedPtr service_;
};

int main(int argc, char ** argv)
{
  rclcpp::init(argc, argv);
  rclcpp::spin(std::make_shared<LabAddTwoIntsServer>());
  rclcpp::shutdown();
  return 0;
}
