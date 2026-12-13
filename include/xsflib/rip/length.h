// SPDX-License-Identifier: MIT

// The length analysis of a ripper: how long a sequence plays, worked out by running it on a model of the sound code of
// a game, frame by frame. The caller passes an adapter for its model (see MeasureLength) and the rules of the analysis
// (LengthRules). The result is a Timing: the length and fade that the tags of a rip give.

#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <new>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include "xsflib/silence_level.h"

namespace xsflib::rip
{

// One pass of a loop, in milliseconds: the time to its start and its length.
struct LoopPass
{
    long long start_ms = 0;
    long long length_ms = 0;

    bool operator==(const LoopPass&) const = default;
};

// The timing of a sequence in milliseconds from the start of its analysis: its length and fade, whether it never makes
// a sound, and whether it sounded until the limit with no loop and no end found (LengthRules::max_frames). A sequence
// that ends has no fade. Its length ends at its last sound. A loop has the pass that it plays kLengthLoops times in
// `loop`, and its length is the start of the loop plus those passes. A loop whose tracks loop at other lengths, a
// steady sequence and a sequence at the limit fade without a pass.
//
// The two first sounds: `first_sample_ms` is the first sample that isn't 0, rounded to the millisecond, from a model
// that reports it (see MeasureLength). `first_sound_ms` is the start of the first frame over -72 dB (Audible). A timing
// that a ripper builds by hand has neither until the ripper sets them. A silent sequence has neither.
struct Timing
{
    long long length_ms = 0;
    long long fade_ms = 0;
    bool silent = false;
    bool at_limit = false;
    std::optional<long long> first_sample_ms = std::nullopt;
    std::optional<long long> first_sound_ms = std::nullopt;
    std::optional<LoopPass> loop = std::nullopt;
};

// A sequence that ends: it plays `frame` frames, each `frame_ms` long, up to the end of its last sound. No fade
// follows.
Timing EndAt(uint64_t frame, double frame_ms);

// A sequence that loops: it plays `frame` frames, each `frame_ms` long, then fades out over `fade_ms`.
Timing LoopAt(uint64_t frame, double frame_ms, double fade_ms);

// A sequence that loops: it plays `frame` frames, each `frame_ms` long, then fades out over `fade_ms`. The last
// kLengthLoops * `pass` of those frames are the passes of its loop. The length is the one that LoopAt gives. The start
// of the pass is the length less the passes, in milliseconds. The length is then exactly the start plus the passes. A
// start before 0 is 0, and the length is then less than the passes. A loop that KeepsPass refuses gets the timing of
// LoopAt, with no pass.
Timing PassesAt(uint64_t frame, uint64_t pass, double frame_ms, double fade_ms);

// The timing of sequences that play together, from the timing that the length analysis gives each sequence alone: the
// latest end, the longest fade and the earliest of each first sound. A first sound that one of the sequences that sound
// is missing is missing from the piece too. The piece is at the limit when any of the sequences that sound is. It has a
// pass of a loop only when every sequence that sounds has that same pass. Sequences that never make a sound don't
// count, unless all of them are silent. Without the timing of one of the sequences, there is none.
std::optional<Timing> TimingOfPiece(const std::vector<std::optional<Timing>>& timings);

// A looping sequence plays this many loops before its fade.
constexpr int kLengthLoops = 2;

// The most milliseconds by which the passes of a loop may start before the analysis and still give a pass. A loop from
// the start of a sequence whose first pass is a little shorter than the next would start that early. Its pass then
// starts at 0, and the length stays the length that the analysis found. Two passes of one loop can differ a little in
// length. A pass ends on a step of the sound code, and two passes of the same ticks can differ by one step.
// A first pass more than this much shorter isn't the same music, and the loop gets no pass.
inline constexpr long long kShortFirstPassMs = 50;

// Whether a loop keeps its pass of `pass` frames, when its kLengthLoops passes would start `early_ms` before the
// analysis (0 or less when they start at or after it). A pass that takes no time gives no pass. Neither do passes that
// start more than kShortFirstPassMs early.
bool KeepsPass(uint64_t pass, double early_ms);

// Sound is a sample louder than this (-72 dB). The playback uses the same level.
using xsflib::kSilenceLevel;

// Whether any of `samples` is sound.
inline bool Audible(std::span<const int16_t> samples)
{
    return std::any_of(samples.begin(), samples.end(),
                       [](int16_t sample) { return sample > kSilenceLevel || sample < -kSilenceLevel; });
}

// The long limit of the analysis, in milliseconds: 3,600 s. Two passes of a loop of up to about 30 minutes fit under
// it. A ripper analyses music with it once a measure under the default limit of 600 s has found no verdict
// (WithLongLimit). The length of a sequence at either limit stays LengthRules::max_ms.
constexpr double kLongLimitMs = 3'600'000.0;

// The rules of the length analysis. The defaults give frames of 3 ms, two loops and a 7 s fade, a 7 s fade for a steady
// sequence, and at most 600 s. A sequence that ends ends at its last sound.
struct LengthRules
{
    double frame_ms = 3.0;

