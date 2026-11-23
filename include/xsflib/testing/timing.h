// SPDX-License-Identifier: MIT

// The check of a timing that the length analysis gives (xsflib/rip/length.h).

#pragma once

#include <optional>
#include <source_location>
#include <string>

#include "xsflib/rip/length.h"
#include "xsflib/testing/check.h"

namespace xsflib::testing
{

// Checks that `timing` is there, that its length is from `min_ms` to `max_ms`, and that its fade and silence are as
// given. A failure is reported at `where`, the place of the call by default. The message is `name`, followed by the
// timing that the analysis gave, or "none".
inline void CheckTiming(const std::string& name, const std::optional<rip::Timing>& timing, long long min_ms,
                        long long max_ms, long long fade_ms, bool silent = false,
                        std::source_location where = std::source_location::current())
{
    const std::string got = timing ? std::to_string(timing->length_ms) + " ms, fade " +
                                         std::to_string(timing->fade_ms) + " ms" + (timing->silent ? ", silent" : "")
                                   : "none";
    Check(timing && timing->length_ms >= min_ms && timing->length_ms <= max_ms && timing->fade_ms == fade_ms &&
              timing->silent == silent,
          name + " (" + got + ")", where);
}

} // namespace xsflib::testing
