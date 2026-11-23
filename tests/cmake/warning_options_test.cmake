# SPDX-License-Identifier: MIT

# Checks the warnings of cmake/XsflibProject.cmake for each compiler, in script mode: cmake -P
# warning_options_test.cmake. The script sets the compiler's variables itself, as a configure would. It replaces the
# commands that script mode can't run with ones that record their arguments. The check of a flag gives the answer that
# xsflib_test_compiler sets.

include(${CMAKE_CURRENT_LIST_DIR}/../../cmake/XsflibProject.cmake)

set(xsflib_test_option -Wno-missing-designated-field-initializers)

function(add_compile_definitions)
endfunction()

# Whether the compiler accepts -Wmissing-designated-field-initializers: xsflib_test_accepts.
function(check_cxx_compiler_flag flag variable)
    xsflib_test_expect("${flag}" "-Wmissing-designated-field-initializers" "the flag checked")
    set(${variable} ${xsflib_test_accepts} PARENT_SCOPE)
endfunction()

function(add_compile_options)
    set_property(GLOBAL APPEND PROPERTY xsflib_test_compile_options ${ARGN})
endfunction()

# Each library that xsflib_add_libraries adds, with the value of XYZ_FEATURE at the time.
function(add_subdirectory folder)
    set_property(GLOBAL APPEND PROPERTY xsflib_test_libraries "${folder}:${XYZ_FEATURE}")
endfunction()

function(xsflib_test_expect actual expected what)
    if (NOT "${actual}" STREQUAL "${expected}")
        message(FATAL_ERROR "${what}: \"${actual}\", not \"${expected}\"")
    endif()
endfunction()

# Sets the variables of a compiler: clang-cl of `version`, MSVC's cl.exe, Clang, or Apple's Clang. `accepts` is
# whether it accepts -Wmissing-designated-field-initializers.
macro(xsflib_test_compiler kind version accepts)
    if ("${kind}" STREQUAL "clang-cl")
        set(MSVC 1)
        set(CMAKE_CXX_COMPILER_ID Clang)
    elseif ("${kind}" STREQUAL "cl")
        set(MSVC 1)
        set(CMAKE_CXX_COMPILER_ID MSVC)
    elseif ("${kind}" STREQUAL "clang")
        unset(MSVC)
        set(CMAKE_CXX_COMPILER_ID Clang)
    else()
        unset(MSVC)
        set(CMAKE_CXX_COMPILER_ID AppleClang)
    endif()
    set(CMAKE_CXX_COMPILER_VERSION ${version})
    set(xsflib_test_accepts ${accepts})
endmacro()

# A compiler that accepts the flag gets the option: clang-cl 19, Clang 19 and Apple's Clang 17. One that refuses it
# gets none: clang-cl 18 and cl.exe.
xsflib_test_compiler(clang-cl 19.1.5 1)
xsflib_warning_options(options)
xsflib_test_expect("${options}" "${xsflib_test_option}" "clang-cl 19")
xsflib_project_warnings(XYZ)
xsflib_test_expect("${XYZ_WARNINGS}" "/W4;${xsflib_test_option}" "clang-cl 19's <PREFIX>_WARNINGS")

xsflib_test_compiler(clang-cl 18.1.8 0)
xsflib_warning_options(options)
xsflib_test_expect("${options}" "" "clang-cl 18")
xsflib_project_warnings(XYZ)
xsflib_test_expect("${XYZ_WARNINGS}" "/W4" "clang-cl 18's <PREFIX>_WARNINGS")

xsflib_test_compiler(cl 19.44 0)
xsflib_warning_options(options)
xsflib_test_expect("${options}" "" "cl.exe")

xsflib_test_compiler(clang 19.1.5 1)
xsflib_warning_options(options)
xsflib_test_expect("${options}" "${xsflib_test_option}" "Clang 19")

xsflib_test_compiler(apple 17.0.0 1)
xsflib_warning_options(options)
xsflib_test_expect("${options}" "${xsflib_test_option}" "Apple's Clang")
xsflib_project_warnings(XYZ)
xsflib_test_expect("${XYZ_WARNINGS}" "-Wall;-Wextra;${xsflib_test_option}" "<PREFIX>_WARNINGS under Apple's Clang")

xsflib_test_compiler(apple 16.0.0 0)
xsflib_project_warnings(XYZ)
xsflib_test_expect("${XYZ_WARNINGS}" "-Wall;-Wextra" "<PREFIX>_WARNINGS under Apple Clang 16")

# WARNINGS_ON_EVERY_TARGET gives every target the option under clang-cl 19. ENABLE sets XYZ_FEATURE before LIBRARIES
# adds the libraries, in their order.
set(CMAKE_CURRENT_SOURCE_DIR ${CMAKE_CURRENT_LIST_DIR}/project)
xsflib_test_compiler(clang-cl 19.1.5 1)
xsflib_project(WARNINGS_ON_EVERY_TARGET ENABLE XYZ_FEATURE LIBRARIES first second)
get_property(compile_options GLOBAL PROPERTY xsflib_test_compile_options)
get_property(libraries GLOBAL PROPERTY xsflib_test_libraries)
if (NOT xsflib_test_option IN_LIST compile_options)
    message(FATAL_ERROR "clang-cl 19's options for every target are missing ${xsflib_test_option}: ${compile_options}")
endif()
xsflib_test_expect("${libraries}" "externals/first:ON;externals/second:ON" "the libraries")

set_property(GLOBAL PROPERTY xsflib_test_compile_options "")
xsflib_test_compiler(clang-cl 18.1.8 0)
xsflib_project(WARNINGS_ON_EVERY_TARGET)
get_property(compile_options GLOBAL PROPERTY xsflib_test_compile_options)
if (xsflib_test_option IN_LIST compile_options)
    message(FATAL_ERROR "clang-cl 18's options for every target include ${xsflib_test_option}: ${compile_options}")
endif()
