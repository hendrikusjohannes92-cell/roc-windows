# cmake/fake_packages/ament_cmake/ament_cmake-config.cmake
#
# Fake ament_cmake CMake config package.
# CMake finds this file when a ROS2 CMakeLists.txt does:
#   find_package(ament_cmake REQUIRED)
#
# We simply load the stubs.  The calling package will see all ament macros
# as no-ops, which is what we want for a pure-CMake Windows DLL build.

get_filename_component(_ROC_STUBS_DIR
  "${CMAKE_CURRENT_LIST_DIR}/../../../cmake"   # → ROC/cmake/
  ABSOLUTE)

include("${_ROC_STUBS_DIR}/ament_stubs.cmake")

set(ament_cmake_FOUND TRUE)
set(ament_cmake_VERSION "9.99.0-roc-stub")
