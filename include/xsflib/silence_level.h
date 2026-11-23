// SPDX-License-Identifier: MIT

// The level that separates sound from silence at the end of a sound. The length analysis of a rip (xsflib/rip/length.h)
// and the skip of the silence at the end in the playback (xsflib/player/playback.h) both use it. The last sound of a
// rip and the last sound that the playback finds are then the same sample.

#pragma once

namespace xsflib
{

// Sound is a sample louder than this: 8, -72 dB of full scale.
inline constexpr int kSilenceLevel = 8;

} // namespace xsflib
