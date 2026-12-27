cmake_minimum_required(VERSION 3.20)
project(fd_wrapper VERSION 0.1.0)

# Warn hard: unused deps and missing links show up here, not at runtime.
if(CMAKE_COMPILER_IS_GNUCXX OR CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  add_compile_options(-Wall -Wextra -Wpedantic)
endif()

find_package(ament_cmake REQUIRED)
find_package(rcutils REQUIRED)

add_library(fd_wrapper src/fd_wrapper.cpp)
target_include_directories(fd_wrapper PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:include>)
target_link_libraries(fd_wrapper rcutils::rcutils)
target_compile_features(fd_wrapper PUBLIC c_std_17 cxx_std_17)

# Install the public header so downstream packages can #include it.
install(
  DIRECTORY include/
  DESTINATION include
)
install(
  TARGETS fd_wrapper
  EXPORT fd_wrapper
  ARCHIVE DESTINATION lib
  LIBRARY DESTINATION lib
  RUNTIME DESTINATION bin
)

if(BUILD_TESTING)
  find_package(ament_lint_auto REQUIRED)
  ament_lint_auto_find_test_dependencies()

  find_package(ament_cmake_gtest REQUIRED)
  ament_add_gtest(test_fd_wrapper test/test_fd_wrapper.cpp)
  target_link_libraries(test_fd_wrapper fd_wrapper)
endif()

ament_package()