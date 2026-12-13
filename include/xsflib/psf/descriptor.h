// SPDX-License-Identifier: MIT

// The checks of the descriptors of a format: the version, the flags and the output mode. A descriptor describes how a
// player plays a set, such as a process descriptor for an emulated program or an archive descriptor for a sound
// archive. Each message names the descriptor by `name`, such as "process" or "archive". PutPath, PadTo4 and ReadPath
// (see streaming.h) write and read the paths in a descriptor. The templates at the end write, read and check the fields
// that the archive descriptor of every format has. The archive descriptors of some formats also list the volumes that a
// game gives the tracks of sounds as they start (SoundTrackVolumes).

#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "xsflib/bytes.h"
#include "xsflib/psf/psf.h"
#include "xsflib/psf/streaming.h"

namespace xsflib::psf
{

// The flag "DSP required" (bit 0). The version 1 descriptors of some formats require it.
inline constexpr uint32_t kDescriptorFlagDspRequired = 1;

// The flag "drive audio streaming required" (bit 1): the set plays audio that the disc drive streams to the audio
// output beside the program's sound. A player that can't play the drive's stream refuses a descriptor with this flag.
// A format allows it as an optional flag (CheckDescriptorFlags).
inline constexpr uint32_t kDescriptorFlagDriveStreamRequired = 2;

// The output mode that version 1 plays: stereo (1).
inline constexpr uint32_t kDescriptorOutputStereo = 1;

// The versions that a player supports, for its messages: "version 1", "versions 1 and 2" or "versions 1 to 3".
std::string SupportedVersions(uint32_t lowest, uint32_t highest);

// Why a player that supports version `supported` can't take a descriptor of `version`, or nothing: "process descriptor
// version 2; this player supports version 1".
std::optional<std::string> CheckDescriptorVersion(std::string_view name, uint32_t version, uint32_t supported);

// Why a player that supports the versions from `lowest` to `highest` can't take a descriptor of `version`, or nothing:
// "process descriptor version 3; this player supports versions 1 and 2" (SupportedVersions).
std::optional<std::string> CheckDescriptorVersion(std::string_view name, uint32_t version, uint32_t lowest,
                                                  uint32_t highest);

// Why the flags of a version 1 descriptor fail, or nothing. The flags pass when they contain `required`, the flags that
// version 1 requires, and no other bit outside `optional`, the flags that the player allows. `required` is 0 for no
// flags, or kDescriptorFlagDspRequired. With no optional flags, the flags must be `required` exactly.
std::optional<std::string> CheckDescriptorFlags(std::string_view name, uint32_t flags, uint32_t required,
                                                uint32_t optional = 0);

// Why version 1 can't play the output mode of a descriptor, or nothing. Version 1 plays stereo only.
std::optional<std::string> CheckDescriptorOutputMode(std::string_view name, uint32_t output_mode);

// The checks of the version, the flags and the output mode of a version 1 descriptor, in that order. Returns the first
// failure, or nothing. The checks of the flags (CheckDescriptorFlags with `required_flags` and `optional_flags`) and
// the output mode follow version 1. A player that supports a later version calls CheckDescriptorVersion with that
// version, and checks the flags and the output mode itself.
std::optional<std::string> CheckDescriptorHeader(std::string_view name, uint32_t version, uint32_t flags,
                                                 uint32_t output_mode, uint32_t required_flags,
                                                 uint32_t optional_flags = 0);

// The fields that the archive descriptor of every format has. The descriptor starts with the magic of the format, then
// the version, the flags, the output mode and the voice count, each a 32-bit little-endian word. It ends with the path
// of the sound archive, the count of the group files (16 bits), their paths, and zeros to a multiple of four bytes. The
// other fields of the format come between the two. `Descriptor` is the archive descriptor of the format: its magic is
// kMagic, and its fields are version, flags, output_mode, voice_count, archive_path and group_paths.

// Writes the start of `d`: the magic, the version, the flags, the output mode and the voice count.
template <typename Descriptor>
void PutArchiveStart(std::vector<uint8_t>& v, const Descriptor& d)
{
    Put32(v, Descriptor::kMagic);
    Put32(v, d.version);
    Put32(v, d.flags);
    Put32(v, d.output_mode);
    Put32(v, d.voice_count);
}

// Reads the start into `d`. `size` is the size in bytes of the words before the paths: 20 for the start, plus the words
// of the format. Returns false if `data` is shorter, or if its magic isn't Descriptor::kMagic.
template <typename Descriptor>
bool ReadArchiveStart(const std::vector<uint8_t>& data, std::size_t size, Descriptor& d)
{
    if (data.size() < std::max<std::size_t>(size, 20) || LoadLe32(data.data()) != Descriptor::kMagic)
    {
        return false;
    }

    d.version = LoadLe32(&data[4]);
    d.flags = LoadLe32(&data[8]);
    d.output_mode = LoadLe32(&data[12]);
    d.voice_count = LoadLe32(&data[16]);

    return true;
}

// Writes the end of `d`: the path of the archive, the count and the paths of the group files, and the zeros.
template <typename Descriptor>
void PutArchivePaths(std::vector<uint8_t>& v, const Descriptor& d)
{
    PutPath(v, d.archive_path);
    Put16(v, static_cast<uint32_t>(d.group_paths.size()));
    for (const std::string& path : d.group_paths)
    {
        PutPath(v, path);
    }

    PadTo4(v);
}

// Reads the end at `pos` into `d`, and moves `pos` past the last path. Returns false if `data` ends first.
template <typename Descriptor>
bool ReadArchivePaths(const std::vector<uint8_t>& data, std::size_t& pos, Descriptor& d)
{
    const std::optional<std::string> archive = ReadPath(data, pos);
    const std::optional<uint32_t> groups = archive ? Read16(data, pos) : std::nullopt;
    if (!groups)
    {
        return false;
    }

    d.archive_path = *archive;
    for (uint32_t i = 0; i < *groups; ++i)
    {
        const std::optional<std::string> path = ReadPath(data, pos);
        if (!path)
        {
            return false;
        }

        d.group_paths.push_back(*path);
    }

    return true;
}

// The checks of the start of a version 1 archive descriptor: CheckDescriptorHeader with no flags, then the voice count,
// 1 to `max_voices`. Returns the first failure, or nothing.
template <typename Descriptor>
std::optional<std::string> CheckArchiveStart(const Descriptor& d, uint32_t max_voices)
{
    if (auto err = CheckDescriptorHeader("archive", d.version, d.flags, d.output_mode, 0))
    {
        return err;
    }

    if (d.voice_count < 1 || d.voice_count > max_voices)
    {
        return "the archive descriptor's voice count is " + std::to_string(d.voice_count) + "; it must be 1 to " +
               std::to_string(max_voices);
    }

    return std::nullopt;
}

// The volumes that the code of a game sets for the 16 tracks of a sound through the sound handle as the sound starts,
// track 0 first. 1 leaves a track as the sequence plays it.
struct SoundTrackVolumes
{
    static constexpr std::size_t kTracks = 16;

