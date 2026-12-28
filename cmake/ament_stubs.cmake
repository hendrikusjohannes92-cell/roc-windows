# cmake/ament_stubs.cmake
#
# Provides no-op replacements for every ament_cmake macro / function so that
# ROS2 package CMakeLists.txt files can be included (via add_subdirectory or
# include) without a real ament installation.
#
# Include this file BEFORE any find_package(ament_cmake ...) calls.
# The fake ament_cmake CONFIG package in cmake/fake_packages/ also includes
# this file, so find_package(ament_cmake REQUIRED) becomes a no-op.

# Guard against double-inclusion
if(_ROC_AMENT_STUBS_INCLUDED)
  return()
endif()
set(_ROC_AMENT_STUBS_INCLUDED TRUE)

# ── Core ament_cmake macros ───────────────────────────────────────────────

macro(ament_package)
  # no-op: normally generates install rules and package config files
endmacro()

macro(ament_export_targets)
  # no-op
endmacro()

macro(ament_export_libraries)
  # no-op
endmacro()

macro(ament_export_include_directories)
  # no-op
endmacro()

macro(ament_export_dependencies)
  # no-op
endmacro()

macro(ament_export_interfaces)
  # no-op
endmacro()

macro(ament_export_definitions)
  # no-op
endmacro()

macro(ament_index_register_resource)
  # no-op
endmacro()

# ── ament_target_dependencies ─────────────────────────────────────────────
# ament_target_dependencies(target [PUBLIC|PRIVATE|INTERFACE] pkg1 pkg2 ...)
# In real ament_cmake this links the target against each found package.
# We perform a best-effort link using already-defined CMake targets.
function(ament_target_dependencies target)
  set(_vis PUBLIC)    # default visibility
  set(_pkgs)
  foreach(_arg ${ARGN})
    if(_arg STREQUAL "PUBLIC" OR _arg STREQUAL "PRIVATE" OR _arg STREQUAL "INTERFACE")
      set(_vis ${_arg})
    else()
      list(APPEND _pkgs ${_arg})
    endif()
  endforeach()

  foreach(_pkg ${_pkgs})
    # Try the conventional target name first (pkg::pkg), then plain pkg
    if(TARGET ${_pkg}::${_pkg})
      target_link_libraries(${target} ${_vis} ${_pkg}::${_pkg})
    elseif(TARGET ${_pkg})
      target_link_libraries(${target} ${_vis} ${_pkg})
    endif()

    # Propagate include directories if a find_package set them
    if(DEFINED ${_pkg}_INCLUDE_DIRS)
      target_include_directories(${target} ${_vis} ${${_pkg}_INCLUDE_DIRS})
    endif()
  endforeach()
endfunction()

# ── rosidl_generate_interfaces ────────────────────────────────────────────
# In a real build this triggers code generation for .msg/.srv/.action files.
# Here we skip it; generated headers are produced by tools/generate_interfaces.py.
function(rosidl_generate_interfaces)
  # no-op
endfunction()

macro(rosidl_get_typesupport_target)
  # no-op
endmacro()

# ── ament_lint / ament_cmake_test helpers ─────────────────────────────────
function(ament_lint_auto_find_test_dependencies)
endfunction()
macro(ament_auto_find_test_dependencies)
endmacro()
macro(find_package_ament_cmake_pytest)
endmacro()

# ── Misc ament helpers used in various package CMakeLists ─────────────────
function(ament_cmake_target_dependencies)
  ament_target_dependencies(${ARGN})
endfunction()

macro(ament_add_test)
  # skip tests
endmacro()

macro(ament_add_gtest)
  # skip tests
endmacro()

macro(ament_add_pytest_test)
  # skip tests
endmacro()

macro(ament_generate_version_header)
  # no-op
endmacro()

# Some packages call this to register their package.xml with ament
macro(ament_package_xml)
endmacro()
