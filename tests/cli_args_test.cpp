// SPDX-License-Identifier: MIT

// Unit tests for the messages of the play and rip tools' command lines (xsflib/cli/play.h, xsflib/cli/rip.h and
// xsflib/cli/tool.h): the help, the version, a missing value, a bad value, an unknown option, a missing input, and
// the options that reach the tool. Also the error of a selection that matches no sound (xsflib/rip/tool.h), the rip of
// each sound archive of a game, --var and the refusals of an input. play_test and rip_frame_test check the exit codes.
// These checks read what the tools print to stdout and stderr, word for word.

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <initializer_list>
#include <map>
#include <regex>
#include <stdexcept>
#include <string>
#include <vector>

#include "xsflib/cli/play.h"
#include "xsflib/cli/rip.h"
#include "xsflib/cli/tool.h"
#include "xsflib/player/playback.h"
#include "xsflib/rip/tool.h"
#include "xsflib/testing/capture.h"
#include "xsflib/testing/check.h"
#include "xsflib/testing/command_line.h"
#include "xsflib/testing/temp_folder.h"

namespace
{

namespace fs = std::filesystem;

using xsflib::testing::Capture;
using xsflib::testing::Printed;

// The least that the play tool's options require of a player.
struct TestPlayer
{
    static constexpr int kSampleRate = 1000;
    static constexpr xsflib::player::LengthOrigin kLengthOrigin = xsflib::player::LengthOrigin::kBoot;
};

xsflib::cli::PlayTool<TestPlayer> MakePlayTool()
{
    xsflib::cli::PlayTool<TestPlayer> tool;
    tool.name = "testplay";
    tool.version = "1.0.0";
    tool.description = {"Renders test files."};

    return tool;
}

// Reads a play tool's command line.
Printed ParsePlay(const fs::path& folder, std::initializer_list<std::string> args,
                  xsflib::cli::detail::PlayOptions<TestPlayer>& o)
{
    const xsflib::cli::PlayTool<TestPlayer> tool = MakePlayTool();
    xsflib::testing::CommandLine line("testplay", args);
    std::vector<std::string> inputs;

    return Capture(folder, [&] { return xsflib::cli::detail::ParseArgs(tool, line.Argc(), line.Argv(), o, inputs); });
}

Printed ParsePlay(const fs::path& folder, std::initializer_list<std::string> args)
{
    xsflib::cli::detail::PlayOptions<TestPlayer> o;
    return ParsePlay(folder, args, o);
}

void TestPlay(const fs::path& folder)
{
    // The help goes to stdout after -h, and to stderr when there are no inputs.
    const Printed help = ParsePlay(folder, {"-h"});

    XSFLIB_CHECK(help.result == -1 && help.err.empty());
    XSFLIB_CHECK(help.out.starts_with("usage: testplay [options] <file> [<file> ...]\n\nRenders test files.\n\n"));
    XSFLIB_CHECK(help.out.ends_with("  -h, --help         show this help\n"));
    XSFLIB_CHECK(ParsePlay(folder, {"--help"}).out == help.out);

    const Printed usage = ParsePlay(folder, {});

    XSFLIB_CHECK(usage.result == 2 && usage.out.empty() && usage.err == help.out);

    const Printed version = ParsePlay(folder, {"--version"});

    XSFLIB_CHECK(version.result == -1 && version.out == "testplay 1.0.0\n" && version.err.empty());

    // The errors.
    const auto error = [&folder](std::initializer_list<std::string> args)
    {
        const Printed printed = ParsePlay(folder, args);
        return printed.result == 2 && printed.out.empty() ? printed.err : "exit " + std::to_string(printed.result);
    };

    XSFLIB_CHECK(error({"-o"}) == "error: -o requires a value\n");
    XSFLIB_CHECK(error({"a", "--length"}) == "error: --length requires a value\n");
    XSFLIB_CHECK(error({"--fade", "x", "a"}) == "error: bad time for --fade: 'x'\n");
    XSFLIB_CHECK(error({"--length", "", "a"}) == "error: bad time for --length: ''\n");
    // The fade's exponent is a plain decimal number from 0.5 to 4. The tool refuses any other.
    XSFLIB_CHECK(error({"--fade-exponent", "4.5", "a"}) ==
                 "error: bad fade exponent '4.5': use a number from 0.5 to 4\n");
    XSFLIB_CHECK(error({"--fade-exponent", "0.4", "a"}) ==
                 "error: bad fade exponent '0.4': use a number from 0.5 to 4\n");
    XSFLIB_CHECK(error({"--fade-exponent", "-1", "a"}) ==
                 "error: bad fade exponent '-1': use a number from 0.5 to 4\n");
    XSFLIB_CHECK(error({"--bogus", "a"}) == "error: unknown option --bogus (see --help)\n");
    XSFLIB_CHECK(error({"a", "b", "-o", "out.wav"}) == "error: -o requires a single file\n");

    // The options reach the playback. A lone "-" is an input.
    xsflib::cli::detail::PlayOptions<TestPlayer> o;
    const Printed parsed = ParsePlay(
        folder, {"--default", "1:00", "--fade", "2", "--length", "0:01.5", "-o", "out.wav", "--info", "-"}, o);

    XSFLIB_CHECK(parsed.result == 0 && parsed.out.empty() && parsed.err.empty());
    XSFLIB_CHECK(o.playback.default_length_ms == 60000 && o.playback.fade_override_ms == 2000);
    XSFLIB_CHECK(o.playback.length_override_ms == 1500 && o.out == "out.wav" && o.info);
    XSFLIB_CHECK(o.playback.fade_exponent == xsflib::player::kDefaultFadeExponent);

    xsflib::cli::detail::PlayOptions<TestPlayer> linear;
    const Printed exponent = ParsePlay(folder, {"--fade-exponent", "1", "a"}, linear);

    XSFLIB_CHECK(exponent.result == 0 && exponent.err.empty() && linear.playback.fade_exponent == 1.0);
    XSFLIB_CHECK(help.out.find("  --fade-exponent P  ") != std::string::npos);
}

// The settings of a player: their defaults, the options that change them, --raw and the errors.
void TestPlaySettings(const fs::path& folder)
{
    const Printed help = ParsePlay(folder, {"-h"});
    xsflib::cli::detail::PlayOptions<TestPlayer> defaults;
    xsflib::cli::detail::PlayOptions<TestPlayer> set;
    xsflib::cli::detail::PlayOptions<TestPlayer> raw;
    xsflib::cli::detail::PlayOptions<TestPlayer> raw_then_silence;
    xsflib::cli::detail::PlayOptions<TestPlayer> ending;
    const auto error = [&folder](std::initializer_list<std::string> args)
    {
        const Printed printed = ParsePlay(folder, args);
        return printed.result == 2 && printed.out.empty() ? printed.err : "exit " + std::to_string(printed.result);
    };

    const Printed parsed_defaults = ParsePlay(folder, {"a"}, defaults);
    const Printed parsed = ParsePlay(folder,
                                     {"--keep-opening", "--start-silence", "0.25", "--end-silence", "2", "--loops", "3",
                                      "--loop-fade", "5", "--one-pass-over", "10:00", "--ignore-tags", "a"},
                                     set);
    const Printed parsed_raw = ParsePlay(folder, {"--raw", "a"}, raw);
    const Printed parsed_later = ParsePlay(folder, {"--raw", "--start-silence", "1", "a"}, raw_then_silence);
    const Printed parsed_ending = ParsePlay(folder, {"--keep-ending", "a"}, ending);

    XSFLIB_CHECK(parsed_defaults.result == 0 && defaults.playback.skip_lead);
    XSFLIB_CHECK(defaults.playback.start_silence_ms == 500 && defaults.playback.end_silence_ms == 1000);
    XSFLIB_CHECK(defaults.playback.loops == 0 && defaults.playback.loop_fade_ms == -1);
    XSFLIB_CHECK(defaults.playback.long_loop_ms == 0 && !defaults.playback.ignore_tags);
    XSFLIB_CHECK(defaults.playback.skip_end && set.playback.skip_end && defaults.playback.default_fade_ms == 7000);
    XSFLIB_CHECK(parsed_ending.result == 0 && !ending.playback.skip_end && ending.playback.skip_lead);
    XSFLIB_CHECK(parsed.result == 0 && parsed.err.empty() && !set.playback.skip_lead);
    XSFLIB_CHECK(set.playback.start_silence_ms == 250 && set.playback.end_silence_ms == 2000);
    XSFLIB_CHECK(set.playback.loops == 3 && set.playback.loop_fade_ms == 5000);
    XSFLIB_CHECK(set.playback.long_loop_ms == 600000 && set.playback.ignore_tags);
    XSFLIB_CHECK(parsed_raw.result == 0 && !raw.playback.skip_lead);
    XSFLIB_CHECK(raw.playback.start_silence_ms == 0 && raw.playback.end_silence_ms == 0 && !raw.playback.skip_end);
    XSFLIB_CHECK(parsed_later.result == 0 && raw_then_silence.playback.start_silence_ms == 1000);
    XSFLIB_CHECK(error({"--loops", "0", "a"}) == "error: bad number of loops '0': use a number from 1 to 99\n");
    XSFLIB_CHECK(error({"--loops", "x", "a"}) == "error: bad number of loops 'x': use a number from 1 to 99\n");
    XSFLIB_CHECK(error({"--start-silence", "x", "a"}) == "error: bad time for --start-silence: 'x'\n");
    XSFLIB_CHECK(help.out.find("  --start-silence T  silence before the track (default 0.5)\n") != std::string::npos);
    XSFLIB_CHECK(help.out.find("  --end-silence T    silence after the track (default 1)\n") != std::string::npos);
    XSFLIB_CHECK(help.out.find("(default: off)\n") != std::string::npos);
    XSFLIB_CHECK(help.out.find("  --raw              play the file as it is") != std::string::npos);
    XSFLIB_CHECK(help.out.find("  --keep-ending      keep the silence at the end") != std::string::npos);
    XSFLIB_CHECK(help.out.find("  --default T        the length of a file without a length tag (default 2:30,\n"
                               "                     with a 7 s fade)\n") != std::string::npos);
    XSFLIB_CHECK(help.out == xsflib::cli::PlayHelp(MakePlayTool()) &&
                 help.out.starts_with("usage: testplay [options]"));
}

struct TestOptions : xsflib::cli::RipOptions
{
    std::string firmware;
};

// A rip tool with two options of its own: --firmware, and --level. --level takes only 1.
xsflib::cli::RipTool<TestOptions> MakeRipTool()
{
    xsflib::cli::RipTool<TestOptions> tool;
    tool.name = "tstrip";
    tool.version = "1.2.3";
    tool.suffix = "_tst";
    tool.parse_option = [](const std::string& option, const std::function<std::string()>& next, TestOptions& o)
    {
        if (option == "--firmware")
        {
            o.firmware = next();
            return 0;
        }

        if (option != "--level")
        {
            return -1;
        }

        const std::string level = next();
        if (level != "1")
        {
            std::fprintf(stderr, "error: bad level '%s'\n", level.c_str());
            return 2;
        }

        return 0;
    };

    return tool;
}

// Reads a rip tool's command line.
Printed ParseRip(const fs::path& folder, std::initializer_list<std::string> args, TestOptions& o)
{
    const xsflib::cli::RipTool<TestOptions> tool = MakeRipTool();
    xsflib::testing::CommandLine line("tstrip", args);
    std::vector<std::string> inputs;

    return Capture(folder,
                   [&] { return xsflib::cli::detail::ParseRipArgs(tool, line.Argc(), line.Argv(), o, inputs); });
}

Printed ParseRip(const fs::path& folder, std::initializer_list<std::string> args)
{
    TestOptions o;
    return ParseRip(folder, args, o);
}

void TestRip(const fs::path& folder)
{
    // The help, from the parts that the format gives (RipHelp).
    const Printed help = ParseRip(folder, {"--help"});

    XSFLIB_CHECK(help.result == -1 && help.out == xsflib::cli::RipHelp(MakeRipTool()) && help.err.empty());
    XSFLIB_CHECK(help.out.starts_with("usage: tstrip [options] <input> [<input> ...]\n"));

    const Printed usage = ParseRip(folder, {});

    XSFLIB_CHECK(usage.result == 2 && usage.out.empty() && usage.err == help.out);

    const Printed version = ParseRip(folder, {"--version"});

    XSFLIB_CHECK(version.result == -1 && version.out == "tstrip 1.2.3\n" && version.err.empty());

    // The errors. A missing value gets the text of the standard, for a format's option too. A format's option prints
    // the error of a bad value itself.
    const auto error = [&folder](std::initializer_list<std::string> args)
    {
        const Printed printed = ParseRip(folder, args);
        return printed.result == 2 && printed.out.empty() ? printed.err : "exit " + std::to_string(printed.result);
    };

    XSFLIB_CHECK(error({"a", "--game"}) == "error: --game requires a value\n");
    XSFLIB_CHECK(error({"--firmware"}) == "error: --firmware requires a value\n");
    XSFLIB_CHECK(error({"--level", "x", "a"}) == "error: bad level 'x'\n");
    XSFLIB_CHECK(error({"a", "--level"}) == "error: --level requires a value\n");
    XSFLIB_CHECK(error({"--jobs"}) == "error: --jobs requires a value\n");
    XSFLIB_CHECK(error({"--jobs", "0", "a"}) == "error: --jobs takes a number of threads from 1 to 1024, not '0'\n");
    XSFLIB_CHECK(error({"--mode", "nope", "a"}) == "error: --mode must be game or archive\n");
    XSFLIB_CHECK(error({"--only", "[", "a"}).starts_with("error: --only: not a valid regular expression ("));
    XSFLIB_CHECK(error({"--bogus", "a"}) == "error: unknown option --bogus (see --help)\n");

    // The options reach the rip.
    TestOptions o;
    const Printed parsed =
        ParseRip(folder, {"--output",  "out",    "--list",     "--no-length", "--bgm",   "--mode", "game",
                          "--archive", "x",      "--only",     "^SEQ_",       "--game",  "G",      "--artist",
                          "A",         "--year", "2001",       "--copyright", "C",       "--by",   "B",
                          "--jobs",    "3",      "--firmware", "f.bin",       "--level", "1",      "a"},
                 o);

    XSFLIB_CHECK(parsed.result == 0 && parsed.out.empty() && parsed.err.empty());
    XSFLIB_CHECK(o.out_dir == "out" && o.list && !o.lengths && o.bgm && o.mode == "game" && o.only_archive == "x");
    XSFLIB_CHECK(o.only_text == "^SEQ_" && o.game_name == "G" && o.artist == "A" && o.year == "2001");
    XSFLIB_CHECK(o.copyright == "C" && o.by == "B" && o.jobs == 3 && o.firmware == "f.bin");
}

// ParseJobs takes the whole numbers from 1 to kMaxJobs. For anything else it prints the error and leaves the count.
void TestJobs(const fs::path& folder)
{
    using xsflib::cli::kMaxJobs;
    unsigned jobs = 7;
    const auto parse = [&](const std::string& text)
    {
        return Capture(folder, [&] { return xsflib::cli::ParseJobs(text, jobs); });
    };

    const Printed one = parse("1");

    XSFLIB_CHECK(one.result == 0 && one.out.empty() && one.err.empty() && jobs == 1);

    const Printed most = parse(std::to_string(kMaxJobs));

    XSFLIB_CHECK(most.result == 0 && most.err.empty() && jobs == kMaxJobs);

    jobs = 7;
    for (const std::string text : {"", "0", "-1", "1025", "3x", "x", "99999999999999999999"})
    {
        const Printed bad = parse(text);

        XSFLIB_CHECK(bad.result == 2 && bad.out.empty() && jobs == 7);
        XSFLIB_CHECK(bad.err == "error: --jobs takes a number of threads from 1 to 1024, not '" + text + "'\n");
    }
}

void TestInputs(const fs::path& folder)
{
    // An input that doesn't exist stops the run. After the first input, the error says what -o names.
    const fs::path a = folder / "a";
    const fs::path missing = folder / "missing";
    std::ofstream(a).put('a');
    int runs = 0;
    const auto run_inputs = [&](std::initializer_list<std::string> args)
    {
        const auto parse = [&args](std::vector<std::string>& inputs)
        {
            inputs = args;
            return 0;
        };

        const auto before = [](std::vector<std::string>&)
        {
            return 0;
        };

        const auto run = [&runs](const std::string&)
        {
            runs++;
            return 0;
        };

        return Capture(folder, [&] { return xsflib::cli::RunInputs(parse, "folder", before, run); });
    };

    const Printed first = run_inputs({missing.string()});

    XSFLIB_CHECK(first.result == 1 && first.err == "error: " + missing.string() + ": no such file or folder\n");

    const Printed second = run_inputs({a.string(), missing.string()});

    XSFLIB_CHECK(second.result == 1 && runs == 0);
    XSFLIB_CHECK(second.err ==
                 "error: " + missing.string() + ": no such file or folder (-o names the output folder)\n");
}

// The streams: Output() is stdout until SetOutput sends it elsewhere, and --version and --help print there. Progress()
// is stderr, and SetQuiet silences it: the line of each input goes, the errors stay.
void TestStreams(const fs::path& folder)
{
    const fs::path a = folder / "a";
    const fs::path b = folder / "b";
    std::ofstream(a).put('a');
    std::ofstream(b).put('b');
    const auto run_inputs = [&]
    {
        const auto run = [](const std::string& input)
        {
            std::fprintf(xsflib::cli::Progress(), "ripped\n");
            if (input.ends_with("b"))
            {
                std::fprintf(stderr, "error: %s: bad\n", input.c_str());
                return 1;
            }

            return 0;
        };

        return Capture(folder, [&] { return xsflib::cli::RunEachInput({a.string(), b.string()}, run); });
    };

    const Printed loud = run_inputs();
    xsflib::cli::SetQuiet(true);
    const Printed quiet = run_inputs();
    xsflib::cli::SetQuiet(false);

    XSFLIB_CHECK(xsflib::cli::Output() == stdout && xsflib::cli::Progress() == stderr);
    XSFLIB_CHECK(loud.result == 1 && loud.out.empty());
    XSFLIB_CHECK(loud.err == "a:\nripped\n\nb:\nripped\nerror: " + b.string() + ": bad\n");
    XSFLIB_CHECK(quiet.result == 1 && quiet.out.empty() && quiet.err == "error: " + b.string() + ": bad\n");

    // --version prints to the stream that SetOutput gave, here stderr.
    xsflib::cli::SetOutput(stderr);
    const Printed redirected = ParsePlay(folder, {"--version"});
    xsflib::cli::SetOutput(nullptr);

    XSFLIB_CHECK(xsflib::cli::Output() == stdout);
    XSFLIB_CHECK(redirected.result == -1 && redirected.out.empty() && redirected.err == "testplay 1.0.0\n");
}

// The last line of a rip, then its output folder when it wrote a mini. Both go to the progress stream.
void TestReportRip(const fs::path& folder)
{
    const fs::path out = folder / "game_tst";
    const std::string input = (folder / "game.tst").string();
    const std::string output = "output: " + fs::absolute(out).lexically_normal().string() + "\n";
    const auto report = [&](std::size_t minis, const std::string& skipped)
    {
        const auto call = [&]
        {
            xsflib::cli::ReportRip(input, out, minis, "minitst", skipped);
            return 0;
        };
        const Printed printed = Capture(folder, call);

        return printed.out.empty() ? printed.err : "stdout: " + printed.out;
    };

    XSFLIB_CHECK(report(1, "") == "game.tst: 1 minitst file\n" + output);
    XSFLIB_CHECK(report(12, "; 3 sounds skipped (2 data missing, 1 no sound)") ==
                 "game.tst: 12 minitst files; 3 sounds skipped (2 data missing, 1 no sound)\n" + output);
    XSFLIB_CHECK(report(0, "; 1 sound skipped (no sound)") == "game.tst: nothing to rip; 1 sound skipped (no sound)\n");

    xsflib::cli::SetQuiet(true);
    const std::string quiet = report(3, "");
    xsflib::cli::SetQuiet(false);

    XSFLIB_CHECK(quiet.empty());
}

// The summary line of a rip, which ReportRip prints and a tool prints for each sound archive of a game.
void TestRipSummary()
{
    using xsflib::cli::RipSummary;

    XSFLIB_CHECK(RipSummary("game.tst", 1, "minitst", "") == "game.tst: 1 minitst file");
    XSFLIB_CHECK(RipSummary("sound/bgm.tsar", 12, "minitst", "; 3 sounds skipped (2 data missing, 1 no sound)") ==
                 "sound/bgm.tsar: 12 minitst files; 3 sounds skipped (2 data missing, 1 no sound)");
    XSFLIB_CHECK(RipSummary("sound/se.tsar", 0, "minitst", "; 1 sound skipped (no sound)") ==
                 "sound/se.tsar: nothing to rip; 1 sound skipped (no sound)");
}

// A pattern that compiles, and the error of one that doesn't: the reason of the C++ library, from a lower-case letter
// and without its final period.
void TestCompilePattern()
{
    XSFLIB_CHECK(std::regex_search("SEQ_BGM", xsflib::cli::CompilePattern("--only", "^SEQ_")));

    std::string what;
    try
    {
        xsflib::cli::CompilePattern("--only", "(a");
    }
    catch (const std::runtime_error& e)
    {
        what = e.what();
    }

    const std::string start = "--only: not a valid regular expression (";
    XSFLIB_CHECK(what.starts_with(start) && what.size() > start.size() + 1 && what.ends_with(")") &&
                 !what.ends_with(".)"));
    XSFLIB_CHECK(what.size() > start.size() && !(what[start.size()] >= 'A' && what[start.size()] <= 'Z'));
#if defined(_LIBCPP_VERSION)
    XSFLIB_CHECK(what == "--only: not a valid regular expression (the expression contained mismatched ( and ))");
#endif
}

// -o with more than one input is a bad command line.
void TestSingleInput(const fs::path& folder)
{
    const Printed one = Capture(folder, [] { return xsflib::cli::RequireSingleInput(1, "file"); });
    const Printed two = Capture(folder, [] { return xsflib::cli::RequireSingleInput(2, "archive"); });

    XSFLIB_CHECK(one.result == 0 && one.err.empty());
    XSFLIB_CHECK(two.result == 2 && two.out.empty() && two.err == "error: -o requires a single archive\n");
}

// The error when --only or --bgm selects no sound: the pattern, and music for --bgm.
void TestNoSoundMatches(const fs::path& folder)
{
    const auto no_match = [&folder](const std::string& only_text, bool bgm)
    {
        const Printed printed = Capture(folder, [&] { return xsflib::rip::NoSoundMatches(only_text, bgm); });
        return printed.result == 1 && printed.out.empty() ? printed.err : "exit " + std::to_string(printed.result);
    };

    XSFLIB_CHECK(no_match("^SEQ_", false) == "error: no sound matches '^SEQ_'\n");
    XSFLIB_CHECK(no_match("^SEQ_", true) == "error: no music matches '^SEQ_'\n");
    XSFLIB_CHECK(no_match("", true) == "error: no sequence is music (--bgm)\n");
}

// RipEachArchive rips the archives of a game one at a time. A failed read, a failed rip or an exception fails that
// archive alone, and an --archive that the game doesn't have stops the rip before it starts.
void TestRipEachArchive(const fs::path& folder)
{
    const std::vector<std::string> archives = {"sound/a.xsar", "sound/b.xsar", "sound/c.xsar", "sound/d.xsar"};
    std::vector<std::string> ripped_paths;
    std::size_t matched = 0;
    const auto read_file = [](const std::string& path, std::vector<uint8_t>& bytes)
    {
        bytes = {1, 2, 3};
        return path != "sound/b.xsar";
    };
    const auto rip_one = [&](std::size_t index, const std::string& path, std::vector<uint8_t> bytes) -> long long
    {
        ripped_paths.push_back(path);
        if (path == "sound/c.xsar")
        {
            throw std::runtime_error("damaged");
        }

        matched += bytes.size();
        return static_cast<long long>(index) + 2;
    };
    const auto rip = [&](const xsflib::cli::RipOptions& o, xsflib::cli::ArchivesRipped& ripped)
    {
        ripped_paths.clear();
        matched = 0;
        return Capture(folder,
                       [&]
                       {
                           ripped = xsflib::cli::RipEachArchive(archives, o, read_file, rip_one, matched);
                           return 0;
                       });
    };

    xsflib::cli::RipOptions all;
    xsflib::cli::ArchivesRipped ripped;
    const Printed printed = rip(all, ripped);
    XSFLIB_CHECK(ripped.minis == 2 + 5 && ripped.failed && !ripped.exit_code);
    XSFLIB_CHECK((ripped_paths == std::vector<std::string>{"sound/a.xsar", "sound/c.xsar", "sound/d.xsar"}));
    XSFLIB_CHECK(printed.out.empty() &&
                 printed.err == "error: sound/b.xsar: can't read it\nerror: sound/c.xsar: damaged\n");

    xsflib::cli::RipOptions one;
    one.only_archive = "sound/d.xsar";
    const Printed only = rip(one, ripped);
    XSFLIB_CHECK(ripped.minis == 5 && !ripped.failed && !ripped.exit_code && only.err.empty());
    XSFLIB_CHECK((ripped_paths == std::vector<std::string>{"sound/d.xsar"}));

    xsflib::cli::RipOptions missing;
    missing.only_archive = "sound/e.xsar";
    const Printed refused = rip(missing, ripped);
    XSFLIB_CHECK(ripped.exit_code == 1 && ripped.minis == 0 && ripped_paths.empty());
    XSFLIB_CHECK(refused.err == "error: the game has no sound archive sound/e.xsar (--list shows them)\n");

    // rip_one counts the sounds that --only matched. None matched in an archive that ripped: the selection matched no
    // sound.
    const auto rip_none = [&](std::size_t, const std::string&, std::vector<uint8_t>) -> long long
    {
        return 0;
    };
    xsflib::cli::RipOptions pattern;
    pattern.only_archive = "sound/a.xsar";
    pattern.only_text = "^BGM_";
    std::size_t none = 0;
    const Printed no_match = Capture(folder,
                                     [&]
                                     {
                                         ripped =
                                             xsflib::cli::RipEachArchive(archives, pattern, read_file, rip_none, none);
                                         return 0;
                                     });
    XSFLIB_CHECK(ripped.exit_code == 1 && no_match.err == "error: no sound matches '^BGM_'\n");

    // After a failed archive, the selection may have matched sounds that the archive contained: no such error.
    pattern.only_archive.clear();
    const Printed failed = Capture(folder,
                                   [&]
                                   {
                                       ripped =
                                           xsflib::cli::RipEachArchive(archives, pattern, read_file, rip_none, none);
                                       return 0;
                                   });
    XSFLIB_CHECK(ripped.failed && !ripped.exit_code && failed.err == "error: sound/b.xsar: can't read it\n");
}

// --var N=V, the value of a sequence variable.
void TestVarOption(const fs::path& folder)
{
    std::map<int, int16_t> variables;
    const auto take = [&](const std::string& value, int last = 31)
    {
        const Printed printed = Capture(folder, [&] { return xsflib::cli::TakeVarOption(value, variables, last); });
        return printed.result == 0 ? std::string() : std::to_string(printed.result) + " " + printed.err;
    };

    XSFLIB_CHECK(take("3=-5").empty() && take("0x1f=0x7fff").empty() && take("3=4").empty());
    XSFLIB_CHECK((variables == std::map<int, int16_t>{{3, 4}, {31, 32767}}));
    XSFLIB_CHECK(take("32=1") == "2 error: --var 32=1 is out of range\n");
    XSFLIB_CHECK(take("1=-32769") == "2 error: --var 1=-32769 is out of range\n");
    XSFLIB_CHECK(take("16=1", 15) == "2 error: --var 16=1 is out of range\n");
    XSFLIB_CHECK(take("x") == "2 error: --var requires N=V, not x\n" && variables.size() == 2);
}

// The refusals of an input that the tool doesn't rip, and of the options that a loose sound archive can't take.
void TestRefusals(const fs::path& folder)
{
    const Printed other =
        Capture(folder,
                []
                {
                    return xsflib::cli::RefuseOtherConsole("sound.bzsar", "a ZYX sound archive (ZSAR, .bzsar)",
                                                           "xyzrip rips XYZ sound archives (XSAR, .bxsar)");
                });
    XSFLIB_CHECK(other.result == 1 && other.out.empty() &&
                 other.err ==
                     "error: sound.bzsar: a ZYX sound archive (ZSAR, .bzsar); xyzrip rips XYZ sound archives "
                     "(XSAR, .bxsar)\n");

    const auto refuse = [&](const xsflib::cli::RipOptions& o)
    {
        const Printed printed =
            Capture(folder, [&] { return xsflib::cli::RefuseLooseArchiveOptions("sound.bxsar", o); });
        return std::to_string(printed.result) + " " + printed.err;
    };

    xsflib::cli::RipOptions archive_mode;
    archive_mode.mode = "archive";
    XSFLIB_CHECK(refuse(xsflib::cli::RipOptions{}) == "0 " && refuse(archive_mode) == "0 ");

    xsflib::cli::RipOptions game_mode;
    game_mode.mode = "game";
    XSFLIB_CHECK(refuse(game_mode) ==
                 "2 error: sound.bxsar: game mode requires the game itself, not just its sound archive\n");

    xsflib::cli::RipOptions only_archive;
    only_archive.only_archive = "sound/a.bxsar";
    XSFLIB_CHECK(refuse(only_archive) ==
                 "2 error: sound.bxsar: --archive picks one of a game's sound archives, and this is one already\n");
}

} // namespace

int main()
{
    const auto tests = []
    {
        const xsflib::testing::TempFolder temp("xsflib_cli_args_test");

        TestPlay(temp.Path());
        TestPlaySettings(temp.Path());
        TestRip(temp.Path());
        TestJobs(temp.Path());
        TestInputs(temp.Path());
        TestNoSoundMatches(temp.Path());
        TestStreams(temp.Path());
        TestSingleInput(temp.Path());
        TestReportRip(temp.Path());
        TestRipSummary();
        TestCompilePattern();
        TestRipEachArchive(temp.Path());
        TestVarOption(temp.Path());
        TestRefusals(temp.Path());
    };

    return xsflib::testing::RunTest("cli args", tests);
}
