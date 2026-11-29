// SPDX-License-Identifier: MIT

// Tests of the ASCII case changes (ascii.h): each ASCII letter changes, and every other byte stays.

#include "xsflib/ascii.h"

#include <string>

#include "xsflib/testing/check.h"

namespace
{

void TestLower()
{
    XSFLIB_CHECK(xsflib::AsciiLower('A') == 'a' && xsflib::AsciiLower('Z') == 'z' && xsflib::AsciiLower('a') == 'a');
    XSFLIB_CHECK(xsflib::AsciiLower('@') == '@' && xsflib::AsciiLower('[') == '[');
    XSFLIB_CHECK(xsflib::AsciiLower(std::string("Sound_All.SDAT")) == "sound_all.sdat");
}

void TestUpper()
{
    XSFLIB_CHECK(xsflib::AsciiUpper('a') == 'A' && xsflib::AsciiUpper('z') == 'Z' && xsflib::AsciiUpper('A') == 'A');
    XSFLIB_CHECK(xsflib::AsciiUpper('`') == '`' && xsflib::AsciiUpper('{') == '{');
    XSFLIB_CHECK(xsflib::AsciiUpper(std::string("Main_Titles 2.smb")) == "MAIN_TITLES 2.SMB");

    // A byte outside ASCII, such as a part of a UTF-8 character, stays.
    XSFLIB_CHECK(xsflib::AsciiUpper(std::string("Pok\xC3\xA9mon")) == "POK\xC3\xA9MON");
}

} // namespace

int main()
{
    const auto tests = []
    {
        TestLower();
        TestUpper();
    };

    return xsflib::testing::RunTest("ascii", tests);
}
