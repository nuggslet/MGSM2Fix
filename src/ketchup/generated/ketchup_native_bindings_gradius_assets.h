#pragma once

#include "ketchup_native_bindings.h"
#include <array>

// Generated from local instruction contracts, not executable identities.
namespace Ketchup::NativeBindings::Profiles
{
namespace GradiusAssets
{
    inline constexpr std::array fixups_6374A0 {Fixup {39, 4, Fixup::Kind::Address}, Fixup {77, 4, Fixup::Kind::Address}, Fixup {94, 4, Fixup::Kind::Address}, Fixup {137, 4, Fixup::Kind::Address}, Fixup {144, 4, Fixup::Kind::Address}, Fixup {236, 4, Fixup::Kind::Address}, Fixup {350, 4, Fixup::Kind::Address}, Fixup {409, 4, Fixup::Kind::Address}, Fixup {434, 4, Fixup::Kind::Address}, Fixup {542, 4, Fixup::Kind::Address}, Fixup {634, 4, Fixup::Kind::Address}, Fixup {705, 4, Fixup::Kind::Address}, Fixup {769, 4, Fixup::Kind::Address}, Fixup {836, 4, Fixup::Kind::Address}, Fixup {871, 4, Fixup::Kind::Address}, Fixup {971, 4, Fixup::Kind::Address}, Fixup {977, 4, Fixup::Kind::Address}, Fixup {989, 4, Fixup::Kind::Address}, Fixup {1061, 4, Fixup::Kind::Address}, Fixup {1091, 4, Fixup::Kind::Address}, Fixup {1107, 4, Fixup::Kind::Address}, Fixup {1115, 4, Fixup::Kind::Address}, Fixup {1151, 4, Fixup::Kind::Address}, Fixup {1159, 4, Fixup::Kind::Address}, Fixup {1235, 4, Fixup::Kind::Address}, Fixup {1245, 4, Fixup::Kind::Address}, Fixup {1251, 4, Fixup::Kind::Address}, Fixup {1257, 4, Fixup::Kind::Address}, Fixup {1263, 4, Fixup::Kind::Address}};
    inline constexpr std::array bindings {
        Binding {0x6374A0, "48 89 5C 24 10 48 89 74 24 18 48 89 7C 24 20 55 41 54 41 55 41 56 41 57 48 8D 6C 24 C9 48 81 EC B0 00 00 00 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 45 27 48 8B F1 48 89 4D BF 45 33 F6 44 89 75 B7", 0, {}, 1268, "311503a749a7fa66f6c1b8fde2fdbcb1be4d551d7a74796f2a50de61b0395951", fixups_6374A0, true, {}, {}, {}},
    };
    inline constexpr Profile profile {"GradiusAssets", 0x8664, bindings};
}
}
