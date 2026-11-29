// SPDX-License-Identifier: MIT

// Checks RunTest (xsflib/testing/check.h): the exit status and the output of a test whose checks pass, fail or throw.

#include <stdexcept>
#include <string>

#include "inner_test.h"
#include "xsflib/testing/check.h"

using inner_test::StatusOf;

namespace
{

void TestRunTest()
{
    std::string output;

    XSFLIB_CHECK(StatusOf([] { XSFLIB_CHECK(1 + 1 == 2); }, output) == 0);
    XSFLIB_CHECK(output == "inner tests passed\n");

    // A failed check fails the test. The check's message comes before the count.
    XSFLIB_CHECK(StatusOf([] { XSFLIB_CHECK(1 + 1 == 3); }, output) == 1);
    XSFLIB_CHECK(output.find("CHECK failed: 1 + 1 == 3\n1 check(s) failed\n") != std::string::npos);

    // An exception fails the test too, after the checks before it.
    const auto throws = []
    {
        XSFLIB_CHECK(1 + 1 == 3);
        throw std::runtime_error("bad input");
    };

    XSFLIB_CHECK(StatusOf(throws, output) == 1);
    XSFLIB_CHECK(output.find("CHECK failed: 1 + 1 == 3\nexception: bad input\n2 check(s) failed\n") !=
                 std::string::npos);
}

// Throws is seqlib's check under the xsflib name: whether a call throws an exception of a type.
void TestThrows()
{
    const auto throws = []
    {
        throw std::invalid_argument("bad input");
    };

    XSFLIB_CHECK(xsflib::testing::Throws(throws));
    XSFLIB_CHECK(xsflib::testing::Throws<std::invalid_argument>(throws));
    XSFLIB_CHECK(!xsflib::testing::Throws<std::out_of_range>([] {}));
    XSFLIB_CHECK(!xsflib::testing::Throws([] {}));
}

} // namespace

int main()
{
    const auto tests = []
    {
        TestRunTest();
        TestThrows();
    };

    return xsflib::testing::RunTest("testing check", tests);
}
