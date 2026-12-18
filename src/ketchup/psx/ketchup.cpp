#include "m2fix.h"
#include "sqhook.h"
#include "ketchup.h"
#include "ketchup_native.h"
#include "ketchup_ppf.h"
#include "ketchup_package.h"
#include "ketchup_legacy.h"

#include <algorithm>

#include "sqemutask.h"
#include "sqglobals.h"
#include "sqsystemdata.h"

template<Squirk Q>
bool SQKetchup<Q>::ApplyBlock(HSQUIRRELVM<Q> v, Ketchup_TitleInfo & title, Ketchup_VersionInfo & version,
    Ketchup_DiskInfo & disk, uint64_t offset, const unsigned char *data, size_t size)
{
    if (UseNative) {
        if (!KetchupNative::Add(offset, { data, size })) {
            return false;
        }
    } else {
        Sqrat::Array<Q> block(v, size);
        for (size_t i = 0; i < size; i++) {
            block.SetValue(i, data[i]);
        }
#ifndef _WIN64
        SQEmuTask<Q>::EntryCdRomPatch(static_cast<SQInteger>(offset), block);
#else
        SQEmuTask<Q>::EntryCdRomPatch(static_cast<SQInteger>(offset), false, block);
#endif
        spdlog::info("[SQ] [Ketchup] CD-ROM write 0x{:08x} with {} bytes.", offset, size);
    }

    // Keep the write so ReportOverlaps() can find two patches that disagree
    // about the same disc byte. Only until the folder is done, and only up to a
    // limit - a patch set can be megabytes, and this is a diagnostic.
    if (!WritesTruncated) {
        if (WriteBytes + size > WriteByteLimit) {
            WritesTruncated = true;
            spdlog::debug("[SQ] [Ketchup] Overlap tracking stopped after {} bytes.", WriteBytes);
        } else {
            Writes.push_back({ offset, WriteSource, std::vector<unsigned char>(data, data + size) });
            WriteBytes += size;
        }
    }

    // The CD-ROM write above is enough for anything the game reads off the disc
    // at runtime (stage overlays, RADIO.DAT and friends), but not for the boot
    // executable: the Master Collection never reads that from the disc, it
    // preloads it from a ROM snapshot. Those bytes have to be written straight
    // to machine memory instead - and writing them here does not stick, because
    // the Master Collection finishes setting up machine memory *after* the disk
    // patch is entered and discards most of it. So collect the mapped writes
    // and let Update() apply them once the machine is actually up.
    size_t mapped = 0, mirrored = 0, tail = 0;
    for (size_t i = 0; i < size; i++) {
        uint64_t position = offset + i;
        if (position < disk.ram_base || position >= (disk.ram_base + disk.ram_range)) {
            continue;
        }

        mapped++;
        unsigned int address = static_cast<unsigned int>(position - disk.ram_base);
        unsigned int sector = address / PSX_SectorRange;
        unsigned int pos = address % PSX_SectorRange;

        // A raw sector is 2352 bytes of which 2048 are payload. The rest - the
        // header and the EDC/ECC tail - is not part of the file, so a write
        // that runs into it reaches the disc image and never the RAM mirror.
        // That used to be silent: the log said the patch loaded while the bytes
        // were quietly gone. An executable patch built without splitting its
        // runs at the payload boundary loses exactly this way.
        if (pos >= PSX_SectorSize) {
            tail++;
            continue;
        }

        unsigned int ram = PSX_ImageBase + (sector * PSX_SectorSize) + pos;

        // Coalesce runs so verification stays cheap.
        if (!RamPatches.empty()) {
            auto & last = RamPatches.back();
            if (last.address + last.data.size() == ram) {
                last.data.push_back(data[i]);
                mirrored++;
                continue;
            }
        }
        RamPatches.push_back({ ram, { data[i] } });
        mirrored++;
    }

    if (tail) {
        spdlog::warn("[SQ] [Ketchup] {} of {} bytes written at 0x{:08x} fall outside the sector's"
                     " 2048-byte data area and will not reach game memory ({} of {} mapped bytes will)."
                     " The patch author should split its writes at 2048-byte boundaries.",
            tail, size, offset, mirrored, mapped);
    }

    return true;
}

