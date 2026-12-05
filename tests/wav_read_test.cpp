// SPDX-License-Identifier: MIT

// Checks the reader of WAV files (ReadWav in xsflib/wav.h). The tests build their files from the RIFF and WAVE
// specifications, and expect the samples that those call for. The files of both WAV writers, xsflib's and
// seqlib::WavFile, read back with their channels, their rate and their loop.

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "seqlib/pcm.h"
#include "seqlib/wav.h"

#include "xsflib/binary.h"
#include "xsflib/testing/check.h"
#include "xsflib/wav.h"

using xsflib::FormatError;
using xsflib::ReadWav;
using xsflib::WavContents;
using xsflib::testing::ErrorOf;

namespace
{

// Appends `value` to `out` in `bytes` little-endian bytes. Bytes past the eight bytes of the value are 0.
void Append(std::vector<uint8_t>& out, uint64_t value, std::size_t bytes)
{
    for (std::size_t i = 0; i < bytes; i++)
    {
        out.push_back(i < 8 ? static_cast<uint8_t>(value >> (8 * i)) : 0);
    }
}

// A RIFF WAVE file of `chunks`, each an ID and its data, with a pad byte after a chunk of odd size, and the size of the
// RIFF chunk that they add up to.
std::vector<uint8_t> Riff(const std::vector<std::pair<std::string, std::vector<uint8_t>>>& chunks)
{
    std::vector<uint8_t> body = {'W', 'A', 'V', 'E'};
    for (const auto& [id, data] : chunks)
    {
        body.insert(body.end(), id.begin(), id.end());
        Append(body, data.size(), 4);
        body.insert(body.end(), data.begin(), data.end());
        if (data.size() % 2 != 0)
        {
            body.push_back(0);
        }
    }

    std::vector<uint8_t> file = {'R', 'I', 'F', 'F'};
    Append(file, body.size(), 4);
    file.insert(file.end(), body.begin(), body.end());

    return file;
}

// The data of a fmt chunk: the format tag, the channels, the rate, the size of a block and the bits per sample.
std::vector<uint8_t> Format(uint16_t tag, uint16_t channels, uint32_t rate, uint16_t block, uint16_t bits)
{
    std::vector<uint8_t> format;
    Append(format, tag, 2);
    Append(format, channels, 2);
    Append(format, rate, 4);
    Append(format, uint64_t{rate} * block, 4);
    Append(format, block, 2);
    Append(format, bits, 2);

    return format;
}

// The data of a WAVE_FORMAT_EXTENSIBLE fmt chunk whose subtype GUID starts with `subtype`.
std::vector<uint8_t> Extensible(uint16_t subtype, uint16_t channels, uint32_t rate, uint16_t block, uint16_t bits)
{
    std::vector<uint8_t> format = Format(0xFFFE, channels, rate, block, bits);
    Append(format, 22, 2);
    Append(format, bits, 2);
    Append(format, 0, 4);
    Append(format, subtype, 2);
    format.insert(format.end(), {0x00, 0x00, 0x00, 0x00, 0x10, 0x00, 0x80, 0x00, 0x00, 0xAA, 0x00, 0x38, 0x9B, 0x71});

    return format;
}

// The data of a smpl chunk with `loops`, each a type, a first sample, a last sample and a number of plays.
std::vector<uint8_t> Sampler(const std::vector<std::array<uint32_t, 4>>& loops)
{
    std::vector<uint8_t> sampler;
    Append(sampler, 0, 28);
    Append(sampler, loops.size(), 4);
    Append(sampler, 0, 4);
    for (const std::array<uint32_t, 4>& loop : loops)
    {
        Append(sampler, 0, 4);
        Append(sampler, loop[0], 4);
        Append(sampler, loop[1], 4);
        Append(sampler, loop[2], 4);
        Append(sampler, 0, 4);
        Append(sampler, loop[3], 4);
    }

    return sampler;
}

// The bytes of `values`, each a float or a double.
template <typename Real>
std::vector<uint8_t> Reals(const std::vector<Real>& values)
{
    std::vector<uint8_t> bytes;
    for (const Real value : values)
    {
        const auto bits = std::bit_cast<std::conditional_t<sizeof(Real) == 4, uint32_t, uint64_t>>(value);
        Append(bytes, bits, sizeof(Real));
    }

    return bytes;
}

// The one channel that `file` contains, or nothing when it contains several.
std::vector<int16_t> Mono(const std::vector<uint8_t>& file)
{
    const WavContents contents = ReadWav(file);

    return contents.channels.size() == 1 ? contents.channels[0] : std::vector<int16_t>{};
}

// The files that seqlib::WavFile writes read back with their channels, their rate and their loop. So does a stereo
// file of xsflib's WavFile.
void TestReadWrittenFiles()
{
    seqlib::Pcm mono;
    mono.channels.resize(1);
    for (int i = 0; i < 100; i++)
    {
        mono.channels[0].push_back(static_cast<int16_t>(-32768 + i * 655));
    }
    seqlib::Pcm stereo;
    stereo.channels = {{1, 2, 3, 4}, {-1, -2, -3, -4}};
    stereo.loop = true;
    stereo.loop_start = 1;
    stereo.loop_end = 4;
    seqlib::Pcm three = stereo;
    three.channels.push_back({7, 8, 9, 10});

    for (const seqlib::Pcm& pcm : {mono, stereo, three})
    {
        const std::string name = std::to_string(pcm.channels.size()) + " channels";
        const WavContents contents = ReadWav(seqlib::WavFile(pcm, 44100));

        xsflib::testing::Check(contents.channels == pcm.channels && contents.rate == 44100, name + ": samples");
        xsflib::testing::Check(contents.loop == pcm.loop && contents.loop_start == pcm.loop_start, name + ": loop");
        xsflib::testing::Check(contents.loop_end == pcm.loop_end && contents.loops == (pcm.loop ? 1u : 0u),
                               name + ": loop end");
        xsflib::testing::Check(contents.bits == 16 && !contents.floating && contents.loop_forward &&
                                   contents.loop_endless && contents.dropped == 0,
                               name + ": format");
    }

    const std::vector<int16_t> kFrames = {1, -1, 2, -2, 3, -3};
    const WavContents interleaved = ReadWav(xsflib::WavFile(kFrames, 2, 32000));

    XSFLIB_CHECK((interleaved.channels == std::vector<std::vector<int16_t>>{{1, 2, 3}, {-1, -2, -3}}));
    XSFLIB_CHECK(interleaved.rate == 32000 && !interleaved.loop);
}

// Samples of 8, 12, 24 and 32 bits, and of 32-bit and 64-bit floating point, become 16 bits. An 8-bit sample is
// unsigned, and a deeper one rounds half up. Floating point scales by 32,768, rounds half away from zero and clamps.
// The subtypes of the extensible form give the same samples, channel by channel.
void TestSampleFormats()
{
    const std::vector<uint8_t> eight = Riff({{"fmt ", Format(1, 1, 8000, 1, 8)}, {"data", {0, 128, 255, 1}}});
    const std::vector<uint8_t> twelve = Riff({{"fmt ", Format(1, 1, 8000, 2, 12)}, {"data", {0x30, 0x12}}});
    const std::vector<uint8_t> kDeepSamples = {0xFF, 0xFF, 0x7F, 0x00, 0x00, 0x80, 0x80, 0x00, 0x00,
                                               0x7F, 0x00, 0x00, 0x80, 0xFF, 0xFF, 0x7F, 0xFF, 0xFF};
    const std::vector<uint8_t> deep = Riff({{"fmt ", Format(1, 1, 8000, 3, 24)}, {"data", kDeepSamples}});
    std::vector<uint8_t> words;
    for (const uint32_t word : {0x7FFFFFFFu, 0x80000000u, 0x00008000u, 0x00007FFFu, 0x12345678u})
    {
        Append(words, word, 4);
    }
    const std::vector<uint8_t> wide = Riff({{"fmt ", Format(1, 1, 8000, 4, 32)}, {"data", words}});
    const float kNan = std::numeric_limits<float>::quiet_NaN();
    const std::vector<float> kSingles = {0.5f, -1.0f, 1.0f, 2.0f, kNan, 1.0f / 65536.0f, -1.0f / 65536.0f};
    const std::vector<uint8_t> single = Riff({{"fmt ", Format(3, 1, 8000, 4, 32)}, {"data", Reals(kSingles)}});
    const std::vector<uint8_t> twice =
        Riff({{"fmt ", Format(3, 1, 8000, 8, 64)}, {"data", Reals(std::vector<double>{0.25, -0.5})}});
    const std::vector<uint8_t> kFrames = {0x00, 0x01, 0x00, 0x80, 0xFF, 0xFF, 0x00, 0x02, 0x00, 0x00, 0x00, 0x80};
    const std::vector<uint8_t> extensible = Riff({{"fmt ", Extensible(1, 2, 8000, 6, 24)}, {"data", kFrames}});
    const std::vector<uint8_t> extensible_float =
        Riff({{"fmt ", Extensible(3, 1, 8000, 4, 32)}, {"data", Reals(std::vector<float>{-0.25f})}});

    const WavContents stereo = ReadWav(extensible);

    XSFLIB_CHECK((Mono(eight) == std::vector<int16_t>{-32768, 0, 32512, -32512}));
    XSFLIB_CHECK((Mono(twelve) == std::vector<int16_t>{0x1230}));
    XSFLIB_CHECK((Mono(deep) == std::vector<int16_t>{32767, -32768, 1, 0, 0, -1}));
    XSFLIB_CHECK((Mono(wide) == std::vector<int16_t>{32767, -32768, 1, 0, 0x1234}));
    XSFLIB_CHECK((Mono(single) == std::vector<int16_t>{16384, -32768, 32767, 32767, 0, 1, -1}));
    XSFLIB_CHECK((Mono(twice) == std::vector<int16_t>{8192, -16384}));
    XSFLIB_CHECK((stereo.channels == std::vector<std::vector<int16_t>>{{1, 2}, {0, -32768}}));
    XSFLIB_CHECK(stereo.bits == 24 && !stereo.floating && ReadWav(single).floating);
    XSFLIB_CHECK((Mono(extensible_float) == std::vector<int16_t>{-8192}));
}

// A sample whose 16-bit value isn't the value in the file counts as inexact: a deeper PCM sample with low bits set, and
// a floating-point sample that rounds, clamps or is NaN. 8-bit, 12-bit and 16-bit samples are exact.
void TestInexactSamples()
{
    const std::vector<uint8_t> eight = Riff({{"fmt ", Format(1, 1, 8000, 1, 8)}, {"data", {0, 128, 255, 1}}});
    const std::vector<uint8_t> twelve = Riff({{"fmt ", Format(1, 1, 8000, 2, 12)}, {"data", {0x30, 0x12}}});
    const std::vector<uint8_t> sixteen =
        Riff({{"fmt ", Format(1, 1, 8000, 2, 16)}, {"data", {0x34, 0x12, 0xFF, 0xFF}}});
    const std::vector<uint8_t> kDeepSamples = {0xFF, 0xFF, 0x7F, 0x00, 0x00, 0x80, 0x80, 0x00, 0x00,
                                               0x7F, 0x00, 0x00, 0x80, 0xFF, 0xFF, 0x00, 0x01, 0x00};
    const std::vector<uint8_t> deep = Riff({{"fmt ", Format(1, 1, 8000, 3, 24)}, {"data", kDeepSamples}});
    const float kNan = std::numeric_limits<float>::quiet_NaN();
    const std::vector<float> kSingles = {0.5f, -1.0f, 1.0f, 2.0f, kNan, 1.0f / 65536.0f, 3.0f / 32768.0f};
    const std::vector<uint8_t> single = Riff({{"fmt ", Format(3, 1, 8000, 4, 32)}, {"data", Reals(kSingles)}});

    const std::size_t deep_inexact = ReadWav(deep).inexact;
    const std::size_t single_inexact = ReadWav(single).inexact;

    XSFLIB_CHECK(ReadWav(eight).inexact == 0 && ReadWav(twelve).inexact == 0);
    XSFLIB_CHECK(ReadWav(sixteen).inexact == 0);
    XSFLIB_CHECK(deep_inexact == 4);
    XSFLIB_CHECK(single_inexact == 4);
}

// The chunks end at the end of the RIFF chunk or at the end of the file. A size too small for the form type counts as
// unknown. Other chunks are skipped, with their pad bytes, and only the first chunk of each kind counts. The last chunk
// may have no pad byte. A data chunk can be empty. Bytes that don't form a whole frame are dropped.
void TestChunks()
{
    const std::vector<uint8_t> file =
        Riff({{"LIST", {1, 2, 3}}, {"fmt ", Format(1, 1, 8000, 2, 16)}, {"data", {1, 0, 2, 0}}});
    std::vector<uint8_t> large = file;
    large[4] = 0xFF; // bytes 4 and 5: the low half of the RIFF size
    large[5] = 0xFF;
    std::vector<uint8_t> unknown = file;
    unknown[4] = 0; // bytes 4 and 5: the low half of the RIFF size
    unknown[5] = 0;
    std::vector<uint8_t> trailing = file;
    trailing.insert(trailing.end(), {'J', 'U', 'N', 'K', 0xFF, 0x00, 0x00, 0x00});
    const std::vector<uint8_t> twice = Riff({{"fmt ", Format(1, 1, 8000, 2, 16)},
                                             {"data", {1, 0, 2, 0}},
                                             {"fmt ", Format(1, 2, 8000, 4, 16)},
                                             {"data", {9, 0}}});
    std::vector<uint8_t> unpadded = Riff({{"fmt ", Format(1, 1, 8000, 1, 8)}, {"data", {128, 129, 130}}});
    unpadded.pop_back();
    const std::vector<uint8_t> empty = Riff({{"fmt ", Format(1, 1, 8000, 2, 16)}, {"data", {}}});
    const std::vector<uint8_t> partial = Riff({{"fmt ", Format(1, 2, 8000, 4, 16)}, {"data", {1, 0, 2, 0, 3, 0}}});

    const WavContents silent = ReadWav(empty);
    const WavContents uneven = ReadWav(partial);

    for (const std::vector<uint8_t>& bytes : {file, large, unknown, trailing, twice})
    {
        XSFLIB_CHECK((Mono(bytes) == std::vector<int16_t>{1, 2}));
    }
    XSFLIB_CHECK((Mono(unpadded) == std::vector<int16_t>{0, 256, 512}));
    XSFLIB_CHECK(silent.channels.size() == 1 && silent.channels[0].empty() && silent.dropped == 0);
    XSFLIB_CHECK((uneven.channels == std::vector<std::vector<int16_t>>{{1}, {2}}) && uneven.dropped == 2);
}

// ReadWavChunks gives the format of the fmt chunk, the subtype's in the extensible form, and the bytes of the first
// data chunk and of the smpl chunk, without decoding them.
void TestReadChunks()
{
    const std::vector<uint8_t> sampler = Sampler({{0, 1, 2, 0}});
    const std::vector<uint8_t> plain = Riff({{"fmt ", Format(1, 2, 8000, 6, 24)}, {"data", {1, 2, 3, 4, 5, 6, 7}}});
    const std::vector<uint8_t> looped =
        Riff({{"fmt ", Extensible(3, 1, 44100, 8, 64)}, {"smpl", sampler}, {"data", {9, 9, 9, 9, 9, 9, 9, 9}}});

    const xsflib::WavChunks chunks = xsflib::ReadWavChunks(plain);
    const xsflib::WavChunks float_chunks = xsflib::ReadWavChunks(looped);

    XSFLIB_CHECK(chunks.format.channels == 2 && chunks.format.rate == 8000 && chunks.format.block == 6);
    XSFLIB_CHECK(chunks.format.bits == 24 && chunks.format.width == 3 && !chunks.format.floating);
    XSFLIB_CHECK(
        (std::vector<uint8_t>(chunks.data.begin(), chunks.data.end()) == std::vector<uint8_t>{1, 2, 3, 4, 5, 6, 7}));
    XSFLIB_CHECK(!chunks.smpl);
    XSFLIB_CHECK(float_chunks.format.floating && float_chunks.format.width == 8 && float_chunks.data.size() == 8);
    XSFLIB_CHECK(float_chunks.smpl && float_chunks.smpl->size() == sampler.size());
}

// A file that isn't a WAV file, a chunk past the end, a missing or short fmt chunk, a missing data chunk, another
// format, no channels, a rate of 0, a block that doesn't fit the format, and an extensible form that is short or has
// another subtype are refused. A short fmt chunk is refused even when the bytes after it would complete it.
void TestRefusals()
{
    const auto refused = [](const std::vector<uint8_t>& bytes)
    {
        return !ErrorOf<FormatError>([&] { ReadWav(bytes); }).empty();
    };

    const std::vector<uint8_t> kData = {0, 0, 0, 0};
    std::vector<uint8_t> avi = Riff({{"fmt ", Format(1, 1, 8000, 2, 16)}, {"data", kData}});
    std::memcpy(avi.data() + 8, "AVI ", 4);
    std::vector<uint8_t> past = Riff({{"fmt ", Format(1, 1, 8000, 2, 16)}, {"data", kData}});
    past.resize(past.size() - 1);
    std::vector<uint8_t> short_format = Format(1, 1, 8000, 2, 16);
    short_format.resize(14);
    const std::string kCompleting = {'\x10', '\x00', 'x', 'x'};
    std::vector<uint8_t> other_guid = Extensible(1, 1, 8000, 2, 16);
    other_guid[26] = 0x21; // bytes 26 and 27: the third and fourth bytes of the subtype GUID
    other_guid[27] = 0x07;

    XSFLIB_CHECK(refused({}) && refused(avi) && refused(past));
    XSFLIB_CHECK(refused(Riff({{"data", kData}})) && refused(Riff({{"fmt ", short_format}, {"data", kData}})));
    XSFLIB_CHECK(refused(Riff({{"fmt ", short_format}, {kCompleting, {}}, {"data", kData}})));
    XSFLIB_CHECK(refused(Riff({{"fmt ", Format(1, 1, 8000, 2, 16)}})));
    XSFLIB_CHECK(refused(Riff({{"fmt ", Format(2, 1, 8000, 2, 16)}, {"data", kData}})));
    XSFLIB_CHECK(refused(Riff({{"fmt ", Format(1, 0, 8000, 2, 16)}, {"data", kData}})));
    XSFLIB_CHECK(refused(Riff({{"fmt ", Format(1, 1, 0, 2, 16)}, {"data", kData}})));
    XSFLIB_CHECK(refused(Riff({{"fmt ", Format(1, 2, 8000, 3, 8)}, {"data", kData}})));
    XSFLIB_CHECK(refused(Riff({{"fmt ", Format(1, 1, 8000, 2, 24)}, {"data", kData}})));
    XSFLIB_CHECK(refused(Riff({{"fmt ", Format(3, 1, 8000, 2, 16)}, {"data", kData}})));
    XSFLIB_CHECK(refused(Riff({{"fmt ", Format(3, 1, 8000, 4, 24)}, {"data", kData}})));
    XSFLIB_CHECK(refused(Riff({{"fmt ", Format(0xFFFE, 1, 8000, 2, 16)}, {"data", kData}})));
    XSFLIB_CHECK(refused(Riff({{"fmt ", Extensible(2, 1, 8000, 2, 16)}, {"data", kData}})));
    XSFLIB_CHECK(refused(Riff({{"fmt ", other_guid}, {"data", kData}})));
    XSFLIB_CHECK(!refused(Riff({{"fmt ", Format(1, 1, 8000, 2, 16)}, {kCompleting, {}}, {"data", kData}})));
}

// The reason is the message of the error, with no offset.
void TestRefusalMessages()
{
    const std::vector<uint8_t> kData = {0, 0, 0, 0};

    const std::string not_wav = ErrorOf<FormatError>([&] { ReadWav(kData); });
    const std::string other_format =
        ErrorOf<FormatError>([&] { ReadWav(Riff({{"fmt ", Format(2, 1, 8000, 2, 16)}, {"data", kData}})); });

    XSFLIB_CHECK(not_wav == "not a RIFF WAVE file");
    XSFLIB_CHECK(other_format == "format 2 isn't PCM or IEEE float");
}

// The first loop of the smpl chunk becomes the loop, with its type and plays. A loop past the samples is ignored. A
// chunk without loops gives none, and so does a chunk too short for its header or for its first loop.
void TestLoops()
{
    const auto read = [](const std::vector<uint8_t>& sampler)
    {
        return ReadWav(
            Riff({{"fmt ", Format(1, 1, 8000, 1, 8)}, {"smpl", sampler}, {"data", std::vector<uint8_t>(16, 128)}}));
    };

    std::vector<uint8_t> short_header(32, 0);
    short_header[28] = 1;
    std::vector<uint8_t> short_loop = Sampler({});
    short_loop[28] = 1;

    const WavContents forward = read(Sampler({{0, 2, 5, 0}}));
    const WavContents bouncing = read(Sampler({{1, 0, 15, 3}, {0, 1, 2, 0}}));
    const WavContents past = read(Sampler({{0, 2, 16, 0}}));
    const WavContents none = read(Sampler({}));
    const WavContents headless = read(short_header);
    const WavContents loopless = read(short_loop);

    XSFLIB_CHECK(forward.loop && forward.loop_start == 2 && forward.loop_end == 6);
    XSFLIB_CHECK(forward.loops == 1 && forward.loop_forward && forward.loop_endless);
    XSFLIB_CHECK(bouncing.loop && bouncing.loop_start == 0 && bouncing.loop_end == 16);
    XSFLIB_CHECK(bouncing.loops == 2 && !bouncing.loop_forward && !bouncing.loop_endless);
    XSFLIB_CHECK(!past.loop && past.loops == 1);
    XSFLIB_CHECK(!none.loop && none.loops == 0 && !headless.loop && headless.loops == 0);
    XSFLIB_CHECK(!loopless.loop && loopless.loops == 1 && loopless.loop_forward && loopless.loop_endless);
}

} // namespace

int main()
{
    const auto tests = []
    {
        TestReadWrittenFiles();
        TestSampleFormats();
        TestInexactSamples();
        TestChunks();
        TestReadChunks();
        TestRefusals();
        TestRefusalMessages();
        TestLoops();
    };

    return xsflib::testing::RunTest("wav_read", tests);
}