    // The limit and the silence that ends a busy sequence, in frames. The caller rounds them. A model may count its
    // frames at another rate than its milliseconds.
    uint64_t max_frames = 200000;
    uint64_t silent_frames = 60000;

    double max_ms = 600000.0;     // the length of the limit, and the length of a sequence at the limit
    double fade_ms = 7000.0;      // the fade of a loop, and the fade of a sequence at the limit
    double held_fade_ms = 7000.0; // the fade of a steady sequence: notes that the sequence holds without end

    // A sequence ends after more than this many frames in which it isn't busy, or can't change any more.
    uint64_t idle_frames = 10;

    // The frames that a loop and a steady sequence count from. Each is an offset from the frame that runs the commands.
    // A model whose commands sound from the next frame on uses 1 for each. `loop_offset` gives the loop point.
    // `sound_offset` gives the frame before which the first pass of a loop must have sounded. `steady_offset` gives the
    // loop point of a steady sequence.
    uint64_t loop_offset = 1;
    uint64_t sound_offset = 1;
    uint64_t steady_offset = 1;

    // Whether a sequence that ends ends at the first idle frame when that comes before the frame of its last sound
    // ends. Otherwise it ends at its last sound.
    bool end_at_idle_start = true;
};

// Which limit an analysis runs to: the default limit of `max_frames`, or the long limit (kLongLimitMs).
enum class Limit
{
    kDefault,
    kLong,
};

// A copy of `rules` whose `max_frames` is scaled from `max_ms` to kLongLimitMs. `max_ms`, the length of a sequence at
// the limit, stays. So do the other rules.
LengthRules WithLongLimit(const LengthRules& rules);

// A voice of the renderer of the model: whether it plays, whether its wave loops, and how far it has played.
struct VoicePlace
{
    bool playing = false;
    bool loops = false;
    int64_t position = 0;
};

// The shortest and the longest last pass, in frames, of the tracks that held the fade of a loop back (see OthersPass of
// a model in MeasureLength).
struct PassRange
{
    uint64_t shortest = 0;
    uint64_t longest = 0;
};

// The most milliseconds by which the passes of the tracks that held a loop back may differ from the pass of the loop,
// and the loop still keep its pass. The tracks of one loop jump on the frames of the sound code, a little apart.
inline constexpr long long kSamePassMs = 50;

// Whether every track of `model` other than `track` has looped kLengthLoops times, by OthersLooped of the model (see
// MeasureLength). A model without it has no tracks that hold the fade back. `model` isn't const. OthersLooped then
// works whether the model declares it const or not.
template <typename Model>
bool OtherTracksLooped([[maybe_unused]] Model& model, [[maybe_unused]] int track)
{
    if constexpr (requires { model.OthersLooped(track); })
    {
        return model.OthersLooped(track);
    }
    else
    {
        return true;
    }
}

// The passes of the tracks of `model` other than `track` that held the fade back, by OthersPass of the model (see
// MeasureLength), or nothing. A model without it reports no passes. `model` isn't const, as for OtherTracksLooped.
template <typename Model>
std::optional<PassRange> OtherTracksPass([[maybe_unused]] Model& model, [[maybe_unused]] int track)
{
    if constexpr (requires { model.OthersPass(track); })
    {
        return model.OthersPass(track);
    }
    else
    {
        return std::nullopt;
    }
}

namespace detail
{

// The tests of the voices, the sequence player and the engine of a model that MeasureLength runs. A test that the model
// doesn't provide gives the answer of a model that follows only its output (see MeasureLength). `Model&` isn't const.
// The tests then work whether the model declares them const or not.
template <typename Model>
class ModelTests
{
public:
    explicit ModelTests(Model& model) : model_(model)
    {
    }

