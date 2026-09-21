#include "ketchup_inventory.h"
#include "ketchup_ppf_write.h"
#include "ketchup_ppf.h"
#include "ketchup_read_proof.h"

#include <iostream>

using namespace Ketchup;

static void Require(bool value, const char *message)
{
    if (!value) throw std::runtime_error(message);
}

template<class Function>
static void Reject(Function function)
{
    try { function(); }
    catch (const std::invalid_argument &) { return; }
    throw std::runtime_error("Invalid inventory was accepted");
}

int main()
{
    try
    {
        const std::vector<unsigned char> large(2 * PayloadSize + 37, 0xAB);
        const std::array<unsigned char, 3> conditional { 1, 2, 3 };
        const std::array<unsigned char, 2> last { 0xCC, 0xDD };
        const std::array<NativePatchView, 3> patches {{
            {PayloadOffset + 17, 0, PayloadSize - 17, 3, false, large},
            {RawSectorSize + PayloadOffset + 5, 1, 3, 1, true, conditional},
            {RawSectorSize + PayloadOffset + 6, 1, 2, 1, false, last}
        }};
        const auto identity = NativeInventoryIdentity(patches, false, std::string(64, 'a'));
        auto modified = patches;
        modified[1].offset += 1;
        Require(NativeInventoryIdentity(modified, false, std::string(64, 'a')) != identity,
            "Inactive conditional descriptor metadata is absent from provenance");
        Require(NativeInventoryIdentity(patches, true, std::string(64, 'a')) != identity
            && NativeInventoryIdentity(patches, false, std::string(64, 'b')) != identity,
            "Official conditions or RAM selection are absent from provenance");
        auto alternateArtwork = last;
        alternateArtwork[0] = 0xAA;
        modified = patches;
        modified[2].bytes = alternateArtwork;
        Require(NativeInventoryIdentity(modified, false, std::string(64, 'a')) != identity,
            "Changing controller artwork bytes reused the official inventory identity");
        SectorBuilder builder;
        const std::array<unsigned char, 1> override { 0xEE };
        builder.AddRaw(RawSectorSize + PayloadOffset + 7, override);
        const auto overlay = builder.Finish();
        for (const bool highp : {false, true})
        {
            const auto plan = CompileNativeInventory(patches, highp, overlay);
            for (uint32_t sector = 0; sector < 4; ++sector)
            {
                std::array<unsigned char, RawSectorSize> expected, actual;
                expected.fill(0x99);
                actual = expected;
                for (const auto &patch : patches)
                {
                    if ((patch.highp && !highp) || sector < patch.firstSector
                        || sector >= patch.firstSector + patch.sectorCount) continue;
                    const size_t source = sector == patch.firstSector ? 0
                        : patch.firstSpan + (sector - patch.firstSector - 1) * PayloadSize;
                    const size_t within = sector == patch.firstSector
                        ? patch.offset % RawSectorSize : PayloadOffset;
                    const size_t count = sector == patch.firstSector ? patch.firstSpan
                        : (std::min)(PayloadSize, patch.bytes.size() - source);
                    std::copy_n(patch.bytes.begin() + source, count, expected.begin() + within);
                }
                if (sector == 1) expected[PayloadOffset + 7] = 0xEE;
                plan.Apply(sector, actual);
                Require(actual == expected, "Native reader order/continuation/highp oracle differs");
            }
            const std::vector<unsigned char> check(1024, 0x77);
            Ppf3 encoded(EncodePpf3(plan, check, std::string(InventoryDescription) + (highp ? "1" : "0")));
            Require(encoded.Description().starts_with(InventoryDescription)
                && encoded.Description()[InventoryDescription.size()] == (highp ? '1' : '0')
                && std::equal(check.begin(), check.end(), encoded.BlockCheck().begin()),
                "Native inventory source check or condition was lost");
            SectorBuilder decoded;
            encoded.ForEach([&](uint64_t offset, std::span<unsigned char> bytes) {
                decoded.AddRaw(offset, bytes);
                return true;
            });
            const auto roundTrip = decoded.Finish();
            for (uint32_t sector = 0; sector < 4; ++sector)
            {
                std::array<unsigned char, RawSectorSize> first{}, second{};
                plan.Apply(sector, first);
                roundTrip.Apply(sector, second);
                Require(first == second, "Inventory serialization changed writes");
            }
        }
        auto invalid = patches;
        invalid[0].sectorCount = 2;
        Reject([&] { CompileNativeInventory(invalid, false, overlay); });
        invalid = patches;
        invalid[0].firstSpan = 2048;
        Reject([&] { CompileNativeInventory(invalid, false, overlay); });
        invalid = patches;
        invalid[0].firstSector = 1;
        Reject([&] { CompileNativeInventory(invalid, false, overlay); });
        invalid = patches;
        invalid[1].bytes = {};
        Reject([&] { CompileNativeInventory(invalid, false, overlay); });
        const NativePatchView crossing {RawSectorSize - 1, 0, 3, 1, false, conditional};
        Reject([&] { CompileNativeInventory(std::span(&crossing, 1), false, {}); });
        Reject([&] { EncodePpf3({}, std::vector<unsigned char>(1024), std::string(51, 'x')); });
        SectorBuilder relocation;
        const std::vector<unsigned char> payload(2 * PayloadSize, 0x42);
        relocation.AddNativeBlock(60 * RawSectorSize + PayloadOffset, payload);
        relocation.AddRaw(30 * RawSectorSize + PayloadOffset + 12, last);
        const auto relocated = relocation.Finish();
        SectorReadProof proof;
        proof.IncludeFullPayloads(relocated);
        Require(proof.ExpectedCount() == 2, "Read proof included partial metadata writes");
        std::array<unsigned char, RawSectorSize> returned{};
        Require(proof.Observe(30, returned) == ReadProofEvent::None, "Metadata counted as a payload read");
        relocated.Apply(61, returned);
        returned[0] = 0x77;
        Require(proof.Observe(61, returned) == ReadProofEvent::First && proof.MatchedCount() == 1,
            "Out-of-order first payload read was not recognized");
        Require(proof.Observe(61, returned) == ReadProofEvent::None && proof.MatchedCount() == 1,
            "Repeated sector reads inflated proof coverage");
        relocated.Apply(60, returned);
        Require(proof.Observe(60, returned) == ReadProofEvent::Complete && proof.MatchedCount() == 2,
            "Read proof did not complete exact payload coverage");
        SectorReadProof mismatch;
        mismatch.IncludeFullPayloads(relocated);
        returned[PayloadOffset] ^= 1;
        Require(mismatch.Observe(60, returned) == ReadProofEvent::Mismatch, "Incorrect returned bytes passed proof");
        relocated.Apply(60, returned);
        Require(mismatch.Observe(60, returned) == ReadProofEvent::None && mismatch.MatchedCount() == 0,
            "A failed proof later reported success");
        proof = {};
        proof.IncludeFullPayloads(relocated);
        Require(proof.MatchedCount() == 0 && proof.ExpectedCount() == 2, "Read proof leaked across publication reset");
        Ppf3 relocationPpf(EncodePpf3(relocated, std::vector<unsigned char>(1024)));
        Require(relocationPpf.Description().starts_with(RelocationDescription), "Relocation diagnostic marker drifted");
        SectorBuilder decodedRelocation;
        Require(relocationPpf.ForEach([&](uint64_t offset, std::span<unsigned char> bytes) {
            decodedRelocation.AddRaw(offset, bytes);
            return true;
        }), "Relocation read proof PPF decoding failed");
        SectorReadProof decodedProof;
        Require(decodedProof.IncludeFullPayloads(decodedRelocation.Finish()) == 2,
            "PPF chunk boundaries lost full payload coverage");
        SectorBuilder single;
        single.AddRaw(60 * RawSectorSize + PayloadOffset, std::vector<unsigned char>(PayloadSize, 0x73));
        const auto singlePlan = single.Finish();
        SectorReadProof singleProof;
        singleProof.IncludeFullPayloads(singlePlan);
        singlePlan.Apply(60, returned);
        Require(singleProof.Observe(60, returned) == ReadProofEvent::Complete && singleProof.MatchedCount() == 1,
            "Single-sector proof failed to complete on its first read");
        SectorBuilder sparse;
        const std::array<unsigned char, 6> edge {1, 2, 3, 4, 5, 6};
        sparse.AddRaw(70 * RawSectorSize + PayloadOffset - 2, edge);
        sparse.AddRaw(70 * RawSectorSize + PayloadOffset + 100, last);
        sparse.AddRaw(70 * RawSectorSize + PayloadOffset + PayloadSize - 2, edge);
        sparse.AddRaw(71 * RawSectorSize + PayloadOffset + 17, last);
        sparse.AddRaw(72 * RawSectorSize + PayloadOffset - 1, override);
        sparse.AddRaw(73 * RawSectorSize + PayloadOffset + PayloadSize, override);
        const auto sparsePlan = sparse.Finish();
        SectorReadProof sparseProof, fullOnly;
        Require(fullOnly.IncludeFullPayloads(sparsePlan) == 0 && fullOnly.ExpectedCount() == 0,
            "Legacy relocation proof started accepting partial metadata");
        Require(sparseProof.Include(sparsePlan) == 2 && sparseProof.Include(sparsePlan) == 2
            && sparseProof.ExpectedCount() == 2, "Sparse payload runs inflated sector coverage");
        SectorBuilder overlapping;
        overlapping.AddRaw(70 * RawSectorSize + PayloadOffset + 101, override);
        const auto overlappingPlan = overlapping.Finish();
        Require(sparseProof.Include(overlappingPlan) == 1 && sparseProof.ExpectedCount() == 2,
            "Overlapping sparse proof added a duplicate sector");
        returned.fill(0x99);
        sparsePlan.Apply(70, returned);
        overlappingPlan.Apply(70, returned);
        returned[PayloadOffset - 1] ^= 1;
        returned[PayloadOffset + 50] ^= 1;
        returned[PayloadOffset + PayloadSize] ^= 1;
        Require(sparseProof.Observe(72, returned) == ReadProofEvent::None
            && sparseProof.Observe(73, returned) == ReadProofEvent::None,
            "Header/parity-only writes counted as payload reads");
        Require(sparseProof.Observe(70, returned) == ReadProofEvent::First
            && sparseProof.Observe(70, returned) == ReadProofEvent::None,
            "Sparse proof checked unpublished bytes or counted a repeated read");
        sparsePlan.Apply(71, returned);
        Require(sparseProof.Observe(71, returned) == ReadProofEvent::Complete
            && sparseProof.MatchedCount() == 2, "Sparse payload proof did not complete");
        bool immutable = false;
        try { sparseProof.Include(sparsePlan); }
        catch (const std::logic_error &) { immutable = true; }
        Require(immutable, "Sparse proof changed after observation");
        SectorReadProof sparseMismatch;
        sparseMismatch.Include(sparsePlan);
        sparsePlan.Apply(70, returned);
        returned[PayloadOffset + 101] ^= 1;
        Require(sparseMismatch.Observe(70, returned) == ReadProofEvent::Mismatch,
            "Sparse proof accepted an incorrect published byte");
        sparsePlan.Apply(70, returned);
        Require(sparseMismatch.Observe(70, returned) == ReadProofEvent::None
            && sparseMismatch.MatchedCount() == 0, "Rejected sparse proof later reported success");
        std::cout << "Ketchup native inventory ordering, conditions and serialization tests passed\n";
        return 0;
    }
    catch (const std::exception &error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
