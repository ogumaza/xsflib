// SPDX-License-Identifier: MIT

// Tests the silences, loops and fades of Playback (xsflib/player/playback.h) and the settings of a player
// (xsflib/player/settings.h), with the lead players of lead_players.h at 1,000 Hz: a millisecond is a frame. Each
// setting is checked alone, then all of them together. Seeks land in each part of a track, forward and backward, and a
// snapshot taken in each part restores there.

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "lead_players.h"
#include "left_samples.h"
#include "xsflib/player/playback.h"
#include "xsflib/player/render_ahead.h"
#include "xsflib/player/settings.h"
#include "xsflib/rip/length.h"
#include "xsflib/testing/check.h"
#include "xsflib/testing/sets.h"

using namespace xsflib::player;
using lead_players::Ending;
using lead_players::LeadPlayer;
using lead_players::Loop;
using lead_players::SetRateLeadPlayer;
using lead_players::SnapshotLeadPlayer;
using lead_players::Sound;
using lead_players::Track;
using xsflib::testing::Check;

namespace
{

using Boot = LeadPlayer<LengthOrigin::kBoot>;
using First = LeadPlayer<LengthOrigin::kFirstSound>;
using SnapshotBoot = SnapshotLeadPlayer<LengthOrigin::kBoot>;
using SnapshotFirst = SnapshotLeadPlayer<LengthOrigin::kFirstSound>;

// A player whose sound is a sample louder than -72 dB.
class LevelPlayer : public Boot
{
public:
    static constexpr int kSoundLevel = xsflib::rip::kSilenceLevel;
};

template <typename Player>
std::vector<int16_t> RenderAll(Playback<Player>& playback, std::size_t limit = SIZE_MAX)
{
    return LeftSamples([&playback](int16_t* out, std::size_t frames) { return playback.Render(out, frames); }, limit);
}

// The interleaved frames of a whole playback of `track` with `options`.
template <typename Player>
std::vector<int16_t> PlayBoth(const Track& track, const PlaybackOptions<Player>& options)
{
    Playback<Player> playback;
    playback.Open(track, options);
    playback.Start();

    return xsflib::testing::RenderFrames(
        [&playback](int16_t* out, std::size_t frames) { return playback.Render(out, frames); }, SIZE_MAX, 64);
}

// What a whole playback of a track gave, and what the playback and its player report.
struct Played
{
    std::vector<int16_t> left;
    uint64_t length = 0;     // LengthFrames after Start
    uint64_t silence = 0;    // SilenceFrames
    uint64_t lead = 0;       // LeadFrames
    uint64_t fade_start = 0; // PlayFrames
    uint64_t fade = 0;       // FadeFrames
    bool tagged = false;
    int starts = 0;
    uint64_t furthest = 0; // the furthest frame of the emulation
};

template <typename Player>
Played Play(const Track& track, const PlaybackOptions<Player>& options)
{
    Playback<Player> playback;
    playback.Open(track, options);
    playback.Start();

    Played played;
    played.length = playback.LengthFrames();
    played.silence = playback.SilenceFrames();
    played.lead = playback.LeadFrames();
    played.fade_start = playback.PlayFrames();
    played.fade = playback.FadeFrames();
    played.tagged = playback.HasLengthTag();
    played.left = RenderAll(playback);
    played.starts = playback.GetPlayer().starts_;
    played.furthest = playback.GetPlayer().furthest_;

    return played;
}

// Whether every sample of `left` from `from` on is 0.
bool SilentFrom(const std::vector<int16_t>& left, std::size_t from)
{
    for (std::size_t i = from; i < left.size(); i++)
    {
        if (left[i] != 0)
        {
            return false;
        }
    }

    return true;
}

// A track without tags: the sound reports its end at frame 600.
Track Untagged()
{
    return {.length_ms = -1, .fade_ms = -1, .finish = 600};
}

// The defaults play from the boot to the end of the fade, as before the settings. A player type whose length counts
// from the first sound counts it from there, even with the defaults.
void TestDefaults()
{
    const Played boot = Play<Boot>(Ending(), {});
    const Played first = Play<First>(Ending(), {});

    XSFLIB_REQUIRE(boot.left.size() == 3000);
    Check(boot.starts == 1 && boot.lead == 0 && boot.silence == 0, "the defaults don't look for the first sound");
    Check(boot.left[299] == 0 && boot.left[300] == 400 && boot.left[1999] == 2099, "the lead plays, then the sound");
    // Half way through the fade: (100 + 2,500) * 0.25.
    Check(boot.left[2500] == 650, "the fade starts 2 s after the boot");

    XSFLIB_REQUIRE(first.left.size() == 3300);
    Check(first.starts == 2 && first.lead == 300, "the first sound is found, and the sound starts again");
    Check(first.left[300] == 400 && first.left[2299] == 2399, "the fade starts 2 s after the first sound");
    Check(first.left[2800] == 725, "a quarter of the level half way through the fade");
}

// Skip silence at the start: the track starts at the first sound.
void TestSkipLead()
{
    PlaybackOptions<Boot> boot_options;
    boot_options.skip_lead = true;
    PlaybackOptions<First> first_options;
    first_options.skip_lead = true;

    const Played boot = Play<Boot>(Ending(), boot_options);
    const Played first = Play<First>(Ending(), first_options);

    // From the boot, the length loses the 300 frames that the playback skips.
    XSFLIB_REQUIRE(boot.left.size() == 2700);
    Check(boot.lead == 300 && boot.starts == 1 && boot.silence == 0, "the skip renders on from the first sound");
    Check(boot.left[0] == 400 && boot.left[1699] == 2099 && boot.left[2200] == 650, "skipped, with the boot's length");

    XSFLIB_REQUIRE(first.left.size() == 3000);
    Check(first.left[0] == 400 && first.left[1999] == 2399 && first.left[2500] == 725,
          "skipped, with the length from the first sound");

    // The sound finishes at frame 600 of the emulation: frame 300 of the output.
    Check(Play<Boot>(Untagged(), boot_options).left.size() == 800, "an untagged sound ends 0.5 s after it finishes");
}

// Silence before a track: without the skip, the lead counts toward it.
void TestSilenceBefore()
{
    PlaybackOptions<Boot> boot_options;
    boot_options.start_silence_ms = 500;
    PlaybackOptions<First> first_options;
    first_options.start_silence_ms = 500;
    PlaybackOptions<Boot> skipped = boot_options;
    skipped.skip_lead = true;
    Track long_lead = Ending();
    long_lead.lead = 600;

    const Played boot = Play<Boot>(Ending(), boot_options);
    const Played first = Play<First>(Ending(), first_options);
    const Played longer = Play<Boot>(long_lead, boot_options);
    const Played both = Play<Boot>(Ending(), skipped);

    XSFLIB_REQUIRE(boot.left.size() == 3200);
    Check(boot.silence == 200 && boot.left[199] == 0 && boot.left[499] == 0 && boot.left[500] == 400,
          "200 frames of silence and the lead of 300 before the first sound");
    Check(boot.left[2199] == 2099 && boot.left[2700] == 650, "the boot's length counts after the 200 frames");

    XSFLIB_REQUIRE(first.left.size() == 3500);
    Check(first.left[500] == 400 && first.left[2499] == 2399 && first.left[3000] == 725,
          "the length counts from the first sound, at frame 500");

    XSFLIB_REQUIRE(longer.left.size() == 3000);
    Check(longer.silence == 0 && longer.left[599] == 0 && longer.left[600] == 700, "a longer lead adds no silence");

    XSFLIB_REQUIRE(both.left.size() == 3200);
    Check(both.silence == 500 && both.left[499] == 0 && both.left[500] == 400,
          "with the skip, 500 frames of silence, then the first sound");
    Check(both.left[2199] == 2099 && both.left[2700] == 650, "with the skip, the boot's length counts from frame 200");

    // A length of 0.1 s from the boot ends before the lead of 0.3 s. The fade then starts with the first sound, after
    // the silence before the track.
    Track short_length = Ending();
    short_length.length_ms = 100;
    const Played early = Play<Boot>(short_length, skipped);

    XSFLIB_REQUIRE(early.left.size() == 1500);
    Check(early.fade_start == 500 && early.left[500] == 400, "the fade starts after the silence");
}

// Silence after a track: after a loop's fade, or counting an ending's fade. The emulation stops at the end of the
// fade. A sound without a length tag plays on for the silence after it finishes.
void TestSilenceAfter()
{
    const auto after = [](const Track& track, long long silence_ms)
    {
        PlaybackOptions<Boot> options;
        options.end_silence_ms = silence_ms;
        return Play<Boot>(track, options);
    };

    Track long_fade = Ending();
    long_fade.fade_ms = 4000;

    const Played ending = after(Ending(), 1000);
    const Played longer = after(Ending(), 1500);
    const Played shorter = after(Ending(), 400);
    const Played loop = after(Loop(), 1000);
    const Played faded = after(long_fade, 1000);
    const Played untagged = after(Untagged(), 1000);
    const Played raw = after(Untagged(), 0);
    const Played before = Play<Boot>(Untagged(), {});

    Check(ending.left.size() == 3000 && ending.furthest == 3000, "an ending's fade of 1 s holds the silence of 1 s");
    Check(longer.left.size() == 3500 && SilentFrom(longer.left, 3000) && longer.furthest == 3000,
          "1.5 s after an ending's last sound, with the emulation stopped at the end of the fade");
    Check(shorter.left.size() == 3000, "an ending's fade holds a shorter silence");
    Check(loop.left.size() == 7000 && SilentFrom(loop.left, 6000) && loop.left[5999] == 0 && loop.furthest == 6000,
          "1 s of silence after a loop's fade");
    Check(faded.left.size() == 7000, "a fade over 2 s is a loop's fade");
    XSFLIB_REQUIRE(untagged.left.size() == 1600);
    Check(untagged.left[1599] == Sound(1599), "the sound plays on for 1 s after it finishes");
    Check(raw.left.size() == 600, "with no silence after, the sound ends where it finishes");
    Check(before.left.size() == 1100, "without the setting, the sound plays on for 0.5 s after it finishes");
}

// Skip silence at the end: a piece that ends stops 1 s after its last sound, never later than without the skip. A
// quiet gap, a loop and a sound without tags don't change.
void TestSkipEnd()
{
    PlaybackOptions<Boot> kept;
    kept.end_silence_ms = 1000;
    PlaybackOptions<Boot> skipped = kept;
    skipped.skip_end = true;
    PlaybackOptions<Boot> no_silence = skipped;
    no_silence.end_silence_ms = 0;

    // A piece of 5 s whose sound stops at 1.3 s.
    Track tail = Ending();
    tail.length_ms = 5000;
    tail.gap_from = 1300;
    Track gap = tail;
    gap.gap_to = 2800;
    Track loop = Loop();
    loop.gap_from = 1000;
    Track untagged = Untagged();
    untagged.gap_from = 400;
    Track noise = tail;
    noise.quiet = xsflib::kSilenceLevel;
    Track louder = tail;
    louder.quiet = xsflib::kSilenceLevel + 1;

    const Played tail_kept = Play<Boot>(tail, kept);
    const Played tail_skipped = Play<Boot>(tail, skipped);
    const std::vector<int16_t> tail_start(tail_kept.left.begin(), tail_kept.left.begin() + 2300);

    Check(Play<Boot>(Ending(), skipped).left == Play<Boot>(Ending(), kept).left,
          "an ending whose fade holds the silence doesn't change");
    Check(tail_kept.left.size() == 6000 && tail_skipped.left == tail_start, "1 s after the last sound");
    Check(tail_skipped.left[1299] == Sound(1299) && tail_skipped.furthest == 6000,
          "the last sound plays, and the emulation runs to the end of the fade");
    Check(Play<Boot>(tail, no_silence).left.size() == 1300, "without a silence after, the track ends with its sound");
    Check(Play<Boot>(noise, skipped).left.size() == 2300, "samples at -72 dB are silence");
    Check(Play<Boot>(louder, skipped).left == Play<Boot>(louder, kept).left, "samples over -72 dB are sound");
    Check(Play<Boot>(gap, skipped).left == Play<Boot>(gap, kept).left, "a quiet gap plays");
    Check(Play<Boot>(loop, skipped).left == Play<Boot>(loop, kept).left, "a loop doesn't change");
    Check(Play<Boot>(untagged, skipped).left == Play<Boot>(untagged, kept).left, "a sound without tags doesn't change");
    Check(AlbumOptions<Boot>().skip_end == kDefaultSkipEnd && kDefaultSkipEnd, "skip silence at the end is on");

    // Without a silence after (end_silence_ms negative), the skip doesn't act. An untagged sound with a default fade
    // of 1 s isn't a loop, and doesn't change either.
    PlaybackOptions<Boot> legacy;
    legacy.skip_end = true;
    PlaybackOptions<Boot> short_default = kept;
    short_default.default_fade_ms = 1000;
    PlaybackOptions<Boot> short_skipped = short_default;
    short_skipped.skip_end = true;
    Check(Play<Boot>(tail, legacy).left == Play<Boot>(tail, {}).left, "no skip without a silence after");
    Check(Play<Boot>(untagged, short_skipped).left == Play<Boot>(untagged, short_default).left,
          "a sound without tags and with a short fade doesn't change");

    // A piece whose sound stops 0.2 s before a fade of 0.1 s ends at 5.8 s, past the fade. A snapshot in the silence
    // between the fade and the end keeps the end.
    Track short_fade = Ending();
    short_fade.length_ms = 5000;
    short_fade.fade_ms = 100;
    short_fade.gap_from = 4800;
    PlaybackOptions<SnapshotBoot> snapshots;
    snapshots.end_silence_ms = 1000;
    snapshots.skip_end = true;
    snapshots.snapshot_interval = 100;
    Playback<SnapshotBoot> playback;
    playback.Open(short_fade, snapshots);
    playback.Start();
    const std::size_t played = RenderAll(playback).size();
    const int restores = playback.GetPlayer().restores_;
    const bool sought = playback.Seek(5500);
    Check(
        played == 5800 && sought && playback.GetPlayer().restores_ == restores + 1 && RenderAll(playback).size() == 300,
        "a snapshot after the fade keeps the end");
}

// The skip at the end with the last sound in the right channel, with a volume, in endless play, and after an error.
void TestSkipEndMore()
{
    PlaybackOptions<Boot> kept;
    kept.end_silence_ms = 1000;
    PlaybackOptions<Boot> skipped = kept;
    skipped.skip_end = true;
    PlaybackOptions<Boot> endless = skipped;
    endless.endless = true;

    // A piece of 5 s whose sound stops at 1.3 s.
    Track tail = Ending();
    tail.length_ms = 5000;
    tail.gap_from = 1300;
    Track right = tail;
    right.right_shift = 200;
    Track quieter = tail;
    quieter.quiet = 12;
    quieter.volume = 0.5;
    Track louder = quieter;
    louder.volume = 1.0;
    Track gap = tail;
    gap.gap_to = 2800;
    Track failing = tail;
    failing.fail_at = 5000;

    const std::vector<int16_t> right_skipped = PlayBoth<Boot>(right, skipped);
    const std::vector<int16_t> quieter_kept = Play<Boot>(quieter, kept).left;
    const std::vector<int16_t> quieter_start(quieter_kept.begin(), quieter_kept.begin() + 2300);

    XSFLIB_REQUIRE(right_skipped.size() == 2 * 2500);
    Check(right_skipped[2 * 1499] == 0 && right_skipped[2 * 1499 + 1] == Sound(1299), "a last sound on the right");
    Check(Play<Boot>(quieter, skipped).left == quieter_start, "the level after the volume: 12 at half volume is 6");
    Check(Play<Boot>(louder, skipped).left.size() == 6000, "12 at full volume is sound");

    // Endless play has no end to skip to.
    Playback<Boot> forever;
    forever.Open(gap, endless);
    forever.Start();
    const std::vector<int16_t> endless_left = RenderAll(forever, 8000);
    Check(endless_left.size() == 8000 && endless_left[7999] == Sound(7999), "endless play doesn't skip");

    // The look past the last sound fails at 5 s: the render ends at the last frame that was sure to play.
    Playback<Boot> broken;
    broken.Open(failing, skipped);
    broken.Start();
    const std::size_t broken_frames = RenderAll(broken).size();
    Check(broken_frames == 2300 && broken.Error() == "the sound failed", "an error while looking past the last sound");
}

// A lead past the first block of the search for the first sound, and an error in the search.
void TestLongLead()
{
    const PlaybackOptions<First> options = AlbumOptions<First>();
    const auto first_sound = [&options](uint64_t lead)
    {
        Track track = Ending();
        track.lead = lead;
        const Played played = Play<First>(track, options);
        return played.left.size() == 3500 && played.left[499] == 0 && played.left[500] == Sound(lead) &&
               played.lead == lead;
    };

    Track right = Ending();
    right.right_shift = -100;
    const std::vector<int16_t> right_first = PlayBoth<First>(right, options);
    Track failing = Ending();
    failing.lead = 5000;
    failing.fail_at = 3000;
    Playback<First> broken;
    broken.Open(failing, options);

    Check(first_sound(4095) && first_sound(4096) && first_sound(4097) && first_sound(9000), "leads past a block");
    XSFLIB_REQUIRE(right_first.size() == 2 * 3500);
    Check(right_first[2 * 500] == 0 && right_first[2 * 500 + 1] == Sound(300) && right_first[2 * 600] == Sound(300),
          "a first sound on the right");
    Check(!broken.Start() && broken.Error() == "the sound failed", "an error in the search");
}

// The passes in a length tag shorter than loop_start plus two passes. A loop that starts before the first sound has
// loop_start 0 and a length that ends its second pass. A set's maker may shorten a length by hand. Each pass more or
// less moves the tagged end by one pass.
void TestPassesInLength()
{
    const auto play =
        [](long long length_ms, long long loop_start_ms, long long loop_length_ms, int loops, long long limit_ms)
    {
        Track track = Loop();
        track.length_ms = length_ms;
        track.loop_start_ms = loop_start_ms;
        track.loop_length_ms = loop_length_ms;
        PlaybackOptions<Boot> options;
        options.loops = loops;
        options.long_loop_ms = limit_ms;
        return Play<Boot>(track, options).fade_start;
    };

    // A loop of 0.8 s whose first sound comes 0.1 s after its start: two passes end at 1.5 s.
    Check(play(1500, 0, 800, 0, 0) == 1500, "as tagged");
    Check(play(1500, 0, 800, 1, 0) == 700, "one pass");
    Check(play(1500, 0, 800, 2, 0) == 1500, "two passes: the tagged length");
    Check(play(1500, 0, 800, 3, 0) == 2300, "three passes");
    Check(play(1500, 0, 800, 0, 1000) == 700, "one pass for long loops");
    Check(play(1601, 0, 800, 2, 0) == 801 && play(1601, 0, 800, 3, 0) == 1601, "a part of a pass counts as a pass");

    // A length shortened by hand to less than one pass: the length contains one pass.
    Check(play(3000, 100, 5000, 0, 6000) == 3000, "one pass for long loops keeps a shortened length");
    Check(play(3000, 100, 5000, 2, 0) == 8000, "two passes of a shortened length");

    // A length at or below loop_start contains one pass.
    Check(play(1500, 2000, 800, 1, 0) == 1500 && play(1500, 2000, 800, 2, 0) == 2300, "a length before the loop");
    Check(play(2000, 2000, 800, 1, 0) == 2000 && play(2000, 2000, 800, 3, 0) == 3600, "a length at the loop's start");
}

// Loops: the passes from the loop tags.
void TestLoops()
{
    const auto passes = [](const Track& track, int loops)
    {
        PlaybackOptions<Boot> options;
        options.loops = loops;
        return Play<Boot>(track, options);
    };

    const Played three = passes(Loop(), 3);
    const Played one = passes(Loop(), 1);
    const Played untagged = passes(Ending(), 3);

    // 0.4 s + 3 * 0.8 s, then the fade of 4 s.
    XSFLIB_REQUIRE(three.left.size() == 6800);
    Check(three.fade_start == 2800 && three.left[2799] == 2899 && three.left[4800] == 1225, "three passes");
    Check(one.fade_start == 1200 && one.left.size() == 5200, "one pass");
    Check(untagged.left.size() == 3000, "a file without loop tags plays as tagged");
}

// One pass for long loops: a loop whose two passes take longer than the limit plays one pass.
void TestLongLoops()
{
    const auto limited = [](const Track& track, long long limit_ms, int loops)
    {
        PlaybackOptions<Boot> options;
        options.long_loop_ms = limit_ms;
        options.loops = loops;
        return Play<Boot>(track, options).fade_start;
    };

    Check(limited(Loop(), 1500, 0) == 1200, "two passes of 1.6 s over a limit of 1.5 s: one pass");
    Check(limited(Loop(), 1600, 0) == 2000, "two passes at the limit: as tagged");
    Check(limited(Loop(), 1500, 3) == 1200, "one pass in place of the passes of the setting");
    Check(limited(Ending(), 1, 0) == 2000, "a file without loop tags plays as tagged");
    Check(limited(Loop(), 0, 0) == 2000, "a limit of 0 is off");
}

// Fade length: the fade of a loop or of a held sound in place of its tag. An ending keeps its fade.
void TestLoopFade()
{
    const auto fade = [](const Track& track, long long loop_fade_ms, long long fade_override_ms = -1)
    {
        PlaybackOptions<Boot> options;
        options.loop_fade_ms = loop_fade_ms;
        options.fade_override_ms = fade_override_ms;
        options.default_length_ms = 1000;
        return Play<Boot>(track, options);
    };

    Track long_fade = Ending();
    long_fade.fade_ms = 4000;
    Track two_seconds = Ending();
    two_seconds.fade_ms = 2000;
    Track untagged = Untagged();
    untagged.finish = UINT64_MAX;

    const Played loop = fade(Loop(), 2000);

    Check(loop.fade == 2000 && loop.left.size() == 4000, "a loop fades over the setting");
    Check(fade(long_fade, 2000).fade == 2000, "a fade over 2 s is a loop's");
    Check(fade(Ending(), 2000).fade == 1000 && fade(two_seconds, 3000).fade == 2000, "an ending keeps its fade");
    Check(fade(untagged, 2000).fade == 2000, "the default fade is a loop's");
    Check(fade(Loop(), 2000, 3000).fade == 3000, "--fade beats the setting");
    Check(fade(Loop(), -1).fade == 4000, "as tagged");
}

// Ignore length and fade tags: every file plays the default length and fade, and ends after its sound finishes.
void TestIgnoreTags()
{
    PlaybackOptions<Boot> options;
    options.ignore_tags = true;
    options.default_length_ms = 5000;
    options.default_fade_ms = 1000;
    options.loops = 3;
    Track finishing = Loop();
    finishing.finish = 600;

    const Played loop = Play<Boot>(Loop(), options);
    const Played finished = Play<Boot>(finishing, options);

    Check(!loop.tagged && loop.fade_start == 5000 && loop.left.size() == 6000, "the defaults, without the passes");
    Check(finished.left.size() == 1100, "the sound ends 0.5 s after it finishes");
}

// All the settings together, as a player sets them: the duration from the tags is the duration of the playback when
// the length counts from the first sound.
void TestTogether()
{
    const PlaybackOptions<First> album = AlbumOptions<First>();
    PlaybackOptions<First> changed = album;
    changed.loops = 3;
    changed.loop_fade_ms = 2000;
    const xsflib::psf::Tags loop_tags = {
        {"length", "0:02"}, {"fade", "4"}, {"loop_start", "0:00.400"}, {"loop_length", "0:00.800"}};
    const xsflib::psf::Tags ending_tags = {{"length", "0:02"}, {"fade", "1"}};

    const Played loop = Play<First>(Loop(), album);
    const Played ending = Play<First>(Ending(), album);
    const Played more = Play<First>(Loop(), changed);
    const Played boot = Play<Boot>(Loop(), AlbumOptions<Boot>());

    // 0.5 s, two passes after the first sound, the fade of 4 s and 1 s of silence.
    XSFLIB_REQUIRE(loop.left.size() == 7500);
    Check(loop.silence == 500 && loop.lead == 300 && loop.left[499] == 0 && loop.left[500] == 400,
          "0.5 s, then the first sound");
    // At 4,500 the emulation is at 4,300, half way through the fade: 4,400 * 0.25.
    Check(loop.left[2499] == 2399 && loop.left[4500] == 1100, "the fade starts 2 s after the first sound");
    Check(SilentFrom(loop.left, 6500) && loop.furthest == 6300, "1 s of silence, without the emulation");
    Check(ending.left.size() == 3500, "0.5 s, 2 s and the fade of 1 s");
    Check(more.left.size() == 6300, "0.5 s, three passes, a fade of 2 s and 1 s");

    Check(TagDuration(loop_tags, album, 1000) == 7500 && TagDuration(ending_tags, album, 1000) == 3500 &&
              TagDuration(loop_tags, changed, 1000) == 6300,
          "the tags give the duration");
    Check(TagSeconds(loop_tags, album) == 7.5 && TagSeconds(ending_tags, album) == 3.5, "the duration in seconds");
    // From the boot, the playback skips the lead of 300 frames, and the tags can't show it.
    Check(boot.left.size() == 7200 && TagDuration(loop_tags, AlbumOptions<Boot>(), 1000) == 7500,
          "from the boot, the tags give the duration of a track without a lead");
}

// Checks seeks to `targets` in turn, in a playback of `track` with `options`, against an uninterrupted render. Each
// lands at its target, or at the end, and the 600 frames after it are those of the uninterrupted render.
template <typename Player>
void CheckSeeks(const Track& track, const PlaybackOptions<Player>& options, const std::vector<std::size_t>& targets,
                const std::string& what)
{
    const std::vector<int16_t> expected = Play<Player>(track, options).left;
    Playback<Player> playback;
    playback.Open(track, options);
    playback.Start();

    for (const std::size_t target : targets)
    {
        const std::size_t at = std::min(target, expected.size());
        const std::size_t count = std::min<std::size_t>(600, expected.size() - at);
        const std::vector<int16_t> want(expected.begin() + static_cast<std::ptrdiff_t>(at),
                                        expected.begin() + static_cast<std::ptrdiff_t>(at + count));

        const bool sought = playback.Seek(target);
        const uint64_t position = playback.Position();
        const std::vector<int16_t> got = RenderAll(playback, count);

        Check(sought && position == at && got == want, what + ": a seek to " + std::to_string(target));
    }
}

// Seeks into each part of a track: the silence before, the lead, the start before the loop, each pass, the fade and
// the silence after, forward and then backward.
void TestSeeks()
{
    const PlaybackOptions<First> skipped = AlbumOptions<First>();
    PlaybackOptions<First> kept = skipped;
    kept.skip_lead = false;
    PlaybackOptions<SnapshotFirst> snapshots_skipped = AlbumOptions<SnapshotFirst>();
    snapshots_skipped.snapshot_interval = 100;
    PlaybackOptions<SnapshotFirst> snapshots_kept = snapshots_skipped;
    snapshots_kept.skip_lead = false;

    // With the lead kept, the silence takes 200 frames and the lead 300. The track's other parts are the same.
    const std::vector<std::size_t> targets = {100, 350, 700, 1200, 2000, 4000, 7000, 6600, 3000, 1500, 450, 0, 8000};

    CheckSeeks<First>(Loop(), skipped, targets, "skipped");
    CheckSeeks<First>(Loop(), kept, targets, "lead kept");
    CheckSeeks<SnapshotFirst>(Loop(), snapshots_skipped, targets, "skipped, with snapshots");
    CheckSeeks<SnapshotFirst>(Loop(), snapshots_kept, targets, "lead kept, with snapshots");

    // With silence skipped at the end: seeks into the sound, the silence that plays, the frames that the playback
    // holds while it looks for more sound, and past the end.
    Track tail = Ending();
    tail.length_ms = 5000;
    tail.gap_from = 1300;
    Track gap = tail;
    gap.gap_to = 2800;
    PlaybackOptions<Boot> end_skipped = AlbumOptions<Boot>();
    end_skipped.skip_lead = false;
    PlaybackOptions<SnapshotBoot> end_snapshots = AlbumOptions<SnapshotBoot>();
    end_snapshots.skip_lead = false;
    end_snapshots.snapshot_interval = 100;
    const std::vector<std::size_t> end_targets = {1000, 2000, 2700, 3500, 6000, 2400, 1900, 3200, 100, 7000};

    CheckSeeks<Boot>(tail, end_skipped, end_targets, "end skipped");
    CheckSeeks<Boot>(gap, end_skipped, end_targets, "end skipped, with a gap");
    CheckSeeks<SnapshotBoot>(tail, end_snapshots, end_targets, "end skipped, with snapshots");
    CheckSeeks<SnapshotBoot>(gap, end_snapshots, end_targets, "end skipped, with a gap and snapshots");
}

// A snapshot taken in each part of a track restores there. The parts as [first frame, target]. The track is rendered
// to its end first. Each part then has its snapshots.
void CheckSnapshots(const PlaybackOptions<SnapshotFirst>& options,
                    const std::vector<std::pair<std::size_t, std::size_t>>& parts, const std::string& what)
{
    const std::vector<int16_t> expected = Play<SnapshotFirst>(Loop(), options).left;
    Playback<SnapshotFirst> playback;
    playback.Open(Loop(), options);
    playback.Start();
    RenderAll(playback);

    for (const auto& [first, target] : parts)
    {
        const int restores = playback.GetPlayer().restores_;
        const int starts = playback.GetPlayer().starts_;
        const uint64_t from = playback.SeekStart(target);
        const std::vector<int16_t> want(expected.begin() + static_cast<std::ptrdiff_t>(target),
                                        expected.begin() + static_cast<std::ptrdiff_t>(target + 600));

        const bool sought = playback.Seek(target);
        const std::vector<int16_t> got = RenderAll(playback, 600);

        const std::string where = what + ": a snapshot before " + std::to_string(target);
        Check(from >= first && from <= target, where + " is in its part (" + std::to_string(from) + ")");
        Check(sought && playback.GetPlayer().restores_ == restores + 1 && playback.GetPlayer().starts_ == starts,
              where + " restores");
        Check(got == want, where + " plays on as the uninterrupted render");
    }
}

void TestSnapshots()
{
    PlaybackOptions<SnapshotFirst> skipped = AlbumOptions<SnapshotFirst>();
    skipped.snapshot_interval = 100;
    PlaybackOptions<SnapshotFirst> kept = skipped;
    kept.skip_lead = false;

    // The snapshot at frame 0 holds the frames that the search for the first sound rendered past it.
    CheckSnapshots(skipped, {{0, 50}, {0, 250}, {500, 800}, {900, 1650}, {1700, 2450}, {2500, 6450}, {6500, 6850}},
                   "skipped");
    CheckSnapshots(kept, {{0, 150}, {200, 450}, {500, 800}, {900, 1650}, {1700, 2450}, {2500, 6450}, {6500, 6850}},
                   "lead kept");
}

// Endless playback keeps the silence before the track and the skip.
void TestEndless()
{
    PlaybackOptions<First> options = AlbumOptions<First>();
    options.endless = true;
    Playback<First> playback;
    playback.Open(Loop(), options);
    playback.Start();

    const std::vector<int16_t> left = RenderAll(playback, 10000);

    XSFLIB_REQUIRE(left.size() == 10000);
    Check(playback.LengthFrames() == 0 && left[499] == 0 && left[500] == 400, "the silence, then the first sound");
    Check(left[9999] == Sound(9799), "no fade");
}

// The search for the first sound ends after 30 s, or at the end of a silent sound.
void TestSearchLimit()
{
    PlaybackOptions<Boot> options;
    options.skip_lead = true;
    Track long_lead = Ending();
    long_lead.lead = 40000;
    long_lead.length_ms = 60000;
    Track finishing = Ending();
    finishing.lead = 20000;
    finishing.finish = 100;
    Playback<Boot> playback;
    playback.Open(long_lead, options);
    playback.Start();

    const std::vector<int16_t> left = RenderAll(playback, 10001);
    const Played finished = Play<Boot>(finishing, options);

    XSFLIB_REQUIRE(left.size() == 10001);
    Check(playback.LeadFrames() == 30000 && left[9999] == 0 && left[10000] == Sound(40000), "30 s are skipped");
    Check(finished.lead < 20000, "the search ends with the sound");
}

// The first sound is the first sample that isn't 0, as in the existing players, unless the player type gives another
// level.
void TestSoundLevel()
{
    PlaybackOptions<Boot> options;
    options.skip_lead = true;
    PlaybackOptions<LevelPlayer> level_options;
    level_options.skip_lead = true;
    Track faint = Ending();
    faint.quiet = -1;
    Track level = Ending();
    level.quiet = -8;
    Track louder = Ending();
    louder.quiet = 9;

    Check(Play<Boot>(Ending(), options).lead == 300, "samples of 0 are silence");
    Check(Play<Boot>(faint, options).lead == 0, "a sample of -1 is sound");
    Check(Play<LevelPlayer>(level, level_options).lead == 300, "at the player type's level, a sample of -8 is silence");
    Check(Play<LevelPlayer>(louder, level_options).lead == 0, "at the player type's level, a sample of 9 is sound");
}

// The silences follow the rate that Start settles.
void TestSetRate()
{
    using Player = SetRateLeadPlayer<Boot>;
    PlaybackOptions<Player> options;
    options.skip_lead = true;
    options.start_silence_ms = 500;
    options.end_silence_ms = 1000;

    const Played played = Play<Player>(Ending(), options);

    // At 2,000 Hz: 1,000 frames of silence, then 4,000 - 300 frames, the fade of 2,000 and nothing more.
    XSFLIB_REQUIRE(played.left.size() == 6700);
    Check(played.silence == 1000 && played.left[999] == 0 && played.left[1000] == 400, "the silence at 2,000 Hz");
    Check(played.fade_start == 4700 && played.fade == 2000, "the fade at 2,000 Hz");
}

// Rendering ahead gives the frames of a straight render: of a loop, and of a piece whose silence at the end is
// skipped.
template <typename Player>
void TestRenderAhead(const std::string& what)
{
    Track tail = Ending();
    tail.length_ms = 5000;
    tail.gap_from = 1300;
    const PlaybackOptions<Player> options = AlbumOptions<Player>();
    const auto ahead_of = [&options](const Track& track)
    {
        auto playback = std::make_unique<Playback<Player>>();
        playback->Open(track, options);
        playback->Start();
        RenderAhead ahead(std::move(playback));
        return LeftSamples([&ahead](int16_t* out, std::size_t count) { return ahead.Read(out, count); });
    };

    const std::vector<int16_t> loop = ahead_of(Loop());
    const std::vector<int16_t> ending = ahead_of(tail);

    Check(loop == Play<Player>(Loop(), options).left && loop.size() == 7500, what + ": a loop as a straight render");
    Check(ending == Play<Player>(tail, options).left && ending.size() == 2500,
          what + ": a skipped end as a straight render");
}

// The tag times, the settings and their defaults.
void TestSettings()
{
    const TagTimes times = TagTimesOf({{"loop_start", "0:00.4"}, {"loop_length", "1:00"}});
    const PlaybackOptions<Boot> album = AlbumOptions<Boot>();
    TrackSettings settings;
    settings.skip_lead = false;
    settings.start_silence_ms = -5;
    settings.loops = 200;
    settings.long_loop_minutes = 10;
    settings.loop_fade_seconds = 7;
    settings.end_silence_ms = 20000;
    settings.ignore_tags = true;
    settings.skip_end = false;
    PlaybackOptions<Boot> options;

    ApplyTrackSettings(settings, options);

    Check(times.loop_start_ms == 400 && times.loop_length_ms == 60000 && times.length_ms == -1, "the loop tags");
    // The album survey's medians: 0.5 s before the first sound, and 1 s after the last.
    Check(album.skip_lead && album.start_silence_ms == 500 && album.end_silence_ms == 1000, "the album silences");
    Check(album.loops == 0 && album.loop_fade_ms == -1 && !album.ignore_tags, "loops and fades as tagged");
    Check(album.long_loop_ms == 0, "one pass for long loops is off");
    Check(!options.skip_lead && options.start_silence_ms == 0 && options.loops == 99, "settings clamped");
    Check(options.long_loop_ms == 600000 && options.loop_fade_ms == 7000, "minutes and seconds");
    Check(options.end_silence_ms == 10000 && options.ignore_tags, "the silence after, clamped, and the tags ignored");
    Check(album.skip_end && !options.skip_end, "skip silence at the end");
    Check(album.default_fade_ms == 7000 && PlaybackOptions<Boot>{}.default_fade_ms == 10000,
          "a fade of 7 s for a file without a length tag, and 10 s for the library");
}

} // namespace

int main()
{
    const auto tests = []
    {
        TestDefaults();
        TestSkipLead();
        TestSilenceBefore();
        TestSilenceAfter();
        TestSkipEnd();
        TestSkipEndMore();
        TestLongLead();
        TestPassesInLength();
        TestLoops();
        TestLongLoops();
        TestLoopFade();
        TestIgnoreTags();
        TestTogether();
        TestSeeks();
        TestSnapshots();
        TestEndless();
        TestSearchLimit();
        TestSoundLevel();
        TestSetRate();
        TestRenderAhead<First>("without snapshots");
        TestRenderAhead<SnapshotFirst>("with snapshots");
        TestSettings();
    };

    return xsflib::testing::RunTest("album playback", tests);
}
