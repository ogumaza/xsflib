// SPDX-License-Identifier: MIT

// A test of the test project. xsflib_add_project_test builds it.

#include <version>

// A Debug build checks the preconditions of libc++, the C++ standard library of Apple's Clang, in its fast mode. Other
// builds check none. A Debug build alone leaves NDEBUG undefined. A libc++ older than its hardening modes has no
// checks.
#if defined(_LIBCPP_HARDENING_MODE_FAST) && defined(NDEBUG)
static_assert(_LIBCPP_HARDENING_MODE == _LIBCPP_HARDENING_MODE_NONE, "a build other than Debug checks libc++");
#elif defined(_LIBCPP_HARDENING_MODE_FAST)
static_assert(_LIBCPP_HARDENING_MODE == _LIBCPP_HARDENING_MODE_FAST, "a Debug build doesn't check libc++");
#endif

// A function that nothing calls. A release build drops it, and project_test.cmake checks that.
int XyzUnusedValue();

int XyzUnusedValue()
{
    return 2;
}

int main()
{
    return 0;
}
