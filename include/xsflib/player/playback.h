// SPDX-License-Identifier: MIT

// Playback of a set as a finite (or endless) stream: length, fade and volume from the tags or the defaults, silence
// before and after the track, end detection and seeking. The play tool, the foobar2000 component and the XMPlay plugin
// of a format share it. They play a file identically.
//
// A track plays in this order: the silence before it, the sound from the emulation, the fade, and the silence after it.
// The playback can skip the silence at the start of the sound, up to its first sound. The length tag counts from the
// boot of the emulation, or from the first sound when the player type sets kLengthOrigin to kFirstSound. After the
// fade, the playback writes silence without running the emulation.
//
// A player that can take snapshots of its emulation (HasSnapshots) seeks with them. While rendering, the playback takes
// a snapshot every few seconds (see Player::Save). A seek goes back to the latest snapshot before the target and
// renders from there. A player without snapshots renders on from the current position, or from the start when the
// target is before it.
//
// The player type provides kSampleRate, Load (from a path and a reader, or from a loaded set), Start, Render, Volume,
// LengthMs, FadeMs, GetState with State::kPlaying, kFinished and kError, FinishedFrame, GetTags and Error. A player
// with snapshots also provides a Snapshot type, Save and Restore. A player may provide LoopStartMs and LoopLengthMs,
// the times of its loop tags, and the traits kLengthOrigin and kSoundLevel.
//
// The rate of a format may differ from set to set. Such a player sets kSampleRate to 0 and provides SampleRate(): the
// rate of the frames that it renders, never 0. Before Start, SampleRate() may give an estimate. Start settles it, and
// the rate stays the same until the next Start. The playback then works out the length again.

#pragma once

#include <algorithm>
#include <cmath>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "xsflib/player/track_length.h"
#include "xsflib/psf/psf.h"
#include "xsflib/silence_level.h"

namespace xsflib::player
{

// Plays a set through `Player`. Open loads the set, and Start starts it. Render writes its stereo frames with the
// silences, length, fade and volume applied. Seek moves to a frame.
template <typename Player>
class Playback
{
public:
    // The rate of the player, or 0 when the rate depends on the set (see SampleRate).
    static constexpr int kSampleRate = Player::kSampleRate;

    // Loads a file and its libraries, without starting the player.
    bool Open(const std::string& path, const psf::FileReader& reader, const PlaybackOptions<Player>& options = {})
    {
        return OpenWith(options, [&] { return player_.Load(path, reader); });
    }

    // Uses an already assembled set.
    template <typename Set>
        requires(!std::convertible_to<Set, std::string>)
    bool Open(Set set, const PlaybackOptions<Player>& options)
    {
        return OpenWith(options, [&] { return player_.Load(std::move(set)); });
    }

    // Starts (or restarts) from the beginning. Where the start of the sound matters, the playback renders up to the
    // first sound now.
    bool Start()
    {
        position_ = 0;
        finished_at_.reset();
        DropSnapshots();
        interval_ = FirstInterval();
        lead_ = 0;
        pending_.clear();

        if (!player_.Start())
        {
            return false;
        }

        // A rate that depends on the set is settled now.
        if constexpr (kSampleRate == 0)
        {
            interval_ = FirstInterval();
        }

        if (!FindLead())
        {
            return false;
        }

        ComputeLength();
        sound_until_ = plan_.silence;
        held_.clear();
        cut_.reset();
        NoteFinish();
        SaveIfDue();

        return true;
    }

    // Renders up to `frames` stereo frames (interleaved L, R, 16-bit) with the silences, fade and volume applied.
    // Returns the number of frames written: fewer than requested at the end of the track, 0 after it or after an error
    // (see Error()).
    std::size_t Render(int16_t* out, std::size_t frames)
    {
        // A sound without a length tag that finishes moves the end.
        std::size_t done = 0;
        while (done < frames)
        {
            const uint64_t end = options_.endless ? UINT64_MAX : End();
            if (position_ >= end)
            {
                break;
            }

            const auto n = static_cast<std::size_t>(std::min<uint64_t>(frames - done, end - position_));
            const std::size_t part = RenderPart(out + 2 * done, n);
            if (part == 0)
            {
                break; // an error
            }

            done += part;
        }

        if (done == 0)
        {
            return 0;
        }

        SaveIfDue();

        return done;
    }

