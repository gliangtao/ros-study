# Workspaces and build system

## Study: Linux development, ament, colcon, package.xml, CMake

## Theory: ament_cmake vs ament_python; package.xml dependencies vs CMake targets; underlay and overlay sourcing order.

## Build: Install stack; create workspace and three packages; establish CI

## Code: Write a RAII file-descriptor wrapper with move semantics and deleted copy.

To manually build C++ [fd_wrapper README.md](../../src/fd_wrapper/README.md)
To manually build Python [talker_listener_py README.md](../../src/talker_listener_py/README.md)

## Scenario: A package builds on your PC but fails on a clean clone. Give three causes and how to prove each.

## Done when: Clean clone builds successfully

## Read: [ros2/examples](https://github.com/ros2/examples) · [Lyrical release notes](https://docs.ros.org/en/lyrical/Releases/Release-Lyrical-Luth.html)

## Check after answering: Undeclared dependency (run rosdep in a clean container), stale install/ overlay sourced (new shell, delete build and install), untracked or generated file (fresh clone in CI).
