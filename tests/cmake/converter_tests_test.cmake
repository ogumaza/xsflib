# SPDX-License-Identifier: MIT

# Checks the tests that the converters' test functions in cmake/XsflibApps.cmake register, in script mode:
#
#     cmake -DBINARY=<folder> -DGENERATOR=<generator> [-DTOOLSET=<toolset>] [-DPLATFORM=<platform>]
#           [-DCOMPILER=<C++ compiler>] [-DMAKE_PROGRAM=<program>] [-DCONFIG=<config>] -P converter_tests_test.cmake
#
# The script configures the project in converters/, makes an empty file for each of its programs and lists the names
# and commands of its tests with `ctest --show-only=json-v1`. The pass and fail expressions and the fixtures of each
# test come from the project. The project reads them as the functions set them. With the sources of the test programs
# and the descriptions of the archive variables, they must equal converter_tests_expected.txt, whatever its line ends.
# Paths start with <bin> for the binary folder, <src> for this folder, <xsflib> for the root of xsflib and <cmake> for
# the CMake program. The configuration's folder and the ".exe" of a program are left out. A carriage return or a line
# feed in an expression is written as \r or \n.

if (NOT CONFIG)
    set(CONFIG Release)
endif()

include(${CMAKE_CURRENT_LIST_DIR}/configure_project.cmake)
xsflib_configure_test_project(${CMAKE_CURRENT_LIST_DIR}/converters -DCMAKE_BUILD_TYPE=${CONFIG}
                              -DXYZ2MIDI_TEST_ARCHIVE=${CMAKE_CURRENT_LIST_FILE}
                              -DDEF2MIDI_TEST_ARCHIVE=${CMAKE_CURRENT_LIST_FILE})

file(STRINGS ${BINARY}/programs-${CONFIG}.txt programs)
foreach (program IN LISTS programs)
    cmake_path(GET program PARENT_PATH folder)
    file(MAKE_DIRECTORY ${folder})
    file(TOUCH ${program})
endforeach()

execute_process(COMMAND ${CMAKE_CTEST_COMMAND} --test-dir ${BINARY} -C ${CONFIG} --show-only=json-v1
                OUTPUT_VARIABLE json RESULT_VARIABLE result)
if (NOT result EQUAL 0)
    message(FATAL_ERROR "ctest couldn't list the test project's tests")
endif()

# A path or a command line with the folders replaced by <bin>, <src> and <xsflib>, and the CMake program by <cmake>.
cmake_path(SET xsflib_cmake NORMALIZE "${CMAKE_CURRENT_LIST_DIR}/../../cmake")
function(xsflib_test_normal text out)
    string(REPLACE "${BINARY}/${CONFIG}/" "${BINARY}/" text "${text}")
    string(REPLACE "${BINARY}" "<bin>" text "${text}")
    string(REPLACE "${CMAKE_COMMAND}" "<cmake>" text "${text}")
    string(REPLACE "${xsflib_cmake}" "<xsflib>/cmake" text "${text}")
    string(REPLACE "${CMAKE_CURRENT_FUNCTION_LIST_DIR}" "<src>" text "${text}")
    # A program inside a word, such as -DPROGRAM=<bin>/xyz2midi.exe of a range test, loses its .exe too.
    string(REGEX REPLACE "(<bin>/[^ ;]*)\\.exe" "\\1" text "${text}")
    set(${out} "${text}" PARENT_SCOPE)
endfunction()

# One line for each test and each of its properties that the functions set.
set(actual "")
string(JSON count LENGTH "${json}" tests)
math(EXPR last "${count} - 1")
foreach (i RANGE ${last})
    string(JSON name GET "${json}" tests ${i} name)
    string(APPEND actual "${name}\n")

    string(JSON words LENGTH "${json}" tests ${i} command)
    set(command "")
    math(EXPR last_word "${words} - 1")
    foreach (w RANGE ${last_word})
        string(JSON word GET "${json}" tests ${i} command ${w})
        xsflib_test_normal("${word}" word)
        string(APPEND command " ${word}")
    endforeach()
    # A word keeps its semicolons, such as the list of the arguments of a range test.
    string(APPEND actual "  command:${command}\n")

    file(READ ${BINARY}/properties/${name}.txt properties)
    string(APPEND actual "${properties}")
endforeach()

file(READ ${BINARY}/settings.txt settings)
string(APPEND actual "${settings}")

# A checkout on Windows may give the expected file CRLF line ends.
file(READ ${CMAKE_CURRENT_LIST_DIR}/converter_tests_expected.txt expected)
string(REPLACE "\r\n" "\n" expected "${expected}")
if (NOT actual STREQUAL expected)
    file(WRITE ${BINARY}/actual.txt "${actual}")
    message(FATAL_ERROR "the registered tests differ from converter_tests_expected.txt. They are in "
                        "${BINARY}/actual.txt:\n${actual}")
endif()
