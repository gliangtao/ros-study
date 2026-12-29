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
// sensor_processor — the SERVICE pattern, plus a subscription.
//
// FOR SOMEONE WHO HAS NEVER USED ROS 2:
//   A *service* is a remote function call: one node offers it, another calls
//   it, and the caller waits for exactly one answer. It is the right tool for
//   short work ("what is the mean of the last N samples?") and the wrong tool
//   for long work — that is what actions are for (see the action server).
//
//   This node does both halves of the day's lesson at once:
//     - it *subscribes* to "sensor_reading" and keeps a rolling window, and
//     - it *offers* the "statistics" service over that window.
//
// WHY A BLOCKING CALL IN A CALLBACK IS RISKY (day 02's theory item):
//   A service callback runs on the node's executor thread. While it runs, no
//   other callback on that node can run — so a slow service handler also
//   stalls the subscription. The computation here is O(window) over an
//   in-memory deque: instantaneous. Anything that could block for seconds
//   (disk I/O, a network fetch, a sleep, a long loop) belongs in an action.
// =============================================================================

#include <algorithm>   // std::min_element / std::max_element
#include <deque>       // the rolling window: O(1) push_back and pop_front
#include <numeric>     // std::accumulate
#include <string>
#include <vector>

#include <rclcpp/rclcpp.hpp>

#include <sensor_interfaces/msg/sensor_reading.hpp>
#include <sensor_interfaces/srv/statistics.hpp>

// An anonymous namespace means "internal to this file" — the compiler cannot
// see Sample from outside, so it cannot collide with anything. Use it for
// helper types that are not part of the package's public API.
namespace
{
struct Sample
{
  std::string sensor_id;
  double value{0.0};   // {0.0} is an in-class initializer: default-constructed
};
}  // namespace

class SensorProcessor : public rclcpp::Node
{
public:
  SensorProcessor()
  : Node("sensor_processor")
  {
    window_size_ = declare_parameter<int>("window_size", 100);

    // --- THE SUBSCRIPTION (receive side) -----------------------------------
    // create_subscription<MessageType>(topic, qos, callback) arranges for
    // `callback` to run every time a message arrives on that topic.
    //
    // The callback takes a shared_ptr<const Message>: "const" because a
    // subscriber must not modify what a publisher sent — other subscribers
    // may be looking at the same data.
    reading_sub_ = create_subscription<sensor_interfaces::msg::SensorReading>(
      "sensor_reading", rclcpp::SystemDefaultsQoS(),
      [this](std::shared_ptr<const sensor_interfaces::msg::SensorReading> msg)
      {
        on_reading(msg);
      });

    // --- THE SERVICE (serve side) ------------------------------------------
    // create_service<ServiceType>(name, callback) registers a service. The
    // callback receives BOTH a Request and a Response as shared pointers —
    // you fill in the response and the framework sends it back. That two-
    // argument shape is the whole difference between a service callback and
    // a subscription callback.
    statistics_srv_ = create_service<sensor_interfaces::srv::Statistics>(
      "statistics",
      [this](
        std::shared_ptr<sensor_interfaces::srv::Statistics::Request> request,
        std::shared_ptr<sensor_interfaces::srv::Statistics::Response>
        response)
      {
        handle_statistics(request, response);
      });

    RCLCPP_INFO(
      get_logger(), "Processing 'sensor_reading', window=%d samples",
      window_size_);
  }

private:
  // Runs on every incoming message. Keep it short: this is the executor's
  // thread, so anything slow here delays everything else on this node.
  void on_reading(
    std::shared_ptr<const sensor_interfaces::msg::SensorReading> msg)
  {
    // A deque is a double-ended queue: pushing at the back and popping at
    // the front are both O(1). A std::vector would be O(n) per pop, which
    // matters at high message rates.
    window_.push_back(Sample{msg->sensor_id, msg->value});
    const auto max_window = static_cast<size_t>(window_size_);
    if (max_window > 0 && window_.size() > max_window) {
      window_.pop_front();   // drop the oldest sample: the window slides
    }
  }

  // The service handler. Called when someone runs:
  //   ros2 service call /statistics sensor_interfaces/srv/Statistics
  //     "{sensor_id: \"\"}"
  void handle_statistics(
    std::shared_ptr<sensor_interfaces::srv::Statistics::Request> request,
    std::shared_ptr<sensor_interfaces::srv::Statistics::Response> response)
  {
    // Gather the values to summarise. An empty request sensor_id means "all
    // sensors"; otherwise filter to the named one. reserve() avoids repeated
    // reallocation while filling the vector.
    std::vector<double> values;
    values.reserve(window_.size());
    for (const auto & sample : window_) {
      if (request->sensor_id.empty() ||
        sample.sensor_id == request->sensor_id)
      {
        values.push_back(sample.value);
      }
    }

    response->count = static_cast<uint32_t>(values.size());
    if (values.empty()) {
      // Never divide by zero, and never leave response fields uninitialised:
      // an empty window is a legitimate answer, not an error.
      response->minimum = 0.0;
      response->maximum = 0.0;
      response->mean = 0.0;
      return;
    }
    response->minimum = *std::min_element(values.begin(), values.end());
    response->maximum = *std::max_element(values.begin(), values.end());
    const double sum = std::accumulate(values.begin(), values.end(), 0.0);
    response->mean = sum / static_cast<double>(values.size());
  }

  // Members, not locals: the subscription and service handles must stay alive
  // for as long as the node runs, or the callbacks would dangle.
  rclcpp::Subscription<sensor_interfaces::msg::SensorReading>::SharedPtr
    reading_sub_;
  rclcpp::Service<sensor_interfaces::srv::Statistics>::SharedPtr
    statistics_srv_;
  std::deque<Sample> window_;
  int window_size_{100};
};

int main(int argc, char ** argv)
{
  rclcpp::init(argc, argv);
  rclcpp::spin(std::make_shared<SensorProcessor>());
  rclcpp::shutdown();
  return 0;
}
