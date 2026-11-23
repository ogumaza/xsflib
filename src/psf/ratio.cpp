// SPDX-License-Identifier: MIT

// The tags that contain a ratio (see psf.h). They have a file of their own. A program that doesn't read one then links
// none of this code.

#include <optional>
#include <string_view>

#include "xsflib/psf/psf.h"
#include "xsflib/text.h"

namespace xsflib::psf
{

std::optional<float> ParseRatio(std::string_view text, float min, float max)
{
    const std::optional<float> ratio = ParsePlainDecimal(text);
    if (!ratio || !(*ratio >= min && *ratio <= max))
    {
        return std::nullopt;
    }

    return ratio;
}

} // namespace xsflib::psf
