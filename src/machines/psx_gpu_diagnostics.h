#pragma once

#include <cstdint>
#include "m2/psx.h"
#include "ketchup_output.h"
#include "nlohmann/json.hpp"
#include <map>
#include <mutex>

namespace PSXGPUDiagnostics
{
    class Owners
    {
        std::mutex Mutex;
        std::map<const M2_EmuGPU_MGS1 *, const M2_EmuPSX *> Machines;

    public:
        void Add(const M2_EmuPSX &machine)
        {
            if (!machine.DevGPU) throw std::invalid_argument("Native PSX machine has no GPU");
            std::lock_guard lock(Mutex);
            if (!Machines.emplace(reinterpret_cast<const M2_EmuGPU_MGS1 *>(machine.DevGPU), &machine).second)
                throw std::logic_error("Native GPU already has a registered owner");
        }

        void Remove(const M2_EmuPSX &machine)
        {
            std::lock_guard lock(Mutex);
            const auto found = Machines.find(reinterpret_cast<const M2_EmuGPU_MGS1 *>(machine.DevGPU));
            if (found == Machines.end() || found->second != &machine)
                throw std::logic_error("Native PSX machine does not own a registered GPU");
            Machines.erase(found);
        }

        template<class Function>
        void WithOwner(const M2_EmuGPU_MGS1 &gpu, Function function)
        {
            std::lock_guard lock(Mutex);
            const auto found = Machines.find(&gpu);
            if (found == Machines.end()) throw std::runtime_error("Rejected GPU has no registered native PSX owner");
            function(*found->second);
        }
    };

    inline nlohmann::json Snapshot(const M2_EmuPSX &machine, const M2_EmuGPU_MGS1 &gpu)
    {
        if (static_cast<const void *>(machine.DevGPU) != &gpu || !machine.DevR3000 || !machine.DevDMAC)
            throw std::invalid_argument("Rejected GPU does not have a complete active PSX machine");
        const auto &cpu = *machine.DevR3000;
        const auto &dma = *machine.DevDMAC;
        if (!cpu.BufferDRAM || !cpu.SizeDRAM || cpu.SizeDRAM > 4 * 1024 * 1024)
            throw std::invalid_argument("Guest RAM is unavailable or exceeds the 4 MiB diagnostic budget");
        return {
            {"version", 1}, {"state_timing", "GP0 rejection before native state becomes 3"},
            {"command", gpu.FIFO[0]},
            {"gpu", {
                {"state", gpu.State}, {"status", gpu.Status}, {"result", gpu.Result},
                {"fifo_position", gpu.FIFOWritePosition}, {"fifo", gpu.FIFO},
                {"transfer", {
                    {"left", gpu.TransferLeft}, {"right", gpu.TransferRight},
                    {"x", gpu.TransferX}, {"y", gpu.TransferY}, {"bottom", gpu.TransferBottom},
                    {"buffer_position", gpu.TransferBufferPosition}
                }}
            }},
            {"cpu", {
                {"pc0", cpu.PC0}, {"pc1", cpu.PC1}, {"registers", cpu.Reg},
                {"hi", cpu.Hi}, {"lo", cpu.Lo}, {"sr", cpu.SR},
                {"cause", cpu.Cause}, {"epc", cpu.EPC}, {"accelerator", cpu.Accelerator}
            }},
            {"dma", {
                {"registers", dma.Regs}, {"flags", dma.Flags}, {"status", dma.Status},
                {"gpu_madr", dma.Regs[8]}, {"gpu_bcr", dma.Regs[9]}, {"gpu_chcr", dma.Regs[10]}
            }},
            {"ram", {{"offset", cpu.OffsetDRAM}, {"size", cpu.SizeDRAM}}}
        };
    }

    template<class CleanupError>
    void Save(const std::filesystem::path &prefix, const M2_EmuPSX &machine,
        const M2_EmuGPU_MGS1 &gpu, const nlohmann::json &host, CleanupError cleanupError)
    {
        auto document = Snapshot(machine, gpu);
        const auto ramPath = std::filesystem::path(prefix.wstring() + L".ram.bin");
        const auto jsonPath = std::filesystem::path(prefix.wstring() + L".json");
        document["host"] = host;
        document["ram"]["file"] = ramPath.filename().string();
        const auto text = document.dump(2);
        const auto &cpu = *machine.DevR3000;
        Ketchup::WriteNewFile(ramPath, std::span<const unsigned char>(cpu.BufferDRAM, cpu.SizeDRAM), cleanupError);
        Ketchup::WriteNewFile(jsonPath, std::span(
            reinterpret_cast<const unsigned char *>(text.data()), text.size()), cleanupError);
    }
}
