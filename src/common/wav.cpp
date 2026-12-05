// SPDX-License-Identifier: MIT

// The reader of WAV files (see wav.h). It has a file of its own. A program that reads no WAV file then links none of
// this code.

#include "xsflib/wav.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <optional>
#include <string>
#include <string_view>

#include "wav_format.h"
#include "xsflib/binary.h"
#include "xsflib/bytes.h"

namespace xsflib
{

using detail::kExtensibleFormatSize;
using detail::kPcmFormatSize;
using detail::kSubtypeTail;
using detail::kWavExtensible;

namespace
{

// The offsets in the smpl chunk of the number of loops and of the first loop. Each loop is kLoopSize bytes: an
// identifier, a type, the first sample, the last sample, a fraction and a number of plays.
constexpr std::size_t kLoopCount = 28;
constexpr std::size_t kLoops = 36;
constexpr std::size_t kLoopSize = 24;

// A chunk of a RIFF form: its ID, and where its data starts and how long it is.
struct Chunk
{
    std::string id;
    std::size_t start = 0;
    std::size_t size = 0;
};

// The chunks of the RIFF form in `bytes`, after its form type, up to `end`. The last chunk may have no pad byte. Throws
// FormatError for a chunk that runs past `end`.
std::vector<Chunk> ChunksOf(std::span<const uint8_t> bytes, std::size_t end)
{
    std::vector<Chunk> chunks;
    std::size_t at = 12;
    while (at + 8 <= end)
    {
        const Chunk chunk{std::string(bytes.begin() + static_cast<std::ptrdiff_t>(at),
                                      bytes.begin() + static_cast<std::ptrdiff_t>(at + 4)),
                          at + 8, LoadLe32(bytes.data() + at + 4)};
        if (chunk.size > end - chunk.start)
        {
            throw FormatError("chunk " + chunk.id + " runs past the end of the file");
        }

        chunks.push_back(chunk);
        at = chunk.start + chunk.size + chunk.size % 2;
    }

    return chunks;
}

// The first chunk in `chunks` with the ID `id`, if any.
std::optional<Chunk> FirstChunk(const std::vector<Chunk>& chunks, std::string_view id)
{
    for (const Chunk& chunk : chunks)
    {
        if (chunk.id == id)
        {
            return chunk;
        }
    }

    return std::nullopt;
}

// Whether the samples of `format` fit their width. A floating-point sample has 32 or 64 bits, in 4 or 8 bytes. A PCM
// sample has 1 to 32 bits, in the fewest bytes that contain them.
bool SamplesFit(const WavFormat& format)
{
    if (format.floating)
    {
        return (format.width == 4 || format.width == 8) && format.bits == format.width * 8;
    }

    return format.width >= 1 && format.width <= 4 && format.bits >= 1 && (format.bits + 7u) / 8u == format.width;
}

// Reads the fmt chunk `fmt` in `bytes`. The chunk contains 16 bytes or more. In the extensible form, the subtype sets
// the format. Throws FormatError for a format other than PCM and IEEE float, no channels, a rate of 0, and a block that
// doesn't fit the format.
WavFormat ReadFormat(std::span<const uint8_t> bytes, const Chunk& fmt)
{
    const uint8_t* f = bytes.data() + fmt.start;
    uint16_t tag = LoadLe16(f);
    WavFormat format;
    format.channels = LoadLe16(f + 2);
    format.rate = LoadLe32(f + 4);
    format.block = LoadLe16(f + 12);
    format.bits = LoadLe16(f + 14);

    if (tag == kWavExtensible)
    {
        if (fmt.size < kExtensibleFormatSize || std::memcmp(f + 26, kSubtypeTail.data(), kSubtypeTail.size()) != 0)
        {
            throw FormatError("an extensible format without a subtype of PCM or IEEE float");
        }
        tag = LoadLe16(f + 24);
    }

    format.floating = tag == kWavFloat;
    if (tag != kWavPcm && !format.floating)
    {
        throw FormatError("format " + std::to_string(tag) + " isn't PCM or IEEE float");
    }
    if (format.channels == 0 || format.rate == 0)
    {
        throw FormatError("no channels, or a rate of 0");
    }

    format.width = format.block % format.channels == 0 ? format.block / format.channels : 0;
    if (!SamplesFit(format))
    {
        throw FormatError("a block of " + std::to_string(format.block) + " bytes for " +
                          std::to_string(format.channels) + " channels of " + std::to_string(format.bits) + " bits");
    }

    return format;
}

// The PCM sample of `width` bytes at `p`, 1 to 4, as 16 bits. An 8-bit sample is unsigned. A deeper one is signed, and
// rounds to 16 bits half up. A sample that rounds counts in `inexact`.
int16_t PcmSample(const uint8_t* p, std::size_t width, std::size_t& inexact)
{
    if (width == 1)
    {
        return static_cast<int16_t>((p[0] - 128) * 256);
    }

    int64_t value = static_cast<int8_t>(p[width - 1]);
    for (std::size_t i = width - 1; i > 0; i--)
    {
        value = value * 256 + p[i - 1];
    }
    if (width > 2)
    {
        const int shift = static_cast<int>(width - 2) * 8;
        inexact += (value & ((int64_t{1} << shift) - 1)) != 0;
        value = (value + (int64_t{1} << (shift - 1))) >> shift;
    }

    return static_cast<int16_t>(std::min<int64_t>(value, 32767));
}

// The floating-point sample of `width` bytes at `p`, 4 or 8, as 16 bits. It scales by 32,768, rounds half away from
// zero and clamps. NaN becomes 0. A sample that rounds, clamps or is NaN counts in `inexact`.
int16_t FloatSample(const uint8_t* p, std::size_t width, std::size_t& inexact)
{
    double value = 0.0;
    if (width == 4)
    {
        value = std::bit_cast<float>(LoadLe32(p));
    }
    else
    {
        value = std::bit_cast<double>(LoadLe64(p));
    }
    if (std::isnan(value))
    {
        ++inexact;
        return 0;
    }

    const double scaled = value * 32768.0;
    const long rounded = std::lround(std::clamp(scaled, -32768.0, 32767.0));
    inexact += static_cast<double>(rounded) != scaled;

    return static_cast<int16_t>(rounded);
}

// Reads the smpl chunk `smpl` into `contents`: the number of loops, and the type and the number of plays of the first
// loop. That loop becomes the loop of `contents` when it is within the `frames` frames. The chunk stores the last
// sample of a loop. `loop_end` is the sample after it. A chunk too short to contain the number of loops sets nothing.
// One too short to contain the first loop sets only the number of loops.
void ReadLoop(std::span<const uint8_t> smpl, std::size_t frames, WavContents& contents)
{
    if (smpl.size() < kLoops)
    {
        return;
    }

    const uint8_t* s = smpl.data();
    contents.loops = LoadLe32(s + kLoopCount);
    if (contents.loops == 0 || smpl.size() < kLoops + kLoopSize)
    {
        return;
    }

    const uint8_t* loop = s + kLoops;
    contents.loop_forward = LoadLe32(loop + 4) == 0;
    contents.loop_endless = LoadLe32(loop + 20) == 0;
    const uint32_t first = LoadLe32(loop + 8);
    const uint32_t last = LoadLe32(loop + 12);
    if (first <= last && last < frames)
    {
        contents.loop = true;
        contents.loop_start = first;
        contents.loop_end = last + 1;
    }
}

// The bytes of `chunk` in `bytes`.
std::span<const uint8_t> BytesOf(std::span<const uint8_t> bytes, const Chunk& chunk)
{
    return bytes.subspan(chunk.start, chunk.size);
}

} // namespace

WavChunks ReadWavChunks(std::span<const uint8_t> bytes)
{
    // The RIFF form, and the first chunk of each kind. The size of the form can be wrong. A size too small for the form
    // type counts as unknown.
    if (bytes.size() < 12 || std::memcmp(bytes.data(), "RIFF", 4) != 0 || std::memcmp(bytes.data() + 8, "WAVE", 4) != 0)
    {
        throw FormatError("not a RIFF WAVE file");
    }
    const uint32_t form = LoadLe32(bytes.data() + 4);
    const std::size_t end = form < 4 ? bytes.size() : std::min<std::size_t>(bytes.size(), std::size_t{form} + 8);
    const std::vector<Chunk> chunks = ChunksOf(bytes, end);
    const std::optional<Chunk> fmt = FirstChunk(chunks, "fmt ");
    const std::optional<Chunk> data = FirstChunk(chunks, "data");
    const std::optional<Chunk> smpl = FirstChunk(chunks, "smpl");

    if (!fmt || fmt->size < kPcmFormatSize)
    {
        throw FormatError("no fmt chunk of 16 bytes or more");
    }
    WavChunks parts;
    parts.format = ReadFormat(bytes, *fmt);
    if (!data)
    {
        throw FormatError("no data chunk");
    }
    parts.data = BytesOf(bytes, *data);
    if (smpl)
    {
        parts.smpl = BytesOf(bytes, *smpl);
    }

    return parts;
}

WavContents ReadWav(std::span<const uint8_t> bytes)
{
    const WavChunks parts = ReadWavChunks(bytes);
    const WavFormat& format = parts.format;
    WavContents contents;
    contents.rate = format.rate;
    contents.bits = format.bits;
    contents.floating = format.floating;

    // The samples. Bytes that don't form a whole frame are dropped.
    const std::size_t frames = parts.data.size() / format.block;
    contents.dropped = parts.data.size() % format.block;
    contents.channels.assign(format.channels, std::vector<int16_t>(frames));
    const auto sample = format.floating ? FloatSample : PcmSample;
    for (std::size_t frame = 0; frame < frames; frame++)
    {
        for (std::size_t channel = 0; channel < format.channels; channel++)
        {
            const uint8_t* p = parts.data.data() + frame * format.block + channel * format.width;
            contents.channels[channel][frame] = sample(p, format.width, contents.inexact);
        }
    }

    if (parts.smpl)
    {
        ReadLoop(*parts.smpl, frames, contents);
    }

    return contents;
}

} // namespace xsflib
