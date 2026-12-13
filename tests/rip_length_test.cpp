// SPDX-License-Identifier: MIT

// Tests the length analysis (rip/length.h) on a scripted model: the timing helpers, loops and their passes, the first
// sound, other tracks that hold the fade back, a loop with no sound after its first pass, a sequence that never sounds,
// the ends, the busy silence, the limit and the long limit, a steady sequence and its fade, ringing effects, a failing
// frame, the rules that differ between models, and a model that follows only its output.

#include <cstddef>
#include <cstdint>
#include <functional>
#include <new>
#include <optional>
#include <stdexcept>
#include <utility>
#include <vector>

#include "scripted_output.h"
#include "xsflib/rip/length.h"
#include "xsflib/testing/check.h"

using namespace xsflib::testing;

namespace
{

namespace rip = xsflib::rip;

// A model whose frames a script sets up. The script runs at the start of each frame and may go round loops. The model
// has one voice. The script may play it.
struct ScriptedModel : scripted_output::ScriptedOutput<ScriptedModel>
{
    bool RunFrame()
    {
        if (fail_at && frames == *fail_at)
        {
            return false;
        }

        return ScriptedOutput::RunFrame();
    }

    bool Ringing() const
    {
        return ringing;
    }

    std::size_t VoiceCount() const
    {
        return voices.size();
    }

    rip::VoicePlace Voice(std::size_t i) const
    {
        return voices[i];
    }

    bool Active() const
    {
        return active;
    }

    bool Settled() const
    {
        return settled;
    }

    bool Stuck() const
    {
        return stuck;
    }

    bool Moving() const
    {
        return moving;
    }

    uint64_t ChangedAt() const
    {
        return changed_at;
    }

    bool Busy() const
    {
        return busy;
    }

    bool ChannelsChanging() const
    {
        return changing;
    }

    int ActiveChannels() const
    {
        return channels;
    }

    std::optional<uint64_t> fail_at;

