// SPDX-License-Identifier: MIT

// The frame of the rip tool of a format: the options that every rip tool has, the help, the check of the inputs, the
// loop over them and main, by the standard of docs/command-line.md. The options, in the order of the help:
//
//   -o, --output DIR      the folder the rips go in
//   --list                list what the inputs contain, then stop
//   --mode game|archive   the rip mode, for a format with both modes
//   --archive PATH        rip only this sound archive of a game, for a format with --archive
//   --only REGEX          rip only the sounds whose label matches (ECMAScript regex)
//   --bgm                 rip only the music
//   --no-length           don't analyze lengths
//   the options of the format
//   --jobs N              length analyses run in parallel (default: the number of CPU threads)
//   -q, --quiet           print errors and warnings only
//   --game NAME, --artist NAME, --year DATE, --copyright TEXT, --by NAME
//   --version             show the version
//   -h, --help            show this help
//
// The inputs are ripped one after another. An input that fails doesn't stop the rest. Each format gives its names, the
// parts of its help and its other options in a RipTool, and rips each input itself. The main function of the format
// calls RunRipTool. A rip tool analyzes the lengths of its sounds with AnalyzeLengths (length_analysis.h), and ends the
// report of each input with ReportRip. RipEachArchive rips the sound archives of a game one at a time.

#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <regex>
#include <string>
#include <string_view>
#include <thread>
#include <tuple>
#include <utility>
#include <vector>

#include "xsflib/ascii.h"
#include "xsflib/cli/help.h"
#include "xsflib/cli/length_analysis.h"
#include "xsflib/cli/tool.h"
#include "xsflib/files.h"
#include "xsflib/psf/psf.h"
#include "xsflib/rip/file_names.h"
#include "xsflib/rip/length_tags.h"
#include "xsflib/rip/tool.h"
#include "xsflib/text.h"

namespace xsflib::cli
{

// The options that every rip tool has. The options of a format derive from it. `by` is the value of the tag <format>by,
// or empty for none. `ripper` is the name and the version of the rip tool, such as "xyzrip 1.2.0", the value of the
// ripper tag (RipTags), or empty for none.
struct RipOptions
{
    std::regex only{".*"};
    std::string only_text; // the pattern --only gave, or empty
    std::string out_dir, mode, only_archive, game_name, artist, year, copyright, by, ripper;
    bool list = false, lengths = true, bgm = false, quiet = false;
    unsigned jobs = 0;
};

// The file names of each output folder, by the lower-cased absolute path of the folder. Rips in the same folder share
// them. Then no rip overwrites the files of another rip. The names of other files in a folder, such as copies of the
// files of a game beside a set, have a registry for each extension. Its key is the key of the folder, a NUL and the
// extension. No folder has that key: a path contains no NUL.
using FileNameRegistries = std::map<std::string, rip::FileNames>;

namespace detail
{

// The key of `folder` in a FileNameRegistries. Folders whose names differ only in case count as one: Windows and macOS
// treat them as one folder.
inline std::string FolderKey(const std::filesystem::path& folder)
{
    return AsciiLower(std::filesystem::absolute(folder).lexically_normal().string());
}

} // namespace detail

// The registry of file names for the rips in `folder`, with the extensions of the format.
inline rip::FileNames& NamesIn(FileNameRegistries& registries, const std::filesystem::path& folder,
                               const std::string& library_extension, const std::string& mini_extension)
{
    return registries.try_emplace(detail::FolderKey(folder), library_extension, mini_extension).first->second;
}

// The registry of the names of the files with `extension` in `folder`, apart from the names of the rips. Both of its
// extensions are `extension`.
inline rip::FileNames& NamesIn(FileNameRegistries& registries, const std::filesystem::path& folder,
                               const std::string& extension)
{
    return registries.try_emplace(detail::FolderKey(folder) + '\0' + extension, extension, extension).first->second;
}

// What differs between the rip tools of the formats: the names, the parts of the help (RipHelp), the other options and
// the rip of an input. Each text of the help follows docs/command-line.md: an option text of one sentence has no final
// period.
template <typename Options>
struct RipTool
{
    // The name of the tool ("xyzrip") and its version. The name is the default of --by when `by_defaults_to_tool` is
    // set, and the name of the ripper tag when `ripper_tag` is set.
    std::string name;
    std::string version;

