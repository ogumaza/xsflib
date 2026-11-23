# SPDX-License-Identifier: MIT

# Configures and builds the project in project/ with the compiler of the build that runs the test, in script mode:
#
#     cmake -DBINARY=<folder> -DGENERATOR=<generator> [-DTOOLSET=<toolset>] [-DPLATFORM=<platform>]
#           [-DCOMPILER=<C++ compiler>] [-DMAKE_PROGRAM=<program>] [-DCONFIG=<config>] [-DBUNDLE=ON]
#           -P project_test.cmake
#
# With BUNDLE, the bundle that the build signs must pass codesign's strict check, and its signature must seal its
# Info.plist.

include(${CMAKE_CURRENT_LIST_DIR}/configure_project.cmake)
xsflib_configure_test_project(${CMAKE_CURRENT_LIST_DIR}/project)

if (NOT CONFIG)
    set(CONFIG Release)
endif()
execute_process(COMMAND ${CMAKE_COMMAND} --build ${BINARY} --config ${CONFIG} RESULT_VARIABLE result)
if (NOT result EQUAL 0)
    message(FATAL_ERROR "the test project's build failed")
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
