// SPDX-License-Identifier: MIT

// The help of a command-line tool, in the one layout of docs/command-line.md: the usage line, the paragraphs of the
// tool and of its frame, then the options with their texts in a column. HelpText builds it from the parts of a Help and
// wraps it at kHelpWidth columns. The frames of the play and rip tools build their help with it, and so can any other
// frame.

#pragma once

#include <algorithm>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace xsflib::cli
{

// The width of a help, in columns.
inline constexpr std::size_t kHelpWidth = 80;

// The longest form of an option whose text starts on the line of the form. A longer form puts its text on the next
// line.
inline constexpr std::size_t kLongestInlineForm = 24;

// The help text of -q, --quiet, the same in every tool.
inline constexpr char kQuietHelp[] = "print errors and warnings only";

// An option in a help: its form, such as "-o, --output DIR", and its text. A text of one sentence has no final period.
// A text of several sentences is prose, with periods.
struct HelpOption
{
    std::string form;
    std::string text;
};

// The parts of a help. `usage` follows "usage: ", such as "xyzrip [options] <input> [<input> ...]". Each paragraph is
// wrapped on its own, and a blank line separates two paragraphs. A newline in a paragraph or in the text of an option
// starts a new line there. `options` come in their order. HelpText adds --version and -h, --help after them.
struct Help
{
    std::string usage;
    std::vector<std::string> paragraphs;
    std::vector<HelpOption> options;
};

namespace detail
{

// Appends `text` to `out`, wrapped at kHelpWidth columns. The first line continues the line that `out` ends with,
// which is `used` columns wide. Each later line starts with `indent` spaces. A word wider than a line stays whole. Ends
// with a newline.
inline void AppendWrapped(std::string& out, std::string_view text, std::size_t used, std::size_t indent)
{
    std::size_t column = used;
    bool line_empty = true;
    std::size_t i = 0;
    while (i < text.size())
    {
        if (text[i] == '\n')
        {
            out += '\n';
            out.append(indent, ' ');
            column = indent;
            line_empty = true;
            i++;
            continue;
        }

        if (text[i] == ' ')
        {
            i++;
            continue;
        }

        const std::size_t end = std::min(text.find_first_of(" \n", i), text.size());
        const std::string_view word = text.substr(i, end - i);
        if (!line_empty && column + 1 + word.size() > kHelpWidth)
        {
            out += '\n';
            out.append(indent, ' ');
            column = indent;
            line_empty = true;
        }

        if (!line_empty)
        {
            out += ' ';
            column++;
        }

        out += word;
        column += word.size();
        line_empty = false;
        i = end;
    }

    out += '\n';
}

} // namespace detail

// The help of `help`, in the layout of docs/command-line.md:
//
//   usage: xyzrip [options] <input> [<input> ...]
//
//   <each paragraph, wrapped>
//
//   options:
//     -o, --output DIR  put the rips in DIR
//     --version         show the version
//     -h, --help        show this help
//
// The texts of the options start two spaces after the widest form of kLongestInlineForm characters or fewer. A longer
// form puts its text on the next line, in the same column. A text that runs past kHelpWidth columns goes on in that
// column.
inline std::string HelpText(const Help& help)
{
    std::vector<HelpOption> options = help.options;
    options.push_back({"--version", "show the version"});
    options.push_back({"-h, --help", "show this help"});

    std::string text = "usage: " + help.usage + "\n";
    for (const std::string& paragraph : help.paragraphs)
    {
        text += '\n';
        detail::AppendWrapped(text, paragraph, 0, 0);
    }

    // The column of the texts: two spaces after the widest form that has its text on its line.
    std::size_t widest = 0;
    for (const HelpOption& option : options)
    {
        if (option.form.size() <= kLongestInlineForm)
        {
            widest = std::max(widest, option.form.size());
        }
    }

    const std::size_t column = 2 + widest + 2;

    text += "\noptions:\n";
    for (const HelpOption& option : options)
    {
        text += "  " + option.form;
        if (option.text.empty())
        {
            text += '\n';
            continue;
        }

        if (option.form.size() > kLongestInlineForm)
        {
            text += '\n';
            text.append(column, ' ');
        }
        else
        {
            text.append(column - 2 - option.form.size(), ' ');
        }

        detail::AppendWrapped(text, option.text, column, column);
    }

    return text;
}

// The sentence of a frame's paragraph that says where the files go: `The <what> go in a folder next to the input,
// named after it with "<suffix>" added.`
inline std::string FolderSentence(const std::string& what, const std::string& suffix)
{
    return "The " + what + " go in a folder next to the input, named after it with \"" + suffix + "\" added.";
}

// The sentence of a frame's paragraph about drag and drop: "You can also drop files on <tool>.exe on Windows or
// <app>.app on macOS." A tool without an app for macOS (an empty `app`) gets the sentence for Windows alone.
inline std::string DropParagraph(const std::string& tool, const std::string& app)
{
    const std::string mac = app.empty() ? "" : " or " + app + ".app on macOS";

    return "You can also drop files on " + tool + ".exe on Windows" + mac + ".";
}

} // namespace xsflib::cli