    // The suffix of the folder that the rips of an input go in, such as "_xyz", for the paragraph of the frame.
    std::string suffix;

    // The paragraphs of the tool, after the usage line.
    std::vector<std::string> description;

    // The word for an input in the usage line, such as "input" or "image": "usage: xyzrip [options] <input> [<input>
    // ...]".
    std::string input_word = "input";

    // The word for a sound in the help and in the skipped sounds, such as "sound", "track" or "song". Its plural adds
    // an "s".
    std::string sound_word = "sound";

    // What --list lists: "list <list_help>, then stop".
    std::string list_help = "what each input contains";

    // The text of --mode game|archive, for a format with both modes.
    std::string mode_help;

    // Where the path of --archive comes from: "rip only this sound archive of a game (<archive_help>)". Without it, the
    // text ends after "game".
    std::string archive_help;

    // The whole text of --only, or empty for "rip only the <sound_word>s whose label matches".
    std::string only_help;

    // The whole text of --no-length before `no_length_help`, or empty for "skip the length analysis and omit the length
    // and fade tags". A tool whose rips run the analysis for more than the tags, such as to find the silent sounds,
    // sets it.
    std::string no_length_text;

    // The detail of --bgm and --no-length after their texts, with its punctuation first, such as ": the
    // sequences of music" or ". With --only, ...". Empty for none.
    std::string bgm_help;
    std::string no_length_help;

    // What --jobs counts: "the number of <jobs_word> that run at once".
    std::string jobs_word = "length analyses";

    // What --game defaults to: "--game defaults to <game_default>".
    std::string game_default = "the input's name";

    // Whether --by defaults to the name of the tool. Otherwise <format>by is written only when --by is given.
    bool by_defaults_to_tool = true;

    // Whether each rip gets the ripper tag, <name>=<name> <version> (RipTags).
    bool ripper_tag = true;

    // Whether the tool has an app for macOS, <name>.app, that files can be dropped on.
    bool droplet_app = true;

    // The options of the format, in their order in the help, after --no-length.
    std::vector<HelpOption> options;

    // Whether the format has --mode game|archive.
    bool modes = true;

    // Whether the format has --archive PATH.
    bool archives = true;

    // The most length analyses that a 32-bit build runs at once, if the format limits them.
    std::optional<unsigned> max_jobs_32bit;

    // Takes one of the other options of the format. `next` reads the value of the option. When the command line ends
    // before the value, `next` throws, and the frame prints "error: <option> requires a value". Returns -1 if `option`
    // isn't one of them, 0 when it took the option, or 2 after printing an error.
    std::function<int(const std::string& option, const std::function<std::string()>& next, Options& o)> parse_option;

    // Runs once before the first input, after the inputs are checked. It may take some inputs out. Returns 0 to go on,
    // or the exit code.
    std::function<int(std::vector<std::string>& inputs, Options& o)> before_inputs;

