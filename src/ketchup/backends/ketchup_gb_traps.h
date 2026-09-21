#pragma once

#include "ketchup_rom.h"
#include <cstddef>

namespace Ketchup::GB::Traps
{
    struct Entry
    {
        uint16_t bank, address;
        unsigned char opcode;
        std::array<unsigned char, 3> reserved;
        uint64_t callback;
    };

    struct Descriptor
    {
        uint64_t release, replacements, conditionals;
    };

    static_assert(sizeof(Entry) == 16 && offsetof(Entry, callback) == 8 && sizeof(Descriptor) == 24);

    class Table
    {
    public:
        Table(const Descriptor & original, std::span<const Entry> source,
            std::span<const Ketchup::Packages::NativeTrapBank> banks, std::span<const unsigned char> baseline,
            std::span<const unsigned char> image)
            : descriptor(original)
        {
            Ketchup::Cartridges::ValidateTrapBanks(banks, baseline.size(), image.size());
            if (source.size() > 4096) {
                throw std::out_of_range("Excessive native GB trap table");
            }
            entries.assign(source.begin(), source.end());
            for (const auto & bank : banks) {
                size_t copied = 0;
                for (const auto & entry : source) {
                    if (entry.bank != bank.source || entry.address < 0x4000 || entry.address >= 0x8000) {
                        continue;
                    }
                    const auto from = size_t { bank.source } * 0x4000 + entry.address - 0x4000;
                    const auto to = size_t { bank.target } * 0x4000 + entry.address - 0x4000;
                    if (!entry.callback || baseline[from] != 0x40 || image[to] != 0x40) {
                        throw std::invalid_argument("Relocated native GB trap marker is missing");
                    }
                    if (std::any_of(entries.begin(), entries.end(), [&](const Entry & existing) {
                            return existing.bank == bank.target && existing.address == entry.address;
                        })) {
                        throw std::invalid_argument("Conflicting native GB trap destination");
                    }
                    auto relocated = entry;
                    relocated.bank = bank.target;
                    if (entries.size() >= 65536) {
                        throw std::out_of_range("Excessive relocated native GB trap table");
                    }
                    entries.push_back(relocated);
                    ++copied;
                }
                if (!copied) {
                    throw std::invalid_argument("Native trap source bank has no active banked traps");
                }
            }
            relocatedCount = entries.size() - source.size();
            entries.push_back({});
            descriptor.conditionals = reinterpret_cast<uintptr_t>(entries.data());
        }

        Table(const Table &) = delete;
        Table & operator=(const Table &) = delete;
        const Descriptor & View() const { return descriptor; }
        size_t RelocatedCount() const { return relocatedCount; }

    private:
        Descriptor descriptor;
        std::vector<Entry> entries;
        size_t relocatedCount = 0;
    };

    class Binding
    {
    public:
        Binding(const Descriptor *& slot, std::span<const Entry> source,
            std::span<const Ketchup::Packages::NativeTrapBank> banks, std::span<const unsigned char> baseline,
            std::span<const unsigned char> image)
            : slot(slot), original(slot), table(RequireDescriptor(original), source, banks, baseline, image)
        {}
        ~Binding()
        {
            if (slot == &table.View()) {
                slot = original;
            }
        }
        Binding(const Binding &) = delete;
        Binding & operator=(const Binding &) = delete;
        void Publish() noexcept { slot = &table.View(); }
        size_t RelocatedCount() const { return table.RelocatedCount(); }

    private:
        static const Descriptor & RequireDescriptor(const Descriptor *descriptor)
        {
            if (!descriptor) {
                throw std::invalid_argument("Missing native GB release descriptor");
            }
            return *descriptor;
        }
        const Descriptor *& slot;
        const Descriptor *original;
        Table table;
    };
} // namespace Ketchup::GB::Traps
