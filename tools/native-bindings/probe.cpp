#include <Zydis/Zydis.h>
#include <nlohmann/json.hpp>
#include "pe_image.h"
#include <algorithm>
#include <cstring>
#include <fstream>
#include <iostream>
#include <map>
#include <span>
#include <vector>
#include <set>

namespace
{
    using Json = nlohmann::json;
    Json Decode(const ZydisDecoder &decoder, std::span<const unsigned char> image,
        uintptr_t base, uint32_t rva)
    {
        ZydisDecodedInstruction instruction {};
        ZydisDecodedOperand operands[ZYDIS_MAX_OPERAND_COUNT] {};
        if (!ZYAN_SUCCESS(ZydisDecoderDecodeFull(&decoder, image.data() + rva,
            image.size() - rva, &instruction, operands))) return nullptr;
        ZydisFormatter formatter;
        char assembly[256];
        if (!ZYAN_SUCCESS(ZydisFormatterInit(&formatter, ZYDIS_FORMATTER_STYLE_INTEL))
            || !ZYAN_SUCCESS(ZydisFormatterFormatInstruction(&formatter, &instruction, operands,
                instruction.operand_count_visible, assembly, sizeof(assembly), base + rva, nullptr)))
            throw std::runtime_error("Cannot format native instruction");
        Json refs = Json::array();
        Json writes = Json::array(), tables = Json::array(), indexed = Json::array();
        int imageBase = 0;
        const auto pointerBits = instruction.machine_mode == ZYDIS_MACHINE_MODE_LONG_64 ? 64 : 32;
        const auto reg = [&](ZydisRegister value) {
            return static_cast<int>(ZydisRegisterGetLargestEnclosing(instruction.machine_mode, value));
        };
        for (unsigned i = 0; i < instruction.operand_count; ++i)
            if (operands[i].type == ZYDIS_OPERAND_TYPE_REGISTER
                && (operands[i].actions & ZYDIS_OPERAND_ACTION_MASK_WRITE))
                writes.push_back(reg(operands[i].reg.value));
        for (unsigned i = 0; i < instruction.operand_count_visible; ++i)
        {
            const auto &operand = operands[i];
            if (operand.type == ZYDIS_OPERAND_TYPE_MEMORY && instruction.raw.disp.size == 32
                && static_cast<uint64_t>(instruction.raw.disp.value) >= base
                && static_cast<uint64_t>(instruction.raw.disp.value) - base < image.size())
                refs.push_back({{"offset", instruction.raw.disp.offset}, {"bytes", 4},
                    {"relative", false}, {"target", static_cast<uint64_t>(instruction.raw.disp.value) - base},
                    {"kind", "memory"}});
            if (operand.type == ZYDIS_OPERAND_TYPE_MEMORY && operand.mem.base != ZYDIS_REGISTER_NONE
                && instruction.raw.disp.size == 32 && instruction.raw.disp.value >= 0
                && static_cast<uint64_t>(instruction.raw.disp.value) < image.size())
                indexed.push_back({{"base", static_cast<int>(ZydisRegisterGetLargestEnclosing(
                    instruction.machine_mode, operand.mem.base))},
                    {"index", operand.mem.scale == 1 ? static_cast<int>(ZydisRegisterGetLargestEnclosing(
                        instruction.machine_mode, operand.mem.index)) : 0}, {"target", instruction.raw.disp.value},
                    {"offset", instruction.raw.disp.offset}});
            if (operand.type == ZYDIS_OPERAND_TYPE_MEMORY && operand.mem.index != ZYDIS_REGISTER_NONE
                && operand.mem.scale == 4 && instruction.raw.disp.size == 32
                && instruction.raw.disp.value >= 0 && static_cast<uint64_t>(instruction.raw.disp.value) < image.size())
                tables.push_back({{"base", static_cast<int>(ZydisRegisterGetLargestEnclosing(
                    instruction.machine_mode, operand.mem.base))}, {"target", instruction.raw.disp.value},
                    {"offset", instruction.raw.disp.offset},
                    {"destination", (instruction.mnemonic == ZYDIS_MNEMONIC_MOV
                        || instruction.mnemonic == ZYDIS_MNEMONIC_MOVSXD)
                        && operands[0].type == ZYDIS_OPERAND_TYPE_REGISTER ? reg(operands[0].reg.value) : 0}});
            ZyanU64 target;
            if (!ZYAN_SUCCESS(ZydisCalcAbsoluteAddress(&instruction, &operand, base + rva, &target))
                || target < base || target - base >= image.size()) continue;
            if (operand.type == ZYDIS_OPERAND_TYPE_MEMORY)
            {
                const auto relative = operand.mem.base == ZYDIS_REGISTER_RIP
                    || operand.mem.base == ZYDIS_REGISTER_EIP;
                if (relative)
                    refs.push_back({{"offset", instruction.raw.disp.offset},
                        {"bytes", instruction.raw.disp.size / 8}, {"relative", relative},
                        {"target", target - base}, {"kind", "memory"}});
                if (instruction.mnemonic == ZYDIS_MNEMONIC_LEA && target == base
                    && operands[0].type == ZYDIS_OPERAND_TYPE_REGISTER && operands[0].size == pointerBits)
                    imageBase = static_cast<int>(ZydisRegisterGetLargestEnclosing(
                        instruction.machine_mode, operands[0].reg.value));
            }
            else if (operand.type == ZYDIS_OPERAND_TYPE_IMMEDIATE && operand.imm.is_relative)
                for (const auto &immediate : instruction.raw.imm)
                    if (immediate.is_relative)
                        refs.push_back({{"offset", immediate.offset}, {"bytes", immediate.size / 8},
                            {"relative", true}, {"target", target - base},
                            {"kind", instruction.mnemonic == ZYDIS_MNEMONIC_CALL ? "call"
                                : instruction.mnemonic == ZYDIS_MNEMONIC_JMP ? "jump" : "branch"}});
        }
        for (const auto &immediate : instruction.raw.imm)
            if (!immediate.is_relative && immediate.size && immediate.value.u >= base
                && immediate.value.u - base < image.size())
                refs.push_back({{"offset", immediate.offset}, {"bytes", immediate.size / 8},
                    {"relative", false}, {"target", immediate.value.u - base}, {"kind", "absolute"}});
        if (instruction.mnemonic == ZYDIS_MNEMONIC_CALL)
        {
            if (instruction.machine_mode == ZYDIS_MACHINE_MODE_LONG_64)
                for (const auto reg : {ZYDIS_REGISTER_RAX, ZYDIS_REGISTER_RCX, ZYDIS_REGISTER_RDX,
                    ZYDIS_REGISTER_R8, ZYDIS_REGISTER_R9, ZYDIS_REGISTER_R10, ZYDIS_REGISTER_R11})
                    writes.push_back(static_cast<int>(reg));
            else
                for (const auto reg : {ZYDIS_REGISTER_EAX, ZYDIS_REGISTER_ECX, ZYDIS_REGISTER_EDX})
                    writes.push_back(static_cast<int>(reg));
        }
        Json copy = Json::object(), add = Json::object();
        if (instruction.operand_count_visible == 2
            && operands[0].type == ZYDIS_OPERAND_TYPE_REGISTER && operands[0].size == pointerBits
            && operands[1].type == ZYDIS_OPERAND_TYPE_REGISTER && operands[1].size == pointerBits)
        {
            const Json registers {{"destination", reg(operands[0].reg.value)}, {"source", reg(operands[1].reg.value)}};
            if (instruction.mnemonic == ZYDIS_MNEMONIC_MOV) copy = registers;
            if (instruction.mnemonic == ZYDIS_MNEMONIC_ADD) add = registers;
        }
        return {{"rva", rva}, {"length", instruction.length}, {"refs", refs}, {"assembly", assembly},
            {"terminal", instruction.mnemonic == ZYDIS_MNEMONIC_RET},
            {"jump", instruction.mnemonic == ZYDIS_MNEMONIC_JMP},
            {"jumpRegister", instruction.mnemonic == ZYDIS_MNEMONIC_JMP
                && operands[0].type == ZYDIS_OPERAND_TYPE_REGISTER ? reg(operands[0].reg.value) : 0},
            {"copy", copy}, {"add", add},
            {"writes", writes}, {"imageBase", imageBase}, {"tables", tables}, {"indexed", indexed}};
    }

