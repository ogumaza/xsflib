// SPDX-License-Identifier: MIT

// Checks CheckTiming (xsflib/testing/timing.h): which timings pass, and the message of a timing that fails.

#include <optional>
#include <string>

#include "inner_test.h"
#include "xsflib/rip/length.h"
#include "xsflib/testing/check.h"
#include "xsflib/testing/timing.h"

using inner_test::StatusOf;

namespace
{

void TestCheckTiming()
{
    using xsflib::testing::CheckTiming;

    const std::optional<xsflib::rip::Timing> loop = xsflib::rip::Timing{.length_ms = 1000, .fade_ms = 7000};
    const std::optional<xsflib::rip::Timing> silent = xsflib::rip::Timing{.silent = true};
    std::string output;

    // A length at either end of the range passes.
    XSFLIB_CHECK(StatusOf([&] { CheckTiming("loop", loop, 1000, 1010, 7000); }, output) == 0);
    XSFLIB_CHECK(StatusOf([&] { CheckTiming("loop", loop, 990, 1000, 7000); }, output) == 0);
    XSFLIB_CHECK(StatusOf([&] { CheckTiming("silent", silent, 0, 0, 0, true); }, output) == 0);

    // A length outside the range, another fade or another silence fails. The message gives the timing.
    XSFLIB_CHECK(StatusOf([&] { CheckTiming("short", loop, 1001, 1010, 7000); }, output) == 1);
    XSFLIB_CHECK(output.find("CHECK failed: short (1000 ms, fade 7000 ms)\n") != std::string::npos);
    XSFLIB_CHECK(StatusOf([&] { CheckTiming("fade", loop, 990, 1010, 1000); }, output) == 1);
    XSFLIB_CHECK(StatusOf([&] { CheckTiming("sounds", silent, 0, 0, 0); }, output) == 1);
    XSFLIB_CHECK(output.find("CHECK failed: sounds (0 ms, fade 0 ms, silent)\n") != std::string::npos);

    // No timing fails.
    XSFLIB_CHECK(StatusOf([] { CheckTiming("missing", std::nullopt, 0, 0, 0); }, output) == 1);
    XSFLIB_CHECK(output.find("CHECK failed: missing (none)\n") != std::string::npos);
}

} // namespace

int main()
{
    const auto tests = []
    {
        TestCheckTiming();
    };

    return xsflib::testing::RunTest("testing timing", tests);
}
