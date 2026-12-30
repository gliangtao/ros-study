# Day 01 notes — Workspaces and build system

Dates: 2026-12-26 → 2026-12-27 · ROS 2 Lyrical, Ubuntu 26.04, system python 3.14.4, cmake 4.2.3, g++ 15.2.0, colcon-core 0.21.3 · CI: GitHub Actions ubuntu-latest, ros:lyrical-ros-core container

## Theory

The day's core, as understood after the work: **three independent declaration/resolution systems that must agree**, each failing in a different place:

1. **package.xml** → rosdep + colcon topological sort (what gets installed, in what order)
2. **CMakeLists.txt / setup.py** → the build backend at configure time (what compiles, what gets installed)
3. **sourced environment** (PATH, PYTHONPATH, AMENT_PREFIX_PATH, CMAKE_PREFIX_PATH) → runtime and build-time resolution (which interpreter, which package wins)

Every failure of the day was a disagreement between two of these — and on 12-27 a fourth appeared: the **CI platform's own defaults** (root-vs-sudo, sh-vs-bash, image contents) are another environment nobody declared. The lesson generalizes: _"builds on my machine" is a statement about my environment, not about the repo._ Only a clean clone in a foreign environment proves the repo.

## Pitfalls

1. **Conda shadows system python (the big one).** Builds died with `ModuleNotFoundError: No module named 'em' / 'catkin_pkg' / 'ament_package'`. Cause: shell auto-activates conda env `usd312` (python **3.12**) first on PATH; CMake's `find_package(Python3)` picked it; ROS Lyrical is built against python **3.14** (`/usr/bin/python3`), whose dist-packages have the modules. Fix: `env PATH=/usr/bin:/bin /usr/bin/python3 -m colcon build ...`. **Keep PYTHONPATH** — it's what puts `/opt/ros/lyrical/lib/python3.14/site-packages` (home of `ament_package`) on the interpreter path; unsetting it breaks differently.
2. **Undeclared rosidl dependencies.** `KeyError: 'std_msgs'` during `robot_interfaces` generation. Cause: `.msg` referenced `std_msgs`/`geometry_msgs` types but only `builtin_interfaces` was declared. Fix: add every referenced package to both CMake `DEPENDENCIES` and `package.xml`. (Q2's two-systems rule, hit for real.)
3. **Missing `__init__.py`.** `find_packages()` returned `[]` → setuptools installed nothing → `ModuleNotFoundError: talker_listener_py` in pytest. Fix: create `talker_listener_py/__init__.py`. The Python equivalent of forgetting `add_library()`.
4. **pytest collected 0 tests (exit 5).** Cause: removed `tests_require=['pytest']` from setup.py without replacement; colcon's pytest extension gates on `has_test_dependency(setup_py_data, 'pytest')`. Fix: `extras_require={'test': ['pytest']}` (modern spelling of the same contract).
5. **My own gtest expectation was wrong.** `MoveAssignmentClosesOldOwner` asserted `b.get() == second`; after `b = std::move(a)`, move-assignment closes b's _original_ fd and steals a's, so correct is `b.get() == first`. The library was right; the test caught a bug in my expectation. Tests earn their keep immediately.
6. **Lint contract.** `ament_copyright` rejects a bare name (`license=<unknown>`) — needs a recognized license header (added Apache-2.0 block). `ament_uncrustify` style diffs fixed with `ament_uncrustify --reformat` (default config `ament_code_style_0_78.cfg`).
7. **Clean-clone build failed on first try: `Could not find ament_cmakeConfig.cmake`.** I ran the clone test with `env -i` (no conda) but also without sourcing the underlay — Q3's rule (underlay first) reproduced as a real failure. Fix: `source /opt/ros/lyrical/setup.bash` before colcon in any minimal environment.
8. **`sudo: not found` on GitHub Actions.** The ros:lyrical-ros-core container runs as **root**; sudo does not exist there. Fix: guard with `command -v sudo` and use it only when present.
9. **`HTTP Error 503: Backend.max_conn` during `rosdep update`.** Transient GitHub-side error fetching the rosdistro index. Fix: retry loop (5 attempts, 15 s apart), final attempt authoritative.
10. **`setup.bash: builtin: not found`.** GitHub Actions defaults `run:` steps to **sh (dash)** on Linux runners; ROS's setup.bash is a bash script. Fix: job-level `defaults.run.shell: bash`.
11. **Image-content assumption.** I assumed ros:lyrical-ros-core ships colcon + rosdep + a compiler; it ships none of them. Verified by _running_ the image, not by reading docs. Rule: verify container contents before writing CI against them.

Stale-overlay experiment (12-27, deliberate reproduction — completes the "Check after answering" trio): with the overlay sourced, `rm -rf build install` → same shell: `ros2 pkg list` 0 matches, `ModuleNotFoundError: talker_listener_py`, `ros2 run` "Package not found". Rebuild in the same shell → 3/3 finished; fresh shell → import OK; tests 26/26 green. Recovery discipline confirmed: **new shell (or exec bash) after wiping build/install**.

Also: `.gitignore` gained `/install/`, `/log/`, `/build-manual/`, `.pytest_cache/` so colcon artifacts stay out of git.

## Questions & Answers

### Q1: ament_cmake vs ament_python?

`<export><build_type>` in `package.xml` selects the toolchain colcon invokes:

|                | ament_cmake                                                | ament_python                               |
| -------------- | ---------------------------------------------------------- | ------------------------------------------ |
| Backend        | CMake                                                      | setuptools (`setup.py`)                    |
| For            | C++ nodes, `.msg`/`.srv`/`.action` generation, native libs | pure Python, no compiled extension         |
| Install layout | `lib/<pkg>/`, headers in `include/`                        | module into `lib/python3.x/site-packages/` |
| Entry points   | ament index registration                                   | `entry_points` console scripts             |

Counts in this install (`/opt/ros/lyrical/share/*/package.xml`): **394 ament_cmake, 80 ament_python, 8 bare cmake**. CMake dominates because most core packages are C++ or generate interfaces.

**Subtlety:** `ament_python` does not mean "no CMake." `rclpy` is Python but declares `build_type: ament_cmake` — it compiles a pybind11 extension and generates interfaces. Rule: _can setuptools build it alone?_ If not (C++ compile, or rosidl generation) → ament_cmake. `robot_interfaces` is ament_cmake for exactly this reason. Release-notes corroboration (12-27): Lyrical allows `ament_python_install_package()` to be called multiple times so generated messages and code can live in the same Python package (ament/ament_cmake#587) — the boundary is blurring further.

### Q2: package.xml dependencies vs CMake targets?

Two **independent declaration systems that must agree**:

- `package.xml` (`<build_depend>` etc.) → consumed by **rosdep** and **colcon's topological sort**. Says what must be installed and in what order packages build.
- `CMakeLists.txt` (`find_package`, `target_link_libraries`, `ament_target_dependencies`) → consumed by **CMake at configure time**. Says what actually compiles and links.

A `<build_depend>` does **not** create a link. `demo_nodes_cpp` declares `rclcpp` as build_depend, but you still need `find_package(rclcpp REQUIRED)` + `ament_target_dependencies()`/`target_link_libraries()` in CMake. `ament_target_dependencies()` is the bridge: it reads each package's _exported_ CMake config (the `ament_cmake_export_*` macros in `share/`) and wires include dirs, libs, definitions.

Failure modes split by which side you forget:

- Missing CMake declaration → compile/link error **on your machine, immediately**.
- Missing `package.xml` entry → may build locally (dependency present transitively), **fails on a clean clone**. This is the plan's scenario.

Verified live: `robot_interfaces` failed with `KeyError: 'std_msgs'` until `std_msgs`/`geometry_msgs` were added to **both** `rosidl_generate_interfaces(... DEPENDENCIES ...)` and `package.xml`. Now also verified automatically: CI's `rosdep check --from-paths src` passes on every push.

### Q3: underlay and overlay sourcing order?

Underlay = system ROS (`/opt/ros/lyrical`), sourced **first**. Overlay = your workspace `install/`, sourced **after**:

```bash
source /opt/ros/lyrical/setup.bash        # underlay
source ~/.../ros-study/install/setup.bash  # overlay
```

Sourcing appends to `AMENT_PREFIX_PATH`, `CMAKE_PREFIX_PATH`, `PYTHONPATH`, `LD_LIBRARY_PATH`. **Later-sourced paths win resolution**, so an overlay can shadow a same-named underlay package — that's how you develop a patched package over a system install without touching `/opt`.

Consequences:

1. colcon needs the underlay's CMake configs discoverable → source underlay before `colcon build` (reproduced as pitfall #7).
2. Stale overlay = phantom behavior: delete `build/` + `install/` **and open a new shell** (or `exec bash`) after wiping (reproduced deliberately, 12-27). Same bug class as the conda shadowing below: environment precedence.

### Q4: Why did the build pass locally but fail on GitHub? (12-27)

Four environment assumptions made from memory instead of verification: root-without-sudo (#8), sh-vs-bash (#10), image contents (#11), plus a transient network 503 (#9). Same class as the conda shadowing (#1): resolution order and environment defaults decide what "build" means. The method that fixed it durably: **run the workflow's exact steps in the exact image locally (`docker run ros:lyrical-ros-core`) before pushing**, then let GitHub be the final arbiter.

## Practices

| Package                  | build_type   | Demonstrates                                                                                   |
| ------------------------ | ------------ | ---------------------------------------------------------------------------------------------- |
| `src/fd_wrapper`         | ament_cmake  | C++ lib + gtest; RAII fd wrapper (move semantics, deleted copy); header install + EXPORT       |
| `src/robot_interfaces`   | ament_cmake  | rosidl generation: `RobotState.msg`, `BatteryStatus.msg`, `SetMode.srv`                        |
| `src/talker_listener_py` | ament_python | setup.py/`find_packages`/`entry_points`/`extras_require`; console scripts; launch file; pytest |

Verified: `colcon build` 3/3 · `colcon test` **26 tests, 0 errors, 0 failures, 3 skipped** (re-verified 12-27 after the stale-overlay experiment) · live talker→listener round-trip of the generated `RobotState` · `ros2 interface show robot_interfaces/msg/RobotState` resolves with full nesting.

Manual-build practice (both routes verified):

```bash
# colcon, scoped
env PATH=/usr/bin:/bin /usr/bin/python3 -m colcon build --packages-select fd_wrapper
env PATH=/usr/bin:/bin /usr/bin/python3 -m colcon test --packages-select fd_wrapper

# raw CMake (what colcon wraps)
cmake -S src/fd_wrapper -B build-manual/fd_wrapper -DCMAKE_PREFIX_PATH=/opt/ros/lyrical -DBUILD_TESTING=ON
cmake --build build-manual/fd_wrapper -j"$(nproc)"
ctest --test-dir build-manual/fd_wrapper   # 7/7 (4 gtest + 3 lint)
```

The two raw flags are exactly what colcon computes: `CMAKE_PREFIX_PATH` (find_package discovery) and `BUILD_TESTING`. Raw build skips `make install` + ament index registration, so the package is invisible to `ros2` tooling — fine for the gtest binary, not for `ros2 run`.

Clean-clone recipe (the gate, proven twice — locally and on GitHub):

```bash
git clone <repo> && cd <repo>
source /opt/ros/lyrical/setup.bash        # underlay first — pitfall #7
env PATH=/usr/bin:/bin /usr/bin/python3 -m colcon build --symlink-install
env PATH=/usr/bin:/bin /usr/bin/python3 -m colcon test
```

- **CI**: `.github/workflows/ci.yml` — container ros:lyrical-ros-core; checkout → install rosdep → init+update (retry) → toolchain (build-essential, cmake, colcon) → `rosdep check --from-paths src --rosdistro lyrical --ignore-src` → build → test → test-result. **Green: run 52190097028, 1m15s.**
- **Readings**: ros2/examples shallow-cloned at `~/ai/github/ros2-examples` (1.9 MB). Lyrical release notes fetched — build-system-relevant findings: `ament_python_install_package()` multiple calls (ament/ament_cmake#587), new target `ament_cmake_ros_core::ament_ros_defaults`, colcon-fish for fish shells.
- rosdep: check green in CI; local init still needs the user's sudo (one-time: `sudo rosdep init && rosdep update`).

## Gates passed

| Plan item                         | Status    | Evidence                                                       |
| --------------------------------- | --------- | -------------------------------------------------------------- |
| Theory ×3                         | done      | Q1–Q3                                                          |
| Build: install stack              | done      | /opt/ros/lyrical, ROS_DISTRO=lyrical                           |
| Build: three packages             | done      | src/{fd_wrapper,robot_interfaces,talker_listener_py}; 26 tests |
| Build: establish CI               | done      | .github/workflows/ci.yml; run 52190097028 success              |
| Code: RAII fd wrapper             | done      | 4 gtests passing                                               |
| Scenario: three causes + proof    | done      | answered below                                                 |
| **Done when: clean clone builds** | **done**  | local pristine clone + GitHub CI                               |
| Check: undeclared dependency      | done (CI) | rosdep check green in CI; local init pending user sudo         |
| Check: stale overlay              | done      | deliberate reproduction 12-27                                  |
| Check: untracked/generated file   | done      | fresh GitHub clone needs nothing untracked                     |
| Read: ros2/examples               | prepared  | cloned; reading is the user's                                  |
| Read: Lyrical release notes       | prepared  | fetched; findings recorded                                     |

**Scenario answer — "builds on your PC but fails on a clean clone", three causes + proof:**

1. **Undeclared dependency** (missing from package.xml / rosidl DEPENDENCIES) → proof: `rosdep check --from-paths src` in a clean container (now a CI step); live reproduction: `KeyError: 'std_msgs'`.
2. **Stale environment/artifacts** (overlay, interpreter shadowing) → proof: fresh clone + new shell builds; deliberate stale-overlay reproduction; conda shadowing.
3. **Untracked or generated file** (needed locally, absent from VCS) → proof: fresh clone in CI fails to find the module; `git status` audit; `.gitignore` hygiene.

## Close-out

- **What broke:** Day 1 local: four declaration/plumbing gaps + one wrong test expectation. Day 2 (GitHub): four environment assumptions + one transient network error. All caught by the build/test loop within minutes each.
- **How I found it:** every failure's error named the missing piece (`sudo: not found`, `HTTP 503`, `builtin: not found`, `ModuleNotFoundError`); `gh run view --log-failed` for CI; read the first error, not the summary.
- **What I would change in a real vehicle/robot:** verify platform defaults before assuming (run CI steps in the exact image locally first); treat the repo as the only truth — "builds on my machine" is the failure mode, not the success criterion; pin/verify the environment (python version, distro, image tag) in CI from day one; retries for network flakiness; lint as a contract, not noise.
