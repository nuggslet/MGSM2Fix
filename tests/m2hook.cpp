#include "m2hook.h"

namespace
{
    M2Hook Hooks{ GetModuleHandle(nullptr) };
    unsigned MidCalls = 0;
    bool Active = false;

    void Require(bool condition, const char *message)
    {
        if (!condition) throw std::runtime_error(message);
    }

    int Replacement()
    {
        return Hooks.Invoke<int>(Replacement) + (Active ? 10 : 0);
    }

    void Observe(safetyhook::Context &)
    {
        ++MidCalls;
    }

}

int main()
{
    const auto release = [](unsigned char *memory) { VirtualFree(memory, 0, MEM_RELEASE); };
    std::unique_ptr<unsigned char, decltype(release)> allocation(nullptr, release);
    try
    {
        unsigned char data[] = { 0x10, 0x20, 0x30, 0x10, 0x20 };
        const auto start = reinterpret_cast<uintptr_t>(data);
        Require(Hooks.ScanBuffer("10 20", 0, data, 2) == start, "Exact-size scan failed");
        Require(Hooks.ScanBuffer("30 10 20", 0, data, sizeof(data)) == start + 2, "End-of-buffer scan failed");
        Require(Hooks.ScanBuffer("10 20 30", 0, data, 2) == 0, "Oversized pattern accepted");
        Require(Hooks.ScanUniqueBuffer("10 20", 0, data, sizeof(data)) == 0, "Ambiguous match accepted");
        Require(Hooks.ScanUniqueBuffer("20 ?? 10", 0, data, sizeof(data)) == start + 1, "Unique wildcard scan failed");
        Require(Hooks.ScanUniqueBuffer("30", -3, data, sizeof(data)) == 0, "Negative out-of-range offset accepted");
        Require(Hooks.ScanUniqueBuffer("30", 3, data, sizeof(data)) == 0, "Positive out-of-range offset accepted");
        Require(Hooks.ScanUniqueBuffer("FF", 0, data, sizeof(data)) == 0, "Missing pattern accepted");
        Require(Hooks.ScanUniqueBuffer("", 0, data, sizeof(data)) == 0, "Empty pattern accepted");

        auto *code = static_cast<unsigned char *>(VirtualAlloc(nullptr, 4096, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE));
        Require(code != nullptr, "Executable allocation failed");
        allocation.reset(code);
        memset(code, 0x90, 4096);
        for (size_t offset : { 0u, 64u, 128u }) {
            code[offset + 16] = 0xB8;
            const uint32_t value = 7;
            memcpy(code + offset + 17, &value, sizeof(value));
            code[offset + 21] = 0xC3;
        }
        FlushInstructionCache(GetCurrentProcess(), code, 4096);
        auto first = reinterpret_cast<int (*)()>(code);
        auto second = reinterpret_cast<int (*)()>(code + 64);
        auto third = reinterpret_cast<int (*)()>(code + 128);
        Require(first() == 7, "Original stub failed");
        Require(Hooks.Hook(code, Replacement), "Inline hook creation failed");
        Require(first() == 7, "Inactive feature did not pass through");
        Require(Hooks.MidHook(code + 64, Observe) && Hooks.MidHook(code + 128, Observe), "Mid-hook creation failed");
        Active = true;
        Require(first() == 17, "Inline Invoke failed");
        Require(second() == 7 && third() == 7 && MidCalls == 2, "Repeated mid-hook callback lost a site");
        Hooks.ClearHooks();
        Require(first() == 7 && second() == 7 && third() == 7 && MidCalls == 2, "Group cleanup did not restore code");
        Active = false;
        Require(Hooks.Hook(code, Replacement) && Hooks.MidHook(code + 64, Observe), "Failure test setup failed");
        Require(!Hooks.MidHook(code + 64, Observe), "Duplicate mid-hook site accepted");
        Hooks.ClearHooks();
        Require(first() == 7 && second() == 7 && MidCalls == 2, "Failed group changed original code");
        Require(Hooks.Hook(code, Replacement), "Failure reset did not allow retry");
        Require(!Hooks.Hook(code + 128, Replacement), "Duplicate inline callback accepted");
        Hooks.ClearHooks();
        Require(Hooks.Hook(code, Replacement), "Reinstallation failed");
        Hooks.ClearHooks();
        Require(first() == 7, "Cleanup modified code");
        {
            M2Hook immediate;
            Require(immediate.MidHook(code, Observe), "Immediate hook creation failed");
            Require(first() == 7 && MidCalls == 3, "Default immediate activation changed");
        }
        Require(first() == 7 && MidCalls == 3, "Scoped destruction did not restore code");
        std::cout << "M2Hook immediate installation, inactive pass-through, Invoke, repeated callbacks, cleanup and scan bounds passed\n";
        return 0;
    }
    catch (const std::exception &error)
    {
        Hooks.ClearHooks();
        std::cerr << error.what() << '\n';
        return 1;
    }
}