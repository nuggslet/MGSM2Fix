#pragma once

#include "ketchup_sha256.h"
#include "ketchup_sector.h"
#include "ketchup_source.h"
#include "ram_patch.h"
#include <cstdint>
#include <vector>

namespace Ketchup
{
    class BootRamMapping
    {
    public:
        BootRamMapping(uint64_t base, uint64_t range) : base(base), range(range)
        {
            if (base % RawSectorSize != PayloadOffset || !range || range % RawSectorSize
                || range / RawSectorSize > (0x200000 - ImageBase) / PayloadSize
                || base / RawSectorSize > uint64_t { UINT32_MAX } - range / RawSectorSize) {
                throw std::invalid_argument("Invalid boot RAM/disc mapping");
            }
        }

        void RequireFile(uint32_t first, uint32_t size, uint32_t geometry) const
        {
            if (size <= PayloadSize || size % PayloadSize || first >= geometry || size / PayloadSize > geometry - first
                || base != (uint64_t { first } + 1) * RawSectorSize + PayloadOffset
                || range != uint64_t { size / PayloadSize - 1 } * RawSectorSize) {
                throw std::invalid_argument("Boot RAM mapping does not match the verified executable allocation");
            }
        }

        std::string RequireSource(const StageSource & source, uint32_t geometry) const
        {
            for (const auto & [path, file] : source.Files()) {
                if (base == (uint64_t { file.first } + 1) * RawSectorSize + PayloadOffset
                    && uint64_t { file.size } == (range / RawSectorSize + 1) * PayloadSize) {
                    const auto owned = source.File(path);
                    RequireFile(owned.first, owned.size, geometry);
                    return path;
                }
            }
            throw std::invalid_argument("Boot RAM mapping has no matching verified ISO file");
        }

        uint64_t DiscOffset(uint32_t address) const
        {
            if (address < ImageBase || address - ImageBase
                >= (range / RawSectorSize) * PayloadSize) {
                throw std::out_of_range("Boot RAM address is outside the verified executable mapping");
            }
            const auto relative = uint64_t { address - ImageBase };
            return base + relative / PayloadSize * RawSectorSize + relative % PayloadSize;
        }

        void Add(SectorBuilder & builder, uint32_t address, std::span<const unsigned char> bytes) const
        {
            const auto size = range / RawSectorSize * PayloadSize;
            if (address < ImageBase || address - ImageBase > size || bytes.size() > size - (address - ImageBase)) {
                throw std::invalid_argument("Selected official RAM patch has no verified boot-disc mapping");
            }
            uint64_t relative = address - ImageBase;
            while (!bytes.empty()) {
                const auto within = relative % PayloadSize;
                const auto count = static_cast<size_t>((std::min)(PayloadSize - within, uint64_t { bytes.size() }));
                builder.AddRaw(base + relative / PayloadSize * RawSectorSize + within, bytes.first(count));
                relative += count;
                bytes = bytes.subspan(count);
            }
        }

        std::vector<Ketchup_RamPatch> RamWrites(const SectorPlan & plan) const
        {
            std::vector<Ketchup_RamPatch> result;
            plan.ForEachWrite([&](uint64_t offset, std::span<const unsigned char> bytes) {
                auto first = (std::max)(base, offset);
                const auto end = (std::min)(base + range, offset + bytes.size());
                while (first < end) {
                    const auto relative = first - base, within = relative % RawSectorSize;
                    if (within >= PayloadSize) {
                        first += (std::min)(end - first, RawSectorSize - within);
                        continue;
                    }
                    const auto count = static_cast<size_t>((std::min)(end - first, PayloadSize - within));
                    const auto address =
                        static_cast<uint32_t>(ImageBase + relative / RawSectorSize * PayloadSize + within);
                    if (result.empty() || result.back().address + result.back().data.size() != address) {
                        result.push_back({ address, {} });
                    }
                    const auto data = bytes.subspan(static_cast<size_t>(first - offset), count);
                    result.back().data.insert(result.back().data.end(), data.begin(), data.end());
                    first += count;
                }
            });
            return result;
        }

