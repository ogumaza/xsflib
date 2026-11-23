// SPDX-License-Identifier: MIT

// Stereo frames read from a call that renders, such as Playback::Render or RenderAhead::Read, into one buffer.

#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace xsflib::player
{

// Reads stereo frames from `read`, `block` at a time, until `read` gives no frames or `limit` frames have been read.
// `read` is a call (int16_t* out, std::size_t frames) -> std::size_t that writes up to `frames` frames to `out` and
// returns how many it wrote. Playback::Render and RenderAhead::Read are calls of that kind.
template <typename Read>
std::vector<int16_t> RenderFrames(Read read, std::size_t limit = SIZE_MAX, std::size_t block = 1024)
{
    std::vector<int16_t> pcm;
    std::size_t done = 0;
    while (done < limit)
    {
        const std::size_t ask = std::min(block, limit - done);
        pcm.resize(2 * (done + ask));
        const std::size_t got = read(pcm.data() + 2 * done, ask);
        if (got == 0)
        {
            break;
        }

        done += got;
    }

    pcm.resize(2 * done);

    return pcm;
}

} // namespace xsflib::player