    bool ringing = false;
    bool active = true;
    bool settled = false;
    bool stuck = false;
    bool moving = false;
    bool busy = true;
    bool changing = false;
    uint64_t changed_at = 0;
    int channels = 1;
    std::vector<rip::VoicePlace> voices = {rip::VoicePlace{}};
};

// The rules of a model whose frame's commands sound in the same frame: offsets of 0, and an end at the last sound.
rip::LengthRules SameFrameRules()
{
    rip::LengthRules rules;
    rules.loop_offset = 0;
    rules.sound_offset = 0;
    rules.steady_offset = 0;
    rules.end_at_idle_start = false;

    return rules;
}

bool Is(const std::optional<rip::Timing>& timing, long long length_ms, long long fade_ms, bool silent = false)
{
    return timing && timing->length_ms == length_ms && timing->fade_ms == fade_ms && timing->silent == silent;
}

// Whether `timing` has a loop whose pass starts at `start_ms` and lasts `length_ms`.
bool HasPass(const std::optional<rip::Timing>& timing, long long start_ms, long long length_ms)
{
    return timing && timing->loop == rip::LoopPass{.start_ms = start_ms, .length_ms = length_ms};
}

// Whether `timing` has no loop's pass.
bool HasNoPass(const std::optional<rip::Timing>& timing)
{
    return timing && !timing->loop;
}

// The timing of the sequence that `script` plays with `rules`. With `frames`, also the frames the analysis ran.
std::optional<rip::Timing> Measure(const std::function<void(ScriptedModel&, uint64_t)>& script,
                                   const rip::LengthRules& rules = {}, uint64_t* frames = nullptr)
{
    ScriptedModel model;
    model.script = script;
    const std::optional<rip::Timing> timing = rip::MeasureLength(model, rules);

    if (frames)
    {
        *frames = model.frames;
    }

    return timing;
}

// 5 ms frames end at the last sound, with no fade. 3 ms frames loop and then fade over 7 s. The length is rounded to
// the nearest millisecond. A loop with its passes has the length of the same loop without them. Its pass's start is the
// length less two passes. A pass whose start would come before 0 starts at 0 and keeps its length.
void TestTimings()
{
    const rip::Timing end = rip::EndAt(100, 5.0);
    const rip::Timing loop = rip::LoopAt(333, 3.0, 7000.0);
    const rip::Timing passes = rip::PassesAt(333, 111, 3.0, 7000.0);
    const rip::Timing intro = rip::PassesAt(300, 100, 16.75, 7000.0);
    const rip::Timing rounded = rip::PassesAt(2, 1, 2.5, 7000.0);

    XSFLIB_CHECK(end.length_ms == 500 && end.fade_ms == 0 && !end.silent && !end.loop);
    XSFLIB_CHECK(loop.length_ms == 999 && loop.fade_ms == 7000 && !loop.loop);
    XSFLIB_CHECK(rip::EndAt(1, 2.5).length_ms == 3);
    XSFLIB_CHECK(passes.length_ms == 999 && passes.fade_ms == 7000 && HasPass(passes, 333, 333));
    XSFLIB_CHECK(intro.length_ms == 5025 && HasPass(intro, 1675, 1675));
    XSFLIB_CHECK(rounded.length_ms == 5 && HasPass(rounded, 0, 3));
}

// PassesAt keeps a pass only where KeepsPass does: a pass that takes time, whose passes start at most
// kShortFirstPassMs before the analysis. A loop that it refuses has LoopAt's timing. 1 ms frames and a pass of 1,000
// frames: a loop of 1,950 frames starts its passes 50 ms early, and one of 1,949 frames 51 ms early.
void TestPassesAtGuard()
{
    const rip::Timing edge = rip::PassesAt(1950, 1000, 1.0, 7000.0);
    const rip::Timing past_edge = rip::PassesAt(1949, 1000, 1.0, 7000.0);
    const rip::Timing no_time = rip::PassesAt(100, 0, 3.0, 7000.0);

    XSFLIB_CHECK(edge.length_ms == 1950 && HasPass(edge, 0, 1000));
    XSFLIB_CHECK(past_edge.length_ms == 1949 && past_edge.fade_ms == 7000 && !past_edge.loop);
    XSFLIB_CHECK(no_time.length_ms == 300 && no_time.fade_ms == 7000 && !no_time.loop);

    XSFLIB_CHECK(rip::KeepsPass(1, 50.0) && rip::KeepsPass(1, 0.0) && rip::KeepsPass(1, -10.0));
    XSFLIB_CHECK(!rip::KeepsPass(1, 50.5) && !rip::KeepsPass(0, 0.0));
}

// Sequences that play together end with the latest of them and fade as the longest fade. A silent sequence doesn't
// count unless all are silent. A sequence without a timing leaves the piece without one.
void TestTimingOfPiece()
{
    const rip::Timing short_loop = {.length_ms = 1000, .fade_ms = 10000};
    const rip::Timing long_end = {.length_ms = 5000, .fade_ms = 0};
    const rip::Timing silent = {.length_ms = 9000, .fade_ms = 20000, .silent = true};

    const std::optional<rip::Timing> piece = rip::TimingOfPiece({silent, short_loop, long_end});
    XSFLIB_CHECK(piece && piece->length_ms == 5000 && piece->fade_ms == 10000 && !piece->silent);

    const rip::Timing short_silent = {.length_ms = 2000, .silent = true};
    const std::optional<rip::Timing> quiet = rip::TimingOfPiece({silent, short_silent});
    XSFLIB_CHECK(quiet && quiet->length_ms == 9000 && quiet->fade_ms == 20000 && quiet->silent);

    const std::optional<rip::Timing> alone = rip::TimingOfPiece({short_loop});
    XSFLIB_CHECK(alone && alone->length_ms == 1000 && alone->fade_ms == 10000);

    // Each first sound of the piece is the earliest of the sequences that sound. A first sound that one of them is
    // missing is missing from the piece. The piece keeps a pass that every sequence that sounds has. A silent
    // sequence's first sounds and pass don't count.
    const rip::LoopPass pass = {.start_ms = 200, .length_ms = 400};
    const rip::Timing first = {
        .length_ms = 1000, .fade_ms = 7000, .first_sample_ms = 25, .first_sound_ms = 30, .loop = pass};
    const rip::Timing second = {
        .length_ms = 1000, .fade_ms = 7000, .first_sample_ms = 15, .first_sound_ms = 20, .loop = pass};
    const rip::Timing other = {
        .length_ms = 1000, .fade_ms = 7000, .first_sample_ms = 5, .first_sound_ms = 10, .loop = rip::LoopPass{0, 500}};
    const rip::Timing quiet_pass = {
        .silent = true, .first_sample_ms = 1, .first_sound_ms = 5, .loop = rip::LoopPass{0, 500}};

    const std::optional<rip::Timing> same = rip::TimingOfPiece({first, quiet_pass, second});
    const std::optional<rip::Timing> differ = rip::TimingOfPiece({first, other});
    const std::optional<rip::Timing> with_end = rip::TimingOfPiece({first, long_end});

    XSFLIB_CHECK(same && same->first_sample_ms == 15 && same->first_sound_ms == 20 && HasPass(same, 200, 400));
    XSFLIB_CHECK(differ && differ->first_sample_ms == 5 && differ->first_sound_ms == 10 && HasNoPass(differ));
    XSFLIB_CHECK(with_end && with_end->length_ms == 5000 && HasNoPass(with_end));
    XSFLIB_CHECK(with_end && !with_end->first_sample_ms && !with_end->first_sound_ms);

    XSFLIB_CHECK(!rip::TimingOfPiece({short_loop, std::nullopt}));
    XSFLIB_CHECK(!rip::TimingOfPiece({}));

    // A piece is at the limit when a sequence that sounds is. A silent one at the limit doesn't count.
    const rip::Timing limit = {.length_ms = 600000, .fade_ms = 10000, .at_limit = true};
    const rip::Timing silent_limit = {.length_ms = 500, .silent = true, .at_limit = true};

    const std::optional<rip::Timing> limited = rip::TimingOfPiece({short_loop, limit});
    const std::optional<rip::Timing> unlimited = rip::TimingOfPiece({short_loop, silent_limit});

    XSFLIB_CHECK(limited && limited->length_ms == 600000 && limited->at_limit);
    XSFLIB_CHECK(unlimited && unlimited->length_ms == 1000 && !unlimited->at_limit);
}

void TestLoops()
{
    // Track 0 goes round at frames 100 and 200. The loop's point is the end of frame 200 with the default offset, and
    // its start with the same-frame rules. Its pass is 100 frames, and starts one frame in with the default offset.
    const auto twice = [](ScriptedModel& m, uint64_t frame)
    {
        m.sound = true;

        if (frame == 100 || frame == 200)
        {
            m.Loop(0, 0x40);
        }
    };

    const std::optional<rip::Timing> twice_timing = Measure(twice);
    const std::optional<rip::Timing> twice_same_frame = Measure(twice, SameFrameRules());

    XSFLIB_CHECK(Is(twice_timing, 603, 7000) && HasPass(twice_timing, 3, 300) && twice_timing->first_sound_ms == 0);
    XSFLIB_CHECK(!twice_timing->first_sample_ms); // the model doesn't report its first sample
    XSFLIB_CHECK(Is(twice_same_frame, 600, 7000) && HasPass(twice_same_frame, 0, 300));

    // A model whose loop takes effect two frames after its frame, and whose commands sound from the next frame: the
    // pass starts at the end of frame 101.
    rip::LengthRules late_loop;
    late_loop.loop_offset = 2;

    const std::optional<rip::Timing> late_loop_timing = Measure(twice, late_loop);

    XSFLIB_CHECK(Is(late_loop_timing, 606, 7000) && HasPass(late_loop_timing, 6, 300));
}

// Loops that don't repeat one loop of one track, and loops before the first sound.
void TestLoopsThatDontCount()
{
    // A loop of another track, or of another target, starts the count again.
    const auto others = [](ScriptedModel& m, uint64_t frame)
    {
        m.sound = true;

        if (frame == 100 || frame == 200 || frame == 300)
        {
            m.Loop(0, 0x40);
        }

        if (frame == 150)
        {
            m.Loop(1, 0x40);
        }

        if (frame == 250)
        {
            m.Loop(0, 0x80);
        }
    };
    ScriptedModel model;
    model.script = others;
    rip::LengthRules rules;
    rules.max_frames = 1000;

    const std::optional<rip::Timing> no_two = rip::MeasureLength(model, rules);
    XSFLIB_CHECK(Is(no_two, 600000, 7000) && no_two->at_limit &&
                 HasNoPass(no_two)); // no two passes of one loop in a row

    // Loops before the first sound don't count. The first sound starts at frame 50. The pass of 10 frames ends at the
    // end of frame 70.
    const auto late = [](ScriptedModel& m, uint64_t frame)
    {
        m.sound = frame >= 50;

        if (frame == 10 || frame == 20 || frame == 60 || frame == 70)
        {
            m.Loop(0, 0x40);
        }
    };

    const std::optional<rip::Timing> late_timing = Measure(late);
    XSFLIB_CHECK(Is(late_timing, 213, 7000) && HasPass(late_timing, 153, 30) && late_timing->first_sound_ms == 150);
}

void TestUnevenPasses()
{
    // A first counted pass shorter than the second, as when a track starts inside its loop, gives no pass. So do two
    // passes in one frame. The loops count after the first sound at frame 50: frames 60 and 200.
    const auto short_first = [](ScriptedModel& m, uint64_t frame)
    {
        m.sound = frame >= 50;

        if (frame == 60 || frame == 200)
        {
            m.Loop(0, 0x40);
        }
    };
    const auto same_frame = [](ScriptedModel& m, uint64_t frame)
    {
        m.sound = true;

        if (frame == 100)
        {
            m.Loop(0, 0x40);
            m.Loop(0, 0x40);
        }
    };

    const std::optional<rip::Timing> short_first_timing = Measure(short_first);
    const std::optional<rip::Timing> same_frame_timing = Measure(same_frame, SameFrameRules());

    XSFLIB_CHECK(Is(short_first_timing, 603, 7000) && HasNoPass(short_first_timing));
    XSFLIB_CHECK(Is(same_frame_timing, 300, 7000) && HasNoPass(same_frame_timing));
}

// A script that sounds from its start and loops `track` at frames `first` and `second`.
std::function<void(ScriptedModel&, uint64_t)> LoopsAt(uint64_t first, uint64_t second, int track = 0)
{
    return [first, second, track](ScriptedModel& m, uint64_t frame)
    {
        m.sound = true;

        if (frame == first || frame == second)
        {
            m.Loop(track, 0x40);
        }
    };
}

// The rules of a model whose frame's commands sound in the same frame, with frames `frame_ms` long.
rip::LengthRules SameFrameRules(double frame_ms)
{
    rip::LengthRules rules = SameFrameRules();
    rules.frame_ms = frame_ms;

    return rules;
}

// Loops with no intro whose first pass is shorter than the next: two passes would start before the analysis. Up to
// kShortFirstPassMs early, the pass starts at 0 and keeps its length, and the length is the analysis's. More than that
// early, the loop has no pass. With the same-frame rules, loops at frames F and S give a pass of S - F frames and two
// passes that start S - 2F frames early.
void TestShortFirstPass()
{
    // 3 ms frames, one frame and two frames early.
    const std::optional<rip::Timing> one_frame = Measure(LoopsAt(100, 201), SameFrameRules());
    const std::optional<rip::Timing> two_frames = Measure(LoopsAt(100, 202), SameFrameRules());

    XSFLIB_CHECK(Is(one_frame, 603, 7000) && HasPass(one_frame, 0, 303));
    XSFLIB_CHECK(Is(two_frames, 606, 7000) && HasPass(two_frames, 0, 306));

    // 1 ms frames and a pass of 1,000 ms: 50 ms early is the edge, and 51 ms early gives no pass.
    const std::optional<rip::Timing> edge = Measure(LoopsAt(950, 1950), SameFrameRules(1.0));
    const std::optional<rip::Timing> past_edge = Measure(LoopsAt(949, 1949), SameFrameRules(1.0));

    XSFLIB_CHECK(Is(edge, 1950, 7000) && HasPass(edge, 0, 1000));
    XSFLIB_CHECK(Is(past_edge, 1949, 7000) && HasNoPass(past_edge));

    // 16 ms frames and a pass of 100 frames: three frames early (48 ms) keep the pass, four (64 ms) don't.
    const std::optional<rip::Timing> three_frames = Measure(LoopsAt(97, 197), SameFrameRules(16.0));
    const std::optional<rip::Timing> four_frames = Measure(LoopsAt(96, 196), SameFrameRules(16.0));

    XSFLIB_CHECK(Is(three_frames, 3152, 7000) && HasPass(three_frames, 0, 1600));
    XSFLIB_CHECK(Is(four_frames, 3136, 7000) && HasNoPass(four_frames));
}

// A scripted model that reports the first sample that isn't 0 in each frame, as an offset from the frame's start.
struct SampleModel : ScriptedModel
{
    std::optional<double> FirstSampleMs() const
    {
        // The frame just run, and the offset of its first sample. Each later frame gives a larger offset.
        const uint64_t frame = frames - 1;
        if (frame < sample_frame)
        {
            return std::nullopt;
        }

        return sample_offset_ms + static_cast<double>(frame - sample_frame);
    }

