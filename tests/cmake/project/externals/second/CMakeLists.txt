# SPDX-License-Identifier: MIT

# A library that the test project adds. It records its name and the value of XYZ_FEATURE.
set_property(GLOBAL APPEND PROPERTY XYZ_ADDED "second:${XYZ_FEATURE}")