    bool Ringing() const
    {
        if constexpr (requires { model_.Ringing(); })
        {
            return model_.Ringing();
        }
        else
        {
            return false;
        }
    }

    std::size_t VoiceCount() const
    {
        if constexpr (requires { model_.VoiceCount(); })
        {
            return model_.VoiceCount();
        }
        else
        {
            return 0;
        }
    }

    VoicePlace Voice([[maybe_unused]] std::size_t i) const
    {
        if constexpr (requires { model_.Voice(i); })
        {
            return model_.Voice(i);
        }
        else
        {
            return {};
        }
    }

    bool Active() const
    {
        if constexpr (requires { model_.Active(); })
        {
            return model_.Active();
        }
        else
        {
            return false;
        }
    }

    bool Settled() const
    {
        if constexpr (requires { model_.Settled(); })
        {
            return model_.Settled();
        }
        else
        {
            return false;
        }
    }

    bool Stuck() const
    {
        if constexpr (requires { model_.Stuck(); })
        {
            return model_.Stuck();
        }
        else
        {
            return false;
        }
    }

    bool Moving() const
    {
        if constexpr (requires { model_.Moving(); })
        {
            return model_.Moving();
        }
        else
        {
            return false;
        }
    }

    uint64_t ChangedAt() const
    {
        if constexpr (requires { model_.ChangedAt(); })
        {
            return model_.ChangedAt();
        }
        else
        {
            return 0;
        }
    }

    bool Busy() const
    {
        if constexpr (requires { model_.Busy(); })
        {
            return model_.Busy();
        }
        else
        {
            return true;
        }
    }

    bool ChannelsChanging() const
    {
        if constexpr (requires { model_.ChannelsChanging(); })
        {
            return model_.ChannelsChanging();
        }
        else
        {
            return false;
        }
    }

    int ActiveChannels() const
    {
        if constexpr (requires { model_.ActiveChannels(); })
        {
            return model_.ActiveChannels();
        }
        else
        {
            return 0;
        }
    }

private:
    Model& model_;
};

// The state of MeasureLength as it plays a sequence on a model, and the steps of each frame.
template <typename Model>
class LengthMeasure
{
public:
    LengthMeasure(Model& model, const LengthRules& rules) : model_(model), tests_(model), rules_(rules)
    {
    }

    LengthMeasure(const LengthMeasure&) = delete;
    LengthMeasure& operator=(const LengthMeasure&) = delete;

    std::optional<Timing> Run()
    {
        model_.OnLoop([this](int track, uint32_t target) { CountLoop(track, target); });
        voices_ = tests_.VoiceCount();
        places_.assign(voices_, {});
        passes_.assign(voices_, {});
        for (; frame_ < rules_.max_frames; ++frame_)
        {
            if (!model_.RunFrame())
            {
                return std::nullopt;
            }

            FindFirstSample();
            if (model_.Sounded())
            {
                if (!sounded_)
                {
                    first_sound_ = frame_;
                }

                sounded_ = true;
                last_sound_ = frame_;
            }

            if (const std::optional<Timing> looped = LoopTiming())
            {
                return Heard(*looped);
            }

            if (const std::optional<Timing> steady = SteadyTiming())
            {
                return Heard(*steady);
            }

            const bool busy = tests_.Busy();
            if (FellSilent(busy) || StoppedChanging(busy))
            {
                break;
            }
        }

        return Heard(EndTiming());
    }

private:
    Timing EndAt(uint64_t frame) const
    {
        return rip::EndAt(frame, rules_.frame_ms);
    }

    Timing LoopAt(uint64_t frame) const
    {
        return rip::LoopAt(frame, rules_.frame_ms, rules_.fade_ms);
    }

