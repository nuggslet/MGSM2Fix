#include "ketchup_native_bindings_bc1.h"
#include "ketchup_native_bindings_anniversary.h"
#include "ketchup_native_bindings_advance.h"
#include "ketchup_native_bindings_contra.h"
#include "ketchup_native_bindings_namco1.h"
#include "ketchup_native_bindings_namco2.h"
#include "ketchup_native_bindings_gradius.h"
#include "ketchup_native_bindings_gradius_assets.h"
#include "ketchup_native_bindings_gb.h"
#include "ketchup_native_bindings_night_cartridges.h"
#include "ketchup_native_bindings_gdarius_consumer.h"
#include "ketchup_native_bindings_mgs1_disc.h"
#include "ketchup_native_bindings_dominus_host.h"
#include "ketchup_native_bindings_dominus_glyph.h"
#include "ketchup_native_bindings_rayz_assets.h"
#include "ketchup_native_bindings_darius_assets.h"
#include "ketchup_native_bindings_gdarius_arcade.h"
#include "ketchup_native_bindings_rayz_arcade.h"
#include "ketchup_native_bindings_mgs1_division.h"
#include "ketchup_native_bindings_dominus_registry.h"
#include "ketchup_native_bindings_dominus_arcade.h"
#include "ketchup_native_bindings_darius_arcade.h"
#include "ketchup_native_bindings_contra_arcade.h"
#include "ketchup_native_bindings_night_arcade.h"
#include "ketchup_native_bindings_gradius_arcade.h"
#include "pe_image.h"
#include <Zydis/Zydis.h>
#include <iostream>
#include <string>

namespace
{
    using namespace Ketchup::NativeBindings;
    using namespace KetchupNativeTools;

