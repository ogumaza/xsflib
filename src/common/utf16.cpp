// SPDX-License-Identifier: MIT

// The conversion of UTF-8 text to UTF-16 (see utf8.h). It has a file of its own. A program that doesn't call it then
// links none of its code.

#include <string>
#include <string_view>

#include "xsflib/utf8.h"

namespace xsflib
{

std::u16string Utf16FromUtf8(std::string_view text)
{
    // The character that stands for a UTF-8 sequence that doesn't decode.
    constexpr char16_t kReplacement = 0xfffd;

    std::u16string utf16;
    while (!text.empty())
    {
        const auto [c, length] = Utf8Character(text);
        if (length == 0)
        {
            utf16.push_back(kReplacement);
            text.remove_prefix(1);
            continue;
        }

        if (c > 0xffff)
        {
            utf16.push_back(static_cast<char16_t>(0xd800 + ((c - 0x10000) >> 10)));
            utf16.push_back(static_cast<char16_t>(0xdc00 + ((c - 0x10000) & 0x3ff)));
        }
        else
        {
            utf16.push_back(static_cast<char16_t>(c));
        }

        text.remove_prefix(length);
    }

    return utf16;
}

} // namespace xsflib
