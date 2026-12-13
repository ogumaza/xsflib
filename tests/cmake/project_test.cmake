# SPDX-License-Identifier: MIT

# Configures and builds the project in project/ with the compiler of the build that runs the test, in script mode:
#
#     cmake -DBINARY=<folder> -DGENERATOR=<generator> [-DTOOLSET=<toolset>] [-DPLATFORM=<platform>]
#           [-DCOMPILER=<C++ compiler>] [-DMAKE_PROGRAM=<program>] [-DCONFIG=<config>] [-DBUNDLE=ON]
#           -P project_test.cmake
#
# With BUNDLE, the bundle that the build signs must pass codesign's strict check, and its signature must seal its
# Info.plist. The test's program must then be built for macOS 11.0, unless MACOSX_DEPLOYMENT_TARGET names a release.
# Outside Windows, a Release or MinSizeRel build of the test's program must drop the function that nothing calls, and a
# build of another configuration must keep it. Where the project's configure turns on link-time optimisation, a Release
# or MinSizeRel build must compile the test to bitcode. Every other build must compile it to machine code.

if (NOT CONFIG)
    set(CONFIG Release)
endif()

# A single-configuration generator builds the configuration of the configure. A multi-configuration generator ignores
# CMAKE_BUILD_TYPE and builds the one that --config names.
include(${CMAKE_CURRENT_LIST_DIR}/configure_project.cmake)
xsflib_configure_test_project(${CMAKE_CURRENT_LIST_DIR}/project -DCMAKE_BUILD_TYPE=${CONFIG})

execute_process(COMMAND ${CMAKE_COMMAND} --build ${BINARY} --config ${CONFIG} RESULT_VARIABLE result)
if (NOT result EQUAL 0)
    message(FATAL_ERROR "the test project's build failed")
endif()

# A Release or MinSizeRel build optimised at link time compiles to LLVM bitcode, raw or in Apple's wrapper. Its
# objects start with the magic number of either. A build of another configuration compiles to machine code. Makefiles
# and Ninja name an object after its source, and Visual Studio and Xcode after the name of the source without its
# extension.
file(READ ${BINARY}/lto.txt lto)
file(GLOB_RECURSE objects ${BINARY}/*usual_test.cpp.o ${BINARY}/*usual_test.cpp.obj ${BINARY}/*usual_test.o
     ${BINARY}/*usual_test.obj)
if (NOT objects)
    message(FATAL_ERROR "the build made no object of usual_test.cpp")
endif()
list(GET objects 0 object)
file(READ ${object} magic LIMIT 4 HEX)
if (magic STREQUAL "4243c0de" OR magic STREQUAL "dec0170b")
    set(bitcode ON)
else()
    set(bitcode OFF)
endif()
if (lto STREQUAL "on" AND CONFIG MATCHES "^(Release|MinSizeRel)$")
    if (NOT bitcode)
        message(FATAL_ERROR "the ${CONFIG} build isn't optimised at link time: ${object} starts with ${magic}")
    endif()
elseif (bitcode)
    message(FATAL_ERROR "the ${CONFIG} build compiles to bitcode: ${object}")
endif()

# nm reads the symbols of the test's program. MSVC's linkers drop such a function by default when they link without
# /DEBUG, and Windows gets no check.
if (NOT CMAKE_HOST_WIN32)
    find_program(NM nm REQUIRED)
    file(GLOB_RECURSE programs ${BINARY}/xyz_usual_test)
    if (NOT programs)
        message(FATAL_ERROR "the build made no xyz_usual_test")
    endif()
    list(GET programs 0 program)
    execute_process(COMMAND ${NM} ${program} RESULT_VARIABLE result OUTPUT_VARIABLE symbols ERROR_VARIABLE errors)
    if (NOT result EQUAL 0 OR NOT symbols MATCHES "main")
        message(FATAL_ERROR "nm can't read the symbols of ${program}:\n${errors}")
    endif()
    if (CONFIG MATCHES "^(Release|MinSizeRel)$" AND symbols MATCHES "XyzUnusedValue")
        message(FATAL_ERROR "the ${CONFIG} build keeps a function that nothing calls")
    elseif (NOT CONFIG MATCHES "^(Release|MinSizeRel)$" AND NOT symbols MATCHES "XyzUnusedValue")
        message(FATAL_ERROR "the ${CONFIG} build drops a function that nothing calls")
    endif()

    # The build version that the linker writes into a Mac program names the oldest macOS that runs it.
    if (BUNDLE AND NOT DEFINED ENV{MACOSX_DEPLOYMENT_TARGET})
        execute_process(COMMAND otool -l ${program} RESULT_VARIABLE result OUTPUT_VARIABLE commands)
        if (NOT result EQUAL 0 OR NOT commands MATCHES "minos 11\\.0\n")
            message(FATAL_ERROR "${program} isn't built for macOS 11.0")
        endif()
    endif()
endif()

if (BUNDLE)
    file(GLOB_RECURSE plists ${BINARY}/xyz_bundle.bundle/Contents/Info.plist)
    if (NOT plists)
        message(FATAL_ERROR "the build made no bundle")
    endif()
    list(GET plists 0 plist)
    cmake_path(GET plist PARENT_PATH contents)
    cmake_path(GET contents PARENT_PATH bundle)

    execute_process(COMMAND codesign --verify --deep --strict ${bundle} RESULT_VARIABLE result)
    if (NOT result EQUAL 0)
        message(FATAL_ERROR "codesign refuses the bundle ${bundle}")
    endif()

    execute_process(COMMAND codesign --display --verbose=2 ${bundle} ERROR_VARIABLE signature OUTPUT_VARIABLE output)
    if (NOT signature MATCHES "Info.plist entries=")
        message(FATAL_ERROR "the bundle's signature doesn't seal its Info.plist:\n${signature}${output}")
    endif()
endif()
