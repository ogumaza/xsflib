// SPDX-License-Identifier: MIT

// Tests the length tags of a rip (rip/length_tags.h): a loop, a sequence that ends, a steady sequence, a loop whose
// tracks loop at other lengths, a sequence at the limit, a loop that starts before the first sound, a timing without a
// first sample, the form of each tag, the values in milliseconds and the end of a player's run, and the tags in a tag
// map. Each counts from the first sound and from the start of the track. A loop with no intro runs through the length
// analysis and the tags together.

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <utility>

#include "scripted_output.h"
#include "xsflib/psf/psf.h"
#include "xsflib/rip/length.h"
#include "xsflib/rip/length_tags.h"
#include "xsflib/testing/check.h"

namespace
{

namespace rip = xsflib::rip;

using rip::LengthFrom;
using rip::LengthTags;
using rip::LoopPass;
using rip::Timing;

bool Is(const std::optional<LengthTags>& tags, const std::string& length, const std::string& fade,
        const std::string& loop_start = {}, const std::string& loop_length = {})
{
    return tags && tags->length == length && tags->fade == fade && tags->loop_start == loop_start &&
           tags->loop_length == loop_length;
}

// Whether `tags` has these values in milliseconds, and a run that ends at `end_ms`.
bool HasValues(const std::optional<LengthTags>& tags, long long length_ms, long long fade_ms,
               std::optional<LoopPass> loop, long long end_ms)
{
    return tags && tags->length_ms == length_ms && tags->fade_ms == fade_ms && tags->loop == loop &&
           tags->end_ms == end_ms;
}

// A loop whose first sample comes 1.503 s into the analysis. Its pass of 25 s starts 10 s after the first sample. From
// the first sound, the length is the start plus two passes: 1:00. From the start of the track, the time before the
// analysis is added, rounded to the nearest millisecond, and the length is still the start plus two passes. A player
// runs the mini to the end of the fade.
void TestLoop()
{
    const Timing loop = {.length_ms = 61503,
                         .fade_ms = 7000,
                         .first_sample_ms = 1503,
                         .first_sound_ms = 1530,
                         .loop = LoopPass{.start_ms = 11503, .length_ms = 25000}};

    const std::optional<LengthTags> from_sound = rip::TagsOfTiming(loop, LengthFrom::kFirstSound, 2000.6);
    const std::optional<LengthTags> from_start = rip::TagsOfTiming(loop, LengthFrom::kTrackStart, 0.0);
    const std::optional<LengthTags> after_boot = rip::TagsOfTiming(loop, LengthFrom::kTrackStart, 2000.6);

    XSFLIB_CHECK(Is(from_sound, "1:00.000", "7", "0:10.000", "0:25.000"));
    XSFLIB_CHECK(HasValues(from_sound, 60000, 7000, LoopPass{10000, 25000}, 68503));
    XSFLIB_CHECK(Is(from_start, "1:01.503", "7", "0:11.503", "0:25.000"));
    XSFLIB_CHECK(HasValues(from_start, 61503, 7000, LoopPass{11503, 25000}, 68503));
    XSFLIB_CHECK(Is(after_boot, "1:03.504", "7", "0:13.504", "0:25.000"));
    XSFLIB_CHECK(HasValues(after_boot, 63504, 7000, LoopPass{13504, 25000}, 68503));
}

// A sequence that ends: its length at its last sound, to the millisecond, and a fade of 1 s. No loop tags. A player
// runs the mini 1 s past the last sound.
void TestEnd()
{
    const Timing end = {.length_ms = 2934, .fade_ms = 0, .first_sample_ms = 34, .first_sound_ms = 40};

    const std::optional<LengthTags> from_sound = rip::TagsOfTiming(end, LengthFrom::kFirstSound, 0.0);

    XSFLIB_CHECK(Is(from_sound, "0:02.900", "1"));
    XSFLIB_CHECK(HasValues(from_sound, 2900, 1000, std::nullopt, 3934));
    XSFLIB_CHECK(Is(rip::TagsOfTiming(end, LengthFrom::kTrackStart, 0.0), "0:02.934", "1"));
    XSFLIB_CHECK(Is(rip::TagsOfTiming(end, LengthFrom::kTrackStart, 3560.0), "0:06.494", "1"));
}

// A steady sequence (notes held without end) and a loop whose tracks loop at other lengths: their length and fade, and
// no loop tags. A steady sequence fades as its timing gives.
void TestWithoutPass()
{
    const Timing held = {.length_ms = 18969, .fade_ms = 7000, .first_sample_ms = 969};
    const Timing held_short = {.length_ms = 18969, .fade_ms = 2000, .first_sample_ms = 969};
    const Timing tracks = {.length_ms = 95000, .fade_ms = 7000, .first_sample_ms = 0};

    XSFLIB_CHECK(Is(rip::TagsOfTiming(held, LengthFrom::kFirstSound, 0.0), "0:18.000", "7"));
    XSFLIB_CHECK(Is(rip::TagsOfTiming(held, LengthFrom::kTrackStart, 0.0), "0:18.969", "7"));
    XSFLIB_CHECK(Is(rip::TagsOfTiming(held_short, LengthFrom::kFirstSound, 0.0), "0:18.000", "2"));
    XSFLIB_CHECK(Is(rip::TagsOfTiming(tracks, LengthFrom::kFirstSound, 0.0), "1:35.000", "7"));
}

// A sequence at the limit keeps the limit's length from either start, and the fade of a loop. It has no pass. A player
// runs it from its first sample.
void TestLimit()
{
    const Timing limit = {.length_ms = 600000, .fade_ms = 7000, .at_limit = true, .first_sample_ms = 1503};

    const std::optional<LengthTags> from_sound = rip::TagsOfTiming(limit, LengthFrom::kFirstSound, 0.0);

    XSFLIB_CHECK(Is(from_sound, "10:00.000", "7"));
    XSFLIB_CHECK(HasValues(from_sound, 600000, 7000, std::nullopt, 608503));
    XSFLIB_CHECK(Is(rip::TagsOfTiming(limit, LengthFrom::kTrackStart, 3560.0), "10:00.000", "7"));
}

// A pass that starts 2 s before the first sample, such as a loop whose bar starts with a rest: from the first sound the
// loop starts at 0:00.000 with its true pass, and the length keeps the end of the second pass. The length is then less
// than the start plus two passes. From the start of the track the loop tags are the timing's.
void TestPassBeforeFirstSound()
{
    const Timing loop = {.length_ms = 60000,
                         .fade_ms = 7000,
                         .first_sample_ms = 2000,
                         .loop = LoopPass{.start_ms = 0, .length_ms = 30000}};

    XSFLIB_CHECK(Is(rip::TagsOfTiming(loop, LengthFrom::kFirstSound, 0.0), "0:58.000", "7", "0:00.000", "0:30.000"));
    XSFLIB_CHECK(Is(rip::TagsOfTiming(loop, LengthFrom::kTrackStart, 0.0), "1:00.000", "7", "0:00.000", "0:30.000"));
}

// A timing without a first sample, such as one that a ripper builds by hand, gets no tags from the first sound, even at
// the limit. From the start of the track it gets them.
void TestWithoutFirstSample()
{
    const Timing loop = {.length_ms = 61000, .fade_ms = 7000, .first_sound_ms = 1000};
    const Timing limit = {.length_ms = 600000, .fade_ms = 7000, .at_limit = true};

    XSFLIB_CHECK(!rip::TagsOfTiming(loop, LengthFrom::kFirstSound, 0.0));
    XSFLIB_CHECK(!rip::TagsOfTiming(limit, LengthFrom::kFirstSound, 0.0));
    XSFLIB_CHECK(Is(rip::TagsOfTiming(loop, LengthFrom::kTrackStart, 0.0), "1:01.000", "7"));
}

// The form of the tags: `length` and the loop tags as m:ss.mmm with minutes past 59, and `fade` in whole seconds or
// with its milliseconds.
void TestForm()
{
    const Timing long_loop = {.length_ms = 2106000,
                              .fade_ms = 7500,
                              .first_sample_ms = 0,
                              .loop = LoopPass{.start_ms = 6000, .length_ms = 1050000}};
    const Timing long_fade = {.length_ms = 1000, .fade_ms = 13000, .first_sample_ms = 0};

    XSFLIB_CHECK(
        Is(rip::TagsOfTiming(long_loop, LengthFrom::kFirstSound, 0.0), "35:06.000", "7.500", "0:06.000", "17:30.000"));
    XSFLIB_CHECK(Is(rip::TagsOfTiming(long_fade, LengthFrom::kFirstSound, 0.0), "0:01.000", "13"));
}

// SetLengthTags writes the tags into a map. Tags without a pass take out any loop tags that the map held.
void TestSetLengthTags()
{
    xsflib::psf::Tags tags = {{"title", "Title"}, {"loop_start", "0:01.000"}, {"loop_length", "0:02.000"}};
    LengthTags looped_tags;
    looped_tags.length = "1:00.000";
    looped_tags.fade = "7";
    looped_tags.loop_start = "0:10.000";
    looped_tags.loop_length = "0:25.000";
    LengthTags end_tags;
    end_tags.length = "0:02.900";
    end_tags.fade = "1";

    rip::SetLengthTags(tags, looped_tags);
    const xsflib::psf::Tags looped = tags;
    rip::SetLengthTags(tags, end_tags);

    XSFLIB_CHECK(looped == xsflib::psf::Tags({{"title", "Title"},
                                              {"length", "1:00.000"},
                                              {"fade", "7"},
                                              {"loop_start", "0:10.000"},
                                              {"loop_length", "0:25.000"}}));
    XSFLIB_CHECK(tags == xsflib::psf::Tags({{"title", "Title"}, {"length", "0:02.900"}, {"fade", "1"}}));
}

// A model that follows its output and reports its first sample. A script sets each frame's sound, the offset of its
// first sample that isn't 0, and may go round loops.
struct SampleModel : scripted_output::ScriptedOutput<SampleModel>
{
    bool RunFrame()
    {
        sample.reset();

        return ScriptedOutput::RunFrame();
    }

