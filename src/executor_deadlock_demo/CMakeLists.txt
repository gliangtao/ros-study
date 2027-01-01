cmake_minimum_required(VERSION 3.20)
project(executor_deadlock_demo VERSION 0.1.0)

if(CMAKE_COMPILER_IS_GNUCXX OR CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  add_compile_options(-Wall -Wextra -Wpedantic)
endif()

find_package(ament_cmake REQUIRED)
find_package(rclcpp REQUIRED)
find_package(example_interfaces REQUIRED)

add_executable(executor_deadlock_demo src/main.cpp)
target_compile_features(executor_deadlock_demo PRIVATE cxx_std_17)
target_include_directories(executor_deadlock_demo PRIVATE
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
)
target_link_libraries(executor_deadlock_demo
  rclcpp::rclcpp
  example_interfaces::example_interfaces
)

install(TARGETS executor_deadlock_demo
  DESTINATION lib/${PROJECT_NAME}
)

if(BUILD_TESTING)
  find_package(ament_lint_auto REQUIRED)
  ament_lint_auto_find_test_dependencies()
endif()

ament_package()