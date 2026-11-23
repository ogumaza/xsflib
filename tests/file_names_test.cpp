// SPDX-License-Identifier: MIT

// Unit tests for the names of a rip's files (xsflib/rip/file_names.h), with an xyz format's extensions, and for the
// inputs' names, first bytes and output folders and the folders of a game's archives (xsflib/rip/tool.h).

#include "xsflib/rip/file_names.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <ios>
#include <string>
#include <vector>

#include "xsflib/files.h"
#include "xsflib/rip/tool.h"
#include "xsflib/testing/check.h"
#include "xsflib/testing/temp_folder.h"

using xsflib::rip::FileNames;
namespace fs = std::filesystem;

namespace
{

void TestCharacters()
{
    FileNames names(".xyzlib", ".minixyz");

    const std::string library = names.Library("Some Game: Japan?");
    const std::string mini = names.Mini(7, "SEQ BGM/1");

    XSFLIB_CHECK(library == "Some_Game__Japan_.xyzlib");
    XSFLIB_CHECK(mini == "0007 SEQ_BGM_1.minixyz");
}

void TestReservedNames()
{
    FileNames names(".xyzlib", ".minixyz");

    XSFLIB_CHECK(names.Library("con") == "con_.xyzlib");
    XSFLIB_CHECK(names.Library("NUL") == "NUL_.xyzlib");
    XSFLIB_CHECK(names.Library("COM0") == "COM0_.xyzlib");
    XSFLIB_CHECK(names.Library("LPT1.sound") == "LPT1_.sound.xyzlib");
    XSFLIB_CHECK(names.Library("COM10") == "COM10.xyzlib");
    XSFLIB_CHECK(names.Library("CONSOLE") == "CONSOLE.xyzlib");
    XSFLIB_CHECK(names.Library("COM\xc2\xb9") == "COM\xc2\xb9_.xyzlib");
    XSFLIB_CHECK(names.Library("lpt\xc2\xb3.sound") == "lpt\xc2\xb3_.sound.xyzlib");
    XSFLIB_CHECK(names.Library("COM\xc2\xbc") == "COM\xc2\xbc.xyzlib");
}

void TestCharactersOutsideAscii()
{
    FileNames names(".xyzlib", ".minixyz");

    // Printable characters outside ASCII are kept, in 2, 3 or 4 bytes. Spaces and punctuation still become '_'.
    XSFLIB_CHECK(names.Library("Caf\xc3\xa9 Xyzzy abc_p") == "Caf\xc3\xa9_Xyzzy_abc_p.xyzlib");
    XSFLIB_CHECK(names.Library("\xe3\x83\x86\xe3\x82\xb9\xe3\x83\x88 (Disc 1)") ==
                 "\xe3\x83\x86\xe3\x82\xb9\xe3\x83\x88__Disc_1_.xyzlib");
    XSFLIB_CHECK(names.Library("\xf0\x9f\x8e\xb5 Music") == "\xf0\x9f\x8e\xb5_Music.xyzlib");
    XSFLIB_CHECK(names.Mini(7, "BGM_\xe3\x83\x86") == "0007 BGM_\xe3\x83\x86.minixyz");

    // A control character outside ASCII and the line and paragraph separators become one '_' each. So does each byte
    // that isn't part of a valid UTF-8 character.
    XSFLIB_CHECK(names.Library("A\xc2\x85"
                               "B\xe2\x80\xa8"
                               "C\xe2\x80\xa9"
                               "D") == "A_B_C_D.xyzlib");
    XSFLIB_CHECK(names.Library("A\x80Z\xe3\x82") == "A_Z__.xyzlib");
}

void TestNamesDifferInMoreThanCase()
{
    FileNames names(".xyzlib", ".minixyz");

    const std::string first = names.Library("Game Sound");
    const std::string second = names.Library("game sound");
    const std::string third = names.Library("GAME_SOUND");
    const std::string first_mini = names.Mini(1, "SE");
    const std::string second_mini = names.Mini(1, "se");

    XSFLIB_CHECK(first == "Game_Sound.xyzlib");
    XSFLIB_CHECK(second == "game_sound_2.xyzlib");
    XSFLIB_CHECK(third == "GAME_SOUND_3.xyzlib");
    XSFLIB_CHECK(first_mini == "0001 SE.minixyz");
    XSFLIB_CHECK(second_mini == "0001 se_2.minixyz");
}

// A numbered mini keeps its title as it is, spaces and punctuation included. The number has the digits that the caller
// asks for, or more. A name that differs from an earlier one only in case gets a suffix.
void TestNumberedMini()
{
    FileNames names(".xyzlib", ".minixyz");

    const std::string first = names.NumberedMini(1, 2, "Title Screen, Act 1");
    const std::string wide = names.NumberedMini(100, 2, "Caf\xc3\xa9");
    const std::string padded = names.NumberedMini(7, 3, "Song 7");
    const std::string again = names.NumberedMini(1, 2, "title screen, act 1");

    XSFLIB_CHECK(first == "01 Title Screen, Act 1.minixyz");
    XSFLIB_CHECK(wide == "100 Caf\xc3\xa9.minixyz");
    XSFLIB_CHECK(padded == "007 Song 7.minixyz");
    XSFLIB_CHECK(again == "01 title screen, act 1_2.minixyz");
}

// Writes `data` to `path`, as a rip writes a library.
void WriteBytes(const std::filesystem::path& path, const std::vector<uint8_t>& data)
{
    XSFLIB_CHECK(xsflib::rip::WriteFile(path, data));
}

// A library takes Library's name in a folder that has no file of that name. A file of that name with the same contents
// keeps the name. A file with other contents, of the same size or another, makes the library take the next name.
void TestLibraryInFolder()
{
    const xsflib::testing::TempFolder temp("xsflib_library_in_test");
    const fs::path& dir = temp.Path();
    const std::vector<uint8_t> kLibrary = {1, 2, 3, 4};
    WriteBytes(dir / "Same.xyzlib", kLibrary);
    WriteBytes(dir / "Other_size.xyzlib", {1, 2, 3});
    WriteBytes(dir / "Other_bytes.xyzlib", {1, 2, 3, 5});
    fs::create_directory(dir / "Folder.xyzlib");
    FileNames names(".xyzlib", ".minixyz");

    const std::string no_file = names.LibraryIn(dir, "No file", kLibrary);
    const std::string same = names.LibraryIn(dir, "Same", kLibrary);
    const std::string other_size = names.LibraryIn(dir, "Other size", kLibrary);
    const std::string other_bytes = names.LibraryIn(dir, "Other bytes", kLibrary);
    const std::string folder = names.LibraryIn(dir, "Folder", kLibrary);

    XSFLIB_CHECK(no_file == "No_file.xyzlib");
    XSFLIB_CHECK(same == "Same.xyzlib");
    XSFLIB_CHECK(other_size == "Other_size_2.xyzlib");
    XSFLIB_CHECK(other_bytes == "Other_bytes_2.xyzlib");
    XSFLIB_CHECK(folder == "Folder_2.xyzlib");
}

// Three rips of other sounds into one folder write three libraries. A fourth rip of the second rip's sounds names the
// second library. The files are larger than the block that the comparison reads. They differ only in their last byte.
void TestLibrariesOfThreeRips()
{
    const xsflib::testing::TempFolder temp("xsflib_three_libraries_test");
    const fs::path& dir = temp.Path();
    std::vector<std::vector<uint8_t>> libraries(3, std::vector<uint8_t>((std::size_t{1} << 20) + 5, 0x5a));
    libraries[1].back() = 1;
    libraries[2].back() = 2;

    std::vector<std::string> written;
    for (const std::vector<uint8_t>& library : libraries)
    {
        FileNames names(".xyzlib", ".minixyz");
        written.push_back(names.LibraryIn(dir, "Game Sound", library));
        WriteBytes(dir / xsflib::PathFromUtf8(written.back()), library);
    }

    FileNames names(".xyzlib", ".minixyz");
    const std::string again = names.LibraryIn(dir, "Game Sound", libraries[1]);

    XSFLIB_CHECK(
        (written == std::vector<std::string>{"Game_Sound.xyzlib", "Game_Sound_2.xyzlib", "Game_Sound_3.xyzlib"}));
    XSFLIB_CHECK(again == "Game_Sound_2.xyzlib");
}

// A name that the run has given out stays taken, even when the folder's file of that name holds the same contents.
// Library and LibraryIn share the names. A library of one run then never replaces another library of the same run.
void TestLibraryInTakenName()
{
    const xsflib::testing::TempFolder temp("xsflib_library_in_taken_test");
    const fs::path& dir = temp.Path();
    const std::vector<uint8_t> kLibrary = {1, 2, 3, 4};
    FileNames names(".xyzlib", ".minixyz");
    const std::string first = names.LibraryIn(dir, "Game Sound", kLibrary);
    WriteBytes(dir / xsflib::PathFromUtf8(first), kLibrary);

    const std::string second = names.LibraryIn(dir, "Game Sound", kLibrary);
    const std::string third = names.Library("game sound");
    const std::string fourth = names.LibraryIn(dir, "GAME SOUND", kLibrary);

    XSFLIB_CHECK(first == "Game_Sound.xyzlib");
    XSFLIB_CHECK(second == "Game_Sound_2.xyzlib");
    XSFLIB_CHECK(third == "game_sound_3.xyzlib");
    XSFLIB_CHECK(fourth == "GAME_SOUND_4.xyzlib");
}

// The output folder that a rip tool makes next to its input when -o isn't given.
void TestDefaultOutputDir()
{
    const xsflib::testing::TempFolder temp("xsflib_file_names_test");
    const fs::path& dir = temp.Path();
    fs::create_directories(dir / "Game");

    const fs::path image = xsflib::rip::DefaultOutputDir(xsflib::Utf8(dir / "Game.iso"), "_xyz");
    const fs::path folder = xsflib::rip::DefaultOutputDir(xsflib::Utf8(dir / "Game" / ""), "_xyz");

    XSFLIB_CHECK(image == fs::absolute(dir / "Game_xyz").lexically_normal());
    XSFLIB_CHECK(folder == fs::absolute(dir / "Game_xyz").lexically_normal());
    XSFLIB_CHECK(xsflib::rip::NameOfInput(xsflib::Utf8(dir / "Game")) == "Game");
}

// The first bytes of an input: as many as asked for, fewer from a short file, and none from a folder or a missing file.
void TestReadHead()
{
    const xsflib::testing::TempFolder temp("xsflib_read_head_test");
    const fs::path& dir = temp.Path();
    std::ofstream(dir / "long.bin", std::ios::binary) << "YTAG\xff\xfe"
                                                         "0123456789";
    std::ofstream(dir / "short.bin", std::ios::binary) << "XTAG";

    XSFLIB_CHECK(xsflib::rip::ReadHead(xsflib::Utf8(dir / "long.bin")) ==
                 "YTAG\xff\xfe"
                 "01");
    XSFLIB_CHECK(xsflib::rip::ReadHead(xsflib::Utf8(dir / "long.bin"), 4) == "YTAG");
    XSFLIB_CHECK(xsflib::rip::ReadHead(xsflib::Utf8(dir / "long.bin"), 0x104) ==
                 "YTAG\xff\xfe"
                 "0123456789");
    XSFLIB_CHECK(xsflib::rip::ReadHead(xsflib::Utf8(dir / "short.bin")) == "XTAG");
    XSFLIB_CHECK(xsflib::rip::ReadHead(xsflib::Utf8(dir)).empty());
    XSFLIB_CHECK(xsflib::rip::ReadHead(xsflib::Utf8(dir / "missing.bin")).empty());
}

// An input whose name isn't ASCII, given in UTF-8 as the tools take their arguments: its name, its output folder, its
// first bytes and the folder of an archive below it keep the name. On Windows, this holds because the tools' manifest
// makes UTF-8 their code page (xsflib_add_utf8_manifest).
void TestUtf8Names()
{
    const std::string game = "\xe3\x82\xb2\xe3\x83\xbc\xe3\x83\xa0"; // three katakana in UTF-8
    const xsflib::testing::TempFolder temp("xsflib_utf8_names_test");
    const fs::path& dir = temp.Path();
    fs::create_directories(dir / xsflib::PathFromUtf8(game));
    std::ofstream(dir / xsflib::PathFromUtf8(game + ".bin"), std::ios::binary) << "ZTAG";

    const std::string input = xsflib::Utf8(dir / xsflib::PathFromUtf8(game));
    XSFLIB_CHECK(xsflib::rip::NameOfInput(input) == game);
    XSFLIB_CHECK(xsflib::rip::InputPath(input) == fs::absolute(dir / xsflib::PathFromUtf8(game)).lexically_normal());
    XSFLIB_CHECK(xsflib::rip::DefaultOutputDir(input, "_xyz") ==
                 fs::absolute(dir / xsflib::PathFromUtf8(game + "_xyz")).lexically_normal());
    XSFLIB_CHECK(xsflib::rip::ReadHead(input + ".bin", 4) == "ZTAG");
    XSFLIB_CHECK((xsflib::rip::ArchiveFolders({game + "/sound.xyzar", "x/sound.xyzar"}) ==
                  std::vector<std::string>{game + "_sound", "x_sound"}));
}

// Archives whose names clash, ignoring case, take the folders above them until they differ.
void TestArchiveFolders()
{
    XSFLIB_CHECK((xsflib::rip::ArchiveFolders({"content/BGM/sound.xyzar", "content/SE/sound.xyzar", "other.xyzar"}) ==
                  std::vector<std::string>{"BGM_sound", "SE_sound", "other"}));
    XSFLIB_CHECK((xsflib::rip::ArchiveFolders({"a/Sound.xyzar", "b/sound.xyzst"}) ==
                  std::vector<std::string>{"a_Sound", "b_sound"}));
}

} // namespace

int main()
{
    const auto tests = []
    {
        TestCharacters();
        TestCharactersOutsideAscii();
        TestDefaultOutputDir();
        TestReadHead();
        TestArchiveFolders();
        TestUtf8Names();
        TestReservedNames();
        TestNamesDifferInMoreThanCase();
        TestNumberedMini();
        TestLibraryInFolder();
        TestLibrariesOfThreeRips();
        TestLibraryInTakenName();
    };

    return xsflib::testing::RunTest("file name", tests);
}
