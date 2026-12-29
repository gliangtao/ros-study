# =============================================================================
# sensor_publisher_cpp — builds one executable: a topic publisher.
#
# FOR SOMEONE WHO HAS NEVER USED ROS 2:
#   This is the smallest complete ament_cmake package in the repo: one source
#   file, one executable. Read it alongside src/sensor_publisher_cpp/src/
#   sensor_publisher.cpp — the CMake file is the "how it gets built" half of
#   the same story.
#
#   The shape every ament_cmake package follows:
#     1. cmake_minimum_required + project()
#     2. compiler warnings
#     3. find_package() for each dependency
#     4. add_executable() + target_link_libraries()
#     5. install() so `ros2 run` can find it
#     6. lint tests, then ament_package()
# =============================================================================

cmake_minimum_required(VERSION 3.20)
project(sensor_publisher_cpp VERSION 0.1.0)

# -Wall -Wextra -Wpedantic: turn on every warning GCC/Clang offer. Warnings
# are cheap to read now and expensive to discover later.
if(CMAKE_COMPILER_IS_GNUCXX OR CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  add_compile_options(-Wall -Wextra -Wpedantic)
endif()

# find_package(X REQUIRED) = "this build needs X's CMake config". CMake
# searches CMAKE_PREFIX_PATH (set by the sourced ROS environment) for
# XConfig.cmake. REQUIRED fails the configure step immediately if missing,
# rather than producing a confusing compile error much later.
find_package(ament_cmake REQUIRED)
find_package(rclcpp REQUIRED)              # the ROS 2 C++ client library
find_package(sensor_interfaces REQUIRED)   # our custom SensorReading message

add_executable(sensor_publisher src/sensor_publisher.cpp)

# target_compile_features(... cxx_std_17) requests C++17 for this target.
# ROS 2 Lyrical's rclcpp headers need at least C++17; declaring it here rather
# than relying on a compiler default keeps the build reproducible.
target_compile_features(sensor_publisher PRIVATE cxx_std_17)

# target_link_libraries() links the *namespaced imported targets* that each
# package exports: rclcpp::rclcpp and sensor_interfaces::sensor_interfaces.
#
# IMPORTANT for anyone following older tutorials: Lyrical has no
# ament_target_dependencies macro — it was removed from this distro (day-02
# pitfall #1). Linking the namespaced targets is the modern equivalent, and it
# is what wires up include paths, libraries and compile definitions. The
# declaration systems must still agree: package.xml tells rosdep/colcon what to
# install, and this file tells CMake what to compile and link.
target_link_libraries(sensor_publisher
  rclcpp::rclcpp
  sensor_interfaces::sensor_interfaces
)

# install(TARGETS ... DESTINATION lib/${PROJECT_NAME}) puts the executable
# where `ros2 run sensor_publisher_cpp sensor_publisher` looks for it. Without
# this, the program builds but is invisible to the ros2 tooling.
install(TARGETS sensor_publisher
  DESTINATION lib/${PROJECT_NAME}
)

# Lint tests: cpplint, uncrustify, copyright, xmllint, cppcheck. They only
# register because package.xml declares the ament_lint test_depends — without
# those declarations this block silently does nothing (day-02 pitfall #5).
if(BUILD_TESTING)
  find_package(ament_lint_auto REQUIRED)
  ament_lint_auto_find_test_dependencies()
endif()

# Finalises the package: installs it and registers it with the ament index,
# which is how `ros2 pkg list` finds it. Every ament_cmake package ends here.
ament_package()