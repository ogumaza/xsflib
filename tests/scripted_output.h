// SPDX-License-Identifier: MIT

// The part of a scripted model for the length analysis (xsflib/rip/length.h) that follows the output: a script that
// runs at the start of each frame, the frames run so far, the sound of the current frame, and the loops.

#pragma once

#include <cstdint>
#include <functional>
#include <utility>

namespace scripted_output
{

// The base of the model `Model`. The script sets each frame's sound and may go round loops.
template <typename Model>
struct ScriptedOutput
{
    bool RunFrame()
    {
        if (script)
        {
            script(static_cast<Model&>(*this), frames);
        }

        frames++;

        return true;
    }

    void Loop(int track, uint32_t target)
    {
        on_loop(track, target);
    }

    template <typename F>
    void OnLoop(F f)
    {
        on_loop = std::move(f);
    }

    bool Sounded() const
    {
        return sound;
    }

    std::function<void(Model&, uint64_t)> script;
    std::function<void(int, uint32_t)> on_loop;
    uint64_t frames = 0; // the frames run so far
    bool sound = false;
};

} // namespace scripted_output
