# SPDX-License-Identifier: MIT

# Runs droplet_report_test.applescript with the handlers of the droplet scripts appended, as xsflib_add_droplet appends
# them to a droplet's script. BINARY is a folder for the script, and the folder that the test's outputs name.

set(script ${BINARY}/droplet_report_test.applescript)
file(READ ${CMAKE_CURRENT_LIST_DIR}/droplet_report_test.applescript test)
file(READ ${CMAKE_CURRENT_LIST_DIR}/../../cmake/templates/droplet_handlers.applescript handlers)
file(MAKE_DIRECTORY ${BINARY})
file(WRITE ${script} "${test}\n${handlers}")

execute_process(COMMAND osascript ${script} ${BINARY} RESULT_VARIABLE result OUTPUT_VARIABLE out ERROR_VARIABLE err)
if (NOT result EQUAL 0)
    message(FATAL_ERROR "the droplet report tests failed:\n${err}")
endif()

message(STATUS "${out}")
