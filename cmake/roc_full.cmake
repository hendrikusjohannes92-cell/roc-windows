# ═══════════════════════════════════════════════════════════════════════════
#  roc_full.cmake  –  the ROS 2 stack, the roc tool, install and package
#
#    * Cyclone DDS + rmw_cyclonedds_cpp   → the standard DDS/RTPS wire, so
#      ROC nodes discover and talk to any stock ROS 2 Jazzy node.
#    * interfaces/                        → type support produced by the
#      upstream rosidl generators, checked in.
#    * rcl, rcl_action, rcl_lifecycle, rclc, rclcpp, rclcpp_action,
#      rclcpp_lifecycle                   → upstream Jazzy sources, compiled
#      without source filters or type support stubs.
#
#  Included from the top-level CMakeLists.txt after the compile flags, the
#  ament stubs and roc_glob_sources() are set up.
# ═══════════════════════════════════════════════════════════════════════════

message(STATUS "[ROC] ROS 2 Jazzy on Cyclone DDS, generated type support")

find_package(Threads REQUIRED)

set(ROC_VERSION 0.3.1)

# Installed layout:  bin/ (DLLs, programs)  lib/ (import libraries; shared
# objects on Linux)  include/  lib/cmake/roc/.  On Linux the libraries find
# each other through a relative run path.
include(GNUInstallDirs)
if(NOT WIN32)
  set(CMAKE_INSTALL_RPATH "$ORIGIN;$ORIGIN/../${CMAKE_INSTALL_LIBDIR}")
endif()

if(WIN32 AND CMAKE_C_COMPILER_ID STREQUAL "Clang")
  # Cyclone DDS builds its  __pragma(warning(disable: NNNN))  helpers with a
  # token paste that MSVC accepts and clang-cl reports as an error.
  add_compile_options(-Wno-invalid-token-paste)
endif()

# ═══════════════════════════════════════════════════════════════════════════
#  Sources
# ═══════════════════════════════════════════════════════════════════════════

# What a process does when ROS_AUTOMATIC_DISCOVERY_RANGE is not set.
# Upstream Jazzy defaults to SUBNET: every node announces itself on the LAN
# and accepts whatever the LAN publishes.  ROC defaults to LOCALHOST, so a
# node that drives hardware is not reachable from the network until someone
# asks for that with ROS_AUTOMATIC_DISCOVERY_RANGE=SUBNET.  This uses rcl's
# own build option (RCL_DEFAULT_DISCOVERY_RANGE); no source is changed.
set(ROC_DEFAULT_DISCOVERY_RANGE "LOCALHOST" CACHE STRING
  "Discovery range when ROS_AUTOMATIC_DISCOVERY_RANGE is not set")
set_property(CACHE ROC_DEFAULT_DISCOVERY_RANGE PROPERTY STRINGS
  LOCALHOST SUBNET OFF SYSTEM_DEFAULT)
if(NOT ROC_DEFAULT_DISCOVERY_RANGE MATCHES "^(LOCALHOST|SUBNET|OFF|SYSTEM_DEFAULT)$")
  message(FATAL_ERROR
    "ROC_DEFAULT_DISCOVERY_RANGE must be LOCALHOST, SUBNET, OFF or SYSTEM_DEFAULT")
endif()
message(STATUS "[ROC] default discovery range: ${ROC_DEFAULT_DISCOVERY_RANGE}")

# Windows always binds the unicast transmit socket of Cyclone DDS to the
# wildcard address (cmake/roc_patches.cmake).  This does the same on other
# systems, to run that code path where it is not needed.
option(ROC_XMIT_UC_BIND_ANY
  "Bind the unicast transmit socket to the wildcard address on every OS" OFF)
mark_as_advanced(ROC_XMIT_UC_BIND_ANY)

include(${CMAKE_SOURCE_DIR}/cmake/roc_patches.cmake)
set(ROC_CYCLONEDDS_TAG "0.10.5" CACHE STRING
  "Tag of eclipse-cyclonedds/cyclonedds")

# Download a repository without running its CMakeLists.txt.
# FETCHCONTENT_SOURCE_DIR_<NAME> points it at a local checkout instead.
function(roc_fetch name repository)
  FetchContent_GetProperties(${name})
  if(NOT ${name}_POPULATED)
    roc_declare(${name} ${repository})   # cmake/roc_upstream.cmake
    FetchContent_Populate(${name})
  endif()
  set(${name}_SOURCE_DIR ${${name}_SOURCE_DIR} PARENT_SCOPE)
endfunction()

