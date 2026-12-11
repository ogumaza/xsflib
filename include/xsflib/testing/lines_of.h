// SPDX-License-Identifier: MIT

// The lines that a test's code writes to a stream: LinesOf.

#pragma once

#include <cstddef>
#include <cstdio>
#include <string>
#include <vector>

#include "xsflib/testing/capture.h"

namespace xsflib::testing
{

// The lines that `run(file)` writes to `file`, a temporary file. Each line is without its newline. A last line without
// a newline is left out.
template <typename Run>
inline std::vector<std::string> LinesOf(const Run& run)
{
    std::FILE* file = std::tmpfile();
    if (!file)
    {
        return {"no temporary file"};
    }

    run(file);
    const std::string text = FileText(file);
    std::fclose(file);

    std::vector<std::string> lines;
    for (std::size_t start = 0, end; (end = text.find('\n', start)) != std::string::npos; start = end + 1)
    {
        lines.push_back(text.substr(start, end - start));
    }

    return lines;
}

} // namespace xsflib::testing
