// SPDX-License-Identifier: MIT

// The two streams of a command-line tool besides its errors (docs/command-line.md, "Streams"). Output() is the stream
// of the output that was asked for: --list, --info, --version and --help. Progress() is the stream of the progress
// lines: the line of each file, "wrote", the last line of a rip and "output:". --quiet silences Progress() (SetQuiet).
// Errors, warnings and notes go to stderr. cli/tool.h includes this header.

#pragma once

#include <cstdio>

namespace xsflib::cli
{
namespace detail
{

// The state of the streams of the program. One state serves every translation unit: an inline function has one static.
struct Streams
{
    std::FILE* output = nullptr; // stdout when null
    bool quiet = false;
};

inline Streams& StreamState()
{
    static Streams streams;

    return streams;
}

// The null device, opened once, at the first call. Nothing written to it shows. The initialisation of a static local
// is thread-safe, so threads that call it first at the same time get one stream.
inline std::FILE* NullDevice()
{
#ifdef _WIN32
    static std::FILE* const kNullDevice = std::fopen("NUL", "w");
#else
    static std::FILE* const kNullDevice = std::fopen("/dev/null", "w");
#endif

    return kNullDevice;
}

} // namespace detail

// The stream of the output that was asked for: stdout, or the stream that SetOutput gave.
inline std::FILE* Output()
{
    std::FILE* output = detail::StreamState().output;

    return output != nullptr ? output : stdout;
}

// Sends the output that was asked for to `stream` from now on, such as a copy of stdout that a tool takes before it
// sends stdout elsewhere. A null `stream` gives stdout back.
inline void SetOutput(std::FILE* stream)
{
    detail::StreamState().output = stream;
}

// The stream of the progress lines of a rip or play tool: stderr, or the null device after SetQuiet(true). If the null
// device can't be opened, the lines go to stderr.
inline std::FILE* Progress()
{
    if (detail::StreamState().quiet)
    {
        if (std::FILE* null_device = detail::NullDevice())
        {
            return null_device;
        }
    }

    return stderr;
}

// Silences the progress lines (--quiet), or lets them print again.
inline void SetQuiet(bool quiet)
{
    detail::StreamState().quiet = quiet;
}

} // namespace xsflib::cli
