#include "mgs1_primitive_init.h"
#include <fstream>
#include <iostream>
#include <iterator>
#include <vector>

static void Check(bool value, const char *message)
{
    if (!value) throw std::runtime_error(message);
}

template<class Function>
static void Reject(Function function)
{
    bool rejected = false;
    try { function(); }
    catch (const std::invalid_argument &) { rejected = true; }
    Check(rejected, "Invalid initialization input was accepted");
}

static void Store(std::span<unsigned char> bytes, size_t offset, uint32_t value)
{
    Check(offset <= bytes.size() && bytes.size() - offset >= sizeof(value), "Test store exceeds memory");
    std::memcpy(bytes.data() + offset, &value, sizeof(value));
}

static uint32_t Load(std::span<const unsigned char> bytes, size_t offset)
{
    Check(offset <= bytes.size() && bytes.size() - offset >= sizeof(uint32_t), "Test load exceeds memory");
    uint32_t result;
    std::memcpy(&result, bytes.data() + offset, sizeof(result));
    return result;
}

static void Execute(uint32_t instruction, std::array<uint32_t, 32> &regs)
{
    const auto op = instruction >> 26;
    const auto rs = (instruction >> 21) & 31;
    const auto rt = (instruction >> 16) & 31;
    const auto rd = (instruction >> 11) & 31;
    const auto shift = (instruction >> 6) & 31;
    if (op == 9)
        regs[rt] = regs[rs] + static_cast<uint32_t>(static_cast<int16_t>(instruction & 0xFFFF));
    else if (op == 0 && (instruction & 63) == 0)
        regs[rd] = regs[rt] << shift;
    else if (op == 0 && (instruction & 63) == 2)
        regs[rd] = regs[rt] >> shift;
    else if (op == 0 && (instruction & 63) == 33)
        regs[rd] = regs[rs] + regs[rt];
    else
        throw std::runtime_error("Unexpected instruction in factory arithmetic");
    regs[0] = 0;
}

static void CheckFactory(std::span<const unsigned char> code, uint32_t packetSize,
    uint32_t count, bool initialized)
{
    const auto packetBytes = packetSize * count;
    const auto allocationSize = 0x54u + packetBytes * 2;
    std::array<uint32_t, 32> regs {};
    regs[18] = packetBytes;
    Execute(Load(code, 0x54), regs);
    Execute(Load(code, 0x5C), regs);
    Check(regs[4] == allocationSize, "Primitive allocation size changed");

    constexpr uint32_t address = 0x1000;
    constexpr size_t guard = 32;
    std::vector<unsigned char> heap(allocationSize + guard * 2, 0x99);
    regs[2] = regs[16] = address;
    Execute(Load(code, 0x68), regs);
    Execute(Load(code, 0x70), regs);
    Check(regs[4] == address && regs[5] <= allocationSize, "Primitive clear exceeds allocation");
    Check(regs[5] == (initialized ? allocationSize : 0x54u), "Wrong primitive clear length");
    std::fill_n(heap.begin() + guard, regs[5], static_cast<unsigned char>(0));
    Execute(Load(code, 0xF4), regs);
    Execute(Load(code, 0x100), regs);
    const auto first = regs[3] - address;
    Execute(Load(code, 0x108), regs);
    Execute(Load(code, 0x10C), regs);
    const auto second = regs[3] - address;
    Check(first == 0x54 && second == first + packetBytes, "Primitive double-buffer pointers changed");
    Check(regs[18] == packetBytes && regs[16] == address && regs[2] == address,
        "Factory result or saved packet size changed");

    for (size_t i = 0; i < heap.size(); ++i)
    {
        const bool cleared = i >= guard && i - guard < (initialized ? allocationSize : 0x54u);
        Check(heap[i] == (cleared ? 0 : 0x99), "Primitive clear changed adjacent storage or missed a buffer");
    }
    if (packetSize >= 4)
    {
        for (const auto start : {first, second})
        {
            for (uint32_t i = 0; i < count; ++i)
            {
                const auto tag = Load(heap, guard + start + i * packetSize);
                Check((tag >> 24) == (initialized ? 0u : 0x99u),
                    "Dirty packet length was published instead of an empty packet");
            }
        }
    }
}