    const Profile &Select(std::string_view name)
    {
        const std::array profiles {&Profiles::BC1::profile, &Profiles::Anniversary::profile,
            &Profiles::Advance::profile, &Profiles::Contra::profile, &Profiles::Namco1::profile,
            &Profiles::Namco2::profile, &Profiles::Gradius::profile, &Profiles::GB::profile,
            &Profiles::NightCartridges::profile, &Profiles::GDariusConsumer::profile, &Profiles::MGS1Disc::profile,
            &Profiles::DominusHost::profile, &Profiles::DominusGlyph::profile,
            &Profiles::RayzAssets::profile, &Profiles::DariusAssets::profile,
            &Profiles::GDariusArcade::profile, &Profiles::RayzArcade::profile,
            &Profiles::MGS1Division::profile, &Profiles::DominusArcadeRegistry::profile,
            &Profiles::DominusArcadeModule::profile, &Profiles::DariusArcade::profile, &Profiles::ContraArcade::profile,
            &Profiles::NightArcade::profile, &Profiles::GradiusArcade::profile,
            &Profiles::GradiusAssets::profile};
        for (const auto *profile : profiles)
            if (profile->name == name) return *profile;
        throw std::invalid_argument("Unknown fixture profile");
    }
    void Verify(const PEImage &fixture, const Profile &profile, const std::map<uint32_t, uint32_t> &expectedRvas = {})
    {
        Image bindings(fixture.image, static_cast<uintptr_t>(fixture.base), profile);
        if (profile.name == "MGS1Division")
        {
            constexpr std::array<std::pair<uint32_t, uint32_t>, 11> seeds {{
                {0x13A080, 0x1BCA880}, {0x1A4210, 0x1BCAB50}, {0x208780, 0x1BCAE30},
                {0x26C890, 0x1BCB100}, {0x2D4890, 0x1BCB3E0}, {0x33C8F0, 0x1BCB6B0},
                {0x3A2AD0, 0x1BCB990}, {0x409B10, 0x1BCBC70}, {0x470B70, 0x1BCBF40},
                {0x4D7810, 0x1BCC220}, {0x541740, 0x1BCC500}
            }};
            const auto owners = bindings.Owners(0x1BCA880, 0x2D0);
            if (owners.size() != seeds.size()) throw std::runtime_error("Subdivision fixture owner count changed");
            for (const auto &[entry, vertices] : seeds)
                if (std::find(owners.begin(), owners.end(), std::pair {
                    static_cast<uintptr_t>(fixture.base) + (expectedRvas.contains(entry) ? expectedRvas.at(entry) : entry),
                    static_cast<uintptr_t>(fixture.base) + vertices}) == owners.end())
                    throw std::runtime_error("Subdivision fixture bound the wrong vertex owner");
            return;
        }
        for (const auto &binding : profile.bindings)
        {
            if (profile.name == "DariusArcade" && binding.key == 0x3D580)
            {
                const auto owners = bindings.Owners(binding.key, 495);
                if (owners.size() != 2 || owners[0].first != fixture.base + 0x3D580
                    || owners[1].first != fixture.base + 0x3F840)
                    throw std::runtime_error("Darius F3 accelerator ownership changed");
                continue;
            }
            const auto expected = expectedRvas.contains(binding.key) ? expectedRvas.at(binding.key) : binding.key;
            if (bindings.Rva(binding.key) != expected)
                throw std::runtime_error("Fixture bound a different native owner than its offline seed: key "
                    + std::to_string(binding.key) + " resolved " + std::to_string(bindings.Rva(binding.key))
                    + " expected " + std::to_string(expected));
        }
    }
    void MoveCode(PEImage &fixture, const Binding &binding, uint32_t start)
    {
        const auto count = Read<uint16_t>(fixture.image, size_t(fixture.pe) + 6);
        const auto header = fixture.sectionTable + size_t(count) * 40;
        if (fixture.sections.empty() || header + 40 > fixture.sections.front().rva)
            throw std::runtime_error("Fixture has no room for the synthetic executable section");
        const auto moved = static_cast<uint32_t>(fixture.image.size());
        const auto size = (binding.extent + 4095) & ~uint32_t {4095};
        fixture.image.resize(fixture.image.size() + size, 0xCC);
        Store<uint16_t>(fixture.image, size_t(fixture.pe) + 6, static_cast<uint16_t>(count + 1));
        Store<uint32_t>(fixture.image, size_t(fixture.pe) + 24 + 56, static_cast<uint32_t>(fixture.image.size()));
        std::fill_n(fixture.image.begin() + header, 40, static_cast<unsigned char>(0));
        Store<uint32_t>(fixture.image, header + 8, size);
        Store<uint32_t>(fixture.image, header + 12, moved);
        Store<uint32_t>(fixture.image, header + 36, 0x60000020);
        std::copy_n(fixture.image.begin() + start, binding.extent, fixture.image.begin() + moved);
        auto codeEnd = binding.extent;
        for (const auto &fixup : binding.fixups)
            if (fixup.kind != Fixup::Kind::Address)
            {
                const auto value = Read<uint32_t>(fixture.image, size_t(moved) + fixup.offset) + moved - start;
                Store<uint32_t>(fixture.image, size_t(moved) + fixup.offset, value);
                if (fixup.kind == Fixup::Kind::ImageRvaData) codeEnd = (std::min)(codeEnd, fixup.offset);
            }

        ZydisDecoder decoder;
        if (!ZYAN_SUCCESS(ZydisDecoderInit(&decoder,
            fixture.machine == 0x8664 ? ZYDIS_MACHINE_MODE_LONG_64 : ZYDIS_MACHINE_MODE_LEGACY_32,
            fixture.machine == 0x8664 ? ZYDIS_STACK_WIDTH_64 : ZYDIS_STACK_WIDTH_32)))
            throw std::runtime_error("Cannot initialize relocation verifier");
        for (uint32_t position = 0; position < codeEnd;)
        {
            ZydisDecodedInstruction instruction {};
            ZydisDecodedOperand operands[ZYDIS_MAX_OPERAND_COUNT] {};
            if (!ZYAN_SUCCESS(ZydisDecoderDecodeFull(&decoder, fixture.image.data() + start + position,
                binding.extent - position, &instruction, operands)))
                throw std::runtime_error("Cannot decode moved fixture function");
            for (unsigned i = 0; i < instruction.operand_count_visible; ++i)
            {
                const auto &operand = operands[i];
                const auto memory = operand.type == ZYDIS_OPERAND_TYPE_MEMORY
                    && operand.mem.base == ZYDIS_REGISTER_RIP;
                const auto immediate = operand.type == ZYDIS_OPERAND_TYPE_IMMEDIATE && operand.imm.is_relative;
                if (!memory && !immediate)
                {
                    const auto relocate = [&](uint8_t offset, uint8_t width) {
                        if (width != 32 && width != 64) return;
                        const auto normalized = std::any_of(binding.fixups.begin(), binding.fixups.end(),
                            [&](const auto &fixup) { return fixup.kind == Fixup::Kind::Address
                                && fixup.offset == position + offset && fixup.bytes == width / 8; });
                        if (!normalized) return;
                        const auto at = size_t(start) + position + offset;
                        auto target = width == 32 ? Read<uint32_t>(fixture.image, at) : Read<uint64_t>(fixture.image, at);
                        if (target < fixture.base + start || target >= fixture.base + start + binding.extent) return;
                        target += moved - start;
                        if (width == 32)
                            Store<uint32_t>(fixture.image, size_t(moved) + position + offset, static_cast<uint32_t>(target));
                        else Store<uint64_t>(fixture.image, size_t(moved) + position + offset, target);
                    };
                    if (operand.type == ZYDIS_OPERAND_TYPE_MEMORY)
                        relocate(instruction.raw.disp.offset, instruction.raw.disp.size);
                    if (operand.type == ZYDIS_OPERAND_TYPE_IMMEDIATE)
                        for (const auto &value : instruction.raw.imm) relocate(value.offset, value.size);
                    continue;
                }
                ZyanU64 target;
                if (!ZYAN_SUCCESS(ZydisCalcAbsoluteAddress(&instruction, &operand,
                    fixture.base + start + position, &target)))
                    throw std::runtime_error("Cannot resolve moved fixture operand");
                if (target >= fixture.base + start && target < fixture.base + start + binding.extent)
                    target += moved - start;
                const auto displacement = static_cast<int64_t>(target)
                    - static_cast<int64_t>(fixture.base + moved + position + instruction.length);
                uint8_t width = instruction.raw.disp.size;
                uint8_t offset = instruction.raw.disp.offset;
                if (immediate)
                    for (const auto &value : instruction.raw.imm)
                        if (value.is_relative) { width = value.size; offset = value.offset; }
                if (width == 32 && displacement >= INT32_MIN && displacement <= INT32_MAX)
                    Store<int32_t>(fixture.image, size_t(moved) + position + offset, static_cast<int32_t>(displacement));
                else if (width == 8 && displacement >= INT8_MIN && displacement <= INT8_MAX)
                    Store<int8_t>(fixture.image, size_t(moved) + position + offset, static_cast<int8_t>(displacement));
                else throw std::runtime_error("Moved fixture operand exceeds its original encoding");
            }
            position += instruction.length;
        }
        std::fill_n(fixture.image.begin() + start, binding.extent, static_cast<unsigned char>(0xCC));
        fixture.sections.push_back({moved, size, true});
    }
}

