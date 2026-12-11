# SPDX-License-Identifier: MIT

cmake_minimum_required(VERSION 3.20)
project(xsflib VERSION 1.16.0 LANGUAGES C CXX)

# CMake 3.20 has no PROJECT_IS_TOP_LEVEL. xsflib is the top-level project when the build starts in its folder.
if (CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR)
    set(XSFLIB_TOP_LEVEL ON)
else()
    set(XSFLIB_TOP_LEVEL OFF)
endif()

option(XSFLIB_PSF "Build xsflib::psf and the player framework. They require zlib." ${XSFLIB_TOP_LEVEL})
option(XSFLIB_CLI "Build xsflib::cli. Its FLAC output requires libFLAC." ${XSFLIB_TOP_LEVEL})
option(XSFLIB_DISC_LIBRARIES "Find zlib, Zstandard, liblzma and bzip2 for a library that reads disc images." OFF)
option(XSFLIB_ZSTD "Provide Zstandard alone as xsflib::zstd." OFF)
option(XSFLIB_ZLIB "Provide zlib alone as xsflib::zlib, for xsflib::rom_set." OFF)
option(XSFLIB_TESTS "Build xsflib's tests and register them with CTest." ${XSFLIB_TOP_LEVEL})
option(XSFLIB_INSTALL "Install xsflib, its CMake package and the libraries that it downloaded." OFF)

