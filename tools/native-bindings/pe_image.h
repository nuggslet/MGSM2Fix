#pragma once

#include <algorithm>
#include <cstring>
#include <cstdint>
#include <fstream>
#include <span>
#include <stdexcept>
#include <vector>

namespace KetchupNativeTools
{
    template<class T>
    T Read(std::span<const unsigned char> bytes, size_t offset)
    {
        if (offset > bytes.size() || sizeof(T) > bytes.size() - offset)
            throw std::invalid_argument("PE read is out of bounds");
        T value;
        std::memcpy(&value, bytes.data() + offset, sizeof(value));
        return value;
    }
    template<class T>
    void Store(std::span<unsigned char> bytes, size_t offset, T value)
    {
        if (offset > bytes.size() || sizeof(T) > bytes.size() - offset)
            throw std::invalid_argument("PE write is out of bounds");
        std::memcpy(bytes.data() + offset, &value, sizeof(value));
    }
    struct Section { uint32_t rva, bytes; bool code; };
    struct PEImage
    {
        uint16_t machine;
        uint64_t base;
        uint32_t pe;
        size_t sectionTable;
        std::vector<unsigned char> image;
        std::vector<Section> sections;

        explicit PEImage(const char *path)
        {
            std::ifstream input(path, std::ios::binary | std::ios::ate);
            if (!input) throw std::runtime_error("Cannot open PE fixture");
            const auto size = input.tellg();
            if (size <= 0) throw std::runtime_error("Empty PE fixture");
            std::vector<unsigned char> raw(static_cast<size_t>(size));
            input.seekg(0);
            if (!input.read(reinterpret_cast<char *>(raw.data()), size))
                throw std::runtime_error("Cannot read PE fixture");
            if (Read<uint16_t>(raw, 0) != 0x5A4D) throw std::invalid_argument("Missing DOS signature");
            pe = Read<uint32_t>(raw, 0x3C);
            if (Read<uint32_t>(raw, pe) != 0x4550) throw std::invalid_argument("Missing PE signature");
            machine = Read<uint16_t>(raw, size_t(pe) + 4);
            const auto optional = size_t(pe) + 24;
            const auto magic = Read<uint16_t>(raw, optional);
            if (magic != 0x20B && magic != 0x10B) throw std::invalid_argument("Unsupported PE magic");
            base = magic == 0x20B ? Read<uint64_t>(raw, optional + 24) : Read<uint32_t>(raw, optional + 28);
            image.resize(Read<uint32_t>(raw, optional + 56));
            const auto headers = Read<uint32_t>(raw, optional + 60);
            if (headers > raw.size() || headers > image.size()) throw std::invalid_argument("Invalid PE headers");
            std::copy_n(raw.begin(), headers, image.begin());
            sectionTable = optional + Read<uint16_t>(raw, size_t(pe) + 20);
            for (size_t i = 0; i < Read<uint16_t>(raw, size_t(pe) + 6); ++i)
            {
                const auto entry = sectionTable + i * 40;
                const auto rva = Read<uint32_t>(raw, entry + 12);
                const auto virtualSize = Read<uint32_t>(raw, entry + 8);
                const auto count = Read<uint32_t>(raw, entry + 16);
                const auto offset = Read<uint32_t>(raw, entry + 20);
                if (rva > image.size() || virtualSize > image.size() - rva || count > image.size() - rva
                    || offset > raw.size() || count > raw.size() - offset)
                    throw std::invalid_argument("Invalid PE section extent");
                std::copy_n(raw.begin() + offset, count, image.begin() + rva);
                sections.push_back({rva, virtualSize, (Read<uint32_t>(raw, entry + 36) & 0x20000000) != 0});
            }
        }
    };
}