    // Whether it ends or loops, a sequence that never sounds is silent and has a length of 0. Such a sequence may still
    // play notes that make no sound. The first sound over -72 dB starts with the first frame that had sound.
    Timing Heard(Timing timing) const
    {
        if (!sounded_)
        {
            timing = EndAt(0);
            timing.silent = true;

            return timing;
        }

        timing.first_sound_ms = static_cast<long long>(static_cast<double>(first_sound_) * rules_.frame_ms + 0.5);
        if (first_sample_ms_)
        {
            timing.first_sample_ms = static_cast<long long>(*first_sample_ms_ + 0.5);
        }

        return timing;
    }

    // The first sample that isn't 0, from a model that reports it in each frame (FirstSampleMs). The search stops once
    // it has found the sample.
    void FindFirstSample()
    {
        if constexpr (requires { model_.FirstSampleMs(); })
        {
            if (first_sample_ms_)
            {
                return;
            }

            if (const std::optional<double> offset = model_.FirstSampleMs())
            {
                first_sample_ms_ = static_cast<double>(frame_) * rules_.frame_ms + *offset;
            }
        }
    }

    // Loops that go round before the first sound don't count. An example is a track that waits or sets values while a
    // note fades in or another track starts. A loop of another track, or one that starts elsewhere, starts the count
    // again. The loops counted so far don't repeat what plays now. That happens when track 0 polls a variable while a
    // later track plays the music, or when a track moves on to the loop it plays for good.
    void CountLoop(int track, uint32_t target)
    {
        if (!sounded_)
        {
            return;
        }

        if (std::pair{track, target} != loop_)
        {
            loops_seen_ = 0;
            loop_ = {track, target};
            held_back_ = false;
        }

        ++loops_seen_;
        if (loops_seen_ == 1)
        {
            first_loop_frame_ = frame_ + rules_.sound_offset;
            pass_start_frame_ = frame_ + rules_.loop_offset;
        }

        if (loops_seen_ == kLengthLoops)
        {
            loop_frame_ = frame_ + rules_.loop_offset;

            // A pass is the frames from the end of the first pass to the end of the last, divided by the passes after
            // the first.
            constexpr auto kPasses = static_cast<uint64_t>(kLengthLoops);
            pass_ = (loop_frame_ - pass_start_frame_) / (kPasses - 1);
        }
    }

    // A loop that went round without a sound, such as a wait that a track repeats once its notes have ended, isn't
    // music: the sequence ended at its last sound. Other tracks that loop at other lengths hold the fade back until
    // each of them has looped kLengthLoops times too (OthersLooped of the model). Until then, each frame moves the loop
    // point on to the next frame. The fade then starts where the last of them looped, and the timing has no pass: no
    // number of passes of one loop gives that length. Where the other tracks loop at the same length, a little apart
    // (HeldPass), the timing keeps the pass.
    std::optional<Timing> LoopTiming()
    {
        if (loops_seen_ < kLengthLoops)
        {
            return std::nullopt;
        }

        if (OtherTracksLooped(model_, loop_.first))
        {
            if (last_sound_ < first_loop_frame_)
            {
                return EndAt(last_sound_ + 1);
            }

            if (!held_back_)
            {
                return rip::PassesAt(loop_frame_, pass_, rules_.frame_ms, rules_.fade_ms);
            }

            return HeldPass() ? rip::PassesAt(loop_frame_, pass_, rules_.frame_ms, rules_.fade_ms)
                              : LoopAt(loop_frame_);
        }

        loop_frame_ = frame_ + 1 + rules_.loop_offset;
        held_back_ = true;

        return std::nullopt;
    }

    // Whether a loop that other tracks held back keeps its pass: the shortest and the longest last pass of those tracks
    // (OthersPass of the model) are each within kSamePassMs of the pass of the loop. The tracks then repeat with that
    // pass, a little apart, and the music repeats from the last of their jumps on. The pass ends at the fade, and the
    // loop starts two passes before it (PassesAt). The length stays where the last of them looped.
    bool HeldPass()
    {
        const std::optional<PassRange> others = OtherTracksPass(model_, loop_.first);
        if (!others)
        {
            return false;
        }

        const auto near = [this](uint64_t frames)
        {
            const uint64_t apart = frames > pass_ ? frames - pass_ : pass_ - frames;

            return static_cast<double>(apart) * rules_.frame_ms <= static_cast<double>(kSamePassMs);
        };

        return near(others->shortest) && near(others->longest);
    }

