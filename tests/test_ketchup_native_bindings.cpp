#include "ketchup_native_bindings.h"
#include "ketchup_sha256.h"
#include <cstring>
#include <iostream>

namespace
{
    using namespace Ketchup::NativeBindings;
    void Require(bool value, const char *message)
    {
        if (!value) throw std::runtime_error(message);
    }
    template<class T>
    void Store(std::vector<unsigned char> &bytes, size_t offset, T value)
    {
        std::memcpy(bytes.data() + offset, &value, sizeof(value));
    }
    std::vector<unsigned char> Fixture(uint16_t machine)
    {
        std::vector<unsigned char> bytes(0x5000);
        Store<uint16_t>(bytes, 0, 0x5A4D);
        Store<uint32_t>(bytes, 0x3C, 0x80);
        Store<uint32_t>(bytes, 0x80, 0x4550);
        Store<uint16_t>(bytes, 0x84, machine);
        Store<uint16_t>(bytes, 0x86, 2);
        Store<uint16_t>(bytes, 0x94, 0xF0);
        Store<uint16_t>(bytes, 0x98, machine == 0x8664 ? 0x20B : 0x10B);
        Store<uint32_t>(bytes, 0x98 + 56, static_cast<uint32_t>(bytes.size()));
        const auto code = 0x188;
        Store<uint32_t>(bytes, code + 8, 0x1000);
        Store<uint32_t>(bytes, code + 12, 0x1000);
        Store<uint32_t>(bytes, code + 36, 0x60000020);
        const auto data = code + 40;
        Store<uint32_t>(bytes, data + 8, 0x2000);
        Store<uint32_t>(bytes, data + 12, 0x3000);
        Store<uint32_t>(bytes, data + 36, 0xC0000040);
        return bytes;
    }
    template<class Call>
    void Rejected(Call call, const char *message)
    {
        try { call(); }
        catch (const std::invalid_argument &) { return; }
        throw std::runtime_error(message);
    }
    void RelativeBindings()
    {
        constexpr uintptr_t base = 0x10000000;
        const std::vector<unsigned char> code {0x48, 0x8D, 0x0D, 0, 0, 0, 0, 0x8B, 0x41, 0x18, 0xC3};
        const std::array fixups {Fixup {3, 4}};
                const auto digest = Ketchup::Sha256Of(code);
        const std::array bindings {
            Binding {0x1234, "48 8D 0D ?? ?? ?? ?? 8B 41 18 C3", 0, {},
                static_cast<uint32_t>(code.size()), digest, fixups, true},
            Binding {0x3456, "48 8D 0D ?? ?? ?? ?? 8B 41 18 C3", 0, {3, 7, 4, true, 8},
                static_cast<uint32_t>(code.size()), digest, fixups, false}
        };
        const Profile profile {"relative fixture", 0x8664, bindings};
        const auto place = [&](auto &bytes, uint32_t position, uint32_t target) {
            std::copy(code.begin(), code.end(), bytes.begin() + position);
            Store<int32_t>(bytes, position + 3, static_cast<int32_t>(target - position - 7));
        };
        auto original = Fixture(profile.machine);
        place(original, 0x1100, 0x3100);
        Image first(original, base, profile);
        Require(first.Address(0x1234) == base + 0x1100, "Initial code binding failed");
        Require(first.Address(0x3456, 32) == base + 0x3108, "Initial data binding failed");

        auto updated = Fixture(profile.machine);
        place(updated, 0x1800, 0x4800);
        updated[0x300] = 0xA5;
        updated[0x3900] = 0xAA;
        constexpr uintptr_t rebased = 0x70000000;
        Image second(updated, rebased, profile);
        Require(second.Address(0x1234) == rebased + 0x1800, "Moved code did not bind");
        Require(second.Address(0x3456, 32) == rebased + 0x4808, "Moved data/reference did not bind");

        auto changed = updated;
        changed[0x1809] = 0x20;
        Image wrongAbi(changed, rebased, profile);
        Rejected([&] { wrongAbi.Address(0x1234); }, "Changed native field layout was accepted");
        auto ambiguous = updated;
        place(ambiguous, 0x1200, 0x3300);
        Image duplicate(ambiguous, rebased, profile);
        Rejected([&] { duplicate.Address(0x1234); }, "Ambiguous native code was accepted");
        auto outside = updated;
        place(outside, 0x1800, 0x9000);
        Image badTarget(outside, rebased, profile);
        Rejected([&] { badTarget.Address(0x3456); }, "Out-of-image reference was accepted");
        auto wrongSection = updated;
        place(wrongSection, 0x1800, 0x1300);
        Image executableData(wrongSection, rebased, profile);
        Rejected([&] { executableData.Address(0x3456); }, "Code was accepted as writable/native data");
        Rejected([&] { second.Address(0x3456, 0x1000); }, "Oversized native extent was accepted");
        Rejected([&] { second.Address(0x9999); }, "Unknown key was accepted");
    }
    void AbsoluteBindings()
    {
        const std::vector<unsigned char> code {0xA1, 0, 0, 0, 0, 0x85, 0xC0, 0xC3};
                const auto digest = Ketchup::Sha256Of(code);
        const std::array fixups {Fixup {1, 4}};
        const std::array bindings {
            Binding {0x8888, "A1 ?? ?? ?? ?? 85 C0 C3", 0, {1, 5, 4, false, 0},
                static_cast<uint32_t>(code.size()), digest, fixups, false}
        };
        const Profile profile {"absolute fixture", 0x14C, bindings};
        for (const auto base : {uintptr_t {0x400000}, uintptr_t {0x20000000}})
        {
            auto bytes = Fixture(profile.machine);
            std::copy(code.begin(), code.end(), bytes.begin() + 0x1500);
            Store<uint32_t>(bytes, 0x1501, static_cast<uint32_t>(base + 0x4100));
            Image image(bytes, base, profile);
            Require(image.Address(0x8888) == base + 0x4100, "Absolute x86 relocation did not bind");
            Rejected([&] { Image wrong(bytes, base, Profile {"wrong architecture", 0x8664, bindings}); },
                "Architecture mismatch was accepted");
        }
    }

