// SPDX-License-Identifier: MIT

// The extensible format tag, the fmt chunk sizes and the PCM subtype GUID of WAV files, for the reader. seqlib's writer
// contains the same values in its src/wav_format.h. seqlib depends on nothing, so each library keeps a copy.

#pragma once

#include <array>
#include <cstdint>

namespace xsflib::detail
{

// WAVE_FORMAT_EXTENSIBLE: the subtype in the extension sets the format.
constexpr uint16_t kWavExtensible = 0xFFFE;

// The sizes of the two forms of the fmt chunk.
constexpr uint32_t kPcmFormatSize = 16;
constexpr uint32_t kExtensibleFormatSize = 40;

// The bytes of the subtype GUID after its first two, the format tag: those of KSDATAFORMAT_SUBTYPE_PCM,
// 00000001-0000-0010-8000-00AA00389B71, in the byte order of a WAV file.
constexpr std::array<uint8_t, 14> kSubtypeTail = {0x00, 0x00, 0x00, 0x00, 0x10, 0x00, 0x80,
                                                  0x00, 0x00, 0xAA, 0x00, 0x38, 0x9B, 0x71};

} // namespace xsflib::detail
