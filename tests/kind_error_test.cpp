// SPDX-License-Identifier: MIT

// Checks KindError (xsflib/kind_error.h) and KindOf (xsflib/testing/kind_of.h): the kind and the message, a catch by
// the base, a base other than the default, the types of two enums, and the kind of a call that throws.

#include "xsflib/kind_error.h"

#include <optional>
#include <stdexcept>
#include <string>
#include <type_traits>

#include "xsflib/binary.h"
#include "xsflib/testing/check.h"
#include "xsflib/testing/kind_of.h"

namespace
{

enum class EditRefusal
{
    kNoFile,
    kSharedBytes,
};

enum class Room
{
    kWhole,
    kList,
};

using RefusedEdit = xsflib::KindError<EditRefusal>;
using NoRoom = xsflib::KindError<Room>;
using DamagedFile = xsflib::KindError<EditRefusal, xsflib::FormatError>;

// The error keeps its kind and its message, and a catch of std::invalid_argument, the default base, catches it.
void TestKindAndMessage()
{
    const RefusedEdit error(EditRefusal::kSharedBytes, "two files share the bytes");

    std::string caught;
    try
    {
        throw error;
    }
    catch (const std::invalid_argument& base)
    {
        caught = base.what();
    }

    XSFLIB_CHECK(error.Kind() == EditRefusal::kSharedBytes);
    XSFLIB_CHECK(std::string(error.what()) == "two files share the bytes");
    XSFLIB_CHECK(caught == "two files share the bytes");
}

// Another base: a catch of that base catches the error. Each enum makes its alias a distinct type.
void TestBases()
{
    static_assert(std::is_base_of_v<xsflib::FormatError, DamagedFile>);
    static_assert(!std::is_base_of_v<std::invalid_argument, DamagedFile>);
    static_assert(!std::is_same_v<RefusedEdit, NoRoom>);

    bool caught = false;
    try
    {
        throw DamagedFile(EditRefusal::kNoFile, "no file");
    }
    catch (const xsflib::FormatError&)
    {
        caught = true;
    }

    XSFLIB_CHECK(caught);
}

// KindOf gives the kind of the error that a call throws, nothing for a call that throws none, and lets another
// exception, another KindError among them, pass through.
void TestKindOf()
{
    using xsflib::testing::KindOf;

    const auto refuse = []
    {
        throw RefusedEdit(EditRefusal::kNoFile, "no file 3");
    };
    const auto no_room = []
    {
        throw NoRoom(Room::kList, "the list is full");
    };

    const std::optional<EditRefusal> refused = KindOf<RefusedEdit>(refuse);
    const std::optional<Room> room = KindOf<NoRoom>(no_room);
    const std::optional<Room> none = KindOf<NoRoom>([] {});

    XSFLIB_CHECK(refused == EditRefusal::kNoFile);
    XSFLIB_CHECK(room == Room::kList);
    XSFLIB_CHECK(!none);
    XSFLIB_CHECK(xsflib::testing::Throws<RefusedEdit>([&] { KindOf<NoRoom>(refuse); }));
}

} // namespace

int main()
{
    const auto tests = []
    {
        TestKindAndMessage();
        TestBases();
        TestKindOf();
    };

    return xsflib::testing::RunTest("kind error", tests);
}
