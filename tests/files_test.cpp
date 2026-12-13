// SPDX-License-Identifier: MIT

// Checks the common files' helpers for files and numbers (xsflib/files.h and xsflib/text.h): UTF-8 paths, reading and
// writing whole files, extensions, hex, whole numbers and decimals from text. It also checks the tests' reading of a
// whole file (xsflib/testing/files.h).
// The test also checks how SplitList splits a list into its items.

#include "xsflib/files.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <ios>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "xsflib/testing/check.h"
#include "xsflib/testing/files.h"
#include "xsflib/testing/temp_folder.h"
#include "xsflib/text.h"

namespace fs = std::filesystem;

namespace
{

void TestPaths()
{
    // A name outside every ANSI code page comes back as it went in.
    const std::string kName = "Ünïcode \xe5\x90\x8d\xe5\x89\x8d/set.minixyz";

    XSFLIB_CHECK(xsflib::Utf8(xsflib::PathFromUtf8(kName)) == kName);
    XSFLIB_CHECK(xsflib::Utf8(xsflib::PathFromUtf8(kName).filename()) == "set.minixyz");
}

// The file name of a path in a game's file system: the part after the last '/', or the whole path.
void TestFileNameOf()
{
    XSFLIB_CHECK(xsflib::FileNameOf("content/Sound/sound.xyz") == "sound.xyz");
    XSFLIB_CHECK(xsflib::FileNameOf("sound.xyz") == "sound.xyz");
    XSFLIB_CHECK(xsflib::FileNameOf("/sound.xyz") == "sound.xyz");
    XSFLIB_CHECK(xsflib::FileNameOf("content/Sound/").empty());
    XSFLIB_CHECK(xsflib::FileNameOf("").empty());
}

// An extension matches at the end of a name, with ASCII letters in any case.
void TestEndsInExtension()
{
    XSFLIB_CHECK(xsflib::EndsInExtension("Audio/menuIntro.ADP", ".adp") && xsflib::EndsInExtension("set.zip", ".ZIP"));
    XSFLIB_CHECK(xsflib::EndsInExtension(".adp", ".adp") && xsflib::EndsInExtension("set", ""));
    XSFLIB_CHECK(!xsflib::EndsInExtension("adp", ".adp") && !xsflib::EndsInExtension("menu.adp.txt", ".adp"));
}

void TestFiles()
{
    const xsflib::testing::TempFolder temp("xsflib_files_test");
    const fs::path& folder = temp.Path();
    const fs::path path = folder / xsflib::PathFromUtf8("d\xc3\xa9j\xc3\xa0 vu.bin");

    // A file written whole reads back whole.
    std::vector<uint8_t> data(70000);
    for (std::size_t i = 0; i < data.size(); i++)
    {
        data[i] = static_cast<uint8_t>(i * 13 + (i >> 9));
    }

    XSFLIB_CHECK(!xsflib::WriteFile(path, data));
    std::vector<uint8_t> read;
    XSFLIB_CHECK(xsflib::ReadFile(path, read) && read == data);

    // A size limit rejects a larger file. An empty file reads as empty.
    XSFLIB_CHECK(!xsflib::ReadFile(path, read, data.size() - 1));
    XSFLIB_CHECK(xsflib::ReadFile(path, read, data.size()) && read == data);
    XSFLIB_CHECK(!xsflib::WriteFile(path, std::vector<uint8_t>{}));
    XSFLIB_CHECK(xsflib::ReadFile(path, read) && read.empty());

    // A file that isn't there can't be read, or written in a folder that isn't there.
    const fs::path missing = folder / "no folder" / "file.bin";

    XSFLIB_CHECK(!xsflib::ReadFile(missing, read));
    XSFLIB_CHECK(xsflib::WriteFile(missing, data) == "can't write " + xsflib::Utf8(missing));

    // A test's reading of a whole file gives the bytes, or throws with the path.
    XSFLIB_CHECK(!xsflib::WriteFile(path, data) && xsflib::testing::ReadTestFile(path) == data);
    XSFLIB_CHECK(xsflib::testing::ErrorOf<std::runtime_error>([&missing] { xsflib::testing::ReadTestFile(missing); }) ==
                 "can't read " + xsflib::Utf8(missing));

    // A stream reads whole too. A zero byte doesn't end it.
    std::istringstream stream(std::string("abc\0def", 7), std::ios::binary);
    XSFLIB_CHECK(xsflib::ReadStream(stream, read) && read == std::vector<uint8_t>({'a', 'b', 'c', 0, 'd', 'e', 'f'}));
}

void TestHex()
{
    XSFLIB_CHECK(xsflib::Hex(0) == "0x0");
    XSFLIB_CHECK(xsflib::Hex(0x1f) == "0x1f");
    XSFLIB_CHECK(xsflib::Hex(0x1f, 8) == "0x0000001f");
    XSFLIB_CHECK(xsflib::Hex(0xffffffff, 8) == "0xffffffff");
    XSFLIB_CHECK(xsflib::Hex(0xabc, 8, true) == "0x00000ABC");
}

void TestHexBytes()
{
    const std::vector<uint8_t> bytes = {0x0a, 0x1f, 0xc0};

    XSFLIB_CHECK(xsflib::HexBytes(bytes) == "0a1fc0");
    XSFLIB_CHECK(xsflib::HexBytes(bytes, true, " ") == "0A 1F C0");
    XSFLIB_CHECK(xsflib::HexBytes({}).empty());
}

void TestParseInteger()
{
    XSFLIB_CHECK(xsflib::ParseInteger("12") == 12);
    XSFLIB_CHECK(xsflib::ParseInteger("-12") == -12);
    XSFLIB_CHECK(xsflib::ParseInteger("0x1F") == 31);
    XSFLIB_CHECK(xsflib::ParseInteger("0X1f") == 31);
    XSFLIB_CHECK(xsflib::ParseInteger("-0x10") == -16);
    XSFLIB_CHECK(xsflib::ParseInteger("4294967295") == 4294967295);
    XSFLIB_CHECK(!xsflib::ParseInteger("4294967296"));
    XSFLIB_CHECK(!xsflib::ParseInteger(""));
    XSFLIB_CHECK(!xsflib::ParseInteger("-"));
    XSFLIB_CHECK(!xsflib::ParseInteger("0x"));
    XSFLIB_CHECK(!xsflib::ParseInteger(" 1"));
    XSFLIB_CHECK(!xsflib::ParseInteger("1 "));
    XSFLIB_CHECK(!xsflib::ParseInteger("1.5"));
}

void TestIntegerErrors()
{
    // The reason for no number, and a rule without the minus sign.
    xsflib::IntegerError why = xsflib::IntegerError::kOutOfRange;

    XSFLIB_CHECK(!xsflib::ParseInteger("12a", {}, &why) && why == xsflib::IntegerError::kNotNumber);
    XSFLIB_CHECK(!xsflib::ParseInteger("0x100000000", {}, &why) && why == xsflib::IntegerError::kOutOfRange);
    XSFLIB_CHECK(!xsflib::ParseInteger("99999999999a", {}, &why) && why == xsflib::IntegerError::kNotNumber);

    // As in each check above, `why` starts from the other reason.
    why = xsflib::IntegerError::kOutOfRange;

    XSFLIB_CHECK(!xsflib::ParseInteger("-5", {.minus = false}, &why) && why == xsflib::IntegerError::kNotNumber);
}

void TestIntegerRules()
{
    // Base 16 takes the prefix or not. Base 10 takes none.
    const xsflib::IntegerRules kHex = {16};

    XSFLIB_CHECK(xsflib::ParseInteger("8000000", kHex) == 0x8000000 &&
                 xsflib::ParseInteger("0x8000000", kHex) == 0x8000000);
    XSFLIB_CHECK(!xsflib::ParseInteger("0x10", {10}) && xsflib::ParseInteger("10", {10}) == 10);

    // C's rules take white space, a plus sign and 64 bits, and hold larger numbers to 64 bits.
    const xsflib::IntegerRules kC10 = {10, true};
    const xsflib::IntegerRules kC16 = {16, true};

    XSFLIB_CHECK(xsflib::ParseInteger(" 5", kC10) == 5 && xsflib::ParseInteger("+5", kC10) == 5);
    XSFLIB_CHECK(xsflib::ParseInteger("5000000000", kC10) == 5000000000);
    XSFLIB_CHECK(xsflib::ParseInteger("99999999999999999999", kC10) == INT64_MAX);
    XSFLIB_CHECK(xsflib::ParseInteger("8000123", kC16) == 0x8000123 &&
                 xsflib::ParseInteger("0X8000123", kC16) == 0x8000123);
    XSFLIB_CHECK(!xsflib::ParseInteger("", kC10) && !xsflib::ParseInteger(" ", kC10) &&
                 !xsflib::ParseInteger("5 ", kC10));
    XSFLIB_CHECK(!xsflib::ParseInteger("0x", kC16) && !xsflib::ParseInteger("12g", kC16));
}

void TestParseAssignment()
{
    // An assignment "N=V" takes ParseInteger's numbers on either side of the first '='.
    const auto assignment = xsflib::ParseAssignment("3=-0x10");
    XSFLIB_CHECK(assignment && assignment->index == 3 && assignment->value == -16);

    XSFLIB_CHECK(!xsflib::ParseAssignment("3") && !xsflib::ParseAssignment("=5") && !xsflib::ParseAssignment("3="));
    XSFLIB_CHECK(!xsflib::ParseAssignment("3=4=5") && !xsflib::ParseAssignment(" 3=4") &&
                 !xsflib::ParseAssignment("a=4"));
    XSFLIB_CHECK(!xsflib::ParseAssignment("1=-1", {.minus = false}) && xsflib::ParseAssignment("1=-1"));
}

void TestParseRange()
{
    // A range "FIRST-LAST" takes ParseInteger's numbers on either side of the first '-'.
    const auto range = xsflib::ParseRange("3-0x10");
    XSFLIB_CHECK(range && range->first == 3 && range->last == 16);

    XSFLIB_CHECK(!xsflib::ParseRange("3") && !xsflib::ParseRange("-5") && !xsflib::ParseRange("3-"));
    const auto widest = xsflib::ParseRange("0-2147483647");
    XSFLIB_CHECK(widest && widest->last == 2147483647);
    XSFLIB_CHECK(!xsflib::ParseRange("0-2147483648") && !xsflib::ParseRange("4294967295-1"));
    XSFLIB_CHECK(!xsflib::ParseRange("3-4-5", {.minus = false}) && !xsflib::ParseRange(" 3-4") &&
                 !xsflib::ParseRange("a-4"));
}

void TestSplitList()
{
    // The items of a list lie between commas and white space. Separators may repeat, lead or trail.
    using Items = std::vector<std::string_view>;
    XSFLIB_CHECK((xsflib::SplitList("0=1, 17=-1") == Items{"0=1", "17=-1"}));
    XSFLIB_CHECK((xsflib::SplitList(" 8-14\n\r\t3,,4, ") == Items{"8-14", "3", "4"}));
    XSFLIB_CHECK((xsflib::SplitList("T:0=1") == Items{"T:0=1"}));
    XSFLIB_CHECK(xsflib::SplitList("").empty() && xsflib::SplitList(" ,\r\n").empty());
}

void TestReadDecimal()
{
    // Decimals: a comma counts as a point without C's rules. C's rules take white space, hex and infinity.
    const auto comma = xsflib::ReadDecimal("8000,5");
    XSFLIB_CHECK(comma && comma->value == 8000.5 && comma->length == 6);

    const xsflib::DecimalRules kC = {true};

    const auto c_comma = xsflib::ReadDecimal("8000,5", kC);
    XSFLIB_CHECK(c_comma && c_comma->value == 8000.0 && c_comma->length == 4);

    const auto spaced = xsflib::ReadDecimal(" 8000", kC);
    XSFLIB_CHECK(spaced && spaced->value == 8000.0 && spaced->length == 5 && !xsflib::ReadDecimal(" 8000"));

    const auto hex_float = xsflib::ReadDecimal("0x1F40", kC);
    XSFLIB_CHECK(hex_float && hex_float->value == 8000.0 && hex_float->length == 6);

    const auto infinity = xsflib::ReadDecimal("inf", kC);
    XSFLIB_CHECK(infinity && std::isinf(infinity->value) && infinity->length == 3 && !xsflib::ReadDecimal("inf"));

    XSFLIB_CHECK(!xsflib::ReadDecimal("", kC) && !xsflib::ReadDecimal("x", kC) && !xsflib::ReadDecimal(" ", kC));
}

void TestParsePlainDecimal()
{
    // Digits, then an optional '.' and more digits, with white space around them.
    XSFLIB_CHECK(xsflib::ParsePlainDecimal("1.3") == 1.3f);
    XSFLIB_CHECK(xsflib::ParsePlainDecimal(" 1.1625 ") == 1.1625f);
    XSFLIB_CHECK(xsflib::ParsePlainDecimal("\t2\r\n") == 2.0f);
    XSFLIB_CHECK(xsflib::ParsePlainDecimal("17") == 17.0f && xsflib::ParsePlainDecimal("0.01") == 0.01f);

    // A sign, a ',', an exponent, a '.' without digits on both sides, and text that isn't a number.
    for (const char* text : {"", " ", "abc", "-1", "+1", "1e3", "1,5", "1.", ".5", "1 2", "1..2", "inf", "0x1"})
    {
        xsflib::testing::Check(!xsflib::ParsePlainDecimal(text), std::string("'") + text + "' isn't read");
    }
}

} // namespace

int main()
{
    const auto tests = []
    {
        TestPaths();
        TestFileNameOf();
        TestEndsInExtension();
        TestFiles();
        TestHex();
        TestHexBytes();
        TestParseInteger();
        TestIntegerErrors();
        TestIntegerRules();
        TestParseAssignment();
        TestParseRange();
        TestSplitList();
        TestReadDecimal();
        TestParsePlainDecimal();
    };

    return xsflib::testing::RunTest("files", tests);
}
