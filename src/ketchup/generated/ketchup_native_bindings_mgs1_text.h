#pragma once

#include "ketchup_native_bindings.h"
#include <array>

// Generated from local instruction contracts, not executable identities.
namespace Ketchup::NativeBindings::Profiles
{
namespace MGS1Text
{
    inline constexpr std::array fixups_107D60 {Fixup {353, 4, Fixup::Kind::Address}};
    inline constexpr std::array fixups_26D5F0 {Fixup {143, 4, Fixup::Kind::Address}, Fixup {150, 4, Fixup::Kind::ImageRvaOperand}, Fixup {206, 4, Fixup::Kind::Address}, Fixup {262, 4, Fixup::Kind::Address}, Fixup {300, 4, Fixup::Kind::Address}, Fixup {338, 4, Fixup::Kind::Address}, Fixup {377, 4, Fixup::Kind::Address}, Fixup {460, 4, Fixup::Kind::Address}, Fixup {540, 4, Fixup::Kind::Address}, Fixup {620, 4, Fixup::Kind::Address}, Fixup {714, 4, Fixup::Kind::Address}, Fixup {767, 4, Fixup::Kind::Address}, Fixup {820, 4, Fixup::Kind::Address}, Fixup {855, 4, Fixup::Kind::Address}, Fixup {866, 4, Fixup::Kind::Address}, Fixup {936, 4, Fixup::Kind::Address}, Fixup {947, 4, Fixup::Kind::Address}, Fixup {1016, 4, Fixup::Kind::Address}, Fixup {1027, 4, Fixup::Kind::Address}, Fixup {1096, 4, Fixup::Kind::Address}, Fixup {1107, 4, Fixup::Kind::Address}, Fixup {1176, 4, Fixup::Kind::Address}, Fixup {1187, 4, Fixup::Kind::Address}, Fixup {1249, 4, Fixup::Kind::Address}, Fixup {1260, 4, Fixup::Kind::Address}, Fixup {1336, 4, Fixup::Kind::ImageRvaData}, Fixup {1340, 4, Fixup::Kind::ImageRvaData}, Fixup {1344, 4, Fixup::Kind::ImageRvaData}, Fixup {1348, 4, Fixup::Kind::ImageRvaData}, Fixup {1352, 4, Fixup::Kind::ImageRvaData}, Fixup {1356, 4, Fixup::Kind::ImageRvaData}, Fixup {1360, 4, Fixup::Kind::ImageRvaData}, Fixup {1364, 4, Fixup::Kind::ImageRvaData}, Fixup {1368, 4, Fixup::Kind::ImageRvaData}, Fixup {1372, 4, Fixup::Kind::ImageRvaData}, Fixup {1376, 4, Fixup::Kind::ImageRvaData}, Fixup {1380, 4, Fixup::Kind::ImageRvaData}, Fixup {1384, 4, Fixup::Kind::ImageRvaData}, Fixup {1388, 4, Fixup::Kind::ImageRvaData}, Fixup {1392, 4, Fixup::Kind::ImageRvaData}, Fixup {1396, 4, Fixup::Kind::ImageRvaData}, Fixup {1400, 4, Fixup::Kind::ImageRvaData}, Fixup {1404, 4, Fixup::Kind::ImageRvaData}, Fixup {1408, 4, Fixup::Kind::ImageRvaData}};
    inline constexpr std::array fixups_107EBE {Fixup {353, 4, Fixup::Kind::Address}};
    inline constexpr std::array bindings {
        Binding {0x107D60, "48 89 5C 24 08 48 63 C2 48 8B D9 45 0F B7 D8 48 83 7C C1 08 00 0F 84 F7 01 00 00 83 FA 01 0F 85 97 01 00 00 66 45 85 DB 0F 84 E4 01 00 00 B8 FF 9F 00 00 66 44 23 D8 B8 00 82 00 00 66 44 3B D8", 0, {}, 538, "46c1c4735d7081d76bf001209eb5e9f91f6eab11fad00058d8bda3dc5cb7dea5", fixups_107D60, true, {}, {}, {}},
        Binding {0x26D5F0, "48 89 5C 24 08 48 89 6C 24 18 48 89 74 24 20 57 41 56 41 57 48 83 EC 20 33 DB 45 8B F8 8B F3 44 8B F2 48 8B F9 66 66 66 0F 1F 84 00 00 00 00 00 8D 96 04 00 20 00 48 8B CF FF 57 38 8D 68 FB 83", 0, {}, 1412, "9abf9c6cfbf9d011effe6c0deaae60d479a79f665ded81563aa5b181047f9057", fixups_26D5F0, true, {}, {}, {}},
        Binding {0x107EBE, "48 89 5C 24 08 48 63 C2 48 8B D9 45 0F B7 D8 48 83 7C C1 08 00 0F 84 F7 01 00 00 83 FA 01 0F 85 97 01 00 00 66 45 85 DB 0F 84 E4 01 00 00 B8 FF 9F 00 00 66 44 23 D8 B8 00 82 00 00 66 44 3B D8", 0, {0, 0, 0, false, 350, 0, false}, 538, "46c1c4735d7081d76bf001209eb5e9f91f6eab11fad00058d8bda3dc5cb7dea5", fixups_107EBE, true, {}, {}, {}},
    };
    inline constexpr Profile profile {"MGS1Text", 0x8664, bindings};
}
}
