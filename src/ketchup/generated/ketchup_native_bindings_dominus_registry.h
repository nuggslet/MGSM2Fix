#pragma once

#include "ketchup_native_bindings.h"
#include <array>

// Generated from local instruction contracts, not executable identities.
namespace Ketchup::NativeBindings::Profiles
{
namespace DominusArcadeRegistry
{
    inline constexpr std::array fixups_1BF0 {Fixup {26, 4, Fixup::Kind::Address}, Fixup {39, 4, Fixup::Kind::Address}, Fixup {46, 4, Fixup::Kind::Address}, Fixup {61, 4, Fixup::Kind::Address}, Fixup {75, 4, Fixup::Kind::Address}, Fixup {97, 4, Fixup::Kind::Address}, Fixup {119, 4, Fixup::Kind::Address}, Fixup {141, 4, Fixup::Kind::Address}, Fixup {163, 4, Fixup::Kind::Address}, Fixup {179, 4, Fixup::Kind::Address}, Fixup {194, 4, Fixup::Kind::Address}, Fixup {201, 4, Fixup::Kind::Address}, Fixup {216, 4, Fixup::Kind::Address}, Fixup {231, 4, Fixup::Kind::Address}, Fixup {247, 4, Fixup::Kind::Address}, Fixup {254, 4, Fixup::Kind::Address}, Fixup {312, 4, Fixup::Kind::Address}, Fixup {329, 4, Fixup::Kind::Address}, Fixup {342, 4, Fixup::Kind::Address}, Fixup {355, 4, Fixup::Kind::Address}, Fixup {362, 4, Fixup::Kind::Address}, Fixup {367, 4, Fixup::Kind::Address}, Fixup {372, 4, Fixup::Kind::Address}};
    inline constexpr std::array fixups_1D70 {Fixup {19, 4, Fixup::Kind::Address}, Fixup {32, 4, Fixup::Kind::Address}, Fixup {39, 4, Fixup::Kind::Address}, Fixup {49, 4, Fixup::Kind::Address}, Fixup {63, 4, Fixup::Kind::Address}, Fixup {85, 4, Fixup::Kind::Address}, Fixup {107, 4, Fixup::Kind::Address}, Fixup {129, 4, Fixup::Kind::Address}, Fixup {151, 4, Fixup::Kind::Address}, Fixup {167, 4, Fixup::Kind::Address}, Fixup {185, 4, Fixup::Kind::Address}, Fixup {192, 4, Fixup::Kind::Address}, Fixup {295, 4, Fixup::Kind::Address}, Fixup {314, 4, Fixup::Kind::Address}, Fixup {326, 4, Fixup::Kind::Address}};
    inline constexpr std::array bindings {
        Binding {0x1BF0, "48 89 5C 24 10 56 48 83 EC 20 48 83 7A 20 00 48 8B DA 48 8B F1 75 2A 4C 8D 0D ?? ?? ?? ?? 41 B8 1F 00 00 00 48 8D 15 ?? ?? ?? ?? 48 8D 0D ?? ?? ?? ?? 48 8B 5C 24 38 48 83 C4 20 5E E9 ?? ?? ??", 0, {}, 377, "af289516c8f6d9eb5ff271a6c0dc7ef2bd761e8dfbb4791d9da5b60415042b53", fixups_1BF0, true, {}, {}, {}},
        Binding {0x1D70, "40 53 48 83 EC 30 48 83 7A 20 00 48 8B D9 75 25 4C 8D 0D ?? ?? ?? ?? 41 B8 38 00 00 00 48 8D 15 ?? ?? ?? ?? 48 8D 0D ?? ?? ?? ?? 48 83 C4 30 5B E9 ?? ?? ?? ?? 48 83 7A 30 00 75 0F 4C 8D 0D ??", 0, {}, 336, "4af2bd2027df82282df0c038637c541fad726de0e1ef26c50a5b3137d6d1d602", fixups_1D70, true, {}, {}, {}},
    };
    inline constexpr Profile profile {"DominusArcadeRegistry", 0x8664, bindings};
}
}
