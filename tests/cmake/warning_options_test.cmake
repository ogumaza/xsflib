# SPDX-License-Identifier: MIT

# Checks the warnings of cmake/XsflibProject.cmake for each compiler, in script mode: cmake -P
# warning_options_test.cmake. The script sets the compiler's variables itself, as a configure would. It replaces the
# commands that script mode can't run with ones that record their arguments. The check of a flag gives the answer that
# xsflib_test_compiler sets.

include(${CMAKE_CURRENT_LIST_DIR}/../../cmake/XsflibProject.cmake)

set(xsflib_test_option -Wno-missing-designated-field-initializers)
# xsflib_project stops a macOS build without a deployment target. Script mode sets APPLE on a Mac.
set(CMAKE_OSX_DEPLOYMENT_TARGET 11.0)

function(add_compile_definitions)
    set_property(GLOBAL APPEND PROPERTY xsflib_test_definitions ${ARGN})
endfunction()

# Whether the compiler accepts -Wmissing-designated-field-initializers: xsflib_test_accepts.
function(check_cxx_compiler_flag flag variable)
    xsflib_test_expect("${flag}" "-Wmissing-designated-field-initializers" "the flag checked")
    set(${variable} ${xsflib_test_accepts} PARENT_SCOPE)
endfunction()

function(add_compile_options)
    set_property(GLOBAL APPEND PROPERTY xsflib_test_compile_options ${ARGN})
endfunction()

function(add_link_options)
    set_property(GLOBAL APPEND PROPERTY xsflib_test_link_options ${ARGN})
endfunction()

# The options and definitions that xsflib_set_flags gives a target.
function(target_compile_options target scope)
    set_property(GLOBAL APPEND PROPERTY xsflib_test_target_compile_options ${ARGN})
endfunction()

function(target_compile_definitions target scope)
    set_property(GLOBAL APPEND PROPERTY xsflib_test_target_compile_definitions ${ARGN})
endfunction()

function(target_link_options target scope)
    set_property(GLOBAL APPEND PROPERTY xsflib_test_target_link_options ${ARGN})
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

# Sets the variables of a compiler and its platform: clang-cl of `version` or MSVC's cl.exe on Windows, Clang, or
# Apple's Clang. `accepts` is whether it accepts -Wmissing-designated-field-initializers. Script mode sets WIN32 from
# the host, and the macro replaces it.
macro(xsflib_test_compiler kind version accepts)
    if ("${kind}" STREQUAL "clang-cl")
        set(MSVC 1)
        set(WIN32 1)
        set(CMAKE_CXX_COMPILER_ID Clang)
    elseif ("${kind}" STREQUAL "cl")
        set(MSVC 1)
        set(WIN32 1)
        set(CMAKE_CXX_COMPILER_ID MSVC)
    elseif ("${kind}" STREQUAL "clang")
        unset(MSVC)
        unset(WIN32)
        set(CMAKE_CXX_COMPILER_ID Clang)
    else()
        unset(MSVC)
        unset(WIN32)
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

# Under clang-cl, every target gets /Brepro on compile and link, and the definition that keeps the warnings about the
# standard functions such as fopen away.
get_property(link_options GLOBAL PROPERTY xsflib_test_link_options)
get_property(definitions GLOBAL PROPERTY xsflib_test_definitions)
if (NOT "$<$<COMPILE_LANGUAGE:C,CXX>:/Brepro>" IN_LIST compile_options OR NOT "/Brepro" IN_LIST link_options)
    message(FATAL_ERROR "clang-cl's options for every target are missing /Brepro: ${compile_options} | ${link_options}")
endif()
if (NOT "_CRT_SECURE_NO_WARNINGS" IN_LIST definitions)
    message(FATAL_ERROR "clang-cl's definitions for every target are missing _CRT_SECURE_NO_WARNINGS: ${definitions}")
endif()
xsflib_test_compiler(apple 17.0.0 1)
xsflib_reproducible_options(compile_options link_options)
xsflib_test_expect("${compile_options};${link_options}" ";" "the options of a reproducible build under Apple's Clang")

set_property(GLOBAL PROPERTY xsflib_test_compile_options "")
xsflib_test_compiler(clang-cl 18.1.8 0)
xsflib_project(WARNINGS_ON_EVERY_TARGET)
get_property(compile_options GLOBAL PROPERTY xsflib_test_compile_options)
if (xsflib_test_option IN_LIST compile_options)
    message(FATAL_ERROR "clang-cl 18's options for every target include ${xsflib_test_option}: ${compile_options}")
endif()

