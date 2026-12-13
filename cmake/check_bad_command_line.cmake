# SPDX-License-Identifier: MIT

# Runs a program with a bad command line and checks that it refuses it as docs/command-line.md says: exit code 2, and a
# message that matches a pattern. ctest ignores the exit code of a test with a pass expression, so the tests of a bad
# command line run through this script (xsflib_add_range_test):
#
#     cmake -DPROGRAM=<program> -DARGUMENTS=<arguments, separated by ;> -DPATTERN=<regular expression>
#           -P check_bad_command_line.cmake

if (NOT DEFINED PROGRAM OR NOT DEFINED PATTERN)
    message(FATAL_ERROR "check_bad_command_line.cmake requires PROGRAM and PATTERN")
endif()

execute_process(COMMAND ${PROGRAM} ${ARGUMENTS} RESULT_VARIABLE result OUTPUT_VARIABLE out ERROR_VARIABLE err)
if (NOT result EQUAL 2)
    message(FATAL_ERROR "${PROGRAM} gave exit code ${result} for a bad command line, not 2:\n${out}${err}")
endif()

if (NOT err MATCHES "${PATTERN}")
    message(FATAL_ERROR "${PROGRAM} printed no message that matches \"${PATTERN}\" on stderr:\n${out}${err}")
endif()
