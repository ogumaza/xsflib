// SPDX-License-Identifier: MIT

// The power-on state of a program run, for a driver that sounds different at the first music after the console powers
// on. The run of a program stands for a power-on of the console: the first start of a game's music in the run is the
// game's first music, and every later start of that game's music comes after it.
//
// A player or a host asks once a play, at the first start after a load, and passes the answer down to the model. It
// keeps the answer for every restart of that load, such as a seek back. A model never asks the state itself. Reading
// tags asks nothing, and neither does a start made only for analysis, such as a measure of the length. Those play the
// later form and leave the state alone. A test or a check tool constructs a state of its own and passes it in.
//
// A set marks the word that a player clears for a later start with the tag kPowerOnTag (xsflib/psf/psf.h).

#pragma once

#include <cstdint>
#include <mutex>
#include <set>
#include <span>
#include <vector>

namespace xsflib::player
{

// Which games have started their music in a program run. Its calls are safe from any thread.
class PowerOnState
{
public:
    PowerOnState() = default;

    PowerOnState(const PowerOnState&) = delete;
    PowerOnState& operator=(const PowerOnState&) = delete;

    // The state of the program run.
    static PowerOnState& Process()
    {
        static PowerOnState state;
        return state;
    }

    // Whether this start is the first start of the music of the game `key` in this state, such as bytes of the game's
    // header that name it. Returns true once for each key, and false at every later call with the same key.
    bool FirstMusic(std::span<const uint8_t> key)
    {
        const std::lock_guard lock(mutex_);
        return started_.emplace(key.begin(), key.end()).second;
    }

private:
    std::mutex mutex_;
    std::set<std::vector<uint8_t>> started_;
};

} // namespace xsflib::player
