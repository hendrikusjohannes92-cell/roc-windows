# Runs two roles of one test executable at the same time and fails if either
# role fails.  Used for every test that has to cross a process boundary.
#
#   cmake -DEXE=<path> -DFIRST=<role> -DSECOND=<role> -P run_pair.cmake
#
# FIRST and SECOND may carry arguments ("say /topic hello 15").  EXE2 names
# another program for the second command.  EXPECT is a regular expression
# the second command's standard output has to match.
#
# The two commands form a pipeline, which is how execute_process() starts
# processes concurrently.  The roles log to stderr only, so nothing is piped.
if(NOT EXE OR NOT FIRST OR NOT SECOND)
  message(FATAL_ERROR "usage: cmake -DEXE=... -DFIRST=... -DSECOND=... -P run_pair.cmake")
endif()

if(NOT EXE2)
  set(EXE2 "${EXE}")
endif()
separate_arguments(first_arguments UNIX_COMMAND "${FIRST}")
separate_arguments(second_arguments UNIX_COMMAND "${SECOND}")

execute_process(
  COMMAND "${EXE}" ${first_arguments}
  COMMAND "${EXE2}" ${second_arguments}
  RESULTS_VARIABLE results
  OUTPUT_VARIABLE output
  TIMEOUT 110)
if(output)
  message("${output}")
endif()

foreach(result ${results})
  if(NOT result STREQUAL "0")
    message(FATAL_ERROR "${FIRST} / ${SECOND} failed: exit codes ${results}")
  endif()
endforeach()
if(EXPECT AND NOT output MATCHES "${EXPECT}")
  message(FATAL_ERROR "${SECOND}: output does not match ${EXPECT}")
endif()
message(STATUS "${FIRST} / ${SECOND}: ok")
