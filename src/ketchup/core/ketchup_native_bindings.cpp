#include "ketchup_native_bindings.h"
#include "ketchup_sha256.h"

#include <cstring>
#include <limits>
#include <optional>
#include <psapi.h>
#include <system_error>

#pragma comment(lib, "psapi.lib")

namespace Ketchup::NativeBindings
{
    namespace
    {
        template<class T>
        T Read(std::span<const unsigned char> bytes, size_t offset)
        {
            if (offset > bytes.size() || sizeof(T) > bytes.size() - offset) {
                throw std::invalid_argument("Native binding reads outside the PE image");
            }
            T result;
            std::memcpy(&result, bytes.data() + offset, sizeof(result));
            return result;
        }
        std::vector<int> Parse(std::string_view pattern)
        {
            std::vector<int> bytes;
            for (size_t i = 0; i < pattern.size();) {
                if (pattern[i] == ' ') {
                    ++i;
                    continue;
                }
                if (pattern[i] == '?') {
                    ++i;
                    if (i < pattern.size() && pattern[i] == '?') {
                        ++i;
                    }
                    bytes.push_back(-1);
                    continue;
                }
                const auto digit = [](char value) {
                    if (value >= '0' && value <= '9') {
                        return value - '0';
                    }
                    if (value >= 'A' && value <= 'F') {
                        return value - 'A' + 10;
                    }
                    if (value >= 'a' && value <= 'f') {
                        return value - 'a' + 10;
                    }
                    throw std::invalid_argument("Malformed native binding pattern");
                };
                if (i + 1 >= pattern.size()) {
                    throw std::invalid_argument("Truncated native binding pattern");
                }
                bytes.push_back(digit(pattern[i]) * 16 + digit(pattern[i + 1]));
                i += 2;
            }
            if (bytes.empty()) {
                throw std::invalid_argument("Empty native binding pattern");
            }
            return bytes;
        }
    } // namespace

    Image::Image(std::span<const unsigned char> bytes, uintptr_t address, const Profile & value)
        : image(bytes), base(address), profile(value)
    {
        if (Read<uint16_t>(image, 0) != 0x5A4D) {
            throw std::invalid_argument("Native binding requires a PE image");
        }
        const auto pe = Read<uint32_t>(image, 0x3C);
        if (Read<uint32_t>(image, pe) != 0x4550 || Read<uint16_t>(image, size_t(pe) + 4) != profile.machine) {
            throw std::invalid_argument("Native binding PE architecture does not match its contract");
        }
        const auto optional = size_t(pe) + 24;
        const auto magic = Read<uint16_t>(image, optional);
        if ((profile.machine == 0x8664 && magic != 0x20B) || (profile.machine == 0x14C && magic != 0x10B)
            || Read<uint32_t>(image, optional + 56) != image.size() || image.size() > UINTPTR_MAX - base) {
            throw std::invalid_argument("Invalid native binding PE extent");
        }
        const auto table = optional + Read<uint16_t>(image, size_t(pe) + 20);
        const auto count = Read<uint16_t>(image, size_t(pe) + 6);
        for (size_t i = 0; i < count; ++i) {
            const auto entry = table + i * 40;
            const auto size = Read<uint32_t>(image, entry + 8);
            const auto rva = Read<uint32_t>(image, entry + 12);
            const auto flags = Read<uint32_t>(image, entry + 36);
            if (rva > image.size() || size > image.size() - rva) {
                throw std::invalid_argument("Native binding PE section exceeds its image");
            }
            if (size && (flags & 0x40000000)) {
                sections.push_back({ rva, size, (flags & 0x20000000) != 0 });
            }
        }
    }

    bool Image::Contains(uintptr_t address, size_t bytes, bool executable) const
    {
        if (!bytes || address < base || address - base > image.size() || bytes > image.size() - (address - base)) {
            return false;
        }
        const auto rva = address - base;
        for (const auto & section : sections) {
            if (section.executable == executable && rva >= section.rva && rva - section.rva <= section.bytes
                && bytes <= section.bytes - (rva - section.rva)) {
                return true;
            }
        }
        return false;
    }