template<Squirk Q>
void SQKetchup<Q>::ReportOverlaps()
{
    if (Writes.size() > 1) {
        std::vector<const Ketchup_Write *> order;
        order.reserve(Writes.size());
        for (auto & write : Writes) {
            order.push_back(&write);
        }
        std::sort(order.begin(), order.end(),
            [](const Ketchup_Write *a, const Ketchup_Write *b) { return a->offset < b->offset; });

        unsigned int reports = 0;
        for (size_t i = 0; i + 1 < order.size() && reports < 8; i++) {
            const Ketchup_Write *a = order[i];
            uint64_t end = a->offset + a->data.size();
            for (size_t j = i + 1; j < order.size() && order[j]->offset < end; j++) {
                const Ketchup_Write *b = order[j];
                if (a->source == b->source) {
                    continue;
                }

                // Agreeing on a byte is harmless whoever writes it last; only a
                // disagreement makes the outcome depend on load order.
                uint64_t to = (std::min)(end, b->offset + b->data.size());
                uint64_t differs = 0, first = 0;
                for (uint64_t p = b->offset; p < to; p++) {
                    if (a->data[p - a->offset] == b->data[p - b->offset]) {
                        continue;
                    }
                    if (!differs) {
                        first = p;
                    }
                    differs++;
                }
                if (!differs) {
                    continue;
                }

                reports++;
                spdlog::warn("[SQ] [Ketchup] {} and {} conflict: {} of {} shared bytes from 0x{:08x}"
                             " differ (first at 0x{:08x}). The patch whose file name sorts last wins.",
                    WriteSources[a->source], WriteSources[b->source], differs, to - b->offset, b->offset, first);
                break;
            }
        }
    }

    Writes.clear();
    Writes.shrink_to_fit();
    WriteSources.clear();
    WriteBytes = 0;
    WritesTruncated = false;
}

template<Squirk Q>
void SQKetchup<Q>::Audit()
{
    // Every byte, not just the first of each run, so a foreign write that lands
    // mid-run is seen. Reported once per run, a few runs at most, and never
    // repaired here: the point is to know, not to start a tug of war.
    for (auto & patch : RamPatches) {
        if (RamAuditSeen.contains(patch.address)) {
            continue;
        }
        size_t first = patch.data.size(), count = 0;
        for (size_t i = 0; i < patch.data.size(); i++) {
            if ((SQEmuTask<Q>::GetRamValue(CHAR_BIT, patch.address + i) & 0xFF) != patch.data[i]) {
                if (first == patch.data.size()) {
                    first = i;
                }
                count++;
            }
        }
        if (count == 0) {
            continue;
        }
        RamAuditSeen.insert(patch.address);
        if (++RamAuditReports > 16) {
            return;
        }
        std::string want, have;
        for (size_t i = first; i < patch.data.size() && i < first + 8; i++) {
            want += fmt::format("{:02x}", patch.data[i]);
            have += fmt::format("{:02x}", SQEmuTask<Q>::GetRamValue(CHAR_BIT, patch.address + i) & 0xFF);
        }
        spdlog::warn("[SQ] [Ketchup] RAM patch at 0x{:08x} ({} bytes) was overwritten by the game:"
                     " {} bytes differ from +{} (0x{:08x}), expected {} found {}.",
            patch.address, patch.data.size(), count, first, patch.address + first, want, have);
    }
}

