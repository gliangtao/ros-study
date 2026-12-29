# =============================================================================
# goal_action_server_cpp — the action server, plus its gate tests.
#
# FOR SOMEONE WHO HAS NEVER USED ROS 2:
#   This package is unusual in one respect worth understanding: the node class
#   lives in a *header* (include/goal_action_server_cpp/
#   navigate_to_goal_server.hpp) rather than a .cpp, and src/main.cpp is only
#   the entry point. That is deliberate — the gtest in test/ constructs the
#   class in-process, so it needs the full definition, not just a declaration.
#   One implementation, shared by the executable and the tests.
#
#   The rest is the standard ament_cmake shape: find_package, add_executable,
#   target_link_libraries, install, lint tests, ament_package().
# =============================================================================

cmake_minimum_required(VERSION 3.20)
project(goal_action_server_cpp VERSION 0.1.0)

# -Wall -Wextra -Wpedantic: every warning GCC/Clang offers. Note that cpplint
# in this repo also enforces include-what-you-use, which is why the header
# includes <memory> explicitly rather than relying on a transitive include.
if(CMAKE_COMPILER_IS_GNUCXX OR CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  add_compile_options(-Wall -Wextra -Wpedantic)
endif()

# find_package(X REQUIRED) = "this build needs X's CMake config". CMake looks
# for XConfig.cmake along CMAKE_PREFIX_PATH (set by the sourced ROS
# environment). REQUIRED fails the configure step immediately if missing.
find_package(ament_cmake REQUIRED)
find_package(rclcpp REQUIRED)              # the ROS 2 C++ client library
find_package(rclcpp_action REQUIRED)       # the action client library
find_package(sensor_interfaces REQUIRED)   # NavigateToGoal.action (generated)

add_executable(navigate_to_goal_server src/main.cpp)
target_compile_features(navigate_to_goal_server PRIVATE cxx_std_17)

# target_include_directories(... $<BUILD_INTERFACE:...>) exposes the package's
# own include/ directory to this target at build time. The generator expression
# means "only when building this project" — it is not exported to consumers,
# which is correct here because the header is private to the package.
target_include_directories(navigate_to_goal_server PRIVATE
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
)

# target_link_libraries() links the namespaced imported targets each package
# exports. Lyrical has no ament_target_dependencies macro (day-02 pitfall #1);
# these ::-suffixed targets are the modern equivalent.
target_link_libraries(navigate_to_goal_server
  rclcpp::rclcpp
  rclcpp_action::rclcpp_action
  sensor_interfaces::sensor_interfaces
)

# install(TARGETS ... DESTINATION lib/${PROJECT_NAME}) puts the executable
# where `ros2 run goal_action_server_cpp navigate_to_goal_server` looks for it.
install(TARGETS navigate_to_goal_server
  DESTINATION lib/${PROJECT_NAME}
)
# install(DIRECTORY include/ DESTINATION include) exports the header so other
# packages could #include it. Not strictly needed by this package's own tests
# (they use the build-tree path above), but it is the correct thing to do for
# a package that publishes a class.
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

  # The day's "Done when" gate: tests covering success, timeout and
  # cancellation. ament_add_gtest() wraps GoogleTest: it compiles the file,
  # links gtest, and registers a ctest entry so `colcon test` runs it.
  find_package(ament_cmake_gtest REQUIRED)
  ament_add_gtest(test_navigate_to_goal test/test_navigate_to_goal.cpp)
  target_include_directories(test_navigate_to_goal PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
  )
  target_link_libraries(test_navigate_to_goal
    rclcpp::rclcpp
    rclcpp_action::rclcpp_action
    sensor_interfaces::sensor_interfaces
  )
endif()

# Finalises the package: installs it and registers it with the ament index,
# which is how `ros2 pkg list` finds it. Every ament_cmake package ends here.
ament_package()