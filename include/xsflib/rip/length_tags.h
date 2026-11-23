// SPDX-License-Identifier: MIT

// The length tags of a rip: the tags `length`, `fade`, `loop_start` and `loop_length` that a mini gets from the timing
// of its sequence (length.h).

#pragma once

#include <optional>
#include <string>

#include "xsflib/psf/psf.h"
#include "xsflib/rip/length.h"

namespace xsflib::rip
{

// The fade of a sequence that ends, in milliseconds. Its length ends at its last sound, and the fade then plays
// silence.
constexpr long long kEndFadeMs = 1000;

// Where the length tags of a mini count from.
enum class LengthFrom
{
    // The first sound: the first sample that isn't 0 (Timing::first_sample_ms). A player that skips the silence at the
    // start of a track starts there.
    kFirstSound,

    // The start of the track, for a ripper whose emulation makes a sample that isn't 0 before its analysis starts. The
    // tags add the time from the start of the track to the start of the analysis. A player counts from the first sample
    // of its emulation that isn't 0, not from the start of the track. Where that sample comes after the start of the
    // track, the player plays the tagged times later by the time to that sample.
    kTrackStart,
};

// The length tags of a mini as PSF times, and the same values in milliseconds.
//
// `length` is "m:ss.mmm". `fade` is a whole number of seconds, such as "7", or seconds with milliseconds, such as
// "7.500". `loop_start` and `loop_length` are "m:ss.mmm" for a loop with a pass, and empty for any other sequence. They
// count from where `length` counts. `length` is at most `loop_start` plus kLengthLoops times `loop_length`. It is less
// in two cases. A loop that would start before the first sound starts at 0:00.000. A loop with no intro whose first
// pass is up to kShortFirstPassMs shorter than the next starts where the analysis starts. The passes in `length` are
// (`length` - `loop_start`) / `loop_length`, rounded up. N passes end at `length` + (N - those passes) * `loop_length`.
// The first pass can be a little longer or shorter than the later ones. Those repeat `loop_length`. The pass to repeat
// in a render is the last `loop_length` before `length`.
//
// `end_ms` is the time from the start of the analysis to the end of the fade, as a player runs the mini. A run that
// measures what the mini reads, such as the coverage of a trimmed library, runs that long.
struct LengthTags
{
    std::string length;
    std::string fade;
    std::string loop_start;
    std::string loop_length;

    long long length_ms = 0;
    long long fade_ms = 0;
    std::optional<LoopPass> loop = std::nullopt;
    long long end_ms = 0;
};

// The length tags of `timing`, counted from `from`. `start_ms` is the time from the start of the track to the start of
// the analysis, for kTrackStart. kFirstSound doesn't use it. Returns nothing under kFirstSound for a timing without
// `first_sample_ms`: the model of the ripper doesn't report its first sample (see MeasureLength).
//
// - A loop: its length, its fade and its pass.
// - A loop without a pass, a steady sequence, or any other timing with a fade: its length and its fade.
// - A sequence that ends: its last sound and kEndFadeMs. A ripper with a better measure of the last sound than the
//   analysis, from the game data for instance, puts it in `length_ms` before the call.
// - A sequence at the limit: the length of the limit, whatever `from`, and its fade.
std::optional<LengthTags> TagsOfTiming(const Timing& timing, LengthFrom from, double start_ms);

// Sets the tags that `lengths` gives in `tags`. Empty loop tags remove `loop_start` and `loop_length` from `tags`.
void SetLengthTags(psf::Tags& tags, const LengthTags& lengths);

} // namespace xsflib::rip
