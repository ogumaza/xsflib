// SPDX-License-Identifier: MIT

// The length tags of a rip (see length_tags.h).

#include "xsflib/rip/length_tags.h"

#include <algorithm>
#include <cstdio>
#include <optional>
#include <string>

#include "xsflib/psf/psf.h"
#include "xsflib/rip/length.h"

namespace xsflib::rip
{
namespace
{

// A fade in whole seconds, or in seconds and milliseconds.
std::string FadeText(long long ms)
{
    char text[32];
    if (ms % 1000 == 0)
    {
        std::snprintf(text, sizeof text, "%lld", ms / 1000);
    }
    else
    {
        std::snprintf(text, sizeof text, "%lld.%03lld", ms / 1000, ms % 1000);
    }

    return text;
}

} // namespace

std::optional<LengthTags> TagsOfTiming(const Timing& timing, LengthFrom from, double start_ms)
{
    if (from == LengthFrom::kFirstSound && !timing.first_sample_ms)
    {
        return std::nullopt;
    }

    // The time from where the tags count to the start of the analysis.
    const double offset_ms = from == LengthFrom::kFirstSound ? -static_cast<double>(*timing.first_sample_ms) : start_ms;
    const auto counted = [offset_ms](long long ms)
    {
        return static_cast<long long>(std::max(0.0, static_cast<double>(ms) + offset_ms) + 0.5);
    };

    // A sequence at the limit keeps the length of the limit. A loop that starts before the first sound starts at 0.
    LengthTags tags;
    tags.length_ms = timing.at_limit ? timing.length_ms : counted(timing.length_ms);
    tags.fade_ms = timing.fade_ms > 0 ? timing.fade_ms : kEndFadeMs;
    if (timing.loop)
    {
        tags.loop = LoopPass{.start_ms = counted(timing.loop->start_ms), .length_ms = timing.loop->length_ms};
    }

    const double end_ms = static_cast<double>(tags.length_ms + tags.fade_ms) - offset_ms;
    tags.end_ms = static_cast<long long>(std::max(0.0, end_ms) + 0.5);

    tags.length = psf::FormatTime(tags.length_ms);
    tags.fade = FadeText(tags.fade_ms);
    if (tags.loop)
    {
        tags.loop_start = psf::FormatTime(tags.loop->start_ms);
        tags.loop_length = psf::FormatTime(tags.loop->length_ms);
    }

    return tags;
}

void SetLengthTags(psf::Tags& tags, const LengthTags& lengths)
{
    tags["length"] = lengths.length;
    tags["fade"] = lengths.fade;
    if (lengths.loop_start.empty())
    {
        tags.erase("loop_start");
        tags.erase("loop_length");
    }
    else
    {
        tags["loop_start"] = lengths.loop_start;
        tags["loop_length"] = lengths.loop_length;
    }
}

} // namespace xsflib::rip
