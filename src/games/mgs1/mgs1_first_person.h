#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace MGS1FirstPerson
{
    uint32_t Word(std::span<const unsigned char> ram, size_t offset);

    struct Installation
    {
        std::string_view region;
        bool alreadyInstalled;
    };

    std::optional<Installation> Install(std::span<unsigned char> ram, bool enabled);
} // namespace MGS1FirstPerson