static void CheckArithmetic(std::span<const unsigned char> original,
    std::span<const unsigned char> initialized)
{
    for (const auto size : {0u, 4u, 8u, 12u, 16u, 20u, 24u, 28u, 32u, 36u, 40u, 52u, 252u})
        for (const auto count : {0u, 1u, 6u, 9u, 257u})
        {
            CheckFactory(original, size, count, false);
            CheckFactory(initialized, size, count, true);
        }
}

int main(int argc, char **argv)
{
    try
    {
        using namespace MGS1PrimitiveInit;
        std::array<unsigned char, CodeSize> fixture {};
        for (const auto &change : Changes) Store(fixture, change.Offset, change.Before);
        Store(fixture, 0x68, 0x02002021);  // move a0,s0
        Store(fixture, 0xF4, 0x02001021);  // move v0,s0
        Store(fixture, 0x100, 0x24430054); // addiu v1,v0,0x54
        const auto initialized = PrepareCode(fixture);
        CheckArithmetic(fixture, initialized);
        for (const auto &change : Changes)
        {
            auto partial = fixture;
            Store(partial, change.Offset, change.After);
            Reject([&] { PrepareCode(partial); });
        }
        std::vector<unsigned char> unsupported(0x210000, 0x99);
        const auto unchanged = unsupported;
        Check(Apply(unsupported) == Result::Unsupported && unsupported == unchanged,
            "Unrecognized guest code was modified");
        Reject([&] { Apply(std::span<unsigned char>(unsupported).first(CodeOffset + CodeSize - 1)); });
        if (argc > 1)
        {
            std::ifstream input(argv[1], std::ios::binary);
            input.exceptions(std::ios::badbit);
            Check(input.is_open(), "Captured RAM fixture is unavailable");
            std::vector<unsigned char> ram(std::istreambuf_iterator<char>(input), {});
            const auto original = ram;
            Check(Apply(ram) == Result::Applied, "Captured Integral allocator fingerprint did not match");
            const auto patched = ram;
            Check(Apply(ram) == Result::AlreadyApplied && ram == patched,
                "Initialization was not idempotent");
            uint32_t originalAccelerator = 0, patchedAccelerator = 0;
            for (size_t at = 0x10000; at < 0x10400; at += 4)
            {
                originalAccelerator += Load(original, at);
                patchedAccelerator += Load(ram, at);
            }
            Check(originalAccelerator == patchedAccelerator,
                "Initialization changed the native accelerator-selection fingerprint");
            const auto originalCode = std::span(original).subspan(CodeOffset, CodeSize);
            const auto patchedCode = std::span(ram).subspan(CodeOffset, CodeSize);
            CheckArithmetic(originalCode, patchedCode);
            size_t words = 0;
            for (size_t at = 0; at < ram.size(); at += 4)
            {
                if (Load(ram, at) == Load(original, at)) continue;
                ++words;
                Check(std::any_of(Changes.begin(), Changes.end(), [&](const auto &change) {
                    return at == CodeOffset + change.Offset;
                }), "Initialization changed memory outside the five pinned instructions");
            }
            Check(words == Changes.size(), "Initialization did not change exactly five instructions");
            for (const auto &change : Changes)
            {
                ram = original;
                Store(ram, CodeOffset + change.Offset, change.After);
                const auto partial = ram;
                Check(Apply(ram) == Result::Unsupported && ram == partial,
                    "A partially patched allocator was accepted or changed");
            }
            ram = original;
            ram[CodeOffset + 4] ^= 1;
            const auto modified = ram;
            Check(Apply(ram) == Result::Unsupported && ram == modified,
                "A modified allocator body was accepted");
            ram = original;
            Check(Apply(ram) == Result::Applied, "Restoring original RAM prevented reapplication");
            std::cout << "Captured Integral RAM: both packet buffers initialized; exactly five code words changed.\n";
        }
        std::cout << "MGS1 primitive initialization tests passed.\n";
        return 0;
    }
    catch (const std::exception &error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
