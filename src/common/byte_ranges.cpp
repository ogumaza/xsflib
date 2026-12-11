// SPDX-License-Identifier: MIT

// Ranges of bytes (see byte_ranges.h). They have a file of their own. A program that uses none then links none of this
// code.

#include "xsflib/byte_ranges.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <span>
#include <stdexcept>

namespace xsflib
{

void AddRange(ByteRanges& ranges, uint32_t first, uint32_t end)
{
    if (first >= end)
    {
        return;
    }

    // The ranges that end before `first` stay, and so do the ranges that start after `end`. The rest merge.
    const auto before = [first](const ByteRange& range)
    {
        return range.second < first;
    };
    const auto low = std::ranges::find_if_not(ranges, before);
    auto high = low;
    while (high != ranges.end() && high->first <= end)
    {
        first = std::min(first, high->first);
        end = std::max(end, high->second);
        ++high;
    }

    const auto at = ranges.erase(low, high);
    ranges.insert(at, {first, end});
}

void AddRanges(ByteRanges& ranges, std::span<const ByteRange> more)
{
    for (const auto& [first, end] : more)
    {
        AddRange(ranges, first, end);
    }
}

void AddFileRead(ByteRanges& ranges, uint32_t offset, uint32_t bytes, uint32_t origin, uint32_t size)
{
    // The sums can pass 32 bits.
    const uint64_t first = std::max<uint64_t>(offset, origin);
    const uint64_t end = std::min(uint64_t{offset} + bytes, uint64_t{origin} + size);
    if (first < end)
    {
        AddRange(ranges, static_cast<uint32_t>(first - origin), static_cast<uint32_t>(end - origin));
    }
}

void AddBlocks(ByteRanges& ranges, uint32_t first, uint32_t end, const FileBlocks& blocks)
{
    if (blocks.block == 0)
    {
        throw std::invalid_argument("a block of 0 bytes");
    }

    if (first >= end)
    {
        return;
    }

    // The blocks are offsets of the medium. The sums can pass 32 bits.
    const uint64_t block = blocks.block;
    const uint64_t file_end = uint64_t{blocks.origin} + blocks.size;
    const uint64_t low = (blocks.origin + uint64_t{first}) / block * block;
    const uint64_t high = (blocks.origin + uint64_t{end} + block - 1) / block * block;
    AddRange(ranges, static_cast<uint32_t>(std::max<uint64_t>(low, blocks.origin) - blocks.origin),
             static_cast<uint32_t>(std::min(high, file_end) - blocks.origin));
}

ByteRanges WidenedToBlocks(std::span<const ByteRange> ranges, const FileBlocks& blocks)
{
    ByteRanges widened;
    for (const auto& [first, end] : ranges)
    {
        AddBlocks(widened, first, end, blocks);
    }

    return widened;
}

bool Reaches(std::span<const ByteRange> ranges, uint32_t offset, uint32_t bytes)
{
    return std::ranges::any_of(ranges, [&](const ByteRange& range)
                               { return range.first < uint64_t{offset} + bytes && offset < range.second; });
}

bool Covers(std::span<const ByteRange> ranges, uint32_t offset, uint32_t bytes)
{
    if (bytes == 0)
    {
        return true;
    }

    // The last range that starts at or before `offset` is the only one that can contain the read: the ranges are apart.
    const auto after = std::ranges::upper_bound(ranges, offset, {}, &ByteRange::first);
    if (after == ranges.begin())
    {
        return false;
    }

    const ByteRange& range = *std::prev(after);

    return offset < range.second && uint64_t{offset} + bytes <= range.second;
}

std::vector<uint8_t> KeptBytes(std::span<const uint8_t> data, std::span<const ByteRange> ranges)
{
    std::vector<uint8_t> kept(data.size(), 0);
    for (const auto& [first, end] : ranges)
    {
        const std::size_t last = std::min<std::size_t>(end, data.size());
        if (first < last)
        {
            std::copy(data.begin() + first, data.begin() + static_cast<std::ptrdiff_t>(last), kept.begin() + first);
        }
    }

    return kept;
}

} // namespace xsflib
