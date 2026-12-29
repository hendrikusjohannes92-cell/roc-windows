# The tests.  Every pair below runs as two separate
# processes that only share the DDS wire.

add_executable(roc_full_test roc_full_test.cpp)
target_link_libraries(roc_full_test PRIVATE
  rclcpp rclcpp_action rclcpp_lifecycle
  std_msgs example_interfaces lifecycle_msgs rcl_interfaces)

# A domain per test keeps a slow shutdown of one pair out of the next one.
# LOCALHOST keeps the tests off the network of whatever machine runs them.
function(roc_pair_test name domain first second)
  add_test(NAME ${name}
    COMMAND ${CMAKE_COMMAND}
      -DEXE=$<TARGET_FILE:roc_full_test>
      -DFIRST=${first}
      -DSECOND=${second}
      -P ${CMAKE_CURRENT_SOURCE_DIR}/run_pair.cmake)
  set_tests_properties(${name} PROPERTIES
    TIMEOUT 120
    RUN_SERIAL TRUE
    ENVIRONMENT "ROS_DOMAIN_ID=${domain};ROS_AUTOMATIC_DISCOVERY_RANGE=LOCALHOST")
endfunction()

roc_pair_test(dds_topic_string   81 talker         listener)
roc_pair_test(dds_service        82 add_server     add_client)
roc_pair_test(dds_action         83 fib_server     fib_client)
roc_pair_test(dds_parameters     84 param_server   param_client)
roc_pair_test(dds_lifecycle      85 lifecycle_node lifecycle_client)

# What a process gets when nothing about discovery is set in its
# environment.  ctest passes the caller's environment on, so the variables
# that would change the answer are removed first.
set(_clean_env ${CMAKE_COMMAND} -E env
  --unset=ROS_AUTOMATIC_DISCOVERY_RANGE
  --unset=ROS_LOCALHOST_ONLY
  --unset=ROS_STATIC_PEERS
  --unset=CYCLONEDDS_URI)

add_test(NAME default_discovery_range
  COMMAND ${_clean_env}
    $<TARGET_FILE:roc_full_test> range ${ROC_DEFAULT_DISCOVERY_RANGE})
set_tests_properties(default_discovery_range PROPERTIES
  TIMEOUT 60
  RUN_SERIAL TRUE
  ENVIRONMENT "ROS_DOMAIN_ID=87")

# Two programs started with no configuration at all must find each other.
# Only registered for the LOCALHOST default: with another default this test
# would talk on the network of the machine that runs it.
if(ROC_DEFAULT_DISCOVERY_RANGE STREQUAL "LOCALHOST")
  add_test(NAME dds_default_environment
    COMMAND ${_clean_env}
      ${CMAKE_COMMAND}
        -DEXE=$<TARGET_FILE:roc_full_test>
        -DFIRST=talker
        -DSECOND=listener
        -P ${CMAKE_CURRENT_SOURCE_DIR}/run_pair.cmake)
  set_tests_properties(dds_default_environment PROPERTIES
    TIMEOUT 120
    RUN_SERIAL TRUE
    ENVIRONMENT "ROS_DOMAIN_ID=80")
endif()

# The configuration the README gives for graphs that must not depend on the
# network card: every socket on the loopback interface.
add_test(NAME dds_loopback_only
  COMMAND ${CMAKE_COMMAND}
    -DEXE=$<TARGET_FILE:roc_full_test>
    -DFIRST=add_server
    -DSECOND=add_client
    -P ${CMAKE_CURRENT_SOURCE_DIR}/run_pair.cmake)
set_tests_properties(dds_loopback_only PROPERTIES
  TIMEOUT 120
  RUN_SERIAL TRUE
  ENVIRONMENT "ROS_DOMAIN_ID=79;ROS_AUTOMATIC_DISCOVERY_RANGE=LOCALHOST;CYCLONEDDS_URI=<CycloneDDS><Domain><General><Interfaces><NetworkInterface address='127.0.0.1'/></Interfaces></General></Domain></CycloneDDS>")

# The same configuration keeps the DDS ports closed for the network.
add_executable(loopback_ports_test loopback_ports_test.cpp)
target_link_libraries(loopback_ports_test PRIVATE rclcpp)
if(WIN32)
  target_link_libraries(loopback_ports_test PRIVATE ws2_32)
endif()
add_test(NAME dds_loopback_ports COMMAND loopback_ports_test)
set_tests_properties(dds_loopback_ports PROPERTIES
  TIMEOUT 60
  RUN_SERIAL TRUE
  ENVIRONMENT "ROS_DOMAIN_ID=71;ROS_AUTOMATIC_DISCOVERY_RANGE=LOCALHOST;CYCLONEDDS_URI=<CycloneDDS><Domain><General><Interfaces><NetworkInterface address='127.0.0.1'/></Interfaces></General></Domain></CycloneDDS>")

