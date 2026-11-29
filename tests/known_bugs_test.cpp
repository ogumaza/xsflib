// SPDX-License-Identifier: MIT

// Checks KnownBugs (xsflib/known_bugs.h): a default value plays every known bug, and each setting gives its answer in
// the console's mode and in an enhanced mode.

#include "xsflib/known_bugs.h"

#include "xsflib/testing/check.h"

namespace
{

constexpr xsflib::KnownBug kWrap{
    .id = "xyz-driver-loop-wrap",
    .console = "XYZ",
    .driver = "XYZ driver",
    .description = "The driver wraps a loop's end past 255 frames. The fix plays the loop to its end.",
};

constexpr xsflib::KnownBug kClick{
    .id = "xyz-driver-start-click",
    .console = "XYZ",
    .driver = "XYZ driver",
    .description = "The driver clicks at a start. The fix starts in silence.",
};

// A default value plays every bug, as the console does. Code that receives nothing keeps the driver's output.
void TestDefault()
{
    constexpr xsflib::KnownBugs kBugs;

    static_assert(kBugs.Plays(kWrap));
    XSFLIB_CHECK(kBugs.Plays(kWrap) && kBugs.Plays(kClick));
    XSFLIB_CHECK(kBugs == xsflib::KnownBugs(xsflib::KnownBugSetting::kFollowMode, false));
}

// The table of the modes: the setting has precedence over the mode.
void TestSettings()
{
    using xsflib::KnownBugs;
    using xsflib::KnownBugSetting;

    XSFLIB_CHECK(KnownBugs(KnownBugSetting::kFollowMode, false).Plays(kWrap));
    XSFLIB_CHECK(!KnownBugs(KnownBugSetting::kFollowMode, true).Plays(kWrap));
    XSFLIB_CHECK(KnownBugs(KnownBugSetting::kPlay, false).Plays(kWrap));
    XSFLIB_CHECK(KnownBugs(KnownBugSetting::kPlay, true).Plays(kWrap));
    XSFLIB_CHECK(!KnownBugs(KnownBugSetting::kFix, false).Plays(kWrap));
    XSFLIB_CHECK(!KnownBugs(KnownBugSetting::kFix, true).Plays(kWrap));

    // Every entry gets the same answer from one setting.
    XSFLIB_CHECK(!KnownBugs(KnownBugSetting::kFix, false).Plays(kClick));
    XSFLIB_CHECK(KnownBugs(KnownBugSetting::kPlay, true).Plays(kClick));
}

} // namespace

int main()
{
    const auto tests = []
    {
        TestDefault();
        TestSettings();
    };

    return xsflib::testing::RunTest("known bugs", tests);
}
