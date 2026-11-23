// SPDX-License-Identifier: MIT

// Reading the files of a test, such as the files of a game in a private test.

#pragma once

#include <cstdint>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <vector>

#include "xsflib/files.h"

namespace xsflib::testing
{

// The bytes of the file at `path`. Throws std::runtime_error ("can't read" and the path) when the file can't be read.
inline std::vector<uint8_t> ReadTestFile(const std::filesystem::path& path)
{
    std::vector<uint8_t> bytes;
    if (!ReadFile(path, bytes))
    {
        throw std::runtime_error("can't read " + Utf8(path));
    }

    return bytes;
}

} // namespace xsflib::testing
