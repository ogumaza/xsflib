// SPDX-License-Identifier: MIT

// Big- and little-endian loads and stores on byte buffers. They give the same values on any host. The appends add
// big- or little-endian values to the end of a byte vector. Holds tests whether bytes at a start address contain a
// range. Le16At and Le32At read code or data at the address that a console gives it. LoadBe16OrZero and LoadBe32OrZero
// read at an offset of a span, and give 0 past its end.

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace xsflib
{

inline uint16_t LoadBe16(const uint8_t* p)
{
    return static_cast<uint16_t>((p[0] << 8) | p[1]);
}

inline uint32_t LoadBe32(const uint8_t* p)
{
    return (static_cast<uint32_t>(p[0]) << 24) | (static_cast<uint32_t>(p[1]) << 16) |
           (static_cast<uint32_t>(p[2]) << 8) | static_cast<uint32_t>(p[3]);
}

inline uint64_t LoadBe64(const uint8_t* p)
{
    return (static_cast<uint64_t>(LoadBe32(p)) << 32) | LoadBe32(p + 4);
}

inline uint16_t LoadLe16(const uint8_t* p)
{
    return static_cast<uint16_t>(p[0] | (p[1] << 8));
}

inline uint32_t LoadLe32(const uint8_t* p)
{
    return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) | (static_cast<uint32_t>(p[2]) << 16) |
           (static_cast<uint32_t>(p[3]) << 24);
}

inline uint64_t LoadLe64(const uint8_t* p)
{
    return LoadLe32(p) | (static_cast<uint64_t>(LoadLe32(p + 4)) << 32);
}

// Whether `count` bytes whose first byte is at the address `start` contain all `size` bytes at `address`. A `size` of 1
// tests one address. The test can't wrap around, whatever the values.
constexpr bool Holds(std::size_t count, uint64_t start, uint64_t address, uint64_t size)
{
    return address >= start && address - start <= count && count - (address - start) >= size;
}

namespace detail
{

// Whether `count` bytes whose first byte is at the address `start` contain all `size` bytes at `address`, a multiple
// of `size`.
constexpr bool HoldsAligned(std::size_t count, uint32_t start, uint32_t address, uint32_t size)
{
    return address % size == 0 && Holds(count, start, address, size);
}

} // namespace detail

// The little-endian halfword at `address` of `bytes`, whose first byte is at the address `start`. Nothing for an
// address that isn't a multiple of 2, or whose halfword isn't all in `bytes`.
inline std::optional<uint16_t> Le16At(std::span<const uint8_t> bytes, uint32_t start, uint32_t address)
{
    if (!detail::HoldsAligned(bytes.size(), start, address, 2))
    {
        return std::nullopt;
    }

    return LoadLe16(&bytes[address - start]);
}

// The little-endian word at `address` of `bytes`, whose first byte is at the address `start`. Nothing for an address
// that isn't a multiple of 4, or whose word isn't all in `bytes`.
inline std::optional<uint32_t> Le32At(std::span<const uint8_t> bytes, uint32_t start, uint32_t address)
{
    if (!detail::HoldsAligned(bytes.size(), start, address, 4))
    {
        return std::nullopt;
    }

    return LoadLe32(&bytes[address - start]);
}

// The big-endian halfword at `offset` of `bytes`, at any alignment. 0 where the halfword isn't all in `bytes`.
inline uint16_t LoadBe16OrZero(std::span<const uint8_t> bytes, std::size_t offset)
{
    return Holds(bytes.size(), 0, offset, 2) ? LoadBe16(bytes.data() + offset) : uint16_t{0};
}

// The big-endian word at `offset` of `bytes`, at any alignment. 0 where the word isn't all in `bytes`.
inline uint32_t LoadBe32OrZero(std::span<const uint8_t> bytes, std::size_t offset)
{
    return Holds(bytes.size(), 0, offset, 4) ? LoadBe32(bytes.data() + offset) : 0;
}

inline void StoreBe16(uint8_t* p, uint16_t value)
{
    p[0] = static_cast<uint8_t>(value >> 8);
    p[1] = static_cast<uint8_t>(value);
}

inline void StoreBe32(uint8_t* p, uint32_t value)
{
    p[0] = static_cast<uint8_t>(value >> 24);
    p[1] = static_cast<uint8_t>(value >> 16);
    p[2] = static_cast<uint8_t>(value >> 8);
    p[3] = static_cast<uint8_t>(value);
}

inline void StoreBe64(uint8_t* p, uint64_t value)
{
    StoreBe32(p, static_cast<uint32_t>(value >> 32));
    StoreBe32(p + 4, static_cast<uint32_t>(value));
}

inline void StoreLe16(uint8_t* p, uint16_t value)
{
    p[0] = static_cast<uint8_t>(value);
    p[1] = static_cast<uint8_t>(value >> 8);
}

inline void StoreLe32(uint8_t* p, uint32_t value)
{
    p[0] = static_cast<uint8_t>(value);
    p[1] = static_cast<uint8_t>(value >> 8);
    p[2] = static_cast<uint8_t>(value >> 16);
    p[3] = static_cast<uint8_t>(value >> 24);
}

inline void StoreLe64(uint8_t* p, uint64_t value)
{
    StoreLe32(p, static_cast<uint32_t>(value));
    StoreLe32(p + 4, static_cast<uint32_t>(value >> 32));
}

inline void AppendBe16(std::vector<uint8_t>& out, uint16_t value)
{
    out.push_back(static_cast<uint8_t>(value >> 8));
    out.push_back(static_cast<uint8_t>(value));
}

inline void AppendBe32(std::vector<uint8_t>& out, uint32_t value)
{
    AppendBe16(out, static_cast<uint16_t>(value >> 16));
    AppendBe16(out, static_cast<uint16_t>(value));
}

inline void AppendLe16(std::vector<uint8_t>& out, uint16_t value)
{
    out.push_back(static_cast<uint8_t>(value));
    out.push_back(static_cast<uint8_t>(value >> 8));
}

inline void AppendLe32(std::vector<uint8_t>& out, uint32_t value)
{
    AppendLe16(out, static_cast<uint16_t>(value));
    AppendLe16(out, static_cast<uint16_t>(value >> 16));
}

constexpr uint16_t ByteSwap16(uint16_t value)
{
    return static_cast<uint16_t>(value >> 8 | value << 8);
}

constexpr uint32_t ByteSwap32(uint32_t value)
{
    return value >> 24 | (value >> 8 & 0xff00) | (value << 8 & 0xff0000) | value << 24;
}

} // namespace xsflib
