// SPDX-License-Identifier: MIT

// WAV files of 16-bit PCM, the header of a WAV file of PCM or IEEE float samples, a reader of the chunks of PCM and
// IEEE float files, and a reader of such files into 16-bit channels.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <optional>
#include <span>
#include <vector>

#include "xsflib/binary.h"
#include "xsflib/bytes.h"

namespace xsflib
{

// The format tags in the format chunk of a WAV file: PCM samples and IEEE float samples.
inline constexpr uint16_t kWavPcm = 1;
inline constexpr uint16_t kWavFloat = 3;

// The most bytes of samples that a WAV file can contain. The sizes in a WAV file are 32-bit. The RIFF size counts 36
// bytes of headers besides the samples.
inline constexpr uint64_t kMaxWavDataBytes = 0xFFFFFFFFu - 36;

// The 44 bytes that start a WAV file: the RIFF header, the format chunk and the header of the data chunk. The data
// chunk contains `data_bytes` bytes of samples of `bits` bits each, `channels` channels interleaved, at `rate` frames a
// second. `format_tag` is kWavPcm or kWavFloat, and `bits` is a multiple of 8. `data_bytes` can be up to
// kMaxWavDataBytes.
inline std::array<uint8_t, 44> WavHeader(uint16_t format_tag, uint16_t channels, uint32_t rate, uint16_t bits,
                                         uint32_t data_bytes)
{
    const uint32_t frame_bytes = uint32_t{channels} * (bits / 8u);
    std::array<uint8_t, 44> header{};
    uint8_t* p = header.data();

    std::memcpy(p, "RIFF", 4);
    StoreLe32(p + 4, 36 + data_bytes);
    std::memcpy(p + 8, "WAVEfmt ", 8);
    StoreLe32(p + 16, 16);
    StoreLe16(p + 20, format_tag);
    StoreLe16(p + 22, channels);
    StoreLe32(p + 24, rate);
    StoreLe32(p + 28, rate * frame_bytes);
    StoreLe16(p + 32, static_cast<uint16_t>(frame_bytes));
    StoreLe16(p + 34, bits);
    std::memcpy(p + 36, "data", 4);
    StoreLe32(p + 40, data_bytes);

    return header;
}

// A WAV file of `samples`: 16-bit PCM, `channels` channels interleaved, at `rate` frames a second. `samples` can be up
// to kMaxWavDataBytes bytes long.
inline std::vector<uint8_t> WavFile(std::span<const int16_t> samples, uint16_t channels, uint32_t rate)
{
    const auto data_bytes = static_cast<uint32_t>(samples.size() * 2);
    std::vector<uint8_t> file(44 + std::size_t{data_bytes});
    const std::array<uint8_t, 44> header = WavHeader(kWavPcm, channels, rate, 16, data_bytes);
    std::memcpy(file.data(), header.data(), header.size());

    uint8_t* samples_start = file.data() + header.size();
    for (std::size_t i = 0; i < samples.size(); i++)
    {
        StoreLe16(samples_start + 2 * i, static_cast<uint16_t>(samples[i]));
    }

    return file;
}

// The format of the samples of a WAV file, from its fmt chunk.
struct WavFormat
{
    uint16_t channels = 0;
    uint32_t rate = 0;     // frames per second
    uint16_t block = 0;    // bytes per frame: one sample of each channel
    uint16_t bits = 0;     // bits per sample
    bool floating = false; // IEEE float samples, or else PCM
    std::size_t width = 0; // bytes per sample
};

// The chunks of a WAV file that its samples come from: the format, and the bytes of the data chunk and of the smpl
// chunk. The spans point into the file's bytes.
struct WavChunks
{
    WavFormat format;
    std::span<const uint8_t> data;
    std::optional<std::span<const uint8_t>> smpl; // nothing when the file has no smpl chunk
};

// Reads the chunks of a WAV file whose samples ReadWav reads: WAVE_FORMAT_PCM with 1 to 32 bits per sample,
// WAVE_FORMAT_IEEE_FLOAT with 32 or 64, or WAVE_FORMAT_EXTENSIBLE with either subtype. The first chunk of each kind
// counts. The size of the RIFF chunk can be wrong: the chunks end at the end of the RIFF chunk or at the end of
// `bytes`, whichever comes first. A size too small for the form type counts as unknown. The last chunk may have no pad
// byte. Throws FormatError, with the reason as its message, for a file that isn't a RIFF WAVE file, a chunk that runs
// past the end, a missing fmt or data chunk, another format, no channels, a rate of 0, and a block size that doesn't
// fit the format.
WavChunks ReadWavChunks(std::span<const uint8_t> bytes);

// The samples of a WAV file as 16-bit channels, with its rate and its loop, and what the file contained.
struct WavContents
{
    std::vector<std::vector<int16_t>> channels; // one or more channels of the same length
    bool loop = false;                          // only when loop_start < loop_end
    uint32_t loop_start = 0;                    // the first sample of the loop
    uint32_t loop_end = 0;                      // one past the last sample of the loop
    uint32_t rate = 0;                          // samples per second
    uint16_t bits = 16;                         // bits per sample in the file
    bool floating = false;                      // floating-point samples
    uint32_t loops = 0;                         // the loops in the smpl chunk
    bool loop_forward = true;                   // the first loop plays forward
    bool loop_endless = true;                   // the first loop repeats without end
    std::size_t dropped = 0;                    // the bytes at the end of the data chunk that don't form a whole frame
    std::size_t inexact = 0; // the samples whose 16-bit value isn't the value in the file: rounded, clamped or NaN
};

// Reads a WAV file whose chunks ReadWavChunks reads, and throws as it does. Each sample becomes 16 bits. An 8-bit
// sample is unsigned, and becomes the high byte. A deeper sample rounds to the nearest 16-bit value, half up. A
// floating-point sample scales by 32,768 and rounds half away from zero. Both clamp to the 16-bit range. NaN becomes 0.
// The first loop of a smpl chunk becomes the loop, from its start to the sample after its last, when it is within the
// samples.
WavContents ReadWav(std::span<const uint8_t> bytes);

} // namespace xsflib
