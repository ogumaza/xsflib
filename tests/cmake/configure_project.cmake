# SPDX-License-Identifier: MIT

# The configure of a test project in script mode, for project_test.cmake and converter_tests_test.cmake.

# Configures the project in `source` into BINARY with GENERATOR and the optional TOOLSET, PLATFORM, COMPILER and
# MAKE_PROGRAM of the script's arguments. The function empties BINARY first. The arguments after `source` go to the
# configure. Stops the script if the configure fails.
function(xsflib_configure_test_project source)
    set(arguments -S ${source} -B ${BINARY} -G ${GENERATOR} ${ARGN})
    if (TOOLSET)
        list(APPEND arguments -T ${TOOLSET})
    endif()
    if (PLATFORM)
        list(APPEND arguments -A ${PLATFORM})
    endif()
    if (COMPILER)
        list(APPEND arguments -DCMAKE_CXX_COMPILER=${COMPILER})
    endif()
    if (MAKE_PROGRAM)
        list(APPEND arguments -DCMAKE_MAKE_PROGRAM=${MAKE_PROGRAM})
    endif()

    file(REMOVE_RECURSE ${BINARY})
    execute_process(COMMAND ${CMAKE_COMMAND} ${arguments} RESULT_VARIABLE result)
    if (NOT result EQUAL 0)
        message(FATAL_ERROR "the test project's configure failed")
    endif()
endfunction()
