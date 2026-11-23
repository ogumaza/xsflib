// SPDX-License-Identifier: MIT

// The names of the files of a rip.

#pragma once

#include <cstdint>
#include <filesystem>
#include <set>
#include <span>
#include <string>

namespace xsflib::rip
{

// Filenames for the rips in one folder, valid on Windows, macOS and Linux. The names are UTF-8. A caller makes a path
// of one with PathFromUtf8. Names that differ only in the case of ASCII letters stay unique, even on case-insensitive
// filesystems. Each format gives the extensions of its library and its minis, such as ".xyzlib" and ".minixyz".
class FileNames
{
public:
    FileNames(std::string library_extension, std::string mini_extension);

    // "<base><library extension>".
    std::string Library(const std::string& base);

    // The name for the library `library` in `folder`. `folder` is the folder that these names are for. The name is the
    // one that Library(base) gives, unless `folder` already contains a file of that name with other contents. An
    // earlier rip may have written that file for its minis. Library(base) then gives the next name to try:
    // "<base>_2<library extension>", then "_3" and so on. A file of that name is read only when its size equals the
    // size of the library.
    std::string LibraryIn(const std::filesystem::path& folder, const std::string& base,
                          std::span<const uint8_t> library);

    // "<index, four digits> <label><mini extension>".
    std::string Mini(uint32_t index, const std::string& label);

    // "<number> <title><mini extension>", with `number` in `digits` digits or more. Unlike Mini(), the name keeps
    // `title` as it is. The caller makes `title` valid in a file name.
    std::string NumberedMini(uint32_t number, int digits, const std::string& title);

private:
    std::string Unique(const std::string& stem, const std::string& extension);

    std::string library_extension_;
    std::string mini_extension_;
    std::set<std::string> taken_; // the names used so far, in lowercase
};

} // namespace xsflib::rip