template<Squirk Q>
void SQKetchup<Q>::ApplyComposedRam()
{
    try {
        const auto writes = KetchupNative::ComposedRamWrites();
        const auto changed = RepairRamPatches(
            writes, [](unsigned address) { return SQEmuTask<Q>::GetRamValue(CHAR_BIT, address); },
            [](unsigned address, unsigned char value) { SQEmuTask<Q>::SetRamValue(CHAR_BIT, address, value); });
        if (changed) {
            spdlog::info("[Ketchup] Mods applied to game memory: {} bytes changed.", changed);
            spdlog::debug("[Ketchup] Boot RAM: {} changed bytes across {} spans.", changed, writes.size());
        }
    }
    catch (const std::runtime_error & error) {
        spdlog::critical("[Ketchup] Could not apply mods to game memory: {}. The game will now close.", error.what());
        std::terminate();
    }
    catch (const std::logic_error & error) {
        spdlog::critical("[Ketchup] Could not apply mods to game memory: {}. The game will now close.", error.what());
        std::terminate();
    }
}

template<Squirk Q>
void SQKetchup<Q>::Update()
{
    if (RamPatches.empty()) {
        return;
    }

    // Mid disc swap - the image is being torn down, leave it alone.
    if (SQHook<Q>::IsCdRomShellOpen()) {
        return;
    }

    // Bound retries for recurring foreign writers. Inspect every byte, including
    // interior bytes, but write only differences rather than the entire image.
    unsigned int interval = RamCheckInterval * (RamApplies < 8 ? 1 : 16);
    if (RamTick++ % interval != 0) {
        return;
    }
    const size_t bytes = RepairRamPatches(
        RamPatches, [](unsigned address) { return SQEmuTask<Q>::GetRamValue(CHAR_BIT, address); },
        [](unsigned address, unsigned char value) { SQEmuTask<Q>::SetRamValue(CHAR_BIT, address, value); });
    if (!bytes) {
        return;
    }

    // Only worth logging the first few; after that it is a reapply loop and the
    // log would drown in it.
    if (++RamApplies <= 4) {
        spdlog::info("[SQ] [Ketchup] Applied {} bytes of RAM patches in {} blocks (pass {}).", bytes, RamPatches.size(),
            RamApplies);
    }
}

template<Squirk Q>
int SQKetchup<Q>::MetaPPF_FileId(std::ifstream & data, int version)
{
    unsigned int magic;
    int length;

    int index = 0;
    if (version == 2) {
        index = 4;
    } else {
        index = 2;
    }

    data.seekg(-(index + 4), std::ios_base::end);
    data.read(reinterpret_cast<char *>(&magic), sizeof(magic));

    if (magic != 'ZID.') {
        return 0;
    }

    data.seekg(-index, std::ios_base::end);
    data.read(reinterpret_cast<char *>(&length), index);
    return length;
}

