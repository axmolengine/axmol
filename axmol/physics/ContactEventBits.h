#pragma once
#include "axmol/tlx/bitmask.hpp"

namespace ax
{
enum class ContactEventBits : uint32_t
{
    None     = 0,
    PreSolve = 1 << 0,
    Hit      = 1 << 1,
    Contact  = 1 << 2,
    Sensor   = 1 << 3,
    // Opt-in: not part of AllBits, must be enabled explicitly on the world and on each actor
    Persisted = 1 << 4,
    AllBits   = PreSolve | Hit | Contact | Sensor
};

AX_ENABLE_BITMASK_OPS(ContactEventBits);

}  // namespace ax
