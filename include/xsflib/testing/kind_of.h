// SPDX-License-Identifier: MIT

// The check of a test that a call fails with a given kind of KindError (xsflib/kind_error.h).

#pragma once

#include <optional>
#include <utility>

namespace xsflib::testing
{

// The Kind() of the `Error` that `call` throws, or nothing when it throws none. `Error` is a KindError, or a type that
// derives from one. Another exception passes through.
template <typename Error, typename Call>
auto KindOf(Call call) -> std::optional<decltype(std::declval<const Error&>().Kind())>
{
    try
    {
        call();
    }
    catch (const Error& error)
    {
        return error.Kind();
    }

    return std::nullopt;
}

} // namespace xsflib::testing
