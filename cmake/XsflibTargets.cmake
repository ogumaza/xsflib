# SPDX-License-Identifier: MIT

# How each of xsflib's libraries and tests is built.

include(CheckCXXCompilerFlag)

# Sets `variable` to the options that make every build compute the same floats. Fused multiply-add contraction is off.
# On CPUs with FMA, such as Apple Silicon, Clang contracts by default. MSVC's /fp:precise doesn't. On 32-bit x86,
# floating point uses SSE2, not the x87 unit and its extra precision. clang-cl takes MSVC's options but is Clang
# underneath. It takes Clang's settings through /clang:. MSVC's cl.exe does neither by default and gets no options.
# xsflib_set_flags and both modes of xsflib_project use them.
function(xsflib_float_options variable)
    set(options "")
    if (MSVC AND CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
        list(APPEND options /clang:-ffp-contract=off)
        if (CMAKE_SIZEOF_VOID_P EQUAL 4)
            list(APPEND options /arch:SSE2)
        endif()
    elseif (NOT MSVC)
        list(APPEND options -ffp-contract=off)
        if (CMAKE_SIZEOF_VOID_P EQUAL 4 AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(i.86|x86|x86_64|AMD64)$")
            list(APPEND options -msse2 -mfpmath=sse)
        endif()
    endif()

    set(${variable} ${options} PARENT_SCOPE)
endfunction()

# Sets `variable` to the options that turn off the warnings that xsflib keeps off. A designated initializer names only
# the fields that differ from their defaults, and some defaults aren't zero. Initializers that named every field would
# repeat those defaults, and the copies could drift from them. Clang 19 and later warn about each field left out under
# -Wextra, and clang-cl under /W4. Every compiler that accepts -Wmissing-designated-field-initializers gets the option
# that turns it off. xsflib_project_warnings uses them.
function(xsflib_warning_options variable)
    set(options "")
    check_cxx_compiler_flag(-Wmissing-designated-field-initializers XSFLIB_WARNS_DESIGNATED_FIELDS)
    if (XSFLIB_WARNS_DESIGNATED_FIELDS)
        list(APPEND options -Wno-missing-designated-field-initializers)
    endif()

    set(${variable} ${options} PARENT_SCOPE)
endfunction()

# Sets <prefix>_WARNINGS to the warnings of a project's targets, less the ones that xsflib keeps off
# (xsflib_warning_options). xsflib_set_flags and both modes of xsflib_project use it.
macro(xsflib_project_warnings prefix)
    if (MSVC)
        set(${prefix}_WARNINGS /W4)
    else()
        set(${prefix}_WARNINGS -Wall -Wextra)
    endif()
    xsflib_warning_options(_xsflib_project_warnings_options)
    list(APPEND ${prefix}_WARNINGS ${_xsflib_project_warnings_options})
    unset(_xsflib_project_warnings_options)
endmacro()

# Sets `compile` and `link` to the options that make a Release build with clang-cl reproducible: two Release builds of
# the same sources in two build folders give the same programs and DLLs. clang-cl and its linkers write the time of the
# build into each object, program and DLL by default. /Brepro writes a hash of the contents in its place. The objects
# and static libraries of a Release build optimised at link time still differ: their bitcode records the build folder.
# A Debug or RelWithDebInfo build differs from one folder to another too: its debug information contains absolute
# paths.
# Other compilers get no options. xsflib_set_flags and both modes of xsflib_project use them.
function(xsflib_reproducible_options compile link)
    set(compile_options "")
    set(link_options "")
    if (MSVC AND CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
        list(APPEND compile_options $<$<COMPILE_LANGUAGE:C,CXX>:/Brepro>)
        list(APPEND link_options /Brepro)
    endif()

    set(${compile} ${compile_options} PARENT_SCOPE)
    set(${link} ${link_options} PARENT_SCOPE)
endfunction()

# Sets `options` and `definitions` to the settings of MSVC's compilers. The sources are UTF-8, and so are the strings
# that the programs print (/utf-8). fopen and freopen are standard C++. The _s versions that MSVC suggests instead
# aren't portable. _CRT_SECURE_NO_WARNINGS turns off the warnings about them. Other compilers get none.
# xsflib_set_flags and both modes of xsflib_project use them.
function(xsflib_msvc_options options definitions)
    set(compile_options "")
    set(compile_definitions "")
    if (MSVC)
        list(APPEND compile_options /utf-8)
        list(APPEND compile_definitions _CRT_SECURE_NO_WARNINGS)
    endif()

    set(${options} ${compile_options} PARENT_SCOPE)
    set(${definitions} ${compile_definitions} PARENT_SCOPE)
endfunction()

# Sets `variable` to the definitions that make the C++ standard library check its preconditions in Debug builds. libc++,
# the library of Apple's Clang, then stops a program at an index out of range, as Microsoft's library does in a Debug
# build. The checks of libc++'s fast mode slow a render by 4 to 12 % and leave the output the same. Release builds
# therefore go without them. The checks change no layout. A program may link code built with them and code built
# without them, such as an installed Release build of a library. MSVC's compilers use Microsoft's library and get no
# definitions. xsflib_set_flags and both modes of xsflib_project use them.
function(xsflib_debug_check_definitions variable)
    set(definitions "")
    if (NOT MSVC)
        list(APPEND definitions $<$<CONFIG:Debug>:_LIBCPP_HARDENING_MODE=_LIBCPP_HARDENING_MODE_FAST>)
    endif()

    set(${variable} ${definitions} PARENT_SCOPE)
endfunction()

# Sets `variable` to the options that make __FILE__ give paths relative to `source` and `binary`, a build's source and
# build folders. Debug information keeps absolute paths so that debuggers find the sources. MSVC's cl.exe isn't
# supported and gets no options. xsflib_set_flags and both modes of xsflib_project use them.
function(xsflib_prefix_map_options variable source binary)
    set(options "")
    if (MSVC AND CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
        list(APPEND options "/clang:-fmacro-prefix-map=${source}/=" "/clang:-fmacro-prefix-map=${binary}/=")
    elseif (NOT MSVC)
        list(APPEND options "-fmacro-prefix-map=${source}/=" "-fmacro-prefix-map=${binary}/=")
    endif()

    set(${variable} ${options} PARENT_SCOPE)
endfunction()

# Sets `compile` and `link` to the options that make the linker drop the code that nothing uses. Apple's linker drops
# each function and each piece of data that nothing uses (-dead_strip). It finds them in the objects without help. Other
# linkers drop only whole sections (--gc-sections). The compiler therefore puts each function and each piece of data in
# a section of its own. The compile options reach only C, C++ and Objective-C sources. MSVC's linkers drop the sections
# that nothing uses by default (/OPT:REF) when they link without /DEBUG. /O2 puts each function in a section of its own
# (/Gy), but not each piece of data (/Gw). A Windows build therefore drops the unused functions and keeps most unused
# data. MSVC gets no options. xsflib_release_dead_strip and the foobar2000 component use them.
function(xsflib_dead_strip_options compile link)
    set(compile_options "")
    set(link_options "")
    if (APPLE AND NOT MSVC)
        list(APPEND link_options -Wl,-dead_strip)
    elseif (NOT MSVC)
        foreach (option -ffunction-sections -fdata-sections)
            list(APPEND compile_options $<$<COMPILE_LANGUAGE:C,CXX,OBJC,OBJCXX>:${option}>)
        endforeach()
        list(APPEND link_options -Wl,--gc-sections)
    endif()

    set(${compile} ${compile_options} PARENT_SCOPE)
    set(${link} ${link_options} PARENT_SCOPE)
endfunction()

# Adds the COMPILE and LINK options to the Release and MinSizeRel builds of the targets that the current folder and the
# folders below it add from now on. xsflib_release_dead_strip and xsflib_release_lto use it.
function(xsflib_add_release_options)
    cmake_parse_arguments(PARSE_ARGV 0 arg "" "" "COMPILE;LINK")
    foreach (option IN LISTS arg_COMPILE)
        add_compile_options($<$<CONFIG:Release,MinSizeRel>:${option}>)
    endforeach()
    foreach (option IN LISTS arg_LINK)
        add_link_options($<$<CONFIG:Release,MinSizeRel>:${option}>)
    endforeach()
endfunction()

# Makes the Release and MinSizeRel builds of the targets that the current folder and the folders below it add from now
# on drop the code that nothing uses (xsflib_dead_strip_options). Debug and RelWithDebInfo builds keep it. Both modes of
# xsflib_project call the function. xsflib calls it too when it is the top-level project.
function(xsflib_release_dead_strip)
    xsflib_dead_strip_options(compile_options link_options)
    xsflib_add_release_options(COMPILE ${compile_options} LINK ${link_options})
endfunction()

# Sets `compile` and `link` to the options of link-time optimisation (ThinLTO). The compiler writes LLVM bitcode in
# place of machine code. The linker then optimises across the objects and libraries of a program, such as inlining a
# library's function into its caller. Programs run faster and are smaller. Apple's linker reads bitcode through the
# compiler's LTO library. clang-cl's linker, lld-link, and its archiver, llvm-lib, read bitcode without options. Visual
# Studio's ClangCL toolset uses both. Under another generator, clang-cl gets no options unless CMake found lld-link and
# llvm-lib: MSVC's link.exe and lib.exe can't read bitcode. The compile options reach only C, C++ and Objective-C
# sources. Other compilers get no options, upstream Clang on macOS among them: CMake pairs it with Apple's archiver.
# The options don't come from CMake's INTERPROCEDURAL_OPTIMIZATION property. Under the Visual Studio generator, that
# property sets the toolset's WholeProgramOptimization, which the ClangCL toolset ignores. xsflib_release_lto uses
# them.
function(xsflib_lto_options compile link)
    set(compile_options "")
    set(link_options "")
    if (APPLE AND CMAKE_CXX_COMPILER_ID STREQUAL "AppleClang")
        list(APPEND compile_options $<$<COMPILE_LANGUAGE:C,CXX,OBJC,OBJCXX>:-flto=thin>)
        list(APPEND link_options -flto=thin)
    elseif (MSVC AND CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
        if (CMAKE_GENERATOR MATCHES "^Visual Studio"
            OR (CMAKE_LINKER MATCHES "lld-link" AND CMAKE_AR MATCHES "llvm-lib"))
            list(APPEND compile_options $<$<COMPILE_LANGUAGE:C,CXX>:/clang:-flto=thin>)
        endif()
    endif()

    set(${compile} ${compile_options} PARENT_SCOPE)
    set(${link} ${link_options} PARENT_SCOPE)
endfunction()

# Makes the Release and MinSizeRel builds of the targets that the current folder and the folders below it add from now
# on use link-time optimisation (xsflib_lto_options). Debug and RelWithDebInfo builds go without it. Both modes of
# xsflib_project call the function. xsflib calls it too when it is the top-level project and doesn't install itself.
# The configure says so when clang-cl gets no link-time optimisation for want of lld-link and llvm-lib.
function(xsflib_release_lto)
    xsflib_lto_options(compile_options link_options)
    if (MSVC AND CMAKE_CXX_COMPILER_ID STREQUAL "Clang" AND NOT compile_options)
        message(STATUS "Release builds without link-time optimisation: CMake found no lld-link and llvm-lib")
    endif()
    xsflib_add_release_options(COMPILE ${compile_options} LINK ${link_options})
endfunction()

# Output must be the same on every platform. These flags go on xsflib's sources: the warnings, the settings of MSVC's
# compilers (xsflib_msvc_options), the float options (xsflib_float_options), the options of a reproducible build
# (xsflib_reproducible_options) and the checks of a Debug build (xsflib_debug_check_definitions). They then hold however
# the library is built: as part of another project, or alone for find_package.
function(xsflib_set_flags target)
    xsflib_project_warnings(xsflib_target)
    target_compile_options(${target} PRIVATE ${xsflib_target_WARNINGS})

    xsflib_msvc_options(msvc_options msvc_definitions)
    target_compile_options(${target} PRIVATE ${msvc_options})
    target_compile_definitions(${target} PRIVATE ${msvc_definitions})

    xsflib_debug_check_definitions(debug_check_definitions)
    target_compile_definitions(${target} PRIVATE ${debug_check_definitions})

    xsflib_float_options(float_options)
    target_compile_options(${target} PRIVATE ${float_options})

    xsflib_reproducible_options(reproducible_compile_options reproducible_link_options)
    target_compile_options(${target} PRIVATE ${reproducible_compile_options})
    target_link_options(${target} PRIVATE ${reproducible_link_options})

    # Windows: bzip2's header includes windows.h. Unless NOMINMAX is defined, windows.h defines min and max as macros.
    # Those macros break std::min, std::max and std::numeric_limits::max.
    if (WIN32)
        target_compile_definitions(${target} PRIVATE NOMINMAX)
    endif()

    # __FILE__ gives paths relative to the project's folders when the project (xsflib or a library that builds on it)
    # is built alone. A project that includes it sets the mapping for its build.
    if (CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR)
        xsflib_prefix_map_options(prefix_map_options ${PROJECT_SOURCE_DIR} ${PROJECT_BINARY_DIR})
        target_compile_options(${target} PRIVATE ${prefix_map_options})
    endif()
endfunction()

# Adds the static library <project>_<name> with the alias <project>::<name>, built from the given sources, for xsflib
# or a library that builds on it. The library's public headers are under the project's include folder.
function(xsflib_add_project_library project name)
    string(TOUPPER ${project} upper)
    add_library(${project}_${name} STATIC ${ARGN})
    add_library(${project}::${name} ALIAS ${project}_${name})
    target_include_directories(${project}_${name} PUBLIC $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
                                                         $<INSTALL_INTERFACE:include>
                                                  PRIVATE ${PROJECT_SOURCE_DIR}/src)
    target_compile_features(${project}_${name} PUBLIC cxx_std_20)
    set_target_properties(${project}_${name} PROPERTIES CXX_EXTENSIONS OFF EXPORT_NAME ${name})
    xsflib_set_flags(${project}_${name})
    set_property(GLOBAL APPEND PROPERTY ${upper}_INSTALLED_TARGETS ${project}_${name})
endfunction()

# Adds the test <project>_<name>_test from tests/<name>_test.cpp, linked with <project>::testing and the given
# libraries, if <PROJECT>_TESTS is on. A project without a <PROJECT>_TESTS option always gets the test. A project
# without <project>::testing links xsflib::testing. SOURCE names the source file of a test that is in another folder.
#
#   xsflib_add_project_test(xyz files xyz::files)
#   xsflib_add_project_test(xyz game xyz::files SOURCE ${CMAKE_CURRENT_LIST_DIR}/tests/game_test.cpp)
function(xsflib_add_project_test project name)
    cmake_parse_arguments(PARSE_ARGV 2 arg "" "SOURCE" "")
    string(TOUPPER ${project} upper)
    if (DEFINED ${upper}_TESTS AND NOT ${upper}_TESTS)
        return()
    endif()

    if (NOT arg_SOURCE)
        set(arg_SOURCE ${PROJECT_SOURCE_DIR}/tests/${name}_test.cpp)
    endif()

    if (TARGET ${project}::testing)
        set(testing ${project}::testing)
    else()
        set(testing xsflib::testing)
    endif()
    add_executable(${project}_${name}_test ${arg_SOURCE})
    target_link_libraries(${project}_${name}_test PRIVATE ${testing} ${arg_UNPARSED_ARGUMENTS})
    set_target_properties(${project}_${name}_test PROPERTIES CXX_EXTENSIONS OFF)
    xsflib_set_flags(${project}_${name}_test)
    add_test(NAME ${project}_${name} COMMAND ${project}_${name}_test)
endfunction()

# Adds the static library xsflib_<name> with the alias xsflib::<name> (xsflib_add_project_library).
function(xsflib_add_library name)
    xsflib_add_project_library(xsflib ${name} ${ARGN})
endfunction()

# Adds the test xsflib_<name>_test from tests/<name>_test.cpp (xsflib_add_project_test).
function(xsflib_add_test name)
    xsflib_add_project_test(xsflib ${name} ${ARGN})
endfunction()

# Installs the project's headers, its libraries and the CMake package that find_package(<project>) reads, for xsflib
# or a library that builds on it. cmake/<project>Config.cmake.in is the package's configuration.
function(xsflib_install_package project)
    string(TOUPPER ${project} upper)
    include(GNUInstallDirs)
    include(CMakePackageConfigHelpers)

    get_property(targets GLOBAL PROPERTY ${upper}_INSTALLED_TARGETS)
    install(TARGETS ${targets} EXPORT ${project}Targets
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
        INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
    install(DIRECTORY ${PROJECT_SOURCE_DIR}/include/${project} DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
    install(EXPORT ${project}Targets NAMESPACE ${project}:: DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/${project})

    configure_package_config_file(${PROJECT_SOURCE_DIR}/cmake/${project}Config.cmake.in
        ${PROJECT_BINARY_DIR}/${project}Config.cmake
        INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/${project})
    write_basic_package_version_file(${PROJECT_BINARY_DIR}/${project}ConfigVersion.cmake
                                     COMPATIBILITY SameMajorVersion)
    install(FILES ${PROJECT_BINARY_DIR}/${project}Config.cmake ${PROJECT_BINARY_DIR}/${project}ConfigVersion.cmake
        DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/${project})
endfunction()
