// SPDX-License-Identifier: MIT

// Tests of MsbBitReader (bits.h), on bytes and 16-bit words built here: the order of the bits, the counts left, and
// what a read past the end does with and without an end handler.

#include "xsflib/bits.h"

#include <array>
#include <cstdint>
#include <stdexcept>

#include "xsflib/testing/check.h"

using xsflib::MsbBitReader;
using xsflib::testing::ErrorOf;

namespace
{

constexpr std::array<uint8_t, 2> kBytes = {0xA5, 0x3C};
constexpr std::array<uint16_t, 2> kWords = {0x8001, 0x7FFE};

[[noreturn]] void ThrowAtEnd()
{
    throw std::runtime_error("past the end");
}

void TestBytes()
{
    MsbBitReader<uint8_t> bits(kBytes);

    const uint32_t first = bits.Bit();
    const uint32_t second = bits.Bit();
    const uint32_t across = bits.Bits(10);
    const uint32_t none = bits.Bits(0);

    XSFLIB_CHECK(first == 1 && second == 0);
    XSFLIB_CHECK(across == 0x253); // the last 6 bits of 0xA5, then the top 4 bits of 0x3C
    XSFLIB_CHECK(none == 0);
    XSFLIB_CHECK(bits.UnitsLeft() == 0 && bits.BitsLeft() == 4 && !bits.PastEnd());
}

void TestWords()
{
    MsbBitReader<uint16_t> bits(kWords);

    const uint32_t top = bits.Bit();
    const uint32_t rest = bits.Bits(15);
    const uint32_t second = bits.Bits(16);

    XSFLIB_CHECK(top == 1 && rest == 1 && second == 0x7FFE);
    XSFLIB_CHECK(bits.BitsLeft() == 0 && !bits.PastEnd());
}

void TestThirtyTwoBits()
{
    constexpr std::array<uint8_t, 4> kFour = {0xDE, 0xAD, 0xBE, 0xEF};
    MsbBitReader<uint8_t> bits(kFour);

    const uint32_t value = bits.Bits(32);

    XSFLIB_CHECK(value == 0xDEADBEEF);
}

// Without a handler, the bits past the end read as 0, PastEnd() turns true when the first unit past the end is
// needed, and BitsLeft() counts below 0.
void TestZerosPastEnd()
{
    MsbBitReader<uint8_t> bits(std::span<const uint8_t>(kBytes).first(1));

    const uint32_t all = bits.Bits(8);
    const bool past_before = bits.PastEnd();
    const uint32_t past = bits.Bits(12);

    XSFLIB_CHECK(all == 0xA5 && !past_before);
    XSFLIB_CHECK(past == 0 && bits.PastEnd());
    XSFLIB_CHECK(bits.UnitsLeft() == 0 && bits.BitsLeft() == -12);
}

void TestWordsPastEnd()
{
    MsbBitReader<uint16_t> bits(std::span<const uint16_t>(kWords).first(1));

    const uint32_t value = bits.Bits(20);

    XSFLIB_CHECK(value == 0x80010 && bits.PastEnd() && bits.BitsLeft() == -4);
}

// The handler runs when a read needs a unit past the end, and its exception leaves the read.
void TestHandler()
{
    MsbBitReader<uint8_t> bits(kBytes, ThrowAtEnd);

    const uint32_t all = bits.Bits(16);

    XSFLIB_CHECK(all == 0xA53C && bits.UnitsLeft() == 0);
    XSFLIB_CHECK(ErrorOf<std::runtime_error>([&] { bits.Bit(); }) == "past the end");
}

void TestEmpty()
{
    MsbBitReader<uint8_t> bits(std::span<const uint8_t>{});

    XSFLIB_CHECK(bits.UnitsLeft() == 0 && bits.BitsLeft() == 0 && !bits.PastEnd());
    XSFLIB_CHECK(bits.Bit() == 0 && bits.PastEnd());
}

} // namespace

int main()
{
    const auto tests = []
    {
        TestBytes();
        TestWords();
        TestThirtyTwoBits();
        TestZerosPastEnd();
        TestWordsPastEnd();
        TestHandler();
        TestEmpty();
    };

    return xsflib::testing::RunTest("bits", tests);
}
