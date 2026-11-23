# SPDX-License-Identifier: MIT

# Installs the headers, the libraries and the CMake package that find_package(xsflib) reads.
#
# A library that CMake downloaded (XsflibDependencies.cmake) installs beside xsflib, with its CMake package: zlib,
# Zstandard, liblzma and libFLAC through their install rules, and bzip2 among xsflib's targets. seqlib's copy in
# externals/seqlib installs the same way. The package's configuration finds those copies in xsflib's prefix, and the
# others as they were found.

# The downloaded libraries build with xsflib, also those that no target of the build links.
if (XSFLIB_FETCHED_TARGETS)
    add_custom_target(xsflib_fetched_dependencies ALL)
    add_dependencies(xsflib_fetched_dependencies ${XSFLIB_FETCHED_TARGETS})
endif()

# The downloaded projects' folders are EXCLUDE_FROM_ALL, and CMake then leaves their install rules out of the parent's.
# Their install scripts run here instead.
foreach (project zlib zstd xz flac)
    if (project IN_LIST XSFLIB_FETCHED_DEPENDENCIES)
        install(SCRIPT ${${project}_BINARY_DIR}/cmake_install.cmake)
    endif()
endforeach()

# flac 1.5.0's package configuration finds Ogg unless an Ogg::ogg target exists, whatever WITH_OGG was. libFLAC is
# built without Ogg (XsflibDependencies.cmake). The installed configuration leaves out the search. Otherwise
# find_package(xsflib) fails on a machine without Ogg's package. flac writes the file at each configure, and the edit
# follows it.
if ("flac" IN_LIST XSFLIB_FETCHED_DEPENDENCIES)
    set(xsflib_flac_config ${flac_BINARY_DIR}/flac-config.cmake)
    file(READ ${xsflib_flac_config} xsflib_config_text)
    string(REPLACE "if(NOT TARGET Ogg::ogg)\n    find_dependency(Ogg)\nendif()\n" "" xsflib_config_text
                   "${xsflib_config_text}")
    if (xsflib_config_text MATCHES "Ogg")
        message(FATAL_ERROR "${xsflib_flac_config} still finds Ogg: the search changed in this version of flac")
    endif()
    file(WRITE ${xsflib_flac_config} "${xsflib_config_text}")
endif()

include(GNUInstallDirs)

# The licence text of each downloaded library. Its install rules leave the text out. The texts: zlib's, Zstandard's BSD
# licence, liblzma's 0BSD licence, bzip2's and libFLAC's BSD licence.
set(xsflib_licence_zlib LICENSE)
set(xsflib_licence_zstd LICENSE)
set(xsflib_licence_xz COPYING.0BSD)
set(xsflib_licence_bzip2 LICENSE)
set(xsflib_licence_flac COPYING.Xiph)
foreach (project zlib zstd xz bzip2 flac)
    if (project IN_LIST XSFLIB_FETCHED_DEPENDENCIES)
        install(FILES ${${project}_SOURCE_DIR}/${xsflib_licence_${project}}
                DESTINATION ${CMAKE_INSTALL_DATADIR}/xsflib/licenses/${project})
    endif()
endforeach()

# bzip2 1.0.8 has no install rules. Its library installs as xsflib::bzip2_library, and its header beside xsflib's.
if ("bzip2" IN_LIST XSFLIB_FETCHED_DEPENDENCIES)
    target_include_directories(xsflib_bzip2_library
                               PUBLIC $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/xsflib/bzip2>)
    set_target_properties(xsflib_bzip2_library PROPERTIES EXPORT_NAME bzip2_library)
    set_property(GLOBAL APPEND PROPERTY XSFLIB_INSTALLED_TARGETS xsflib_bzip2_library)
    install(FILES ${bzip2_SOURCE_DIR}/bzlib.h DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/xsflib/bzip2)
endif()

# The package's configuration finds the same libraries again, with the same options.
if (TARGET PkgConfig::XSFLIB_FLAC)
    set(XSFLIB_FLAC_FROM_PKG_CONFIG ON)
else()
    set(XSFLIB_FLAC_FROM_PKG_CONFIG OFF)
endif()
if (TARGET xsflib::zlib)
    set(XSFLIB_EXPORTS_ZLIB ON)
else()
    set(XSFLIB_EXPORTS_ZLIB OFF)
endif()
xsflib_install_package(xsflib)
