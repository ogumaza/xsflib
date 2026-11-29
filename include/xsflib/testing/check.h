// SPDX-License-Identifier: MIT

// The checks that the unit tests share. They're the seqlib checks (seqlib/testing/check.h) under xsflib names. A failed
// check is reported and counted, and the test goes on. One run then lists every failure. A failed XSFLIB_REQUIRE also
// returns from the function that contains it. RunTest runs the checks of the main function of a test and gives its exit
// status.

#pragma once

#include <exception>
#include <ostream>

#include "seqlib/testing/check.h"

namespace xsflib::testing
{

using seqlib::testing::Check;
using seqlib::testing::ErrorOf;
using seqlib::testing::failures;
using seqlib::testing::Summary;
using seqlib::testing::Throws;

// Runs `body`, the checks of the main function of a test. Returns the exit status that Summary(name) gives: 0 when
// every check passed and 1 after a failure. An exception that escapes `body` counts as a failure. The message of the
// exception goes to the failure stream before the summary. A body that can't go on fails a check and returns.
template <typename Body>
int RunTest(const char* name, Body body)
{
    try
    {
        body();
    }
    catch (const std::exception& e)
    {
        failures++;
        *seqlib::testing::failure_stream << "exception: " << e.what() << '\n' << std::flush;
    }

    return Summary(name);
}

} // namespace xsflib::testing

// SEQLIB_CHECK under an xsflib name.
#define XSFLIB_CHECK(cond) SEQLIB_CHECK(cond)

// SEQLIB_REQUIRE under an xsflib name. A failed check also returns from the function that contains it. That function
// has to return void. A test checks a count with it before it reads the counted items by their index.
#define XSFLIB_REQUIRE(cond) SEQLIB_REQUIRE(cond)