    // Rips one input, with the file names of the folders written so far. Returns its exit code.
    std::function<int(const std::string& input, const Options& o, FileNameRegistries& names)> rip_input;
};

// The help of a rip tool, from the parts in `tool`, in the layout and the order of docs/command-line.md.
template <typename Options>
std::string RipHelp(const RipTool<Options>& tool)
{
    Help help;
    help.usage = tool.name + " [options] <" + tool.input_word + "> [<" + tool.input_word + "> ...]";
    help.paragraphs = tool.description;
    help.paragraphs.push_back(FolderSentence("rips", tool.suffix) + " " +
                              DropParagraph(tool.name, tool.droplet_app ? tool.name : ""));

    std::vector<HelpOption>& options = help.options;
    options.push_back({"-o, --output DIR", "put the rips in DIR"});
    options.push_back({"--list", "list " + tool.list_help + ", then stop"});
    if (tool.modes)
    {
        options.push_back({"--mode game|archive", tool.mode_help});
    }

    if (tool.archives)
    {
        const std::string where = tool.archive_help.empty() ? "" : " (" + tool.archive_help + ")";
        options.push_back({"--archive PATH", "rip only this sound archive of a game" + where});
    }

    const std::string only =
        tool.only_help.empty() ? "rip only the " + tool.sound_word + "s whose label matches" : tool.only_help;
    options.push_back({"--only REGEX", only});
    options.push_back({"--bgm", "rip only the music" + tool.bgm_help});
    const std::string no_length = tool.no_length_text.empty()
                                      ? "skip the length analysis and omit the length and fade tags"
                                      : tool.no_length_text;
    options.push_back({"--no-length", no_length + tool.no_length_help});
    options.insert(options.end(), tool.options.begin(), tool.options.end());

    const std::string cap =
        tool.max_jobs_32bit ? ", and at most " + std::to_string(*tool.max_jobs_32bit) + " in a 32-bit build" : "";
    options.push_back({"--jobs N", "the number of " + tool.jobs_word +
                                       " that run at once (default: the number of CPU threads" + cap + ")"});
    options.push_back({"-q, --quiet", kQuietHelp});

    const std::string by = tool.by_defaults_to_tool ? ", --by to " + tool.name : "; --by is written only when given";
    options.push_back({"--game NAME, --artist NAME, --year DATE, --copyright TEXT, --by NAME",
                       "tags (--game defaults to " + tool.game_default + by + ")"});

    return HelpText(help);
}

// The tags that every rip of the format gets: the game and the tags given on the command line, the ripper tag, the name
// of the ripper as <format>by (such as xyzby) when `o.by` isn't empty, the mode as <format>_mode when `mode` isn't
// null, and utf8. The ripper tag is named after the rip tool, with its name and version as its value:
// xyzrip=xyzrip 1.2.0
// (`o.ripper`). It's written when `o.ripper` isn't empty. A check that hashes a rip leaves it out
// (docs/command-line.md, "The ripper tag").
inline psf::Tags RipTags(const RipOptions& o, const std::string& game_name, const std::string& format, const char* mode)
{
    psf::Tags common;
    common["game"] = game_name;

    if (!o.artist.empty())
    {
        common["artist"] = o.artist;
    }

    if (!o.year.empty())
    {
        common["year"] = o.year;
    }

    if (!o.copyright.empty())
    {
        common["copyright"] = o.copyright;
    }

    if (!o.ripper.empty())
    {
        common[o.ripper.substr(0, o.ripper.find(' '))] = o.ripper;
    }

    if (!o.by.empty())
    {
        common[format + "by"] = o.by;
    }

    if (mode != nullptr)
    {
        common[format + "_mode"] = mode;
    }

    common["utf8"] = "1"; // tags are UTF-8 (PSF convention)

    return common;
}

// The reason of a sound that makes no sound, at a volume of 0 among them.
inline constexpr char kNoSound[] = "no sound";

// The reason of a sound whose data isn't in the input, such as a sequence whose bank is in a file that isn't beside a
// sound archive, or past the end of a truncated archive.
inline constexpr char kDataMissing[] = "data missing";

// The sounds that a rip skipped for one cause: their count and why, such as kNoSound.
struct Skipped
{
    std::size_t count = 0;
    std::string why;
};

// "; 3 sounds skipped (2 data missing, 1 no sound)", or nothing when none were skipped. Each cause with a count gives
// its count and its reason, in the order of `causes`. A single cause gives its reason alone: "; 1 sound skipped (no
// sound)". `noun` is the tool's word for a sound, such as "sound". Its plural adds an "s".
inline std::string SkippedText(const std::vector<Skipped>& causes, const std::string& noun)
{
    std::size_t total = 0;
    std::vector<const Skipped*> counted;
    for (const Skipped& cause : causes)
    {
        if (cause.count > 0)
        {
            total += cause.count;
            counted.push_back(&cause);
        }
    }

    if (total == 0)
    {
        return "";
    }

    std::string reasons = counted.size() == 1 ? counted[0]->why : "";
    for (std::size_t i = 0; counted.size() > 1 && i < counted.size(); i++)
    {
        reasons += (i ? ", " : "") + std::to_string(counted[i]->count) + " " + counted[i]->why;
    }

    return "; " + Counted(total, noun, noun + "s") + " skipped (" + reasons + ")";
}

// The summary of a rip of `name`, such as the file name of an input or the path of a sound archive in a game, without
// a newline: "game.xyz: 12 minixyz files; 3 sounds skipped (2 data missing, 1 no sound)", or "game.xyz: nothing to
// rip" and the skipped sounds when the rip wrote no mini. `minis` is the number of minis written, `mini_word` the
// extension of a mini without its dot ("minixyz"), and `skipped` the text of SkippedText. A tool that reports each
// sound archive of a game prints this line for each, and no "output:" line: the macOS droplet opens each folder that
// such a line names.
inline std::string RipSummary(const std::string& name, std::size_t minis, const std::string& mini_word,
                              const std::string& skipped)
{
    const std::string what = minis ? Counted(minis, mini_word + " file", mini_word + " files") : "nothing to rip";

    return name + ": " + what + skipped;
}

// Prints the last line of the rip of `input` (RipSummary of its file name), then the output folder `out_dir` when the
// rip wrote a mini, on the progress stream (docs/command-line.md):
//
//   game.xyz: 12 minixyz files; 3 sounds skipped (2 data missing, 1 no sound)
//   output: /path/to/game_xyz
inline void ReportRip(const std::string& input, const std::filesystem::path& out_dir, std::size_t minis,
                      const std::string& mini_word, const std::string& skipped)
{
    const std::string name = rip::InputPath(input).filename().string();
    std::fprintf(Progress(), "%s\n", RipSummary(name, minis, mini_word, skipped).c_str());
    if (minis > 0)
    {
        rip::ReportOutput(out_dir);
    }
}

// Writes the library `bytes` into `out_dir` under the name that `names` gives it from `base` (see
// FileNames::LibraryIn). Creates `out_dir` if it doesn't exist. The library of an earlier rip there stays. Prints a
// line for the file on the progress stream: "wrote NAME (N bytes)". Returns the name of the library, or nothing after
// printing an error. Throws std::filesystem::filesystem_error if the folder can't be created.
inline std::optional<std::string> WriteLibrary(const std::filesystem::path& out_dir, rip::FileNames& names,
                                               const std::string& base, const std::vector<uint8_t>& bytes)
{
    const std::string name = names.LibraryIn(out_dir, base, bytes);
    std::filesystem::create_directories(out_dir);
    if (!rip::WriteFile(out_dir / PathFromUtf8(name), bytes))
    {
        std::fprintf(stderr, "error: can't write %s\n", name.c_str());
        return std::nullopt;
    }

    std::fprintf(Progress(), "wrote %s (%zu bytes)\n", name.c_str(), bytes.size());

    return name;
}

// How WriteMinis tags and reports the minis.
struct MiniSettings
{
    // The tag that gets the label of each job, such as "xyz_sound", or empty for none.
    std::string sound_tag;

