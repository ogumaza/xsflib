// SPDX-License-Identifier: MIT

// Tests the play tools' frame (xsflib/cli/play.h) with a stand-in player: a render to WAV with --raw and with the
// settings' defaults, --info, a library among the inputs, a folder, bad arguments, and a rate that depends on the set.
// The checks look at exit codes and the files written. DescribeChunks describes a set of memory chunks and files.

#include "xsflib/cli/play.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <ios>
#include <string>
#include <vector>

#include "xsflib/files.h"
#include "xsflib/player/playback.h"
#include "xsflib/psf/psf.h"
#include "xsflib/testing/check.h"
#include "xsflib/testing/command_line.h"
#include "xsflib/testing/temp_folder.h"

using xsflib::testing::Check;
namespace fs = std::filesystem;

namespace
{

// A set of memory chunks and files, for DescribeChunks.
struct ChunkSet
{
    std::vector<int> memory{1, 2, 3};
    std::vector<int> files{4, 5};
};

// The files that a stand-in set loads.
struct StandInSet
{
    std::vector<std::string> sources;
};

// A player that plays one second of a steady level from any file it can read. Its sound starts at once.
class StandInPlayer
{
public:
    enum class State
    {
        kIdle,
        kPlaying,
        kFinished,
        kError,
    };

    static constexpr int kSampleRate = 1000;
    static constexpr xsflib::player::LengthOrigin kLengthOrigin = xsflib::player::LengthOrigin::kBoot;

    bool Load(const std::string& path, const xsflib::psf::FileReader& reader)
    {
        std::vector<uint8_t> data;
        if (!reader(path, data))
        {
            error_ = path + ": can't read the file";
            return false;
        }

        set_.sources = {path};
        tags_["length"] = "1";

        return true;
    }

    bool Start()
    {
        state_ = State::kPlaying;

        return true;
    }

    std::size_t Render(int16_t* out, std::size_t frames)
    {
        std::fill(out, out + 2 * frames, int16_t{1000});

        return frames;
    }

    long long LengthMs() const
    {
        return 1000;
    }

    long long FadeMs() const
    {
        return 0;
    }

    double Volume() const
    {
        return 1.0;
    }

    State GetState() const
    {
        return state_;
    }

    uint64_t FinishedFrame() const
    {
        return 0;
    }

    const xsflib::psf::Tags& GetTags() const
    {
        return tags_;
    }

    const std::string& Error() const
    {
        return error_;
    }

    const StandInSet& GetLoadedSet() const
    {
        return set_;
    }

private:
    State state_ = State::kIdle;
    StandInSet set_;
    xsflib::psf::Tags tags_;
    std::string error_;
};

// A stand-in whose rate depends on the set: 2,000 Hz once it starts.
class SetRatePlayer : public StandInPlayer
{
public:
    static constexpr int kSampleRate = 0;

    int SampleRate() const
    {
        return GetState() == State::kIdle ? 1000 : 2000;
    }
};

// Runs a stand-in's play tool with `args` and returns its exit code.
template <typename Player = StandInPlayer>
int RunWith(const std::vector<std::string>& args)
{
    xsflib::cli::PlayTool<Player> tool;
    tool.name = "testplay";
    tool.version = "1.0.0";
    tool.description = "Renders test files.\n";
    tool.library_extension = ".testlib";
    tool.mini_extension = ".minitest";
    tool.a_file = "a test file";
    tool.describe_set = [](xsflib::player::Playback<Player>&)
    {
        return std::string("a stand-in set");
    };

    xsflib::testing::CommandLine command_line("testplay", args);

    return xsflib::cli::RunPlayTool(tool, command_line.Argc(), command_line.Argv());
}

// A render, --info, a library, a folder, bad arguments, a missing input and a set's rate. The paths go to the tool as
// UTF-8. --raw renders the file alone. Without it, the render gets 0.5 s of silence before the tagged second and 1 s
// after it.
void TestPlayTool()
{
    const xsflib::testing::TempFolder temp("xsflib_play_test");
    const fs::path& dir = temp.Path();
    const fs::path mini = dir / "song.minitest";
    const fs::path library = dir / "set.testlib";
    const fs::path set_rate_wav = dir / "set_rate.wav";
    const fs::path album_wav = dir / "album.wav";
    std::ofstream(mini, std::ios::binary) << "x";
    std::ofstream(library, std::ios::binary) << "x";

    const int rendered = RunWith({"--raw", xsflib::Utf8(mini)});
    const int album = RunWith({"-o", xsflib::Utf8(album_wav), xsflib::Utf8(mini)});
    const int info = RunWith({"--info", xsflib::Utf8(mini)});
    const int skipped = RunWith({xsflib::Utf8(library)});
    const int folder = RunWith({xsflib::Utf8(dir)});
    const int no_value = RunWith({"--length"});
    const int bad_time = RunWith({"--length", "x", xsflib::Utf8(mini)});
    const int missing = RunWith({xsflib::Utf8(dir / "missing.minitest")});
    const int set_rate = RunWith<SetRatePlayer>({"--raw", "-o", xsflib::Utf8(set_rate_wav), xsflib::Utf8(mini)});

    Check(rendered == 0, "a render succeeds");
    Check(fs::exists(dir / "song.wav") && fs::file_size(dir / "song.wav") == 44 + 1000 * 4, "the WAV file holds 1 s");
    Check(album == 0 && fs::file_size(album_wav) == 44 + 2500 * 4, "the WAV file holds 0.5 s, 1 s and 1 s");
    Check(info == 0, "--info succeeds");
    Check(set_rate == 0 && fs::file_size(set_rate_wav) == 44 + 2000 * 4, "a set's rate decides the frames of a render");
    Check(skipped == 0 && !fs::exists(dir / "set.wav"), "a library is skipped");
    Check(folder == 1, "a folder fails");
    Check(no_value == 2 && bad_time == 2, "bad arguments exit with 2");
    Check(missing == 1, "a missing input fails");
}

void TestDescribeChunks()
{
    Check(xsflib::cli::DescribeChunks(ChunkSet{}) == "3 memory chunks, 2 files", "the description of a set's chunks");
}

} // namespace

int main()
{
    const auto tests = []
    {
        TestPlayTool();
        TestDescribeChunks();
    };

    return xsflib::testing::RunTest("play tool", tests);
}
