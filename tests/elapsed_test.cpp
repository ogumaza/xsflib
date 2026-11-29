// SPDX-License-Identifier: MIT

// Tests of the time since a point of the steady clock (elapsed.h).

#include "xsflib/elapsed.h"

#include <chrono>

#include "xsflib/testing/check.h"

namespace
{

// A point two seconds back gives at least two seconds, and a point that hasn't come yet gives less than 0.
void TestSecondsSince()
{
    const auto now = std::chrono::steady_clock::now();

    const double past = xsflib::SecondsSince(now - std::chrono::seconds(2));
    const double future = xsflib::SecondsSince(now + std::chrono::hours(1));

    XSFLIB_CHECK(past >= 2.0 && past < 3600.0);
    XSFLIB_CHECK(future < 0.0);
}

} // namespace

int main()
{
    return xsflib::testing::RunTest("elapsed", [] { TestSecondsSince(); });
}
