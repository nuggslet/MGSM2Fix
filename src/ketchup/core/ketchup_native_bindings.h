#pragma once

#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

namespace Ketchup::NativeBindings
{
    struct Fixup
    {
        enum class Kind : uint8_t
        {
            Address,
            ImageRvaOperand,
            ImageRvaData,
            InternalAbsolute
        };
        uint32_t offset;
        uint8_t bytes;
        Kind kind = Kind::Address;
    };
    struct Reference
    {
        uint16_t offset = 0;
        uint16_t end = 0;
        uint8_t bytes = 0;
        bool relative = false;
        int32_t addend = 0;
        uint8_t dereference = 0;
        bool imageRva = false;
    };
    struct Binding
    {
        // Offline identifiers are never interpreted as addresses in the current image.
        uint32_t key;
        std::string_view pattern;
        int32_t adjustment;
        Reference reference;
        uint32_t extent;
        std::string_view digest;
        std::span<const Fixup> fixups;
        bool executable;
        struct Witness
        {
            Reference reference;
            uint32_t extent;
            std::string_view digest;
            std::span<const Fixup> fixups;
            bool executable = true;
        };
        std::span<const Witness> witnesses {};
        std::span<const Reference> equivalents {};
        std::span<const Witness> chain {};
    };
    struct Profile
    {
        std::string_view name;
        uint16_t machine;
        std::span<const Binding> bindings;
    };

    class Image
    {
    public:
        Image(std::span<const unsigned char> image, uintptr_t base, const Profile & profile);
        Image(const Image &) = delete;
        Image & operator=(const Image &) = delete;
        uintptr_t Address(uint32_t key, size_t bytes = 1) const;
        uint32_t Rva(uint32_t key, size_t bytes = 1) const;
        // Explicitly discover every certified clone and the data it owns.
        std::vector<std::pair<uintptr_t, uintptr_t>> Owners(uint32_t key, size_t bytes = 1) const;
        bool Contains(uintptr_t address, size_t bytes, bool executable) const;

    private:
        struct Section
        {
            uint32_t rva, bytes;
            bool executable;
        };
        uint32_t Resolve(const Binding & binding) const;
        std::vector<std::pair<uint32_t, uint32_t>> Candidates(const Binding & binding) const;
        bool Matches(uint32_t rva, uint32_t extent, std::string_view digest, std::span<const Fixup> fixups,
            bool executable = true) const;
        int64_t Target(uint32_t start, uint32_t extent, const Reference & reference) const;
        std::span<const unsigned char> image;
        uintptr_t base;
        const Profile & profile;
        std::vector<Section> sections;
        mutable std::mutex mutex;
        mutable std::map<uint32_t, uint32_t> resolved;
    };
    std::unique_ptr<Image> Observe(uintptr_t module, const Profile & profile);
} // namespace Ketchup::NativeBindings
