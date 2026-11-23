// SPDX-License-Identifier: MIT

// The frame of the play tool of a format: it renders each file to WAV or FLAC at the rate of the player.
//
// usage: <tool> [options] <file> [<file> ...]
//
// PrintUsage gives the options: the output file of a single input (-o), the times in place of the tags (--length,
// --fade and --default), the curve of the fade (--fade-exponent), the settings of a player (xsflib/player/settings.h)
// with --raw, --info, --version and --help. Without -o, the tool renders each file to a WAV file beside it, with .wav
// in place of the extension of the file. The tool plays a file with the defaults of the settings: --raw renders the
// file as it is, with no skip and no added silence.
//
// The files are rendered one after another. A file that fails doesn't stop the rest. A library among the inputs is
// skipped. The other files load it. Files dropped on the program become inputs.
//
// Each format gives its names, its description and the wording of some messages in a PlayTool. The main function of the
// format calls RunPlayTool.

#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <system_error>
#include <vector>

#include "xsflib/ascii.h"
#include "xsflib/cli/audio_out.h"
#include "xsflib/cli/tool.h"
#include "xsflib/player/playback.h"
#include "xsflib/player/render_frames.h"
#include "xsflib/player/settings.h"
#include "xsflib/psf/psf.h"
#include "xsflib/rip/tool.h"
#include "xsflib/text.h"

namespace xsflib::cli
{

// A number of frames at `sample_rate` as a PSF time, to the nearest millisecond.
inline std::string FramesToTime(uint64_t frames, int sample_rate)
{
    const auto rate = static_cast<uint64_t>(sample_rate);
    return psf::FormatTime(static_cast<long long>((frames * 1000 + rate / 2) / rate));
}

// What differs between the play tools of the formats: the names, the help, the extensions, some words of the messages
// and two hooks.
template <typename Player>
struct PlayTool
{
    // The name of the tool ("xyzplay") and its version.
    std::string name;
    std::string version;

    // The help. It gives the usage line, `description`, and the options. `description` describes the tool, in lines
    // that end with a newline. The -o and --info lines take the wording of the tool.
    std::string description;
    std::string output_option = "write FILE instead (one input only). The extension selects WAV or FLAC.";
    std::string info_option = "print the tags and the files each input loads, and don't render";

    // The extensions of the libraries and the minis of the format (".xyzlib" and ".minixyz").
    std::string library_extension;
    std::string mini_extension;

    // A file of the format with its article ("a zsf file", "an xyz file").
    std::string a_file;

    // The words in "error: --length requires a value".
    std::string requires_a_value = "requires a value";

    // What the time before rendering is called in the report ("after 0.12 s of boot").
    std::string set_up = "boot";

    // What the set contains, such as "2 files", at the start of the summary line of --info. The line then gives the
    // length and fade. It must not start the player of the playback.
    std::function<std::string(player::Playback<Player>&)> describe_set;

