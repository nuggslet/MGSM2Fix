#pragma once

#include "ketchup_sector.h"
#include <functional>

namespace Ketchup
{
    using RawSector = std::array<unsigned char, RawSectorSize>;
    using RawSectorReader = std::function<RawSector(uint32_t)>;

    struct RawWriteRange
    {
        uint64_t offset;
        uint64_t size;
    };
} // namespace Ketchup
