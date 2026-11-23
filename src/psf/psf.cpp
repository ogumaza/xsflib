// SPDX-License-Identifier: MIT

// The part of the PSF container that uses zlib (see psf.h): the default decompressor, and the writer. Both use code
// that the streaming program shares (streaming.cpp): the check of the CRC, the inflater and the writer of a PSF file in
// pieces.

#include "xsflib/psf/psf.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "inflate.h"
#include "xsflib/psf/streaming.h"

namespace xsflib::psf
{

std::optional<std::string> InflateProgram(const uint8_t* data, std::size_t size, uint32_t crc,
                                          std::vector<uint8_t>& program)
{
    if (std::optional<std::string> error = detail::CheckProgramCrc(data, size, crc))
    {
        return error;
    }

    return detail::InflateWhole(data, static_cast<uint32_t>(size), program);
}

std::optional<std::string> ParsePsf(const std::vector<uint8_t>& data, PsfFile& out, bool with_program)
{
    ParseOptions options;
    options.with_program = with_program;
    options.decompress = InflateProgram;

    return ParsePsf(data, out, options);
}

std::vector<uint8_t> WritePsf(uint8_t version, const std::vector<uint8_t>& reserved,
                              const std::vector<uint8_t>& program, const Tags& tags)
{
    return WritePsfPieces(version, reserved, {std::span<const uint8_t>(program)}, tags);
}

} // namespace xsflib::psf
