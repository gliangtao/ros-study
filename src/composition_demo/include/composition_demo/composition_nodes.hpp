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
// composition_nodes.hpp — day 04's Study items: composition and intra-process
// communication, in two node classes that can run either in ONE process
// (composition + intra-process transfer) or in SEPARATE processes (the
// default inter-process path). The same classes serve both; only the
// NodeOptions differ.
//
// THE TWO MECHANISMS THIS PACKAGE DEMONSTRATES:
//
//   1. COMPOSITION: several nodes in one process, sharing one executor.
//      rclcpp_components provides the machinery (ComponentManager loads
//      node classes into a container process); the simplest demonstration is
//      two Node objects added to one executor in one process — which is what
//      CompositionNode does. The nodes still discover each other through DDS
//      (or intra-process), but they share address space, which is what makes
//      (2) possible.
//
//   2. INTRA-PROCESS COMMUNICATION: when a publisher and subscriber are in
//      the same process AND both have use_intra_process_comms enabled, the
//      message is transferred by MOVING the underlying buffer (unique_ptr)
//      instead of serialising → deserialising. No serialization cost, no
//      copy of the payload. NodeOptions::use_intra_process_comms(true) turns
//      it on (node_options.hpp:47, default false).
//
// WHY THIS MATTERS FOR A REAL ROBOT: composition + intra-process is how you
// keep a large system (perception → planning → control) cheap: each node stays
// independently developed and testable, but composed into one process they
// avoid the serialization tax on every message. The cost is that a crash in
// one node takes down the others — the classic process-isolation trade-off.
//
// WHY HEADER-ONLY: same reason as the day-02/04 action server and deadlock
// node — the gtest constructs the classes in-process, so it needs the
// definition, not just a declaration.
// =============================================================================

#ifndef COMPOSITION_DEMO__COMPOSITION_NODES_HPP_
#define COMPOSITION_DEMO__COMPOSITION_NODES_HPP_

#include <atomic>
#include <chrono>
#include <memory>
#include <string>
#include <utility>

#include <rclcpp/rclcpp.hpp>
#include <std_msgs/msg/string.hpp>

namespace composition_demo
{

// -----------------------------------------------------------------------------
// CounterNode — publishes String messages on the "counted" topic, either at
// a fixed rate (timer mode) or as a bounded burst (burst mode: no timer, the
// caller drives publish_burst()). payload_kb > 0 replaces the counter string
// with a precomputed pattern of that size — the fair-comparison axis for
// intra-process: serialisation cost scales with payload, buffer-move cost
// does not. The publisher side of the intra-process demonstration.
// -----------------------------------------------------------------------------
class CounterNode : public rclcpp::Node
{
public:
  CounterNode(
    const rclcpp::NodeOptions & options = rclcpp::NodeOptions(),
    const std::string & node_name = "counter_node")
  : Node(node_name, options)
  {
    rate_hz_ = declare_parameter<double>("rate_hz", 100.0);
    payload_kb_ = declare_parameter<int64_t>("payload_kb", 0);
    burst_count_ = declare_parameter<int64_t>("burst_count", 0);
    pub_ = create_publisher<std_msgs::msg::String>("counted", 100);
    if (payload_kb_ > 0) {
      // Precompute the payload pattern once (immutable snapshot): every
      // message carries the same bytes, so the per-message cost is one
      // string copy — identical in intra and inter mode. That isolates
      // serialisation (inter) from buffer-move (intra) as the only
      // difference between the two paths.
      payload_pattern_.reserve(static_cast<size_t>(payload_kb_) * 1024);
      for (size_t i = 0; i < static_cast<size_t>(payload_kb_) * 1024; ++i) {
        payload_pattern_.push_back(static_cast<char>('a' + (i % 26)));
      }
    }
    if (burst_count_ > 0) {
      // Burst mode: no timer. The caller drives publish_burst() — an
      // effectively unbounded publish rate is the point (pitfall 5: a
      // measurement that cannot fail is not evidence). Still bounded by
      // the parameter, never unbounded in practice (code-style bar).
    } else {
      timer_ = create_wall_timer(
        std::chrono::duration<double>(1.0 / rate_hz_),
        [this]() {publish_one();});
    }
  }

  int64_t published() const {return count_;}
  int64_t burst_count() const {return burst_count_;}
  int64_t payload_kb() const {return payload_kb_;}

  // Burst mode: publish exactly burst_count_ messages as fast as possible.
  // Call from the caller's thread while the executor thread consumes —
  // true producer/consumer concurrency on separate cores.
  void publish_burst()
  {
    for (int64_t i = 0; i < burst_count_; ++i) {
      publish_one();
    }
  }

private:
  // One message: the precomputed pattern when payload_kb > 0, else a counter
  // string. count_ is the published counter, incremented once per call.
  void publish_one()
  {
    auto msg = std::make_unique<std_msgs::msg::String>();
    const int64_t seq = count_.fetch_add(1);
    msg->data = payload_kb_ > 0 ? payload_pattern_ : std::to_string(seq);
    // publish(std::move(unique_ptr)) is the intra-process transfer path:
    // when the subscriber is in-process with intra-process comms on, the
    // message buffer is MOVED, not serialised. With comms off (or a
    // separate process) the same call serialises instead.
    pub_->publish(std::move(msg));
  }

  rclcpp::Publisher<std_msgs::msg::String>::SharedPtr pub_;
  rclcpp::TimerBase::SharedPtr timer_;
  double rate_hz_{100.0};
  int64_t payload_kb_{0};
  int64_t burst_count_{0};
  std::string payload_pattern_;
  std::atomic<int64_t> count_{0};
};

// -----------------------------------------------------------------------------
// SinkNode — subscribes to the counted topic and counts what arrives. The
// subscriber side. In the composition case it lives in the same process as
// CounterNode; the measurement below shows the difference.
// -----------------------------------------------------------------------------
class SinkNode : public rclcpp::Node
{
public:
  SinkNode(
    const rclcpp::NodeOptions & options = rclcpp::NodeOptions(),
    const std::string & node_name = "sink_node")
  : Node(node_name, options)
  {
    sub_ = create_subscription<std_msgs::msg::String>(
      "counted", 100,
      [this](std_msgs::msg::String::SharedPtr) {received_++;});
  }

  int64_t received() const {return received_.load();}

private:
  rclcpp::Subscription<std_msgs::msg::String>::SharedPtr sub_;
  std::atomic<int64_t> received_{0};
};

}  // namespace composition_demo

#endif  // COMPOSITION_DEMO__COMPOSITION_NODES_HPP_