    std::optional<double> FirstSampleMs() const
    {
        return sample;
    }

    std::optional<double> sample;
};

// A loop with no intro, on a model whose frame's commands sound in the same frame. Its pass starts at frame 0. Its
// first sample comes 1 ms into frame 2, and its sound over -72 dB from frame 3. The loop's tags keep its pass: the loop
// starts at 0:00.000, the pass is 300 ms, and the length is the end of the second pass counted from the first sample.
// The length then contains (593 - 0) / 300 passes, rounded up: 2.
void TestLoopWithNoIntro()
{
    SampleModel model;
    model.script = [](SampleModel& m, uint64_t frame)
    {
        m.sound = frame >= 3;
        if (frame >= 2)
        {
            m.sample = 1.0;
        }

        if (frame == 100 || frame == 200)
        {
            m.Loop(0, 0x40);
        }
    };
    rip::LengthRules rules;
    rules.loop_offset = 0;
    rules.sound_offset = 0;
    rules.steady_offset = 0;
    rules.max_frames = 1000;

    const std::optional<Timing> timing = rip::MeasureLength(model, rules);
    const std::optional<LengthTags> tags =
        timing ? rip::TagsOfTiming(*timing, LengthFrom::kFirstSound, 0.0) : std::nullopt;

    XSFLIB_CHECK(timing && timing->first_sample_ms == 7 && timing->first_sound_ms == 9);
    XSFLIB_CHECK(Is(tags, "0:00.593", "7", "0:00.000", "0:00.300"));
}

} // namespace

int main()
{
    const auto tests = []
    {
        TestLoop();
        TestEnd();
        TestWithoutPass();
        TestLimit();
        TestPassBeforeFirstSound();
        TestWithoutFirstSample();
        TestForm();
        TestSetLengthTags();
        TestLoopWithNoIntro();
    };

    return xsflib::testing::RunTest("rip length tags", tests);
}
