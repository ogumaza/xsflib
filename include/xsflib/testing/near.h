// SPDX-License-Identifier: MIT

// The comparison of two floating-point values within a tolerance.

#pragma once

#include <cmath>

namespace xsflib::testing
{

// Whether `value` is within `tolerance` of `expected`: |value - expected| <= tolerance. The tolerance is absolute. A
// NaN in either value is never near.
inline bool Near(double value, double expected, double tolerance)
{
    return std::fabs(value - expected) <= tolerance;
}

} // namespace xsflib::testing
