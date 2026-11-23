// SPDX-License-Identifier: MIT

// Plain decimal numbers (see text.h). They have a file of their own. A program that doesn't read one then links none of
// this code.

#include <algorithm>
#include <cstddef>
#include <optional>
#include <string_view>

#include "xsflib/text.h"

namespace xsflib
{
namespace
{

// `text` without the white space around it. Text of nothing but white space gives an empty view.
std::string_view TrimSpace(std::string_view text)
{
    constexpr std::string_view kSpace = " \t\r\n";
    const std::size_t first = text.find_first_not_of(kSpace);
    if (first == std::string_view::npos)
    {
        return {};
    }

    return text.substr(first, text.find_last_not_of(kSpace) - first + 1);
}

} // namespace

std::optional<float> ParsePlainDecimal(std::string_view text)
{
    text = TrimSpace(text);
    if (text.empty())
    {
        return std::nullopt;
    }

    const std::size_t point = text.find('.');
    const auto digits = [](std::string_view part)
    {
        return std::ranges::all_of(part, [](char c) { return c >= '0' && c <= '9'; });
    };

    if (point == 0 || !digits(text.substr(0, point)) ||
        (point != std::string_view::npos && (point + 1 == text.size() || !digits(text.substr(point + 1)))))
    {
        return std::nullopt;
    }

    const std::optional<DecimalNumber> number = ReadDecimal(text);
    if (!number || number->length != text.size())
    {
        return std::nullopt;
    }

    return static_cast<float>(number->value);
}

} // namespace xsflib
