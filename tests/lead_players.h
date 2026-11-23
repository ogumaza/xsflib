// SPDX-License-Identifier: MIT

// Test players for the silences, loops and fades of Playback (xsflib/player/playback.h). Their sound is silent for a
// lead, then plays a ramp in which every sample shows the frame of the emulation it came from. A template parameter
// gives the player type's length origin. One player takes snapshots, and one doesn't. A third template makes the rate
// depend on the set.

#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

#include "xsflib/player/playback.h"

namespace lead_players
{

using xsflib::player::LengthOrigin;

// A track for a lead player: its lead in frames, its tags in milliseconds (negative when missing), the frame at which
// its sound reports its end, and a gap in the sound. The gap renders Track::quiet, as the lead does. The right channel
// plays the left channel's frame `right_shift` frames later (earlier when negative). The volume tag gives `volume`. A
// render that reaches `fail_at` fails.
struct Track
{
    uint64_t lead = 300;
    long long length_ms = 2000;
    long long fade_ms = 1000;
    long long loop_start_ms = -1;
    long long loop_length_ms = -1;
    uint64_t finish = UINT64_MAX;
    int16_t quiet = 0; // the samples of the lead and the gap
    uint64_t gap_from = UINT64_MAX;
    uint64_t gap_to = UINT64_MAX;
    int64_t right_shift = 0;
    double volume = 1.0;
    uint64_t fail_at = UINT64_MAX;
};

// A piece that ends: 2 s and a fade of 1 s, after a lead of 300 frames.
inline Track Ending()
{
    return {};
}

// A loop of 0.8 s that starts at 0.4 s, with two passes and a fade of 4 s, after a lead of 300 frames.
inline Track Loop()
{
    return {.fade_ms = 4000, .loop_start_ms = 400, .loop_length_ms = 800};
}

// The sample of the ramp at frame `frame` of the emulation, after the lead.
inline int16_t Sound(uint64_t frame)
{
    return static_cast<int16_t>(100 + frame % 30000);
}

// A player whose length counts from `kOrigin`. It renders Track::quiet for the lead, then Sound.
template <LengthOrigin kOrigin>
class LeadPlayer
{
public:
    enum class State
    {
        kIdle,
        kPlaying,
        kFinished,
        kError,
    };

    static constexpr int kSampleRate = 1000;
    static constexpr LengthOrigin kLengthOrigin = kOrigin;

    bool Load(const Track& track)
    {
        track_ = track;

        return true;
    }

    bool Start()
    {
        starts_++;
        position_ = 0;
        state_ = State::kPlaying;

        return true;
    }

    std::size_t Render(int16_t* out, std::size_t frames)
    {
        if (position_ + frames > track_.fail_at)
        {
            state_ = State::kError;
            error_ = "the sound failed";
            return 0;
        }

        for (std::size_t i = 0; i < frames; i++)
        {
            const int64_t frame = static_cast<int64_t>(position_ + i);
            out[2 * i] = Left(frame);
            out[2 * i + 1] = Left(frame - track_.right_shift);
        }

        position_ += frames;
        furthest_ = std::max(furthest_, position_);
        if (position_ >= track_.finish && state_ == State::kPlaying)
        {
            state_ = State::kFinished;
        }

        return frames;
    }

    long long LengthMs() const
    {
        return track_.length_ms;
    }

    long long FadeMs() const
    {
        return track_.fade_ms;
    }

    long long LoopStartMs() const
    {
        return track_.loop_start_ms;
    }

    long long LoopLengthMs() const
    {
        return track_.loop_length_ms;
    }

    double Volume() const
    {
        return track_.volume;
    }

    State GetState() const
    {
        return state_;
    }

    uint64_t FinishedFrame() const
    {
        return track_.finish;
    }

    const std::string& Error() const
    {
        return error_;
    }

    int starts_ = 0;
    uint64_t furthest_ = 0; // the furthest frame that the emulation has reached

protected:
    uint64_t position_ = 0;

private:
    // The left sample of frame `frame`: Track::quiet before the sound and in the gap, and Sound after the lead.
    int16_t Left(int64_t frame) const
    {
        if (frame < 0)
        {
            return track_.quiet;
        }

        const auto f = static_cast<uint64_t>(frame);
        const bool gap = f >= track_.gap_from && f < track_.gap_to;

        return f < track_.lead || gap ? track_.quiet : Sound(f);
    }

    Track track_;
    State state_ = State::kIdle;
    std::string error_;
};

// A lead player that takes snapshots: each contains the frame it was taken at.
template <LengthOrigin kOrigin>
class SnapshotLeadPlayer : public LeadPlayer<kOrigin>
{
public:
    struct Snapshot
    {
        uint64_t position = 0;
    };

    std::shared_ptr<const Snapshot> Save(const Snapshot*)
    {
        return std::make_shared<const Snapshot>(Snapshot{this->position_});
    }

    bool Restore(const Snapshot& snapshot)
    {
        restores_++;
        this->position_ = snapshot.position;

        return true;
    }

    int restores_ = 0;
};

// A lead player whose rate depends on the set: an estimate of 1,000 Hz until it starts, and 2,000 Hz after that.
template <typename Base>
class SetRateLeadPlayer : public Base
{
public:
    static constexpr int kSampleRate = 0;

    int SampleRate() const
    {
        return Base::GetState() == Base::State::kIdle ? 1000 : 2000;
    }
};

} // namespace lead_players
