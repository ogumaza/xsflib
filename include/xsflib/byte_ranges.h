// SPDX-License-Identifier: MIT

// Ranges of bytes, such as the parts of a file that a program reads or the parts that a set keeps. A range is
// half-open: [first, end). A ByteRanges that AddRange builds keeps its ranges in order, apart and not empty: a range
// merges with each range that it overlaps or touches. AddFileRead adds the part of a read of a medium that falls in a
// file. AddBlocks widens a range to the whole blocks of a medium, such as the pages of a card or the sectors of a disc.
// Reaches tests whether a read touches any range, and Covers whether a read is wholly inside the ranges. KeptBytes
// copies a file with zeros outside the ranges, the form in which a set keeps part of a file.

#pragma once

#include <cstdint>
#include <span>
#include <utility>
#include <vector>

namespace xsflib
{

// The bytes [first, second) of a file or a medium.
using ByteRange = std::pair<uint32_t, uint32_t>;

// Byte ranges in order, apart and not empty, as AddRange keeps them.
using ByteRanges = std::vector<ByteRange>;

// Adds [first, end) to `ranges`, merged with each range that it overlaps or touches. An empty range adds nothing.
void AddRange(ByteRanges& ranges, uint32_t first, uint32_t end);

// Adds each of `more` to `ranges` (AddRange). `more` may be in any order.
void AddRanges(ByteRanges& ranges, std::span<const ByteRange> more);

// Adds to `ranges`, ranges of a file that starts at `origin` in a medium and contains `size` bytes, the bytes of the
// file that a read of `bytes` bytes at `offset` in the medium reaches. A read that misses the file adds nothing.
void AddFileRead(ByteRanges& ranges, uint32_t offset, uint32_t bytes, uint32_t origin, uint32_t size);

// The blocks of a medium as they fall on a file in it: the medium reads `block` bytes at a time, from offsets of the
// medium that are multiples of `block`. The file starts at `origin` in the medium and contains `size` bytes.
struct FileBlocks
{
    uint32_t block = 1;
    uint32_t origin = 0;
    uint32_t size = 0;
};

// Adds to `ranges`, ranges of the file, the bytes [first, end) of the file widened to the whole blocks of the medium
// that they reach, cut to the file. An empty range adds nothing. Throws std::invalid_argument for a block of 0 bytes.
void AddBlocks(ByteRanges& ranges, uint32_t first, uint32_t end, const FileBlocks& blocks);

// `ranges`, ranges of the file, each widened to whole blocks (AddBlocks).
ByteRanges WidenedToBlocks(std::span<const ByteRange> ranges, const FileBlocks& blocks);

// Whether a read of `bytes` bytes at `offset` reaches one of `ranges`. `ranges` may be in any order and may overlap.
bool Reaches(std::span<const ByteRange> ranges, uint32_t offset, uint32_t bytes);

// Whether every byte of a read of `bytes` bytes at `offset` is inside `ranges`. `ranges` are in AddRange's form. A read
// of no bytes is inside.
bool Covers(std::span<const ByteRange> ranges, uint32_t offset, uint32_t bytes);

// A copy of `data` of the same size, with the bytes inside `ranges` and zeros outside them. The part of a range past
// the end of `data` adds nothing. `ranges` may be in any order and may overlap.
std::vector<uint8_t> KeptBytes(std::span<const uint8_t> data, std::span<const ByteRange> ranges);

} // namespace xsflib
