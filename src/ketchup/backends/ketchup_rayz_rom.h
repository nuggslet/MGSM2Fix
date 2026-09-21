#pragma once

#include "ketchup_arcade_regions.h"

namespace Ketchup::Rayz
{
    using Arcade::ArchiveMember;
    using Arcade::BuildOrLoad;
    using Arcade::Bytes;
    using Arcade::CheckLengths;
    using Arcade::CheckSources;
    using Arcade::Compile;
    using Arcade::Cpu;
    using Arcade::CpuCount;
    using Arcade::Identity;
    using Arcade::Pack;
    using Arcade::Prepared;
    using Arcade::Region;
    using Arcade::Regions;
    using Arcade::StoredArchive;
    using Arcade::Targets;
    using Arcade::Title;
    using Arcade::Unpack;

    inline constexpr std::array F3Regions {
        Region { "cpu.bin", "9e213a1850bcedecc0eb5db0b50f269baa0f82b9c82d82a3fafb8cca0f8569e5", 1048576, Cpu::M68020 },
        Region { "sub.bin", "6889589762c586df07227f3546c0293bc78ca1c46700bcedaa029f4433aacc01", 524288, Cpu::M68k },
        Region { "pcm.bin", "f079cfec6c871f65da3203f3df38df346477700337d21f6a2f5012d26c73d63d", 4194304 },
        Region { "spr1.bin", "7fed7fddfa173d5d76c29064986e8b404e94e36b63c1534ccc6167035d6fc050", 3145728 },
        Region { "spr2.bin", "8e118b07dc9ecf471a39ec964e9f897cdfb37bbacd963b61049c6a6bbba2063e", 3145728 }
    };
    inline constexpr std::array FXRegions { Region { "ram.le32.bin",
                                                "8877b4684633eff35d50787ed7e87816f14cf980b33f1eb5f2b308425b70822d",
                                                4194304, Cpu::R3000 },
        Region { "rom.le32.bin", "061d3a70bbdd6709d0b545479be8f69dd24b790e9494f2dcbdd5340a96149945", 12582912,
            Cpu::R3000 } };
    inline constexpr std::array GNetRegions {
        Region {
            "ram.le32.bin", "642ed239ad63e204612eed09bbff7b28091cf62f26f07badadbe6a950f6be76f", 4194304, Cpu::R3000 },
        Region { "card.bin", "977fc9383392a79f8bd4d76c0923505c308e13a82e79782ac6f0c1c938b9a1bb", 40960000, Cpu::R3000 }
    };
    inline constexpr std::array Titles { Title { "RayForce\\ARCADERF", "rayforce-arcade", "f3", F3Regions },
        Title { "RayStorm", "raystorm-arcade", "fx", FXRegions },
        Title { "RayCrisis", "raycrisis-arcade", "gnet", GNetRegions } };
} // namespace Ketchup::Rayz