template<Squirk Q>
bool SQKetchup<Q>::ApplyPPF3(HSQUIRRELVM<Q> v, Ketchup_TitleInfo & title, Ketchup_VersionInfo & version,
    Ketchup_DiskInfo & disk, std::ifstream & data)
{
    if (UseNative) {
        data.seekg(0, std::ios_base::end);
        const auto length = data.tellg();
        if (length < 0) {
            spdlog::error("[Ketchup] Could not determine the PPF patch size; not applied.");
            return false;
        }
        std::vector<unsigned char> bytes(static_cast<size_t>(length));
        data.seekg(0, std::ios_base::beg);
        if (!data.read(reinterpret_cast<char *>(bytes.data()), static_cast<std::streamsize>(bytes.size()))) {
            spdlog::error("[Ketchup] Could not read the complete PPF patch file; not applied.");
            return false;
        }
        try {
            Ketchup::Ppf3 patch(std::move(bytes));
            if (!patch.IsRawImage()) {
                spdlog::error("[Ketchup] PPF patches made for GI images are not supported; not applied.");
                return false;
            }
            spdlog::debug("[Ketchup] PPF3: {} records, {}{}.", patch.RecordCount(),
                patch.HasUndo() ? "with undo data" : "no undo data",
                patch.HasBlockCheck() ? ", block check present (skipped, unverifiable here)" : "");
            const bool observe = !M2Config::sKetchupInventoryDirectory.empty()
                && patch.Description().starts_with(Ketchup::RelocationDescription);
            Ketchup::SectorBuilder proof;
            const bool applied = patch.ForEach([&](uint64_t offset, std::span<unsigned char> record) {
                for (const auto & [address, value] : RecordOverrides) {
                    if (address >= offset && address - offset < record.size()) {
                        record[static_cast<size_t>(address - offset)] = value;
                    }
                }
                if (observe) {
                    proof.AddRaw(offset, record);
                }
                return ApplyBlock(v, title, version, disk, offset, record.data(), record.size());
            });
            if (applied && observe) {
                KetchupNative::ObserveRelocation(proof.Finish());
            }
            return applied;
        }
        catch (const std::invalid_argument & error) {
            spdlog::error("[Ketchup] Invalid PPF patch, not applied: {}.", error.what());
            return false;
        }
    }

    unsigned char ppfmem[512];
    int length = MetaPPF_FileId(data, 3);

    unsigned char image_type, block_check, undo;
    data.seekg(56, std::ios_base::beg);
    data.read(reinterpret_cast<char *>(&image_type), sizeof(image_type));
    data.read(reinterpret_cast<char *>(&block_check), sizeof(block_check));
    data.read(reinterpret_cast<char *>(&undo), sizeof(undo));
    if (!data) {
        spdlog::warn("[SQ] [Ketchup] PPF3 header is truncated; not applied.");
        return false;
    }

    data.seekg(0, std::ios_base::end);
    std::streamoff total = data.tellg();

    // The block check is 1024 bytes of the ORIGINAL image at 0x9320, there so a
    // tool can refuse a patch aimed at a different release. This fix has no way
    // to read the image back - the emulator interface only writes - so the
    // bytes are skipped, as they always were. Saying so beats implying it was
    // checked.
    std::streamoff pos = block_check ? 1084 : 60;
    std::streamoff end = total;
    if (length) {
        end -= (length + 18 + 16 + 2);
    }

    if (end < pos || end > total) {
        spdlog::warn("[SQ] [Ketchup] PPF3 is {} byte(s), too short for its own header"
                     " (records would start at {} and end at {}); not applied.",
            total, pos, end);
        return false;
    }

    // Validate the whole record chain BEFORE writing anything. A malformed file
    // used to be walked to a count that never reached zero, applying garbage in
    // a loop and filling the log - which is what a 50-byte description field
    // overrun did once, for 306 MB. A patch is now either wholly good or wholly
    // refused.
    std::streamoff scan = pos;
    uint64_t records = 0;
    uint64_t offset;
    unsigned char anz;
    while (scan < end) {
        if (end - scan < 9) {
            spdlog::warn("[SQ] [Ketchup] PPF3 has {} trailing byte(s) after its last"
                         " whole record; not applied.",
                end - scan);
            return false;
        }

        data.seekg(scan + 8, std::ios_base::beg);
        data.read(reinterpret_cast<char *>(&anz), sizeof(anz));
        if (!data) {
            spdlog::warn("[SQ] [Ketchup] PPF3 record at {} could not be read; not applied.", scan);
            return false;
        }
        if (anz == 0) {
            spdlog::warn("[SQ] [Ketchup] PPF3 record at {} has a zero length; not applied.", scan);
            return false;
        }

        std::streamoff span = 9 + static_cast<std::streamoff>(anz) * (undo ? 2 : 1);
        if (end - scan < span) {
            spdlog::warn("[SQ] [Ketchup] PPF3 record at {} runs {} byte(s) past the end"
                         " of the file; not applied.",
                scan, span - (end - scan));
            return false;
        }

        scan += span;
        records++;
    }

    spdlog::debug("[SQ] [Ketchup] PPF3 image type {}, {} record(s), {}{}.", image_type, records,
        undo ? "with undo data" : "no undo data",
        block_check ? ", block check present (skipped, unverifiable here)" : "");

    // The scan above may have left the stream at end-of-file; a seek on a
    // stream in that state is not obliged to do anything useful.
    data.clear();

    while (pos < end) {
        data.seekg(pos, std::ios_base::beg);
        data.read(reinterpret_cast<char *>(&offset), sizeof(offset));
        data.read(reinterpret_cast<char *>(&anz), sizeof(anz));
        data.read(reinterpret_cast<char *>(ppfmem), anz);
        if (!data) {
            spdlog::warn("[SQ] [Ketchup] PPF3 read failed at {}; the file was changed while it was"
                         " being applied.",
                pos);
            return false;
        }

        // English mission text must follow GrenadeDelayFix even when no texture
        // addon is active. The companion pins the PPF and its five digit offsets.
        for (const auto & [address, value] : RecordOverrides) {
            if (address >= offset && address - offset < anz) {
                ppfmem[static_cast<size_t>(address - offset)] = value;
            }
        }
        if (!ApplyBlock(v, title, version, disk, offset, ppfmem, anz)) {
            return false;
        }

        pos += 9 + static_cast<std::streamoff>(anz) * (undo ? 2 : 1);
    }

    return true;
}