    // Seeks to `frame` by rendering from the latest snapshot at or before it, or from the current position if nearer.
    // Within previously rendered audio, this requires less than one snapshot interval of rendering (PlaybackOptions).
    // Seeking further ahead renders the remaining distance. Without snapshots, backward seeks restart the player. Polls
    // `abort` between blocks and returns false if it requests cancellation.
    bool Seek(uint64_t frame, const std::function<bool()>& abort = {})
    {
        const Route route = RouteTo(frame);
        if (route.from)
        {
            if constexpr (HasSnapshots<Player>)
            {
                if (player_.Restore(*route.from->snapshot))
                {
                    position_ = route.from->position;
                    finished_at_ = route.from->finished_at;
                    pending_ = route.from->pending;
                    sound_until_ = route.from->sound_until;
                    held_ = route.from->held;
                    cut_ = route.from->cut;
                    latest_ = route.from->snapshot;
                }
                else if (!Start())
                {
                    return false;
                }
            }
        }
        else if (route.restart && !Start())
        {
            return false;
        }

        scratch_.resize(kSeekBlock * 2);
        while (position_ < frame)
        {
            if (abort && abort())
            {
                return false;
            }

            const std::size_t n = static_cast<std::size_t>(std::min<uint64_t>(kSeekBlock, frame - position_));
            if (Render(scratch_.data(), n) == 0)
            {
                break; // the end of the track
            }
        }

        return true;
    }

    // Returns the frame a seek to `frame` starts rendering from: the position of the snapshot it restores, the current
    // position if that's nearer, or 0 if the player must restart.
    uint64_t SeekStart(uint64_t frame) const
    {
        const Route route = RouteTo(frame);
        return route.from ? route.from->position : route.restart ? 0 : position_;
    }

    // Enables or disables snapshots. Disabling them discards existing snapshots.
    void SetSnapshots(bool on)
    {
        options_.snapshots = on;
        if (!on)
        {
            DropSnapshots();
        }
    }

    // Number of retained snapshots, for tests.
    std::size_t SnapshotCount() const
    {
        return saved_.size();
    }

    // The rate of the frames that Render writes. For a player whose rate depends on the set, the rate before Start may
    // be an estimate.
    int SampleRate() const
    {
        if constexpr (kSampleRate != 0)
        {
            return kSampleRate;
        }
        else
        {
            return player_.SampleRate();
        }
    }

    // Current position in frames.
    uint64_t Position() const
    {
        return position_;
    }

    // Frames before the fade starts. Endless playback ignores this and FadeFrames.
    uint64_t PlayFrames() const
    {
        return plan_.fade_start;
    }

    // The length of the fade in frames.
    uint64_t FadeFrames() const
    {
        return plan_.fade;
    }

    // Total length in frames (0 when endless). Before Start, the silence at the start of the sound isn't known yet, and
    // the length assumes none (see TagDuration). Without a length tag, or with skip_end, it is the latest end.
    uint64_t LengthFrames() const
    {
        return options_.endless ? 0 : plan_.end;
    }

    // The frames of silence that the playback writes before the sound.
    uint64_t SilenceFrames() const
    {
        return plan_.silence;
    }

    // The frames from the boot to the first sound, once Start has found it. 0 when the playback didn't look for it.
    uint64_t LeadFrames() const
    {
        return lead_;
    }

    // True when the length comes from the tags of the file or the options rather than the defaults.
    bool HasLengthTag() const
    {
        return plan_.tagged;
    }

    decltype(auto) GetTags() const
    {
        return player_.GetTags();
    }

    decltype(auto) Error() const
    {
        return player_.Error();
    }

    Player& GetPlayer()
    {
        return player_;
    }

    const Player& GetPlayer() const
    {
        return player_;
    }

private:
    using Snapshot = typename SnapshotOf<Player>::Type;

    // A snapshot, and where playback was when it was taken.
    struct SavedState
    {
        uint64_t position = 0;
        std::optional<uint64_t> finished_at;
        std::shared_ptr<const Snapshot> snapshot;
        std::vector<int16_t> pending;
        uint64_t sound_until = 0;
        std::vector<int16_t> held;
        std::optional<uint64_t> cut;
    };

    // How a seek to `frame` gets there. It restores `from` if that's set. Otherwise it restarts if `restart` is set, or
    // renders on from the current position.
    struct Route
    {
        const SavedState* from = nullptr;
        bool restart = false;
    };

    static constexpr std::size_t kSeekBlock = 4096; // frames rendered at a time while seeking or looking for the sound

    uint64_t MsToFrames(long long ms) const
    {
        return player::MsToFrames(ms, SampleRate());
    }

