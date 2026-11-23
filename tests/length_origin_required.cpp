// SPDX-License-Identifier: MIT

// A player without kLengthOrigin can't take the settings of a player (xsflib/player/settings.h): this file must not
// compile. The test xsflib_length_origin_required builds it and looks for the message of the check. The foobar2000
// component, the XMPlay plugin and the play tool all set their options through the settings.

#include "xsflib/player/settings.h"

namespace
{

// A player that doesn't say where its length tags count from.
struct NoOriginPlayer
{
    static constexpr int kSampleRate = 1000;
};

} // namespace

int main()
{
    const xsflib::player::PlaybackOptions<NoOriginPlayer> options = xsflib::player::AlbumOptions<NoOriginPlayer>();

    return options.loops;
}