template<Squirk Q>
bool SQKetchup<Q>::Apply(HSQUIRRELVM<Q> v, Ketchup_TitleInfo & title, Ketchup_VersionInfo & version,
    Ketchup_DiskInfo & disk, std::ifstream & data)
{
    if (UseNative) {
        return ApplyPPF3(v, title, version, disk, data);
    }

    unsigned int magic;
    data.seekg(0, std::ios_base::beg);
    data.read(reinterpret_cast<char *>(&magic), sizeof(magic));

    switch (magic) {
        case '3FPP': return ApplyPPF3(v, title, version, disk, data);
        default: return false;
    }
}

template<Squirk Q>
std::filesystem::path SQKetchup<Q>::RootPath(
    Ketchup_TitleInfo & title, Ketchup_VersionInfo & version, Ketchup_DiskInfo & disk, std::string base)
{
    std::filesystem::path root(base);
    root /= title.name;
    if (title.versions.size() > 1) {
        root /= version.name;
    }
    if (version.disks.size() > 1) {
        char no[] = "0";
        *no += disk.id;
        root /= no;
    }

    return root;
}

template<Squirk Q>
bool SQKetchup<Q>::ProcessBuiltins(
    HSQUIRRELVM<Q> v, Ketchup_TitleInfo & title, Ketchup_VersionInfo & version, Ketchup_DiskInfo & disk)
{
    auto *patches = M2Fix::GameInstance().SQKetchupPatches();
    if (!patches) {
        return true;
    }

    for (auto & patch : *patches) {
        if (patch.title != title.id) {
            continue;
        }
        if (patch.version != version.name) {
            continue;
        }
        if (patch.disk != disk.id) {
            continue;
        }
        if (patch.data.empty()) {
            continue;
        }

        spdlog::info("[SQ] [Ketchup] Applying built-in patch {} to {} {} disk {}.", patch.name, title.name,
            version.name, disk.id);
        WriteSource = static_cast<unsigned int>(WriteSources.size());
        WriteSources.push_back("built-in " + patch.name);
        if (!ApplyBlock(v, title, version, disk, patch.offset, patch.data.data(), patch.data.size())) {
            return false;
        }
    }

    return true;
}

