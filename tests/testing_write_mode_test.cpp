// SPDX-License-Identifier: MIT

// Checks the mode `--write <folder>` of a test program (xsflib/testing/write_mode.h): the reading of its command line
// and the files that it writes.

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "inner_test.h"
#include "xsflib/files.h"
#include "xsflib/testing/check.h"
#include "xsflib/testing/command_line.h"
#include "xsflib/testing/files.h"
#include "xsflib/testing/temp_folder.h"
#include "xsflib/testing/write_mode.h"

namespace
{

// Only `<test> --write <folder>` is the mode. The folder is read as UTF-8.
void TestWriteFolder()
{
    const auto folder_of = [](const std::vector<std::string>& arguments)
    {
        xsflib::testing::CommandLine line("test", arguments);
        return xsflib::testing::WriteFolder(line.Argc(), line.Argv());
    };

    XSFLIB_CHECK(folder_of({"--write", "out"}) == std::filesystem::path("out"));
    XSFLIB_CHECK(folder_of({"--write", "\xE5\xA3\xB0"}) == xsflib::PathFromUtf8("\xE5\xA3\xB0"));
    XSFLIB_CHECK(!folder_of({}));
    XSFLIB_CHECK(!folder_of({"--write"}));
    XSFLIB_CHECK(!folder_of({"--read", "out"}));
    XSFLIB_CHECK(!folder_of({"--write", "out", "more"}));
}

// WriteFiles makes the folder and writes each file. A file that can't be written fails the run: here, a name that a
// folder has.
void TestWriteFiles()
{
    const xsflib::testing::TempFolder temp("xsflib_write_mode_test");
    const std::filesystem::path folder = temp.Path() / "a" / "b";
    const std::vector<uint8_t> bytes = {1, 2, 3};
    int written = 1;
    int refused = 0;
    std::string output;
    const auto write = [&]
    {
        written = xsflib::testing::WriteFiles("write", folder, {{"one.bin", bytes}, {"empty.bin", {}}});
        std::filesystem::create_directories(folder / "taken");
        refused = xsflib::testing::WriteFiles("write", folder, {{"taken", bytes}});
    };

    inner_test::StatusOf(write, output);

    XSFLIB_CHECK(written == 0);
    XSFLIB_CHECK(xsflib::testing::ReadTestFile(folder / "one.bin") == bytes);
    XSFLIB_CHECK(xsflib::testing::ReadTestFile(folder / "empty.bin").empty());
    XSFLIB_CHECK(refused == 1);
}

} // namespace

int main()
{
    const auto tests = []
    {
        TestWriteFolder();
        TestWriteFiles();
    };

    return xsflib::testing::RunTest("testing write mode", tests);
}
