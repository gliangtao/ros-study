# =============================================================================
# lab_demos_cpp — four small executables, one per communication pattern.
#
# FOR SOMEONE WHO HAS NEVER USED ROS 2:
#   This package holds the day 02 lab rewrites: lab_talker (topic),
#   lab_add_two_ints_server (service), lab_static_tf_publisher and lab_tf_echo
#   (TF). Each is a single .cpp file with no custom message types, which makes
#   this the easiest package in the repo to read first.
#
#   The CMakeLists below is the same shape for every ament_cmake package:
#     1. cmake_minimum_required + project()
#     2. compiler warnings
#     3. find_package() for each dependency
#     4. add_executable() + target_link_libraries() per program
#     5. install() so `ros2 run` can find them
#     6. lint tests, then ament_package()
# =============================================================================

cmake_minimum_required(VERSION 3.20)
project(lab_demos_cpp VERSION 0.1.0)

# -Wall -Wextra -Wpedantic: every warning GCC/Clang offers. ROS packages treat
# warnings as part of the contract, and this repo's CI lints them.
if(CMAKE_COMPILER_IS_GNUCXX OR CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  add_compile_options(-Wall -Wextra -Wpedantic)
endif()

# find_package(X REQUIRED) = "this build needs X's CMake config". CMake looks
# for XConfig.cmake along CMAKE_PREFIX_PATH (set by the sourced ROS
# environment). REQUIRED fails the configure step immediately if it is missing,
# rather than producing a confusing compile error later.
find_package(ament_cmake REQUIRED)
find_package(rclcpp REQUIRED)              # the ROS 2 C++ client library
find_package(example_interfaces REQUIRED)  # String, AddTwoInts (built-in types)
find_package(tf2_ros REQUIRED)               # broadcaster + buffer
find_package(geometry_msgs REQUIRED)       # TransformStamped, Pose

# One executable per demo in the day's lab block: the topic pattern, the
# service pattern, and the TF2 pattern (static publisher + echo).
#
# target_link_libraries() links the *namespaced imported targets* each package
# exports (rclcpp::rclcpp, tf2_ros::tf2_ros, ...). Note that Lyrical has no
# ament_target_dependencies macro — every ROS 2 tutorial still shows it, but
# it is gone from this distro. Linking the namespaced targets is the modern
# equivalent, and it is what makes the include paths and libraries line up.

add_executable(lab_talker src/lab_talker.cpp)
target_compile_features(lab_talker PRIVATE cxx_std_17)
target_link_libraries(lab_talker
  rclcpp::rclcpp
  example_interfaces::example_interfaces
)

add_executable(lab_add_two_ints_server src/lab_add_two_ints_server.cpp)
target_compile_features(lab_add_two_ints_server PRIVATE cxx_std_17)
target_link_libraries(lab_add_two_ints_server
  rclcpp::rclcpp
  example_interfaces::example_interfaces
)

add_executable(lab_static_tf_publisher src/lab_static_tf_publisher.cpp)
target_compile_features(lab_static_tf_publisher PRIVATE cxx_std_17)
target_link_libraries(lab_static_tf_publisher
  rclcpp::rclcpp
  tf2_ros::tf2_ros
  geometry_msgs::geometry_msgs
)

add_executable(lab_tf_echo src/lab_tf_echo.cpp)
target_compile_features(lab_tf_echo PRIVATE cxx_std_17)
target_link_libraries(lab_tf_echo
  rclcpp::rclcpp
  tf2_ros::tf2_ros
  geometry_msgs::geometry_msgs
)

# install(TARGETS ... DESTINATION lib/${PROJECT_NAME}) puts the executables
# where `ros2 run lab_demos_cpp lab_talker` looks for them. Without this, the
# programs build but are invisible to the ros2 tooling.
install(TARGETS lab_talker lab_add_two_ints_server
  lab_static_tf_publisher lab_tf_echo
  DESTINATION lib/${PROJECT_NAME}
)

# Lint tests: cpplint, uncrustify, copyright, xmllint, cppcheck. They only
# register because package.xml declares <test_depend>ament_lint_auto</
# and <test_depend>ament_lint_common</test_depend> — without those, this block
# silently does nothing (day-02 pitfall #5).
if(BUILD_TESTING)
  find_package(ament_lint_auto REQUIRED)
  ament_lint_auto_find_test_dependencies()
endif()

# Finalises the package: installs it and registers it with the ament index,
# which is how `ros2 pkg list` finds it. Every ament_cmake package ends here.
ament_package()