    uint64_t sample_frame = 0;
    double sample_offset_ms = 0.0;
};

// The first sample that isn't 0 comes 1.5 ms into frame 10, before the sound passes -72 dB in frame 20. The timing has
// both: the sample rounded to the millisecond, and the start of the frame over -72 dB. The first frame with a sample
// that isn't 0 gives it, not the later ones.
void TestFirstSample()
{
    SampleModel model;
    model.script = [](ScriptedModel& m, uint64_t frame)
    {
        m.sound = frame >= 20 && frame < 50;
        m.busy = frame < 50;
    };
    model.sample_frame = 10;
    model.sample_offset_ms = 1.5;

    const std::optional<rip::Timing> timing = rip::MeasureLength(model, rip::LengthRules{});

    XSFLIB_CHECK(Is(timing, 150, 0) && timing->first_sample_ms == 32 && timing->first_sound_ms == 60);
}

// A scripted model whose other tracks loop at other lengths. They have looped twice once frame `others_at` has run.
struct OthersModel : ScriptedModel
{
    bool OthersLooped(int track) const
    {
        asked_for = track;

        return frames > others_at;
    }

    uint64_t others_at = 0;
    mutable int asked_for = -1; // the track whose loops count, as MeasureLength last gave it
};

void TestOthersLooped()
{
    // Track 1 goes round at frames 100 and 200. Other tracks that loop for the second time in frame 350 move the loop's
    // point to the end of frame 350, or its start with the same-frame rules. No pass of track 1 gives that length.
    // Others that looped before frame 200 leave it at frame 200, with track 1's pass.
    OthersModel late;
    late.script = LoopsAt(100, 200, 1);
    late.others_at = 350;
    OthersModel late_same_frame;
    late_same_frame.script = LoopsAt(100, 200, 1);
    late_same_frame.others_at = 350;
    OthersModel early;
    early.script = LoopsAt(100, 200, 1);
    early.others_at = 150;

    const std::optional<rip::Timing> late_timing = rip::MeasureLength(late, rip::LengthRules{});
    const std::optional<rip::Timing> late_same_frame_timing = rip::MeasureLength(late_same_frame, SameFrameRules());
    const std::optional<rip::Timing> early_timing = rip::MeasureLength(early, rip::LengthRules{});

    XSFLIB_CHECK(Is(late_timing, 1053, 7000) && late.asked_for == 1 && HasNoPass(late_timing));
    XSFLIB_CHECK(Is(late_same_frame_timing, 1050, 7000) && HasNoPass(late_same_frame_timing));
    XSFLIB_CHECK(Is(early_timing, 603, 7000) && HasPass(early_timing, 3, 300));

    // The same after an intro of 900 frames: track 1 goes round at frames 1000 and 1100, and the others loop for the
    // second time in frame 1150. The fade starts at the end of frame 1150, with no pass.
    const auto intro = [](ScriptedModel& m, uint64_t frame)
    {
        m.sound = true;

        if (frame == 1000 || frame == 1100)
        {
            m.Loop(1, 0x40);
        }
    };
    OthersModel held;
    held.script = intro;
    held.others_at = 1150;

    const std::optional<rip::Timing> held_timing = rip::MeasureLength(held, rip::LengthRules{});

    XSFLIB_CHECK(Is(held_timing, 3453, 7000) && HasNoPass(held_timing));

    // Track 1's loop is held back from frame 200. Track 2 then goes round at frames 230 and 330. That starts the count
    // again. The others have looped by then. Track 2's loop has its pass of 100 frames.
    const auto moves_on = [](ScriptedModel& m, uint64_t frame)
    {
        m.sound = true;

        if (frame == 100 || frame == 200)
        {
            m.Loop(1, 0x40);
        }

        if (frame == 230 || frame == 330)
        {
            m.Loop(2, 0x40);
        }
    };
    OthersModel moved;
    moved.script = moves_on;
    moved.others_at = 250;

    const std::optional<rip::Timing> moved_timing = rip::MeasureLength(moved, rip::LengthRules{});

    XSFLIB_CHECK(Is(moved_timing, 993, 7000) && HasPass(moved_timing, 393, 300));
}

// An OthersModel that also reports the last passes of the tracks that held the fade back.
struct OthersPassModel : OthersModel
{
    std::optional<rip::PassRange> OthersPass(int track) const
    {
        passes_for = track;

        return others_pass;
    }

