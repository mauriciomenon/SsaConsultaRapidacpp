# ctest reads the tests of a directory before its subdirectories, but runs that
# directory's TEST_INCLUDE_FILES before its add_test lines (CTestTestfile.cmake,
# CMake 3.30.5, 2026-12-14). So the include that sets the TIMEOUT of the slow
# GUI tests of the parent directory lives here, where those tests already exist
# when it runs.
list(LENGTH SSA_SLOW_TESTS _ssa_test_count)
list(LENGTH SSA_SLOW_TEST_BASE_SECONDS _ssa_base_count)
if(NOT _ssa_test_count EQUAL _ssa_base_count)
  message(
    FATAL_ERROR
      "SSA_SLOW_TESTS has ${_ssa_test_count} names but "
      "SSA_SLOW_TEST_BASE_SECONDS has ${_ssa_base_count} bases")
endif()
foreach(_ssa_base IN LISTS SSA_SLOW_TEST_BASE_SECONDS)
  if(NOT _ssa_base MATCHES "^[1-9][0-9]*$")
    message(FATAL_ERROR "SSA_SLOW_TEST_BASE_SECONDS has '${_ssa_base}'; "
                        "each base is a whole number of seconds above 0")
  endif()
endforeach()
# The Windows test runner measures the machine speed only when its selection
# holds one of these tests (scripts/lazy_scripts/test-windows.ps1).
list(JOIN SSA_SLOW_TESTS "\n" _ssa_slow_test_lines)
file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/slow_gui_tests.txt
     "${_ssa_slow_test_lines}\n")
# It measures too when the selection holds one of these: a wait inside them
# follows the measured speed, with the TIMEOUT of ctest fixed (P194).
list(JOIN SSA_MEASURED_WAIT_TESTS "\n" _ssa_measured_wait_lines)
file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/measured_wait_tests.txt
     "${_ssa_measured_wait_lines}\n")
configure_file(${PROJECT_SOURCE_DIR}/cmake/SsaSlowTestTimeouts.cmake.in
               SsaSlowTestTimeouts.cmake @ONLY)
set_property(
  DIRECTORY
  APPEND
  PROPERTY TEST_INCLUDE_FILES
           ${CMAKE_CURRENT_BINARY_DIR}/SsaSlowTestTimeouts.cmake)

# Fails when a slow GUI test has no TIMEOUT: renamed, or the include above ran
# before the tests existed (the defect found on 2026-12-14). The tests of
# SSA_MEASURED_WAIT_TESTS go through the same check: a renamed one would leave
# the runner without its measure (P194).
add_test(
  NAME ssa_slow_gui_timeouts_applied
  COMMAND
    ${CMAKE_COMMAND} -DCTEST=${CMAKE_CTEST_COMMAND} -DBUILD_DIR=${CMAKE_BINARY_DIR}
    "-DSLOW_TESTS=${SSA_SLOW_TESTS};${SSA_MEASURED_WAIT_TESTS}" -P
    ${PROJECT_SOURCE_DIR}/cmake/CheckSlowTestTimeouts.cmake)
set_tests_properties(ssa_slow_gui_timeouts_applied PROPERTIES TIMEOUT 60)

# The rule of the limits above and of cmake/RunHermeticGuiSmoke.cmake.
add_test(NAME ssa_measured_seconds_follow_the_speed
         COMMAND ${CMAKE_COMMAND} -P
                 ${PROJECT_SOURCE_DIR}/cmake/CheckMeasuredSeconds.cmake)
set_tests_properties(ssa_measured_seconds_follow_the_speed PROPERTIES TIMEOUT
                                                                      60)
