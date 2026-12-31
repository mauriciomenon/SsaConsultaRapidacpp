# Runs one part of a QtTest program, so ctest can run the parts of a long one at the same time:
#   cmake -DPROGRAM=<file> -DPART=<1 to PARTS> -DPARTS=<count> -P RunQtTestPart.cmake
# The program itself lists its functions (-functions) and each one goes to a part in turn, so a new function always
# runs, in exactly one part. Used by ssa_add_qttest_parts (CMakeLists.txt).
execute_process(COMMAND "${PROGRAM}" -functions OUTPUT_VARIABLE listing RESULT_VARIABLE result)
if(NOT result EQUAL 0)
  message(FATAL_ERROR "${PROGRAM} -functions ended with ${result}")
endif()
string(REGEX MATCHALL "[A-Za-z0-9_]+\\(\\)" names "${listing}")
list(LENGTH names count)
# Without a function name QtTest runs the whole program: a part must never be empty.
if(count LESS PARTS)
  message(FATAL_ERROR "${PROGRAM} lists ${count} functions, fewer than its ${PARTS} parts")
endif()
math(EXPR first "${PART} - 1")
math(EXPR last "${count} - 1")
set(functions "")
foreach(index RANGE ${first} ${last} ${PARTS})
  list(GET names ${index} name)
  string(REPLACE "()" "" name "${name}")
  list(APPEND functions ${name})
endforeach()
list(LENGTH functions selected)
message(STATUS "part ${PART} of ${PARTS}: ${selected} of ${count} functions")
execute_process(COMMAND "${PROGRAM}" ${functions} RESULT_VARIABLE result)
if(NOT result EQUAL 0)
  message(FATAL_ERROR "part ${PART} of ${PROGRAM} ended with ${result}")
endif()
