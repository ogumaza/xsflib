// SPDX-License-Identifier: MIT

// Checks PowerOnState (xsflib/player/power_on.h): the first start of each game's music, a state of the program run, and
// calls from several threads at once.

#include "xsflib/player/power_on.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <thread>
#include <vector>

#include "xsflib/testing/check.h"

namespace
{

constexpr std::array<uint8_t, 4> kGameA = {'X', 'Y', 'Z', 'A'};
constexpr std::array<uint8_t, 4> kGameB = {'X', 'Y', 'Z', 'B'};

// Each key is the first music once. Another key has a first music of its own.
void TestFirstMusic()
{
    xsflib::player::PowerOnState state;

    const bool first_a = state.FirstMusic(kGameA);
    const bool second_a = state.FirstMusic(kGameA);
    const bool first_b = state.FirstMusic(kGameB);
    const bool third_a = state.FirstMusic(kGameA);

    XSFLIB_CHECK(first_a && !second_a && first_b && !third_a);
}

// The state of the program run is one object. A state that a test constructs starts afresh.
void TestProcess()
{
    xsflib::player::PowerOnState& process = xsflib::player::PowerOnState::Process();
    const std::array<uint8_t, 2> kKey = {0xFF, 0x00};

    const bool first = process.FirstMusic(kKey);
    const bool again = xsflib::player::PowerOnState::Process().FirstMusic(kKey);
    xsflib::player::PowerOnState fresh;

    XSFLIB_CHECK(&process == &xsflib::player::PowerOnState::Process());
    XSFLIB_CHECK(first && !again);
    XSFLIB_CHECK(fresh.FirstMusic(kKey));
}

// Of many threads that ask for one key at once, exactly one gets the first music.
void TestThreads()
{
    xsflib::player::PowerOnState state;
    std::atomic<int> firsts = 0;
    const auto ask = [&state, &firsts]
    {
        if (state.FirstMusic(kGameA))
        {
            ++firsts;
        }
    };

    std::vector<std::thread> threads;
    for (int i = 0; i < 8; ++i)
    {
        threads.emplace_back(ask);
    }
    for (std::thread& thread : threads)
    {
        thread.join();
    }

    XSFLIB_CHECK(firsts == 1);
}

} // namespace

int main()
{
    const auto tests = []
    {
        TestFirstMusic();
        TestProcess();
        TestThreads();
    };

    return xsflib::testing::RunTest("power on", tests);
}