    bool Image::Matches(
        uint32_t rva, uint32_t extent, std::string_view digest, std::span<const Fixup> fixups, bool executable) const
    {
        if (!Contains(base + rva, extent, executable)) {
            return false;
        }
        std::vector<unsigned char> canonical(image.begin() + rva, image.begin() + rva + extent);
        for (const auto & fixup : fixups) {
            if (!fixup.bytes || fixup.offset > canonical.size() || fixup.bytes > canonical.size() - fixup.offset) {
                throw std::invalid_argument("Native binding fixup exceeds its contract");
            }
            if (fixup.kind == Fixup::Kind::Address) {
                std::fill_n(canonical.begin() + fixup.offset, fixup.bytes, static_cast<unsigned char>(0));
            } else {
                if (fixup.bytes != 4) {
                    throw std::invalid_argument("Invalid image-RVA native fixup");
                }
                const auto origin = fixup.kind == Fixup::Kind::InternalAbsolute ? base + rva : rva;
                const auto value = Read<uint32_t>(canonical, fixup.offset) - static_cast<uint32_t>(origin);
                std::memcpy(canonical.data() + fixup.offset, &value, sizeof(value));
            }
        }
        return Sha256Of(canonical) == digest;
    }

    int64_t Image::Target(uint32_t start, uint32_t extent, const Reference & reference) const
    {
        int64_t target = start;
        if (reference.bytes) {
            if (reference.offset > extent || reference.bytes > extent - reference.offset) {
                throw std::invalid_argument("Native binding operand exceeds its contract");
            }
            const auto offset = size_t(start) + reference.offset;
            if (reference.imageRva) {
                if (reference.relative || reference.bytes != 4) {
                    throw std::invalid_argument("Invalid module-RVA native binding operand");
                }
                target = Read<uint32_t>(image, offset);
            } else if (reference.relative) {
                if (reference.bytes != 4 || reference.end > extent) {
                    throw std::invalid_argument("Invalid relative native binding operand");
                }
                target += int64_t(reference.end) + Read<int32_t>(image, offset);
            } else {
                const auto absolute = reference.bytes == 4 ? Read<uint32_t>(image, offset)
                    : reference.bytes == 8 ? Read<uint64_t>(image, offset)
                                           : throw std::invalid_argument("Invalid absolute native binding operand");
                if (absolute < base || absolute - base > INT64_MAX) {
                    return -1;
                }
                target = static_cast<int64_t>(absolute - base);
            }
        }
        target += reference.addend;
        if (reference.dereference) {
            if (target < 0 || target > UINT32_MAX
                || !Contains(base + static_cast<uint32_t>(target), reference.dereference, false)) {
                return -1;
            }
            const auto absolute = reference.dereference == 4 ? Read<uint32_t>(image, static_cast<size_t>(target))
                : reference.dereference == 8 ? Read<uint64_t>(image, static_cast<size_t>(target))
                                             : throw std::invalid_argument("Invalid native binding pointer field");
            if (absolute < base || absolute - base > INT64_MAX) {
                return -1;
            }
            target = static_cast<int64_t>(absolute - base);
        }
        return target;
    }

