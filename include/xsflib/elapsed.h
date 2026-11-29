// SPDX-License-Identifier: MIT

// The time from a point of the steady clock to now, for a report of how long a job took.

#pragma once

#include <chrono>

namespace xsflib
{

// The seconds from `start` to now on the steady clock.
inline double SecondsSince(std::chrono::steady_clock::time_point start)
{
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
}

} // namespace xsflib
