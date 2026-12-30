# Day 02 notes — Topics, services, actions

Dates: 2026-12-27 → 2026-12-28 · ROS 2 Lyrical, Ubuntu 26.04.1, system python 3.14.4, cmake 4.2.3, g++ 15.2.0, colcon-core 0.21.3 · All work driven through the `/check_gaps` audit; every "done" below cites something observed, run, or verified that day.

## Theory

The day's core: **the three communication patterns are not interchangeable — they differ in who waits, who is acknowledged, and what survives a late joiner.** Each was implemented and observed, not just read.

| Pattern       | Waits?              | Acknowledged?                    | Late joiner sees…                      | Evidence from the day                                                                                                                    |
| ------------- | ------------------- | -------------------------------- | -------------------------------------- | ---------------------------------------------------------------------------------------------------------------------------------------- |
| **Topic**     | no                  | no                               | only future samples (VOLATILE default) | `ros2 topic info -v /chatter` → `Durability: VOLATILE`; `lab_talker` measured 1.000 Hz alone (same as Lyrical's `demo_nodes_cpp talker`) |
| **Service**   | yes (caller blocks) | yes (one response)               | nothing — missed calls are gone        | `ros2 service call /add_two_ints … "{a: 2, b: 3}"` → `sum=5`, twice (demo + C++ rewrite)                                                 |
| **Action**    | no (async goal)     | yes (feedback + terminal result) | nothing, but goals are cancellable     | 3 gtests: SUCCEEDED (distance 5.0), CANCELED, client-timeout                                                                             |
| **Static TF** | n/a                 | publish-once                     | **yes — transient_local**              | `lab_tf_echo` joined 2 s _after_ the one-shot publish and still read `[0.200, 0.000, 0.100]`                                             |

**Why a blocking call in a callback is risky** (the day's Theory item): a service callback runs on the node's executor thread; a slow one blocks every other callback on that node — subscriptions stop being serviced while the "request/response" is computed. The day's `sensor_processor` answers statistics in O(window) from an in-memory deque; anything that could block for seconds (I/O, sleeps, long loops) belongs in an **action**, where the caller does not block and the work is cancellable. Verified structurally: `goal_action_server_cpp` spawns one detached thread per goal so `execute()`'s sleeps never block the executor that serves cancel requests.

**Custom interfaces** (`src/sensor_interfaces`): `SensorReading.msg`, `Statistics.srv`, `NavigateToGoal.action` — rosidl generated C++/Python typesupport at build time; the `DEPENDENCIES` list in CMakeLists must name every referenced external package (day-01 pitfall #2 did not recur).

**LeetCode 933 → rate monitor**: the problem (semantics verified against the official statement, fetched from leetcode.cn 2026-12-27: `ping(t)` returns the count of events in the **inclusive** window `[t-3000, t]`, t strictly increasing) reduces to a sorted deque: append, pop-front while `front() < t - 3000`, answer is the size — O(1) amortized. The ROS extension is a `RateMonitor` node whose subscription callback feeds `RecentCounter::ping()` with elapsed milliseconds and whose report timer peeks via `count_at()` **without recording** (peeking must not inflate the count — tested). Runtime proof: monitor reported a clean 10.00 msg/s ramp while `sensor_publisher` ran at 10 Hz, then drained 10→7→2→0 after the publisher died. `ros2 topic hz` is the CLI version of exactly this monitor.

## Pitfalls

1. **`ament_target_dependencies` does not exist in Lyrical.** Every ROS 2 tutorial still shows it; the macro is gone from this distro (only a stale reference inside `rsl-config.cmake` mentions it). Fix: link the namespaced imported targets each package exports — `rclcpp::rclcpp`, `rclcpp_action::rclcpp_action`, `sensor_interfaces::sensor_interfaces` (the rosidl aggregate target `pkg::pkg`). Rule: the day-01 Q2 "two declaration systems" lesson still holds — package.xml for rosdep/colcon, `find_package` + `target_link_libraries` for CMake — but the bridge macro changed.
2. **Action names are namespace-scoped, not node-scoped.** The first test run failed 3/3 with `send_future.wait_for` timing out: I had assumed `/srv_success/navigate_to_goal` (services are `/node/srv`); live `ros2 action list` showed a relative action name on a node in namespace N is exposed as **`/N/<action_name>`** — no node-name element. Fix: server nodes take a namespace parameter; tests isolate with distinct namespaces (`/test_success`, `/test_cancel`, `/test_timeout`). Rule: verify naming with `ros2 action list` before writing clients, don't infer from service naming.
3. **`colcon test` ran a stale test binary.** After fixing the namespace bug, `colcon test` still failed 3/3 with the _old_ line numbers — it re-ran the previously built `test_navigate_to_goal` without recompiling. Only a manual `cmake --build build/<pkg>` (then a full `colcon build`) produced the fixed binary; the same tests then passed in 912 ms. Rule: **always `colcon build` explicitly before `colcon test`** after editing sources; treat an inexplicable repeat failure as a possible stale artifact first.
4. **cpplint rejects C types and missing includes.** `static_cast<long long>(request->a)` tripped "Use int16/int64/etc, rather than the C type long"; the action server header tripped `include_what_you_use` ("Add #include <memory> for make_shared<>"); a trailing `\` inside a `//` comment triggered `-Wcomment`. Fixes: `int64_t` + `PRId64`, explicit `<memory>`, no trailing backslashes in comments. Rule: lint is a contract (day-01 pitfall #6) — run `ament_uncrustify --reformat` and let `colcon test` catch cpplint before pushing.
5. **Lint tests silently don't exist unless declared.** The first `colcon test` on the new packages reported only the gtest; cpplint/uncrustify/copyright/xmllint registered only after adding `<test_depend>ament_lint_auto</test_depend>` + `<test_depend>ament_lint_common</test_depend>` (+ `ament_cmake_gtest`) to each package.xml. `ament_lint_auto_find_test_dependencies()` is a no-op without the declarations.
6. **Lyrical API shapes differ from memory.** `Node::get_name()`/`get_namespace()` return `const char*` (no `get_full_name()` — compile error `invalid operands … operator+`); `Client::async_send_goal` takes `const Goal&` by value, not a shared pointer; `ClientGoalHandle::async_get_result` is **private** — use the public `Client::async_get_result(goal_handle)`; `ClientGoalHandle::get_status()` returns `int8_t`, cast when comparing to `ResultCode`.
7. **My LeetCode 933 recollection was wrong — the source was right.** I wrote three test expectations from memory (inclusive-window boundaries) and the gtest caught all of them (`ping(6000)` → 3, not 2). Same lesson as day-01 pitfall #5: the test earned its keep immediately. Rule: fetch the official statement (leetcode.cn served it; leetcode.com 403'd) instead of trusting recall.
8. **plan.md carried a dead link** (transcription drift): the "C++ publisher and subscriber tutorial" URL pointed at a `Tutorials/Introductory-Tutorials/Writing-a-Simple-Server-and-Client` path that 404s — docs.ros.org restructured to `/en/lyrical/ROS-Framework/client-libraries/…`. Fixed in plan.md 2026-12-28, verified 200. Rule: verify Read links resolve at audit time, not at read time.
9. **`rosdep check` verifies _installed_, not _decl_.** Local CI failed with `apt ros-lyrical-example-interfaces` / `ros-lyrical-tf2-ros` unresolved: the `ros:lyrical-ros-core` image ships `rclcpp` but not those two packages, and the workflow had no install step. Fix: add `rosdep install --from-paths src --rosdistro lyrical --ignore-src -y` before the check, in both `ci.yml` and `run_ci_local.sh`. Negative-tested: stripping a real `<build_depend>` still fails the check, so the gate stays meaningful. Rule: a check's _semantics_ are an assumption too — verify what "pass" actually means before trusting a green.
10. **rosdep key format is the bare name, not the prefixed one.** My first container probe used `ros-lyrical-rclcpp` and got "no rosdep rule" for everything; `rosdep resolve rclcpp` (bare) works and _outputs_ the prefixed form. Also: `rosdep update` writes its cache to `/root/.ros/rosdep/`, not `/etc/ros/rosdep/`. Rule: read the tool's own output format before writing probes against it.
11. **An `.action` file's separators are structural, and comments cannot hold them.** rosidl's parser requires **exactly two** lines equal to `---`; my explanatory header contained separator-looking lines, and "fixing" them drove the count to zero — the build failed with `InvalidActionSpecification: Number of '---' separators nonconformant`. Fix: describe separators in prose (`<separator line>`), keep exactly two real ones. Rule: when a format has structural syntax, the syntax wins over the prose — document it, don't duplicate it.
12. **`package.xml` element order is schema-enforced.** Adding `<test_depend>` after `<member_of_group>` failed xmllint with `Element 'test_depend': This element is not expected. Expected is one of ( member_of_group, export )`. The format3 schema requires dependency elements before the grouping/export elements. Fix: move `<test_depend>` above `<member_of_group>`. Rule: the schema is the contract — when a validator rejects an edit, read the expected-element list it prints rather than guessing at ordering.

## Questions & Answers

### Q1: Why do static transforms use transient_local durability?

Because a static transform is published **once** and never republished. With the default VOLATILE durability, a subscriber that joins after the single publish never sees it. `tf2_ros::StaticBroadcasterQoS` is `QoS(1).transient_local()` (verified in `/opt/ros/lyrical/include/tf2_ros/tf2_ros/qos.hpp`), so the middleware keeps the last sample and hands it to late joiners. Proven live: `lab_static_tf_publisher` publishes once at t=0; `lab_tf_echo` started 2 s later still read `[0.200, 0.000, 0.100]`. Dynamic TF uses volatile QoS because it is republished continuously anyway.

### Q2: What did `ros2 topic info -v` actually show for the demo talker?

`Type: example_interfaces/msg/String`, `Reliability: RELIABLE`, `History: KEEP_LAST (7)`, `Durability: VOLATILE` — and `ros2 topic hz /chatter` measured **1.000 Hz** (not the 10 Hz of ROS 1-era talkers). My C++ `lab_talker` matches all of it (measured 1.000 Hz alone).

### Q3: Is "drive to goal" a service? (the day's Scenario)

**No — it is an action, and the implementation is the argument.** A service call blocks the caller for the whole drive, cannot be cancelled mid-flight, and reports nothing while waiting. The `NavigateToGoal` action gives the caller an async goal handle, per-step feedback (`percent_complete`), and cancellation honoured between steps — all three exercised by the gate tests. (A service is right for _short_ state queries like the day's `Statistics` srv.)

### Q4: CLOSED — do the new packages survive the CI clean-clone path?

**Yes — verified on first push (2026-12-28, run 52471365238: success, 2m20s).** The clean-clone build in `ros:lyrical-ros-core` passed `rosdep check` ("All system dependencies have been satisfied"), built 9 packages, and ran **128 tests, 0 errors, 0 failures**. The "builds on my PC but not on a clean clone" cause #1 is now caught automatically on every push, and the six day-02 packages are tracked (commit f8f77d3).

### Q5: Which DDS implementation is best for study, and what is Zenoh?

**Answer (2026-12-28, verified against this install, not memory):** only Fast DDS is installed (`rmw_fastrtps_cpp`, the Lyrical default — `RMW_IMPLEMENTATION` unset); apt offers `ros-lyrical-rmw-cyclonedds-cpp`, `ros-lyrical-rmw-connextdds` (RTI, paid core) and **`ros-lyrical-rmw-zenoh-cpp` + `ros-lyrical-zenoh-cpp-vendor` 0.10.9** — Zenoh is a first-class, packaged RMW in this distro, not a hobbyist port.

Recommendation: **stay on Fast DDS as the daily driver** (every tutorial, QoS example and the CI container assume it — switching mid-curriculum adds uncontrolled variables), and use **Cyclone as the teaching tool** (lightest, simplest config small enough to read end-to-end). The valuable experiment: run a Cyclone talker against a Fast DDS listener (`RMW_IMPLEMENTATION=rmw_cyclonedds_cpp ros2 run demo_nodes_cpp talker &` vs default listener) — they interoperate because DDS is an OMG standard: different vendors' middleware speak the same wire protocol. That one switch teaches discovery/QoS/type-matching concretely; do it at the QoS/communication-semantics days.

**Zenoh** is not a DDS implementation but a rival middleware philosophy in the same RMW slot: a unified data protocol (pub/sub + query/response + storage over one key-expression model — `/sensor_reading` becomes a zenoh key with `*`/`?` wildcards) over many transports (UDP multicast, TCP, QUIC, serial, TLS/DTLS). It exists because DDS discovery degrades across subnets/VLANs/WAN; Zenoh routes natively there, which is its home turf (fleets, cloud robotics, mixed non-ROS systems). Cost to this study: low now — all day-02 packages are RMW-agnostic rclcpp code and would run unchanged — but high if adopted mid-curriculum, since the mental model being built (domains, QoS policies, discovery) is DDS-shaped and Zenoh deliberately breaks parts of it. Verdict: a deliberate later day, not a distraction now; `ros-lyrical-zenoh-security-tools` in apt shows this distro treats it as supported.

**OPEN sub-item:** the Cyclone interop experiment is not run yet — it belongs to the QoS days; record the result there.

### Q6: What is EventsCBGExecutor, and should I use it? (2026-12-28)

**Verified against this install, with probe programs compiled and run — not from memory.** `rclcpp::executors::EventsCBGExecutor` ships in Lyrical (`/opt/ros/lyrical/include/rclcpp/rclcpp/executors/events_cbg_executor/events_cbg_executor.hpp`) and is listed alongside the other executors in `rclcpp.hpp`'s public-API comment. It is a **callback-group-aware executor**: it schedules work by callback group rather than by node, so groups with different concurrency requirements (Reentrant vs MutuallyExclusive) are handled with the right semantics, and it exposes `add_callback_group()` / `get_all_callback_groups()` directly.

**Measured behaviour (probe programs, 500 ms windows):**

| Executor               | 10 ms timer | 2-node CBG test (blocking A + fast B) | 1 / 4 / 16 nodes @5 ms |
| ---------------------- | ----------- | ------------------------------------- | ---------------------- |
| EventsCBGExecutor      | 98 Hz       | A=9, B=49 (groups honoured)           | 100 / 400 / 1611 fires |
| MultiThreadedExecutor  | 98 Hz       | A=9, B=49 (same)                      | —                      |
| SingleThreadedExecutor | 98 Hz       | —                                     | —                      |

So on this workload EventsCBG matches MultiThreadedExecutor: same throughput, same callback-group correctness. The 16-node case scales linearly (1611 fires ≈ 16 × 100), which is what you want from a group-scheduling executor under load.

**Pros:** callback-group semantics are first-class (the CBG model is the _correct_ way to express concurrency in ROS 2 — group a subscription + its service + its timer, and the executor enforces the group's rule); scales with group count rather than node count; no hidden thread-per-node assumption.

**Cons:** newer and less exercised than the two classic executors — fewer blog posts, fewer bug reports, and it is not what every tutorial assumes; the CBG model itself has a learning cost (you must _create_ callback groups and assign entities to them, where SingleThreaded/MultiThreaded just work); ecosystem tools and examples overwhelmingly target the classic executors, so debugging an unusual behaviour means reading rclcpp source rather than searching.

**Verdict for this study:** keep `SingleThreadedExecutor` (default) for simple nodes and `MultiThreadedExecutor` where concurrency is needed — both are documented, ubiquitous, and behaved identically to EventsCBG in every probe. Treat EventsCBGExecutor as a "next thing to learn" once the CBG model is comfortable: it is the executor that matches the _intended_ ROS 2 concurrency model, and understanding why it exists teaches more than any of the three used in isolation. Record the probe results above so the comparison is evidence, not opinion.

### Q7: What did the expert review of the action server change, and why? (2026-12-28)

The first version of `navigate_to_goal_server.hpp` spawned `std::thread(...).detach()` per goal and read `step_duration_ms_`/`num_steps_` as plain members. The expert review replaced both patterns:

| Risk in v1                                                                          | Fix in the reviewed version                                                                                                                                                                           |
| ----------------------------------------------------------------------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Detached thread captures `this`; node destruction can race with a running goal → UB | Owned `std::thread` workers, **joined in the destructor**; `action_server_.reset()` first to stop ingress                                                                                             |
| Unbounded thread count (goal flood exhausts the machine)                            | Bounded pool (`max_workers`) + bounded queue (`max_queue_size`); excess goals **REJECT** at admission, and a full queue at execute-time **abort**s the goal so the caller still gets a terminal state |
| Parameters read live by every running goal (latent torn-read race)                  | Immutable `Config` snapshot per goal, swapped atomically under a mutex; changes affect future goals only                                                                                              |
| Partial parameter updates on a multi-parameter set                                  | **Validate-before-commit**: stage the whole batch onto locals, commit only if all pass                                                                                                                |
| Copyable thread-owning type                                                         | Copy constructor/assignment deleted                                                                                                                                                                   |

The general lessons are now codified in `CLAUDE.md` and the `code-style` skill: bounded resources, deterministic lifecycle, immutable snapshots, validate-before-commit, delete-what-must-not-be-copied, document-the-locking. The rule of thumb: **a reviewer should never have to ask "what happens when this is torn down, or when two of these run at once?"** — the type should answer both.

## Practices

Six new packages, all ament_cmake, all building warning-free with `-Wall -Wextra -Wpedantic`:

| Package                  | Contents                                                                                        | Tests                                               |
| ------------------------ | ----------------------------------------------------------------------------------------------- | --------------------------------------------------- |
| `sensor_interfaces`      | `SensorReading.msg`, `Statistics.srv`, `NavigateToGoal.action`; rosidl generation               | (generation is the test — types resolve at runtime) |
| `sensor_publisher_cpp`   | topic publisher, sine wave, parameters `rate_hz/sensor_id/amplitude/unit`                       | lint only                                           |
| `sensor_processor_cpp`   | subscription + `Statistics` service over a rolling deque window                                 | lint only                                           |
| `goal_action_server_cpp` | header-only action server class + `main.cpp`; gate tests                                        | **3 gtests (success/timeout/cancel)** + lint        |
| `rate_monitor_cpp`       | LeetCode 933 `RecentCounter` header + `RateMonitor` node                                        | **4 gtests** + lint                                 |
| `lab_demos_cpp`          | C++ rewrites: `lab_talker`, `lab_add_two_ints_server`, `lab_static_tf_publisher`, `lab_tf_echo` | lint only                                           |

Workspace-wide: **123 tests, 0 errors, 0 failures, 15 skipped** (full `colcon test`, 2026-12-27). Lyrical's talker measured 1 Hz; `lab_talker` matches.

Copy-pasteable (the python-shadowing workaround from day 01 is required):

```bash
source /opt/ros/lyrical/setup.bash
env PATH=/usr/bin:/bin /usr/bin/python3 -m colcon build --symlink-install
env PATH=/usr/bin:/bin /usr/bin/python3 -m colcon test
env PATH=/usr/bin:/bin /usr/bin/python3 -m colcon test-result --test-result-base build

# End-to-end demo (three terminals):
source /opt/ros/lyrical/setup.bash && source install/setup.bash
ros2 run sensor_publisher_cpp sensor_publisher --ros-args -p rate_hz:=10.0 -p sensor_id:=imu
ros2 run sensor_processor_cpp sensor_processor --ros-args -p window_size:=50
ros2 service call /statistics sensor_interfaces/srv/Statistics "{sensor_id: \"\"}"
ros2 run rate_monitor_cpp rate_monitor --ros-args -p topic:=sensor_reading -p report_interval_ms:=500
ros2 run goal_action_server_cpp navigate_to_goal_server
ros2 action send_goal /navigate_to_goal sensor_interfaces/action/NavigateToGoal \
  "{goal_pose: {position: {x: 3.0, y: 4.0, z: 0.0}}}"
```

Observed runtime results (2026-12-27): topic `Publisher count: 1, Subscription count: 1`; statistics `{count=34, minimum≈-1.0, maximum≈1.0, mean≈0.024}` for a 10 Hz sine, `{count=0}` for an unknown sensor_id; action goal on (3,4) → `success: true, distance_travelled: 5.0` (3-4-5 triangle); rate monitor tracked 10.00 msg/s then drained to 0 after the publisher died.

Also changed: `study/02-topics_services_actions/plan.md` Read line patched to the working docs.ros.org URL (200).

## Gates passed

| Plan item                                                                    | Status          | Evidence                                                                                                                                         |
| ---------------------------------------------------------------------------- | --------------- | ------------------------------------------------------------------------------------------------------------------------------------------------ |
| Study: nodes/topics/services/actions/custom messages                         | passed          | implemented + observed across the six packages above                                                                                             |
| Theory: duration/feedback/cancellation; custom interfaces; blocking callback | passed          | table above; action server thread-per-goal; Q3                                                                                                   |
| Build: C++ sensor publisher, processing node, action server                  | passed          | three packages build warning-free; runtime smoke 2026-12-27                                                                                      |
| Code: LeetCode 933 → message-rate monitor                                    | passed          | official semantics fetched; 4 gtests; live 10 msg/s ramp + drain                                                                                 |
| Scenario: should 'drive to goal' be a service?                               | passed          | Q3 — no; action, argued by implementation                                                                                                        |
| **Done when: tests cover success, timeout and cancellation**                 | **passed**      | `test_navigate_to_goal.cpp`: 3/3 green (912 ms), in-process client+server                                                                        |
| Lab: topic / service / tf2 demos + pass criteria                             | passed          | `sum=5`; `[0.200, 0.000, 0.100]`; transient_local explained (Q1) and proven live                                                                 |
| Lab: rewrite each demo in C++                                                | passed          | `lab_demos_cpp`, 4 executables, parity verified against the demos                                                                                |
| Read: publisher/subscriber tutorial                                          | partial         | dead link found and fixed; the reading itself is the user's                                                                                      |
| Read: ros2/demos                                                             | unknown         | not verifiable from disk                                                                                                                         |
| Check: undeclared dependency (clean container)                               | passed          | GitHub CI run 52471365238: rosdep check green, 128 tests                                                                                         |
| Check: stale install/ overlay                                                | passed (day 01) | day-01 deliberate reproduction; same discipline applies                                                                                          |
| Check: untracked/generated file (fresh clone in CI)                          | passed          | all day-02 files committed (f8f77d3) and built from a clean clone in CI                                                                          |
| Lint coverage: all six packages                                              | passed          | `sensor_interfaces` gained `ament_lint` test_depends + BUILD_TESTING block (2026-12-28); xmllint + lint_cmake now run, workspace total 128 tests |

## Close-out

- **What broke:** every failure named its missing piece — `ament_target_dependencies` (removed in Lyrical), `get_full_name` (doesn't exist), `const char*` concatenation, three wrong test expectations from memory, a stale test binary, six lint violations. The two that cost the most time were the **stale `colcon test` binary** (pitfall #3) and the **action-naming assumption** (pitfall #2), both caught only by running things.
- **How I found it:** the audit loop — `/check_gaps` decomposed the plan, then each gap was filled with evidence: `ros2 action list` for naming, the official problem statement for 933, header inspection in `/opt/ros/lyrical/include` for every API shape before writing code.
- **What I would change in a real vehicle/robot:** treat distro docs as _claims_ — Lyrical removed a macro every tutorial still shows, and the API shapes (const char* getters, private handle methods) differ from what memory and older docs assert; verify naming/QoS/API against the installed headers and live tools before writing clients. And never trust a test failure you can't reproduce from a fresh build.
