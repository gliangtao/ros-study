# Day 01 notes — Workspaces and build system

Dates: 2026-12-26 → 2026-12-27 · ROS 2 Lyrical, Ubuntu 26.04, system python 3.14.4, cmake 4.2.3, g++ 15.2.0, colcon-core 0.21.3

## Questions & answers

### Q1: ament_cmake vs ament_python?

`<export><build_type>` in `package.xml` selects the toolchain colcon invokes:

| | ament_cmake | ament_python |
|---|---|---|
| Backend | CMake | setuptools (`setup.py`) |
| For | C++ nodes, `.msg`/`.srv`/`.action` generation, native libs | pure Python, no compiled extension |
| Install layout | `lib/<pkg>/`, headers in `include/` | module into `lib/python3.x/site-packages/` |
| Entry points | ament index registration | `entry_points` console scripts |

Counts in this install (`/opt/ros/lyrical/share/*/package.xml`): **394 ament_cmake, 80 ament_python, 8 bare cmake**. CMake dominates because most core packages are C++ or generate interfaces.

**Subtlety:** `ament_python` does not mean "no CMake." `rclpy` is Python but declares `build_type: ament_cmake` — it compiles a pybind11 extension and generates interfaces. Rule: *can setuptools build it alone?* If not (C++ compile, or rosidl generation) → ament_cmake. `robot_interfaces` is ament_cmake for exactly this reason.

### Q2: package.xml dependencies vs CMake targets?

Two **independent declaration systems that must agree**:

- `package.xml` (`<build_depend>` etc.) → consumed by **rosdep** and **colcon's topological sort**. Says what must be installed and in what order packages build.
- `CMakeLists.txt` (`find_package`, `target_link_libraries`, `ament_target_dependencies`) → consumed by **CMake at configure time**. Says what actually compiles and links.

A `<build_depend>` does **not** create a link. `demo_nodes_cpp` declares `rclcpp` as build_depend, but you still need `find_package(rclcpp REQUIRED)` + `ament_target_dependencies()`/`target_link_libraries()` in CMake. `ament_target_dependencies()` is the bridge: it reads each package's *exported* CMake config (the `ament_cmake_export_*` macros in `share/`) and wires include dirs, libs, definitions.

Failure modes split by which side you forget:
- Missing CMake declaration → compile/link error **on your machine, immediately**.
- Missing `package.xml` entry → may build locally (dependency present transitively), **fails on a clean clone**. This is the plan's scenario.

Verified live: `robot_interfaces` failed with `KeyError: 'std_msgs'` until `std_msgs`/`geometry_msgs` were added to **both** `rosidl_generate_interfaces(... DEPENDENCIES ...)` and `package.xml`.

### Q3: underlay and overlay sourcing order?

Underlay = system ROS (`/opt/ros/lyrical`), sourced **first**. Overlay = your workspace `install/`, sourced **after**:

```bash
source /opt/ros/lyrical/setup.bash        # underlay
source ~/.../ros-study/install/setup.bash  # overlay
```

Sourcing appends to `AMENT_PREFIX_PATH`, `CMAKE_PREFIX_PATH`, `PYTHONPATH`, `LD_LIBRARY_PATH`. **Later-sourced paths win resolution**, so an overlay can shadow a same-named underlay package — that's how you develop a patched package over a system install without touching `/opt`.

Consequences:
1. colcon needs the underlay's CMake configs discoverable → source underlay before `colcon build`.
2. Stale overlay = phantom behavior: delete `build/` + `install/` **and open a new shell** (or `exec bash`) after wiping. Same bug class as the conda shadowing below: environment precedence.

## Practices (what was built)

| Package | build_type | Demonstrates |
|---|---|---|
| `src/fd_wrapper` | ament_cmake | C++ lib + gtest; RAII fd wrapper (move semantics, deleted copy); header install + EXPORT |
| `src/robot_interfaces` | ament_cmake | rosidl generation: `RobotState.msg`, `BatteryStatus.msg`, `SetMode.srv` |
| `src/talker_listener_py` | ament_python | setup.py/`find_packages`/`entry_points`/`extras_require`; console scripts; launch file; pytest |