template<Squirk Q>
bool SQKetchup<Q>::ProcessDisk(
    HSQUIRRELVM<Q> v, Ketchup_TitleInfo & title, Ketchup_VersionInfo & version, Ketchup_DiskInfo & disk)
{
    std::filesystem::directory_entry root { RootPath(title, version, disk) };
    std::vector<Ketchup::Packages::Package> packages;
    const auto rejectSelection = [](const char *error) {
        spdlog::error("[Ketchup] The selected mods could not be applied: {}.", error);
        if (UseNative) {
            KetchupNative::Reject();
        }
    };
    try {
        if (root.exists() && root.is_directory()) {
            packages = Ketchup::Packages::Discover(root.path());
        }
    }
    catch (const nlohmann::json::exception & error) {
        rejectSelection(error.what());
        return false;
    }
    catch (const std::runtime_error & error) {
        rejectSelection(error.what());
        return false;
    }
    catch (const std::logic_error & error) {
        rejectSelection(error.what());
        return false;
    }

    Ketchup_PatchPlan plan;
    if (root.exists() && root.is_directory()) {
        std::set<std::string> ids;
        for (const auto & package : packages) {
            ids.insert(package.id);
        }
        plan = M2Fix::GameInstance().SQKetchupPlan(root.path(), title, version, disk, ids);
    }
    std::erase_if(plan.patches, [](const auto & patch) { return patch.path.filename() == L"ketchup-legacy.json"; });
    for (const auto & message : plan.messages) {
        spdlog::info("[SQ] [Ketchup] {}", message);
    }
    // Game settings can switch off a package; anything requiring it goes too.
    for (bool removed = true; removed;) {
        removed = false;
        std::erase_if(packages, [&](const auto & package) {
            if (const auto setting = plan.disabledPackages.find(package.id); setting != plan.disabledPackages.end()) {
                spdlog::info("[Ketchup] Skipping mod {}: {}.", package.id, setting->second);
                return removed = true;
            }
            for (const auto & dependency : package.dependencies) {
                if (plan.disabledPackages.contains(dependency)) {
                    spdlog::info("[Ketchup] Skipping mod {}: it requires {}.", package.id, dependency);
                    plan.disabledPackages.emplace(package.id, "it requires " + dependency);
                    return removed = true;
                }
            }
            return false;
        });
    }
    if (!packages.empty() && !UseNative) {
        rejectSelection("Enabled packages require [Ketchup] Enabled and the supported x64 backend");
        return false;
    }
    const auto extension = [](const std::filesystem::path & path) {
        auto value = path.extension().wstring();
        for (auto & letter : value) {
            if (letter >= L'A' && letter <= L'Z') {
                letter += L'a' - L'A';
            }
        }
        return value;
    };
    const auto wholeDisc = [&](const auto & patch) {
        const auto value = extension(patch.path);
        return value == L".xdelta" || value == L".xdelta3" || value == L".vcdiff";
    };
    const auto discPatches = std::count_if(plan.patches.begin(), plan.patches.end(), wholeDisc);
    const bool hasPpf = std::any_of(
        plan.patches.begin(), plan.patches.end(), [&](const auto & patch) { return extension(patch.path) == L".ppf"; });
    if (UseNative) {
        const auto official = KetchupNative::PrepareOfficialRam(disk.ram_base, disk.ram_range);
        if (!official || !official->ForEachNativeBlock([&](uint64_t offset, std::span<const unsigned char> bytes) {
                return KetchupNative::Add(offset, bytes);
            })) {
            return false;
        }
    }
    // Built-ins remain above official patches and below selected mods.
    if (!ProcessBuiltins(v, title, version, disk)) {
        return false;
    }
    bool semanticBaseline = false;
    if (UseNative && (discPatches || hasPpf || !packages.empty())) {
        try {
            semanticBaseline = KetchupNative::HasCompositionBaseline();
        }
        catch (const std::runtime_error & error) {
            rejectSelection(error.what());
            return false;
        }
    }
    const bool importLegacy = (discPatches && (hasPpf || !packages.empty() || semanticBaseline))
        || (hasPpf && (!packages.empty() || semanticBaseline));
    if (discPatches || importLegacy) {
        if (!UseNative || discPatches > 1
            || std::any_of(plan.patches.begin(), plan.patches.end(), [&](const auto & patch) {
                   const auto value = extension(patch.path);
                   return value == L".bps" || value == L".ips" || value == L".ips32";
               })) {
            rejectSelection(
                "Only one whole-disc xdelta can be combined with PPF patches and mod packages, and loose BPS/IPS/IPS32 patches are not supported");
            return false;
        }
    }

    spdlog::info("[SQ] [Ketchup] base path is {}.", root.path().string());

    if (importLegacy) {
        std::vector<Ketchup::Legacy::Selection> selected;
        for (const auto & patch : plan.patches) {
            if (wholeDisc(patch) || extension(patch.path) == L".ppf") {
                selected.push_back({ wholeDisc(patch) ? Ketchup::PatchFormat::Xdelta : Ketchup::PatchFormat::Ppf3,
                    patch.path, patch.overrides, patch.group });
            }
        }
        const auto prepared = KetchupNative::PrepareLegacy(std::move(selected), std::move(packages));
        if (!prepared) {
            return false;
        }
        WriteSource = static_cast<unsigned int>(WriteSources.size());
        WriteSources.push_back("native legacy import");
        if (!prepared->ForEachNativeBlock([&](uint64_t offset, std::span<const unsigned char> bytes) {
                return ApplyBlock(v, title, version, disk, offset, bytes.data(), bytes.size());
            })) {
            KetchupNative::Reject();
            return false;
        }
        const auto companions = std::count_if(plan.patches.begin(), plan.patches.end(),
            [&](const auto & patch) { return !wholeDisc(patch) && extension(patch.path) != L".ppf"; });
        if (companions) {
            spdlog::info("[Ketchup] Ignored {} non-patch files in the mod folder.", companions);
        }
        ReportOverlaps();
        return true;
    } else if (discPatches) {
        const auto & patch = *std::find_if(plan.patches.begin(), plan.patches.end(), wholeDisc);
        const auto boot = KetchupNative::PrepareDiscXdelta(patch.path, disk.ram_base, disk.ram_range);
        if (!boot) {
            return false;
        }
        WriteSource = static_cast<unsigned int>(WriteSources.size());
        WriteSources.push_back(patch.path.filename().string());
        if (!boot->ForEachNativeBlock([&](uint64_t offset, std::span<const unsigned char> bytes) {
                return ApplyBlock(v, title, version, disk, offset, bytes.data(), bytes.size());
            })) {
            KetchupNative::Reject();
            return false;
        }
        spdlog::info("[SQ] [Ketchup] loaded whole-disc xdelta {}.", patch.path.string());
    }

    if (!root.exists() || !root.is_directory()) {
        ReportOverlaps();
        return true;
    }

    bool baselineValid = true;
    for (const auto & patch : plan.patches) {
        if (wholeDisc(patch)) {
            continue;
        }
        std::ifstream data(patch.path, std::ios::in | std::ios::binary);
        RecordOverrides = patch.overrides;
        WriteSource = static_cast<unsigned int>(WriteSources.size());
        WriteSources.push_back(patch.path.filename().string());
        if (Apply(v, title, version, disk, data)) {
            spdlog::info("[SQ] [Ketchup] loaded {} ({} configured byte overrides).", patch.path.string(),
                patch.overrides.size());
        } else {
            auto extension = patch.path.extension().wstring();
            for (auto & letter : extension) {
                if (letter >= L'A' && letter <= L'Z') {
                    letter += L'a' - L'A';
                }
            }
            if (extension == L".ppf") {
                baselineValid = false;
            }
            spdlog::error("[SQ] [Ketchup] Could not load {}.", patch.path.string());
        }
    }
    RecordOverrides.clear();

    if (!packages.empty()) {
        // Legacy selection is unchanged; packages form a separate, final transaction.
        // Ignore unrelated text/companion files, but not a failed baseline PPF.
        if (!baselineValid) {
            spdlog::error("[Ketchup] A selected PPF patch failed to load, so mod packages were not applied.");
            KetchupNative::Reject();
            ReportOverlaps();
            return false;
        }
        const auto prepared = KetchupNative::PreparePackages(std::move(packages));
        if (!prepared) {
            ReportOverlaps();
            return false;
        }
        WriteSource = static_cast<unsigned int>(WriteSources.size());
        WriteSources.push_back("native package stack");
        const bool applied = prepared->ForEachNativeBlock([&](uint64_t offset, std::span<const unsigned char> bytes) {
            return ApplyBlock(v, title, version, disk, offset, bytes.data(), bytes.size());
        });
        if (!applied) {
            KetchupNative::Reject();
            ReportOverlaps();
            return false;
        }
    }

    // After the whole folder, because a collision is between two of its files.
    ReportOverlaps();

    return true;
}

