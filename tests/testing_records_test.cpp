// SPDX-License-Identifier: MIT

// Checks the comparison of a game's record with a model's (xsflib/testing/records.h).

#include <cstdint>
#include <string>
#include <vector>

#include "xsflib/testing/check.h"
#include "xsflib/testing/records.h"

namespace
{

// The same records give no difference. A difference names the first byte that differs and shows both records.
void TestShortRecords()
{
    const std::vector<uint8_t> game = {0x01, 0x02, 0xab};
    const std::vector<uint8_t> model = {0x01, 0x03, 0xab};

    const std::string same = xsflib::testing::CompareRecords("p", game, game);
    const std::string differ = xsflib::testing::CompareRecords("p", game, model);

    XSFLIB_CHECK(same.empty());
    XSFLIB_CHECK(differ == "p byte 1\n    game  0102ab\n    model 0103ab");
}

// Records of other sizes give the two sizes. A record longer than kPrintedRecordBytes gives the two bytes that differ.
void TestSizesAndLongRecords()
{
    const std::vector<uint8_t> three(3);
    const std::vector<uint8_t> four(4);
    std::vector<uint8_t> game(xsflib::testing::kPrintedRecordBytes + 1);
    std::vector<uint8_t> model = game;
    model[200] = 7;

    const std::string sizes = xsflib::testing::CompareRecords("g", three, four);
    const std::string long_records = xsflib::testing::CompareRecords("g", game, model);

    XSFLIB_CHECK(sizes == "g: 3 bytes in the game, 4 in the model");
    XSFLIB_CHECK(long_records == "g byte 200: game 0, model 7");
}

} // namespace

int main()
{
    return xsflib::testing::RunTest("testing_records",
                                    []
                                    {
                                        TestShortRecords();
                                        TestSizesAndLongRecords();
                                    });
}