    std::vector<uint32_t> TableTargets(std::span<const unsigned char> image,
        uint32_t start, uint32_t size, uint32_t target)
    {
        if (target < start || target >= start + size) return {};
        std::vector<uint32_t> targets;
        for (uint32_t slot = target; start + size - slot >= 4; slot += 4)
        {
            const auto value = KetchupNativeTools::Read<uint32_t>(image, slot);
            if (value < start || value >= target) break;
            targets.push_back(value);
        }
        if (targets.size() < 2) targets.clear();
        return targets;
    }

    void NormalizeIndexed(Json &instructions, Json &fixups, std::span<const unsigned char> image,
        uint32_t start, uint32_t size)
    {
        struct Dispatch
        {
            uint32_t table;
            bool absolute;
            bool operator==(const Dispatch &) const = default;
        };
        struct Flow
        {
            std::set<int> bases;
            std::map<int, Dispatch> dispatch;
            bool operator==(const Flow &) const = default;
        };
        std::map<uint32_t, size_t> indices;
        for (size_t i = 0; i < instructions.size(); ++i)
            indices.emplace(instructions[i].at("rva").get<uint32_t>(), i);
        std::map<uint32_t, Flow> incoming {{start, {}}};
        std::map<uint32_t, std::set<uint32_t>> dispatchSuccessors;
        std::vector<uint32_t> pending {start};
        while (!pending.empty())
        {
            const auto position = pending.back();
            pending.pop_back();
            const auto &instruction = instructions.at(indices.at(position));
            const auto before = incoming.at(position);
            auto after = before;
            for (const auto &write : instruction.at("writes"))
            {
                after.bases.erase(write.get<int>());
                after.dispatch.erase(write.get<int>());
            }
            if (const auto baseReg = instruction.at("imageBase").get<int>()) after.bases.insert(baseReg);
            const auto &copy = instruction.at("copy");
            if (!copy.empty())
            {
                const auto source = copy.at("source").get<int>(), destination = copy.at("destination").get<int>();
                if (before.bases.contains(source)) after.bases.insert(destination);
                if (before.dispatch.contains(source)) after.dispatch[destination] = before.dispatch.at(source);
            }
            const auto &add = instruction.at("add");
            if (!add.empty())
            {
                const auto source = add.at("source").get<int>(), destination = add.at("destination").get<int>();
                if (before.bases.contains(source) && before.dispatch.contains(destination)
                    && !before.dispatch.at(destination).absolute)
                    after.dispatch[destination] = {before.dispatch.at(destination).table, true};
            }
            for (const auto &table : instruction.at("tables"))
            {
                const auto destination = table.at("destination").get<int>();
                const auto target = table.at("target").get<uint32_t>();
                if (destination && before.bases.contains(table.at("base").get<int>())
                    && !TableTargets(image, start, size, target).empty())
                    after.dispatch[destination] = {target, false};
            }
            const auto visit = [&](uint32_t target) {
                if (target < start || target >= start + size) return;
                if (!indices.contains(target))
                    throw std::runtime_error("Native control-flow target is not a decoded instruction");
                auto [where, inserted] = incoming.try_emplace(target, after);
                if (inserted) pending.push_back(target);
                else
                {
                    auto joined = where->second;
                    std::erase_if(joined.bases, [&](int value) { return !after.bases.contains(value); });
                    std::erase_if(joined.dispatch, [&](const auto &value) {
                        return !after.dispatch.contains(value.first) || after.dispatch.at(value.first) != value.second;
                    });
                    if (joined != where->second)
                    {
                        where->second = std::move(joined);
                        pending.push_back(target);
                    }
                }
            };
            if (!instruction.at("jump").get<bool>() && !instruction.at("terminal").get<bool>())
            {
                const auto next = position + instruction.at("length").get<uint32_t>();
                if (indices.contains(next)) visit(next);
            }
            for (const auto &reference : instruction.at("refs"))
                if (reference.at("kind") == "jump" || reference.at("kind") == "branch")
                    visit(reference.at("target").get<uint32_t>());
            const auto jumpReg = instruction.at("jumpRegister").get<int>();
            if (jumpReg && before.dispatch.contains(jumpReg) && before.dispatch.at(jumpReg).absolute)
                for (const auto target : TableTargets(image, start, size, before.dispatch.at(jumpReg).table))
                    dispatchSuccessors[position].insert(target);
            for (const auto target : dispatchSuccessors[position]) visit(target);
        }
        fixups = Json::array();
        for (auto &instruction : instructions)
        {
            auto &references = instruction.at("refs");
            references.erase(std::remove_if(references.begin(), references.end(),
                [](const auto &reference) { return reference.value("imageRva", false); }), references.end());
            const auto position = instruction.at("rva").get<uint32_t>();
            if (!incoming.contains(position)) continue;
            const auto &bases = incoming.at(position).bases;
            for (const auto &operand : instruction.at("indexed"))
            {
                const auto target = operand.at("target").get<uint32_t>();
                if (!bases.contains(operand.at("base").get<int>()) && !bases.contains(operand.at("index").get<int>())) continue;
                if (target >= start && target < start + size)
                    fixups.push_back({{"offset", position - start + operand.at("offset").get<uint32_t>()}, {"kind", 1}});
                else references.push_back({{"offset", operand.at("offset")}, {"bytes", 4},
                    {"relative", false}, {"target", target}, {"kind", "memory"}, {"imageRva", true}});
            }
            for (const auto &table : instruction.at("tables"))
            {
                if (!bases.contains(table.at("base").get<int>())) continue;
                const auto target = table.at("target").get<uint32_t>();
                const auto targets = TableTargets(image, start, size, target);
                if (targets.empty()) continue;
                fixups.push_back({{"offset", position - start + table.at("offset").get<uint32_t>()}, {"kind", 1}});
                for (size_t i = 0; i < targets.size(); ++i)
                    fixups.push_back({{"offset", target - start + i * 4}, {"kind", 2}});
            }
        }
    }
}

