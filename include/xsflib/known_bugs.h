// SPDX-License-Identifier: MIT

// The known bugs of a game's sound driver, and the switch that decides whether a run plays them.
//
// A known bug is a fault of the driver that a model or a conversion reproduces. The console's mode plays every known
// bug, because the console plays it. An enhanced mode fixes every known bug. A later setting may play them in any
// mode. Each bug is declared once, as an `inline constexpr KnownBug` in a `known_bugs.h` of the library that models the
// driver. A fault in code that two drivers share is one entry, beside the shared code. No file lists the entries. A
// check reads them from the headers: each id is unique, code asks `Plays()` about each one, and a test names it.
//
// Code that plays a known bug receives a `KnownBugs` value and asks `bugs.Plays(kTheBug)`. It never decides by the mode
// itself: the constructor of KnownBugs is the one place with the rule of the modes.
//
// A fault is a known bug when it passes all four points of this test:
//
// 1. The fault is in the driver's code or tables, or in sound data that the driver plays unchecked. A driver written
//    to the nominal rates of its console (such as 60 frames a second, or a mixing rate of 32,000 Hz) has no fault where
//    the real clock differs. The resolution of a register and a mix of 8 bits aren't faults either.
// 2. Evidence inside the driver shows what the driver means to play: the other entries of the same table, a marker for
//    "none", a missing bound, or a later build of the same driver.
// 3. The same evidence gives what a fix plays. A fix of a pitch plays the nearest setting of the register, not the
//    exact pitch: the resolution of the register belongs to the console.
// 4. A game's data reaches the fault. A fault that no known data reaches is latent and gets no entry until an input
//    turns up.
//
// That the composers heard a fault on the console doesn't make it the driver's design: they heard every known bug. It
// counts where a composer could have tuned a part to the fault by ear. The fix then requires a check of the music
// first. A hang is never a known bug: every mode stops the track with an error.
//
// An enhancement isn't a known bug. More channels, a finer mix and dropped limits belong to the enhanced mode alone,
// and a setting that plays the known bugs keeps them.

#pragma once

#include <cstdint>
#include <string_view>

namespace xsflib
{

// One known bug of a driver. The id is stable and unique across every library, such as "xyz-driver-loop-wrap".
// `console` and `driver` name where the bug is, as the library that models the driver names them. `description` is one
// sentence of interface text: what the driver does, and what the fix plays.
struct KnownBug
{
    std::string_view id;
    std::string_view console;
    std::string_view driver;
    std::string_view description;
};

// How a run treats the known bugs. kFollowMode plays them in the console's mode and fixes them in an enhanced mode.
// kPlay plays them in every mode. kFix fixes them in every mode.
enum class KnownBugSetting : uint8_t
{
    kFollowMode,
    kPlay,
    kFix,
};

// The resolved answer for one run: whether each known bug plays. A default value plays every known bug, as the
// console does.
class KnownBugs
{
public:
    constexpr KnownBugs() = default;

    // The answer of `setting` in a run with an enhanced mode on or off.
    constexpr KnownBugs(KnownBugSetting setting, bool enhanced)
        : plays_(setting == KnownBugSetting::kPlay || (setting == KnownBugSetting::kFollowMode && !enhanced))
    {
    }

    // Whether the run plays `bug` as the driver does. Otherwise the run plays the fix.
    constexpr bool Plays(const KnownBug& bug) const
    {
        static_cast<void>(bug);
        return plays_;
    }

    friend constexpr bool operator==(const KnownBugs&, const KnownBugs&) = default;

private:
    bool plays_ = true;
};

} // namespace xsflib
