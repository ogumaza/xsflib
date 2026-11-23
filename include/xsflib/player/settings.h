// SPDX-License-Identifier: MIT

// The settings of a player that shape a track like a track of an album: the silence at the start, the silences before
// and after a track, the passes of a loop and its fade, whether the tags count, and the silence at the end. The
// preferences of a foobar2000 component and the options page of an XMPlay plugin keep them as whole numbers in the
// units that they show. The defaults are those of a player, and AlbumOptions gives a PlaybackOptions with them.

#pragma once

#include <algorithm>

#include "xsflib/player/playback.h"

namespace xsflib::player
{

// "One pass for long loops" by default, in minutes. 0 turns it off.
constexpr int kDefaultLongLoopMinutes = 0;

// "Skip silence at the end" by default.
constexpr bool kDefaultSkipEnd = true;

// The fade of a file without a length tag, in seconds. PlaybackOptions keeps its default of
// PlaybackOptions::kDefaultFadeMs.
constexpr int kDefaultFadeSeconds = 7;

// Whether `Player` declares where its length tags count from (kLengthOrigin, xsflib/player/playback.h). A player whose
// options come from the settings requires it: without it, the length counts from the boot.
template <typename Player>
concept HasLengthOrigin = requires { Player::kLengthOrigin; };

// The largest value of each setting.
constexpr int kMaxSilenceMs = 10000;
constexpr int kMaxLoops = 99;
constexpr int kMaxLongLoopMinutes = 600;
constexpr int kMaxLoopFadeSeconds = 3600;

// The settings, with their defaults.
struct TrackSettings
{
    bool skip_lead = true;                           // skip the silence at the start
    int start_silence_ms = 500;                      // the silence before a track
    int loops = 0;                                   // the passes of a loop, or 0 for its length tag
    int long_loop_minutes = kDefaultLongLoopMinutes; // one pass for loops whose two passes take longer, or 0 for off
    int loop_fade_seconds = 0;                       // the fade of a loop, or 0 for its fade tag
    int end_silence_ms = 1000;                       // the silence after a track
    bool ignore_tags = false;                        // play every file for the default length and fade
    bool skip_end = kDefaultSkipEnd;                 // end a piece that ends at end_silence_ms after its last sound
};

// Sets the options that `settings` give. A value out of its range is clamped.
template <typename Player>
void ApplyTrackSettings(const TrackSettings& settings, PlaybackOptions<Player>& options)
{
    static_assert(HasLengthOrigin<Player>, "the player requires kLengthOrigin: where its length tags count from");

    const int loop_fade_seconds = std::clamp(settings.loop_fade_seconds, 0, kMaxLoopFadeSeconds);
    options.skip_lead = settings.skip_lead;
    options.start_silence_ms = std::clamp(settings.start_silence_ms, 0, kMaxSilenceMs);
    options.loops = std::clamp(settings.loops, 0, kMaxLoops);
    options.long_loop_ms = std::clamp(settings.long_loop_minutes, 0, kMaxLongLoopMinutes) * 60000LL;
    options.loop_fade_ms = loop_fade_seconds > 0 ? loop_fade_seconds * 1000LL : -1;
    options.end_silence_ms = std::clamp(settings.end_silence_ms, 0, kMaxSilenceMs);
    options.ignore_tags = settings.ignore_tags;
    options.skip_end = settings.skip_end;
}

// The options of a player: the defaults of PlaybackOptions with those of TrackSettings, and the default fade of
// kDefaultFadeSeconds.
template <typename Player>
PlaybackOptions<Player> AlbumOptions()
{
    PlaybackOptions<Player> options;
    options.default_fade_ms = kDefaultFadeSeconds * 1000LL;
    ApplyTrackSettings(TrackSettings{}, options);

    return options;
}

} // namespace xsflib::player
