// SPDX-License-Identifier: MIT

// What a call prints to stdout and stderr, for a test that checks the messages of a program word for word. Capture
// runs the call with both streams sent to files in a folder of the test, then reads the files back.

#pragma once

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <functional>
#include <stdexcept>
#include <string>
#include <vector>

#if defined(_WIN32)
#include <io.h>
#else
#include <unistd.h>
#endif

#include "xsflib/files.h"
#include "xsflib/testing/temp_folder.h"

namespace xsflib::testing
{
namespace detail
{

// The descriptor of a C stream, for Redirect.
inline int Descriptor(std::FILE* stream)
{
#if defined(_WIN32)
    return _fileno(stream);
#else
    return fileno(stream);
#endif
}

inline int Duplicate(int descriptor)
{
#if defined(_WIN32)
    return _dup(descriptor);
#else
    return dup(descriptor);
#endif
}

inline void Replace(int from, int to)
{
#if defined(_WIN32)
    _dup2(from, to);
#else
    dup2(from, to);
#endif
}

inline void CloseDescriptor(int descriptor)
{
#if defined(_WIN32)
    _close(descriptor);
#else
    close(descriptor);
#endif
}

} // namespace detail

// Sends what `stream` prints to the file at `path` while the object exists. The file descriptor of the stream points at
// the file, so the output of code that writes to the descriptor goes there too.
class Redirect
{
public:
    Redirect(std::FILE* stream, const std::filesystem::path& path) : stream_(stream)
    {
        std::fflush(stream_);
        saved_ = detail::Duplicate(detail::Descriptor(stream_));
#if defined(_WIN32)
        file_ = _wfopen(path.c_str(), L"wb"); // a narrow path loses characters outside the ANSI code page
#else
        file_ = std::fopen(path.c_str(), "wb");
#endif
        if (file_ == nullptr)
        {
            detail::CloseDescriptor(saved_);
            throw std::runtime_error("can't write " + path.string());
        }

        detail::Replace(detail::Descriptor(file_), detail::Descriptor(stream_));
    }

    Redirect(const Redirect&) = delete;
    Redirect& operator=(const Redirect&) = delete;

    ~Redirect()
    {
        std::fflush(stream_);
        detail::Replace(saved_, detail::Descriptor(stream_));
        detail::CloseDescriptor(saved_);
        std::fclose(file_);
    }

private:
    std::FILE* stream_;
    std::FILE* file_ = nullptr;
    int saved_ = -1;
};

// The text of the file at `path`, byte for byte, or an empty string if it can't be read.
inline std::string ReadText(const std::filesystem::path& path)
{
    std::vector<uint8_t> bytes;
    if (!ReadFile(path, bytes))
    {
        return std::string();
    }

    return std::string(bytes.begin(), bytes.end());
}

// What a call returned and printed.
struct Printed
{
    int result = 0;
    std::string out;
    std::string err;
};

// Runs `call` with stdout and stderr sent to the files stdout.txt and stderr.txt in `folder`, such as the folder of a
// TempFolder. Returns what `call` returned and the text of each stream.
inline Printed Capture(const std::filesystem::path& folder, const std::function<int()>& call)
{
    Printed printed;
    {
        const Redirect out(stdout, folder / "stdout.txt");
        const Redirect err(stderr, folder / "stderr.txt");
        printed.result = call();
    }

    printed.out = ReadText(folder / "stdout.txt");
    printed.err = ReadText(folder / "stderr.txt");

    return printed;
}

// The text of `file` from its start, such as a temporary file that a call wrote to.
inline std::string FileText(std::FILE* file)
{
    std::string text;
    std::rewind(file);
    for (int c; (c = std::fgetc(file)) != EOF;)
    {
        text.push_back(static_cast<char>(c));
    }

    return text;
}

namespace detail
{

// A new number on each call, for the folder of each OutputOf. The time stamps in the names of the folders of nested
// calls can match.
inline unsigned NextOutputFolder()
{
    static std::atomic<unsigned> calls = 0;
    return calls++;
}

} // namespace detail

// The text that `run()` writes to `stream`, stdout or stderr, through a Redirect to a file in a TempFolder. The
// descriptor of the stream comes back when `run` returns or throws. Nest two calls to capture both streams of one call.
template <typename Run>
inline std::string OutputOf(std::FILE* stream, const Run& run)
{
    const TempFolder folder("xsflib_output_of_" + std::to_string(detail::NextOutputFolder()));
    const std::filesystem::path path = folder.Path() / "output.txt";
    {
        const Redirect redirect(stream, path);
        run();
    }

    return ReadText(path);
}

} // namespace xsflib::testing
