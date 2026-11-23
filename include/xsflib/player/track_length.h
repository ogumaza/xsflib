// SPDX-License-Identifier: MIT

// The length of a track: what a player type declares for the playback (snapshots, where the length counts from, the
// level of the first sound), the curve of the fade, the options of a playback (PlaybackOptions), and the times and
// frames of the parts of a track from its tags and the options. xsflib/player/playback.h plays a track by them.

#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

#include "xsflib/psf/psf.h"

namespace xsflib::player
{

// Whether `Player` can take snapshots of its emulation and restore them.
template <typename Player>
concept HasSnapshots = requires { typename Player::Snapshot; };

// The type of the snapshots of a player, or void for a player that takes none.
template <typename Player>
struct SnapshotOf
{
    using Type = void;
};

template <HasSnapshots Player>
struct SnapshotOf<Player>
{
    using Type = typename Player::Snapshot;
};

// Where the length tag of a file counts from: the boot of the emulation, or the first sound. A player type gives it as
// kLengthOrigin. Without it, the length counts from the boot. The settings of a player (xsflib/player/settings.h), and
// so the plugins and the play tools, require it.
enum class LengthOrigin
{
    kBoot,
    kFirstSound,
};

template <typename Player>
constexpr LengthOrigin LengthOriginOf()
{
    if constexpr (requires { Player::kLengthOrigin; })
    {
        return Player::kLengthOrigin;
    }
    else
    {
        return LengthOrigin::kBoot;
    }
}

// The first sound is the first sample louder than this: 0, the first sample that isn't 0. A player type can give
// another level as kSoundLevel.
constexpr int kSoundLevel = 0;

template <typename Player>
constexpr int SoundLevelOf()
{
    if constexpr (requires { Player::kSoundLevel; })
    {
        return Player::kSoundLevel;
    }
    else
    {
        return kSoundLevel;
    }
}

// The search for the first sound ends here. A sound that is silent this long has its lead skipped this far.
constexpr long long kMaxLeadMs = 30000;

// A fade longer than this is the fade of a loop or of a held sound. A shorter one ends a piece that ends.
constexpr long long kLoopFadeMinMs = 2000;

// Without a silence after the track (PlaybackOptions::end_silence_ms), a sound without a length tag plays on this long
// after it reports that it finished.
constexpr long long kUntaggedTailMs = 500;

// The exponent p of the fade curve. The gain of the fade is (1 - t/D)^p, where t is the time into the fade and D is the
// length of the fade. The default, 2, is the square: fades on official soundtrack albums follow about that curve. 1 is
// a linear fade.
constexpr double kDefaultFadeExponent = 2.0;
constexpr double kMinFadeExponent = 0.5;
constexpr double kMaxFadeExponent = 4.0;

// `exponent` clamped to the range from kMinFadeExponent to kMaxFadeExponent. A NaN gives the default.
inline double FadeExponentInRange(double exponent)
{
    if (std::isnan(exponent))
    {
        return kDefaultFadeExponent;
    }

    return std::clamp(exponent, kMinFadeExponent, kMaxFadeExponent);
}

// The gain of a fade with the curve `exponent`, where `remaining` is the share of the fade still to play. The square
// and the linear fade take no std::pow. Every platform then renders them the same, sample for sample. Other exponents
// go through std::pow, and their samples may differ by a step between the maths libraries of the platforms.
inline double FadeGain(double remaining, double exponent)
{
    if (exponent == 2.0)
    {
        return remaining * remaining;
    }

    if (exponent == 1.0)
    {
        return remaining;
    }

    return std::pow(remaining, exponent);
}

// `ms` milliseconds in frames at `rate`, rounded down. A negative time is 0 frames.
inline uint64_t MsToFrames(long long ms, int rate)
{
    return ms <= 0 ? 0 : static_cast<uint64_t>(ms) * static_cast<uint64_t>(rate) / 1000;
}

// How a Playback plays: the length and fade of a file without a length tag, endless play, overrides of the tags, the
// fade curve, the silences, the loops and the snapshots for seeks. The defaults play a file from its boot to the end of
// its fade, with no silence added. AlbumOptions (xsflib/player/settings.h) gives the options of a player.
template <typename Player>
struct PlaybackOptions
{
    // The defaults of default_length_ms and default_fade_ms. The help of a play tool, the preferences of a foobar2000
    // component and the options page of an XMPlay plugin show them in whole seconds.
    static constexpr long long kDefaultLengthMs = 150000;
    static constexpr long long kDefaultFadeMs = 10000;
    static_assert(kDefaultLengthMs % 1000 == 0 && kDefaultFadeMs % 1000 == 0);

    // Length and fade used when a file has no length tag.
    long long default_length_ms = kDefaultLengthMs;
    long long default_fade_ms = kDefaultFadeMs;

    // Whether playback is endless. Endless playback ignores the length and fade, and doesn't stop at the end of the
    // sound.
    bool endless = false;

