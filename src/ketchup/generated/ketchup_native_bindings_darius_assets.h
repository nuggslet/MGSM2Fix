#pragma once

#include "ketchup_native_bindings.h"
#include <array>

// Generated from local instruction contracts, not executable identities.
namespace Ketchup::NativeBindings::Profiles
{
namespace DariusAssets
{
    inline constexpr std::array fixups_1BD1C0 {Fixup {6, 4, Fixup::Kind::Address}, Fixup {21, 4, Fixup::Kind::Address}, Fixup {60, 4, Fixup::Kind::Address}, Fixup {67, 4, Fixup::Kind::Address}, Fixup {77, 4, Fixup::Kind::Address}, Fixup {110, 4, Fixup::Kind::Address}, Fixup {119, 4, Fixup::Kind::Address}, Fixup {201, 4, Fixup::Kind::Address}, Fixup {228, 4, Fixup::Kind::Address}, Fixup {300, 4, Fixup::Kind::Address}, Fixup {371, 4, Fixup::Kind::Address}, Fixup {400, 4, Fixup::Kind::Address}, Fixup {430, 4, Fixup::Kind::Address}, Fixup {454, 4, Fixup::Kind::Address}, Fixup {496, 4, Fixup::Kind::Address}, Fixup {574, 4, Fixup::Kind::Address}, Fixup {601, 4, Fixup::Kind::Address}, Fixup {706, 4, Fixup::Kind::Address}, Fixup {723, 4, Fixup::Kind::Address}, Fixup {741, 4, Fixup::Kind::Address}, Fixup {788, 4, Fixup::Kind::Address}, Fixup {804, 4, Fixup::Kind::Address}, Fixup {836, 4, Fixup::Kind::Address}, Fixup {886, 4, Fixup::Kind::Address}, Fixup {902, 4, Fixup::Kind::Address}, Fixup {946, 4, Fixup::Kind::Address}, Fixup {958, 4, Fixup::Kind::Address}, Fixup {970, 4, Fixup::Kind::Address}, Fixup {980, 4, Fixup::Kind::Address}, Fixup {988, 4, Fixup::Kind::Address}, Fixup {997, 4, Fixup::Kind::Address}, Fixup {1003, 4, Fixup::Kind::Address}, Fixup {1027, 4, Fixup::Kind::Address}};
    inline constexpr std::array bindings {
        Binding {0x1BD1C0, "55 8B EC 6A FF 68 ?? ?? ?? ?? 64 A1 00 00 00 00 50 83 EC 5C A1 ?? ?? ?? ?? 33 C5 89 45 F0 53 56 57 50 8D 45 F4 64 A3 00 00 00 00 89 4D BC 83 79 2C 00 0F 85 B7 03 00 00 6A FF FF 35 ?? ?? ?? ??", 0, {}, 1035, "3d2953391fcb80a8451ea5449ef360625ae8e4e1302bb6d53aadff7765d8cee3", fixups_1BD1C0, true, {}, {}, {}},
    };
    inline constexpr Profile profile {"DariusAssets", 0x14C, bindings};
}
}
