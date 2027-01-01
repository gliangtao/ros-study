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
// main() for the executor deadlock demo.
//
// Usage:
//   ros2 run executor_deadlock_demo executor_deadlock_demo --ros-args
//     -p mode:=sync_single_threaded -p timer_period_ms:=100
//
// Modes (see deadlock_node.hpp for what each does):
//   sync_single_threaded      — the BROKEN configuration (freezes)
//   async_single_threaded     — FIX 1: async service call
//   sync_multi_threaded       — FIX 2a: sync call, MTE, same group
//   sync_multi_threaded_groups — FIX 2b: sync call, MTE, separate groups
//   events_cbg                  — FIX 3: sync call, EventsCBGExecutor, separate groups
//
// The mode is read from the `mode` parameter; an unrecognised value falls back
// to the broken configuration so the demo reproduces the freeze by default.
// =============================================================================

#include <cinttypes>
#include <memory>
#include <string>

#include <rclcpp/rclcpp.hpp>

#include <executor_deadlock_demo/deadlock_node.hpp>

namespace edd = executor_deadlock_demo;

int main(int argc, char ** argv)
{
  rclcpp::init(argc, argv);

  // Parse the mode parameter before constructing the node: the node's
  // constructor chooses the executor from the mode, so the mode must be known
  // first. declare_parameter on a throwaway node would be wasteful; read the
  // override directly from the command line instead.
  edd::DeadlockMode mode = edd::DeadlockMode::kSyncSingleThreaded;
  for (int i = 1; i < argc; ++i) {
    std::string arg(argv[i]);
    if (arg.find("mode:=") != std::string::npos) {
      const auto value = arg.substr(arg.find("mode:=") + 6);
      if (value == "async_single_threaded") {
        mode = edd::DeadlockMode::kAsyncSingleThreaded;
      } else if (value == "sync_multi_threaded") {
        mode = edd::DeadlockMode::kSyncMultiThreaded;
      } else if (value == "sync_multi_threaded_groups") {
        mode = edd::DeadlockMode::kSyncMultiThreadedGroups;
      } else if (value == "events_cbg") {
        mode = edd::DeadlockMode::kEventsCBG;
      }
      // anything else falls through to the broken default
    }
  }

  auto node = std::make_shared<edd::DeadlockNode>(mode);

  // Spin on a background thread so the main thread can stop the node after a
  // bounded time — otherwise the broken mode would hang forever and the demo
  // could not report the freeze.
  std::thread spinner([&]() {node->spin();});
  std::this_thread::sleep_for(std::chrono::seconds(5));
  node->stop();
  spinner.join();

  RCLCPP_INFO(
    node->get_logger(), "responses received: %" PRId64 ", last latency: %" PRId64 " us",
    node->responses_received(), node->last_latency_us());

  rclcpp::shutdown();
  return 0;
}