roc_fetch(rclc_src        https://github.com/ros2/rclc.git)
roc_fetch(rcpputils_src   https://github.com/ros2/rcpputils.git)
roc_fetch(ament_index_src https://github.com/ament/ament_index.git)
roc_fetch(rclcpp_src      https://github.com/ros2/rclcpp.git)
roc_fetch(rosidl_typesupport_src
  https://github.com/ros2/rosidl_typesupport.git)
roc_fetch(rosidl_dynamic_typesupport_src
  https://github.com/ros2/rosidl_dynamic_typesupport.git)
roc_fetch(rcl_logging_src https://github.com/ros2/rcl_logging.git)
roc_fetch(rmw_dds_common_src
  https://github.com/ros2/rmw_dds_common.git)
roc_fetch(rmw_cyclonedds_src
  https://github.com/ros2/rmw_cyclonedds.git)
roc_fetch(libstatistics_collector_src
  https://github.com/ros-tooling/libstatistics_collector.git)

# ═══════════════════════════════════════════════════════════════════════════
#  Shim include directory
#
#  A stock build expands three sets of headers from empy templates at build
#  time.  ROC commits the expanded result in include/pregenerated/ (written
#  by tools/gen_*.py):
#     rcutils/logging_macros.h
#     rclcpp/logging.hpp, rclcpp/node_interfaces/*
#     tracetools/*              (tracing compiled out)
# ═══════════════════════════════════════════════════════════════════════════
set(ROC_SHIM_DIR ${CMAKE_BINARY_DIR}/roc_shim/include)
foreach(_dir rcutils rclcpp tracetools)
  file(COPY ${CMAKE_SOURCE_DIR}/include/pregenerated/${_dir}
       DESTINATION ${ROC_SHIM_DIR})
endforeach()

# Shared libraries that are loaded by name at run time must not get a "lib"
# prefix mismatch between platforms, so nothing here changes PREFIX/SUFFIX.

# ═══════════════════════════════════════════════════════════════════════════
#  1.  libyaml
# ═══════════════════════════════════════════════════════════════════════════
set(YAML_VERSION_MAJOR 0)
set(YAML_VERSION_MINOR 2)
set(YAML_VERSION_PATCH 5)
set(YAML_VERSION_STRING "0.2.5")
configure_file(
  ${libyaml_src_SOURCE_DIR}/cmake/config.h.in
  ${CMAKE_BINARY_DIR}/libyaml_cfg/config.h
  @ONLY)

add_library(libyaml SHARED
  ${libyaml_src_SOURCE_DIR}/src/api.c
  ${libyaml_src_SOURCE_DIR}/src/dumper.c
  ${libyaml_src_SOURCE_DIR}/src/emitter.c
  ${libyaml_src_SOURCE_DIR}/src/loader.c
  ${libyaml_src_SOURCE_DIR}/src/parser.c
  ${libyaml_src_SOURCE_DIR}/src/reader.c
  ${libyaml_src_SOURCE_DIR}/src/scanner.c
  ${libyaml_src_SOURCE_DIR}/src/writer.c)
target_include_directories(libyaml
  PUBLIC  $<BUILD_INTERFACE:${libyaml_src_SOURCE_DIR}/include>
  PRIVATE ${CMAKE_BINARY_DIR}/libyaml_cfg)
target_compile_definitions(libyaml
  PRIVATE   YAML_DECLARE_EXPORT HAVE_CONFIG_H
  INTERFACE YAML_DECLARE_IMPORT)
set_target_properties(libyaml PROPERTIES OUTPUT_NAME yaml)

# ═══════════════════════════════════════════════════════════════════════════
#  2.  rcutils, rcpputils, ament_index_cpp
# ═══════════════════════════════════════════════════════════════════════════
roc_glob_sources(_srcs ${rcutils_src_SOURCE_DIR}/src)
add_library(rcutils SHARED ${_srcs})
target_include_directories(rcutils PUBLIC
  $<BUILD_INTERFACE:${rcutils_src_SOURCE_DIR}/include>
  $<BUILD_INTERFACE:${ROC_SHIM_DIR}>)
target_compile_definitions(rcutils PRIVATE
  RCUTILS_BUILDING_DLL
  $<$<NOT:$<PLATFORM_ID:Windows>>:_GNU_SOURCE>)
if(WIN32)
  target_link_libraries(rcutils PRIVATE ws2_32 psapi dbghelp)
else()
  target_link_libraries(rcutils PRIVATE ${CMAKE_DL_LIBS} Threads::Threads)
  # rcutils_load_shared_library() is where libraries get opened by name at
  # run time, and the loader searches the run path of the library that
  # asks.  Point it at its own directory in the build tree as well; the
  # install tree has this through CMAKE_INSTALL_RPATH.
  set_target_properties(rcutils PROPERTIES BUILD_RPATH "\$ORIGIN")
endif()

roc_glob_sources(_srcs ${rcpputils_src_SOURCE_DIR}/src)
add_library(rcpputils SHARED ${_srcs})
target_include_directories(rcpputils PUBLIC
  $<BUILD_INTERFACE:${rcpputils_src_SOURCE_DIR}/include>)
target_compile_definitions(rcpputils PRIVATE RCPPUTILS_BUILDING_LIBRARY)
target_link_libraries(rcpputils PUBLIC rcutils)
if(WIN32)
  # filesystem_helper.cpp uses SHFileOperation from <shellapi.h>, which the
  # project-wide WIN32_LEAN_AND_MEAN removes from <windows.h>.
  target_compile_options(rcpputils PRIVATE -UWIN32_LEAN_AND_MEAN)
  target_link_libraries(rcpputils PRIVATE shell32)
endif()

roc_glob_sources(_srcs ${ament_index_src_SOURCE_DIR}/ament_index_cpp/src)
add_library(ament_index_cpp SHARED ${_srcs})
target_include_directories(ament_index_cpp PUBLIC
  $<BUILD_INTERFACE:${ament_index_src_SOURCE_DIR}/ament_index_cpp/include>)
target_compile_definitions(ament_index_cpp PRIVATE AMENT_INDEX_CPP_BUILDING_DLL)

# ═══════════════════════════════════════════════════════════════════════════
#  3.  rosidl runtime
# ═══════════════════════════════════════════════════════════════════════════
add_library(rosidl_typesupport_interface INTERFACE)
target_include_directories(rosidl_typesupport_interface INTERFACE
  $<BUILD_INTERFACE:${rosidl_src_SOURCE_DIR}/rosidl_typesupport_interface/include>)

roc_glob_sources(_srcs ${rosidl_src_SOURCE_DIR}/rosidl_runtime_c/src)
add_library(rosidl_runtime_c SHARED ${_srcs})
target_include_directories(rosidl_runtime_c PUBLIC
  $<BUILD_INTERFACE:${rosidl_src_SOURCE_DIR}/rosidl_runtime_c/include>)
target_compile_definitions(rosidl_runtime_c PRIVATE
  ROSIDL_RUNTIME_C_BUILDING_DLL ROSIDL_GENERATOR_C_BUILDING_DLL)
target_link_libraries(rosidl_runtime_c PUBLIC
  rcutils rosidl_typesupport_interface)

add_library(rosidl_runtime_cpp INTERFACE)
target_include_directories(rosidl_runtime_cpp INTERFACE
  $<BUILD_INTERFACE:${rosidl_src_SOURCE_DIR}/rosidl_runtime_cpp/include>)
target_link_libraries(rosidl_runtime_cpp INTERFACE rosidl_runtime_c)

add_library(rosidl_typesupport_introspection_c SHARED
  ${rosidl_src_SOURCE_DIR}/rosidl_typesupport_introspection_c/src/identifier.c)
target_include_directories(rosidl_typesupport_introspection_c PUBLIC
  $<BUILD_INTERFACE:${rosidl_src_SOURCE_DIR}/rosidl_typesupport_introspection_c/include>)
target_compile_definitions(rosidl_typesupport_introspection_c PRIVATE
  ROSIDL_TYPESUPPORT_INTROSPECTION_C_BUILDING_DLL)
target_link_libraries(rosidl_typesupport_introspection_c PUBLIC rosidl_runtime_c)

add_library(rosidl_typesupport_introspection_cpp SHARED
  ${rosidl_src_SOURCE_DIR}/rosidl_typesupport_introspection_cpp/src/identifier.cpp)
target_include_directories(rosidl_typesupport_introspection_cpp PUBLIC
  $<BUILD_INTERFACE:${rosidl_src_SOURCE_DIR}/rosidl_typesupport_introspection_cpp/include>)
target_compile_definitions(rosidl_typesupport_introspection_cpp PRIVATE
  ROSIDL_TYPESUPPORT_INTROSPECTION_CPP_BUILDING_DLL)
target_link_libraries(rosidl_typesupport_introspection_cpp PUBLIC
  rosidl_runtime_c rosidl_runtime_cpp rosidl_typesupport_introspection_c)

set(_ts ${rosidl_typesupport_src_SOURCE_DIR}/rosidl_typesupport_c)
add_library(rosidl_typesupport_c SHARED
  ${_ts}/src/identifier.c
  ${_ts}/src/message_type_support_dispatch.cpp
  ${_ts}/src/service_type_support_dispatch.cpp)
target_include_directories(rosidl_typesupport_c PUBLIC
  $<BUILD_INTERFACE:${_ts}/include>)
target_compile_definitions(rosidl_typesupport_c PRIVATE
  ROSIDL_TYPESUPPORT_C_BUILDING_DLL)
target_link_libraries(rosidl_typesupport_c
  PUBLIC  rosidl_runtime_c rosidl_typesupport_interface
  PRIVATE rcpputils rcutils)

set(_ts ${rosidl_typesupport_src_SOURCE_DIR}/rosidl_typesupport_cpp)
add_library(rosidl_typesupport_cpp SHARED
  ${_ts}/src/identifier.cpp
  ${_ts}/src/message_type_support_dispatch.cpp
  ${_ts}/src/service_type_support_dispatch.cpp)
target_include_directories(rosidl_typesupport_cpp PUBLIC
  $<BUILD_INTERFACE:${_ts}/include>)
target_compile_definitions(rosidl_typesupport_cpp PRIVATE
  ROSIDL_TYPESUPPORT_CPP_BUILDING_DLL)
target_link_libraries(rosidl_typesupport_cpp
  PUBLIC  rosidl_runtime_c rosidl_runtime_cpp rosidl_typesupport_interface
  PRIVATE rcpputils rcutils rosidl_typesupport_c)

set(_dyn ${rosidl_dynamic_typesupport_src_SOURCE_DIR})
add_library(rosidl_dynamic_typesupport SHARED
  ${_dyn}/src/api/serialization_support.c
  ${_dyn}/src/api/dynamic_data.c
  ${_dyn}/src/api/dynamic_type.c
  ${_dyn}/src/dynamic_message_type_support_struct.c
  ${_dyn}/src/identifier.c)
target_include_directories(rosidl_dynamic_typesupport
  PUBLIC  $<BUILD_INTERFACE:${_dyn}/include>
  PRIVATE ${_dyn}/src)
target_compile_definitions(rosidl_dynamic_typesupport PRIVATE
  ROSIDL_DYNAMIC_TYPESUPPORT_BUILDING_DLL)
target_link_libraries(rosidl_dynamic_typesupport PUBLIC
  rcutils rosidl_runtime_c)

# ═══════════════════════════════════════════════════════════════════════════
#  4.  Interface packages  (interfaces/, see cmake/roc_interfaces.cmake)
# ═══════════════════════════════════════════════════════════════════════════
include(${CMAKE_SOURCE_DIR}/cmake/roc_interfaces.cmake)

# ═══════════════════════════════════════════════════════════════════════════
#  5.  rmw  (the abstract middleware interface)
# ═══════════════════════════════════════════════════════════════════════════
roc_glob_sources(_srcs ${rmw_src_SOURCE_DIR}/rmw/src)
add_library(rmw SHARED ${_srcs})
target_include_directories(rmw PUBLIC
  $<BUILD_INTERFACE:${rmw_src_SOURCE_DIR}/rmw/include>)
target_compile_definitions(rmw PRIVATE RMW_BUILDING_DLL)
target_link_libraries(rmw PUBLIC
  rcutils rosidl_runtime_c rosidl_dynamic_typesupport)

file(STRINGS ${rmw_src_SOURCE_DIR}/rmw/package.xml _rmw_version_line
  REGEX "<version>[0-9]+\\.[0-9]+\\.[0-9]+</version>" LIMIT_COUNT 1)
string(REGEX MATCH "([0-9]+)\\.([0-9]+)\\.([0-9]+)" _ "${_rmw_version_line}")
set(ROC_RMW_VERSION_MAJOR ${CMAKE_MATCH_1})
set(ROC_RMW_VERSION_MINOR ${CMAKE_MATCH_2})
set(ROC_RMW_VERSION_PATCH ${CMAKE_MATCH_3})

# ═══════════════════════════════════════════════════════════════════════════
#  6.  Cyclone DDS, rmw_dds_common, rmw_cyclonedds_cpp
# ═══════════════════════════════════════════════════════════════════════════
# Cyclone DDS brings a self-contained CMake build, so it is added as is.
# DDS Security needs OpenSSL and is left out; see README "Limits".
set(BUILD_TESTING   OFF CACHE BOOL "" FORCE)
set(BUILD_EXAMPLES  OFF CACHE BOOL "" FORCE)
set(BUILD_DOCS      OFF CACHE BOOL "" FORCE)
set(BUILD_IDLC      OFF CACHE BOOL "" FORCE)
set(BUILD_DDSPERF   OFF CACHE BOOL "" FORCE)
set(ENABLE_SSL      OFF CACHE BOOL "" FORCE)
set(ENABLE_SECURITY OFF CACHE BOOL "" FORCE)
set(ENABLE_SHM      OFF CACHE BOOL "" FORCE)
set(ENABLE_LTO      OFF CACHE BOOL "" FORCE)
FetchContent_Declare(cyclonedds_src
  GIT_REPOSITORY https://github.com/eclipse-cyclonedds/cyclonedds.git
  GIT_TAG        ${ROC_CYCLONEDDS_TAG}
  GIT_SHALLOW    TRUE)
# Cyclone DDS installs its README, LICENSE and NOTICE into the documentation
# directory.  They get one of their own, so nobody takes them for ROC's.
set(_roc_docdir "${CMAKE_INSTALL_DOCDIR}")
set(CMAKE_INSTALL_DOCDIR share/doc/cyclonedds)
FetchContent_MakeAvailable(cyclonedds_src)
set(CMAKE_INSTALL_DOCDIR "${_roc_docdir}")
# ddsi_udp.c is the one upstream file compiled from a patched copy.
roc_patch_cyclonedds_udp(${cyclonedds_src_SOURCE_DIR})
if(WIN32)
  # ddsrt walks the stack with DbgHelp (SymInitialize, StackWalk64, ...).
  # MSVC picks the library up on its own; lld-link needs it named.
  target_link_libraries(ddsc PRIVATE dbghelp)
endif()

set(_ddscommon ${rmw_dds_common_src_SOURCE_DIR}/rmw_dds_common)
add_library(rmw_dds_common_library SHARED
  ${_ddscommon}/src/context.cpp
  ${_ddscommon}/src/gid_utils.cpp
  ${_ddscommon}/src/graph_cache.cpp
  ${_ddscommon}/src/qos.cpp
  ${_ddscommon}/src/security.cpp
  ${_ddscommon}/src/time_utils.cpp)
target_include_directories(rmw_dds_common_library PUBLIC
  $<BUILD_INTERFACE:${_ddscommon}/include>)
target_compile_definitions(rmw_dds_common_library PRIVATE
  RMW_DDS_COMMON_BUILDING_LIBRARY)
target_link_libraries(rmw_dds_common_library
  PUBLIC  rcutils rmw rosidl_runtime_c rosidl_runtime_cpp
          rmw_dds_common__rosidl_generator_cpp
          rmw_dds_common__rosidl_typesupport_cpp
  PRIVATE rcpputils)

set(_cyclone_src ${cyclonedds_src_SOURCE_DIR}/src)
set(_cyclone_bin ${cyclonedds_src_BINARY_DIR}/src)
set(_rmwcyclone ${rmw_cyclonedds_src_SOURCE_DIR}/rmw_cyclonedds_cpp)
add_library(rmw_cyclonedds_cpp SHARED
  ${_rmwcyclone}/src/rmw_get_network_flow_endpoints.cpp
  ${_rmwcyclone}/src/rmw_node.cpp
  ${_rmwcyclone}/src/serdata.cpp
  ${_rmwcyclone}/src/serdes.cpp
  ${_rmwcyclone}/src/u16string.cpp
  ${_rmwcyclone}/src/exception.cpp
  ${_rmwcyclone}/src/demangle.cpp
  ${_rmwcyclone}/src/deserialization_exception.cpp
  ${_rmwcyclone}/src/Serialization.cpp
  ${_rmwcyclone}/src/TypeSupport2.cpp
  ${_rmwcyclone}/src/TypeSupport.cpp)
target_include_directories(rmw_cyclonedds_cpp PRIVATE
  ${_rmwcyclone}/include
  ${ROC_SHIM_DIR}
  # rmw_cyclonedds_cpp uses Cyclone DDS internals (ddsi_sertype.h, ...)
  ${_cyclone_src}/core/ddsi/include
  ${_cyclone_src}/core/ddsc/include
  ${_cyclone_src}/ddsrt/include
  ${_cyclone_bin}/ddsrt/include
  ${_cyclone_bin}/core/include)
target_compile_definitions(rmw_cyclonedds_cpp PRIVATE
  RMW_BUILDING_DLL
  RMW_VERSION_MAJOR=${ROC_RMW_VERSION_MAJOR}
  RMW_VERSION_MINOR=${ROC_RMW_VERSION_MINOR}
  RMW_VERSION_PATCH=${ROC_RMW_VERSION_PATCH})
target_link_libraries(rmw_cyclonedds_cpp
  PUBLIC  rmw
  PRIVATE CycloneDDS::ddsc
          rcutils rcpputils
          rmw_dds_common_library
          rosidl_typesupport_introspection_c
          rosidl_typesupport_introspection_cpp
          rosidl_runtime_c)

# The RMW that rcl links.  Kept in one variable so tests can name it.
set(ROC_RMW_TARGET rmw_cyclonedds_cpp)

# ═══════════════════════════════════════════════════════════════════════════
#  7.  rcl_logging, rcl_yaml_param_parser, rcl, rcl_action, rcl_lifecycle
# ═══════════════════════════════════════════════════════════════════════════
set(_log ${rcl_logging_src_SOURCE_DIR})
add_library(rcl_logging_interface SHARED
  ${_log}/rcl_logging_interface/src/logging_dir.c)
target_include_directories(rcl_logging_interface PUBLIC
  $<BUILD_INTERFACE:${_log}/rcl_logging_interface/include>)
target_compile_definitions(rcl_logging_interface PRIVATE
  RCL_LOGGING_INTERFACE_BUILDING_DLL)
target_link_libraries(rcl_logging_interface PUBLIC rcutils)

# Console and /rosout logging work.  Log files need rcl_logging_spdlog,
# which is not built; see README "Limits".
add_library(rcl_logging_noop SHARED
  ${_log}/rcl_logging_noop/src/rcl_logging_noop/rcl_logging_noop.cpp)
target_compile_definitions(rcl_logging_noop PRIVATE
  RCL_LOGGING_INTERFACE_BUILDING_DLL)
target_link_libraries(rcl_logging_noop PUBLIC rcl_logging_interface rcutils)

set(_rclyaml ${rcl_src_SOURCE_DIR}/rcl_yaml_param_parser)
roc_glob_sources(_srcs ${_rclyaml}/src)
add_library(rcl_yaml_param_parser SHARED ${_srcs})
target_include_directories(rcl_yaml_param_parser PUBLIC
  $<BUILD_INTERFACE:${_rclyaml}/include>)
target_compile_definitions(rcl_yaml_param_parser PRIVATE
  RCL_YAML_PARAM_PARSER_BUILDING_DLL)
target_link_libraries(rcl_yaml_param_parser PUBLIC rcutils libyaml rmw)

set(_rcl ${rcl_src_SOURCE_DIR}/rcl)
roc_glob_sources(_srcs ${_rcl}/src/rcl)
add_library(rcl SHARED ${_srcs})
target_include_directories(rcl
  PUBLIC  $<BUILD_INTERFACE:${_rcl}/include>
          $<BUILD_INTERFACE:${ROC_SHIM_DIR}>
  PRIVATE ${_rcl}/src)
target_compile_definitions(rcl PRIVATE
  RCL_BUILDING_DLL
  ROS_PACKAGE_NAME="rcl"
  RCL_DEFAULT_DISCOVERY_RANGE=${ROC_DEFAULT_DISCOVERY_RANGE})
target_link_libraries(rcl
  PUBLIC  rcutils rmw rosidl_runtime_c
          rcl_yaml_param_parser
          rcl_logging_interface
          rosidl_dynamic_typesupport
          rcl_interfaces
          service_msgs
          type_description_interfaces
          # ROC links the RMW directly instead of going through
          # rmw_implementation's run-time lookup.
          ${ROC_RMW_TARGET}
  PRIVATE rcl_logging_noop)
if(WIN32)
  target_link_libraries(rcl PRIVATE ws2_32)
endif()

set(_rclaction ${rcl_src_SOURCE_DIR}/rcl_action)
roc_glob_sources(_srcs ${_rclaction}/src)
add_library(rcl_action SHARED ${_srcs})
target_include_directories(rcl_action PUBLIC
  $<BUILD_INTERFACE:${_rclaction}/include>)
target_compile_definitions(rcl_action PRIVATE
  RCL_ACTION_BUILDING_DLL
  ROS_PACKAGE_NAME="rcl_action")
target_link_libraries(rcl_action PUBLIC
  rcl rcutils rmw rosidl_runtime_c action_msgs unique_identifier_msgs)

set(_rcllifecycle ${rcl_src_SOURCE_DIR}/rcl_lifecycle)
add_library(rcl_lifecycle SHARED
  ${_rcllifecycle}/src/com_interface.c
  ${_rcllifecycle}/src/default_state_machine.c
  ${_rcllifecycle}/src/rcl_lifecycle.c
  ${_rcllifecycle}/src/transition_map.c)
target_include_directories(rcl_lifecycle PUBLIC
  $<BUILD_INTERFACE:${_rcllifecycle}/include>)
target_compile_definitions(rcl_lifecycle PRIVATE
  RCL_LIFECYCLE_BUILDING_DLL
  ROS_PACKAGE_NAME="rcl_lifecycle")
target_link_libraries(rcl_lifecycle PUBLIC
  rcl rcutils rmw rosidl_runtime_c lifecycle_msgs)

# ═══════════════════════════════════════════════════════════════════════════
#  8.  rclc  (C executor)
# ═══════════════════════════════════════════════════════════════════════════
if(ROC_BUILD_RCLC)
  roc_glob_sources(_srcs ${rclc_src_SOURCE_DIR}/rclc/src)
  # Jazzy rcl already provides rcl_wait_set_is_valid.
  list(FILTER _srcs EXCLUDE REGEX ".*rcl_wait_set_is_valid_backport\\.c$")
  add_library(rclc SHARED ${_srcs})
  target_include_directories(rclc
    PUBLIC  $<BUILD_INTERFACE:${rclc_src_SOURCE_DIR}/rclc/include>
    PRIVATE ${rclc_src_SOURCE_DIR}/rclc/src)
  target_compile_definitions(rclc PRIVATE
    RCLC_BUILDING_DLL
    ROS_PACKAGE_NAME="rclc")
  target_link_libraries(rclc PUBLIC rcl rcl_action rcutils)
endif()

# ═══════════════════════════════════════════════════════════════════════════
#  9.  libstatistics_collector, rclcpp, rclcpp_action, rclcpp_lifecycle
# ═══════════════════════════════════════════════════════════════════════════
if(ROC_BUILD_RCLCPP)
  set(_stats ${libstatistics_collector_src_SOURCE_DIR})
  add_library(libstatistics_collector SHARED
    ${_stats}/src/libstatistics_collector/collector/collector.cpp
    ${_stats}/src/libstatistics_collector/collector/generate_statistics_message.cpp
    ${_stats}/src/libstatistics_collector/moving_average_statistics/moving_average.cpp
    ${_stats}/src/libstatistics_collector/moving_average_statistics/types.cpp)
  set_target_properties(libstatistics_collector PROPERTIES
    OUTPUT_NAME statistics_collector)
  target_include_directories(libstatistics_collector PUBLIC
    $<BUILD_INTERFACE:${_stats}/include>)
  target_compile_definitions(libstatistics_collector PRIVATE
    LIBSTATISTICS_COLLECTOR_BUILDING_LIBRARY)
  target_link_libraries(libstatistics_collector PUBLIC
    rcl rcpputils builtin_interfaces statistics_msgs)

  roc_glob_sources(_srcs ${rclcpp_src_SOURCE_DIR}/rclcpp/src)
  add_library(rclcpp SHARED ${_srcs})
  target_include_directories(rclcpp PUBLIC
    $<BUILD_INTERFACE:${rclcpp_src_SOURCE_DIR}/rclcpp/include>
    $<BUILD_INTERFACE:${ROC_SHIM_DIR}>)
  target_compile_definitions(rclcpp PRIVATE
    RCLCPP_BUILDING_LIBRARY)
  target_link_libraries(rclcpp PUBLIC
    rcl rcl_yaml_param_parser rcutils rcpputils rmw
    rosidl_runtime_c rosidl_runtime_cpp
    rosidl_typesupport_c rosidl_typesupport_cpp
    rosidl_typesupport_introspection_c rosidl_typesupport_introspection_cpp
    rosidl_dynamic_typesupport
    libstatistics_collector
    ament_index_cpp
    builtin_interfaces rcl_interfaces rosgraph_msgs statistics_msgs
    service_msgs type_description_interfaces
    Threads::Threads)
  if(WIN32)
    target_link_libraries(rclcpp PRIVATE ws2_32)
  endif()

  roc_glob_sources(_srcs ${rclcpp_src_SOURCE_DIR}/rclcpp_action/src)
  add_library(rclcpp_action SHARED ${_srcs})
  target_include_directories(rclcpp_action PUBLIC
    $<BUILD_INTERFACE:${rclcpp_src_SOURCE_DIR}/rclcpp_action/include>)
  target_compile_definitions(rclcpp_action PRIVATE
    RCLCPP_ACTION_BUILDING_LIBRARY)
  target_link_libraries(rclcpp_action PUBLIC
    rclcpp rcl rcl_action rcutils rcpputils rosidl_runtime_c
    action_msgs unique_identifier_msgs)

  roc_glob_sources(_srcs ${rclcpp_src_SOURCE_DIR}/rclcpp_lifecycle/src)
  add_library(rclcpp_lifecycle SHARED ${_srcs})
  target_include_directories(rclcpp_lifecycle PUBLIC
    $<BUILD_INTERFACE:${rclcpp_src_SOURCE_DIR}/rclcpp_lifecycle/include>)
  target_compile_definitions(rclcpp_lifecycle PRIVATE
    RCLCPP_LIFECYCLE_BUILDING_DLL)
  target_link_libraries(rclcpp_lifecycle PUBLIC
    rclcpp rcl rcl_lifecycle rcutils rcpputils rosidl_runtime_c
    lifecycle_msgs rcl_interfaces)
  if(WIN32 AND CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
    # transition.hpp declares  RCLCPP_LIFECYCLE_PUBLIC Transition() = delete;
    # MSVC accepts dllexport on a deleted function, clang-cl does not.
    # Take the export macros out of the headers and export every symbol of
    # this one library instead.
    set_target_properties(rclcpp_lifecycle PROPERTIES
      WINDOWS_EXPORT_ALL_SYMBOLS ON)
    target_compile_definitions(rclcpp_lifecycle PUBLIC
      RCLCPP_LIFECYCLE__VISIBILITY_CONTROL_H_
      "RCLCPP_LIFECYCLE_EXPORT="
      "RCLCPP_LIFECYCLE_IMPORT="
      "RCLCPP_LIFECYCLE_PUBLIC="
      "RCLCPP_LIFECYCLE_PUBLIC_TYPE="
      "RCLCPP_LIFECYCLE_LOCAL=")
  endif()
endif()

# ═══════════════════════════════════════════════════════════════════════════
#  roc: the command line tool (doctor, node/topic/service list, echo, pub)
# ═══════════════════════════════════════════════════════════════════════════
if(ROC_BUILD_RCLCPP)
  add_executable(roc
    ${CMAKE_SOURCE_DIR}/src/roc_tool/roc.cpp
    ${CMAKE_SOURCE_DIR}/src/roc_tool/typesupport.cpp
    ${CMAKE_SOURCE_DIR}/src/roc_tool/fields.cpp
    ${CMAKE_SOURCE_DIR}/src/roc_tool/osc_bridge.cpp
    ${CMAKE_SOURCE_DIR}/src/roc_tool/printer_node.cpp
    ${CMAKE_SOURCE_DIR}/src/roc_tool/printer_sim.cpp
    ${CMAKE_SOURCE_DIR}/src/roc_tool/printer_stream.cpp)
  target_compile_definitions(roc PRIVATE ROC_VERSION="${ROC_VERSION}")
  target_link_libraries(roc PRIVATE
    rclcpp rcpputils std_msgs roc_interfaces rosidl_typesupport_introspection_cpp)
  if(WIN32)
    target_link_libraries(roc PRIVATE ws2_32)   # roc osc: UDP sockets
  endif()
endif()

option(ROC_BUILD_TESTS "Build the tests" ON)

# ═══════════════════════════════════════════════════════════════════════════
#  10. Install and package
#
#  cmake --install build --prefix <dir>   gives a self-contained tree that a
#  separate project uses with:
#
#      find_package(roc CONFIG REQUIRED)
#      target_link_libraries(my_node PRIVATE ros2::rclcpp ros2::std_msgs)
#
#  cpack (ZIP) packs the same tree.  examples/hello_roc is such a project.
# ═══════════════════════════════════════════════════════════════════════════
include(CMakePackageConfigHelpers)

set(_roc_targets
  libyaml rcutils rcpputils ament_index_cpp
  rosidl_typesupport_interface rosidl_runtime_c rosidl_runtime_cpp
  rosidl_typesupport_introspection_c rosidl_typesupport_introspection_cpp
  rosidl_typesupport_c rosidl_typesupport_cpp rosidl_dynamic_typesupport
  rmw rmw_dds_common_library rmw_cyclonedds_cpp
  rcl_logging_interface rcl_logging_noop rcl_yaml_param_parser
  rcl rcl_action rcl_lifecycle)
if(ROC_BUILD_RCLC)
  list(APPEND _roc_targets rclc)
endif()
if(ROC_BUILD_RCLCPP)
  list(APPEND _roc_targets
    libstatistics_collector rclcpp rclcpp_action rclcpp_lifecycle)
endif()
get_property(_roc_interface_targets GLOBAL PROPERTY ROC_INTERFACE_TARGETS)
list(APPEND _roc_targets ${_roc_interface_targets})

foreach(_target ${_roc_targets})
  target_include_directories(${_target} INTERFACE
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
endforeach()

install(TARGETS ${_roc_targets}
  EXPORT  rocTargets
  RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
  LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
  ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})
install(EXPORT rocTargets
  NAMESPACE ros2::
  DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/roc)

# Licences.  ROC's own at the top of the tree, and under licenses/ the
# licence and notice files of every upstream source that is compiled into
# the libraries, next to the texts the repository keeps for generated code.
install(FILES
  ${CMAKE_SOURCE_DIR}/LICENSE
  ${CMAKE_SOURCE_DIR}/THIRD-PARTY.md
  ${CMAKE_SOURCE_DIR}/README.md
  DESTINATION .)
install(DIRECTORY ${CMAKE_SOURCE_DIR}/licenses/ DESTINATION licenses)
set(_roc_licensed
  libyaml_src rcutils_src rcpputils_src ament_index_src rosidl_src
  rosidl_typesupport_src rosidl_dynamic_typesupport_src rmw_src
  rmw_dds_common_src rmw_cyclonedds_src cyclonedds_src rcl_logging_src
  rcl_src)
if(ROC_BUILD_RCLC)
  list(APPEND _roc_licensed rclc_src)
endif()
if(ROC_BUILD_RCLCPP)
  list(APPEND _roc_licensed libstatistics_collector_src rclcpp_src)
endif()
foreach(_source ${_roc_licensed})
  file(GLOB _notices LIST_DIRECTORIES FALSE
    "${${_source}_SOURCE_DIR}/LICENSE*" "${${_source}_SOURCE_DIR}/License*"
    "${${_source}_SOURCE_DIR}/NOTICE*" "${${_source}_SOURCE_DIR}/COPYING*")
  if(NOT _notices)
    message(FATAL_ERROR "[ROC] no licence file found in ${${_source}_SOURCE_DIR}")
  endif()
  string(REGEX REPLACE "_src$" "" _name "${_source}")
  install(FILES ${_notices} DESTINATION licenses/${_name})
endforeach()

if(TARGET roc)
  install(TARGETS roc RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})

  # How to connect other programs, and the adapters themselves when they
  # were built into <build>/connections (CI does that before it packs).
  install(FILES ${CMAKE_SOURCE_DIR}/connections/README.md DESTINATION connections)
  # The Unreal Engine plugin goes out as source: Unreal compiles it.
  install(DIRECTORY ${CMAKE_SOURCE_DIR}/connections/unreal/RocUnreal
    DESTINATION connections/unreal)
  install(DIRECTORY ${CMAKE_BINARY_DIR}/connections/ DESTINATION connections OPTIONAL)
endif()

# Headers.  Every package keeps its own top-level directory, so they merge
# into one include/ without collisions.
set(_roc_include_dirs
  ${libyaml_src_SOURCE_DIR}/include
  ${rcutils_src_SOURCE_DIR}/include
  ${rcpputils_src_SOURCE_DIR}/include
  ${ament_index_src_SOURCE_DIR}/ament_index_cpp/include
  ${rosidl_src_SOURCE_DIR}/rosidl_typesupport_interface/include
  ${rosidl_src_SOURCE_DIR}/rosidl_runtime_c/include
  ${rosidl_src_SOURCE_DIR}/rosidl_runtime_cpp/include
  ${rosidl_src_SOURCE_DIR}/rosidl_typesupport_introspection_c/include
  ${rosidl_src_SOURCE_DIR}/rosidl_typesupport_introspection_cpp/include
  ${rosidl_typesupport_src_SOURCE_DIR}/rosidl_typesupport_c/include
  ${rosidl_typesupport_src_SOURCE_DIR}/rosidl_typesupport_cpp/include
  ${rosidl_dynamic_typesupport_src_SOURCE_DIR}/include
  ${rmw_src_SOURCE_DIR}/rmw/include
  ${rmw_dds_common_src_SOURCE_DIR}/rmw_dds_common/include
  ${rcl_logging_src_SOURCE_DIR}/rcl_logging_interface/include
  ${rcl_src_SOURCE_DIR}/rcl_yaml_param_parser/include
  ${rcl_src_SOURCE_DIR}/rcl/include
  ${rcl_src_SOURCE_DIR}/rcl_action/include
  ${rcl_src_SOURCE_DIR}/rcl_lifecycle/include
  ${ROC_SHIM_DIR}
  ${ROC_INTERFACES_DIR}/rosidl_generator_c
  ${ROC_INTERFACES_DIR}/rosidl_generator_cpp
  ${ROC_INTERFACES_DIR}/rosidl_typesupport_introspection_c
  ${ROC_INTERFACES_DIR}/rosidl_typesupport_introspection_cpp)
if(ROC_BUILD_RCLC)
  list(APPEND _roc_include_dirs ${rclc_src_SOURCE_DIR}/rclc/include)
endif()
if(ROC_BUILD_RCLCPP)
  list(APPEND _roc_include_dirs
    ${libstatistics_collector_src_SOURCE_DIR}/include
    ${rclcpp_src_SOURCE_DIR}/rclcpp/include
    ${rclcpp_src_SOURCE_DIR}/rclcpp_action/include
    ${rclcpp_src_SOURCE_DIR}/rclcpp_lifecycle/include)
endif()
foreach(_dir ${_roc_include_dirs})
  install(DIRECTORY ${_dir}/
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
    FILES_MATCHING PATTERN "*.h" PATTERN "*.hpp")
endforeach()

configure_package_config_file(
  ${CMAKE_SOURCE_DIR}/cmake/roc-config.cmake.in
  ${CMAKE_BINARY_DIR}/roc-config.cmake
  INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/roc)
write_basic_package_version_file(
  ${CMAKE_BINARY_DIR}/roc-config-version.cmake
  VERSION ${ROC_VERSION}
  COMPATIBILITY SameMinorVersion)
install(FILES
  ${CMAKE_BINARY_DIR}/roc-config.cmake
  ${CMAKE_BINARY_DIR}/roc-config-version.cmake
  DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/roc)

set(CPACK_PACKAGE_NAME "roc")
set(CPACK_PACKAGE_VERSION ${ROC_VERSION})
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "ROC: ROS 2 Jazzy as plain DLLs, on Cyclone DDS")
set(CPACK_GENERATOR "ZIP")
set(CPACK_INCLUDE_TOPLEVEL_DIRECTORY ON)
set(CPACK_PACKAGE_FILE_NAME
  "roc-${ROC_VERSION}-${CMAKE_SYSTEM_NAME}-${CMAKE_SYSTEM_PROCESSOR}")
include(CPack)

# ═══════════════════════════════════════════════════════════════════════════
#  11. Tests
# ═══════════════════════════════════════════════════════════════════════════
if(ROC_BUILD_TESTS AND EXISTS ${CMAKE_SOURCE_DIR}/test/full/CMakeLists.txt)
  enable_testing()
  add_subdirectory(${CMAKE_SOURCE_DIR}/test/full ${CMAKE_BINARY_DIR}/test_full)
endif()
