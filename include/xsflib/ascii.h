// SPDX-License-Identifier: MIT

// ASCII lowercasing and uppercasing for tag names, file names, extensions and names that a game hashes. Unlike
// std::tolower and std::toupper, they don't depend on the C locale. A host program such as foobar2000 may have changed
// that locale.

#pragma once

#include <string>
#include <utility>

namespace xsflib
{

namespace detail
{

// `s` with each character changed by `change`.
inline std::string ChangeEachChar(std::string s, char (*change)(char))
{
    for (char& c : s)
    {
        c = change(c);
    }

    return s;
}

} // namespace detail

// An ASCII letter in lower case, and any other character as it is.
inline char AsciiLower(char c)
{
    return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
}

inline std::string AsciiLower(std::string s)
{
    return detail::ChangeEachChar(std::move(s), AsciiLower);
}

// An ASCII letter in upper case, and any other character as it is.
inline char AsciiUpper(char c)
{
    return c >= 'a' && c <= 'z' ? static_cast<char>(c - 'a' + 'A') : c;
}

inline std::string AsciiUpper(std::string s)
{
    return detail::ChangeEachChar(std::move(s), AsciiUpper);
}

} // namespace xsflib
