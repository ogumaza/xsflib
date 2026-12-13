// SPDX-License-Identifier: MIT

// The main function around the run of a command-line tool, the check of the inputs of the play and rip tools, and the
// loop over them (see play.h and rip.h). A tool that uses RunTool links xsflib::console. The play and rip tools also
// share the reading of their command lines (ParseArguments) and the steps of their runs (RunInputs), and so can any
// other frame. The output that was asked for goes to Output(), and the progress lines to Progress() (streams.h).

#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <regex>
#include <set>
#include <stdexcept>
#include <string>
#include <system_error>
#include <vector>

#include "xsflib/ascii.h"
#include "xsflib/cli/streams.h"
#include "xsflib/console.h"
#include "xsflib/rip/tool.h"
#include "xsflib/text.h"

namespace xsflib::cli
{

// How the main function of a tool sets up the console. The defaults are the settings of the play and rip tools.
struct ToolConsole
{
    // Whether the code page of the console comes back when the tool exits (see console::UseUtf8Output).
    bool restore_code_page = true;

    // Whether stdout is line-buffered (see console::LineBufferOutput).
    bool line_buffered = false;

    // Where the prompt goes when Windows opened a console window for the tool alone, and the text of the prompt.
    std::FILE* prompt_stream = stderr;
    const char* prompt = "\nPress Enter to close this window.";
};

// The main function of a tool: sets the console up from `setup`, calls `run`, and keeps open a console window that
// Windows opened for the tool alone. Returns the exit code of `run`. An error that escapes `run`, an allocation failure
// during a long run among them, prints its message and gives 1.
//
// On Windows, output to a file or a pipe goes out unbuffered (see console::UnbufferRedirectedOutput). The window waits
// only while stdin and stdout are the console (see console::WaitInOwnWindow).
template <typename Run>
int RunTool(const Run& run, const ToolConsole& setup = {})
{
    xsflib::console::UseUtf8Output(setup.restore_code_page);
#ifdef _WIN32
    xsflib::console::UnbufferRedirectedOutput();
#endif
    if (setup.line_buffered)
    {
        xsflib::console::LineBufferOutput();
    }

    int result = 1;
    try
    {
        result = run();
    }
    catch (const std::exception& e)
    {
        std::fprintf(stderr, "error: %s\n", e.what());
    }

    xsflib::console::WaitInOwnWindow(setup.prompt_stream, setup.prompt);

    return result;
}

// Checks that every input exists, before anything is written. Dropped files always exist. The check catches typos, and
// output paths passed as positional arguments instead of with -o. `output` is what -o names: "file" or "folder".
// Returns false after printing the error.
inline bool InputsExist(const std::vector<std::string>& inputs, const char* output)
{
    const std::string hint = std::string(" (-o names the output ") + output + ")";
    for (std::size_t i = 0; i < inputs.size(); i++)
    {
        std::error_code ec;
        if (!std::filesystem::exists(inputs[i], ec))
        {
            std::fprintf(stderr, "error: %s: no such file or folder%s\n", inputs[i].c_str(), i ? hint.c_str() : "");
            return false;
        }
    }

    return true;
}

// Runs `run(input)` on each input in turn, and returns the highest exit code. A failed input doesn't stop the rest.
// With more than one input, a line with the name of the input and a colon comes before its messages, on Progress().
// The macOS droplet reports each input from the messages after its line. An input with the canonical path of an
// earlier input is skipped. Where the canonical path can't be found, the absolute path without a trailing separator
// takes its place. An exception from `run` is reported as an error of the input.
template <typename Run>
int RunEachInput(const std::vector<std::string>& inputs, const Run& run)
{
    namespace fs = std::filesystem;

    std::set<fs::path> done;
    int result = 0;
    for (std::size_t i = 0; i < inputs.size(); i++)
    {
        const std::string& in = inputs[i];
        const fs::path path = rip::InputPath(in);

        if (inputs.size() > 1)
        {
            std::fprintf(Progress(), "%s%s:\n", i ? "\n" : "", path.filename().string().c_str());
        }

        std::error_code ec;
        const fs::path canonical = fs::weakly_canonical(in, ec);
        if (!done.insert(ec ? path : canonical).second)
        {
            std::fprintf(Progress(), "skipped duplicate input\n");
            continue;
        }

        try
        {
            result = std::max(result, run(in));
        }
        catch (const std::exception& e)
        {
            std::fprintf(stderr, "error: %s: %s\n", in.c_str(), e.what());
            result = std::max(result, 1);
        }
    }

    return result;
}

// The value of an option on a command line: the argument after the option.
class OptionValue
{
public:
    // The value of the option at argv[i]. Reading the value moves `i` past it.
    OptionValue(int argc, char** argv, int& i) : argc_(argc), argv_(argv), i_(i)
    {
    }

    // Reads the value. At the end of the command line, it gives an empty string, and Missing() becomes true.
    std::string operator()()
    {
        if (i_ + 1 >= argc_)
        {
            missing_ = true;
            return "";
        }

        return argv_[++i_];
    }

