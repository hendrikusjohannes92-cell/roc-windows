cmake_minimum_required(VERSION 3.25)
project(roc C CXX)

# ROC: the ROS 2 Jazzy client stack on Cyclone DDS as a folder of shared
# libraries, the roc tool, and their tests.  This file sets what every target
# shares and fetches the upstream sources.  The targets themselves are in
# cmake/roc_full.cmake.

option(BUILD_SHARED_LIBS  "Build as Windows DLLs"  ON)
option(ROC_BUILD_RCLC    "Build rclc"              ON)
option(ROC_BUILD_RCLCPP  "Build rclcpp"            ON)

set(CMAKE_C_STANDARD            11)
set(CMAKE_CXX_STANDARD          17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
# Symbols are exported through the visibility headers of each package.
set(CMAKE_WINDOWS_EXPORT_ALL_SYMBOLS OFF)

# All DLLs / import libs land in the same tree so they find each other at runtime
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)

# ═══════════════════════════════════════════════════════════════════════════
#  Windows / clang-cl compile flags
# ═══════════════════════════════════════════════════════════════════════════
if(WIN32)
  add_compile_definitions(
    _WIN32_WINNT=0x0A00      # Windows 10+
    WIN32_LEAN_AND_MEAN
    NOMINMAX
    _CRT_SECURE_NO_WARNINGS
    _CRT_NONSTDC_NO_DEPRECATE
  )
  if(CMAKE_C_COMPILER_ID STREQUAL "Clang")
    # clang-cl: use standard MSVC visibility (dllexport/dllimport)
    # Fix _Check_return_ SAL annotation not available without sal.h
    add_compile_definitions("_Check_return_=")
    add_compile_options(
      -Wno-deprecated-declarations
      -Wno-ignored-attributes
      -Wno-macro-redefined
      -Wno-unused-parameter
    )
  endif()
endif()

# ═══════════════════════════════════════════════════════════════════════════
#  Ament stubs  – redirect find_package(ament_cmake) to our no-op file
# ═══════════════════════════════════════════════════════════════════════════
include(cmake/ament_stubs.cmake)
# Let CMake find our fake ament_cmake package before searching the system
list(PREPEND CMAKE_PREFIX_PATH ${CMAKE_SOURCE_DIR}/cmake/fake_packages)

# ═══════════════════════════════════════════════════════════════════════════
#  FetchContent – download sources; we build them ourselves (no ament)
# ═══════════════════════════════════════════════════════════════════════════
include(FetchContent)
set(FETCHCONTENT_QUIET OFF)
set(FETCHCONTENT_UPDATES_DISCONNECTED ON)   # avoid re-fetching on re-configure
include(cmake/roc_upstream.cmake)

FetchContent_Declare(libyaml_src
  GIT_REPOSITORY https://github.com/yaml/libyaml.git
  GIT_TAG        0.2.5
  GIT_SHALLOW    TRUE)

roc_declare(rcutils_src https://github.com/ros2/rcutils.git)

roc_declare(rmw_src https://github.com/ros2/rmw.git)

roc_declare(rosidl_src https://github.com/ros2/rosidl.git)

roc_declare(rcl_src https://github.com/ros2/rcl.git)

if(ROC_BUILD_RCLC)
  roc_declare(rclc_src https://github.com/ros2/rclc.git)
endif()

if(ROC_BUILD_RCLCPP)
  roc_declare(rcpputils_src https://github.com/ros2/rcpputils.git)

  roc_declare(ament_index_src https://github.com/ament/ament_index.git)

  roc_declare(rclcpp_src https://github.com/ros2/rclcpp.git)
endif()

# Populate without executing upstream CMakeLists.txt files
set(_roc_pkgs libyaml_src rcutils_src rmw_src rosidl_src rcl_src)
if(ROC_BUILD_RCLC)
  list(APPEND _roc_pkgs rclc_src)
endif()
if(ROC_BUILD_RCLCPP)
  list(APPEND _roc_pkgs rcpputils_src ament_index_src rclcpp_src)
endif()

foreach(_pkg ${_roc_pkgs})
  FetchContent_GetProperties(${_pkg})
  if(NOT ${_pkg}_POPULATED)
    FetchContent_Populate(${_pkg})
  endif()
endforeach()

# ═══════════════════════════════════════════════════════════════════════════
#  Helper: collect sources from a directory, strip tests & wrong-platform files
# ═══════════════════════════════════════════════════════════════════════════
function(roc_glob_sources OUT_VAR SRC_DIR)
  file(GLOB_RECURSE _srcs
    "${SRC_DIR}/*.c"
    "${SRC_DIR}/*.cpp")
  list(FILTER _srcs EXCLUDE REGEX ".*(tests?|benchmarks?|examples?)/.*")
  if(WIN32)
    list(FILTER _srcs EXCLUDE REGEX ".*_unix\\.(c|cpp)$")
    list(FILTER _srcs EXCLUDE REGEX ".*/posix/.*")
    list(FILTER _srcs EXCLUDE REGEX ".*/linux/.*")
  else()
    list(FILTER _srcs EXCLUDE REGEX ".*_win\\.(c|cpp)$")
    list(FILTER _srcs EXCLUDE REGEX ".*_win32\\.(c|cpp)$")
    list(FILTER _srcs EXCLUDE REGEX ".*/windows/.*")
  endif()
  set(${OUT_VAR} ${_srcs} PARENT_SCOPE)
endfunction()

# ═══════════════════════════════════════════════════════════════════════════
#  The stack, the roc tool, tests, install and package
# ═══════════════════════════════════════════════════════════════════════════
include(${CMAKE_SOURCE_DIR}/cmake/roc_full.cmake)
