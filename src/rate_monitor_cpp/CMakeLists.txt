# =============================================================================
# rate_monitor_cpp — LeetCode 933 as a plain C++ class, plus a ROS node.
#
# FOR SOMEONE WHO HAS NEVER USED ROS 2:
#   This package splits the work in two on purpose:
#     include/rate_monitor_cpp/recent_counter.hpp  — the algorithm, pure C++
#     src/rate_monitor_node.cpp                    — the ROS wiring
#   Keeping the algorithm in a header with no ROS dependency means the gtest
#   can test it without a middleware, an executor or DDS — it runs in
#   microseconds. That separation is the lesson: not every problem needs ROS.
#
#   The rest is the standard ament_cmake shape: find_package, add_executable,
#   target_link_libraries, install, lint tests, ament_package().
# =============================================================================

cmake_minimum_required(VERSION 3.20)
project(rate_monitor_cpp VERSION 0.1.0)

# -Wall -Wextra -Wpedantic: every warning GCC/Clang offers. ROS packages treat
# warnings as part of the contract, and this repo's CI lints them.
if(CMAKE_COMPILER_IS_GNUCXX OR CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  add_compile_options(-Wall -Wextra -Wpedantic)
endif()

# find_package(X REQUIRED) = "this build needs X's CMake config". CMake looks
# for XConfig.cmake along CMAKE_PREFIX_PATH (set by the sourced ROS
# environment). REQUIRED fails the configure step immediately if missing.
find_package(ament_cmake REQUIRED)
find_package(rclcpp REQUIRED)              # the ROS 2 C++ client library
find_package(sensor_interfaces REQUIRED)   # SensorReading.msg (generated)

add_executable(rate_monitor src/rate_monitor_node.cpp)
target_compile_features(rate_monitor PRIVATE cxx_std_17)

# target_include_directories(... $<BUILD_INTERFACE:...>) exposes this package's
# own include/ directory (home of recent_counter.hpp) to the target at build
# time. The generator expression means "only when building this project".
target_include_directories(rate_monitor PRIVATE
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
)

# target_link_libraries() links the namespaced imported targets each package
# exports. Lyrical has no ament_target_dependencies macro (day-02 pitfall #1);
# these ::-suffixed targets are the modern equivalent.
target_link_libraries(rate_monitor
  rclcpp::rclcpp
  sensor_interfaces::sensor_interfaces
)

# install(TARGETS ... DESTINATION lib/${PROJECT_NAME}) puts the executable
# where `ros2 run rate_monitor_cpp rate_monitor` looks for it.
install(TARGETS rate_monitor
  DESTINATION lib/${PROJECT_NAME}
)
# install(DIRECTORY include/ DESTINATION include) exports the header so other
# packages could use RecentCounter directly.
install(
  DIRECTORY include/
  DESTINATION include
)

if(BUILD_TESTING)
  # Lint tests: cpplint, uncrustify, copyright, xmllint, cppcheck. They only
  # register because package.xml declares the ament_lint test_depends; without
  # those declarations this block silently does nothing (day-02 pitfall #5).
  find_package(ament_lint_auto REQUIRED)
  ament_lint_auto_find_test_dependencies()

  # The LeetCode 933 semantics tests. Note what is *missing* compared with the
  # action-server package: no target_link_libraries for rclcpp. RecentCounter
  # is pure C++, so the test needs only the header — which is exactly why the
  # algorithm was kept out of the ROS-dependent file.
  find_package(ament_cmake_gtest REQUIRED)
  ament_add_gtest(test_recent_counter test/test_recent_counter.cpp)
  target_include_directories(test_recent_counter PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
  )
endif()

# Finalises the package: installs it and registers it with the ament index,
# which is how `ros2 pkg list` finds it. Every ament_cmake package ends here.
ament_package()