    // Some sequences reach a point where every open track waits. A track may wait for notes that never end (held notes
    // on looping waves), or never read on again, or not before the game stops the sound. A track may also poll a
    // variable once a tick and change nothing. Such a sequence is steady once nothing else changes. No envelope of a
    // note is in its attack, hold, decay or release. No volume, pan or pitch bend is moving. (A released note ends by
    // itself. That can let its track read on.) A steady sequence plays on unchanged but for the positions in the waves.
    // So it loops when they do. The passes of each running voice back to the loop start of its wave are followed
    // throughout. A steady sequence has looped when every voice has passed kLengthLoops times since the sound last
    // changed. A change on a track, a moving envelope or ramp, and a voice that starts or stops all change the sound. A
    // track that polls may only show that it's still after a long pass. The passes of the waves during that pass count.
    std::optional<Timing> SteadyTiming()
    {
        FollowSound();
        const bool steady = tests_.Active() && tests_.Settled() && changed_ < frame_;
        if (!steady || !WavesLooped())
        {
            return std::nullopt;
        }

        // A sequence that has made no sound since its sound last changed, such as a held note at a volume of 0, ended
        // at its last sound.
        return last_sound_ < changed_
                   ? EndAt(last_sound_ + 1)
                   : rip::LoopAt(frame_ + rules_.steady_offset, rules_.frame_ms, rules_.held_fade_ms);
    }

    void FollowSound()
    {
        for (std::size_t i = 0; i < voices_; ++i)
        {
            const VoicePlace place = tests_.Voice(i);
            if (place.playing != places_[i].playing)
            {
                changed_ = frame_;
            }
            else if (place.playing && place.position < places_[i].position)
            {
                std::array<uint64_t, kLengthLoops>& latest = passes_[i];
                std::copy_backward(latest.begin(), latest.end() - 1, latest.end());
                latest[0] = frame_;
            }

            places_[i] = place;
        }

        if (tests_.ChannelsChanging() || tests_.Moving() || tests_.ChangedAt() != change_order_)
        {
            changed_ = frame_;
        }

        change_order_ = tests_.ChangedAt();
    }

    bool WavesLooped() const
    {
        bool any = false;
        for (std::size_t i = 0; i < voices_; ++i)
        {
            if (!places_[i].playing)
            {
                continue;
            }

            if (!places_[i].loops || passes_[i].back() <= changed_)
            {
                return false;
            }

            any = true;
        }

        return any;
    }

    // A sequence that stays busy without a sound for the length of the silence, such as one whose music has ended while
    // a track that plays no notes runs on, ended where it fell silent.
    bool FellSilent(bool busy)
    {
        if (!busy || frame_ - last_sound_ < rules_.silent_frames)
        {
            return false;
        }

        idle_ = frame_ - last_sound_;

        return true;
    }

    // A sequence that will never change again, or not before the game stops it, has ended when its last note has. Its
    // tracks may wait for ever or poll a variable that only the game sets. Effects that still ring hold the end back.
    bool StoppedChanging(bool busy)
    {
        const bool stuck = tests_.Active() && tests_.Stuck() && tests_.ActiveChannels() == 0;
        if ((!busy || stuck) && !tests_.Ringing())
        {
            return ++idle_ > rules_.idle_frames;
        }

        idle_ = 0;

        return false;
    }

    // Ended: the length runs to the end of the last frame with sound, with no fade. Only silence follows, however long
    // the sequence takes to end (a track may hold a note at a volume of 0 for minutes). The idle frames began at
    // `frame_ + 1 - idle_`. A sequence that plays to the limit gets the length of the limit, the fade and `at_limit`.
    // Heard then drops `at_limit` from a sequence that never sounded.
    Timing EndTiming() const
    {
        if (frame_ >= rules_.max_frames)
        {
            return Timing{.length_ms = static_cast<long long>(rules_.max_ms),
                          .fade_ms = static_cast<long long>(rules_.fade_ms),
                          .at_limit = true};
        }

        const uint64_t end = rules_.end_at_idle_start ? std::min(frame_ + 1 - idle_, last_sound_ + 1) : last_sound_ + 1;

        return EndAt(end);
    }

    Model& model_;
    const ModelTests<Model> tests_;
    const LengthRules& rules_;