int main(int argc, char **argv)
{
    try
    {
        if (argc != 3) throw std::invalid_argument("Usage: probe.exe PE-file requests.json");
        const KetchupNativeTools::PEImage fixture(argv[1]);
        const auto &image = fixture.image;
        const auto &sections = fixture.sections;
        const auto machine = fixture.machine;
        const auto base = fixture.base;
        const auto bits = machine == 0x8664 ? 64 : 32;
        std::ifstream requests(argv[2]);
        if (!requests) throw std::runtime_error("Cannot open decode requests");
        const auto request = Json::parse(requests);
        Json output {{"machine", machine}, {"base", base}, {"size", image.size()},
            {"ranges", Json::array()}, {"refs", Json::array()}};
        ZydisDecoder decoder;
        if (!ZYAN_SUCCESS(ZydisDecoderInit(&decoder,
            bits == 64 ? ZYDIS_MACHINE_MODE_LONG_64 : ZYDIS_MACHINE_MODE_LEGACY_32,
            bits == 64 ? ZYDIS_STACK_WIDTH_64 : ZYDIS_STACK_WIDTH_32)))
            throw std::runtime_error("Cannot initialize Zydis");
        for (const auto &range : request.at("ranges"))
        {
            const auto start = range.at("rva").get<uint32_t>();
            const auto size = range.at("bytes").get<uint32_t>();
            if (start > image.size() || size > image.size() - start)
                throw std::invalid_argument("Decode request exceeds PE image");
            Json instructions = Json::array();
            Json rvaFixups = Json::array();
            std::set<int> imageBases;
            uint32_t tableStart = start + size;
            uint32_t position = start;
            while (position < start + size)
            {
                if (position >= tableStart) { position = start + size; break; }
                auto instruction = Decode(decoder, image, static_cast<uintptr_t>(base), position);
                if (instruction.is_null())
                    throw std::runtime_error("Cannot decode selected native contract at RVA " + std::to_string(position));
                for (const auto &operand : instruction.at("indexed"))
                {
                    const auto target = operand.at("target").get<uint32_t>();
                    if (!imageBases.contains(operand.at("base").get<int>())
                        && !imageBases.contains(operand.at("index").get<int>())) continue;
                    if (target >= start && target < start + size)
                        rvaFixups.push_back({{"offset", position - start + operand.at("offset").get<uint32_t>()},
                            {"kind", 1}});
                    else
                        instruction["refs"].push_back({{"offset", operand.at("offset")}, {"bytes", 4},
                            {"relative", false}, {"target", target}, {"kind", "memory"}, {"imageRva", true}});
                }
                instructions.push_back(instruction);
                for (const auto &table : instruction.at("tables"))
                {
                    const auto target = table.at("target").get<uint32_t>();
                    if (!imageBases.contains(table.at("base").get<int>()) || target <= position
                        || target < start || target >= start + size) continue;
                    const auto targets = TableTargets(image, start, size, target);
                    if (targets.empty()) continue;
                    const auto tableEnd = target + static_cast<uint32_t>(targets.size()) * 4;
                    tableStart = (std::min)(tableStart, target);
                    rvaFixups.push_back({{"offset", position - start + table.at("offset").get<uint32_t>()},
                        {"kind", 1}});
                    for (uint32_t slot = target; slot < tableEnd; slot += 4)
                        rvaFixups.push_back({{"offset", slot - start}, {"kind", 2}});
                }
                for (const auto &write : instruction.at("writes")) imageBases.erase(write.get<int>());
                if (const auto reg = instruction.at("imageBase").get<int>()) imageBases.insert(reg);
                position += instruction.at("length").get<uint32_t>();
                if (range.value("stopAtReturn", false) && instruction.at("terminal").get<bool>()) break;
            }
            NormalizeIndexed(instructions, rvaFixups, image, start, position - start);
            output["ranges"].push_back({{"rva", start}, {"bytes", position - start},
                {"instructions", instructions}, {"rvaFixups", rvaFixups}});
        }
        for (const auto &section : sections)
        {
            if (!request.value("scanReferences", false)) break;
            if (!section.code) continue;
            for (uint32_t position = section.rva; position < section.rva + section.bytes;)
            {
                const auto instruction = Decode(decoder, image, static_cast<uintptr_t>(base), position);
                if (instruction.is_null()) { ++position; continue; }
                for (auto ref : instruction.at("refs"))
                {
                    ref["rva"] = position;
                    ref["length"] = instruction.at("length");
                    output["refs"].push_back(std::move(ref));
                }
                position += instruction.at("length").get<uint32_t>();
            }
        }
        std::cout << output.dump() << '\n';
        return 0;
    }
    catch (const std::exception &error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