    std::optional<rip::PassRange> others_pass;
    mutable int passes_for = -1; // the track whose loops count, as MeasureLength last gave it
};

void TestOthersPass()
{
    // Track 1 goes round at frames 100 and 200, a pass of 100 frames (300 ms). The others loop for the second time in
    // frame 210 and hold the fade back to the end of frame 210 (633 ms). Passes of 95 to 110 frames are within 50 ms of
    // track 1's pass: the loop keeps it, and starts two passes before the end of the length. Passes up to 120 frames
    // (60 ms more) are not, and the loop has no pass. The length is the same in each case.
    const auto measure = [](uint64_t others_at, std::optional<rip::PassRange> others_pass, int* passes_for)
    {
        OthersPassModel model;
        model.script = LoopsAt(100, 200, 1);
        model.others_at = others_at;
        model.others_pass = others_pass;
        const std::optional<rip::Timing> timing = rip::MeasureLength(model, rip::LengthRules{});
        *passes_for = model.passes_for;

        return timing;
    };

    int near_for = -1;
    int far_for = -1;
    int none_for = -1;
    int early_for = -1;
    const std::optional<rip::Timing> near = measure(210, rip::PassRange{.shortest = 95, .longest = 110}, &near_for);
    const std::optional<rip::Timing> far = measure(210, rip::PassRange{.shortest = 95, .longest = 120}, &far_for);
    const std::optional<rip::Timing> none = measure(210, std::nullopt, &none_for);
    const std::optional<rip::Timing> early = measure(150, rip::PassRange{.shortest = 50, .longest = 50}, &early_for);

    XSFLIB_CHECK(Is(near, 633, 7000) && HasPass(near, 33, 300) && near_for == 1);
    XSFLIB_CHECK(Is(far, 633, 7000) && HasNoPass(far) && far_for == 1);
    XSFLIB_CHECK(Is(none, 633, 7000) && HasNoPass(none));

    // Others that looped before frame 200 don't hold the fade back. Their passes don't count, and aren't asked for.
    XSFLIB_CHECK(Is(early, 603, 7000) && HasPass(early, 3, 300) && early_for == -1);
}

void TestLoopWithoutSound()
{
    // The sound stops after frame 100, the frame of the first pass. With the default rules, frame 100's commands sound
    // from frame 101 on. The sound then stopped before the pass. The sequence ends at its last sound. With the
    // same-frame rules, they sound in frame 100. The pass sounded. The sequence loops.
    const auto stops = [](ScriptedModel& m, uint64_t frame)
    {
        m.sound = frame <= 100;

        if (frame == 100 || frame == 200)
        {
            m.Loop(0, 0x40);
        }
    };

    const std::optional<rip::Timing> stops_timing = Measure(stops);

    XSFLIB_CHECK(Is(stops_timing, 303, 0) && HasNoPass(stops_timing));
    XSFLIB_CHECK(Is(Measure(stops, SameFrameRules()), 600, 7000));
}

void TestEnds()
{
    // A sequence that never sounds is silent and has a length of 0.
    const auto silent = [](ScriptedModel& m, uint64_t)
    {
        m.busy = false;
    };

    XSFLIB_CHECK(Is(Measure(silent), 0, 0, true));

    // Sound to frame 49, busy to frame 59. The idle frames run from 60 to 70. The sequence ends at its last sound, with
    // no tail.
    const auto ends = [](ScriptedModel& m, uint64_t frame)
    {
        m.sound = frame < 50;
        m.busy = frame < 60;
    };

    XSFLIB_CHECK(Is(Measure(ends), 150, 0));
    XSFLIB_CHECK(Is(Measure(ends, SameFrameRules()), 150, 0));

    // Sound goes on into the idle frames, to frame 65. With the default rules the sequence ends where they began. With
    // the same-frame rules it ends at the last sound.
    const auto sounds_on = [](ScriptedModel& m, uint64_t frame)
    {
        m.sound = frame <= 65;
        m.busy = frame < 60;
    };

    XSFLIB_CHECK(Is(Measure(sounds_on), 180, 0));
    XSFLIB_CHECK(Is(Measure(sounds_on, SameFrameRules()), 198, 0));

    // A stuck player with no channel left is idle while still busy.
    const auto stuck = [](ScriptedModel& m, uint64_t frame)
    {
        m.sound = frame < 30;
        m.stuck = frame >= 30;
        m.channels = frame >= 30 ? 0 : 1;
    };

    XSFLIB_CHECK(Is(Measure(stuck), 90, 0));
}

void TestBusySilenceAndLimit()
{
    // A sequence that sounds in frame 0 and stays busy without a sound ends after the silence's frames.
    rip::LengthRules rules;
    rules.silent_frames = 1000;
    ScriptedModel model;
    model.script = [](ScriptedModel& m, uint64_t frame)
    {
        m.sound = frame == 0;
    };

    XSFLIB_CHECK(Is(rip::MeasureLength(model, rules), 3, 0));
    XSFLIB_CHECK(model.frames == 1001);

    // At the limit, a sequence loops at the limit's length, whatever the frame's length.
    rules.max_frames = 500;
    rules.frame_ms = 160.0 * 1000.0 / 32728.0;
    model = {};
    model.script = [](ScriptedModel& m, uint64_t)
    {
        m.sound = true;
    };

    XSFLIB_CHECK(Is(rip::MeasureLength(model, rules), 600000, 7000));
    XSFLIB_CHECK(model.frames == 500);
}

// The long limit scales the frames to 3,600 s and keeps the length at the limit.
void TestLongRules()
{
    rip::LengthRules rules;
    rules.max_frames = 115173;
    rules.frame_ms = 5.2095;

    const rip::LengthRules long_rules = rip::WithLongLimit(rules);

    XSFLIB_CHECK(long_rules.max_frames == 691038);
    XSFLIB_CHECK(long_rules.max_ms == 600000.0 && long_rules.fade_ms == 7000.0 && long_rules.held_fade_ms == 7000.0);
    XSFLIB_CHECK(long_rules.frame_ms == 5.2095 && long_rules.silent_frames == rules.silent_frames);
    XSFLIB_CHECK(rip::WithLongLimit({}).max_frames == 1200000);
}

// A loop whose pass is 700 s long reaches the default limit of 600 s before its first pass ends: the limit's length,
// the fade and `at_limit`, with no pass. Under the long limit it gets its intro of 30 s and two passes, then the fade.
// A sequence that never loops gets the limit's length, the fade and `at_limit` under both. Frames are 3 ms.
void TestLongLimit()
{
    constexpr uint64_t kIntro = 10000;
    constexpr uint64_t kPass = 233334;
    const auto long_pass = [](ScriptedModel& m, uint64_t frame)
    {
        m.sound = true;

        if (frame == kIntro + kPass || frame == kIntro + 2 * kPass)
        {
            m.Loop(0, 0x40);
        }
    };
    const auto endless = [](ScriptedModel& m, uint64_t)
    {
        m.sound = true;
    };
    const rip::LengthRules long_rules = rip::WithLongLimit({});

    const std::optional<rip::Timing> short_loop = Measure(long_pass);
    const std::optional<rip::Timing> long_loop = Measure(long_pass, long_rules);
    const std::optional<rip::Timing> short_endless = Measure(endless);
    const std::optional<rip::Timing> long_endless = Measure(endless, long_rules);

    XSFLIB_CHECK(Is(short_loop, 600000, 7000) && short_loop->at_limit && HasNoPass(short_loop));
    XSFLIB_CHECK(Is(long_loop, 1430007, 7000) && !long_loop->at_limit && HasPass(long_loop, 30003, 700002));
    XSFLIB_CHECK(Is(short_endless, 600000, 7000) && short_endless->at_limit);
    XSFLIB_CHECK(Is(long_endless, 600000, 7000) && long_endless->at_limit);
}

void TestSteady()
{
    // One voice plays a looping wave from frame 0, and passes its loop start at frames 100 and 200. Nothing else
    // changes. The sequence loops at frame 200: at its end with the default offset, and at its start with the
    // same-frame rules. It fades as a steady sequence, with no pass.
    const auto steady = [](ScriptedModel& m, uint64_t frame)
    {
        m.sound = true;
        m.settled = true;
        m.voices = {{true, true, static_cast<int64_t>(frame % 100)}};
    };
    uint64_t frames = 0;

    rip::LengthRules held_rules;
    held_rules.held_fade_ms = 2000.0;

    const std::optional<rip::Timing> steady_timing = Measure(steady, {}, &frames);
    XSFLIB_CHECK(Is(steady_timing, 603, 7000) && HasNoPass(steady_timing));
    XSFLIB_CHECK(frames == 201);
    XSFLIB_CHECK(Is(Measure(steady, SameFrameRules()), 600, 7000));
    XSFLIB_CHECK(Is(Measure(steady, held_rules), 603, 2000));

    // The same at a volume of 0 from frame 50. The sound changes in frame 50. The sequence ends at its last sound.
    const auto muted = [](ScriptedModel& m, uint64_t frame)
    {
        m.sound = frame < 50;
        m.settled = true;
        m.changed_at = frame >= 50 ? 1 : 0;
        m.voices = {{true, true, static_cast<int64_t>(frame % 100)}};
    };

    XSFLIB_CHECK(Is(Measure(muted, {}, &frames), 150, 0));
    XSFLIB_CHECK(frames == 201);

    // A wave that doesn't loop never makes the sequence steady.
    const auto one_shot = [](ScriptedModel& m, uint64_t frame)
    {
        m.sound = frame < 300;
        m.settled = true;
        m.busy = frame < 300;
        m.voices = {{frame < 300, false, static_cast<int64_t>(frame % 100)}};
    };

    XSFLIB_CHECK(Is(Measure(one_shot, {}, &frames), 900, 0));
    XSFLIB_CHECK(frames == 311);
}

void TestRinging()
{
    // Effects ring on to frame 29 after the sequence ends at frame 9. The idle frames start at frame 30.
    rip::LengthRules rules;
    ScriptedModel model;
    model.script = [](ScriptedModel& m, uint64_t frame)
    {
        m.sound = frame < 10;
        m.busy = frame < 10;
        m.ringing = frame < 30;
    };

    XSFLIB_CHECK(Is(rip::MeasureLength(model, rules), 30, 0));
    XSFLIB_CHECK(model.frames == 41);
}

void TestFailures()
{
    ScriptedModel model;
    model.fail_at = 5;

    XSFLIB_CHECK(!rip::MeasureLength(model, rip::LengthRules{}));
    XSFLIB_CHECK(!rip::TryMeasure([]() -> std::optional<rip::Timing> { throw std::runtime_error("damaged bank"); }));

    // TryMeasure rethrows std::bad_alloc.
    const auto out_of_memory = []
    {
        rip::TryMeasure([]() -> std::optional<rip::Timing> { throw std::bad_alloc(); });
    };

    XSFLIB_CHECK(!ErrorOf<std::bad_alloc>(out_of_memory).empty());
}

// A model that follows its output alone. It has none of the tests from Ringing to ActiveChannels. A script sets each
// frame's sound and may go round loops.
struct OutputModel : scripted_output::ScriptedOutput<OutputModel>
{
};

// An output model with each test written out, as the answer that MeasureLength takes for a missing test.
struct StubbedOutputModel : OutputModel
{
    bool Ringing() const
    {
        return false;
    }

