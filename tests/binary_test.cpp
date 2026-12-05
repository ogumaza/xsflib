// SPDX-License-Identifier: MIT

// Tests of the byte loads, stores and appends and of Reader, on bytes built here.

#include "xsflib/binary.h"

#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <string>
#include <vector>

#include "xsflib/bytes.h"
#include "xsflib/testing/check.h"

using namespace xsflib;
using xsflib::testing::Check;
using xsflib::testing::ErrorOf;

namespace
{

void TestLoadsAndStores()
{
    uint8_t b[8] = {};

    StoreBe16(b, 0x1234);

    XSFLIB_CHECK(b[0] == 0x12 && b[1] == 0x34);
    XSFLIB_CHECK(LoadBe16(b) == 0x1234);

    StoreLe16(b, 0x1234);

    XSFLIB_CHECK(b[0] == 0x34 && b[1] == 0x12);
    XSFLIB_CHECK(LoadLe16(b) == 0x1234);

    StoreBe32(b, 0x89abcdef);

    XSFLIB_CHECK(b[0] == 0x89 && b[3] == 0xef);
    XSFLIB_CHECK(LoadBe32(b) == 0x89abcdef);

    StoreLe32(b, 0x89abcdef);

    XSFLIB_CHECK(b[0] == 0xef && b[3] == 0x89);
    XSFLIB_CHECK(LoadLe32(b) == 0x89abcdef);

    StoreBe64(b, 0x0123456789abcdefULL);

    XSFLIB_CHECK(b[0] == 0x01 && b[7] == 0xef);
    XSFLIB_CHECK(LoadBe64(b) == 0x0123456789abcdefULL);

    StoreLe64(b, 0x0123456789abcdefULL);

    XSFLIB_CHECK(b[0] == 0xef && b[7] == 0x01);
    XSFLIB_CHECK(LoadLe64(b) == 0x0123456789abcdefULL);

    XSFLIB_CHECK(ByteSwap16(0x1234) == 0x3412);
    XSFLIB_CHECK(ByteSwap32(0x12345678) == 0x78563412);
}

// Holds tests whether bytes at a start address contain a range: none before the start, none past the end, and none
// where a range larger than the bytes, or an address near the top, would wrap around in a sum.
void TestRangeAtAnAddress()
{
    constexpr uint64_t kStart = 0x03000000;
    constexpr std::size_t kCount = 0x8000;

    XSFLIB_CHECK(Holds(kCount, kStart, kStart, 1));
    XSFLIB_CHECK(Holds(kCount, kStart, kStart, kCount));
    XSFLIB_CHECK(Holds(kCount, kStart, kStart + kCount - 1, 1));
    XSFLIB_CHECK(Holds(kCount, kStart, kStart + kCount - 4, 4));
    XSFLIB_CHECK(Holds(kCount, kStart, kStart + kCount, 0));
    XSFLIB_CHECK(!Holds(kCount, kStart, kStart + kCount, 1));
    XSFLIB_CHECK(!Holds(kCount, kStart, kStart + kCount - 3, 4));
    XSFLIB_CHECK(!Holds(kCount, kStart, kStart - 1, 1));
    XSFLIB_CHECK(!Holds(kCount, kStart, kStart, kCount + 1));
    XSFLIB_CHECK(!Holds(kCount, kStart, 0x08000000, 0x10000));
    XSFLIB_CHECK(!Holds(kCount, kStart, std::numeric_limits<uint64_t>::max(), 2));
    XSFLIB_CHECK(!Holds(0, 0, 0, 1));
}

// Le16At and Le32At read at an address of bytes that start at another address. A read gives nothing at an address that
// isn't a multiple of the value's size, before the bytes, or where the value runs past their end.
void TestReadsAtAnAddress()
{
    const std::vector<uint8_t> bytes = {0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77, 0x88, 0x99};
    constexpr uint32_t kStart = 0x02000000;

    XSFLIB_CHECK(Le32At(bytes, kStart, kStart) == 0x44332211u);
    XSFLIB_CHECK(Le32At(bytes, kStart, kStart + 4) == 0x88776655u);
    XSFLIB_CHECK(!Le32At(bytes, kStart, kStart + 2));
    XSFLIB_CHECK(!Le32At(bytes, kStart, kStart - 4));
    XSFLIB_CHECK(!Le32At(bytes, kStart, kStart + 8));
    XSFLIB_CHECK(!Le32At(std::span<const uint8_t>(bytes).first(3), kStart, kStart));

    XSFLIB_CHECK(Le16At(bytes, kStart, kStart + 2) == 0x4433);
    XSFLIB_CHECK(Le16At(bytes, kStart, kStart + 6) == 0x8877);
    XSFLIB_CHECK(!Le16At(bytes, kStart, kStart + 1));
    XSFLIB_CHECK(!Le16At(bytes, kStart, kStart - 2));
    XSFLIB_CHECK(!Le16At(bytes, kStart, kStart + 8));
    XSFLIB_CHECK(!Le16At(std::span<const uint8_t>(bytes).first(1), kStart, kStart));
    XSFLIB_CHECK(!Le16At({}, 0, 0));
}

// LoadBe16OrZero and LoadBe32OrZero read at any offset, and give 0 where the value runs past the end of the bytes.
void TestBigEndianReadsAtAnOffset()
{
    const std::vector<uint8_t> bytes = {0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77, 0x88, 0x99};
    constexpr std::size_t kFar = std::numeric_limits<std::size_t>::max();

    XSFLIB_CHECK(LoadBe32OrZero(bytes, 0) == 0x11223344u);
    XSFLIB_CHECK(LoadBe32OrZero(bytes, 3) == 0x44556677u);
    XSFLIB_CHECK(LoadBe32OrZero(bytes, 5) == 0x66778899u);
    XSFLIB_CHECK(LoadBe32OrZero(bytes, 6) == 0);
    XSFLIB_CHECK(LoadBe32OrZero(bytes, 9) == 0);
    XSFLIB_CHECK(LoadBe32OrZero(bytes, kFar) == 0);
    XSFLIB_CHECK(LoadBe32OrZero(std::span<const uint8_t>(bytes).first(3), 0) == 0);

    XSFLIB_CHECK(LoadBe16OrZero(bytes, 0) == 0x1122);
    XSFLIB_CHECK(LoadBe16OrZero(bytes, 3) == 0x4455);
    XSFLIB_CHECK(LoadBe16OrZero(bytes, 7) == 0x8899);
    XSFLIB_CHECK(LoadBe16OrZero(bytes, 8) == 0);
    XSFLIB_CHECK(LoadBe16OrZero(bytes, kFar) == 0);
    XSFLIB_CHECK(LoadBe16OrZero({}, 0) == 0);
}

// The appends add the value's bytes, low byte first, after the bytes already in the vector. The appends write the same
// bytes as StoreLe16 and StoreLe32.
void TestAppends()
{
    std::vector<uint8_t> out = {0xaa};

    AppendLe16(out, 0x1234);
    AppendLe32(out, 0x89abcdef);
    AppendLe16(out, 0xffff);
    AppendLe32(out, 0);

    XSFLIB_CHECK(out == std::vector<uint8_t>({0xaa, 0x34, 0x12, 0xef, 0xcd, 0xab, 0x89, 0xff, 0xff, 0, 0, 0, 0}));
    XSFLIB_CHECK(LoadLe16(out.data() + 1) == 0x1234 && LoadLe32(out.data() + 3) == 0x89abcdef);

    uint8_t stored[6] = {};
    StoreLe16(stored, 0xbeef);
    StoreLe32(stored + 2, 0xfedcba98);

    std::vector<uint8_t> appended;
    AppendLe16(appended, 0xbeef);
    AppendLe32(appended, 0xfedcba98);

    XSFLIB_CHECK(appended == std::vector<uint8_t>(stored, stored + 6));
}

// The big-endian appends add the value's bytes, high byte first, after the bytes already in the vector. They write the
// same bytes as StoreBe16 and StoreBe32.
void TestBigEndianAppends()
{
    std::vector<uint8_t> out = {0xaa};

    AppendBe16(out, 0x1234);
    AppendBe32(out, 0x89abcdef);
    AppendBe16(out, 0xffff);
    AppendBe32(out, 0);

    XSFLIB_CHECK(out == std::vector<uint8_t>({0xaa, 0x12, 0x34, 0x89, 0xab, 0xcd, 0xef, 0xff, 0xff, 0, 0, 0, 0}));
    XSFLIB_CHECK(LoadBe16(out.data() + 1) == 0x1234 && LoadBe32(out.data() + 3) == 0x89abcdef);

    uint8_t stored[6] = {};
    StoreBe16(stored, 0xbeef);
    StoreBe32(stored + 2, 0xfedcba98);

    std::vector<uint8_t> appended;
    AppendBe16(appended, 0xbeef);
    AppendBe32(appended, 0xfedcba98);

    XSFLIB_CHECK(appended == std::vector<uint8_t>(stored, stored + 6));
}

// The same bytes read in each byte order, signed values and floats included.
void TestByteOrders()
{
    const std::vector<uint8_t> kData = {0xff, 0xfe, 0x3f, 0x80, 0x00, 0x00, 0x80, 0x3f};

    const Reader le(kData);
    const Reader be(kData, true);

    XSFLIB_CHECK(!le.BigEndian());
    XSFLIB_CHECK(be.BigEndian());
    XSFLIB_CHECK(le.Size() == 8);
    XSFLIB_CHECK(le.U8(1) == 0xfe);
    XSFLIB_CHECK(le.U16(0) == 0xfeff);
    XSFLIB_CHECK(be.U16(0) == 0xfffe);
    XSFLIB_CHECK(le.S16(0) == -257);
    XSFLIB_CHECK(be.S16(0) == -2);
    XSFLIB_CHECK(le.U32(0) == 0x803ffeff);
    XSFLIB_CHECK(be.U32(0) == 0xfffe3f80);
    XSFLIB_CHECK(le.S32(0) == static_cast<int32_t>(0x803ffeffU));
    XSFLIB_CHECK(be.F32(2) == 1.0f);
    XSFLIB_CHECK(le.F32(4) == 1.0f);
}

// A read past the end throws BoundsError, a FormatError, with the wording that the options select.
void TestBounds()
{
    const std::vector<uint8_t> kData = {1, 2, 3, 4, 5, 6};

    const Reader plain(kData);
    const Reader cut(kData, false, ReaderOptions{BoundsMessage::kCutShort});

    Check(ErrorOf<BoundsError>([&] { plain.U32(4); }) == "read out of bounds at offset 4", "U32 past the end");
    Check(ErrorOf<BoundsError>([&] { plain.U8(6); }) == "read out of bounds at offset 6", "U8 at the end");
    Check(ErrorOf<BoundsError>([&] { plain.Sub(2, 5); }) == "read out of bounds at offset 2", "Sub past the end");
    Check(ErrorOf<BoundsError>([&] { plain.Magic(3, "ABCD"); }) == "read out of bounds at offset 3",
          "Magic past the end");
    Check(
        ErrorOf<BoundsError>([&] { cut.U16(5); }) == "the data ends before offset 5 (the file is cut short or damaged)",
        "the cut-short wording");

    const Reader past(kData, true, ReaderOptions{BoundsMessage::kRunsPastEnd});
    Check(ErrorOf<BoundsError>([&] { past.U32(3); }) == "a read at offset 3 runs past the end of the data",
          "the runs-past wording");

    const Reader fixed(kData, true, ReaderOptions{.bounds_message = BoundsMessage::kFixed, .fixed_message = "damaged"});
    Check(ErrorOf<BoundsError>([&] { fixed.U8(6); }) == "damaged", "a fixed message without the offset");

    Check(ErrorOf<BoundsError>([&] { plain.U16(4); }).empty(), "U16 that ends at the end");
    Check(plain.Sub(2, 4).size() == 4 && plain.Sub(2, 4)[0] == 3, "Sub's bytes");
    Check(ErrorOf<BoundsError>([&] { plain.S32(3); }) == "read out of bounds at offset 3", "S32 past the end");
    Check(ErrorOf<FormatError>([&] { plain.U32(4); }) == "read out of bounds at offset 4",
          "a read past the end is a FormatError too");
}

void TestStringsAndMagic()
{
    const std::vector<uint8_t> kData = {'X', 'T', 'A', 'G', 'a', 'b', 0, 'c', 'd'};

    const Reader plain(kData);
    const Reader checked(kData, false, ReaderOptions{BoundsMessage::kOutOfBounds, true});

    XSFLIB_CHECK(plain.Magic(0, "XTAG"));
    XSFLIB_CHECK(!plain.Magic(0, "YTAG"));
    XSFLIB_CHECK(plain.CString(4, 64) == "ab");
    XSFLIB_CHECK(plain.CString(4, 1) == "a");
    XSFLIB_CHECK(plain.CString(7, 64) == "cd");
    XSFLIB_CHECK(plain.CString(9, 64).empty());
    XSFLIB_CHECK(plain.CString(100, 64).empty());
    XSFLIB_CHECK(checked.CString(9, 64).empty());
    Check(ErrorOf<FormatError>([&] { checked.CString(10, 64); }) == "read out of bounds at offset 10",
          "CString past the end with check_string_offset");
}

} // namespace

int main()
{
    const auto tests = []
    {
        TestLoadsAndStores();
        TestRangeAtAnAddress();
        TestReadsAtAnAddress();
        TestBigEndianReadsAtAnOffset();
        TestAppends();
        TestBigEndianAppends();
        TestByteOrders();
        TestBounds();
        TestStringsAndMagic();
    };

    return xsflib::testing::RunTest("binary", tests);
}
