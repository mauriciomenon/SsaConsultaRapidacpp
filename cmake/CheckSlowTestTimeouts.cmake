# Run by the test ssa_slow_gui_timeouts_applied (tests/slow_gui_timeouts/CMakeLists.txt): fails unless every slow GUI
# test of SLOW_TESTS exists in BUILD_DIR and has a TIMEOUT above 0. A renamed test, or an include that runs before the
# tests exist, leaves a test with no limit and no message (2026-12-14). ctest test names are unique, so the count of
# the names matched is the count of the names found. Since P194 SLOW_TESTS also brings the tests with a fixed TIMEOUT
# whose own waits follow the measured speed (SSA_MEASURED_WAIT_TESTS).
list(JOIN SLOW_TESTS "|" _names)
execute_process(COMMAND "${CTEST}" --test-dir "${BUILD_DIR}" -R "^(${_names})$" --show-only=json-v1
                OUTPUT_VARIABLE _json RESULT_VARIABLE _result)
if(NOT _result EQUAL 0)
  message(FATAL_ERROR "ctest --show-only=json-v1 failed with ${_result} in ${BUILD_DIR}")
endif()
string(JSON _count LENGTH "${_json}" tests)
list(LENGTH SLOW_TESTS _expected)
if(NOT _count EQUAL _expected)
  message(FATAL_ERROR "found ${_count} of the ${_expected} tests (${SLOW_TESTS}): renamed or removed?")
endif()
set(_without_timeout "")
math(EXPR _last "${_count} - 1")
foreach(_index RANGE ${_last})
  string(JSON _name GET "${_json}" tests ${_index} name)
  string(JSON _properties ERROR_VARIABLE _no_properties GET "${_json}" tests ${_index} properties)
  if(_no_properties OR NOT _properties MATCHES "\"name\" *: *\"TIMEOUT\",[ \n\r\t]*\"value\" *: *[1-9]")
    list(APPEND _without_timeout ${_name})
  endif()
endforeach()
if(_without_timeout)
  message(FATAL_ERROR "tests without a TIMEOUT above 0: ${_without_timeout}")
endif()
message(STATUS "all ${_count} tests have a TIMEOUT above 0")
