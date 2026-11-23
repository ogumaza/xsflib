// SPDX-License-Identifier: MIT

// Renders a Playback ahead of the reader on a worker thread and buffers the audio. Seeks within the buffer are instant.
// Seeks further ahead wait for the worker to reach the target. Seeking back before the buffered audio calls
// Playback::Seek. Playback::Seek restores a snapshot, or renders from the start for a player without snapshots.
//
// A track that fits within the buffer limit stays buffered in full, and requires no snapshots. Once the track has been
// rendered to the end, every seek is instant. Rendering ahead does the work of normal playback sooner. The worker keeps
// one core busy until it reaches the end of the track or the buffer limit. Buffered audio uses about 7.3 MiB per minute
// at 32,000 Hz.
//
// Playback starts after a pre-roll. After the start and after each seek, Read waits until the frames of the pre-roll
// are buffered ahead of the read position, or until the track ends or fails. Playback then starts with a few seconds of
// lead. Without the pre-roll, the lead would start at one chunk. A slow second early in a track could then run the
// output of the program dry, even in a track that renders faster than real time on average. A seek into audio that is
// already buffered, with the length of the pre-roll after it, is still instant.
//
// A foobar2000 component or an XMPlay plugin reads the buffer on its decoding thread.

#pragma once

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "xsflib/player/playback.h"

namespace xsflib::player
{

class RenderAhead
{
public:
    // Audio source for the worker: a Playback or a test substitute. Only the worker calls it after it starts.
    class Source
    {
    public:
        virtual ~Source() = default;

        // Like Playback::Render: up to `frames` stereo frames, fewer at the end, and 0 after it or after an error.
        virtual std::size_t Render(int16_t* out, std::size_t frames) = 0;

        // Like Playback::Seek: returns false when `abort` stopped it, or after an error.
        virtual bool Seek(uint64_t frame, const std::function<bool()>& abort) = 0;

        // The frame the next Render starts at.
        virtual uint64_t Position() const = 0;

        // The frame a seek to `frame` would start rendering from (see Playback::SeekStart).
        virtual uint64_t SeekStart(uint64_t frame) const = 0;

        // Returns the reason rendering stopped early, or an empty string if no error occurred.
        virtual std::string Error() const = 0;
    };

    // Buffered range for tests: frames [start, end), and whether the track ends at `end`.
    struct Kept
    {
        uint64_t start = 0;
        uint64_t end = 0;
        bool ended = false;
    };

    // Takes ownership of a started Playback and begins rendering. A track that fits in `keep_frames` has its snapshots
    // disabled. All its rendered audio stays in the buffer. The pre-roll is PreRollFrames.
    template <typename Player>
        requires(Player::kSampleRate != 0)
    explicit RenderAhead(std::unique_ptr<Playback<Player>> playback,
                         uint64_t keep_frames = KeepFrames(Player::kSampleRate))
        : RenderAhead(FromPlayback(std::move(playback), keep_frames), keep_frames, Player::kSampleRate,
                      PreRollFrames(Player::kSampleRate))
    {
    }

    // The same for a player whose rate depends on the set. The limit and the pre-roll are KeepFrames and PreRollFrames
    // at the rate that Start settled.
    template <typename Player>
        requires(Player::kSampleRate == 0)
    explicit RenderAhead(std::unique_ptr<Playback<Player>> playback) : RenderAhead(AtItsRate(std::move(playback)))
    {
    }

    // Takes ownership of a source that renders at `sample_rate`, and starts rendering from its current position. Read
    // waits for `pre_roll_frames` after the start and after each seek. A pre-roll over `keep_frames` is cut to it.
    RenderAhead(std::unique_ptr<Source> source, uint64_t keep_frames, int sample_rate, uint64_t pre_roll_frames = 0);

    RenderAhead(const RenderAhead&) = delete;
    RenderAhead& operator=(const RenderAhead&) = delete;

    // Stops the worker and waits for it to exit. The worker finishes the chunk it's rendering. It abandons a seek after
    // the current block.
    ~RenderAhead();

    // The buffer limit at `sample_rate`: 10 minutes plus a 10-second fade, enough for the longest track that the length
    // analysis gives under its default limit (rip::LengthRules::max_ms). A longer track, from a measure under the long
    // limit, keeps its snapshots. The buffer is about 75 MiB at 32,000 Hz.
    static constexpr uint64_t KeepFrames(int sample_rate)
    {
        return 610 * static_cast<uint64_t>(sample_rate);
    }

    // The pre-roll at `sample_rate`: 3 seconds. A track that renders at twice real time then plays 1.5 s after its
    // start or a seek.
    static constexpr uint64_t PreRollFrames(int sample_rate)
    {
        return 3 * static_cast<uint64_t>(sample_rate);
    }

    // Copies up to `frames` stereo frames (interleaved L, R) from the read position into `out`. Moves the read position
    // past them. Waits, polling `abort`, until the worker has rendered at least one frame. The first Read after the
    // start or a seek waits for the pre-roll instead. Returns the number of frames copied. That's 0 at the end of the
    // track, after an error (see Error()) or when `abort` returned true.
    std::size_t Read(int16_t* out, std::size_t frames, const std::function<bool()>& abort = {});

