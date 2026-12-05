// SPDX-License-Identifier: MIT

// An exception that holds the kind of a failure beside its message. A caller tells the kinds apart without reading the
// message.

#pragma once

#include <stdexcept>
#include <string>

namespace xsflib
{

// A `Base` exception with the message `what` and the kind of the failure, a value of `KindType`. A caller tells the
// kinds apart by Kind(), never by the message. A library names each use with an alias for its enum of kinds, such as
// `using RefusedEdit = xsflib::KindError<EditRefusal>;`. Give each alias an enum of its own: two aliases of one enum
// and one base are one type.
template <typename KindType, typename Base = std::invalid_argument>
class KindError : public Base
{
public:
    KindError(KindType kind, const std::string& what) : Base(what), kind_(kind)
    {
    }

    KindType Kind() const
    {
        return kind_;
    }

private:
    KindType kind_;
};

} // namespace xsflib
