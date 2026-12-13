# SPDX-License-Identifier: MIT

# Stops in xsflib_project with the error about a missing macOS deployment target, in script mode: cmake -P
# deployment_target_test.cmake. The test passes when the output contains the error. The script stands in for a macOS
# build on any system: script mode sets WIN32 and APPLE from the host, and the script replaces them.

include(${CMAKE_CURRENT_LIST_DIR}/../../cmake/XsflibProject.cmake)

unset(WIN32)
unset(MSVC)
set(APPLE 1)
set(CMAKE_CXX_COMPILER_ID AppleClang)
unset(CMAKE_OSX_DEPLOYMENT_TARGET)
xsflib_project(CHECK_COMPILERS NAME xyz PREFIX XYZ)
message(FATAL_ERROR "xsflib_project accepted a macOS build without a deployment target")
