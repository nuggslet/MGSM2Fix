#pragma once

#include "ketchup_native_bindings.h"
#include <array>

// Generated from local instruction contracts, not executable identities.
namespace Ketchup::NativeBindings::Profiles
{
namespace DominusGlyph
{
    inline constexpr std::array fixups_279F0 {Fixup {28, 4, Fixup::Kind::Address}, Fixup {52, 4, Fixup::Kind::Address}, Fixup {68, 4, Fixup::Kind::Address}, Fixup {113, 4, Fixup::Kind::Address}, Fixup {148, 4, Fixup::Kind::Address}, Fixup {159, 4, Fixup::Kind::Address}, Fixup {165, 4, Fixup::Kind::Address}};
    inline constexpr std::array fixups_96EC8C {Fixup {28, 4, Fixup::Kind::Address}, Fixup {52, 4, Fixup::Kind::Address}, Fixup {68, 4, Fixup::Kind::Address}, Fixup {113, 4, Fixup::Kind::Address}, Fixup {148, 4, Fixup::Kind::Address}, Fixup {159, 4, Fixup::Kind::Address}, Fixup {165, 4, Fixup::Kind::Address}};
    inline constexpr std::array bindings {
        Binding {0x279F0, "48 89 5C 24 08 4C 89 44 24 18 55 56 57 41 54 41 55 41 56 41 57 48 83 EC 20 4C 8B 05 ?? ?? ?? ?? 33 FF 48 63 C2 BD 01 00 00 00 44 0F B7 E1 45 8B F1 48 8B 0D ?? ?? ?? ?? 8B DF 48 8D 14 80 48 03", 0, {}, 995, "9e9edde11099a50dfe8660678fc5d90f563267b953d1ec3d2ce0b3f1eff6fc45", fixups_279F0, true, {}, {}, {}},
        Binding {0x96EC8C, "48 89 5C 24 08 4C 89 44 24 18 55 56 57 41 54 41 55 41 56 41 57 48 83 EC 20 4C 8B 05 ?? ?? ?? ?? 33 FF 48 63 C2 BD 01 00 00 00 44 0F B7 E1 45 8B F1 48 8B 0D ?? ?? ?? ?? 8B DF 48 8D 14 80 48 03", 0, {165, 169, 4, true, 0, 0, false}, 995, "9e9edde11099a50dfe8660678fc5d90f563267b953d1ec3d2ce0b3f1eff6fc45", fixups_96EC8C, false, {}, {}, {}},
    };
    inline constexpr Profile profile {"DominusGlyph", 0x8664, bindings};
}
}
