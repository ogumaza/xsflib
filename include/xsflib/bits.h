// SPDX-License-Identifier: MIT

// A reader of bits from the top of each unit down. A unit is a byte, or a 16-bit word that the caller has already
// loaded in the byte order of its format.

#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <type_traits>

namespace xsflib
{

// Reads the bits of a span of units, a unit at a time, from the top bit of each unit down. `Unit` is uint8_t or
// uint16_t.
//
// A read that needs a unit past the end calls the end handler, if there is one. The handler may throw. If it returns,
// or there is none, the unit reads as 0 and PastEnd() turns true. Every later read gives 0 bits too.
template <typename Unit>
class MsbBitReader
{
public:
    // What a read past the end calls before it reads the unit as 0.
    using EndHandler = void (*)();

    explicit MsbBitReader(std::span<const Unit> units, EndHandler on_end = nullptr) : units_(units), on_end_(on_end)
    {
    }

    uint32_t Bit()
    {
        if (bits_ == 0)
        {
            NextUnit();
        }

        --bits_;
        return static_cast<uint32_t>(unit_ >> bits_) & 1u;
    }

    // Reads `count` bits, from 0 to 32. The first bit read is the top bit of the result.
    uint32_t Bits(int count)
    {
        uint32_t value = 0;
        for (int i = 0; i < count; ++i)
        {
            value = value << 1 | Bit();
        }

        return value;
    }

    // True once a read has needed a unit past the end.
    bool PastEnd() const
    {
        return past_end_;
    }

    // The units after the last unit read: 0 once a read has passed the end.
    std::size_t UnitsLeft() const
    {
        return next_ < units_.size() ? units_.size() - next_ : 0;
    }

    // The bits not read yet. Once reads have passed the end, it's less than 0 by the bits read past it.
    std::ptrdiff_t BitsLeft() const
    {
        const std::ptrdiff_t units = static_cast<std::ptrdiff_t>(units_.size()) - static_cast<std::ptrdiff_t>(next_);
        return units * kUnitBits + bits_;
    }

private:
    static_assert(std::is_same_v<Unit, uint8_t> || std::is_same_v<Unit, uint16_t>, "Unit is uint8_t or uint16_t");

    static constexpr int kUnitBits = 8 * static_cast<int>(sizeof(Unit));

    void NextUnit()
    {
        if (next_ < units_.size())
        {
            unit_ = units_[next_];
        }
        else
        {
            if (on_end_ != nullptr)
            {
                on_end_();
            }

            unit_ = 0;
            past_end_ = true;
        }

        ++next_;
        bits_ = kUnitBits;
    }

    std::span<const Unit> units_;
    EndHandler on_end_;
    std::size_t next_ = 0; // the index of the next unit to read
    Unit unit_ = 0;
    int bits_ = 0; // the bits of unit_ not read yet
    bool past_end_ = false;
};

} // namespace xsflib