    private:
        static constexpr uint32_t ImageBase = 0x10000;
        uint64_t base, range;
    };

    struct OfficialRamSpan
    {
        uint32_t address;
        size_t size;
        bool enabled;
    };

    struct OfficialRamRecord
    {
        uint32_t address;
        bool enabled;
        std::vector<unsigned char> bytes;
    };

    struct OfficialRamSnapshot
    {
        enum class Change
        {
            None,
            Contents,
            Scope
        };

        std::string scope;
        std::vector<OfficialRamRecord> records;

        Change ChangeFrom(const OfficialRamSnapshot & previous) const
        {
            if (scope != previous.scope) {
                return Change::Scope;
            }
            return Identity() == previous.Identity() ? Change::None : Change::Contents;
        }

        std::string Identity() const
        {
            Sha256Hasher hash;
            hash.Update(std::span(reinterpret_cast<const unsigned char *>(scope.data()), scope.size()));
            for (const auto & record : records) {
                std::array<unsigned char, 17> fields {};
                for (size_t i = 0; i < 8; ++i) {
                    fields[i] = static_cast<unsigned char>(uint64_t { record.address } >> (8 * i));
                    fields[i + 8] = static_cast<unsigned char>(uint64_t { record.bytes.size() } >> (8 * i));
                }
                fields[16] = record.enabled;
                hash.Update(fields);
                hash.Update(record.bytes);
            }
            return hash.Finish();
        }

        SectorPlan DiscWrites(const BootRamMapping & mapping) const
        {
            SectorBuilder builder;
            for (const auto & record : records) {
                if (record.enabled && record.address != 0x200000 && !record.bytes.empty()) {
                    mapping.Add(builder, record.address, record.bytes);
                }
            }
            return builder.Finish();
        }
    };

    // Observe the collection's existing initialization calls, never runtime RAM traffic.
    class OfficialRamCapture
    {
    public:
        void Begin(std::string scope, std::span<const OfficialRamSpan> spans)
        {
            if (active) {
                throw std::invalid_argument("Nested official RAM patch initialization");
            }
            if (spans.size() > 1024) {
                throw std::invalid_argument("Excessive official RAM patch count");
            }
            OfficialRamSnapshot next { std::move(scope), {} };
            std::vector<size_t> nextSizes;
            size_t total = 0;
            for (const auto & span : spans) {
                if (span.address >= 0x1000000 || span.size > 0x1000000 - span.address
                    || span.size > 16 * 1024 * 1024 - total) {
                    throw std::invalid_argument("Invalid or excessive official RAM patch extent");
                }
                total += span.size;
                if (!span.size) {
                    continue;
                }
                next.records.push_back({ span.address, span.enabled, {} });
                next.records.back().bytes.reserve(span.size);
                nextSizes.push_back(span.size);
            }
            snapshot = std::move(next);
            sizes = std::move(nextSizes);
            current = 0;
            active = true;
        }

        bool Observe(unsigned width, uint32_t address, uint32_t value)
        {
            if (!active || current == snapshot.records.size()) {
                return false;
            }
            auto & record = snapshot.records[current];
            if (width != 8 || address != record.address + record.bytes.size()) {
                throw std::invalid_argument("Official RAM initialization differs from its selected patch table");
            }
            record.bytes.push_back(static_cast<unsigned char>(value));
            const bool filtered = !record.enabled;
            if (record.bytes.size() == sizes[current]) {
                ++current;
            }
            return filtered;
        }

        OfficialRamSnapshot Finish()
        {
            if (!active || current != snapshot.records.size()) {
                throw std::invalid_argument("Incomplete official RAM patch initialization");
            }
            active = false;
            sizes.clear();
            return std::move(snapshot);
        }

    private:
        bool active = false;
        size_t current = 0;
        std::vector<size_t> sizes;
        OfficialRamSnapshot snapshot;
    };
} // namespace Ketchup
