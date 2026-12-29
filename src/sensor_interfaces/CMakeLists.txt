# ============================================================================
# sensor_interfaces — the "data dictionary" package for day 02.
#
# WHAT THIS PACKAGE IS, FOR SOMEONE WHO HAS NEVER USED ROS 2:
#   ROS 2 programs (called *nodes*) talk by exchanging typed messages. Before
#   two nodes can exchange a message, both must agree on its shape — field
#   names, field types, nesting. This package is where that agreement is
#   written down, in three tiny text files:
#
#       msg/SensorReading.msg        a periodic measurement (topic data)
#       srv/Statistics.srv           a request/response pair (service)
#       action/NavigateToGoal.action a long-running goal (action)
#
#   Those three files are the whole package. Everything else below exists to
#   turn them into real C++/Python types at build time.
#
# WHY A SEPARATE PACKAGE AT ALL:
#   Any node that uses these types must declare a dependency on this package
#   (in its package.xml AND its CMakeLists.txt). Keeping the types in one
#   place means a change to SensorReading.msg recompiles every consumer, so
#   nothing can silently drift out of sync.
# ============================================================================

cmake_minimum_required(VERSION 3.20)
project(sensor_interfaces VERSION 0.1.0)

# -Wall -Wextra -Wpedantic: turn on every warning GCC/Clang offer. Warnings
# are cheap to read now and expensive to discover later; ROS packages treat
# them as part of the contract (this repo's CI runs linters over them).
if(CMAKE_COMPILER_IS_GNUCXX OR CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  add_compile_options(-Wall -Wextra -Wpedantic)
endif()

# find_package(X REQUIRED) = "this build needs package X's CMake config".
# CMake searches CMAKE_PREFIX_PATH (which the sourced ROS environment sets)
# for XConfig.cmake. REQUIRED means: fail the configure step immediately if
# it is missing, rather than failing later with a confusing compile error.
find_package(ament_cmake REQUIRED)
find_package(std_msgs REQUIRED)         # provides std_msgs/msg/Header etc.
find_package(geometry_msgs REQUIRED)    # provides geometry_msgs/msg/Pose etc.
find_package(rosidl_default_generators REQUIRED)  # the .msg -> code compiler

# rosidl_generate_interfaces() reads the listed files and generates C, C++,
# Python and introspection typesupport for each one. The generated C++ headers
# land in the build tree as e.g. <sensor_interfaces/msg/sensor_reading.hpp>
# — note the file SensorReading.msg becomes sensor_reading.hpp: ROS 2 style
# is snake_case file names, PascalCase type names inside.
#
# DEPENDENCIES must name every *external* package whose types appear in the
# files below. Forget one and generation fails with `KeyError: 'std_msgs'`
# (that exact failure is recorded as day-01 pitfall #2). This is the single
# most common first-day mistake with custom messages.
rosidl_generate_interfaces(${PROJECT_NAME}
  "msg/SensorReading.msg"
  "srv/Statistics.srv"
  "action/NavigateToGoal.action"
  DEPENDENCIES std_msgs geometry_msgs
)

# Tells downstream packages "if you use anything from me, you also need
# rosidl_default_runtime". Without this line, a consumer can compile but
# fail at runtime when it tries to look up a message type.
ament_export_dependencies(rosidl_default_runtime)

# Lint tests: cpplint, uncrustify, copyright, xmllint, cppcheck. They only
# register because package.xml declares the ament_lint test_depends — without
# those declarations this block silently does nothing (day-02 pitfall #5).
# There is no C++ source here to compile, but the .msg/.srv/.action files are
# still checked: xmllint over package.xml, cppcheck/uncrustify conventions
# carry over, and the copyright header is enforced consistently.
if(BUILD_TESTING)
  find_package(ament_lint_auto REQUIRED)
  ament_lint_auto_find_test_dependencies()
endif()

# ament_package() finalises the package: installs it, registers it with the
# ament index (which is how `ros2 pkg list` finds it), and sets up the
# install rules. Every ament_cmake package ends with this line.
ament_package()