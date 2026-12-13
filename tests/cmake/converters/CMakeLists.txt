# SPDX-License-Identifier: MIT

# A project that calls each form of the converters' test functions in cmake/XsflibApps.cmake, for
# converter_tests_test.cmake. It is only configured, never built: the sources are marked as generated and don't exist.
# The project writes the sources of each test program and the description of each archive variable to settings.txt in
# its binary folder. It writes the properties of each test to properties/<test>.txt, as the functions set them: ctest
# drops a carriage return in an expression on macOS and keeps it on Windows. It writes the paths of its programs to
# programs-<config>.txt. ctest lists a test's command only when the program exists, and the test script makes an empty
# file at each path.
cmake_minimum_required(VERSION 3.20)
project(xyz LANGUAGES CXX)

include(${CMAKE_CURRENT_SOURCE_DIR}/../../../cmake/XsflibApps.cmake)

enable_testing()

set(sources converter.cpp tests/xyz2midi_test.cpp tests/abc2midi_test.cpp tests/def2midi_test.cpp tests/helpers.cpp)
list(TRANSFORM sources PREPEND ${PROJECT_SOURCE_DIR}/)
set_source_files_properties(${sources} PROPERTIES GENERATED TRUE)
foreach (converter xyz2midi abc2midi def2midi ghi2midi)
    add_executable(${converter} ${PROJECT_SOURCE_DIR}/converter.cpp)
endforeach()
add_executable(abc2midi_units ${PROJECT_SOURCE_DIR}/converter.cpp)

# The default form, and the form with a game that the test program writes.
xsflib_add_converter_tests(xyz2midi EXTENSION .xyz VERSION 1.2.3)
xsflib_add_converter_tests(abc2midi EXTENSION .abc VERSION 1.2.3 GENERATED_FILES abc
                           GENERATED_ARCHIVE archive/test.abc UNITS abc2midi_units)

# The form with its sources, its range argument and the description of its archive variable.
xsflib_add_converter_tests(def2midi EXTENSION .def VERSION 1.2.3
                           SOURCES tests/def2midi_test.cpp tests/helpers.cpp RANGE_ARGUMENT "--port 16=1"
                           ARCHIVE_DESCRIPTION "Sound archive or disc image for the conversion test")

# The range tests alone, with a value that the pass expression escapes.
xsflib_add_var_range_test(ghi2midi EXTENSION .ghi)
xsflib_add_range_test(ghi2midi ARGUMENT "--tempo 2.5" EXTENSION .ghi)

# The sources of each test program.
set(settings "")
foreach (converter xyz2midi abc2midi def2midi)
    get_target_property(test_sources ${converter}_test SOURCES)
    list(TRANSFORM test_sources REPLACE "^${PROJECT_SOURCE_DIR}/" "")
    string(APPEND settings "${converter}_test sources: ${test_sources}\n")
endforeach()

# The description of each archive variable.
foreach (variable XYZ2MIDI_TEST_ARCHIVE ABC2MIDI_TEST_ARCHIVE DEF2MIDI_TEST_ARCHIVE)
    get_property(description CACHE ${variable} PROPERTY HELPSTRING)
    string(APPEND settings "${variable}: ${description}\n")
endforeach()
file(WRITE ${PROJECT_BINARY_DIR}/settings.txt "${settings}")

# The expressions and fixtures of each test, with a carriage return or a line feed written as \r or \n.
get_directory_property(tests TESTS)
foreach (test IN LISTS tests)
    set(properties "")
    foreach (property FAIL_REGULAR_EXPRESSION FIXTURES_REQUIRED FIXTURES_SETUP PASS_REGULAR_EXPRESSION)
        get_test_property(${test} ${property} value)
        if (NOT value STREQUAL "NOTFOUND")
            string(REPLACE "\r" "\\r" value "${value}")
            string(REPLACE "\n" "\\n" value "${value}")
            string(APPEND properties "  ${property}: ${value}\n")
        endif()
    endforeach()
    file(WRITE ${PROJECT_BINARY_DIR}/properties/${test}.txt "${properties}")
endforeach()

# The paths of the programs.
set(programs "$<TARGET_FILE:ghi2midi>" "$<TARGET_FILE:abc2midi_units>")
foreach (converter xyz2midi abc2midi def2midi)
    list(APPEND programs "$<TARGET_FILE:${converter}>" "$<TARGET_FILE:${converter}_test>")
endforeach()
file(GENERATE OUTPUT ${PROJECT_BINARY_DIR}/programs-$<CONFIG>.txt CONTENT "$<JOIN:${programs},\n>\n")