    std::vector<std::pair<uint32_t, uint32_t>> Image::Candidates(const Binding & binding) const
    {
        const auto pattern = Parse(binding.pattern);
        std::vector<std::pair<uint32_t, uint32_t>> result;
        const auto first = std::find_if(pattern.begin(), pattern.end(), [](int byte) { return byte >= 0; });
        if (first == pattern.end()) {
            throw std::invalid_argument("Native binding pattern has no fixed bytes");
        }
        const auto prefix = static_cast<size_t>(first - pattern.begin());
        for (const auto & section : sections) {
            if (!section.executable || pattern.size() > section.bytes) {
                continue;
            }
            const auto end = size_t(section.rva) + section.bytes - pattern.size();
            for (size_t position = section.rva; position <= end; ++position) {
                if (image[position + prefix] != *first) {
                    continue;
                }
                bool match = true;
                for (size_t i = 0; i < pattern.size(); ++i) {
                    if (pattern[i] >= 0 && image[position + i] != pattern[i]) {
                        match = false;
                        break;
                    }
                }
                if (!match) {
                    continue;
                }
                const auto start = int64_t(position) + binding.adjustment;
                if (start < 0 || start > UINT32_MAX) {
                    continue;
                }
                const auto rva = static_cast<uint32_t>(start);
                if (!Matches(rva, binding.extent, binding.digest, binding.fixups)) {
                    continue;
                }
                bool witnessed = true;
                for (const auto & witness : binding.witnesses) {
                    const auto target = Target(rva, binding.extent, witness.reference);
                    if (target < 0 || target > UINT32_MAX
                        || !Matches(static_cast<uint32_t>(target), witness.extent, witness.digest, witness.fixups,
                            witness.executable)) {
                        witnessed = false;
                        break;
                    }
                }
                if (!witnessed) {
                    continue;
                }
                auto owner = rva;
                auto extent = binding.extent;
                for (const auto & step : binding.chain) {
                    const auto next = Target(owner, extent, step.reference);
                    if (next < 0 || next > UINT32_MAX
                        || !Matches(
                            static_cast<uint32_t>(next), step.extent, step.digest, step.fixups, step.executable)) {
                        witnessed = false;
                        break;
                    }
                    owner = static_cast<uint32_t>(next);
                    extent = step.extent;
                }
                if (!witnessed) {
                    continue;
                }
                const auto target = Target(owner, extent, binding.reference);
                if (target < 0 || target > UINT32_MAX
                    || !Contains(base + static_cast<uint32_t>(target), 1, binding.executable)) {
                    continue;
                }
                if (std::any_of(binding.equivalents.begin(), binding.equivalents.end(),
                        [&](const auto & reference) { return Target(owner, extent, reference) != target; })) {
                    continue;
                }
                result.emplace_back(rva, static_cast<uint32_t>(target));
            }
        }
        if (result.empty()) {
            throw std::invalid_argument("Missing or changed native contract: " + std::string(profile.name) + " key "
                + std::to_string(binding.key));
        }
        return result;
    }

    uint32_t Image::Resolve(const Binding & binding) const
    {
        const auto candidates = Candidates(binding);
        if (candidates.size() != 1) {
            throw std::invalid_argument(
                "Ambiguous native binding: " + std::string(profile.name) + " key " + std::to_string(binding.key));
        }
        return candidates.front().second;
    }

    std::vector<std::pair<uintptr_t, uintptr_t>> Image::Owners(uint32_t key, size_t bytes) const
    {
        const auto found = std::find_if(profile.bindings.begin(), profile.bindings.end(),
            [key](const auto & binding) { return binding.key == key; });
        if (found == profile.bindings.end()) {
            throw std::invalid_argument("Unknown native binding key: " + std::to_string(key));
        }
        std::vector<std::pair<uintptr_t, uintptr_t>> owners;
        for (const auto & [entry, target] : Candidates(*found)) {
            if (!Contains(base + target, bytes, found->executable)) {
                throw std::invalid_argument("Native owner extent exceeds its section");
            }
            owners.emplace_back(base + entry, base + target);
        }
        return owners;
    }

    uint32_t Image::Rva(uint32_t key, size_t bytes) const
    {
        const auto found = std::find_if(profile.bindings.begin(), profile.bindings.end(),
            [key](const auto & binding) { return binding.key == key; });
        if (found == profile.bindings.end()) {
            throw std::invalid_argument("Unknown native binding key: " + std::to_string(key));
        }
        std::lock_guard lock(mutex);
        auto value = resolved.find(key);
        if (value == resolved.end()) {
            value = resolved.emplace(key, Resolve(*found)).first;
        }
        if (!Contains(base + value->second, bytes, found->executable)) {
            throw std::invalid_argument("Native binding extent exceeds its section");
        }
        return value->second;
    }

    uintptr_t Image::Address(uint32_t key, size_t bytes) const
    {
        return base + Rva(key, bytes);
    }

    std::unique_ptr<Image> Observe(uintptr_t module, const Profile & profile)
    {
        MODULEINFO info {};
        if (!GetModuleInformation(GetCurrentProcess(), reinterpret_cast<HMODULE>(module), &info, sizeof(info))) {
            throw std::system_error(GetLastError(), std::system_category(), "Cannot inspect native binding module");
        }
        if (reinterpret_cast<uintptr_t>(info.lpBaseOfDll) != module) {
            throw std::invalid_argument("Native binding module base does not match its mapped image");
        }
        return std::make_unique<Image>(
            std::span(static_cast<const unsigned char *>(info.lpBaseOfDll), info.SizeOfImage), module, profile);
    }
} // namespace Ketchup::NativeBindings
