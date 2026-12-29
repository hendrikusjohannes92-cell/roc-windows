# ═══════════════════════════════════════════════════════════════════════════
#  roc_patches.cmake  –  every place where ROC compiles
#  something other than the upstream file.
#
#  A patch here is a text replacement made at configure time on a copy in
#  the build tree.  The fetched checkout is never modified.  Configure stops
#  with an error if upstream no longer contains the text being replaced, so
#  a patch cannot silently stop applying.
#
#  Current list:
#    1. cyclonedds/src/core/ddsi/src/ddsi_udp.c  –  address the unicast
#       transmit socket is bound to on Windows (roc_patch_cyclonedds_udp).
#    2. the same file  –  with the loopback interface as the only one, the
#       receive sockets listen on it alone (roc_patch_cyclonedds_udp).
# ═══════════════════════════════════════════════════════════════════════════

# roc_patched_copy(<out-var> <source> <old-text> <new-text> [<old-text> <new-text>])
# Writes <source> with the single occurrence of each <old-text> replaced to
# <build>/roc_patched/<file name> and returns that path.
function(roc_patched_copy out_var source old new)
  if(NOT EXISTS "${source}")
    message(FATAL_ERROR "[ROC] patch: ${source} does not exist")
  endif()
  file(READ "${source}" _text)
  # By position and not through ARGN: the texts contain semicolons.
  foreach(_i 2 4)
    math(EXPR _j "${_i} + 1")
    if(ARGC GREATER _j)
      set(_old_text "${ARGV${_i}}")
      set(_new_text "${ARGV${_j}}")
      string(FIND "${_text}" "${_old_text}" _first)
      string(FIND "${_text}" "${_old_text}" _last REVERSE)
      if(_first EQUAL -1 OR NOT _first EQUAL _last)
        message(FATAL_ERROR
          "[ROC] patch: expected exactly one occurrence of\n  ${_old_text}\nin ${source}.\n"
          "Upstream changed; update cmake/roc_patches.cmake.")
      endif()
      string(REPLACE "${_old_text}" "${_new_text}" _text "${_text}")
    endif()
  endforeach()

  get_filename_component(_name "${source}" NAME)
  set(_out "${CMAKE_BINARY_DIR}/roc_patched/${_name}")
  set(_current "")
  if(EXISTS "${_out}")
    file(READ "${_out}" _current)
  endif()
  if(NOT _current STREQUAL _text)
    file(WRITE "${_out}" "${_text}")
  endif()
  # Re-run configure when the upstream file changes.
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${source}")
  set(${out_var} "${_out}" PARENT_SCOPE)
endfunction()

# roc_replace_target_source(<target> <path-regex> <replacement>)
# Makes <target> compile <replacement> instead of the one source file that
# matches <path-regex>.
function(roc_replace_target_source target regex replacement)
  get_target_property(_sources ${target} SOURCES)
  set(_kept "")
  set(_removed 0)
  foreach(_source ${_sources})
    if(_source MATCHES "${regex}")
      math(EXPR _removed "${_removed} + 1")
    else()
      list(APPEND _kept "${_source}")
    endif()
  endforeach()
  if(NOT _removed EQUAL 1)
    message(FATAL_ERROR
      "[ROC] patch: expected one source of ${target} to match ${regex}, found ${_removed}")
  endif()
  set_property(TARGET ${target} PROPERTY SOURCES ${_kept} "${replacement}")
endfunction()

# 1. Unicast transmit socket on Windows.
#
# With multicast off, which is what the discovery range LOCALHOST asks for,
# Cyclone DDS binds its transmit socket to the address of the selected
# network interface.  rmw_cyclonedds_cpp then lists "localhost" as the peer
# to announce to.  Linux lets a socket bound to the interface address send
# to 127.0.0.1; Windows does not (ddsi_udp_conn_write to udp/127.0.0.1
# failed with retcode -3), so two processes on one Windows machine never
# discover each other.
#
# The replacement binds that socket to the wildcard address instead, when
# exactly one interface is in use.  Addresses, ports and everything on the
# wire stay as upstream has them, so a stock ROS 2 node on the same machine
# sees the same thing it sees from a Linux build.  Multi-interface
# configurations and the multicast transmit socket (range SUBNET) are not
# touched.
#
# Not when that interface is loopback: 127.0.0.1 can send to 127.0.0.1.
#
# ROC_XMIT_UC_BIND_ANY=ON compiles the same in on other systems, which is
# how the Linux CI job runs this code path.
#
# 2. Receive sockets when only loopback is in use, on every system.
#
# Upstream binds them to the wildcard address whatever <Interfaces> says, so
# a node that was told to use 127.0.0.1 alone still takes packets from the
# network.  Nothing can come from elsewhere on purpose then: the address
# such a node announces is 127.0.0.1.  With loopback as the only interface
# they are bound to its address.  Every other configuration is untouched.
# The multicast receive socket stays as it is; with multicast off, which is
# the default for loopback, it is not opened.
function(roc_patch_cyclonedds_udp cyclonedds_source_dir)
  set(_old [=[    case DDSI_TRAN_QOS_XMIT_UC:
      reuse_addr = false;
      bind_to_any = false;]=])
  set(_new [=[    case DDSI_TRAN_QOS_XMIT_UC:
      reuse_addr = false;
      bind_to_any = false;
#if defined(_WIN32) || defined(ROC_XMIT_UC_BIND_ANY)
      /* ROC: see cmake/roc_patches.cmake, patch 1. */
      bind_to_any = (gv->n_interfaces == 1 && !gv->interfaces[0].loopback);
#endif]=])
  set(_old2 [=[    case DDSI_TRAN_QOS_RECV_UC:
      reuse_addr = false;
      bind_to_any = true;]=])
  set(_new2 [=[    case DDSI_TRAN_QOS_RECV_UC:
      reuse_addr = false;
      /* ROC: see cmake/roc_patches.cmake, patch 2. */
      bind_to_any = !(gv->n_interfaces == 1 && gv->interfaces[0].loopback);]=])
  set(_dir "${cyclonedds_source_dir}/src/core/ddsi/src")
  roc_patched_copy(_out "${_dir}/ddsi_udp.c"
    "${_old}" "${_new}" "${_old2}" "${_new2}")
  # upstream lists it as .../ddsi/src//ddsi_udp.c
  roc_replace_target_source(ddsc "/core/ddsi/src/+ddsi_udp\\.c$" "${_out}")
  # the copy lives in the build tree and includes "ddsi_eth.h" by plain name
  target_include_directories(ddsc PRIVATE "${_dir}")
  if(ROC_XMIT_UC_BIND_ANY)
    set_property(SOURCE "${_out}" TARGET_DIRECTORY ddsc
      APPEND PROPERTY COMPILE_DEFINITIONS ROC_XMIT_UC_BIND_ANY)
  endif()
endfunction()