    void CalleeWitness()
    {
        constexpr uintptr_t base = 0x400000;
        const std::vector<unsigned char> wrapper {0xE8, 0, 0, 0, 0, 0xC3};
        const std::vector<unsigned char> helper {0x8B, 0x41, 0x18, 0xC3};
        const auto wrapperHash = Ketchup::Sha256Of(wrapper);
        const auto helperHash = Ketchup::Sha256Of(helper);
        const std::array fixups {Fixup {1, 4}};
        const std::array witnesses {Binding::Witness {{1, 5, 4, true, 0}, 4, helperHash, {}}};
        const std::array bindings {Binding {0x1234, "E8 ?? ?? ?? ?? C3", 0, {}, 6, wrapperHash,
            fixups, true, witnesses}};
        const Profile profile {"callee fixture", 0x14C, bindings};
        auto bytes = Fixture(profile.machine);
        std::copy(wrapper.begin(), wrapper.end(), bytes.begin() + 0x1100);
        std::copy(wrapper.begin(), wrapper.end(), bytes.begin() + 0x1300);
        std::copy(helper.begin(), helper.end(), bytes.begin() + 0x1600);
        std::copy(helper.begin(), helper.end(), bytes.begin() + 0x1700);
        bytes[0x1702] = 0x20;
        Store<int32_t>(bytes, 0x1101, 0x1600 - 0x1100 - 5);
        Store<int32_t>(bytes, 0x1301, 0x1700 - 0x1300 - 5);
        Image image(bytes, base, profile);
        Require(image.Address(0x1234) == base + 0x1100, "Callee contract did not disambiguate native wrappers");
        bytes[0x1602] = 0x20;
        Image changed(bytes, base, profile);
        Rejected([&] { changed.Address(0x1234); }, "Changed required callee layout was accepted");
    }

