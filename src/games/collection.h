#pragma once

#include "m2game.h"
#include "m2config.h"
#include "ketchup_backends.h"

// A collection whose fix-side work is its native Ketchup backends.
template<typename... Backends>
class M2Collection : public M2Game
{
public:
    static auto & GetInstance()
    {
        static M2Collection instance;
        return instance;
    }

    // Mod folders are always created, as MGS1's are; [Ketchup] Enabled is the one switch for every native backend.
    virtual void Load() override
    {
        (Backends::CreateFolders(), ...);
        if (M2Config::bKetchupEnabled) {
            (Backends::LoadInstance(), ...);
        }
    }
};

// Each collection ships for one architecture, and its backends are only built
// there; the other build has nothing to load for it.
#ifdef _WIN64
template<typename... Backends>
using M2Collection64 = M2Collection<Backends...>;
template<typename...>
using M2Collection32 = M2Game;
#else
template<typename... Backends>
using M2Collection32 = M2Collection<Backends...>;
template<typename...>
using M2Collection64 = M2Game;
#endif

// Named after their M2FixGame entries.
namespace Collection
{
    using MGSR = M2Collection64<KetchupNES>;
    using MGSGB = M2Collection64<KetchupGB>;
    using Contra = M2Collection32<KetchupContra, KetchupContraArcade>;
    using Dracula = M2Collection32<KetchupAnniversary>;
    using DraculaAdvance = M2Collection32<KetchupAdvance>;
    using DraculaDominus = M2Collection64<KetchupDominusArcade, KetchupDS>;
    using Ray = M2Collection64<KetchupRayz>;
    using Darius = M2Collection32<KetchupDarius>;
    using Darius101 = M2Collection32<KetchupGDarius, KetchupGDariusArcade>;
    using Gradius = M2Collection64<KetchupGradius, KetchupGradiusArcade>;
    using NightStrikers = M2Collection32<KetchupNightStrikers, KetchupNightStrikersArcade>;
    using NMA1 = M2Collection32<KetchupNamco1>;
    using NMA2 = M2Collection32<KetchupNamco2>;
} // namespace Collection
