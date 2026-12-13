// SPDX-License-Identifier: MIT

// Checks the layout of a help (cli/help.h) against docs/command-line.md: the usage line, the paragraphs wrapped at 80
// columns with a blank line between them, the column of the option texts, a long form with its text on the next line,
// the closing options, and the sentences of a frame's paragraph.

#include <cstddef>
#include <sstream>
#include <string>
#include <vector>

#include "xsflib/cli/help.h"
#include "xsflib/testing/check.h"

namespace
{

using xsflib::cli::DropParagraph;
using xsflib::cli::FolderSentence;
using xsflib::cli::Help;
using xsflib::cli::HelpText;
using xsflib::cli::kHelpWidth;
using xsflib::testing::Check;

std::vector<std::string> Lines(const std::string& text)
{
    std::vector<std::string> lines;
    std::istringstream in(text);
    for (std::string line; std::getline(in, line);)
    {
        lines.push_back(line);
    }

    return lines;
}

void TestLayout()
{
    Help help;
    help.usage = "xyzrip [options] <input> [<input> ...]";
    help.paragraphs = {"Rips each input.", "The rips go in a folder."};
    help.options = {{"-o, --output DIR", "put the rips in DIR"}, {"--list", "list the sound archives, then stop"}};

    const std::string text = HelpText(help);

    const std::string expected =
        "usage: xyzrip [options] <input> [<input> ...]\n"
        "\n"
        "Rips each input.\n"
        "\n"
        "The rips go in a folder.\n"
        "\n"
        "options:\n"
        "  -o, --output DIR  put the rips in DIR\n"
        "  --list            list the sound archives, then stop\n"
        "  --version         show the version\n"
        "  -h, --help        show this help\n";
    Check(text == expected, "the usage line, the paragraphs, then the options in a column two spaces after the widest");
}

void TestWrapping()
{
    Help help;
    help.usage = "xyzplay [options] <file> [<file> ...]";
    help.paragraphs = {std::string(30, 'a') + " " + std::string(30, 'b') + " " + std::string(30, 'c')};
    help.options = {{"--fade T",
                     "fade out over T instead of the tagged fade, which a long text wraps onto the next line "
                     "in the same column as the first"}};

    const std::vector<std::string> lines = Lines(HelpText(help));

    bool fits = true;
    for (const std::string& line : lines)
    {
        fits = fits && line.size() <= kHelpWidth;
    }

    Check(fits, "no line is wider than 80 columns");
    Check(lines.size() > 3 && lines[2] == std::string(30, 'a') + " " + std::string(30, 'b') &&
              lines[3] == std::string(30, 'c'),
          "a paragraph wraps between words");

    const std::size_t at = 6; // the line after "options:"
    Check(lines.size() > at + 1 && lines[at].starts_with("  --fade T    fade out") &&
              lines[at + 1].starts_with(std::string(14, ' ')) && lines[at + 1][14] != ' ',
          "an option text wraps into its column");
}

void TestLongForm()
{
    Help help;
    help.usage = "xyzrip [options] <input> [<input> ...]";
    help.options = {{"--game NAME, --artist NAME, --year DATE", "tags"}, {"--jobs N", "threads"}};

    const std::vector<std::string> lines = Lines(HelpText(help));

    // The column comes from the widest short form: "-h, --help" (10 characters), so the texts start at column 14.
    Check(lines.size() >= 7 && lines[3] == "  --game NAME, --artist NAME, --year DATE" &&
              lines[4] == std::string(14, ' ') + "tags" && lines[5] == "  --jobs N    threads",
          "a form over 24 characters puts its text on the next line, and doesn't widen the column");
}

void TestHardBreak()
{
    Help help;
    help.usage = "xyzrip <input>";
    help.paragraphs = {"Inputs:\n- a game\n- a sound archive"};

    const std::vector<std::string> lines = Lines(HelpText(help));

    Check(lines.size() > 4 && lines[2] == "Inputs:" && lines[3] == "- a game" && lines[4] == "- a sound archive",
          "a newline in a paragraph starts a new line");
}

void TestFrameSentences()
{
    Check(FolderSentence("rips", "_xyz") ==
              "The rips go in a folder next to the input, named after it with \"_xyz\" added.",
          "the folder sentence");
    Check(
        DropParagraph("xyzrip", "xyzrip") == "You can also drop files on xyzrip.exe on Windows or xyzrip.app on macOS.",
        "the drop sentence with an app for macOS");
    Check(DropParagraph("xyzrip", "") == "You can also drop files on xyzrip.exe on Windows.",
          "a tool without an app for macOS gets the sentence for Windows alone");
}

void TestQuietHelp()
{
    Check(std::string(xsflib::cli::kQuietHelp) == "print errors and warnings only", "the text of --quiet");
}

} // namespace

int main()
{
    TestLayout();
    TestWrapping();
    TestLongForm();
    TestHardBreak();
    TestFrameSentences();
    TestQuietHelp();

    return xsflib::testing::Summary("cli help");
}
