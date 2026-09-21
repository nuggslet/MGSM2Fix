#pragma once

#include <cstdint>
#include <filesystem>
#include <map>
#include <span>
#include <string>
#include <vector>

namespace Ketchup
{
    struct ArchiveExtent
    {
        uint64_t offset, size;
    };

    struct ArchiveMember
    {
        std::filesystem::path container;
        ArchiveExtent extent;
    };

    std::vector<unsigned char> DecodeCollectionMdf(std::span<const unsigned char> bytes, std::string name);
    std::map<std::string, ArchiveExtent> DecodeCollectionIndex(std::span<const unsigned char> bytes);
    ArchiveMember FindCollectionMember(const std::filesystem::path & game, std::string name);
    std::vector<unsigned char> ReadCollectionMember(const std::filesystem::path & game, std::string name);
} // namespace Ketchup