    void RegistrationOwnership()
    {
        const std::vector<unsigned char> registrar {0xBA, 0, 0, 0, 0, 0xB9, 0, 0, 0, 0, 0xC3};
        const std::vector<unsigned char> constructor {0x8B, 0x41, 0x18, 0xC3};
        const std::vector<unsigned char> name {'n', 'a', 't', 'i', 'v', 'e', 0};
        const auto registrarHash = Ketchup::Sha256Of(registrar);
        const auto constructorHash = Ketchup::Sha256Of(constructor);
        const auto nameHash = Ketchup::Sha256Of(name);
        const std::array fixups {Fixup {1, 4}, Fixup {6, 4}};
        const Reference create {1, 5, 4, false, 4, 4};
        const std::array witnesses {
            Binding::Witness {create, 4, constructorHash, {}},
            Binding::Witness {{6, 10, 4, false, 0}, 7, nameHash, {}, false}
        };
        const std::array bindings {Binding {0x1234, "BA ?? ?? ?? ?? B9 ?? ?? ?? ?? C3", 0,
            create, 11, registrarHash, fixups, true, witnesses}};
        const Profile profile {"registration fixture", 0x14C, bindings};
        for (const auto base : {uintptr_t {0x400000}, uintptr_t {0x30000000}})
        {
            auto bytes = Fixture(profile.machine);
            const uint32_t code = base == 0x400000 ? 0x1100 : 0x1800;
            const uint32_t data = base == 0x400000 ? 0x3100 : 0x4600;
            std::copy(registrar.begin(), registrar.end(), bytes.begin() + code);
            std::copy(constructor.begin(), constructor.end(), bytes.begin() + 0x1600);
            Store<uint32_t>(bytes, code + 1, static_cast<uint32_t>(base + data));
            Store<uint32_t>(bytes, code + 6, static_cast<uint32_t>(base + data + 32));
            Store<uint32_t>(bytes, data + 4, static_cast<uint32_t>(base + 0x1600));
            std::copy(name.begin(), name.end(), bytes.begin() + data + 32);
            std::copy(registrar.begin(), registrar.end(), bytes.begin() + 0x1300);
            Store<uint32_t>(bytes, 0x1301, static_cast<uint32_t>(base + 0x3300));
            Store<uint32_t>(bytes, 0x1306, static_cast<uint32_t>(base + 0x3340));
            Store<uint32_t>(bytes, 0x3304, static_cast<uint32_t>(base + 0x1600));
            bytes[0x3340] = 'x';
            Image image(bytes, base, profile);
            Require(image.Address(0x1234) == base + 0x1600, "Named registration did not resolve its owned constructor");
            Store<uint32_t>(bytes, data + 4, static_cast<uint32_t>(base + 0x9000));
            Image invalid(bytes, base, profile);
            Rejected([&] { invalid.Address(0x1234); }, "Invalid native registration pointer was accepted");
        }
    }

    void InlineRvaTable()
    {
        const std::vector<unsigned char> canonical {
            0x41, 0x8B, 0x84, 0x88, 12, 0, 0, 0, 0xC3, 0xCC, 0xCC, 0xCC,
            0, 0, 0, 0, 8, 0, 0, 0, 0, 1, 0
        };
                    const auto digest = Ketchup::Sha256Of(canonical);
        const std::array fixups {
            Fixup {4, 4, Fixup::Kind::ImageRvaOperand},
            Fixup {12, 4, Fixup::Kind::ImageRvaData},
            Fixup {16, 4, Fixup::Kind::ImageRvaData}
        };
        const std::array bindings {Binding {0x1234, "41 8B 84 88 ?? ?? ?? ?? C3 CC CC CC", 0,
            {}, 23, digest, fixups, true}};
        const Profile profile {"inline RVA table", 0x8664, bindings};
        for (const uint32_t position : {0x1100U, 0x1800U})
        {
            auto bytes = Fixture(profile.machine);
            std::copy(canonical.begin(), canonical.end(), bytes.begin() + position);
            Store<uint32_t>(bytes, position + 4, position + 12);
            Store<uint32_t>(bytes, position + 12, position);
            Store<uint32_t>(bytes, position + 16, position + 8);
            Image image(bytes, 0x10000000, profile);
            Require(image.Rva(0x1234) == position, "Moved inline image-RVA jump table did not bind");
            Store<uint32_t>(bytes, position + 16, position);
            Image changed(bytes, 0x10000000, profile);
            Rejected([&] { changed.Address(0x1234); }, "Changed native dispatch mapping was accepted");
            Store<uint32_t>(bytes, position + 16, position + 8);
            bytes[position + 21] = 0;
            Image changedIndex(bytes, 0x10000000, profile);
            Rejected([&] { changedIndex.Address(0x1234); }, "Changed trailing dispatch-index map was accepted");
        }
    }