    uint64_t frame_ = 0;
    bool sounded_ = false;
    uint64_t first_sound_ = 0;
    uint64_t last_sound_ = 0;
    uint64_t idle_ = 0;

    // The loop that counts (a track and its target), its passes so far, and the frames that they give. `held_back_` is
    // set once other tracks have held the fade back.
    int loops_seen_ = 0;
    std::pair<int, uint32_t> loop_{-1, 0};
    uint64_t first_loop_frame_ = 0;
    uint64_t pass_start_frame_ = 0;
    uint64_t loop_frame_ = 0;
    uint64_t pass_ = 0; // the pass of the loop, in frames, once it has gone round kLengthLoops times
    bool held_back_ = false;

    // The first sample that isn't 0, in milliseconds from the start of the analysis, once found.
    std::optional<double> first_sample_ms_;

    // The voices of the renderer.
    std::size_t voices_ = 0;
    std::vector<VoicePlace> places_;

    // The frames of the latest passes of each voice, the newest first.
    std::vector<std::array<uint64_t, kLengthLoops>> passes_;
    uint64_t changed_ = 0;      // the frame of the last change of the sound
    uint64_t change_order_ = 0; // ChangedAt in that frame
};

} // namespace detail

// Plays a sequence on a model and works out its timing. Returns nothing if a frame fails. The adapter of the model,
// `model`, has the sequence started, and provides these:
//
// - `bool RunFrame()` runs a frame of the engine and the renderer. It returns false if the model fails.
// - `bool Sounded()`: whether the output of the frame had sound (Audible).
// - `bool Ringing()`: whether effects still ring in the output. A sequence doesn't end while they do.
// - `std::size_t VoiceCount()` and `VoicePlace Voice(std::size_t)`: the voices of the renderer.
// - `bool Active()`, `Settled()`, `Stuck()` and `Moving()`, and `uint64_t ChangedAt()`: the tests of the sequence
//   player.
// - `bool Busy()`, `bool ChannelsChanging()` and `int ActiveChannels()`: the tests of the engine.
// - `void OnLoop(F)` sets the loop hook of the sequence player to `F`, a callable that takes a track and the target of
//   the loop.
//
// The model may also provide `std::optional<double> FirstSampleMs()`: the milliseconds from the start of the frame just
// run to its first sample that isn't 0, or nothing when every sample of the frame is 0. The `first_sample_ms` of the
// timing comes from it. A model without it gives a timing without `first_sample_ms`.
//
// The model may also provide `bool OthersLooped(int track)`: whether every track other than `track`, the track whose
// loops count, has looped kLengthLoops times or doesn't hold the fade back. A model whose tracks loop at other lengths
// then gets its fade once each of them has played its loop twice. A model with OthersLooped may also provide
// `std::optional<PassRange> OthersPass(int track)`: the shortest and the longest last pass, in frames, of the tracks
// that held the fade back. A loop whose tracks all repeat within kSamePassMs of its pass then keeps its pass: its
// `loop` starts two passes before the end of its length, and the length stays the same. A model without it gives a held
// loop no pass.
//
// A model may leave out any of the tests from `Ringing` to `ActiveChannels`. MeasureLength then takes the answer of a
// model that follows only its output: no voices, a sequence player that's never active, settled, stuck or moving, and
// an engine that's always busy, with no channel changing or active and no effect ringing. A sequence on a model without
// any of these tests ends when it loops, falls silent for good or reaches the limit.
//
// MeasureLength plays until the sequence loops kLengthLoops times, ends, falls silent for good, or reaches the limit.
template <typename Model>
std::optional<Timing> MeasureLength(Model& model, const LengthRules& rules)
{
    detail::LengthMeasure<Model> measure(model, rules);
    return measure.Run();
}

// Runs `measure` and returns its timing. `measure` plays a sequence on a model. A sequence the model can't play, with a
// damaged bank for instance, gets no timing. Running out of memory isn't a fault of the sequence. std::bad_alloc goes
// to the caller instead.
template <typename Measure>
std::optional<Timing> TryMeasure(Measure measure)
{
    try
    {
        return measure();
    }
    catch (const std::bad_alloc&)
    {
        throw;
    }
    catch (const std::exception&)
    {
        return std::nullopt;
    }
}

} // namespace xsflib::rip
