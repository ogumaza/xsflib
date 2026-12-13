# SPDX-License-Identifier: MIT

# The settings that a project built on xsflib starts with, and the libraries it adds. A project includes this file from
# its submodule after project() and before it adds the libraries. XsflibDeploymentTarget.cmake comes before project():
#
#     include(externals/xsflib/cmake/XsflibDeploymentTarget.cmake OPTIONAL)
#     project(xyz ...)
#     include(externals/xsflib/cmake/XsflibProject.cmake)
#     xsflib_project(CHECK_COMPILERS NAME xyz PREFIX XYZ NOMINMAX LIBRARIES xsflib)
#
# The settings keep the output the same on every platform. Both modes give a project the same settings. They differ only
# in the warnings: a variable for the targets that the project chooses, or options on every target.

# xsflib_project uses xsflib_project_warnings, xsflib_msvc_options, xsflib_float_options, xsflib_prefix_map_options,
# xsflib_release_dead_strip, xsflib_release_lto, xsflib_reproducible_options and xsflib_debug_check_definitions. A
# project may call xsflib_project_warnings itself.
include(${CMAKE_CURRENT_LIST_DIR}/XsflibTargets.cmake)

# Sets the C++ standard, a release build by default in the top-level project, the static C runtime and the compiler
# options. Rejects every compiler on Windows but clang-cl, and GCC and Clang for 32-bit x86 elsewhere. Their output
# would differ from other builds. Rejects a macOS build without a deployment target (XsflibDeploymentTarget.cmake). The
# error names the project NAME, or PROJECT_NAME without it. CHECK_COMPILERS sets <PREFIX>_WARNINGS
# (xsflib_project_warnings) unless NO_WARNINGS is given. WARNINGS_ON_EVERY_TARGET adds the warnings to every target
# instead. With PREFIX, <PREFIX>_CLANG_CL is ON under clang-cl. NOMINMAX defines NOMINMAX on Windows. LIBRARIES adds
# those libraries last (xsflib_add_libraries). ENABLE lists variables, such as the libraries' options, that it sets to
# ON before it adds them.
macro(xsflib_project)
    cmake_parse_arguments(_xsflib_project "CHECK_COMPILERS;WARNINGS_ON_EVERY_TARGET;NOMINMAX;NO_WARNINGS" "NAME;PREFIX"
                          "ENABLE;LIBRARIES" ${ARGN})
    if (NOT _xsflib_project_CHECK_COMPILERS AND NOT _xsflib_project_WARNINGS_ON_EVERY_TARGET)
        message(FATAL_ERROR "xsflib_project: give CHECK_COMPILERS or WARNINGS_ON_EVERY_TARGET")
    endif()

    set(CMAKE_CXX_STANDARD 20)
    set(CMAKE_CXX_STANDARD_REQUIRED ON)
    set(CMAKE_CXX_EXTENSIONS OFF)

    if (NOT _xsflib_project_NAME)
        set(_xsflib_project_NAME ${PROJECT_NAME})
    endif()
    if (CMAKE_CXX_COMPILER_ID STREQUAL "MSVC")
        set(_xsflib_project_compiler "MSVC's cl.exe")
    elseif (CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        set(_xsflib_project_compiler GCC)
    else()
        set(_xsflib_project_compiler ${CMAKE_CXX_COMPILER_ID})
    endif()
    # Windows builds require clang-cl. The other compilers that take MSVC's options, such as MSVC's cl.exe, are
    # unsupported.
    if (WIN32 AND NOT MSVC)
        message(FATAL_ERROR "${_xsflib_project_NAME} doesn't support ${_xsflib_project_compiler} on Windows, such "
                            "as MinGW's GCC or the GNU-style clang++. Build with Visual Studio's clang-cl "
                            "(cmake -T ClangCL). README.md has the steps.")
    endif()
    if (MSVC AND NOT CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
        message(FATAL_ERROR "${_xsflib_project_NAME} doesn't support ${_xsflib_project_compiler}. Build with "
                            "Visual Studio's clang-cl (cmake -T ClangCL). README.md has the steps.")
    endif()
    # On 32-bit x86, GCC and Clang use x87 floating point with extra precision. Their output would then differ from
    # other builds. clang-cl gets SSE2 there (xsflib_float_options).
    if (NOT MSVC AND CMAKE_SIZEOF_VOID_P EQUAL 4 AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(i.86|x86|x86_64|AMD64)$")
        message(FATAL_ERROR "${_xsflib_project_NAME} doesn't support 32-bit x86 builds with "
                            "${_xsflib_project_compiler}: their output would differ from other builds. Build for "
                            "64-bit instead, or on Windows use clang-cl. clang-cl builds 32-bit x86 with SSE2.")
    endif()
    # Without a deployment target, a Mac build runs only on the macOS of the SDK and later. The setting must come before
    # the first project(), too early for this macro.
    if (APPLE AND NOT CMAKE_OSX_DEPLOYMENT_TARGET)
        message(FATAL_ERROR "${_xsflib_project_NAME} has no macOS deployment target. Include xsflib's "
                            "cmake/XsflibDeploymentTarget.cmake before the first project(), or set "
                            "CMAKE_OSX_DEPLOYMENT_TARGET.")
    endif()

    # The top-level project builds Release unless told otherwise. A project that another project adds leaves the
    # choice to that project.
    if (CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR AND NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
        set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
    endif()
    # MSVC: the static C runtime. A plugin or a drag-and-drop executable then requires no runtime DLLs. The policy
    # applies it in subprojects that declare an older minimum CMake version too.
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    set(CMAKE_POLICY_DEFAULT_CMP0091 NEW)
    # clang-cl takes MSVC's options but is Clang underneath. It gets Clang's settings through /clang:.
    if (_xsflib_project_PREFIX AND MSVC AND CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
        set(${_xsflib_project_PREFIX}_CLANG_CL ON)
    endif()
    # MSVC: UTF-8 sources and strings, and no warnings about fopen.
    xsflib_msvc_options(_xsflib_project_msvc_options _xsflib_project_msvc_definitions)
    add_compile_options(${_xsflib_project_msvc_options})
    add_compile_definitions(${_xsflib_project_msvc_definitions})
    # Output must not depend on the platform: every build computes the same floats.
    xsflib_float_options(_xsflib_project_float_options)
    add_compile_options(${_xsflib_project_float_options})
    # __FILE__ gives paths relative to the source or build directory.
    xsflib_prefix_map_options(_xsflib_project_prefix_map_options ${CMAKE_SOURCE_DIR} ${CMAKE_BINARY_DIR})
    add_compile_options(${_xsflib_project_prefix_map_options})
    # Release builds drop the code that nothing uses, and optimise across the objects and libraries of a program. The
    # libraries come after the calls and get the options too.
    xsflib_release_dead_strip()
    xsflib_release_lto()
    # clang-cl: two Release builds of the same sources give the same programs and DLLs.
    xsflib_reproducible_options(_xsflib_project_reproducible_compile _xsflib_project_reproducible_link)
    add_compile_options(${_xsflib_project_reproducible_compile})
    add_link_options(${_xsflib_project_reproducible_link})
    # Debug builds check the preconditions of the C++ standard library.
    xsflib_debug_check_definitions(_xsflib_project_debug_check_definitions)
    add_compile_definitions(${_xsflib_project_debug_check_definitions})

    if (_xsflib_project_WARNINGS_ON_EVERY_TARGET)
        xsflib_project_warnings(_xsflib_project)
        add_compile_options(${_xsflib_project_WARNINGS})
    elseif (NOT _xsflib_project_NO_WARNINGS)
        xsflib_project_warnings(${_xsflib_project_PREFIX})
    endif()

    # Windows: windows.h defines min and max as macros unless NOMINMAX is defined. Those macros break std::min,
    # std::max and std::numeric_limits::max.
    if (_xsflib_project_NOMINMAX AND WIN32)
        add_compile_definitions(NOMINMAX)
    endif()

    foreach (_xsflib_project_variable IN LISTS _xsflib_project_ENABLE)
        set(${_xsflib_project_variable} ON)
    endforeach()
    xsflib_add_libraries(${_xsflib_project_LIBRARIES})

    foreach (_xsflib_project_variable IN ITEMS CHECK_COMPILERS WARNINGS_ON_EVERY_TARGET NOMINMAX NO_WARNINGS NAME
                                               PREFIX ENABLE LIBRARIES UNPARSED_ARGUMENTS KEYWORDS_MISSING_VALUES
                                               compiler msvc_options msvc_definitions float_options prefix_map_options
                                               reproducible_compile reproducible_link debug_check_definitions WARNINGS)
        unset(_xsflib_project_${_xsflib_project_variable})
    endforeach()
    unset(_xsflib_project_variable)
endmacro()

# Adds each library in `externals`, in order, from the project's submodule of that name. Stops with a message if a
# submodule is missing. The command in the message also fetches the submodules that a library contains, such as xsflib's
# copy of seqlib. The caller sets the libraries' options before the call.
macro(xsflib_add_libraries)
    foreach (_xsflib_library IN ITEMS ${ARGN})
        if (NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/externals/${_xsflib_library}/CMakeLists.txt")
            message(FATAL_ERROR "externals/${_xsflib_library} is missing. Run: git submodule update --init --recursive")
        endif()
        add_subdirectory(externals/${_xsflib_library} EXCLUDE_FROM_ALL)
    endforeach()
    unset(_xsflib_library)
endmacro()
