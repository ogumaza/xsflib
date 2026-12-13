# SPDX-License-Identifier: MIT

# The oldest macOS that a Mac build runs on: macOS 11.0, the first release for Apple Silicon. CMake reads the deployment
# target at the first project(). A top-level CMakeLists.txt therefore includes this file before that call:
#
#     cmake_minimum_required(VERSION 3.20)
#     include(externals/xsflib/cmake/XsflibDeploymentTarget.cmake OPTIONAL)
#     project(xyz ...)
#
# Without a deployment target, the compiler and the linker build for the macOS of the SDK. The programs then refuse to
# start on any older macOS. xsflib_project stops a Mac build that has none. OPTIONAL lets a clone without its submodules
# reach the project's message about them. The file sets 11.0 when the cache has no value. A value on the command line,
# or in MACOSX_DEPLOYMENT_TARGET at the first configure of a build folder, takes its place. An empty value counts as
# none. The file sets nothing in a project that another project adds: the top-level project decides.
if (NOT CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    return()
endif()

if (CMAKE_HOST_APPLE AND NOT CMAKE_OSX_DEPLOYMENT_TARGET AND NOT DEFINED ENV{MACOSX_DEPLOYMENT_TARGET})
    set(CMAKE_OSX_DEPLOYMENT_TARGET 11.0 CACHE STRING "The oldest macOS that the programs run on" FORCE)
endif()