int main(int argc, char **argv)
{
    try
    {
        if (argc < 3) throw std::invalid_argument("Usage: verify.exe profile PE-file [key=expected-RVA ...]");
        std::map<uint32_t, uint32_t> expected;
        for (int i = 3; i < argc; ++i)
        {
            const std::string argument(argv[i]);
            const auto split = argument.find('=');
            if (split == std::string::npos) throw std::invalid_argument("Invalid fixture RVA override");
            const auto number = [](const std::string &text) {
                size_t used;
                const auto value = std::stoull(text, &used, 0);
                if (used != text.size() || value > UINT32_MAX)
                    throw std::invalid_argument("Invalid fixture RVA override value");
                return static_cast<uint32_t>(value);
            };
            if (!expected.emplace(number(argument.substr(0, split)), number(argument.substr(split + 1))).second)
                throw std::invalid_argument("Duplicate fixture RVA override");
        }
        const auto &profile = Select(argv[1]);
        PEImage fixture(argv[2]);
        Verify(fixture, profile, expected);
        fixture.image[size_t(fixture.pe) + 8] ^= 0xA5;
        Verify(fixture, profile, expected);
        const auto bindingIterator = std::find_if(profile.bindings.begin(), profile.bindings.end(),
            [&](const auto &binding) { return !binding.reference.bytes && !binding.reference.addend
                && binding.chain.empty() && binding.executable
                && !(profile.name == "DariusArcade" && binding.key == 0x3D580); });
        if (bindingIterator == profile.bindings.end()) throw std::runtime_error("No direct fixture movement contract");
        const auto &binding = *bindingIterator;
        const auto moved = static_cast<uint32_t>(fixture.image.size());
        const auto start = expected.contains(binding.key) ? expected.at(binding.key) : binding.key;
        MoveCode(fixture, binding, start);
        for (const auto &dependent : profile.bindings)
            if (dependent.executable && dependent.chain.empty() && !dependent.reference.bytes
                && dependent.reference.addend >= 0 && static_cast<uint32_t>(dependent.reference.addend) < binding.extent
                && (expected.contains(dependent.key) ? expected.at(dependent.key) : dependent.key)
                    == start + static_cast<uint32_t>(dependent.reference.addend)
                && dependent.pattern == binding.pattern && dependent.digest == binding.digest
                && dependent.extent == binding.extent && dependent.adjustment == binding.adjustment)
                expected[dependent.key] = moved + static_cast<uint32_t>(dependent.reference.addend);
        Verify(fixture, profile, expected);
        std::cout << profile.name << ": " << profile.bindings.size()
            << " native contracts, unrelated-update rejection removed";
        std::cout << ", real function movement verified";
        std::cout << '\n';
        return 0;
    }
    catch (const std::exception &error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