    // Whether the command line ended before the value.
    bool Missing() const
    {
        return missing_;
    }

private:
    int argc_;
    char** argv_;
    int& i_;
    bool missing_ = false;
};

// The most threads that --jobs accepts.
inline constexpr unsigned kMaxJobs = 1024;

// Reads `text`, the value of --jobs, into `jobs`: a number of threads from 1 to kMaxJobs. A missing value is the empty
// text, and it gets the same error as any other text. Returns 0, or 2 after printing the error.
inline int ParseJobs(const std::string& text, unsigned& jobs)
{
    char* end = nullptr;
    const long n = std::strtol(text.c_str(), &end, 10);
    if (text.empty() || *end || n < 1 || n > static_cast<long>(kMaxJobs))
    {
        std::fprintf(stderr, "error: --jobs takes a number of threads from 1 to %u, not '%s'\n", kMaxJobs,
                     text.c_str());
        return 2;
    }

    jobs = static_cast<unsigned>(n);

    return 0;
}

// Reads `value`, the value N=V of `option`: an index N from 0 to `max_index` and a number V from `min` to `max`, each
// in decimal or in hex (0x...). Throws std::runtime_error for another form ("--var requires N=V, not x") or a number
// out of range ("--var 32=1 is out of range"). A frame prints the text after "error: " and exits with 2.
inline Assignment ParseAssignmentOption(const std::string& option, const std::string& value, int64_t max_index,
                                        int64_t min, int64_t max)
{
    const std::optional<Assignment> assignment = ParseAssignment(value);
    if (!assignment)
    {
        throw std::runtime_error(option + " requires N=V, not " + value);
    }

    if (assignment->index < 0 || assignment->index > max_index || assignment->value < min || assignment->value > max)
    {
        throw std::runtime_error(option + " " + value + " is out of range");
    }

    return *assignment;
}

// Reads the command line of a tool. -h and --help print the help to Output() with `usage(Output())`. --version prints
// the name and the version of the tool (`tool.name` and `tool.version`) to Output(). `option(a, value)` takes the
// options of the tool. It returns -1 if `a` isn't one of them, 0 when it took `a`, or the exit code after it prints an
// error. An option whose value is missing gets the error "error: <option> requires a value". Any other argument that
// starts with '-' is an unknown option, and the rest are the inputs. Without inputs, the help goes to stderr. Each
// error gives exit code 2. Returns 0 to go on, -1 when there's nothing more to do (after --help or --version), or the
// exit code.
template <typename Tool, typename Usage, typename Option>
int ParseArguments(const Tool& tool, int argc, char** argv, const Usage& usage, const Option& option,
                   std::vector<std::string>& inputs)
{
    for (int i = 1; i < argc; i++)
    {
        const std::string a = argv[i];
        if (a == "-h" || a == "--help")
        {
            usage(Output());
            return -1;
        }

        if (a == "--version")
        {
            std::fprintf(Output(), "%s %s\n", tool.name.c_str(), tool.version.c_str());
            return -1;
        }

        OptionValue value(argc, argv, i);
        const int taken = option(a, value);
        if (taken > 0)
        {
            return taken;
        }

        if (taken < 0 && a.size() > 1 && a[0] == '-')
        {
            std::fprintf(stderr, "error: unknown option %s (see --help)\n", a.c_str());
            return 2;
        }

        if (taken < 0)
        {
            inputs.push_back(a);
        }

        if (value.Missing())
        {
            std::fprintf(stderr, "error: %s requires a value\n", a.c_str());
            return 2;
        }
    }

    if (inputs.empty())
    {
        usage(stderr);
        return 2;
    }

    return 0;
}

// The steps of the run of a play or rip tool. `parse(inputs)` reads the command line, and returns what ParseArguments
// does. Then every input must exist (InputsExist, with `output`). `before(inputs)` runs once before the first input,
// and returns 0 to go on, or the exit code. Then `run(input)` runs on each input (RunEachInput). Returns the exit code.
template <typename Parse, typename Before, typename Run>
int RunInputs(const Parse& parse, const char* output, const Before& before, const Run& run)
{
    std::vector<std::string> inputs;
    if (const int parsed = parse(inputs))
    {
        return parsed < 0 ? 0 : parsed;
    }

    if (!InputsExist(inputs, output))
    {
        return 1;
    }

    if (const int result = before(inputs))
    {
        return result;
    }

    return RunEachInput(inputs, run);
}

// The pattern `text` of the option `option`, such as --only, as an ECMAScript regular expression. Throws
// std::runtime_error when `text` isn't one: "<option>: not a valid regular expression (<what>)", where <what> is the
// reason from the C++ library with its first letter in lower case and without a final period, such as "--only: not a
// valid regular expression (the expression contained mismatched ( and ))".
inline std::regex CompilePattern(const std::string& option, const std::string& text)
{
    try
    {
        return std::regex(text);
    }
    catch (const std::regex_error& e)
    {
        std::string what = e.what();
        if (!what.empty() && what.back() == '.')
        {
            what.pop_back();
        }

        if (!what.empty())
        {
            what[0] = AsciiLower(what[0]);
        }

        throw std::runtime_error(option + ": not a valid regular expression (" + what + ")");
    }
}

// Refuses -o with more than one input: prints "error: -o requires a single <input_word>" and returns 2. `input_word`
// is the word of the usage line, such as "file". Returns 0 for one input or none.
inline int RequireSingleInput(std::size_t inputs, const std::string& input_word)
{
    if (inputs <= 1)
    {
        return 0;
    }

    std::fprintf(stderr, "error: -o requires a single %s\n", input_word.c_str());

    return 2;
}

} // namespace xsflib::cli