    // The interval between snapshots at the start of a run.
    uint64_t FirstInterval() const
    {
        if constexpr (kSampleRate == 0)
        {
            if (options_.snapshot_interval == 0)
            {
                return 2 * static_cast<uint64_t>(SampleRate());
            }
        }

        return std::max<uint64_t>(options_.snapshot_interval, 1);
    }

    // Takes `options`, drops the snapshots of the set before, and loads a set with `load`. The length then follows from
    // the tags of the new set and the options.
    template <typename Load>
    bool OpenWith(const PlaybackOptions<Player>& options, const Load& load)
    {
        options_ = options;
        options_.fade_exponent = FadeExponentInRange(options.fade_exponent);
        DropSnapshots();
        lead_ = 0;
        pending_.clear();

        if (!load())
        {
            return false;
        }

        ComputeLength();

        return true;
    }

    // Drops every snapshot, the latest one included.
    void DropSnapshots()
    {
        saved_.clear();
        latest_.reset();
    }

    // The times of the tags of the player.
    TagTimes PlayerTagTimes() const
    {
        TagTimes times{player_.LengthMs(), player_.FadeMs()};
        if constexpr (requires { player_.LoopStartMs(); })
        {
            times.loop_start_ms = player_.LoopStartMs();
            times.loop_length_ms = player_.LoopLengthMs();
        }

        return times;
    }

    void ComputeLength()
    {
        // Without a length tag, the defaults apply unless the sound ends by itself first (see End).
        plan_ = PlanTrack(ResolveTrack(PlayerTagTimes(), options_), options_, SampleRate(), lead_);
    }

    // Whether the playback has to find where the sound starts: to skip the silence before it, to count the silence
    // before the track, or to count the length.
    bool NeedsLead() const
    {
        return options_.skip_lead || options_.start_silence_ms > 0 ||
               LengthOriginOf<Player>() == LengthOrigin::kFirstSound;
    }

    // Renders from the start up to the first sound, or up to kMaxLeadMs or the end of the sound without one, and sets
    // lead_. When the playback skips the lead, the frames rendered past the first sound wait in pending_. Otherwise the
    // player starts again. Returns false after an error.
    bool FindLead()
    {
        if (!NeedsLead())
        {
            return true;
        }

        constexpr int kLevel = SoundLevelOf<Player>();
        const auto sound = [](int16_t sample)
        {
            return sample > kLevel || sample < -kLevel;
        };

        const uint64_t limit = MsToFrames(kMaxLeadMs);
        std::vector<int16_t> block(2 * kSeekBlock);
        std::size_t first = 0;
        std::size_t got = 0;
        bool found = false;
        while (!found && lead_ < limit)
        {
            got = player_.Render(block.data(), static_cast<std::size_t>(std::min<uint64_t>(kSeekBlock, limit - lead_)));
            if (got == 0)
            {
                return false;
            }

            const auto it = std::find_if(block.begin(), block.begin() + static_cast<std::ptrdiff_t>(2 * got), sound);
            first = static_cast<std::size_t>(it - block.begin()) / 2;
            found = first < got;
            lead_ += first;
            if (!found && player_.GetState() == Player::State::kFinished)
            {
                break;
            }
        }

        if (!options_.skip_lead)
        {
            return player_.Start();
        }

        if (found)
        {
            pending_.assign(block.begin() + static_cast<std::ptrdiff_t>(2 * first),
                            block.begin() + static_cast<std::ptrdiff_t>(2 * got));
        }

        return true;
    }

    // Records where a sound without a length tag reported its end, as a frame of the output.
    void NoteFinish()
    {
        if (plan_.tagged || finished_at_ || player_.GetState() != Player::State::kFinished)
        {
            return;
        }

        // The player counts frames from its start, the skipped ones included.
        const uint64_t frame = player_.FinishedFrame();
        finished_at_ = plan_.silence + (frame > plan_.skipped ? frame - plan_.skipped : 0);
    }

    // The end of the track. A sound without a length tag ends its tail after it finishes, if that comes first.
    uint64_t End() const
    {
        // A piece that ends, with skip_end, ends end_silence_ms after its last sound, once the playback has rendered up
        // to the end of the fade. The skip never moves the end later.
        if (SkipsEnd())
        {
            return cut_ ? *cut_ : plan_.end;
        }

        if (plan_.tagged || !finished_at_)
        {
            return plan_.end;
        }

        return std::min(plan_.end, *finished_at_ + plan_.tail);
    }

    // The end of the frames that come from the player. Silence follows until End.
    uint64_t SoundEnd() const
    {
        if (options_.endless)
        {
            return UINT64_MAX;
        }

        return std::min(plan_.fade_start + plan_.fade, End());
    }

