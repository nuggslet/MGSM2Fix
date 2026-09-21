#include "psx_gpu_diagnostics.h"
#include <cstring>
#include <fstream>
#include <iostream>
#include <memory>

static void Check(bool value, const char *message)
{
    if (!value) throw std::runtime_error(message);
}

template<class Function>
static void Reject(Function function)
{
    bool rejected = false;
    try { function(); }
    catch (const std::exception &) { rejected = true; }
    Check(rejected, "Invalid capture was accepted");
}

static std::vector<unsigned char> Read(const std::filesystem::path &path)
{
    std::ifstream input(path, std::ios::binary);
    input.exceptions(std::ios::badbit);
    Check(input.is_open(), "Capture file is missing");
    return {std::istreambuf_iterator<char>(input), {}};
}

int main()
{
    try
    {
        auto gpu = std::make_unique<M2_EmuGPU_MGS1>();
        M2_EmuR3000 cpu {};
        M2_EmuDMAC dma {};
        M2_EmuPSX machine {};
        std::vector<unsigned char> ram(2 * 1024 * 1024);
        for (size_t i = 0; i < ram.size(); ++i) ram[i] = static_cast<unsigned char>(i / 103);
        cpu.BufferDRAM = ram.data();
        cpu.SizeDRAM = static_cast<unsigned>(ram.size());
        cpu.PC0 = 0xF579;
        cpu.PC1 = 0xF400;
        cpu.Reg[31] = 0x80012340;
        dma.Regs[8] = 0x800AB000;
        dma.Regs[9] = 0x00050010;
        dma.Regs[10] = 0x01000201;
        gpu->FIFO[0] = 0x99C26AC3;
        gpu->FIFO[1] = 0x12340001;
        gpu->FIFO[15] = 0xFFFFFFFF;
        gpu->FIFOWritePosition = 1;
        gpu->TransferLeft = 320;
        gpu->TransferRight = 448;
        gpu->TransferY = gpu->TransferBottom = 256;
        gpu->TransferX = 320;
        gpu->TransferBufferPosition = 32768;
        machine.DevGPU = reinterpret_cast<M2_EmuGPU *>(gpu.get());
        machine.DevR3000 = &cpu;
        machine.DevDMAC = &dma;
        PSXGPUDiagnostics::Owners owners;
        Reject([&] { owners.WithOwner(*gpu, [](const auto &) {}); });
        owners.Add(machine);
        const M2_EmuPSX *seen = nullptr;
        owners.WithOwner(*gpu, [&](const auto &owner) { seen = &owner; });
        Check(seen == &machine, "Native GPU owner binding is wrong");
        Reject([&] { owners.Add(machine); });
        auto reusedMachine = machine;
        Reject([&] { owners.Add(reusedMachine); });
        Reject([&] { owners.Remove(reusedMachine); });
        auto otherGpu = std::make_unique<M2_EmuGPU_MGS1>();
        auto otherMachine = machine;
        otherMachine.DevGPU = reinterpret_cast<M2_EmuGPU *>(otherGpu.get());
        owners.Add(otherMachine);
        owners.Remove(machine);
        Reject([&] { owners.WithOwner(*gpu, [](const auto &) {}); });
        owners.WithOwner(*otherGpu, [&](const auto &owner) { seen = &owner; });
        Check(seen == &otherMachine, "Destroying another machine removed the active owner");
        owners.Add(reusedMachine);
        owners.WithOwner(*gpu, [&](const auto &owner) { seen = &owner; });
        Check(seen == &reusedMachine, "Reused native GPU address retained a stale owner");
        Reject([&] { owners.WithOwner(*gpu, [](const auto &) { throw std::runtime_error("capture failure"); }); });
        owners.Remove(reusedMachine);
        owners.Remove(otherMachine);
        M2_EmuPSX missingGpu {};
        Reject([&] { owners.Add(missingGpu); });
        const auto before = std::make_unique<M2_EmuGPU_MGS1>(*gpu);
        const auto originalRam = ram;
        const auto document = PSXGPUDiagnostics::Snapshot(machine, *gpu);
        Check(document.at("command") == 0x99C26AC3, "Rejected GP0 word changed");
        Check(document.at("gpu").at("fifo").size() == 16
            && document.at("gpu").at("fifo").at(15) == 0xFFFFFFFF, "FIFO capture is incomplete");
        Check(document.at("cpu").at("registers").size() == 32
            && document.at("cpu").at("registers").at(31) == cpu.Reg[31], "CPU capture is incomplete");
        Check(document.at("cpu").at("pc0") == 0xF579 && document.at("cpu").at("pc1") == 0xF400,
            "Accelerated SDK PCs were changed");
        Check(document.at("dma").at("registers").size() == 32
            && document.at("dma").at("gpu_madr") == dma.Regs[8]
            && document.at("dma").at("gpu_bcr") == dma.Regs[9]
            && document.at("dma").at("gpu_chcr") == dma.Regs[10], "DMA2 register offsets are wrong");
        Check(document.at("gpu").at("transfer").at("buffer_position") == 32768, "Transfer cursor was lost");
        const auto folder = std::filesystem::temp_directory_path()
            / ("MGSM2Fix-gpu-test-" + std::to_string(GetCurrentProcessId()) + "-" + std::to_string(GetTickCount64()));
        std::filesystem::create_directory(folder);
        const auto prefix = folder / "capture";
        unsigned cleanupErrors = 0;
        const auto cleanup = [&](DWORD) { ++cleanupErrors; };
        const nlohmann::json host {{"return_address", uint64_t{0x7FF62FD7BB00}}};
        PSXGPUDiagnostics::Save(prefix, machine, *gpu, host, cleanup);
        const auto saved = nlohmann::json::parse(Read(folder / "capture.json"));
        Check(saved.at("host") == host && saved.at("ram").at("file") == "capture.ram.bin"
            && saved.at("ram").at("size") == ram.size(), "Capture metadata is inconsistent");
        Check(Read(folder / "capture.ram.bin") == originalRam, "RAM capture is not byte-exact");
        Reject([&] { PSXGPUDiagnostics::Save(prefix, machine, *gpu, host, cleanup); });
        Check(nlohmann::json::parse(Read(folder / "capture.json")) == saved
            && Read(folder / "capture.ram.bin") == originalRam, "Existing capture was overwritten");
        Check(!std::filesystem::exists(folder / "capture.ram.bin.pending"), "Failed write was not cleaned up");
        Reject([&] { PSXGPUDiagnostics::Save(folder / "missing" / "capture", machine, *gpu, host, cleanup); });
        std::vector<unsigned char> nativeRam(0x210000, 0x5A);
        cpu.BufferDRAM = nativeRam.data();
        cpu.SizeDRAM = static_cast<unsigned>(nativeRam.size());
        PSXGPUDiagnostics::Save(folder / "native", machine, *gpu, host, cleanup);
        Check(Read(folder / "native.ram.bin") == nativeRam, "Native 0x210000-byte DRAM backing was not captured");
        std::vector<unsigned char> maximumRam(4 * 1024 * 1024, 0xA5);
        cpu.BufferDRAM = maximumRam.data();
        cpu.SizeDRAM = static_cast<unsigned>(maximumRam.size());
        PSXGPUDiagnostics::Save(folder / "maximum", machine, *gpu, host, cleanup);
        Check(Read(folder / "maximum.ram.bin") == maximumRam, "Exact 4 MiB budget boundary was not captured");
        cpu.BufferDRAM = ram.data();
        cpu.SizeDRAM = static_cast<unsigned>(ram.size());
        machine.DevGPU = nullptr;
        Reject([&] { PSXGPUDiagnostics::Snapshot(machine, *gpu); });
        machine.DevGPU = reinterpret_cast<M2_EmuGPU *>(gpu.get());
        machine.DevR3000 = nullptr;
        Reject([&] { PSXGPUDiagnostics::Snapshot(machine, *gpu); });
        machine.DevR3000 = &cpu;
        machine.DevDMAC = nullptr;
        Reject([&] { PSXGPUDiagnostics::Snapshot(machine, *gpu); });
        machine.DevDMAC = &dma;
        cpu.BufferDRAM = nullptr;
        Reject([&] { PSXGPUDiagnostics::Snapshot(machine, *gpu); });
        cpu.BufferDRAM = ram.data();
        for (unsigned invalid : {0u, 4 * 1024 * 1024 + 1u})
        {
            cpu.SizeDRAM = invalid;
            Reject([&] { PSXGPUDiagnostics::Snapshot(machine, *gpu); });
        }
        Check(!cleanupErrors && ram == originalRam && std::memcmp(gpu.get(), before.get(), sizeof(*gpu)) == 0,
            "Diagnostic changed guest memory/GPU state or failed cleanup");
        Check(std::filesystem::remove(folder / "capture.json")
            && std::filesystem::remove(folder / "capture.ram.bin")
            && std::filesystem::remove(folder / "maximum.json")
            && std::filesystem::remove(folder / "maximum.ram.bin")
            && std::filesystem::remove(folder / "native.json")
            && std::filesystem::remove(folder / "native.ram.bin")
            && std::filesystem::remove(folder), "Test cleanup failed");
        std::cout << "PSX GPU native owner lifetime, shape, exact 2 MiB/native/4 MiB RAM, errors and read-only checks passed.\n";
    }
    catch (const std::exception &error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
