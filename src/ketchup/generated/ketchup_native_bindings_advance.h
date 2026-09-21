#pragma once

#include "ketchup_native_bindings.h"
#include <array>

// Generated from local instruction contracts, not executable identities.
namespace Ketchup::NativeBindings::Profiles
{
namespace Advance
{
    inline constexpr std::array fixups_39DC0 {Fixup {71, 4, Fixup::Kind::Address}, Fixup {90, 4, Fixup::Kind::Address}, Fixup {110, 4, Fixup::Kind::Address}, Fixup {115, 4, Fixup::Kind::Address}, Fixup {130, 4, Fixup::Kind::Address}, Fixup {148, 4, Fixup::Kind::Address}, Fixup {156, 4, Fixup::Kind::Address}, Fixup {162, 4, Fixup::Kind::Address}, Fixup {171, 4, Fixup::Kind::Address}, Fixup {176, 4, Fixup::Kind::Address}, Fixup {240, 4, Fixup::Kind::Address}, Fixup {250, 4, Fixup::Kind::Address}, Fixup {255, 4, Fixup::Kind::Address}, Fixup {275, 4, Fixup::Kind::Address}, Fixup {280, 4, Fixup::Kind::Address}, Fixup {286, 4, Fixup::Kind::Address}, Fixup {295, 4, Fixup::Kind::Address}, Fixup {301, 4, Fixup::Kind::Address}, Fixup {311, 4, Fixup::Kind::Address}, Fixup {324, 4, Fixup::Kind::Address}, Fixup {335, 4, Fixup::Kind::Address}, Fixup {340, 4, Fixup::Kind::Address}, Fixup {346, 4, Fixup::Kind::Address}, Fixup {355, 4, Fixup::Kind::Address}, Fixup {360, 4, Fixup::Kind::Address}, Fixup {366, 4, Fixup::Kind::Address}, Fixup {377, 4, Fixup::Kind::Address}, Fixup {384, 4, Fixup::Kind::Address}, Fixup {389, 4, Fixup::Kind::Address}, Fixup {394, 4, Fixup::Kind::Address}, Fixup {402, 4, Fixup::Kind::Address}};
    inline constexpr std::array fixups_B8EE0 {Fixup {1, 4, Fixup::Kind::Address}, Fixup {6, 4, Fixup::Kind::Address}, Fixup {11, 4, Fixup::Kind::Address}};
    inline constexpr std::array fixups_B8EE0_w0 {Fixup {19, 4, Fixup::Kind::Address}, Fixup {32, 4, Fixup::Kind::Address}, Fixup {37, 4, Fixup::Kind::Address}, Fixup {60, 4, Fixup::Kind::Address}, Fixup {66, 4, Fixup::Kind::Address}, Fixup {72, 4, Fixup::Kind::Address}, Fixup {81, 4, Fixup::Kind::Address}, Fixup {86, 4, Fixup::Kind::Address}, Fixup {111, 4, Fixup::Kind::Address}, Fixup {118, 4, Fixup::Kind::Address}, Fixup {126, 4, Fixup::Kind::Address}, Fixup {131, 4, Fixup::Kind::Address}, Fixup {142, 4, Fixup::Kind::Address}, Fixup {149, 4, Fixup::Kind::Address}, Fixup {154, 4, Fixup::Kind::Address}, Fixup {159, 4, Fixup::Kind::Address}, Fixup {167, 4, Fixup::Kind::Address}};
    inline constexpr std::array witnesses_B8EE0 {
        Binding::Witness {{1, 5, 4, false, 28, 4, false}, 171, "05cf6313f0c701fe062dc93befda196baa4cce95384410c14eca069b79976717", fixups_B8EE0_w0, true},
        Binding::Witness {{6, 10, 4, false, 0, 0, false}, 8, "dc2d8f6e3a84883f7dbe8616c37c465f17973a377b361c570619d5d390e09ee3", {}, false},
    };
    inline constexpr std::array fixups_14E430 {Fixup {6, 4, Fixup::Kind::Address}, Fixup {21, 4, Fixup::Kind::Address}, Fixup {60, 4, Fixup::Kind::Address}, Fixup {67, 4, Fixup::Kind::Address}, Fixup {77, 4, Fixup::Kind::Address}, Fixup {110, 4, Fixup::Kind::Address}, Fixup {119, 4, Fixup::Kind::Address}, Fixup {201, 4, Fixup::Kind::Address}, Fixup {228, 4, Fixup::Kind::Address}, Fixup {300, 4, Fixup::Kind::Address}, Fixup {371, 4, Fixup::Kind::Address}, Fixup {400, 4, Fixup::Kind::Address}, Fixup {430, 4, Fixup::Kind::Address}, Fixup {454, 4, Fixup::Kind::Address}, Fixup {496, 4, Fixup::Kind::Address}, Fixup {574, 4, Fixup::Kind::Address}, Fixup {601, 4, Fixup::Kind::Address}, Fixup {706, 4, Fixup::Kind::Address}, Fixup {723, 4, Fixup::Kind::Address}, Fixup {741, 4, Fixup::Kind::Address}, Fixup {788, 4, Fixup::Kind::Address}, Fixup {804, 4, Fixup::Kind::Address}, Fixup {836, 4, Fixup::Kind::Address}, Fixup {886, 4, Fixup::Kind::Address}, Fixup {902, 4, Fixup::Kind::Address}, Fixup {946, 4, Fixup::Kind::Address}, Fixup {958, 4, Fixup::Kind::Address}, Fixup {970, 4, Fixup::Kind::Address}, Fixup {980, 4, Fixup::Kind::Address}, Fixup {988, 4, Fixup::Kind::Address}, Fixup {997, 4, Fixup::Kind::Address}, Fixup {1003, 4, Fixup::Kind::Address}, Fixup {1027, 4, Fixup::Kind::Address}};
    inline constexpr std::array bindings {
        Binding {0x39DC0, "51 8B 4C 24 14 53 55 8B D9 0F B6 C1 C1 EB 18 8B E9 56 C1 ED 1C 83 E3 0F 84 C9 BE 07 00 00 00 0F 45 F0 8B C1 25 00 FF FF 00 0B F0 83 E5 01 75 22 F7 C1 00 00 00 20 75 1A 8B 54 24 1C 55 51 55 51", 0, {}, 406, "bde8ad66f2524e29bc97b7cad940c97b49efde9ba7f1eeffa9446305c08e6c35", fixups_39DC0, true, {}, {}, {}},
        Binding {0xB8EE0, "BA ?? ?? ?? ?? B9 ?? ?? ?? ?? E8 ?? ?? ?? ?? 33 C0 C3", 0, {1, 5, 4, false, 28, 4, false}, 18, "9bf501da50921587bae93bc36411df14396a844d2bf7ae720b05bd449987f815", fixups_B8EE0, true, witnesses_B8EE0, {}, {}},
        Binding {0x14E430, "55 8B EC 6A FF 68 ?? ?? ?? ?? 64 A1 00 00 00 00 50 83 EC 5C A1 ?? ?? ?? ?? 33 C5 89 45 F0 53 56 57 50 8D 45 F4 64 A3 00 00 00 00 89 4D BC 83 79 2C 00 0F 85 B7 03 00 00 6A FF FF 35 ?? ?? ?? ??", 0, {}, 1035, "3d2953391fcb80a8451ea5449ef360625ae8e4e1302bb6d53aadff7765d8cee3", fixups_14E430, true, {}, {}, {}},
    };
    inline constexpr Profile profile {"Advance", 0x14C, bindings};
}
}