# The roc command line tool: its self test, and echo of a topic another
# program publishes.  echo loads the type support by name at run time.
if(TARGET roc)
  add_test(NAME roc_doctor COMMAND roc doctor -w 0)
  set_tests_properties(roc_doctor PROPERTIES
    TIMEOUT 60
    RUN_SERIAL TRUE
    ENVIRONMENT "ROS_DOMAIN_ID=75;ROS_AUTOMATIC_DISCOVERY_RANGE=LOCALHOST")

  add_test(NAME roc_topic_echo
    COMMAND ${CMAKE_COMMAND}
      -DEXE=$<TARGET_FILE:roc_full_test>
      "-DFIRST=say /roc_tool/chatter hello 15"
      -DEXE2=$<TARGET_FILE:roc>
      "-DSECOND=topic echo /roc_tool/chatter -n 3"
      "-DEXPECT=data: .hello [0-9]+."
      -P ${CMAKE_CURRENT_SOURCE_DIR}/run_pair.cmake)
  set_tests_properties(roc_topic_echo PROPERTIES
    TIMEOUT 120
    RUN_SERIAL TRUE
    ENVIRONMENT "ROS_DOMAIN_ID=74;ROS_AUTOMATIC_DISCOVERY_RANGE=LOCALHOST")
endif()

# "roc osc".  First the OSC codec and the mapping between values and
# message fields on their own, malformed packets included.  Then the bridge
# as a separate process between an OSC application, an OSC program with a
# fixed port and a ROS node, which are all osc_bridge_test.
if(TARGET roc)
  add_executable(osc_unit_test osc_unit_test.cpp
    ${CMAKE_SOURCE_DIR}/src/roc_tool/typesupport.cpp
    ${CMAKE_SOURCE_DIR}/src/roc_tool/fields.cpp)
  target_include_directories(osc_unit_test PRIVATE ${CMAKE_SOURCE_DIR}/src/roc_tool)
  target_link_libraries(osc_unit_test PRIVATE
    rclcpp rcpputils rosidl_typesupport_introspection_cpp
    std_msgs geometry_msgs sensor_msgs rcl_interfaces example_interfaces)

  add_executable(osc_bridge_test osc_bridge_test.cpp)
  target_include_directories(osc_bridge_test PRIVATE ${CMAKE_SOURCE_DIR}/src/roc_tool)
  target_link_libraries(osc_bridge_test PRIVATE
    rclcpp std_msgs geometry_msgs roc_interfaces)
  if(WIN32)
    target_link_libraries(osc_unit_test PRIVATE ws2_32)
    target_link_libraries(osc_bridge_test PRIVATE ws2_32)
  endif()

  add_test(NAME osc_unit COMMAND osc_unit_test)
  set_tests_properties(osc_unit PROPERTIES TIMEOUT 120)

  # Three UDP ports on the loopback interface: the bridge, the program with
  # the fixed port, and where the bridge listens for that program.
  add_test(NAME roc_osc_bridge
    COMMAND ${CMAKE_COMMAND}
      -DEXE=$<TARGET_FILE:roc>
      "-DFIRST=osc --port 47310 --allow-quit --lease 1 --peer /fake=127.0.0.1:47311,47312 --type /osc_test/declared=geometry_msgs/msg/Vector3"
      -DEXE2=$<TARGET_FILE:osc_bridge_test>
      "-DSECOND=47310 47311 47312"
      -P ${CMAKE_CURRENT_SOURCE_DIR}/run_pair.cmake)
  set_tests_properties(roc_osc_bridge PROPERTIES
    TIMEOUT 120
    RUN_SERIAL TRUE
    ENVIRONMENT "ROS_DOMAIN_ID=73;ROS_AUTOMATIC_DISCOVERY_RANGE=LOCALHOST")
endif()

# "roc printer".  First the stream of moves against the simulated printer, in
# simulated time and with a damaged connection.  Then the program as a
# separate process, driven over topics.
if(TARGET roc)
  add_executable(printer_unit_test printer_unit_test.cpp
    ${CMAKE_SOURCE_DIR}/src/roc_tool/printer_sim.cpp
    ${CMAKE_SOURCE_DIR}/src/roc_tool/printer_stream.cpp)
  target_include_directories(printer_unit_test PRIVATE ${CMAKE_SOURCE_DIR}/src/roc_tool)
  add_test(NAME printer_unit COMMAND printer_unit_test)
  set_tests_properties(printer_unit PROPERTIES TIMEOUT 120)

  add_executable(printer_node_test printer_node_test.cpp)
  target_link_libraries(printer_node_test PRIVATE rclcpp std_msgs)
  add_test(NAME roc_printer
    COMMAND ${CMAKE_COMMAND}
      -DEXE=$<TARGET_FILE:roc>
      "-DFIRST=printer --simulate --allow-quit"
      -DEXE2=$<TARGET_FILE:printer_node_test>
      "-DSECOND=run"
      -P ${CMAKE_CURRENT_SOURCE_DIR}/run_pair.cmake)
  set_tests_properties(roc_printer PROPERTIES
    TIMEOUT 120
    RUN_SERIAL TRUE
    ENVIRONMENT "ROS_DOMAIN_ID=72;ROS_AUTOMATIC_DISCOVERY_RANGE=LOCALHOST")
endif()

if(ROC_BUILD_RCLC)
  add_executable(roc_c_test roc_c_test.c)
  target_link_libraries(roc_c_test PRIVATE rclc rcl rcutils std_msgs)
  add_test(NAME dds_c_api COMMAND roc_c_test)
  set_tests_properties(dds_c_api PROPERTIES
    TIMEOUT 60
    RUN_SERIAL TRUE
    ENVIRONMENT "ROS_DOMAIN_ID=86;ROS_AUTOMATIC_DISCOVERY_RANGE=LOCALHOST")
endif()