    // Overrides of the length and fade tags (ignored when negative).
    long long length_override_ms = -1;
    long long fade_override_ms = -1;

    // The exponent of the fade curve (see kDefaultFadeExponent). Playback clamps it to the range from kMinFadeExponent
    // to kMaxFadeExponent. It changes only how the fade sounds, never a file.
    double fade_exponent = kDefaultFadeExponent;

    // Whether the playback skips the silence before the first sound.
    bool skip_lead = false;

    // The silence before the track. Without skip_lead, the silence at the start of the sound counts toward it.
    long long start_silence_ms = 0;

    // The passes of a loop: 0 plays the length tag. A number requires the loop tags. A file without them plays its
    // length tag.
    int loops = 0;

    // A loop whose two passes take longer than this plays one pass (0 turns this off). It requires the loop tags.
    long long long_loop_ms = 0;

    // The fade of a loop or of a held sound, in place of its fade tag (ignored when negative): see kLoopFadeMinMs.
    long long loop_fade_ms = -1;

    // The silence after the track (ignored when negative). After a loop, it follows the fade. After a piece that ends,
    // the fade counts toward it. A sound without a length tag plays on this long after it finishes. When negative, no
    // silence follows a track, and a sound without a length tag plays on for kUntaggedTailMs.
    long long end_silence_ms = -1;

    // Whether every file plays the default length and fade, whatever its length, fade and loop tags.
    bool ignore_tags = false;

    // Whether a piece that ends stops end_silence_ms after its last sound (kSilenceLevel), in place of the silence that
    // its length tag contains. It requires end_silence_ms, and never moves the end later. A loop and a file without a
    // length tag don't change.
    bool skip_end = false;

    // Whether the playback takes snapshots while rendering. Snapshots make seeks quick. They cost a little time and
    // memory. A render that never seeks can save that. A player without snapshots ignores this and the two settings
    // below.
    bool snapshots = true;

    // Initial interval between snapshots, in frames: a seek renders up to this much. Shorter intervals reduce rendering
    // time when seeking. They cost more time and memory spent saving states. For a player whose rate depends on the
    // set, 0 means 2 seconds at the rate of the set.
    uint64_t snapshot_interval = 2 * static_cast<uint64_t>(Player::kSampleRate);

