// SPDX-License-Identifier: MIT

// The mode `<test> --write <folder>` of a test program: it writes the files that the test builds into a folder, for
// another test or for a run of another program on them.

#pragma once

#include <cstdint>
#include <cstring>
#include <filesystem>
#include <optional>
#include <utility>
#include <vector>

#include "xsflib/files.h"
#include "xsflib/testing/check.h"

namespace xsflib::testing
{

// The folder of the command line `<test> --write <folder>`, or nothing for any other command line.
inline std::optional<std::filesystem::path> WriteFolder(int argc, char** argv)
{
    if (argc != 3 || std::strcmp(argv[1], "--write") != 0)
    {
        return std::nullopt;
    }

    return PathFromUtf8(argv[2]);
}

// Writes each of `files`, a name and its bytes, into `folder`. Returns the exit status of the run `name`.
inline int WriteFiles(const char* name, const std::filesystem::path& folder,
                      const std::vector<std::pair<const char*, std::vector<uint8_t>>>& files)
{
    const auto write = [&]
    {
        std::filesystem::create_directories(folder);
        for (const auto& [file, bytes] : files)
        {
            XSFLIB_CHECK(!WriteFile(folder / file, bytes));
        }
    };

    return RunTest(name, write);
}

} // namespace xsflib::testing
