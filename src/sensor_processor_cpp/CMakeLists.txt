# =============================================================================
# sensor_processor_cpp — builds one executable: subscription + service.
#
# FOR SOMEONE WHO HAS NEVER USED ROS 2:
#   Same shape as every ament_cmake package (see
#   ../sensor_publisher_cpp/CMakeLists.txt for the annotated walkthrough).
#   The one thing worth noticing here is that this package links
#   sensor_interfaces for *two* different message kinds — a .msg (the
#   subscription) and a .srv (the service) — and both come from the same
#   generated header family.
# =============================================================================

cmake_minimum_required(VERSION 3.20)
project(sensor_processor_cpp VERSION 0.1.0)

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
find_package(sensor_interfaces REQUIRED)   # SensorReading.msg + Statistics.srv

add_executable(sensor_processor src/sensor_processor.cpp)
target_compile_features(sensor_processor PRIVATE cxx_std_17)

# target_link_libraries() links the namespaced imported targets each package
# exports. Lyrical has no ament_target_dependencies macro (day-02 pitfall #1);
# these ::-suffixed targets are the modern equivalent and wire up include paths,
# libraries and compile definitions in one step.
target_link_libraries(sensor_processor
  rclcpp::rclcpp
  sensor_interfaces::sensor_interfaces
)

# install(TARGETS ... DESTINATION lib/${PROJECT_NAME}) puts the executable
# where `ros2 run sensor_processor_cpp sensor_processor` looks for it.
install(TARGETS sensor_processor
  DESTINATION lib/${PROJECT_NAME}
)

# Lint tests: cpplint, uncrustify, copyright, xmllint, cppcheck. They only
# register because package.xml declares the ament_lint test_depends — without
# those, this block silently does nothing (day-02 pitfall #5).
if(BUILD_TESTING)
  find_package(ament_lint_auto REQUIRED)
  ament_lint_auto_find_test_dependencies()
endif()

# Finalises the package: installs it and registers it with the ament index,
# which is how `ros2 pkg list` finds it. Every ament_cmake package ends here.
ament_package()