    // Maximum number of snapshots. Past it, the playback doubles the interval and discards every other snapshot. Memory
    // use then stays bounded for long or endless tracks.
    std::size_t max_snapshots = 128;
};

// The times of the length, fade and loop tags of a file, in milliseconds (negative when a tag is missing).
struct TagTimes
{
    long long length_ms = -1;
    long long fade_ms = -1;
    long long loop_start_ms = -1;  // the start of the loop
    long long loop_length_ms = -1; // one pass of the loop
};

inline TagTimes TagTimesOf(const psf::Tags& tags)
{
    return {psf::TagTimeMs(tags, "length"), psf::TagTimeMs(tags, "fade"), psf::TagTimeMs(tags, "loop_start"),
            psf::TagTimeMs(tags, "loop_length")};
}

// The play time of a file before its fade, and the length of the fade. `tagged` is false when the defaults give the
// length. `loop` is true for a loop or a held sound: a file with loop tags, or with a fade longer than kLoopFadeMinMs.
struct TrackLength
{
    long long play_ms = 0;
    long long fade_ms = 0;
    bool tagged = false;
    bool loop = false;
};

// The length for a file whose length and fade tags give `length_ms` and `fade_ms` (negative when a tag is missing).
// Without a length tag, the file gets the default length. It also gets the default fade unless it has a fade tag.
template <typename Player>
TrackLength ResolveLength(long long length_ms, long long fade_ms, const PlaybackOptions<Player>& options)
{
    if (length_ms < 0)
    {
        return {options.default_length_ms, fade_ms >= 0 ? fade_ms : options.default_fade_ms};
    }

    return {length_ms, fade_ms >= 0 ? fade_ms : 0, true};
}

// The length of `passes` passes of the loop in `tags`. `tags` has loop tags. The length tag ends the passes that it
// contains: (length - loop_start) / loop_length, rounded up, and at least one. A length at or below loop_start contains
// one. Each pass more or less moves the end of the length tag by loop_length. A loop that starts before the first sound
// has loop_start 0 and a length shorter than loop_start plus its passes, and the maker of a set may shorten a length by
// hand.
inline long long PassesLength(const TagTimes& tags, int passes)
{
    const long long tagged =
        std::max((tags.length_ms - tags.loop_start_ms + tags.loop_length_ms - 1) / tags.loop_length_ms, 1LL);

    return tags.length_ms + (passes - tagged) * tags.loop_length_ms;
}

// The passes that `options` give a loop of `loop_length_ms`, or 0 for its length tag.
template <typename Player>
int PassesOf(long long loop_length_ms, const PlaybackOptions<Player>& options)
{
    if (options.long_loop_ms > 0 && 2 * loop_length_ms > options.long_loop_ms)
    {
        return 1;
    }

    return std::max(options.loops, 0);
}

// The length for a file with the tag times `tags`, with the passes, fades, overrides and defaults of `options`.
template <typename Player>
TrackLength ResolveTrack(const TagTimes& tags, const PlaybackOptions<Player>& options)
{
    const TagTimes used = options.ignore_tags ? TagTimes{} : tags;
    const bool looped = used.length_ms >= 0 && used.loop_start_ms >= 0 && used.loop_length_ms > 0;

    long long length = used.length_ms;
    if (looped)
    {
        if (const int passes = PassesOf(used.loop_length_ms, options); passes > 0)
        {
            length = PassesLength(used, passes);
        }
    }

    if (options.length_override_ms >= 0)
    {
        length = options.length_override_ms;
    }

    TrackLength track = ResolveLength(length, used.fade_ms, options);
    const bool fade_override = options.fade_override_ms >= 0;
    track.loop = looped || (fade_override ? options.fade_override_ms : track.fade_ms) > kLoopFadeMinMs;
    if (fade_override)
    {
        track.fade_ms = options.fade_override_ms;
    }
    else if (options.loop_fade_ms >= 0 && track.loop)
    {
        track.fade_ms = options.loop_fade_ms;
    }

    return track;
}

// The length for a file with `tags`: ResolveTrack with the times of its length, fade and loop tags.
template <typename Player>
TrackLength TagLength(const psf::Tags& tags, const PlaybackOptions<Player>& options)
{
    return ResolveTrack(TagTimesOf(tags), options);
}

// Where the parts of a track start and end, in frames of the output.
struct TrackFrames
{
    uint64_t silence = 0;    // the silence that the playback writes before the sound
    uint64_t skipped = 0;    // the frames at the start of the sound that the playback skips
    uint64_t fade_start = 0; // the first frame of the fade
    uint64_t fade = 0;       // the frames of the fade
    uint64_t end = 0;        // the end of the track, or the latest end of a track without a length tag
    uint64_t tail = 0;       // the frames that a sound without a length tag plays after it finishes
    bool tagged = false;     // whether `end` comes from the tags or the overrides rather than the defaults
    bool ending = false;     // whether the track is a piece that ends: tagged, and not a loop
};

// The parts of a track of `length` at `rate`, whose sound starts `lead` frames after the boot.
template <typename Player>
TrackFrames PlanTrack(const TrackLength& length, const PlaybackOptions<Player>& options, int rate, uint64_t lead)
{
    TrackFrames plan;
    const uint64_t silence = MsToFrames(options.start_silence_ms, rate);
    plan.skipped = options.skip_lead ? lead : 0;
    plan.silence = options.skip_lead ? silence : silence - std::min(silence, lead);

    // The output frame at which the length counts: the boot or the first sound. A boot that the playback skipped is
    // before the start of the output. The fade starts after the silence before the track at the earliest.
    int64_t counted_from = static_cast<int64_t>(plan.silence) - static_cast<int64_t>(plan.skipped);
    if constexpr (LengthOriginOf<Player>() == LengthOrigin::kFirstSound)
    {
        counted_from += static_cast<int64_t>(lead);
    }

    const int64_t fade_start = counted_from + static_cast<int64_t>(MsToFrames(length.play_ms, rate));
    plan.fade_start = static_cast<uint64_t>(std::max(fade_start, static_cast<int64_t>(plan.silence)));
    plan.fade = MsToFrames(length.fade_ms, rate);
    plan.tagged = length.tagged;
    plan.ending = length.tagged && !length.loop;

    const uint64_t fade_end = plan.fade_start + plan.fade;
    if (options.end_silence_ms < 0)
    {
        plan.end = fade_end;
        plan.tail = MsToFrames(kUntaggedTailMs, rate);
        return plan;
    }

    // A piece that ends has its last sound at the start of the fade. Its fade counts toward the silence after it.
    const uint64_t after = MsToFrames(options.end_silence_ms, rate);
    plan.end = length.tagged && !length.loop ? plan.fade_start + std::max(plan.fade, after) : fade_end + after;
    plan.tail = after;

    return plan;
}

// The frames at `rate` of a track of a file with `tags`, before the playback has found the first sound. It is exact
// when the length counts from the first sound and the playback skips the silence before it. Otherwise the silence at
// the start of the sound can change it. For a file without a length tag, it is the latest end.
template <typename Player>
uint64_t TagDuration(const psf::Tags& tags, const PlaybackOptions<Player>& options, int rate)
{
    return PlanTrack(TagLength(tags, options), options, rate, 0).end;
}

// TagDuration in seconds, for a plugin that shows the duration of a file before it plays it. A player whose rate
// depends on the set counts at 1,000 frames a second.
template <typename Player>
double TagSeconds(const psf::Tags& tags, const PlaybackOptions<Player>& options)
{
    constexpr int kRate = Player::kSampleRate != 0 ? Player::kSampleRate : 1000;

    return static_cast<double>(TagDuration(tags, options, kRate)) / kRate;
}

} // namespace xsflib::player