    // Renders up to `frames` frames (at least 1) of one part of the track from the current position: silence, or the
    // frames of the player with the volume and fade. Returns the frames written, or 0 after an error.
    std::size_t RenderPart(int16_t* out, std::size_t frames)
    {
        const uint64_t sound_end = SoundEnd();
        if (position_ < plan_.silence || position_ >= sound_end)
        {
            const uint64_t silent_end = position_ < plan_.silence ? plan_.silence : UINT64_MAX;
            const auto n = static_cast<std::size_t>(std::min<uint64_t>(frames, silent_end - position_));
            std::fill(out, out + 2 * n, int16_t{0});
            position_ += n;
            return n;
        }

        const auto n = static_cast<std::size_t>(std::min<uint64_t>(frames, sound_end - position_));
        if (SkipsEnd())
        {
            return RenderEnding(out, n, sound_end);
        }

        const std::size_t got = Pull(out, n);
        if (got == 0)
        {
            return 0;
        }

        ApplyGain(out, got, position_);
        position_ += got;
        NoteFinish();

        // A sound that finished in these frames may end inside them.
        const uint64_t end = End();
        if (!options_.endless && position_ > end)
        {
            const uint64_t over = position_ - end;
            position_ = end;
            return got - static_cast<std::size_t>(over);
        }

        return got;
    }

    // Whether the track is a piece that ends, and stops end_silence_ms after its last sound
    // (PlaybackOptions::skip_end).
    bool SkipsEnd() const
    {
        return !options_.endless && options_.skip_end && options_.end_silence_ms >= 0 && plan_.ending;
    }

    // Renders up to `frames` frames of the sound of a piece that ends, with skip_end, up to `sound_end`. The frames up
    // to end_silence_ms after the last sound, and before the end without the skip, play as they come. Past them, the
    // playback renders on into held_ until it finds sound or reaches `sound_end`. Without more sound, the track ends
    // end_silence_ms after the last sound. Returns the frames written, or 0 at the end or after an error.
    std::size_t RenderEnding(int16_t* out, std::size_t frames, uint64_t sound_end)
    {
        while (true)
        {
            const uint64_t held_end = position_ + held_.size() / 2;
            const bool unsure = sound_until_ + plan_.tail <= position_;
            if (held_end >= sound_end || (held_.size() / 2 >= frames && !unsure))
            {
                break;
            }

            if (!Hold(static_cast<std::size_t>(std::min<uint64_t>(kSeekBlock, sound_end - held_end))))
            {
                return 0;
            }
        }

        // Once the playback has every frame up to the end of the fade, the last sound is known.
        const uint64_t safe = std::min(sound_until_ + plan_.tail, plan_.end);
        if (position_ + held_.size() / 2 >= sound_end)
        {
            cut_ = safe;
        }

        if (position_ >= safe)
        {
            return 0;
        }

        const auto n = static_cast<std::size_t>(std::min<uint64_t>({frames, held_.size() / 2, safe - position_}));
        std::copy(held_.begin(), held_.begin() + static_cast<std::ptrdiff_t>(2 * n), out);
        held_.erase(held_.begin(), held_.begin() + static_cast<std::ptrdiff_t>(2 * n));
        position_ += n;

        return n;
    }

    // Renders `frames` frames of the sound into held_ with their gains, and moves sound_until_ past their last sound.
    // Returns false after an error.
    bool Hold(std::size_t frames)
    {
        const uint64_t from = position_ + held_.size() / 2;
        std::vector<int16_t> block(2 * frames);
        const std::size_t got = Pull(block.data(), frames);
        if (got == 0)
        {
            return false;
        }

        ApplyGain(block.data(), got, from);
        for (std::size_t i = 0; i < 2 * got; i++)
        {
            if (block[i] > kSilenceLevel || block[i] < -kSilenceLevel)
            {
                sound_until_ = from + i / 2 + 1;
            }
        }

        held_.insert(held_.end(), block.begin(), block.begin() + static_cast<std::ptrdiff_t>(2 * got));

        return true;
    }

    // Takes `frames` frames of the sound: those that wait in pending_ first, then the player's. Returns fewer after an
    // error.
    std::size_t Pull(int16_t* out, std::size_t frames)
    {
        const std::size_t waiting = std::min(frames, pending_.size() / 2);
        if (waiting > 0)
        {
            std::copy(pending_.begin(), pending_.begin() + static_cast<std::ptrdiff_t>(2 * waiting), out);
            pending_.erase(pending_.begin(), pending_.begin() + static_cast<std::ptrdiff_t>(2 * waiting));
        }

        if (waiting == frames)
        {
            return frames;
        }

        return waiting + player_.Render(out + 2 * waiting, frames - waiting);
    }

