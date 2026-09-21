#pragma once

#include "ketchup_arcade_regions.h"
#include <cstring>
#include <system_error>

namespace Ketchup::EmbeddedImage
{
    struct Binding
    {
        std::span<unsigned char> destination;
        Arcade::Bytes original;
    };
    struct Change
    {
        std::span<unsigned char> destination;
        std::span<const unsigned char> expected, replacement;
    };
    template<class Fatal>
    void WriteProtected(std::span<const Change> changes, void *imageBase, Fatal fatal)
    {
        SYSTEM_INFO info {};
        GetSystemInfo(&info);
        std::set<uintptr_t> pages;
        for (const auto & change : changes) {
            if (change.destination.empty() || change.destination.size() != change.expected.size()
                || change.expected.size() != change.replacement.size()
                || !std::equal(change.expected.begin(), change.expected.end(), change.destination.begin())) {
                throw std::invalid_argument("Invalid embedded ROM write transaction");
            }
            const auto begin = reinterpret_cast<uintptr_t>(change.destination.data());
            if (change.destination.size() > UINTPTR_MAX - begin) {
                throw std::invalid_argument("Embedded ROM write extent overflow");
            }
            const auto end = begin + change.destination.size();
            for (auto page = begin - begin % info.dwPageSize; page < end; page += info.dwPageSize) {
                MEMORY_BASIC_INFORMATION region {};
                if (!VirtualQuery(reinterpret_cast<void *>(page), &region, sizeof(region)) || region.State != MEM_COMMIT
                    || region.Type != MEM_IMAGE || region.AllocationBase != imageBase
                    || (region.Protect != PAGE_READONLY && region.Protect != PAGE_READWRITE
                        && region.Protect != PAGE_WRITECOPY)) {
                    throw std::invalid_argument("Embedded ROM write does not address non-executable image data");
                }
                pages.insert(page);
            }
        }
        struct Lease
        {
            uintptr_t page;
            DWORD protection;
        };
        std::vector<Lease> leases;
        leases.reserve(pages.size());
        const auto restore = [&] {
            for (auto i = leases.rbegin(); i != leases.rend(); ++i) {
                DWORD ignored;
                if (!VirtualProtect(reinterpret_cast<void *>(i->page), info.dwPageSize, i->protection, &ignored)) {
                    fatal(GetLastError());
                    std::terminate();
                }
            }
        };
        for (const auto page : pages) {
            DWORD protection;
            if (!VirtualProtect(reinterpret_cast<void *>(page), info.dwPageSize, PAGE_READWRITE, &protection)) {
                const auto error = GetLastError();
                restore();
                throw std::system_error(error, std::system_category(), "Could not prepare embedded ROM data pages");
            }
            leases.push_back({ page, protection });
        }
        for (const auto & change : changes) {
            std::memcpy(change.destination.data(), change.replacement.data(), change.replacement.size());
        }
        restore();
    }
    class View
    {
    public:
        explicit View(std::vector<Binding> entries) : bindings(std::move(entries))
        {
            for (size_t i = 0; i < bindings.size(); ++i) {
                const auto & entry = bindings[i];
                if (entry.destination.size() != entry.original.size() || entry.original.empty()) {
                    throw std::invalid_argument("Invalid embedded ROM binding");
                }
                for (size_t j = 0; j < i; ++j) {
                    const auto a = reinterpret_cast<uintptr_t>(entry.destination.data());
                    const auto b = reinterpret_cast<uintptr_t>(bindings[j].destination.data());
                    if (a < b + bindings[j].destination.size() && b < a + entry.destination.size()) {
                        throw std::invalid_argument("Overlapping embedded ROM bindings");
                    }
                }
            }
        }
        const Arcade::Bytes & Original(size_t i) const { return bindings.at(i).original; }
        template<class Write>
        void Select(std::map<size_t, Arcade::Bytes> replacement, Write write)
        {
            if (owner) {
                throw std::invalid_argument("An embedded ROM view is still borrowed by a live native owner");
            }
            for (const auto & [i, bytes] : replacement) {
                if (i >= bindings.size() || bytes.size() != bindings[i].original.size()) {
                    throw std::invalid_argument("Embedded ROM replacement changed its fixed source extent");
                }
            }
            std::vector<Change> changes;
            for (size_t i = 0; i < bindings.size(); ++i) {
                const auto & entry = bindings[i];
                const auto & expected = current.contains(i) ? current.at(i) : entry.original;
                const auto & next = replacement.contains(i) ? replacement.at(i) : entry.original;
                if (!std::equal(expected.begin(), expected.end(), entry.destination.begin())) {
                    throw std::invalid_argument("Native embedded ROM data changed outside the owned view");
                }
                if (next != expected) {
                    changes.push_back({ entry.destination, expected, next });
                }
            }
            write(std::span<const Change>(changes));
            current = std::move(replacement);
        }
        void Attach(void *machine)
        {
            if (!machine || owner) {
                throw std::invalid_argument("Invalid embedded ROM owner handoff");
            }
            owner = machine;
        }
        template<class Destroy, class Write>
        auto DestroyOwner(void *machine, Destroy destroy, Write write) -> decltype(destroy())
        {
            if (machine != owner) {
                return destroy();
            }
            if constexpr (std::is_void_v<decltype(destroy())>) {
                destroy();
                owner = nullptr;
                Select({}, write);
            } else {
                auto result = destroy();
                owner = nullptr;
                Select({}, write);
                return result;
            }
        }

    private:
        std::vector<Binding> bindings;
        std::map<size_t, Arcade::Bytes> current;
        void *owner = nullptr;
    };
} // namespace Ketchup::EmbeddedImage