    bool operator==(const SoundTrackVolumes&) const = default;

    uint32_t sound = 0; // the item ID of the sound in its archive
    std::array<float, kTracks> volumes{1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f,
                                       1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f};
};

// The bytes of each sound in the list of track volumes of a descriptor: the item ID of the sound, then its 16 volumes,
// each a 32-bit little-endian word.
inline constexpr std::size_t kSoundTrackVolumesBytes = 4 + 4 * SoundTrackVolumes::kTracks;

// Writes a list of track volumes: the count of the sounds (32 bits), then each sound.
void PutTrackVolumes(std::vector<uint8_t>& v, const std::vector<SoundTrackVolumes>& sounds);

// Reads a list of track volumes at `pos` into `sounds`, and moves `pos` past it. Returns false if `data` ends first.
bool ReadTrackVolumes(const std::vector<uint8_t>& data, std::size_t& pos, std::vector<SoundTrackVolumes>& sounds);

// Why a player can't play a list of track volumes, or nothing. The list gives each sound once, and each volume is a
// finite number of 0 or more. The messages name the archive descriptor.
std::optional<std::string> CheckTrackVolumes(const std::vector<SoundTrackVolumes>& sounds);

// The track volumes that `sounds` gives `sound`, an item ID, or null.
const SoundTrackVolumes* FindTrackVolumes(const std::vector<SoundTrackVolumes>& sounds, uint32_t sound);

} // namespace xsflib::psf
