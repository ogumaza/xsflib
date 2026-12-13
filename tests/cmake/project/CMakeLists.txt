# SPDX-License-Identifier: MIT

# A project that starts as a project built on xsflib does, for project_test.cmake. The configure stops with an error
# when xsflib_project gives the wrong options or adds the libraries wrongly, and when xsflib_add_project_test builds a
# test from the wrong file. On macOS, the project also builds a bundle that xsflib_sign_bundle signs, and the configure
# stops when the deployment target isn't macOS 11.0. A Debug build of its test checks the C++ standard library. The
# configure writes lto.txt, "on" when Release builds are optimised at link time and "off" otherwise.
cmake_minimum_required(VERSION 3.20)
include(${CMAKE_CURRENT_SOURCE_DIR}/../../../cmake/XsflibDeploymentTarget.cmake)
project(xyz LANGUAGES CXX)

if (APPLE AND NOT DEFINED ENV{MACOSX_DEPLOYMENT_TARGET} AND NOT CMAKE_OSX_DEPLOYMENT_TARGET STREQUAL "11.0")
    message(FATAL_ERROR "the deployment target: \"${CMAKE_OSX_DEPLOYMENT_TARGET}\", not \"11.0\"")
endif()

include(${CMAKE_CURRENT_SOURCE_DIR}/../../../cmake/XsflibProject.cmake)
include(${CMAKE_CURRENT_SOURCE_DIR}/../../../cmake/XsflibApps.cmake)

xsflib_project(WARNINGS_ON_EVERY_TARGET ENABLE XYZ_FEATURE LIBRARIES first second)

# The libraries come in order, each after XYZ_FEATURE is on.
get_property(added GLOBAL PROPERTY XYZ_ADDED)
if (NOT added STREQUAL "first:ON;second:ON")
    message(FATAL_ERROR "the libraries added: ${added}")
endif()

# The libraries come after the options for every target, and their folders get the same options. Those include the
# options of the release builds that drop the code that nothing uses and optimise at link time.
get_directory_property(compile_options COMPILE_OPTIONS)
get_directory_property(link_options LINK_OPTIONS)
get_property(first_compile_options GLOBAL PROPERTY XYZ_FIRST_COMPILE_OPTIONS)
get_property(first_link_options GLOBAL PROPERTY XYZ_FIRST_LINK_OPTIONS)
if (NOT first_compile_options STREQUAL compile_options OR NOT first_link_options STREQUAL link_options)
    message(FATAL_ERROR "the options of the library first differ from the project's: ${first_compile_options} | "
                        "${first_link_options}, not ${compile_options} | ${link_options}")
endif()
xsflib_dead_strip_options(dead_strip_compile_options dead_strip_link_options)
xsflib_lto_options(lto_compile_options lto_link_options)
foreach (option IN LISTS dead_strip_link_options lto_link_options)
    if (NOT "$<$<CONFIG:Release,MinSizeRel>:${option}>" IN_LIST first_link_options)
        message(FATAL_ERROR "the library first is missing the release option ${option}: ${first_link_options}")
    endif()
endforeach()
foreach (option IN LISTS dead_strip_compile_options lto_compile_options)
    if (NOT "$<$<CONFIG:Release,MinSizeRel>:${option}>" IN_LIST first_compile_options)
        message(FATAL_ERROR "the library first is missing the release option ${option}: ${first_compile_options}")
    endif()
endforeach()

# Release builds are optimised at link time with Apple's Clang and under Visual Studio's ClangCL toolset.
# project_test.cmake reads the file and checks that the compiler then writes bitcode.
if ((APPLE OR CMAKE_GENERATOR MATCHES "^Visual Studio") AND NOT lto_compile_options)
    message(FATAL_ERROR "no options of link-time optimisation for ${CMAKE_CXX_COMPILER_ID} under ${CMAKE_GENERATOR}")
endif()
if (lto_compile_options)
    file(WRITE ${CMAKE_BINARY_DIR}/lto.txt "on")
else()
    file(WRITE ${CMAKE_BINARY_DIR}/lto.txt "off")
endif()

# Every target gets the options that xsflib keeps for this compiler, and the other compilers' options are absent.
xsflib_warning_options(expected)
foreach (option IN LISTS expected)
    if (NOT option IN_LIST compile_options)
        message(FATAL_ERROR "the options for every target are missing ${option}: ${compile_options}")
    endif()
endforeach()
if (NOT expected AND "-Wno-missing-designated-field-initializers" IN_LIST compile_options)
    message(FATAL_ERROR "the options for every target include another compiler's: ${compile_options}")
endif()

# xsflib_add_project_test builds a test from tests/<name>_test.cpp, or from the file that SOURCE names. Both link the
# libraries given. The stand-in for xsflib::testing is a library without code.
add_library(xyz_testing INTERFACE)
add_library(xyz::testing ALIAS xyz_testing)
add_library(xyz_files INTERFACE)
xsflib_add_project_test(xyz usual xyz_files)
xsflib_add_project_test(xyz elsewhere xyz_files SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/elsewhere/other.cpp)
foreach (test usual:tests/usual_test.cpp elsewhere:elsewhere/other.cpp)
    string(REPLACE ":" ";" test ${test})
    list(GET test 0 name)
    list(GET test 1 source)
    get_target_property(sources xyz_${name}_test SOURCES)
    get_target_property(libraries xyz_${name}_test LINK_LIBRARIES)
    if (NOT sources STREQUAL "${CMAKE_CURRENT_SOURCE_DIR}/${source}" OR NOT libraries STREQUAL "xyz::testing;xyz_files")
        message(FATAL_ERROR "xyz_${name}_test has the sources ${sources} and the libraries ${libraries}")
    endif()
endforeach()

if (APPLE)
    add_library(xyz_bundle MODULE bundle.cpp)
    set_target_properties(xyz_bundle PROPERTIES BUNDLE TRUE BUNDLE_EXTENSION bundle)
    xsflib_sign_bundle(xyz_bundle)
endif()