template<Squirk Q>
bool SQKetchup<Q>::ProcessVersion(HSQUIRRELVM<Q> v, Ketchup_TitleInfo & title, Ketchup_VersionInfo & version)
{
    for (auto & disk : version.disks) {
        if (disk.id != SQGlobals<Q>::GetDisk()) {
            continue;
        }
        return ProcessDisk(v, title, version, disk);
    }

    return false;
}

template<Squirk Q>
bool SQKetchup<Q>::ProcessTitle(HSQUIRRELVM<Q> v, Ketchup_TitleInfo & title)
{
    for (auto & version : title.versions) {
        if (version.name != SQSystemData<Q>::SettingETC::GetVersion()) {
            continue;
        }
        return ProcessVersion(v, title, version);
    }

    return false;
}

template<Squirk Q>
void SQKetchup<Q>::ResetRam()
{
    RamPatches.clear();
    RamTick = 0;
    RamApplies = 0;
    RamAuditReports = 0;
    RamAuditSeen.clear();
}

template<Squirk Q>
bool SQKetchup<Q>::Process(HSQUIRRELVM<Q> v)
{
    ResetRam();
    Writes.clear();
    WriteSources.clear();
    WriteSource = 0;
    WriteBytes = 0;
    WritesTruncated = false;

    auto *titles = M2Fix::GameInstance().SQKetchupHook();
    if (!titles) {
        return false;
    }

    UseNative = KetchupNative::Begin(
        std::to_string(SQGlobals<Q>::GetTitle()) + "/" + SQSystemData<Q>::SettingETC::GetVersion());
    for (auto & title : *titles) {
        if (title.id != SQGlobals<Q>::GetTitle()) {
            continue;
        }
        bool result = ProcessTitle(v, title);
        if (UseNative && !result) {
            KetchupNative::Reject();
        }
        if (UseNative && !KetchupNative::Publish(RamPatches)) {
            RamPatches.clear();
            result = false;
        }
        if (UseNative && result) {
            ApplyComposedRam();
        }
        UseNative = false;
        NormalizeRamPatches(RamPatches);
        return result;
    }

    if (UseNative) {
        KetchupNative::Publish(RamPatches);
    }
    UseNative = false;
    return false;
}

