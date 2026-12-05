// SPDX-License-Identifier: MIT

// The comparison of a record in a game's memory with a model's copy of it, for a check of a model against the game's
// code.

#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <span>
#include <string>
#include <string_view>

#include "xsflib/text.h"

namespace xsflib::testing
{

// Records up to this size print whole in a difference. A longer record prints the two bytes that differ.
inline constexpr std::size_t kPrintedRecordBytes = 256;

// The first difference between the record `name` in the game's memory (`game`) and in the model (`model`), or an empty
// text when they're the same. A difference names the byte, then shows both records in hex on lines of their own.
inline std::string CompareRecords(std::string_view name, std::span<const uint8_t> game, std::span<const uint8_t> model)
{
    const std::string label(name);
    if (game.size() != model.size())
    {
        return label + ": " + std::to_string(game.size()) + " bytes in the game, " + std::to_string(model.size()) +
               " in the model";
    }

    const auto [g, m] = std::mismatch(game.begin(), game.end(), model.begin());
    if (g == game.end())
    {
        return "";
    }

    const auto at = std::distance(game.begin(), g);
    if (game.size() > kPrintedRecordBytes)
    {
        return label + " byte " + std::to_string(at) + ": game " + std::to_string(*g) + ", model " + std::to_string(*m);
    }

    return label + " byte " + std::to_string(at) + "\n    game  " + HexBytes(game) + "\n    model " + HexBytes(model);
}

} // namespace xsflib::testing
