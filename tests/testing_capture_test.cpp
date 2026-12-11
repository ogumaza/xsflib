// SPDX-License-Identifier: MIT

// Checks OutputOf and FileText (xsflib/testing/capture.h): the text of each stream, nested captures, and the stream's
// descriptor after a call that throws.

#include <cstdio>
#include <stdexcept>
#include <string>

#include "xsflib/testing/capture.h"
#include "xsflib/testing/check.h"

namespace
{

using xsflib::testing::FileText;
using xsflib::testing::OutputOf;

// Two nested calls capture both streams of one call.
void TestBothStreams()
{
    std::string out;
    const auto print = []
    {
        std::printf("to stdout\n");
        std::fprintf(stderr, "to stderr\n");
    };

    const std::string err = OutputOf(stderr, [&] { out = OutputOf(stdout, print); });

    XSFLIB_CHECK(out == "to stdout\n");
    XSFLIB_CHECK(err == "to stderr\n");
}

// A call that throws gives the stream its descriptor back: the outer capture gets the text printed after the throw.
void TestThrow()
{
    bool thrown = false;
    const auto throwing = []
    {
        std::printf("before\n");
        throw std::runtime_error("stop");
    };

    const auto outer = [&]
    {
        try
        {
            OutputOf(stdout, throwing);
        }
        catch (const std::runtime_error&)
        {
            thrown = true;
        }

        std::printf("after\n");
    };

    const std::string text = OutputOf(stdout, outer);

    XSFLIB_CHECK(thrown);
    XSFLIB_CHECK(text == "after\n");
}

// FileText reads a file from its start, wherever its position is.
void TestFileText()
{
    std::FILE* file = std::tmpfile();
    XSFLIB_REQUIRE(file != nullptr);
    std::fputs("one\ntwo", file);

    const std::string text = FileText(file);
    std::fclose(file);

    XSFLIB_CHECK(text == "one\ntwo");
}

} // namespace

int main()
{
    const auto tests = []
    {
        TestBothStreams();
        TestThrow();
        TestFileText();
    };

    return xsflib::testing::RunTest("testing capture", tests);
}
