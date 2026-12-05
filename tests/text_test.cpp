// SPDX-License-Identifier: MIT

// Checks Plural and Counted in text.h: the word for a count of 1, for 0 and for more, and the count before its noun.

#include "xsflib/text.h"

#include <cstddef>
#include <cstdint>

#include "xsflib/testing/check.h"

namespace
{

using xsflib::Counted;
using xsflib::Plural;
using xsflib::testing::Check;

void TestPlural()
{
    Check(Plural(1, "it", "them") == "it", "a count of 1 takes the singular");
    Check(Plural(0, "it", "them") == "them", "a count of 0 takes the plural");
    Check(Plural(std::size_t{2}, "it", "them") == "them", "a count of 2 takes the plural");
    Check(Plural(-1, "it", "them") == "them", "a count of -1 takes the plural");
}

void TestCounted()
{
    Check(Counted(1, "bank", "banks") == "1 bank", "one bank");
    Check(Counted(std::size_t{0}, "bank", "banks") == "0 banks", "no banks");
    Check(Counted(uint8_t{40}, "bank", "banks") == "40 banks", "a byte counts as a number, not a character");
    Check(Counted(2, "wave that loops", "waves that loop") == "2 waves that loop", "a noun with its words after it");
}

} // namespace

int main()
{
    TestPlural();
    TestCounted();

    return xsflib::testing::Summary("text");
}
