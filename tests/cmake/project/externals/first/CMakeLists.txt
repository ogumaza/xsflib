# SPDX-License-Identifier: MIT

# A library that the test project adds. It records its name, the value of XYZ_FEATURE and its options.
set_property(GLOBAL APPEND PROPERTY XYZ_ADDED "first:${XYZ_FEATURE}")

# The options that the folder took from the project, for the check that the libraries come after them.
get_directory_property(options COMPILE_OPTIONS)
set_property(GLOBAL PROPERTY XYZ_FIRST_COMPILE_OPTIONS "${options}")
get_directory_property(options LINK_OPTIONS)
set_property(GLOBAL PROPERTY XYZ_FIRST_LINK_OPTIONS "${options}")