    void InlineAbsoluteTable()
    {
        const std::vector<unsigned char> canonical {
            0xFF, 0x24, 0x85, 8, 0, 0, 0, 0xC3, 7, 0, 0, 0, 0, 0, 0, 0
        };
        const auto digest = Ketchup::Sha256Of(canonical);
        const std::array fixups {
            Fixup {3, 4, Fixup::Kind::InternalAbsolute},
            Fixup {8, 4, Fixup::Kind::InternalAbsolute},
            Fixup {12, 4, Fixup::Kind::InternalAbsolute}
        };
        const std::array bindings {Binding {0x1234, "FF 24 85 ?? ?? ?? ?? C3", 0,
            {}, 16, digest, fixups, true}};
        const Profile profile {"inline absolute table", 0x14C, bindings};
        for (const auto base : {uintptr_t {0x400000}, uintptr_t {0x10000000}})
        {
            const uint32_t position = base == 0x400000 ? 0x1100 : 0x1800;
            auto bytes = Fixture(profile.machine);
            std::copy(canonical.begin(), canonical.end(), bytes.begin() + position);
            Store<uint32_t>(bytes, position + 3, static_cast<uint32_t>(base + position + 8));
            Store<uint32_t>(bytes, position + 8, static_cast<uint32_t>(base + position + 7));
            Store<uint32_t>(bytes, position + 12, static_cast<uint32_t>(base + position));
            Image image(bytes, base, profile);
            Require(image.Rva(0x1234) == position, "Moved x86 absolute dispatch table did not bind");
            Store<uint32_t>(bytes, position + 8, static_cast<uint32_t>(base + position));
            Image changed(bytes, base, profile);
            Rejected([&] { changed.Address(0x1234); }, "Changed x86 dispatch mapping was accepted");
        }
    }

    void IndexedImageRva()
    {
        const std::vector<unsigned char> code {0x42, 0x0F, 0xB6, 0x84, 0x12, 0, 0, 0, 0, 0xC3};
                const auto digest = Ketchup::Sha256Of(code);
        const std::array fixups {Fixup {5, 4}};
        const std::array bindings {Binding {0x1234, "42 0F B6 84 12 ?? ?? ?? ?? C3", 0,
            {5, 9, 4, false, 0, 0, true}, 10, digest, fixups, false}};
        const Profile profile {"indexed module RVA", 0x8664, bindings};
        for (const auto base : {uintptr_t {0x400000}, uintptr_t {0x10000000}})
        {
            const uint32_t position = base == 0x400000 ? 0x1100 : 0x1800;
            const uint32_t target = base == 0x400000 ? 0x3100 : 0x4800;
            auto bytes = Fixture(profile.machine);
            std::copy(code.begin(), code.end(), bytes.begin() + position);
            Store<uint32_t>(bytes, position + 5, target);
            Image image(bytes, base, profile);
            Require(image.Address(0x1234, 32) == base + target, "Indexed module-RVA ROM did not relocate");
            Store<uint32_t>(bytes, position + 5, 0x9000);
            Image outside(bytes, base, profile);
            Rejected([&] { outside.Address(0x1234); }, "Out-of-image indexed ROM was accepted");
        }
    }

