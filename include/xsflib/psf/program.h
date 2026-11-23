// SPDX-License-Identifier: MIT

// The program of a format that copies the files of a set into it: MEM, FILE and SND chunks. Each chunk is padded to a
// multiple of four bytes. Also the parameter block that a game-mode driver keeps in the memory of a set.
//
// A SND chunk selects the sounds to play: one or more 32-bit little-endian words, each the item id or index of a sound,
// in the order in which a player starts them. A partial word at the end of the chunk is skipped. A format that plays
// one sound at a time takes the first word and ignores the rest.

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace xsflib::psf
{

// A MEM chunk: data to load at `address` in the emulated memory.
struct MemChunk
{
    uint32_t address = 0;
    std::vector<uint8_t> data;
};

// A FILE chunk: a file in the set, such as the sound archive or the DSP firmware.
struct FileChunk
{
    std::string path;
    std::vector<uint8_t> data;
};

// Builds a program: the chunks in the order they're added, each padded to a multiple of four bytes.
class ProgramBuilder
{
public:
    void AddMemory(uint32_t address, const void* data, std::size_t size);

    void AddMemory(uint32_t address, const std::vector<uint8_t>& data)
    {
        AddMemory(address, data.data(), data.size());
    }

    void AddFile(const std::string& path, const std::vector<uint8_t>& data);

    // Selects the sound to play in archive mode (`SND ` chunk): the item id or index of the sound.
    void AddSound(uint32_t sound_id);

    // Selects several sounds that play together (a `SND ` chunk with a list), in the order in which a player starts
    // them. A list of one sound gives the chunk of AddSound. Throws std::invalid_argument for an empty list.
    void AddSounds(std::span<const uint32_t> sound_ids);

    const std::vector<uint8_t>& Data() const
    {
        return program_;
    }

private:
    void Chunk(const char type[4], const std::vector<uint8_t>& payload);

    std::vector<uint8_t> program_;
};

// A decompressed program split into chunks. The last `SND ` chunk gives `sound`, the first sound of its list, and
// `sounds`, the whole list. A format that plays one sound takes `sound`.
struct ProgramChunks
{
    std::vector<MemChunk> memory;
    std::vector<FileChunk> files;
    std::optional<uint32_t> sound;
    std::vector<uint32_t> sounds;
};

// How ParseProgram reads a program.
struct ProgramOptions
{
    // Whether SND chunks are read. Without this, they're skipped like any unknown type. A format without archive mode
    // skips them.
    bool sound_chunks = true;
};

// Splits a decompressed program into chunks (unknown types are skipped).
std::optional<std::string> ParseProgram(const std::vector<uint8_t>& program, ProgramChunks& out,
                                        const ProgramOptions& options = {});

// The data of the file at `path` among the FILE chunks of a set, or nullptr if there's none. A later chunk replaces an
// earlier one. Loading the set follows the same rule.
const std::vector<uint8_t>* FindFile(const std::vector<FileChunk>& files, const std::string& path);

// The byte that the MEM chunks of a set leave at `address`, or nothing if none of them covers it. A later chunk
// overwrites an earlier one, as in loading.
std::optional<uint8_t> LoadedByte(const std::vector<MemChunk>& memory, uint32_t address);

// The word that the MEM chunks of a set leave at `address`, in the byte order of the guest.
std::optional<uint32_t> LoadedWord(const std::vector<MemChunk>& memory, uint32_t address, bool big_endian);

// Where the game-mode driver of a format keeps its parameter block, and which blocks a player of version 1 of the
// format accepts.
struct DriverBlockLayout
{
    uint32_t address = 0;
    uint32_t magic = 0;
    uint32_t version = 1;

    // The newest block version that the player accepts. A format whose drivers have several versions sets it. Versions
    // from `version` to it pass. 0 accepts `version` alone.
    uint32_t newest_version = 0;

    uint32_t version_offset = 0x04;
    bool big_endian = false;

    // The offset of the output mode in the block, for a format whose version 1 plays one output mode, and that mode.
    std::optional<uint32_t> output_mode_offset = std::nullopt;
    uint32_t output_mode = 0;
};

// Returns why a version 1 player can't play a game-mode set with this driver block, or nothing if it can. A set without
// the block (no magic at its address) passes: it doesn't use the driver of the format.
std::optional<std::string> CheckDriverBlock(const std::vector<MemChunk>& memory, const DriverBlockLayout& layout);

} // namespace xsflib::psf
