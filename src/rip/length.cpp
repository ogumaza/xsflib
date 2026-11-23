// SPDX-License-Identifier: MIT

// The timing helpers of the length analysis (see length.h).

#include "xsflib/rip/length.h"

#include <algorithm>
#include <cstdint>
#include <optional>
#include <vector>

namespace xsflib::rip
{
namespace
{

// The milliseconds of `frames` frames, each `frame_ms` long, to the nearest millisecond.
long long FramesMs(uint64_t frames, double frame_ms)
{
    return static_cast<long long>(static_cast<double>(frames) * frame_ms + 0.5);
}

// The earlier of two first sounds, or nothing when either is missing.
std::optional<long long> Earliest(std::optional<long long> a, std::optional<long long> b)
{
    if (!a || !b)
    {
        return std::nullopt;
    }

    return std::min(*a, *b);
}

} // namespace

Timing EndAt(uint64_t frame, double frame_ms)
{
    return {FramesMs(frame, frame_ms), 0};
}

Timing LoopAt(uint64_t frame, double frame_ms, double fade_ms)
{
    return {FramesMs(frame, frame_ms), static_cast<long long>(fade_ms)};
}

bool KeepsPass(uint64_t pass, double early_ms)
{
    return pass > 0 && early_ms <= static_cast<double>(kShortFirstPassMs);
}

Timing PassesAt(uint64_t frame, uint64_t pass, double frame_ms, double fade_ms)
{
    Timing timing = LoopAt(frame, frame_ms, fade_ms);

    const uint64_t passes = static_cast<uint64_t>(kLengthLoops) * pass;
    const uint64_t early_frames = passes > frame ? passes - frame : 0;
    if (!KeepsPass(pass, static_cast<double>(early_frames) * frame_ms))
    {
        return timing;
    }

    // A loop with no intro whose first pass is a little shorter than the next would start before the analysis. It
    // starts at 0, and keeps its pass.
    const long long pass_ms = FramesMs(pass, frame_ms);
    timing.loop = LoopPass{.start_ms = std::max(timing.length_ms - kLengthLoops * pass_ms, 0LL), .length_ms = pass_ms};

    return timing;
}

LengthRules WithLongLimit(const LengthRules& rules)
{
    LengthRules long_rules = rules;
    long_rules.max_frames =
        static_cast<uint64_t>(static_cast<double>(rules.max_frames) * (kLongLimitMs / rules.max_ms));

    return long_rules;
}

std::optional<Timing> TimingOfPiece(const std::vector<std::optional<Timing>>& timings)
{
    const auto missing = [](const std::optional<Timing>& timing)
    {
        return !timing;
    };
    if (timings.empty() || std::ranges::any_of(timings, missing))
    {
        return std::nullopt;
    }

    std::optional<Timing> piece;
    for (const std::optional<Timing>& timing : timings)
    {
        if (timing->silent)
        {
            continue;
        }

        if (!piece)
        {
            piece = timing;
            continue;
        }

        piece->length_ms = std::max(piece->length_ms, timing->length_ms);
        piece->fade_ms = std::max(piece->fade_ms, timing->fade_ms);
        piece->at_limit = piece->at_limit || timing->at_limit;
        piece->first_sample_ms = Earliest(piece->first_sample_ms, timing->first_sample_ms);
        piece->first_sound_ms = Earliest(piece->first_sound_ms, timing->first_sound_ms);
        if (piece->loop != timing->loop)
        {
            piece->loop.reset();
        }
    }

    return piece ? piece : timings.front();
}

} // namespace xsflib::rip