    void NestedOwnership()
    {
        const std::vector<unsigned char> root {0xB8, 1, 0, 0, 0, 0xE8, 0, 0, 0, 0, 0xC3};
        const std::vector<unsigned char> middle {0xE8, 0, 0, 0, 0, 0xC3};
        const std::vector<unsigned char> leaf {0x48, 0x8D, 0x0D, 0, 0, 0, 0, 0x8B, 0x41, 0x18, 0xC3};
        const auto rootHash = Ketchup::Sha256Of(root);
        const auto middleHash = Ketchup::Sha256Of(middle);
        const auto leafHash = Ketchup::Sha256Of(leaf);
        const std::array rootFixups {Fixup {6, 4}}, middleFixups {Fixup {1, 4}}, leafFixups {Fixup {3, 4}};
        const std::array chain {
            Binding::Witness {{6, 10, 4, true}, 6, middleHash, middleFixups},
            Binding::Witness {{1, 5, 4, true}, 11, leafHash, leafFixups}
        };
        const std::array bindings {Binding {0x1234, "B8 01 00 00 00 E8 ?? ?? ?? ?? C3", 0,
            {3, 7, 4, true}, 11, rootHash, rootFixups, false, {}, {}, chain}};
        const Profile profile {"nested native ownership", 0x8664, bindings};
        for (const auto base : {uintptr_t {0x400000}, uintptr_t {0x10000000}})
        {
            const uint32_t a = base == 0x400000 ? 0x1100 : 0x1800;
            const uint32_t b = base == 0x400000 ? 0x1400 : 0x1300;
            const uint32_t c = base == 0x400000 ? 0x1600 : 0x1200;
            const uint32_t data = base == 0x400000 ? 0x3100 : 0x4800;
            auto bytes = Fixture(profile.machine);
            std::copy(root.begin(), root.end(), bytes.begin() + a);
            std::copy(middle.begin(), middle.end(), bytes.begin() + b);
            std::copy(leaf.begin(), leaf.end(), bytes.begin() + c);
            Store<int32_t>(bytes, a + 6, static_cast<int32_t>(b - a - 10));
            Store<int32_t>(bytes, b + 1, static_cast<int32_t>(c - b - 5));
            Store<int32_t>(bytes, c + 3, static_cast<int32_t>(data - c - 7));
            Image image(bytes, base, profile);
            Require(image.Address(0x1234, 32) == base + data, "Nested native ownership did not relocate");
            bytes[c + 9] = 0x20;
            Image changed(bytes, base, profile);
            Rejected([&] { changed.Address(0x1234); }, "Changed nested native layout was accepted");
        }
    }

    void CloneOwnership()
    {
        constexpr uintptr_t base = 0x10000000;
        const std::vector<unsigned char> code {
            0x48, 0x8D, 0x0D, 0, 0, 0, 0, 0x48, 0x8D, 0x15, 0, 0, 0, 0, 0xC3
        };
        const auto digest = Ketchup::Sha256Of(code);
        const std::array fixups {Fixup {3, 4}, Fixup {10, 4}};
        const std::array equivalents {Reference {10, 14, 4, true}};
        const std::array bindings {Binding {0x1234,
            "48 8D 0D ?? ?? ?? ?? 48 8D 15 ?? ?? ?? ?? C3", 0, {3, 7, 4, true},
            15, digest, fixups, false, {}, equivalents}};
        const Profile profile {"clone ownership", 0x8664, bindings};
        auto bytes = Fixture(profile.machine);
        const auto place = [&](uint32_t entry, uint32_t target) {
            std::copy(code.begin(), code.end(), bytes.begin() + entry);
            Store<int32_t>(bytes, entry + 3, static_cast<int32_t>(target - entry - 7));
            Store<int32_t>(bytes, entry + 10, static_cast<int32_t>(target - entry - 14));
        };
        place(0x1100, 0x3100);
        place(0x1800, 0x4800);
        Image image(bytes, base, profile);
        const auto owners = image.Owners(0x1234, 32);
        Require(owners.size() == 2 && owners[0] == std::pair {base + 0x1100, base + 0x3100}
            && owners[1] == std::pair {base + 0x1800, base + 0x4800}, "Clone/data ownership was lost");
        Rejected([&] { image.Address(0x1234); }, "Unique lookup accepted a clone family");
        bytes[0x1101] = 0x90;
        Image fewer(bytes, base, profile);
        Require(fewer.Owners(0x1234).size() == 1, "An unrelated changed clone blocked valid owners");
        Store<int32_t>(bytes, 0x180A, static_cast<int32_t>(0x4100 - 0x1800 - 14));
        Image conflicting(bytes, base, profile);
        Rejected([&] { conflicting.Owners(0x1234); }, "Conflicting native vertex references were accepted");
    }
}

int main()
{
    try
    {
        RelativeBindings();
        AbsoluteBindings();
        CalleeWitness();
        RegistrationOwnership();
        InlineRvaTable();
        InlineAbsoluteTable();
        IndexedImageRva();
        NestedOwnership();
        CloneOwnership();
        std::cout << "Native update-portability checks passed\n";
        return 0;
    }
    catch (const std::exception &error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