Verified: `colcon build` 3/3 · `colcon test` **26 tests, 0 errors, 0 failures, 3 skipped** · live talker→listener round-trip of the generated `RobotState` · `ros2 interface show robot_interfaces/msg/RobotState` resolves with full nesting.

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

## Failure log (what broke → how found → fix)

1. **Conda shadows system python (the big one).** Builds died with `ModuleNotFoundError: No module named 'em' / 'catkin_pkg' / 'ament_package'`. Cause: shell auto-activates conda env `usd312` (python **3.12**) first on PATH; CMake's `find_package(Python3)` picked it; ROS Lyrical is built against python **3.14** (`/usr/bin/python3`), whose dist-packages have the modules. Fix: `env PATH=/usr/bin:/bin /usr/bin/python3 -m colcon build ...`. **Keep PYTHONPATH** — it's what puts `/opt/ros/lyrical/lib/python3.14/site-packages` (home of `ament_package`) on the interpreter path; unsetting it breaks differently.
2. **Undeclared rosidl dependencies.** `KeyError: 'std_msgs'` during `robot_interfaces` generation. Cause: `.msg` referenced `std_msgs`/`geometry_msgs` types but only `builtin_interfaces` was declared. Fix: add every referenced package to both CMake `DEPENDENCIES` and `package.xml`. (Q2's two-systems rule, hit for real.)
3. **Missing `__init__.py`.** `find_packages()` returned `[]` → setuptools installed nothing → `ModuleNotFoundError: talker_listener_py` in pytest. Fix: create `talker_listener_py/__init__.py`. The Python equivalent of forgetting `add_library()`.
4. **pytest collected 0 tests (exit 5).** Cause: removed `tests_require=['pytest']` from setup.py without replacement; colcon's pytest extension gates on `has_test_dependency(setup_py_data, 'pytest')`. Fix: `extras_require={'test': ['pytest']}` (modern spelling of the same contract).
5. **My own gtest expectation was wrong.** `MoveAssignmentClosesOldOwner` asserted `b.get() == second`; after `b = std::move(a)`, move-assignment closes b's *original* fd and steals a's, so correct is `b.get() == first`. The library was right; the test caught a bug in my expectation. Tests earn their keep immediately.
6. **Lint contract.** `ament_copyright` rejects a bare name (`license=<unknown>`) — needs a recognized license header (added Apache-2.0 block). `ament_uncrustify` style diffs fixed with `ament_uncrustify --reformat` (default config `ament_code_style_0_78.cfg`).

Also: `.gitignore` gained `/install/`, `/log/`, `/build-manual/`, `.pytest_cache/` so colcon artifacts stay out of git.

## Self-check vs plan ("Check after answering")

- **Undeclared dependency** — hit for real (failure #2). rosdep-in-clean-container check still pending.
- **Stale install/ overlay** — not hit as such; the conda shadowing (#1) is the same class (environment precedence). Fix discipline: new shell after wiping build/install.
- **Untracked/generated file** — `.gitignore` updated; fresh-clone-in-CI check pending (plan's "establish CI" build item).
- **Done when: clean clone builds** — build-from-scratch works repeatedly; true clean-clone verification pending CI.

## Close-out (three notes, per plan method)

- **What broke:** four distinct declaration/plumbing gaps (rosidl deps, `__init__.py`, pytest test-dep, conda interpreter) plus one wrong test expectation — all caught by the build/test loop within minutes each.
- **How I found it:** each failure's error message named the missing piece (`KeyError: 'std_msgs'`, `ModuleNotFoundError`, "NO TESTS RAN"); the pattern is that ROS build failures are *specific* — read the first error, not the summary.
- **What I would change in a real vehicle/robot:** pin the toolchain (python version, ROS distro) in CI from day one; treat lint as a contract, not noise; declare dependencies exhaustively even when they seem transitive — "builds on my machine" is the failure mode, not the success criterion.