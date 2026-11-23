// SPDX-License-Identifier: MIT

// Checks Near (xsflib/testing/near.h): values inside, at and just over the tolerance, both orders of the arguments, a
// tolerance of zero and NaN.

#include <cmath>
#include <limits>

#include "xsflib/testing/check.h"
#include "xsflib/testing/near.h"

namespace
{

void TestNear()
{
    using xsflib::testing::Near;

    const double kNan = std::numeric_limits<double>::quiet_NaN();

    // Inside the tolerance and exactly at it. 0.5 and 0.25 are exact. The difference is exactly the tolerance.
    XSFLIB_CHECK(Near(1.0, 1.1, 0.2));
    XSFLIB_CHECK(Near(1.0, 1.5, 0.5));
    XSFLIB_CHECK(Near(-0.25, 0.25, 0.5));

    // Just over the tolerance.
    XSFLIB_CHECK(!Near(1.0, std::nextafter(1.5, 2.0), 0.5));
    XSFLIB_CHECK(!Near(1.0, 1.5, std::nextafter(0.5, 0.0)));

    // Both orders of the arguments.
    XSFLIB_CHECK(Near(1.5, 1.0, 0.5));
    XSFLIB_CHECK(!Near(std::nextafter(1.5, 2.0), 1.0, 0.5));

    // A tolerance of zero accepts only equal values.
    XSFLIB_CHECK(Near(3.0, 3.0, 0.0));
    XSFLIB_CHECK(!Near(3.0, std::nextafter(3.0, 4.0), 0.0));

    // A NaN in either value is never near.
    XSFLIB_CHECK(!Near(kNan, 1.0, 1e300));
    XSFLIB_CHECK(!Near(1.0, kNan, 1e300));
    XSFLIB_CHECK(!Near(kNan, kNan, 1e300));
}

} // namespace

int main()
{
    const auto tests = []
    {
        TestNear();
    };

    return xsflib::testing::RunTest("testing near", tests);
}
