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
// main() for the composition + intra-process demo.
//
// Usage:
//   timer mode (rate-limited — the publisher's timer caps both modes):
//     ros2 run composition_demo composition_demo --ros-args -p mode:=intra
//   burst mode (publish N as fast as possible — the fair intra-process axis,
//   where serialisation cost scales with payload but buffer-move cost does not):
//     ros2 run composition_demo composition_demo --ros-args
//       -p mode:=intra -p burst_count:=100000 -p payload_kb:=0
//
// Modes:
//   inter   — publisher and subscriber in SEPARATE processes (default DDS
//             path: serialise → transport → deserialise). Run this binary
//             twice (once as publisher, once as subscriber) to see it.
//   intra   — publisher and subscriber in ONE process with
//             use_intra_process_comms on: messages are MOVED (unique_ptr),
//             not serialised. This is the composition case.
//
// The demo measures throughput (messages/sec) for the intra-process case so
// the day-04 Study/Theory claim ("intra-process transfer with unique_ptr")
// has a number behind it.
// =============================================================================

#include <chrono>
#include <cinttypes>
#include <memory>
#include <string>
#include <utility>

#include <rclcpp/rclcpp.hpp>

#include <composition_demo/composition_nodes.hpp>

namespace cd = composition_demo;

int main(int argc, char ** argv)
{
  rclcpp::init(argc, argv);

  // mode:=intra puts both nodes in one process with intra-process comms on.
  // mode:=inter (default) leaves intra-process comms off, so the message
  // takes the serialisation path even within one process.
  bool intra = false;
  for (int i = 1; i < argc; ++i) {
    std::string arg(argv[i]);
    if (arg.find("mode:=") != std::string::npos &&
      arg.find("intra") != std::string::npos)
    {
      intra = true;
    }
  }

  rclcpp::NodeOptions opts;
  opts.use_intra_process_comms(intra);

  auto counter = std::make_shared<cd::CounterNode>(opts, "counter_node");
  auto sink = std::make_shared<cd::SinkNode>(opts, "sink_node");

  // One executor for both nodes: this IS composition — two nodes, one
  // process, one thread pool servicing both.
  auto exec = std::make_shared<rclcpp::executors::SingleThreadedExecutor>();
  exec->add_node(counter);
  exec->add_node(sink);

  std::thread spinner([&]() {exec->spin();});

  if (counter->burst_count() > 0) {
    // Burst mode: this thread is the producer, the executor thread is the
    // consumer. Measure the publish wall time (publisher-side cost — the axis
    // where intra-process should win: serialisation scales with payload,
    // buffer-move does not), then wait for the sink to reach a terminal state
    // so drops are counted, not hidden.
    const auto t0 = std::chrono::steady_clock::now();
    counter->publish_burst();
    const auto publish_us =
      std::chrono::duration_cast<std::chrono::microseconds>(
      std::chrono::steady_clock::now() - t0).count();

    // Bounded drain wait: stop when the sink's count has been stable for 1 s
    // (quiescent — drained, possibly with drops) or after 30 s.
    const auto hard_deadline =
      std::chrono::steady_clock::now() + std::chrono::seconds(30);
    auto last_change = std::chrono::steady_clock::now();
    int64_t last_received = -1;
    while (std::chrono::steady_clock::now() < hard_deadline &&
      std::chrono::steady_clock::now() - last_change < std::chrono::seconds(1))
    {
      const int64_t r = sink->received();
      if (r != last_received) {
        last_received = r;
        last_change = std::chrono::steady_clock::now();
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    exec->cancel();
    spinner.join();

    const double seconds = static_cast<double>(publish_us) / 1e6;
    const int64_t published = counter->published();
    const int64_t received = sink->received();
    if (counter->payload_kb() > 0) {
      const double mb =
        static_cast<double>(published) * counter->payload_kb() * 1024 / 1e6;
      RCLCPP_INFO(
        counter->get_logger(),
        "mode=%s burst=%" PRId64 " payload_kb=%" PRId64
        " published=%" PRId64 " received=%" PRId64 " dropped=%" PRId64
        " publish=%.6f s (%.0f msg/s, %.1f MB moved)",
        intra ? "intra" : "inter",
        counter->burst_count(), counter->payload_kb(),
        published, received, published - received,
        seconds, static_cast<double>(published) / seconds,
        mb / seconds);
    } else {
      RCLCPP_INFO(
        counter->get_logger(),
        "mode=%s burst=%" PRId64 " payload_kb=0"
        " published=%" PRId64 " received=%" PRId64 " dropped=%" PRId64
        " publish=%.6f s (%.0f msg/s)",
        intra ? "intra" : "inter",
        counter->burst_count(),
        published, received, published - received,
        seconds, static_cast<double>(published) / seconds);
    }
  } else {
    // Timer mode: measure for 3 seconds, then report throughput.
    const auto t0 = std::chrono::steady_clock::now();
    std::this_thread::sleep_for(std::chrono::seconds(3));
    const auto elapsed = std::chrono::duration_cast<std::chrono::microseconds>(
      std::chrono::steady_clock::now() - t0).count();

    exec->cancel();
    spinner.join();

    const double seconds = static_cast<double>(elapsed) / 1e6;
    RCLCPP_INFO(
      counter->get_logger(),
      "mode=%s published=%" PRId64 " received=%" PRId64 " in %.3f s (%.0f msg/s)",
      intra ? "intra" : "inter",
      static_cast<int64_t>(counter->published()),
      static_cast<int64_t>(sink->received()),
      seconds,
      static_cast<double>(counter->published()) / seconds);
  }

  rclcpp::shutdown();
  return 0;
}