    // Runs once before the first input, after the arguments are checked.
    std::function<void()> before_inputs;
};

// What a set that loads memory chunks and files contains (its `memory` and `files`, like ProgramChunks in
// psf/program.h): "3 memory chunks, 2 files".
template <typename Set>
std::string DescribeChunks(const Set& set)
{
    return std::to_string(set.memory.size()) + " memory chunks, " + std::to_string(set.files.size()) + " files";
}

// A describe_set for a player whose loaded set contains memory chunks and files (see DescribeChunks).
template <typename Player>
std::string DescribeLoadedChunks(player::Playback<Player>& playback)
{
    return DescribeChunks(playback.GetPlayer().GetLoadedSet());
}

namespace detail
{

constexpr std::size_t kBlockFrames = 4096; // frames that Render renders at a time

// What the command line of a play tool sets: the options of the playback, the output file (-o) and --info.
template <typename Player>
struct PlayOptions
{
    player::PlaybackOptions<Player> playback = player::AlbumOptions<Player>();
    std::string out;
    bool info = false;
};

// Prints the help to `out`.
template <typename Player>
void PrintUsage(const PlayTool<Player>& tool, std::FILE* out)
{
    using Options = player::PlaybackOptions<Player>;
    constexpr player::TrackSettings kSettings;
    const std::string long_loops =
        kSettings.long_loop_minutes == 0 ? "off" : std::to_string(kSettings.long_loop_minutes) + ":00";
    std::fprintf(out,
                 "usage: %s [options] <file> [<file> ...]\n"
                 "\n"
                 "%s"
                 "\n"
                 "options:\n"
                 "  -o, --output FILE  %s\n"
                 "  --length T         play for T instead of the tagged length (seconds, m:s or h:m:s)\n"
                 "  --fade T           fade out over T instead of the tagged fade\n"
                 "  --default T        the length of a file without a length tag (default %lld:%02lld, with a %lld s\n"
                 "                     fade)\n"
                 "  --fade-exponent P  the fade curve: 1 = linear, 2 = square (default), from 0.5 to 4\n"
                 "  --keep-opening     keep the silence before the first sound\n"
                 "  --start-silence T  silence before the track (default %g)\n"
                 "  --end-silence T    silence after the track (default %g)\n"
                 "  --loops N          passes of a loop with loop tags, from 1 to %d (default: as tagged)\n"
                 "  --loop-fade T      fade a loop out over T (default: as tagged)\n"
                 "  --one-pass-over T  one pass of a loop whose two passes take longer than T (default: %s)\n"
                 "  --ignore-tags      play every file for the default length and fade\n"
                 "  --keep-ending      keep the silence at the end of a piece that ends\n"
                 "  --raw              play the file as it is: no skip and no added silence\n"
                 "  --info             %s\n"
                 "  --version          show the version\n"
                 "  -h, --help         show this help\n",
                 tool.name.c_str(), tool.description.c_str(), tool.output_option.c_str(),
                 Options::kDefaultLengthMs / 60000, Options::kDefaultLengthMs / 1000 % 60,
                 static_cast<long long>(player::kDefaultFadeSeconds), kSettings.start_silence_ms / 1000.0,
                 kSettings.end_silence_ms / 1000.0, player::kMaxLoops, long_loops.c_str(), tool.info_option.c_str());
}

// Prints the files that a set loads, its tags and its summary.
template <typename Player>
void PrintInfo(const PlayTool<Player>& tool, player::Playback<Player>& playback)
{
    const auto& set = playback.GetPlayer().GetLoadedSet();
    for (const auto& s : set.sources)
    {
        std::fprintf(stderr, "file: %s\n", s.c_str());
    }

    for (const auto& [k, v] : playback.GetTags())
    {
        std::fprintf(stderr, "%s=%s\n", k.c_str(), v.c_str());
    }

    const auto time = [&playback](uint64_t frames)
    {
        return FramesToTime(frames, playback.SampleRate());
    };

    // Before Start, the length counts from the end of the silence before the track.
    std::fprintf(stderr, "%s; length %s + fade %s%s\n", tool.describe_set(playback).c_str(),
                 time(playback.PlayFrames() - playback.SilenceFrames()).c_str(), time(playback.FadeFrames()).c_str(),
                 playback.HasLengthTag() ? "" : " (defaults)");
}

// Renders `in` to `out`. With --info, prints what `in` loads instead. Returns the exit code.
template <typename Player>
int Render(const PlayTool<Player>& tool, const std::string& in, const std::filesystem::path& out,
           const PlayOptions<Player>& o)
{
    using PlaybackType = player::Playback<Player>;

    // A render goes from the start to the end and never seeks. It takes no snapshots.
    player::PlaybackOptions<Player> options = o.playback;
    options.snapshots = false;

    PlaybackType playback;
    if (!playback.Open(in, psf::ReadWholeFile, options))
    {
        std::fprintf(stderr, "error: %s\n", playback.Error().c_str());
        return 1;
    }

    if (o.info)
    {
        PrintInfo(tool, playback);
        return 0;
    }

    // Reject a length that the file can't hold before the render. The render would take hours.
    if (const auto err = CheckAudioLength(out.string(), playback.LengthFrames()))
    {
        std::fprintf(stderr, "error: %s\n", err->c_str());
        return 1;
    }

    const auto t0 = std::chrono::steady_clock::now();

    if (!playback.Start())
    {
        std::fprintf(stderr, "error: %s\n", playback.Error().c_str());
        return 1;
    }

    const auto t1 = std::chrono::steady_clock::now();
    // The frames from the position to the end, or to an emulation error, in blocks of kBlockFrames.
    const auto render = [&playback](int16_t* buffer, std::size_t frames)
    {
        return playback.Render(buffer, frames);
    };
    const std::vector<int16_t> pcm = player::RenderFrames(render, SIZE_MAX, kBlockFrames);

    // After an emulation error, only the blocks before the one in which the error happened are written. The exit code
    // reports that the render failed.
    const bool failed = playback.GetPlayer().GetState() == Player::State::kError;
    if (failed)
    {
        std::fprintf(stderr, "error after %.2f s: %s\n",
                     playback.Position() / static_cast<double>(playback.SampleRate()), playback.Error().c_str());
        if (pcm.empty())
        {
            return 1;
        }
    }

    const auto t2 = std::chrono::steady_clock::now();
    const double boot = std::chrono::duration<double>(t1 - t0).count();
    const double secs = std::chrono::duration<double>(t2 - t1).count();

    if (const auto err = WriteAudio(out.string(), pcm, static_cast<uint32_t>(playback.SampleRate())))
    {
        std::fprintf(stderr, "error: %s\n", err->c_str());
        return 1;
    }

    // The macOS droplet shows the line before "output:" and opens the folder of the output.
    const double audio = pcm.size() / 2.0 / playback.SampleRate();
    std::fprintf(stderr, "%s: %.2f s rendered in %.2f s (%.2fx real time) after %.2f s of %s\n",
                 out.filename().string().c_str(), audio, secs, audio / secs, boot, tool.set_up.c_str());
    rip::ReportOutput(out);

    return failed ? 1 : 0;
}

// Takes the value of --fade-exponent. A value outside the range from 0.5 to 4 is an error. Returns 0, or 2 after
// printing an error.
template <typename Player>
int TakeFadeExponent(OptionValue& value, PlayOptions<Player>& o)
{
    // ParseArguments reports a missing value.
    const std::string v = value();
    if (value.Missing())
    {
        return 0;
    }

    const std::optional<float> exponent = ParsePlainDecimal(v);
    if (!exponent || *exponent < player::kMinFadeExponent || *exponent > player::kMaxFadeExponent)
    {
        std::fprintf(stderr, "error: bad fade exponent '%s': use a number from 0.5 to 4\n", v.c_str());
        return 2;
    }

    o.playback.fade_exponent = *exponent;

    return 0;
}

// Takes the value of --loops: a number from 1 to kMaxLoops. Returns 0, or 2 after printing an error.
template <typename Player>
int TakeLoops(OptionValue& value, PlayOptions<Player>& o)
{
    // ParseArguments reports a missing value.
    const std::string v = value();
    if (value.Missing())
    {
        return 0;
    }

    const std::optional<int64_t> loops = ParseInteger(v);
    if (!loops || *loops < 1 || *loops > player::kMaxLoops)
    {
        std::fprintf(stderr, "error: bad number of loops '%s': use a number from 1 to %d\n", v.c_str(),
                     player::kMaxLoops);
        return 2;
    }

    o.playback.loops = static_cast<int>(*loops);

    return 0;
}

// Takes one of the switches of the settings: --keep-opening, --ignore-tags, --keep-ending or --raw. Returns false if
// `a` isn't one of them.
template <typename Player>
bool TakeSwitch(const std::string& a, PlayOptions<Player>& o)
{
    if (a == "--keep-opening")
    {
        o.playback.skip_lead = false;
    }
    else if (a == "--ignore-tags")
    {
        o.playback.ignore_tags = true;
    }
    else if (a == "--keep-ending")
    {
        o.playback.skip_end = false;
    }
    else if (a == "--raw")
    {
        o.playback.skip_lead = false;
        o.playback.skip_end = false;
        o.playback.start_silence_ms = 0;
        o.playback.end_silence_ms = 0;
    }
    else
    {
        return false;
    }

    return true;
}

// The time that option `a` sets, or nullptr if `a` doesn't set one.
template <typename Player>
long long* TimeOption(const std::string& a, PlayOptions<Player>& o)
{
    if (a == "--length")
    {
        return &o.playback.length_override_ms;
    }

    if (a == "--fade")
    {
        return &o.playback.fade_override_ms;
    }

    if (a == "--default")
    {
        return &o.playback.default_length_ms;
    }

    if (a == "--start-silence")
    {
        return &o.playback.start_silence_ms;
    }

    if (a == "--end-silence")
    {
        return &o.playback.end_silence_ms;
    }

    if (a == "--loop-fade")
    {
        return &o.playback.loop_fade_ms;
    }

    if (a == "--one-pass-over")
    {
        return &o.playback.long_loop_ms;
    }

    return nullptr;
}

// Takes one of the options of the play tool: -o, a time, --fade-exponent, --loops, a switch of the settings or --info.
// Returns -1 if `a` isn't one of them, 0 when it took `a`, or 2 after printing an error.
template <typename Player>
int TakePlayOption(const std::string& a, OptionValue& value, PlayOptions<Player>& o)
{
    if (a == "-o" || a == "--output")
    {
        o.out = value();
        return 0;
    }

    if (a == "--info")
    {
        o.info = true;
        return 0;
    }

    if (a == "--fade-exponent")
    {
        return TakeFadeExponent(value, o);
    }

    if (a == "--loops")
    {
        return TakeLoops(value, o);
    }

    if (TakeSwitch(a, o))
    {
        return 0;
    }

    long long* time = TimeOption(a, o);
    if (time == nullptr)
    {
        return -1;
    }

    // ParseArguments reports a missing value.
    const std::string v = value();
    if (value.Missing())
    {
        return 0;
    }

    *time = psf::ParseTime(v);
    if (*time < 0)
    {
        std::fprintf(stderr, "error: bad time for %s: '%s'\n", a.c_str(), v.c_str());
        return 2;
    }

    return 0;
}

// Reads the options and inputs. Returns 0 to go on, -1 when there's nothing more to do (after --help or --version), or
// the exit code.
template <typename Player>
int ParseArgs(const PlayTool<Player>& tool, int argc, char** argv, PlayOptions<Player>& o,
              std::vector<std::string>& inputs)
{
    const auto usage = [&tool](std::FILE* out)
    {
        PrintUsage(tool, out);
    };

    const auto option = [&o](const std::string& a, OptionValue& value)
    {
        return TakePlayOption(a, value, o);
    };

    if (const int parsed = ParseArguments(tool, argc, argv, usage, option, inputs))
    {
        return parsed;
    }

    if (!o.out.empty() && inputs.size() > 1)
    {
        std::fprintf(stderr, "error: -o requires a single input file\n");
        return 2;
    }

    return 0;
}

template <typename Player>
int Run(const PlayTool<Player>& tool, int argc, char** argv)
{
    namespace fs = std::filesystem;

    PlayOptions<Player> o;
    const auto parse = [&](std::vector<std::string>& inputs)
    {
        return ParseArgs(tool, argc, argv, o, inputs);
    };

    const auto before = [&tool](std::vector<std::string>&)
    {
        if (tool.before_inputs)
        {
            tool.before_inputs();
        }

        return 0;
    };

    // Renders one input. A folder fails. A library is skipped: the minis load it.
    const auto render = [&](const std::string& in)
    {
        std::error_code ec;
        if (fs::is_directory(in, ec))
        {
            std::fprintf(stderr, "error: %s is a folder, not %s\n", in.c_str(), tool.a_file.c_str());
            return 1;
        }

        if (AsciiLower(fs::path(in).extension().string()) == tool.library_extension)
        {
            std::fprintf(stderr, "skipped %s: a library that %s files load\n", in.c_str(), tool.mini_extension.c_str());
            return 0;
        }

        const fs::path out = o.out.empty() ? fs::path(in).replace_extension(".wav") : fs::path(o.out);
        return Render(tool, in, out, o);
    };

    return RunInputs(parse, "file", before, render);
}

} // namespace detail

// Runs the play tool with the command line `argc` and `argv`, and returns its exit code. The main function of a format
// returns it.
template <typename Player>
int RunPlayTool(const PlayTool<Player>& tool, int argc, char** argv)
{
    return RunTool([&] { return detail::Run(tool, argc, argv); });
}

} // namespace xsflib::cli