if (XSFLIB_TOP_LEVEL AND NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

list(APPEND CMAKE_MODULE_PATH ${PROJECT_SOURCE_DIR}/cmake)
include(XsflibDependencies)
include(XsflibTargets)
include(XsflibApps)

# The checks that the tests of xsflib and of the projects that use it share. They're seqlib::testing's checks under
# xsflib's names.
add_library(xsflib_testing INTERFACE)
add_library(xsflib::testing ALIAS xsflib_testing)
target_include_directories(xsflib_testing INTERFACE $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
                                                    $<INSTALL_INTERFACE:include>)
target_compile_features(xsflib_testing INTERFACE cxx_std_20)
target_link_libraries(xsflib_testing INTERFACE seqlib::testing)
set_target_properties(xsflib_testing PROPERTIES EXPORT_NAME testing)
set_property(GLOBAL APPEND PROPERTY XSFLIB_INSTALLED_TARGETS xsflib_testing)

if (XSFLIB_TESTS)
    enable_testing()

    # The CMake helpers: the warnings for each compiler, in script mode, and a project that starts with xsflib_project
    # and its libraries, built with this build's compiler. On macOS, that project's bundle is signed ad hoc.
    add_test(NAME xsflib_cmake_warnings
             COMMAND ${CMAKE_COMMAND} -P ${PROJECT_SOURCE_DIR}/tests/cmake/warning_options_test.cmake)
    set(project_test_arguments "-DBINARY=${PROJECT_BINARY_DIR}/cmake-project-test" "-DGENERATOR=${CMAKE_GENERATOR}"
                               "-DTOOLSET=${CMAKE_GENERATOR_TOOLSET}" "-DPLATFORM=${CMAKE_GENERATOR_PLATFORM}"
                               "-DCONFIG=$<CONFIG>" "-DBUNDLE=${APPLE}")
    if (NOT CMAKE_GENERATOR MATCHES "^(Visual Studio|Xcode)")
        list(APPEND project_test_arguments "-DCOMPILER=${CMAKE_CXX_COMPILER}" "-DMAKE_PROGRAM=${CMAKE_MAKE_PROGRAM}")
    endif()
    add_test(NAME xsflib_cmake_project
             COMMAND ${CMAKE_COMMAND} ${project_test_arguments} -P ${PROJECT_SOURCE_DIR}/tests/cmake/project_test.cmake)

    # The tests that the converters' test functions register, from a project that is configured and not built.
    list(TRANSFORM project_test_arguments REPLACE "^-DBINARY=.*" "-DBINARY=${PROJECT_BINARY_DIR}/cmake-converters-test")
    add_test(NAME xsflib_cmake_converters
             COMMAND ${CMAKE_COMMAND} ${project_test_arguments} -P
                     ${PROJECT_SOURCE_DIR}/tests/cmake/converter_tests_test.cmake)
endif()

# Adds a test (xsflib_add_test) that passes paths to xsflib as UTF-8 strings. On Windows, the test gets the UTF-8
# manifest of the command-line tools. Narrow strings in the test are then UTF-8.
function(xsflib_add_utf8_test name)
    xsflib_add_test(${name} ${ARGN})
    if (TARGET xsflib_${name}_test)
        xsflib_add_utf8_manifest(xsflib_${name}_test)
    endif()
endfunction()

# The runner of a test's checks.
xsflib_add_test(testing_check)

# The tally of the oracle tests and their generator of inputs.
xsflib_add_test(testing_oracle_tally)

# The comparison of two floating-point values within a tolerance.
xsflib_add_test(testing_near)

# The common files: byte order, bounds-checked reads, bytes mapped at an address, bits read from the top, byte ranges,
# ASCII, UTF-8 names, numbers as text, files and their UTF-8 paths, WAV files, SHA-1, SHA-256, memory images, the time
# since a point of the steady clock and exceptions with a kind.
xsflib_add_library(common src/common/files.cpp src/common/sha1.cpp src/common/sha256.cpp src/common/text.cpp
                   src/common/utf8.cpp src/common/utf16.cpp src/common/plain_decimal.cpp src/common/wav.cpp
                   src/common/byte_ranges.cpp)
xsflib_add_test(ascii xsflib::common)
xsflib_add_test(binary xsflib::common)
xsflib_add_test(bits xsflib::common)
xsflib_add_test(byte_ranges xsflib::common)
xsflib_add_test(elapsed xsflib::common)
xsflib_add_test(files xsflib::common)
xsflib_add_test(mapped_bytes xsflib::common)
xsflib_add_test(kind_error xsflib::common)
xsflib_add_test(sha xsflib::common)
xsflib_add_test(text xsflib::common)
xsflib_add_test(utf8 xsflib::common)
xsflib_add_test(utf16 xsflib::common)
xsflib_add_test(samples_sha256 xsflib::common)
xsflib_add_test(testing_write_mode xsflib::common)
xsflib_add_test(testing_records xsflib::common)
xsflib_add_test(testing_capture xsflib::common)
xsflib_add_test(memory_image xsflib::common)
xsflib_add_test(wav xsflib::common seqlib::seqlib)
xsflib_add_test(wav_read xsflib::common seqlib::seqlib)

# The channel log and the WAV writer of play tests.
xsflib_add_test(channel_log xsflib::common)

# The known bugs of a driver and the switch that plays or fixes them.
xsflib_add_test(known_bugs xsflib::common)

# The console of a command-line tool: the arguments in UTF-8, UTF-8 or line-buffered output, and a window that waits
# before it closes. It links nothing but Windows' shell32.
xsflib_add_library(console src/console/console.cpp)
if (WIN32)
    target_link_libraries(xsflib_console PRIVATE shell32) # CommandLineToArgvW
endif()
xsflib_add_test(console xsflib::console)

# The command-line tools: WAV and FLAC output, and the frames of a format's play tool and rip tool. The console comes
# from xsflib::console.
if (XSFLIB_CLI)
    xsflib_add_library(cli src/cli/audio_out.cpp)
    target_link_libraries(xsflib_cli PUBLIC xsflib::common xsflib::console PRIVATE xsflib::flac)
    xsflib_add_utf8_test(audio_out xsflib::cli xsflib::common xsflib::flac)
    if (XSFLIB_PSF)
        xsflib_add_utf8_test(play xsflib::cli xsflib::player)
        xsflib_add_utf8_test(rip_frame xsflib::cli xsflib::rip xsflib::psf)
        xsflib_add_test(cli_args xsflib::cli xsflib::rip xsflib::psf)
    endif()
endif()

# The PSF container: the header, the compressed program, the tags and the variables tag. xsflib::psf_container requires
# no zlib. A reader with a decompressor of its own links only that. xsflib::psf adds zlib's decompressor and writer, and
# the programs of the formats.
xsflib_add_library(psf_container src/psf/container.cpp src/psf/ratio.cpp)
target_link_libraries(xsflib_psf_container PUBLIC xsflib::common)

if (XSFLIB_PSF)
    xsflib_add_library(psf src/psf/psf.cpp src/psf/program.cpp src/psf/streaming.cpp src/psf/descriptor.cpp)
    target_link_libraries(xsflib_psf PUBLIC xsflib::psf_container xsflib::common PRIVATE xsflib::zlib)
    xsflib_add_test(psf xsflib::psf xsflib::zlib)
    xsflib_add_test(psf_set xsflib::psf)
    xsflib_add_test(psf_descriptor xsflib::psf)
    xsflib_add_test(psf_streaming xsflib::psf xsflib::zlib)
endif()

# The player framework: playback with length, fade and seeking (a template on each format's player), and rendering
# ahead on a worker thread.
if (XSFLIB_PSF)
    xsflib_add_library(player src/player/render_ahead.cpp)
    target_link_libraries(xsflib_player PUBLIC xsflib::psf Threads::Threads)
    xsflib_add_test(render_ahead xsflib::player)
    xsflib_add_test(playback xsflib::player)
    xsflib_add_test(album_playback xsflib::player xsflib::rip)

    # A player without kLengthOrigin can't take the settings: the build of tests/length_origin_required.cpp fails with
    # the message of the check.
    if (XSFLIB_TESTS)
        add_executable(xsflib_length_origin_required EXCLUDE_FROM_ALL tests/length_origin_required.cpp)
        target_link_libraries(xsflib_length_origin_required PRIVATE xsflib::player)
        add_test(NAME xsflib_length_origin_required
                 COMMAND ${CMAKE_COMMAND} --build ${PROJECT_BINARY_DIR} --target xsflib_length_origin_required
                         --config $<CONFIG>)
        set_tests_properties(xsflib_length_origin_required PROPERTIES PASS_REGULAR_EXPRESSION "requires kLengthOrigin")
    endif()

    xsflib_add_test(player_base xsflib::player)
    xsflib_add_test(archive_source xsflib::player)
    xsflib_add_test(player_modes xsflib::player)

    # The power-on state of a program run.
    xsflib_add_test(power_on xsflib::player)

    # The helpers for the tests of PSF sets, and the checks of seeks in a whole track.
    xsflib_add_test(testing_sets xsflib::player)
endif()

# Code for rip tools: the names of a rip's files, the inputs' names and output folders, the length analysis and the
# length tags.
xsflib_add_library(rip src/rip/file_names.cpp src/rip/length.cpp src/rip/length_tags.cpp src/rip/tool.cpp)
target_link_libraries(xsflib_rip PUBLIC xsflib::common xsflib::psf_container)
xsflib_add_utf8_test(file_names xsflib::rip)
xsflib_add_test(rip_length xsflib::rip)
xsflib_add_test(rip_length_tags xsflib::rip)
xsflib_add_test(testing_timing xsflib::rip)

# The ROM sets of arcade boards, as ZIP archives or folders of their chips. The reader of ZIP archives requires zlib.
if (TARGET xsflib::zlib)
    xsflib_add_library(rom_set src/rip/rom_set.cpp src/rip/zip.cpp)
    target_link_libraries(xsflib_rom_set PUBLIC xsflib::common PRIVATE xsflib::zlib)
    xsflib_add_test(rom_set xsflib::rom_set)
endif()

# Tests that use locally supplied files, from a local_tests.cmake in a folder of the source tree.
if (XSFLIB_TOP_LEVEL AND XSFLIB_TESTS)
    xsflib_include_local_tests()
endif()

if (XSFLIB_INSTALL)
    include(XsflibInstall)
endif()
