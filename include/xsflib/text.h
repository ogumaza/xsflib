// SPDX-License-Identifier: MIT

// Numbers as text, the same in every locale: hex for messages, decimals, and whole numbers, assignments "N=V" and
// ranges "FIRST-LAST" from options and tags. SplitList gives the items of a list in an option or a tag. Plural and
// Counted give the words of a count in a message.

#pragma once

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace xsflib
{

// `value` in hex with a 0x prefix and at least `digits` digits: "0x1f", or "0x0000001f" with 8 digits. With `upper`,
// the digits are capitals: "0x0000001F".
std::string Hex(uint32_t value, int digits = 0, bool upper = false);

// `bytes` in hex, two digits for each byte and no prefix, with `separator` between two bytes: "0a1f", or "0A 1F" with
// `upper` and a space.
std::string HexBytes(std::span<const uint8_t> bytes, bool upper = false, std::string_view separator = {});

// A number read from the start of a text, and the number of characters it took.
struct DecimalNumber
{
    double value = 0.0;
    std::size_t length = 0;
};

// How ReadDecimal reads a number.
struct DecimalRules
{
    // C's rules, those of std::strtod in the current C locale: white space before the number, hex, infinity and NaN,
    // and the decimal point of the locale alone. A program whose options have always taken numbers that way keeps its
    // messages.
    bool c_rules = false;
};

// Reads a decimal number from the start of `text` the same way in every locale: an optional sign, digits with an
// optional '.' or ',' before decimals, and an optional exponent ("1.5e3"). Returns nullopt if `text` doesn't start with
// one. Unlike std::strtod, ReadDecimal reads no white space, hex, infinity or NaN. With C's rules in `rules`, it reads
// them as std::strtod does.
std::optional<DecimalNumber> ReadDecimal(std::string_view text, const DecimalRules& rules = {});

// A plain decimal number, the whole of `text` apart from the white space around it: digits, then an optional '.' and
// more digits. Returns nullopt for anything else: a sign, a ',', an exponent, or a '.' without digits on both sides.
// ReadDecimal would take some of those.
std::optional<float> ParsePlainDecimal(std::string_view text);

// How ParseInteger reads a number.
struct IntegerRules
{
    // The base: 0, 10 or 16, or with C's rules any base that std::strtoll takes. With 0, the number is decimal, or hex
    // after a 0x prefix. With 16, the 0x prefix may be there or not.
    int base = 0;

    // C's rules, those of std::strtoll: white space before the number, a plus sign, any number of digits with the value
    // clamped to 64 bits, and the bases of std::strtoll. A program whose options have always taken numbers that way
    // keeps its messages.
    bool c_rules = false;

    // Whether a minus sign may come first. Without C's rules only.
    bool minus = true;
};

// Why ParseInteger found no number: the text isn't one, or its digits require more than 32 bits.
enum class IntegerError
{
    kNotNumber,
    kOutOfRange,
};

// A whole number, the whole of `text`. Without C's rules, ParseInteger doesn't depend on the C locale. It then takes no
// white space or other characters around the number, and the digits hold at most 32 bits. Returns nothing if `text`
// isn't such a number. A given `error` then contains the reason.
std::optional<int64_t> ParseInteger(std::string_view text, const IntegerRules& rules = {},
                                    IntegerError* error = nullptr);

// An assignment "N=V" of two whole numbers, such as the number of a sequence variable and its value.
struct Assignment
{
    int64_t index = 0;
    int64_t value = 0;
};

// One assignment "N=V", the whole of `text`: numbers that ParseInteger reads by `rules` before and after the first '='.
// Returns nothing if `text` has no '=' or either side isn't such a number. The caller checks the range of each number.
std::optional<Assignment> ParseAssignment(std::string_view text, const IntegerRules& rules = {});

// A range "FIRST-LAST" of two whole numbers, such as the songs that a tool checks.
struct IntegerRange
{
    int first = 0;
    int last = 0;
};

// One range "FIRST-LAST", the whole of `text`: numbers that ParseInteger reads by `rules` before and after the first
// '-'. The first '-' ends FIRST. FIRST therefore takes no minus sign. Returns nothing if `text` has no '-', or if
// either side isn't such a number or is outside the range of int.
std::optional<IntegerRange> ParseRange(std::string_view text, const IntegerRules& rules = {});

// The characters that separate the items of a list in an option or a tag, such as "0=1, 17=-1": commas and white space,
// line breaks included.
inline constexpr std::string_view kListSeparators = ", \t\r\n";

// The items of a list in `text`: the runs of characters between kListSeparators, in order. Separators may repeat, and
// may come first or last. A text of separators alone has no items.
std::vector<std::string_view> SplitList(std::string_view text);

// `one` for a count of 1, and `many` for any other count, such as "it" and "them".
template <std::integral Count>
std::string Plural(Count count, std::string_view one, std::string_view many)
{
    return std::string(count == 1 ? one : many);
}

// A count and its noun, such as "1 bank" or "40 banks".
template <std::integral Count>
std::string Counted(Count count, std::string_view one, std::string_view many)
{
    return std::to_string(count) + " " + Plural(count, one, many);
}

} // namespace xsflib