    std::size_t VoiceCount() const
    {
        return 0;
    }

    rip::VoicePlace Voice(std::size_t) const
    {
        return {};
    }

    bool Active() const
    {
        return false;
    }

    bool Settled() const
    {
        return false;
    }

    bool Stuck() const
    {
        return false;
    }

    bool Moving() const
    {
        return false;
    }

    uint64_t ChangedAt() const
    {
        return 0;
    }

    bool Busy() const
    {
        return true;
    }

    bool ChannelsChanging() const
    {
        return false;
    }

    int ActiveChannels() const
    {
        return 0;
    }
};

// An output model with one test: its engine is busy while it sounds.
struct BusyOutputModel : OutputModel
{
    bool Busy() const
    {
        return sound;
    }
};

// The timing of the sequence that `script` plays on a `Model`, and the frames that the analysis ran.
template <typename Model>
std::pair<std::optional<rip::Timing>, uint64_t> MeasureOutput(const std::function<void(OutputModel&, uint64_t)>& script)
{
    rip::LengthRules rules;
    rules.max_frames = 5000;
    rules.max_ms = 15000.0;
    rules.silent_frames = 1000;
    Model model;
    model.script = script;
    const std::optional<rip::Timing> timing = rip::MeasureLength(model, rules);

    return {timing, model.frames};
}

// A model without the tests from Ringing to ActiveChannels measures as a model whose tests give the answers of an
// output model: its sequences end when they loop twice, when they fall silent for 1000 frames, or at the limit. A model
// that gives one of the tests uses it.
void TestOutputModel()
{
    const auto falls_silent = [](OutputModel& model, uint64_t frame)
    {
        model.sound = frame < 100;
    };

    const auto loops = [](OutputModel& model, uint64_t frame)
    {
        model.sound = true;
        if (frame % 200 == 199)
        {
            model.Loop(0, 4);
        }
    };

    const auto endless = [](OutputModel& model, uint64_t)
    {
        model.sound = true;
    };

    const auto silent = [](OutputModel&, uint64_t) {};

    const auto [silence, silence_frames] = MeasureOutput<OutputModel>(falls_silent);
    const auto [stubbed_silence, stubbed_silence_frames] = MeasureOutput<StubbedOutputModel>(falls_silent);
    const auto [looped, looped_frames] = MeasureOutput<OutputModel>(loops);
    const auto [stubbed_looped, stubbed_looped_frames] = MeasureOutput<StubbedOutputModel>(loops);
    const auto [limit, limit_frames] = MeasureOutput<OutputModel>(endless);
    const auto [stubbed_limit, stubbed_limit_frames] = MeasureOutput<StubbedOutputModel>(endless);
    const auto [never, never_frames] = MeasureOutput<OutputModel>(silent);
    const auto [stubbed_never, stubbed_never_frames] = MeasureOutput<StubbedOutputModel>(silent);
    const auto [idle, idle_frames] = MeasureOutput<BusyOutputModel>(falls_silent);

    XSFLIB_CHECK(Is(silence, 300, 0) && silence_frames == 1100);
    XSFLIB_CHECK(Is(stubbed_silence, 300, 0) && stubbed_silence_frames == 1100);
    XSFLIB_CHECK(Is(looped, 1200, 7000) && looped_frames == 400 && HasPass(looped, 0, 600));
    XSFLIB_CHECK(Is(stubbed_looped, 1200, 7000) && stubbed_looped_frames == 400);
    XSFLIB_CHECK(Is(limit, 15000, 7000) && limit_frames == 5000);
    XSFLIB_CHECK(Is(stubbed_limit, 15000, 7000) && stubbed_limit_frames == 5000);
    XSFLIB_CHECK(Is(never, 0, 0, true) && never_frames == 1001);
    XSFLIB_CHECK(Is(stubbed_never, 0, 0, true) && stubbed_never_frames == 1001);

    // The engine falls idle with the sound. The sequence ends after 10 idle frames.
    XSFLIB_CHECK(Is(idle, 300, 0) && idle_frames == 111);
}

} // namespace

int main()
{
    const auto tests = []
    {
        TestTimings();
        TestPassesAtGuard();
        TestTimingOfPiece();
        TestFirstSample();
        TestLoops();
        TestLoopsThatDontCount();
        TestUnevenPasses();
        TestShortFirstPass();
        TestOthersLooped();
        TestOthersPass();
        TestLoopWithoutSound();
        TestEnds();
        TestBusySilenceAndLimit();
        TestLongRules();
        TestLongLimit();
        TestSteady();
        TestRinging();
        TestFailures();
        TestOutputModel();
    };

    return xsflib::testing::RunTest("rip length", tests);
}
