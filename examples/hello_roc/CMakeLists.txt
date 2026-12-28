# A project that uses an installed ROC and nothing else.
#
#   cmake --install <roc build> --prefix <roc>
#   cmake -S examples/hello_roc -B build-hello -DCMAKE_PREFIX_PATH=<roc>
#   cmake --build build-hello
#
# On Windows put <roc>\bin on PATH, or copy the DLLs next to the program.

cmake_minimum_required(VERSION 3.25)
project(hello_roc CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(roc CONFIG REQUIRED)

add_executable(hello_roc hello_roc.cpp)
target_link_libraries(hello_roc PRIVATE ros2::rclcpp ros2::std_msgs)