    // Moves the read position to `frame` and returns immediately. The next Read waits until the pre-roll is buffered
    // from `frame` on.
    void Seek(uint64_t frame);

    // The read position.
    uint64_t Position() const;

    // Returns the error, or an empty string if none occurred. Read returns the audio before the error first.
    std::string Error() const;

    Kept GetKept() const;

private:
    // A Playback as the source of the worker.
    template <typename Player>
    class PlaybackSource final : public Source
    {
    public:
        explicit PlaybackSource(std::unique_ptr<Playback<Player>> playback) : playback_(std::move(playback))
        {
        }

        std::size_t Render(int16_t* out, std::size_t frames) override
        {
            return playback_->Render(out, frames);
        }

        bool Seek(uint64_t frame, const std::function<bool()>& abort) override
        {
            return playback_->Seek(frame, abort);
        }

        uint64_t Position() const override
        {
            return playback_->Position();
        }

        uint64_t SeekStart(uint64_t frame) const override
        {
            return playback_->SeekStart(frame);
        }

        std::string Error() const override
        {
            const Player& player = playback_->GetPlayer();
            return player.GetState() == Player::State::kError ? player.Error() : std::string();
        }

    private:
        std::unique_ptr<Playback<Player>> playback_;
    };

    // A source with the limit, the rate and the pre-roll that go with it, for a player whose rate depends on the set.
    struct RatedSource
    {
        std::unique_ptr<Source> source;
        uint64_t keep_frames = 0;
        int sample_rate = 0;
        uint64_t pre_roll_frames = 0;
    };

    explicit RenderAhead(RatedSource rated)
        : RenderAhead(std::move(rated.source), rated.keep_frames, rated.sample_rate, rated.pre_roll_frames)
    {
    }

    template <typename Player>
    static std::unique_ptr<Source> FromPlayback(std::unique_ptr<Playback<Player>> playback, uint64_t keep_frames)
    {
        // A track that fits stays buffered in full. Seeking then never requires a snapshot.
        const uint64_t length = playback->LengthFrames();
        if (length != 0 && length <= keep_frames)
        {
            playback->SetSnapshots(false);
        }

        return std::make_unique<PlaybackSource<Player>>(std::move(playback));
    }

    template <typename Player>
    static RatedSource AtItsRate(std::unique_ptr<Playback<Player>> playback)
    {
        const int sample_rate = playback->SampleRate();
        const uint64_t keep_frames = KeepFrames(sample_rate);
        std::unique_ptr<Source> source = FromPlayback(std::move(playback), keep_frames);

        return {std::move(source), keep_frames, sample_rate, PreRollFrames(sample_rate)};
    }

    void Run();
    void Loop();

    // Handles the latest seek for Loop, with `lock` held. `held` counts the rendered frames that wait to be buffered.
    // Seeks the source and discards the buffer and `held` when the target is neither buffered nor quicker to reach by
    // rendering on. Returns true after such a seek, with `lock` held again.
    bool HandleSeek(std::unique_lock<std::mutex>& lock, std::size_t& held);

    // Copies frames [from, from + frames) from the buffer.
    void Copy(int16_t* out, uint64_t from, std::size_t frames) const;

    // Appends frames to the buffer.
    void Append(const int16_t* pcm, std::size_t frames);

    // Discards the oldest blocks before the read position while the buffer holds more than keep_ frames.
    void DropBehind();

    // Checks whether `frames` more fit once DropBehind has discarded what it can. The buffer may hold at most keep_ +
    // block_ + one chunk. Rendering on while fewer than keep_ frames are ahead of the read position stays within that.
    // A backward seek while a chunk is rendering can leave fewer blocks to discard, though. The worker then keeps the
    // chunk until the reader advances.
    bool HasRoom(std::size_t frames) const;

    std::unique_ptr<Source> source_;
    const uint64_t keep_;
    const std::size_t block_; // frames per buffer block
    const uint64_t pre_roll_; // frames buffered ahead before the first Read after the start or a seek returns

    mutable std::mutex mutex_;
    std::condition_variable rendered_; // the worker has rendered, reached the end, failed, moved or stopped
    std::condition_variable wanted_;   // the reader has read, sought or requested a stop

    // Guarded by mutex_.
    std::deque<std::vector<int16_t>> blocks_; // frames [start_, end_), block_ in each but the last
    uint64_t start_ = 0;
    uint64_t end_ = 0;     // the source's position, except while the worker moves it
    uint64_t read_ = 0;    // the read position
    uint64_t handled_ = 0; // latest seek handled by the worker
    bool rolling_ = false; // Read has returned audio since the start or the latest seek
    bool ended_ = false;
    bool done_ = false; // the worker has exited
    std::string error_;

    // Changed with mutex_ held, and read without it by the abort check of a seek.
    std::atomic<uint64_t> seeks_{0}; // counts Seek calls
    std::atomic<bool> stop_{false};

    std::thread thread_; // started by the constructor once the rest is set up, and joined by the destructor
};

} // namespace xsflib::player
