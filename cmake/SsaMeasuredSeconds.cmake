# ssa_measured_seconds(<out> <base>...) sets <out> to each base (seconds at speed factor 1) times the speed the test
# runner measured, rounded up. Owner 2026-12-14: a limit comes from the measured speed, never from a larger fixed
# number. scripts/lazy_scripts/test-windows.ps1 passes the speed in SSA_TEST_SPEED_PERCENT (100 = factor 1); without
# it, or with a value that is not a whole number from 100 to 300, the bases apply.
# Included by the file generated from cmake/SsaSlowTestTimeouts.cmake.in and by cmake/RunHermeticGuiSmoke.cmake;
# checked by cmake/CheckMeasuredSeconds.cmake. tests/smoke/MeasuredWait.h is the same rule for the C++ tests.
function(ssa_measured_seconds out)
  set(percent_scale 100)
  set(max_percent 300) # the ceiling of the runner (scripts/lib/host_load.ps1)
  set(percent "$ENV{SSA_TEST_SPEED_PERCENT}")
  if(percent STREQUAL "")
    set(percent ${percent_scale})
  elseif(NOT percent MATCHES "^[0-9]+$" OR percent LESS percent_scale OR percent GREATER max_percent)
    message(WARNING "SSA_TEST_SPEED_PERCENT=${percent} is not a whole number from ${percent_scale} "
                    "to ${max_percent}; the limits that follow the measured speed use their base.")
    set(percent ${percent_scale})
  endif()
  set(limits "")
  foreach(base IN LISTS ARGN)
    # Rounded up, so the limit is never below base x factor.
    math(EXPR limit "(${base} * ${percent} + ${percent_scale} - 1) / ${percent_scale}")
    list(APPEND limits ${limit})
  endforeach()
  set(${out} "${limits}" PARENT_SCOPE)
endfunction()
