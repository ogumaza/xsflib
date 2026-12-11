// SPDX-License-Identifier: MIT

// Tests of the byte ranges (byte_ranges.h), on ranges built here: the merges of AddRange and AddRanges, the blocks of
// AddBlocks and WidenedToBlocks, the reads that Reaches and Covers find, and the copies of KeptBytes.

#include "xsflib/byte_ranges.h"

#include <cstdint>
#include <stdexcept>
#include <vector>

#include "xsflib/testing/check.h"

using xsflib::AddBlocks;
using xsflib::AddFileRead;
using xsflib::AddRange;
using xsflib::AddRanges;
using xsflib::ByteRanges;
using xsflib::Covers;
using xsflib::FileBlocks;
using xsflib::Reaches;
using xsflib::WidenedToBlocks;

namespace
{

// A file that starts 0x80 bytes into page 2 of a medium of 0x200-byte pages, and ends 0x40 bytes into page 7.
constexpr FileBlocks kPages = {.block = 0x200, .origin = 0x480, .size = 0x9C0};

// Ranges merge with the ranges that they overlap or touch, and stay in order.
void TestAddRange()
{
    ByteRanges ranges;

    AddRange(ranges, 0x400, 0x600);
    AddRange(ranges, 0x100, 0x200);
    AddRange(ranges, 0x800, 0x900);
    AddRange(ranges, 0x300, 0x300);

    XSFLIB_CHECK((ranges == ByteRanges{{0x100, 0x200}, {0x400, 0x600}, {0x800, 0x900}})); // no empty range
    AddRange(ranges, 0x200, 0x280);
    XSFLIB_CHECK((ranges == ByteRanges{{0x100, 0x280}, {0x400, 0x600}, {0x800, 0x900}})); // touches the end of one
    AddRange(ranges, 0x500, 0x800);
    XSFLIB_CHECK((ranges == ByteRanges{{0x100, 0x280}, {0x400, 0x900}})); // joins two
    AddRange(ranges, 0x3F0, 0x400);
    XSFLIB_CHECK((ranges == ByteRanges{{0x100, 0x280}, {0x3F0, 0x900}})); // touches the start of one
    AddRange(ranges, 0, 0x1000);
    XSFLIB_CHECK((ranges == ByteRanges{{0, 0x1000}})); // over all
}

// A range at the top of 32 bits keeps its end.
void TestAddRangeAtTop()
{
    ByteRanges ranges;

    AddRange(ranges, 0xFFFFFF00, 0xFFFFFFFF);
    AddRange(ranges, 0, 0x10);

    XSFLIB_CHECK((ranges == ByteRanges{{0, 0x10}, {0xFFFFFF00, 0xFFFFFFFF}}));
}

// AddRanges merges two lists, and the second may be in any order.
void TestAddRanges()
{
    ByteRanges ranges = {{0, 0x200}, {0x800, 0xA00}};
    const ByteRanges more = {{0xA00, 0xB00}, {0x200, 0x400}, {0x1000, 0x1100}};

    AddRanges(ranges, more);

    XSFLIB_CHECK((ranges == ByteRanges{{0, 0x400}, {0x800, 0xB00}, {0x1000, 0x1100}}));
}

// A read of a medium adds the part of it that falls in the file, as an offset of the file.
void TestAddFileRead()
{
    ByteRanges ranges;

    AddFileRead(ranges, 0x500, 0x20, 0x480, 0x9C0);  // inside
    AddFileRead(ranges, 0x400, 0x100, 0x480, 0x9C0); // over the file's start
    AddFileRead(ranges, 0xE00, 0x100, 0x480, 0x9C0); // over the file's end
    AddFileRead(ranges, 0xE40, 0x10, 0x480, 0x9C0);  // after the file
    AddFileRead(ranges, 0x470, 0x10, 0x480, 0x9C0);  // before the file, up to its start
    AddFileRead(ranges, 0x600, 0, 0x480, 0x9C0);     // no bytes

    XSFLIB_CHECK((ranges == ByteRanges{{0, 0xA0}, {0x980, 0x9C0}}));
}

// A read and a file at the top of 32 bits: the sums pass 32 bits and don't wrap.
void TestAddFileReadAtTop()
{
    ByteRanges ranges;

    AddFileRead(ranges, 0xFFFFFFF0, 0x100, 0xFFFFFF00, 0xFF);
    AddFileRead(ranges, 0xFFFFFF00, 0x200, 0x10, 0x20);

    XSFLIB_CHECK((ranges == ByteRanges{{0xF0, 0xFF}}));
}

// The blocks that a file's bytes reach are the medium's blocks, cut to the file.
void TestAddBlocks()
{
    ByteRanges ranges;

    AddBlocks(ranges, 0x200, 0x210, kPages);
    XSFLIB_CHECK((ranges == ByteRanges{{0x180, 0x380}})); // the medium's page 3, not the file's page 1
    AddBlocks(ranges, 0x10, 0x20, kPages);
    XSFLIB_CHECK((ranges == ByteRanges{{0, 0x380}})); // page 2 from the file's start, merged with page 3
    AddBlocks(ranges, 0x980, 0x9B0, kPages);
    XSFLIB_CHECK((ranges == ByteRanges{{0, 0x380}, {0x980, 0x9C0}})); // page 7 up to the file's end
}

// Bytes past the file's last block, or no bytes, add nothing. Bytes past the file's end in its last block add the end
// of the file: the block contains it.
void TestAddBlocksOutsideTheFile()
{
    ByteRanges ranges;
    ByteRanges last_block;

    AddBlocks(ranges, 0xC00, 0xC10, kPages);
    AddBlocks(ranges, 0x100, 0x100, kPages);
    AddBlocks(last_block, 0x9C0, 0x9D0, kPages);

    XSFLIB_CHECK(ranges.empty());
    XSFLIB_CHECK((last_block == ByteRanges{{0x980, 0x9C0}}));
}

// A file near the top of 32 bits: the sums of the blocks pass 32 bits and the ranges don't wrap.
void TestAddBlocksAtTop()
{
    constexpr FileBlocks kSectors = {.block = 0x800, .origin = 0xFFFFF000, .size = 0xF00};
    ByteRanges ranges;

    AddBlocks(ranges, 0xE00, 0xE10, kSectors);

    XSFLIB_CHECK((ranges == ByteRanges{{0x800, 0xF00}}));
}

void TestBlockOfNoBytes()
{
    ByteRanges ranges;

    const bool threw = xsflib::testing::Throws<std::invalid_argument>([&] { AddBlocks(ranges, 0, 1, {.block = 0}); });

    XSFLIB_CHECK(threw);
}

// WidenedToBlocks widens each range and merges the blocks that two ranges share.
void TestWidenedToBlocks()
{
    const ByteRanges ranges = {{0x10, 0x20}, {0x200, 0x210}, {0x980, 0x9B0}};

    const ByteRanges widened = WidenedToBlocks(ranges, kPages);

    XSFLIB_CHECK((widened == ByteRanges{{0, 0x380}, {0x980, 0x9C0}}));
}

// A read reaches a range when it shares a byte with it, in a list in any order.
void TestReaches()
{
    const ByteRanges ranges = {{0x800, 0x900}, {0x100, 0x200}};

    XSFLIB_CHECK(Reaches(ranges, 0x1FF, 1) && Reaches(ranges, 0xF0, 0x20) && Reaches(ranges, 0x8F0, 0x100));
    XSFLIB_CHECK(!Reaches(ranges, 0x200, 0x600) && !Reaches(ranges, 0xF0, 0x10) && !Reaches(ranges, 0x900, 4));
    XSFLIB_CHECK(Reaches(ByteRanges{{0xFFFFFF00, 0xFFFFFFFF}}, 0xFFFFFFF0, 0x20)); // the read's end passes 32 bits
    XSFLIB_CHECK(!Reaches({}, 0, 0x1000));
}

// A read is inside the ranges when one range contains every byte of it.
void TestCovers()
{
    const ByteRanges ranges = {{0x100, 0x200}, {0x400, 0x600}};

    XSFLIB_CHECK(Covers(ranges, 0x100, 0x100) && Covers(ranges, 0x480, 0x20) && Covers(ranges, 0x5FF, 1));
    XSFLIB_CHECK(!Covers(ranges, 0xFF, 2) && !Covers(ranges, 0x1F0, 0x20) && !Covers(ranges, 0x200, 1));
    XSFLIB_CHECK(!Covers(ranges, 0x180, 0x300)); // over the gap between two ranges
    XSFLIB_CHECK(!Covers(ranges, 0x0, 0x10) && !Covers(ranges, 0x600, 0x10));
    XSFLIB_CHECK(!Covers(ranges, 0x500, 0xFFFFFFFF));           // the end of the read passes 32 bits without wrapping
    XSFLIB_CHECK(Covers(ranges, 0x300, 0) && Covers({}, 0, 0)); // a read of no bytes
    XSFLIB_CHECK(!Covers({}, 0, 1));
}

// KeptBytes keeps the bytes inside the ranges, in any order, and zeros the rest. A range past the end is cut to it.
void TestKeptBytes()
{
    const std::vector<uint8_t> data = {1, 2, 3, 4, 5, 6, 7, 8};
    const ByteRanges ranges = {{6, 12}, {1, 3}, {2, 4}};

    const std::vector<uint8_t> kept = xsflib::KeptBytes(data, ranges);

    XSFLIB_CHECK((kept == std::vector<uint8_t>{0, 2, 3, 4, 0, 0, 7, 8}));
    XSFLIB_CHECK((xsflib::KeptBytes(data, {}) == std::vector<uint8_t>(8, 0)));
    XSFLIB_CHECK(xsflib::KeptBytes({}, ranges).empty());
}

} // namespace

int main()
{
    const auto tests = []
    {
        TestAddRange();
        TestAddRangeAtTop();
        TestAddRanges();
        TestAddFileRead();
        TestAddFileReadAtTop();
        TestAddBlocks();
        TestAddBlocksOutsideTheFile();
        TestAddBlocksAtTop();
        TestBlockOfNoBytes();
        TestWidenedToBlocks();
        TestReaches();
        TestCovers();
        TestKeptBytes();
    };

    return xsflib::testing::RunTest("byte ranges", tests);
}
