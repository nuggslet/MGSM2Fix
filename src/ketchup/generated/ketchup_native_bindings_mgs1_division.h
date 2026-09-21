#pragma once

#include "ketchup_native_bindings.h"
#include <array>

// Generated from local instruction contracts, not executable identities.
namespace Ketchup::NativeBindings::Profiles
{
namespace MGS1Division
{
    inline constexpr std::array fixups_13A080 {Fixup {23, 4, Fixup::Kind::Address}, Fixup {157, 4, Fixup::Kind::Address}, Fixup {210, 4, Fixup::Kind::Address}, Fixup {369, 4, Fixup::Kind::Address}, Fixup {389, 4, Fixup::Kind::Address}, Fixup {758, 4, Fixup::Kind::Address}, Fixup {843, 4, Fixup::Kind::Address}};
    inline constexpr std::array fixups_1BCA880 {Fixup {23, 4, Fixup::Kind::Address}, Fixup {157, 4, Fixup::Kind::Address}, Fixup {210, 4, Fixup::Kind::Address}, Fixup {369, 4, Fixup::Kind::Address}, Fixup {389, 4, Fixup::Kind::Address}, Fixup {758, 4, Fixup::Kind::Address}, Fixup {843, 4, Fixup::Kind::Address}};
    inline constexpr std::array equivalents_1BCA880 {
        Reference {389, 393, 4, true, 0, 0, false},
    };
    inline constexpr std::array bindings {
        Binding {0x13A080, "48 89 5C 24 18 55 56 57 41 54 41 55 41 56 41 57 48 83 EC 40 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 44 24 30 44 8B E2 48 8B D9 83 C2 5B FF 51 38 41 8D 54 24 47 48 8B CB 8B F0 FF 53 38 41 8D 54 24", 0, {}, 871, "e5d978b2dc8671b0ef355e618429d96aa18ff88505f67fa52c7c231be17e1f8b", fixups_13A080, true, {}, {}, {}},
        Binding {0x1BCA880, "48 89 5C 24 18 55 56 57 41 54 41 55 41 56 41 57 48 83 EC 40 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 44 24 30 44 8B E2 48 8B D9 83 C2 5B FF 51 38 41 8D 54 24 47 48 8B CB 8B F0 FF 53 38 41 8D 54 24", 0, {210, 214, 4, true, 0, 0, false}, 871, "e5d978b2dc8671b0ef355e618429d96aa18ff88505f67fa52c7c231be17e1f8b", fixups_1BCA880, false, {}, equivalents_1BCA880, {}},
    };
    inline constexpr Profile profile {"MGS1Division", 0x8664, bindings};
}
}