    // Applies the volume and the fade to `frames` frames from the output frame `from`.
    void ApplyGain(int16_t* out, std::size_t frames, uint64_t from) const
    {
        const double volume = player_.Volume();
        const uint64_t fade_start = plan_.fade_start;
        const bool fading = !options_.endless && from + frames > fade_start && plan_.fade > 0;
        if (volume == 1.0 && !fading)
        {
            return;
        }

        for (std::size_t i = 0; i < frames; i++)
        {
            double gain = volume;
            const uint64_t f = from + i;
            if (fading && f >= fade_start)
            {
                const double remaining = 1.0 - static_cast<double>(f - fade_start) / static_cast<double>(plan_.fade);
                gain *= FadeGain(remaining, options_.fade_exponent);
            }

            for (int c = 0; c < 2; c++)
            {
                const double v = std::round(out[2 * i + c] * gain);
                out[2 * i + c] = static_cast<int16_t>(std::clamp(v, -32768.0, 32767.0));
            }
        }
    }

    Route RouteTo(uint64_t frame) const
    {
        // Use the latest snapshot at or before the target. When the current position is nearer and the player can
        // continue from it, continue from there instead.
        const bool can_go_on =
            player_.GetState() == Player::State::kPlaying || player_.GetState() == Player::State::kFinished;
        const auto it = std::ranges::upper_bound(saved_, frame, {}, &SavedState::position);
        const SavedState* from = it == saved_.begin() ? nullptr : &*std::prev(it);
        if (from && (!can_go_on || frame < position_ || from->position > position_))
        {
            return {from, false};
        }

        return {nullptr, !can_go_on || frame < position_};
    }

    // Takes a snapshot if this stretch of interval_ frames has none at or before the current position. The new snapshot
    // replaces a later one in the same stretch. A seek back can leave such a snapshot. Each stretch then keeps its
    // earliest snapshot. The thinning keeps that one too.
    void SaveIfDue()
    {
        if constexpr (HasSnapshots<Player>)
        {
            if (!options_.snapshots)
            {
                return;
            }

            const uint64_t stretch = position_ / interval_;
            const auto it = std::ranges::upper_bound(saved_, position_, {}, &SavedState::position);
            if (it != saved_.begin() && std::prev(it)->position / interval_ == stretch)
            {
                return;
            }

            std::shared_ptr<const Snapshot> snapshot = player_.Save(latest_.get());
            if (!snapshot)
            {
                return;
            }

            latest_ = snapshot;
            if (it != saved_.end() && it->position / interval_ == stretch)
            {
                *it = {position_, finished_at_, std::move(snapshot), pending_, sound_until_, held_, cut_};
                return;
            }

            saved_.insert(it, {position_, finished_at_, std::move(snapshot), pending_, sound_until_, held_, cut_});

            // Double the interval and keep the first snapshot in each new interval.
            while (saved_.size() > std::max<std::size_t>(options_.max_snapshots, 1))
            {
                interval_ *= 2;
                std::vector<SavedState> kept;
                for (SavedState& s : saved_)
                {
                    if (kept.empty() || kept.back().position / interval_ != s.position / interval_)
                    {
                        kept.push_back(std::move(s));
                    }
                }

                saved_ = std::move(kept);
            }
        }
    }

    Player player_;
    PlaybackOptions<Player> options_;
    TrackFrames plan_;
    uint64_t lead_ = 0; // the frames from the boot to the first sound (see FindLead)
    uint64_t position_ = 0;
    std::optional<uint64_t> finished_at_; // the frame at which the sound reported its end (untagged files)
    std::vector<int16_t> pending_;        // frames of the sound rendered past the first sound, not yet written
    uint64_t sound_until_ = 0;            // the output frame after the last sound so far (skip_end)
    std::vector<int16_t> held_;           // frames of the sound from position_ on, with their gains (skip_end)
    std::optional<uint64_t> cut_;         // the end of a piece that ends, once its last sound is known (skip_end)
    std::vector<int16_t> scratch_;

    // Declared after player_ so snapshots release their references to the objects of the player before the player is
    // destroyed.
    std::vector<SavedState> saved_; // in order of position, at most one in each stretch of interval_ frames

    // Last snapshot taken or restored. The next snapshot shares pages with it. That holds even if it is no longer in
    // saved_.
    std::shared_ptr<const Snapshot> latest_;

    uint64_t interval_ = 0;
};

} // namespace xsflib::player
