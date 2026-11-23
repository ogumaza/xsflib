// SPDX-License-Identifier: MIT

// Runs a test body inside a test, for the tests of xsflib::testing: the exit status that RunTest gives and what it
// writes.

#pragma once

#include <string>

#include "xsflib/testing/check.h"

namespace inner_test
{

// The exit status that RunTest gives for `body`, as the test "inner". `output` gets what RunTest writes. The failures
// in `body` don't count among the failures of the calling test. RunTest's output doesn't reach the output of that test.
template <typename Body>
int StatusOf(Body body, std::string& output)
{
    int status = 0;
    output = seqlib::testing::Capture([&] { status = xsflib::testing::RunTest("inner", body); }).text;

    return status;
}

} // namespace inner_test