template bool SQKetchup<Squirk::Standard>::Process(HSQUIRRELVM<Squirk::Standard> v);
template bool SQKetchup<Squirk::AlignObject>::Process(HSQUIRRELVM<Squirk::AlignObject> v);
template bool SQKetchup<Squirk::StandardShared>::Process(HSQUIRRELVM<Squirk::StandardShared> v);
template bool SQKetchup<Squirk::AlignObjectShared>::Process(HSQUIRRELVM<Squirk::AlignObjectShared> v);

template void SQKetchup<Squirk::Standard>::Audit();
template void SQKetchup<Squirk::AlignObject>::Audit();
template void SQKetchup<Squirk::StandardShared>::Audit();
template void SQKetchup<Squirk::AlignObjectShared>::Audit();

template void SQKetchup<Squirk::Standard>::Update();
template void SQKetchup<Squirk::AlignObject>::Update();
template void SQKetchup<Squirk::StandardShared>::Update();
template void SQKetchup<Squirk::AlignObjectShared>::Update();

template void SQKetchup<Squirk::Standard>::ApplyComposedRam();
template void SQKetchup<Squirk::AlignObject>::ApplyComposedRam();
template void SQKetchup<Squirk::StandardShared>::ApplyComposedRam();
template void SQKetchup<Squirk::AlignObjectShared>::ApplyComposedRam();

template void SQKetchup<Squirk::Standard>::ResetRam();
template void SQKetchup<Squirk::AlignObject>::ResetRam();
template void SQKetchup<Squirk::StandardShared>::ResetRam();
template void SQKetchup<Squirk::AlignObjectShared>::ResetRam();
