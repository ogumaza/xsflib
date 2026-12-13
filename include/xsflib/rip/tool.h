// SPDX-License-Identifier: MIT

// Functions that the rip tools share: writing a file, naming an input, reading its first bytes, the output folder, the
// error of a selection that matches no sound, and the folders of the sound archives of a game.

#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

#include "xsflib/cli/streams.h"

namespace xsflib::rip
{

// Writes `data` to `path`. Returns false if the file can't be written.
bool WriteFile(const std::filesystem::path& path, const std::vector<uint8_t>& data);

// Returns the absolute path of the input, without the trailing separator of a folder given as "game/" or ".".
inline std::filesystem::path InputPath(const std::string& input)
{
    const std::filesystem::path path = std::filesystem::absolute(input).lexically_normal();
    return path.has_filename() ? path : path.parent_path();
}

// The name of `input`: the file name of the image or archive without its extension, or the name of the folder.
std::string NameOfInput(const std::string& input);

// The first `size` bytes of the file at `path`, or fewer if it's shorter, or nothing if it isn't a file. They
// distinguish a sound archive or the executable of a game from the files of a game.
std::string ReadHead(const std::string& path, std::size_t size = 8);

// Returns the output folder for `input` when -o isn't given. The folder is next to the input and named after it with
// `suffix` added, such as "_xyz".
std::filesystem::path DefaultOutputDir(const std::string& input, const std::string& suffix);

// Prints the output folder of the rip, or the output file of the play tool, as the last line about the input, on the
// progress stream (cli::Progress).
inline void ReportOutput(const std::filesystem::path& out_dir)
{
    std::fprintf(cli::Progress(), "output: %s\n",
                 std::filesystem::absolute(out_dir).lexically_normal().string().c_str());
}

// Reports that no sound matched --only (`only_text`, empty if it wasn't given) or --bgm. Returns the exit code, 1.
int NoSoundMatches(const std::string& only_text, bool bgm);

// The folders for the sets of the sound archives of a game, from the paths of the archives in the files of the game.
// Each folder has the name of its archive without the extension. Where two archives have the same name, ignoring case,
// the folders above each archive are added until the names of the folders differ (content/BGM/sound.xyz and
// content/SE/sound.xyz go in BGM_sound and SE_sound).
std::vector<std::string> ArchiveFolders(const std::vector<std::string>& paths);

} // namespace xsflib::rip
