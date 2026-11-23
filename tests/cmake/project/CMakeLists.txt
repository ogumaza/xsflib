# SPDX-License-Identifier: MIT

# A project that starts as a project built on xsflib does, for project_test.cmake. The configure stops with an error
# when xsflib_project gives the wrong options or adds the libraries wrongly. On macOS, the project also builds a bundle
# that xsflib_sign_bundle signs.
cmake_minimum_required(VERSION 3.20)
project(xyz LANGUAGES CXX)

include(${CMAKE_CURRENT_SOURCE_DIR}/../../../cmake/XsflibProject.cmake)
include(${CMAKE_CURRENT_SOURCE_DIR}/../../../cmake/XsflibApps.cmake)

xsflib_project(WARNINGS_ON_EVERY_TARGET ENABLE XYZ_FEATURE LIBRARIES first second)

# The libraries come in order, each after XYZ_FEATURE is on.
get_property(added GLOBAL PROPERTY XYZ_ADDED)
if (NOT added STREQUAL "first:ON;second:ON")
    message(FATAL_ERROR "the libraries added: ${added}")
endif()

# Every target gets the options that xsflib keeps for this compiler, and the other compilers' options are absent.
get_directory_property(compile_options COMPILE_OPTIONS)
xsflib_warning_options(expected)
foreach (option IN LISTS expected)
    if (NOT option IN_LIST compile_options)
        message(FATAL_ERROR "the options for every target are missing ${option}: ${compile_options}")
    endif()
endforeach()
if (NOT expected AND "-Wno-missing-designated-field-initializers" IN_LIST compile_options)
    message(FATAL_ERROR "the options for every target include another compiler's: ${compile_options}")
endif()

if (APPLE)
    add_library(xyz_bundle MODULE bundle.cpp)
    set_target_properties(xyz_bundle PROPERTIES BUNDLE TRUE BUNDLE_EXTENSION bundle)
    xsflib_sign_bundle(xyz_bundle)
endif()
