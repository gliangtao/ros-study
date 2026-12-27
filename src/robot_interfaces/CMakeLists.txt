cmake_minimum_required(VERSION 3.20)
project(robot_interfaces VERSION 0.1.0)

if(CMAKE_COMPILER_IS_GNUCXX OR CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  add_compile_options(-Wall -Wextra -Wpedantic)
endif()

find_package(ament_cmake REQUIRED)
find_package(builtin_interfaces REQUIRED)
find_package(std_msgs REQUIRED)
find_package(geometry_msgs REQUIRED)
find_package(rosidl_default_generators REQUIRED)

# Declare every .msg/.srv/.action here. rosidl generates C + Python +
# introspection typesupport from this list at build time.
# DEPENDENCIES must list every external package whose types are referenced
# in the .msg/.srv files, or generation fails with KeyError at build time.
rosidl_generate_interfaces(${PROJECT_NAME}
  "msg/RobotState.msg"
  "msg/BatteryStatus.msg"
  "srv/SetMode.srv"
  DEPENDENCIES builtin_interfaces std_msgs geometry_msgs
)

ament_export_dependencies(rosidl_default_runtime)
ament_package()