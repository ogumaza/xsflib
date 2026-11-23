// SPDX-License-Identifier: MIT

// The left channel of a render, for the tests of Playback and RenderAhead.

#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "xsflib/testing/sets.h"

// The left samples of the frames that `read` gives, 64 at a time, until it gives none or `limit` frames. `read` is a
// call that renders, such as Playback::Render.
template <typename Read>
std::vector<int16_t> LeftSamples(Read read, std::size_t limit = SIZE_MAX)
{
    const std::vector<int16_t> pcm = xsflib::testing::RenderFrames(read, limit, 64);
    std::vector<int16_t> left;
    for (std::size_t i = 0; i < pcm.size(); i += 2)
    {
        left.push_back(pcm[i]);
    }

    return left;
}
