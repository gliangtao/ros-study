# ros-study — project conventions

ROS 2 Lyrical study repository. Every day lives in `study/<NN>-<topic>/` with a
`plan.md` (the contract, transcribed from `plan/ROS2_Study_Plan.pdf`) and a
`notes.md` (what was actually done). Skills in `.claude/skills/` drive the
workflow: `write_plan`, `write_notes`, `check_gaps`.

## Code quality bar

Code written in this repo is written **production-ready from the first draft** —
the concise version, not a toy version to be fixed later. The standard was set by
an expert review of `src/goal_action_server_cpp` (day 02) and is enforced by
`colcon test` (lint + gtest) and CI.

- **Bounded resources.** No unbounded threads or queues. Cap concurrency and
  queue depth; reject or abort excess work at admission so every caller receives
  a terminal state. Never `std::thread(...).detach()` a thread that captures
  `this`.
- **Deterministic lifecycle.** Own every thread you create; join in the
  destructor; stop ingress (reset the server/handle) before tearing down.
- **Immutable snapshots.** Long-running operations read configuration from a copy
  taken at start, swapped atomically under a mutex — never live mutable state.
- **Validate before commit.** Check the whole parameter/event batch, stage onto
  locals, commit only if all pass — all-or-nothing semantics.
- **Delete what must not be copied.** Thread-owning types delete copy
  constructor/assignment.
- **Document the locking and the why.** One line per mutex stating what it guards;
  comments carry design decisions and traps, not narration of obvious code.

See the `code-style` skill for the full checklist and the reasoning behind each
rule.

## Build & test

```bash
# Always force system python ahead of any conda env (day-01 pitfall #1):
source /opt/ros/lyrical/setup.bash
env PATH=/usr/bin:/bin /usr/bin/python3 -m colcon build --symlink-install
env PATH=/usr/bin:/bin /usr/bin/python3 -m colcon test
env PATH=/usr/bin:/bin /usr/bin/python3 -m colcon test-result --test-result-base build

# Local CI in the exact CI container, before pushing:
./setup/run_ci_local.sh          # working tree
./setup/run_ci_local.sh --clean  # pristine clone of HEAD
```

- **`colcon test` does not recompile edited sources** — it can run a stale test
  binary. Always `colcon build` explicitly first (day-02 pitfall #3).
- Lint tests (cpplint, uncrustify, copyright, xmllint, cppcheck) only register
  when `package.xml` declares `<test_depend>ament_lint_auto</test_depend>` and
  `<test_depend>ament_lint_common</test_depend>` (day-02 pitfall #5).
- Keep C++ lines ≤ 80 chars; run `ament_uncrustify --reformat` before committing.
- The `ros:lyrical-ros-core` container runs as root and leaves root-owned
  `build/ install/ log/`; clean with
  `docker run --rm -v "$PWD":/w alpine sh -c 'rm -rf /w/build /w/install /w/log'`.

## Lyrical-specific API notes

- **`ament_target_dependencies` does not exist** in Lyrical. Link namespaced
  imported targets instead: `rclcpp::rclcpp`, `rclcpp_action::rclcpp_action`,
  and the rosidl aggregate `pkg::pkg`.
- **Action names are namespace-scoped**, not node-scoped: a relative action name
  on a node in namespace N is exposed as `/N/<action_name>` — no node-name
  element, unlike services. Verify with `ros2 action list`.
- `Node::get_name()` / `get_namespace()` return `const char*`; there is no
  `get_full_name()`.
- `Client::async_send_goal` takes `const Goal&` by value, not a shared pointer;
  `ClientGoalHandle::async_get_result` is private — use the public
  `Client::async_get_result(goal_handle)`; `ClientGoalHandle::get_status()`
  returns `int8_t`.
- A trailing `\` inside a `//` comment triggers `-Wcomment`; cpplint rejects C
  types (`long long`) — use `int64_t` + `PRId64`.

## Repo layout

- `src/` — ament packages (C++ and Python). Each has `package.xml` +
  `CMakeLists.txt` or `setup.py`.
- `study/<NN>-<topic>/` — `plan.md` (contract) + `notes.md` (record).
- `.claude/skills/` — `write_plan`, `write_notes`, `check_gaps`, `code-style`.
- `.github/workflows/ci.yml` — clean-clone build & test in `ros:lyrical-ros-core`.
- `setup/run_ci_local.sh` — the same steps locally, in the same container.