    // Whether the line of each file gives the size of the file after its name: "0001 Title.minixyz  1234 bytes". The
    // length and the first sounds follow (FirstSoundsText): "  length 1:00.000  first sample 0:01.000  over -72 dB
    // 0:01.101".
    bool sizes = false;

    // If not null, FileNames::NumberedMini() names the minis by their indexes and labels, such as "01 Title.minixyz".
    // Otherwise FileNames::Mini() names them. The function makes a label valid in a file name. The number has two
    // digits, or as many as the number of jobs requires. The caller numbers the jobs from 1 to the number of jobs.
    std::string (*title_for_file)(const std::string& label) = nullptr;

    // If not null, gets the path of each file written, in the order of the jobs.
    std::vector<std::filesystem::path>* paths = nullptr;

    // The stream for the line of each file, or null for the progress stream (Progress).
    std::FILE* stream = nullptr;

    // The stream for the errors and the warnings.
    std::FILE* errors = stderr;
};

// The two first sounds of `timing` for the line of a mini, as times from the start of its analysis. The first sample
// that isn't 0 comes first, then the first frame over -72 dB:
//
//   "  first sample 0:01.000  over -72 dB 0:01.101"
//
// A time that the timing doesn't have is left out.
inline std::string FirstSoundsText(const rip::Timing& timing)
{
    std::string text;
    if (timing.first_sample_ms)
    {
        text += "  first sample " + psf::FormatTime(*timing.first_sample_ms);
    }

    if (timing.first_sound_ms)
    {
        text += "  over -72 dB " + psf::FormatTime(*timing.first_sound_ms);
    }

    return text;
}

// Prints a warning when the first sample of `timing` comes more than 0.1 s before its first sound over -72 dB. The mini
// `name` then starts with a quiet sound that a player plays and a level test doesn't hear.
inline void WarnOfQuietStart(const std::string& name, const rip::Timing& timing, std::FILE* stream)
{
    constexpr long long kQuietStartMs = 100;
    if (timing.first_sample_ms && timing.first_sound_ms &&
        *timing.first_sound_ms - *timing.first_sample_ms > kQuietStartMs)
    {
        std::fprintf(stream, "warning: %s starts %lld ms before its first sound over -72 dB\n", name.c_str(),
                     *timing.first_sound_ms - *timing.first_sample_ms);
    }
}

// Writes a mini file for each job into `out_dir`, named by `names`, with the `common` tags, the label of the job as its
// title and as the tag `settings.sound_tag`, and its length tags when it has a timing (rip::TagsOfTiming, counted from
// `from`). The timing of a job starts with its track. A job has an `index`, the number in the name of its file, a
// `label` and an optional `timing`. `build(job, tags)` makes the file. It may add tags to `tags` first. Prints a line
// for each file to `settings.stream`: its name, its size with `settings.sizes`, its length, and the two first sounds of
// its timing (FirstSoundsText). It also prints a warning to `settings.errors` for a mini whose first sample comes more
// than 0.1 s before its first sound over -72 dB. Returns the number of files written, or -1 after printing an error. A
// timing without a first sample under rip::LengthFrom::kFirstSound is an error.
template <typename Job, typename Build>
int WriteMinis(const std::filesystem::path& out_dir, rip::FileNames& names, const std::vector<Job>& jobs,
               const psf::Tags& common, rip::LengthFrom from, const MiniSettings& settings, const Build& build)
{
    std::FILE* const lines = settings.stream != nullptr ? settings.stream : Progress();
    const int digits = std::max(2, static_cast<int>(std::to_string(jobs.size()).size()));
    int count = 0;
    for (const Job& job : jobs)
    {
        psf::Tags tags = common;
        tags["title"] = job.label;
        if (!settings.sound_tag.empty())
        {
            tags[settings.sound_tag] = job.label;
        }

        const std::string name = settings.title_for_file
                                     ? names.NumberedMini(job.index, digits, settings.title_for_file(job.label))
                                     : names.Mini(job.index, job.label);
        std::string length;
        if (job.timing)
        {
            const std::optional<rip::LengthTags> lengths = rip::TagsOfTiming(*job.timing, from, 0.0);
            if (!lengths)
            {
                std::fprintf(settings.errors, "error: the length analysis gave %s no first sample to count from\n",
                             name.c_str());
                return -1;
            }

            rip::SetLengthTags(tags, *lengths);
            length = lengths->length;
            WarnOfQuietStart(name, *job.timing, settings.errors);
        }

        const std::filesystem::path path = out_dir / PathFromUtf8(name);
        const std::vector<uint8_t> mini = build(job, tags);
        if (!rip::WriteFile(path, mini))
        {
            std::fprintf(settings.errors, "error: can't write %s\n", name.c_str());
            return -1;
        }

        count++;
        if (settings.paths)
        {
            settings.paths->push_back(path);
        }

        const char* length_label = length.empty() ? "" : "  length ";
        const std::string first_sounds = job.timing ? FirstSoundsText(*job.timing) : std::string();
        if (settings.sizes)
        {
            std::fprintf(lines, "%s  %zu bytes%s%s%s\n", name.c_str(), mini.size(), length_label, length.c_str(),
                         first_sounds.c_str());
        }
        else
        {
            std::fprintf(lines, "%s%s%s%s\n", name.c_str(), length_label, length.c_str(), first_sounds.c_str());
        }
    }

    return count;
}

// WriteMinis with the tag `sound_tag`, and lines without sizes on the progress stream.
template <typename Job, typename Build>
int WriteMinis(const std::filesystem::path& out_dir, rip::FileNames& names, const std::vector<Job>& jobs,
               const psf::Tags& common, rip::LengthFrom from, const std::string& sound_tag, const Build& build)
{
    MiniSettings settings;
    settings.sound_tag = sound_tag;

    return WriteMinis(out_dir, names, jobs, common, from, settings, build);
}

// What RipEachArchive did: the minis that it wrote in all the archives, and whether an archive failed. When the rip
// stops at once, `exit_code` is the exit code of the input: after the refusal of an --archive that the game doesn't
// have, or when --only or --bgm matched no sound (rip::NoSoundMatches).
struct ArchivesRipped
{
    std::size_t minis = 0;
    bool failed = false;
    std::optional<int> exit_code;
};

// Rips each of the sound archives of a game, `archives` (their paths in the game), or only the one that --archive names
// (`o.only_archive`). An --archive that names none of them is refused: "error: the game has no sound archive <path>
// (--list shows them)", and nothing is ripped. `read_file(path, bytes)` reads an archive, and returns false when it
// can't: "error: <path>: can't read it". `rip_one(index, path, bytes)` rips the archive at `index` of `archives`, and
// returns the number of minis that it wrote, or a number below 0 after printing an error. It chooses the folder and the
// registry of file names of the archive. An exception from `rip_one` fails that archive alone: "error: <path>: <what>".
// The rips go on with the next archive. `matched` is the number of sounds that the selection of --only or --bgm
// matched, which `rip_one` counts. When it stays 0 with --only or --bgm, and no archive failed, the selection matched
// no sound.
template <typename ReadFile, typename RipOne>
ArchivesRipped RipEachArchive(const std::vector<std::string>& archives, const RipOptions& o, const ReadFile& read_file,
                              const RipOne& rip_one, const std::size_t& matched)
{
    ArchivesRipped ripped;
    if (!o.only_archive.empty() && std::find(archives.begin(), archives.end(), o.only_archive) == archives.end())
    {
        std::fprintf(stderr, "error: the game has no sound archive %s (--list shows them)\n", o.only_archive.c_str());
        ripped.exit_code = 1;

        return ripped;
    }

    for (std::size_t a = 0; a < archives.size(); a++)
    {
        const std::string& path = archives[a];
        if (!o.only_archive.empty() && path != o.only_archive)
        {
            continue;
        }

        // An exception, such as the error of a damaged file or of too little memory for the length analysis, fails
        // this archive alone.
        try
        {
            std::vector<uint8_t> bytes;
            if (!read_file(path, bytes))
            {
                std::fprintf(stderr, "error: %s: can't read it\n", path.c_str());
                ripped.failed = true;
                continue;
            }

            const long long minis = rip_one(a, path, std::move(bytes));
            if (minis < 0)
            {
                ripped.failed = true;
                continue;
            }

            ripped.minis += static_cast<std::size_t>(minis);
        }
        catch (const std::exception& e)
        {
            std::fprintf(stderr, "error: %s: %s\n", path.c_str(), e.what());
            ripped.failed = true;
        }
    }

    if (matched == 0 && (!o.only_text.empty() || o.bgm) && !ripped.failed)
    {
        ripped.exit_code = rip::NoSoundMatches(o.only_text, o.bgm);
    }

    return ripped;
}

// The value of --var N=V for a sequence variable: N from 0 to `last` and V a 16-bit signed number, in decimal or in
// hex (0x...). Puts V in `variables` under N, and returns 0. Prints the error of ParseAssignmentOption and returns 2
// for any other value, such as "error: --var 32=1 is out of range".
inline int TakeVarOption(const std::string& value, std::map<int, int16_t>& variables, int last = 31)
{
    try
    {
        const Assignment assignment = ParseAssignmentOption("--var", value, last, INT16_MIN, INT16_MAX);
        variables[static_cast<int>(assignment.index)] = static_cast<int16_t>(assignment.value);
    }
    catch (const std::runtime_error& e)
    {
        std::fprintf(stderr, "error: %s\n", e.what());
        return 2;
    }

    return 0;
}

// Refuses the input `input`, a sound archive of another console: "error: <input>: <what>; <rips>", where `what` names
// the kind of archive, such as "a ZYX sound archive (ZSAR, .bzsar)", and `rips` what the tool rips, such as "xyzrip
// rips XYZ sound archives (XSAR, .bxsar)". Returns the exit code, 1.
inline int RefuseOtherConsole(const std::string& input, std::string_view what, const std::string& rips)
{
    std::fprintf(stderr, "error: %s: %.*s; %s\n", input.c_str(), static_cast<int>(what.size()), what.data(),
                 rips.c_str());

    return 1;
}

// Refuses the options that a loose sound archive `input` can't take: game mode, which runs the code of the game, and
// --archive, which picks one of the sound archives of a game. Prints the error and returns 2, or returns 0 when the
// options fit.
inline int RefuseLooseArchiveOptions(const std::string& input, const RipOptions& o)
{
    if (o.mode == "game")
    {
        std::fprintf(stderr, "error: %s: game mode requires the game itself, not just its sound archive\n",
                     input.c_str());
        return 2;
    }

    if (!o.only_archive.empty())
    {
        std::fprintf(stderr, "error: %s: --archive picks one of a game's sound archives, and this is one already\n",
                     input.c_str());
        return 2;
    }

    return 0;
}

namespace detail
{

// Takes one of the options that every rip tool has, or one of the other options of the format (RipTool::parse_option).
// `only` gets the pattern of --only. Returns -1 if `a` isn't one of them, 0 when it took `a`, or the exit code after
// printing an error.
template <typename Options>
int TakeRipOption(const RipTool<Options>& tool, const std::string& a, OptionValue& value, Options& o, std::string& only)
{
    // The options that take text, and what each sets.
    const std::pair<const char*, std::string*> text_options[] = {{"-o", &o.out_dir},
                                                                 {"--output", &o.out_dir},
                                                                 {"--only", &only},
                                                                 {"--game", &o.game_name},
                                                                 {"--artist", &o.artist},
                                                                 {"--year", &o.year},
                                                                 {"--copyright", &o.copyright},
                                                                 {"--by", &o.by}};
    for (const auto& [name, field] : text_options)
    {
        if (a == name)
        {
            *field = value();
            return 0;
        }
    }

    if (tool.modes && a == "--mode")
    {
        o.mode = value();
        return 0;
    }

    if (tool.archives && a == "--archive")
    {
        o.only_archive = value();
        return 0;
    }

    // The options that set a flag, and the value that each gives it.
    const std::tuple<const char*, bool*, bool> flag_options[] = {
        {"--list", &o.list, true}, {"--bgm", &o.bgm, true}, {"--no-length", &o.lengths, false}};
    for (const auto& [name, flag, set] : flag_options)
    {
        if (a == name)
        {
            *flag = set;
            return 0;
        }
    }

    if (a == "-q" || a == "--quiet")
    {
        o.quiet = true;
        return 0;
    }

    // A missing value returns 0: the parse then prints "requires a value", the text of the standard.
    if (a == "--jobs")
    {
        const std::string text = value();
        return value.Missing() ? 0 : ParseJobs(text, o.jobs);
    }

    if (!tool.parse_option)
    {
        return -1;
    }

    // next() throws this when the value is missing at the end of the command line. The format's option then gets no
    // empty value.
    struct MissingValue
    {
    };

    const std::function<std::string()> next = [&value]
    {
        std::string text = value();
        if (value.Missing())
        {
            throw MissingValue{};
        }

        return text;
    };

    try
    {
        return tool.parse_option(a, next, o);
    }
    catch (const MissingValue&)
    {
        return 0;
    }
}

// Checks the options once the command line is read, and fills in the default number of jobs. `only` is the pattern of
// --only. Returns 0 to go on, or 2 after printing an error.
template <typename Options>
int CheckRipOptions(const RipTool<Options>& tool, const std::string& only, Options& o)
{
    if (tool.modes && !o.mode.empty() && o.mode != "game" && o.mode != "archive")
    {
        std::fprintf(stderr, "error: --mode must be game or archive\n");
        return 2;
    }

    // A pattern that doesn't compile is reported now, before anything is written.
    if (!only.empty())
    {
        try
        {
            o.only = CompilePattern("--only", only);
            o.only_text = only;
        }
        catch (const std::runtime_error& e)
        {
            std::fprintf(stderr, "error: %s\n", e.what());
            return 2;
        }
    }

    if (o.jobs == 0)
    {
        o.jobs = std::max(1u, std::thread::hardware_concurrency());
        if constexpr (sizeof(void*) < 8)
        {
            if (tool.max_jobs_32bit)
            {
                o.jobs = std::min(o.jobs, *tool.max_jobs_32bit);
            }
        }
    }

    return 0;
}

// Reads the options and inputs. Returns 0 to go on, -1 when there's nothing more to do (after --help or --version), or
// the exit code.
template <typename Options>
int ParseRipArgs(const RipTool<Options>& tool, int argc, char** argv, Options& o, std::vector<std::string>& inputs)
{
    std::string only;
    const auto usage = [&tool](std::FILE* out)
    {
        std::fputs(RipHelp(tool).c_str(), out);
    };

    const auto option = [&](const std::string& a, OptionValue& value)
    {
        return TakeRipOption(tool, a, value, o, only);
    };

    if (const int parsed = ParseArguments(tool, argc, argv, usage, option, inputs))
    {
        return parsed;
    }

    return CheckRipOptions(tool, only, o);
}

template <typename Options>
int RunRip(const RipTool<Options>& tool, int argc, char** argv)
{
    Options o;
    o.by = tool.by_defaults_to_tool ? tool.name : "";
    o.ripper = tool.ripper_tag ? tool.name + " " + tool.version : "";
    const auto parse = [&](std::vector<std::string>& inputs)
    {
        const int parsed = ParseRipArgs(tool, argc, argv, o, inputs);
        SetQuiet(o.quiet);

        return parsed;
    };

    const auto before = [&](std::vector<std::string>& inputs)
    {
        return tool.before_inputs ? tool.before_inputs(inputs, o) : 0;
    };

    // The rips share the file names of the folders written so far.
    FileNameRegistries names;
    const auto rip_input = [&](const std::string& in)
    {
        return tool.rip_input(in, o, names);
    };

    return RunInputs(parse, "folder", before, rip_input);
}

} // namespace detail

// Runs the rip tool with the command line `argc` and `argv`, and returns its exit code. The main function of a format
// returns it.
template <typename Options>
int RunRipTool(const RipTool<Options>& tool, int argc, char** argv)
{
    return RunTool([&] { return detail::RunRip(tool, argc, argv); });
}

} // namespace xsflib::cli