# The two modes give the same options and definitions under each compiler. WARNINGS_ON_EVERY_TARGET adds the warnings
# after them. CHECK_COMPILERS sets <PREFIX>_WARNINGS to the same warnings instead.
foreach (kind clang-cl apple)
    xsflib_test_compiler(${kind} 19.1.5 1)
    foreach (mode CHECK_COMPILERS WARNINGS_ON_EVERY_TARGET)
        foreach (property compile_options link_options definitions)
            set_property(GLOBAL PROPERTY xsflib_test_${property} "")
        endforeach()
        xsflib_project(${mode} PREFIX XYZ)
        foreach (property compile_options link_options definitions)
            get_property(${mode}_${property} GLOBAL PROPERTY xsflib_test_${property})
        endforeach()
    endforeach()
    xsflib_test_expect("${WARNINGS_ON_EVERY_TARGET_compile_options}"
                       "${CHECK_COMPILERS_compile_options};${XYZ_WARNINGS}"
                       "the options of WARNINGS_ON_EVERY_TARGET under ${kind}")
    foreach (property link_options definitions)
        xsflib_test_expect("${WARNINGS_ON_EVERY_TARGET_${property}}" "${CHECK_COMPILERS_${property}}"
                           "the ${property} of WARNINGS_ON_EVERY_TARGET under ${kind}")
    endforeach()
endforeach()

# Debug builds check the preconditions of libc++ under every compiler but MSVC's. Every target gets the definition.
set(debug_check "$<$<CONFIG:Debug>:_LIBCPP_HARDENING_MODE=_LIBCPP_HARDENING_MODE_FAST>")
foreach (case "clang-cl;" "apple;${debug_check}" "clang;${debug_check}")
    list(POP_FRONT case kind)
    xsflib_test_compiler(${kind} 19.1.5 1)
    set_property(GLOBAL PROPERTY xsflib_test_definitions "")
    xsflib_project(CHECK_COMPILERS PREFIX XYZ)
    get_property(definitions GLOBAL PROPERTY xsflib_test_definitions)
    list(FILTER definitions INCLUDE REGEX "_LIBCPP")
    xsflib_test_expect("${definitions}" "${case}" "the definitions of a Debug build under ${kind}")
endforeach()

# A target of xsflib gets the settings that xsflib_project gives every target of a project, under each compiler. The
# project's options also contain the paths of __FILE__ and the release options, which a target of xsflib gets only when
# xsflib is built alone. NOMINMAX is a definition of both on Windows.
foreach (kind clang-cl apple)
    xsflib_test_compiler(${kind} 19.1.5 1)
    foreach (property compile_options link_options definitions target_compile_options target_link_options
                      target_compile_definitions)
        set_property(GLOBAL PROPERTY xsflib_test_${property} "")
    endforeach()
    xsflib_project(WARNINGS_ON_EVERY_TARGET NOMINMAX)
    xsflib_set_flags(xyz)
    foreach (property compile_options link_options definitions target_compile_options target_link_options
                      target_compile_definitions)
        get_property(${property} GLOBAL PROPERTY xsflib_test_${property})
    endforeach()
    list(FILTER compile_options EXCLUDE REGEX "prefix-map|CONFIG:Release")
    list(FILTER link_options EXCLUDE REGEX "CONFIG:Release")
    foreach (pair "compile_options;target_compile_options" "link_options;target_link_options"
                  "definitions;target_compile_definitions")
        list(GET pair 0 project)
        list(GET pair 1 target)
        list(SORT ${project})
        list(SORT ${target})
        xsflib_test_expect("${${target}}" "${${project}}" "the ${project} of a target of xsflib under ${kind}")
    endforeach()
endforeach()

# Release and MinSizeRel builds drop the code that nothing uses. MSVC's linkers drop the unused functions by default,
# and clang-cl gets no options. Apple's linker gets -dead_strip. Other compilers put each function and each piece of
# data of a C, C++ or Objective-C source in a section of its own for the linker to drop.
set(release "$<CONFIG:Release,MinSizeRel>")
set(languages "$<COMPILE_LANGUAGE:C,CXX,OBJC,OBJCXX>")
set(gnu "clang;0;$<${release}:$<${languages}:-ffunction-sections>>;$<${release}:$<${languages}:-fdata-sections>>")
foreach (case "clang-cl;1;;" "apple;1;;$<${release}:-Wl,-dead_strip>" "${gnu};$<${release}:-Wl,--gc-sections>")
    list(POP_FRONT case kind APPLE)
    set_property(GLOBAL PROPERTY xsflib_test_compile_options "")
    set_property(GLOBAL PROPERTY xsflib_test_link_options "")
    xsflib_test_compiler(${kind} 19.1.5 1)
    xsflib_release_dead_strip()
    get_property(compile_options GLOBAL PROPERTY xsflib_test_compile_options)
    get_property(link_options GLOBAL PROPERTY xsflib_test_link_options)
    xsflib_test_expect("${compile_options};${link_options}" "${case}" "the release options under ${kind}")
endforeach()
