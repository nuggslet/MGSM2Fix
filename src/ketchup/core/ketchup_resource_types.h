#pragma once

#include <compare>
#include <cstddef>
#include <cstdint>

namespace Ketchup::Resources
{
    struct ResourceKey
    {
        uint16_t id;
        uint16_t extension;
        auto operator<=>(const ResourceKey &) const = default;
    };

    struct DarSelector
    {
        size_t tag;
        ResourceKey entry;
        auto operator<=>(const DarSelector &) const = default;
    };

    inline bool IsFixedBinary(ResourceKey key)
    {
        return key.extension == 'g' || key.extension == 'r' || key.extension == 'b';
    }

    enum class PcxImport
    {
        PreserveLayout,
        NativeLayout
    };

    enum class ResourceAction
    {
        Replace,
        Add,
        Remove
    };
} // namespace Ketchup::Resources
