#pragma once

#include "m2fixbase.h"

// The native backends, one per cartridge or arcade host a collection ships.
// Each is defined in its own ketchup_<name>.cpp and loaded by the game that
// owns it; see games/collection.h.
template<typename Backend>
class KetchupBackend : public M2FixBase
{
public:
    static auto & GetInstance()
    {
        static Backend instance;
        return instance;
    }

    static void LoadInstance() { GetInstance().Load(); }
};

#define KETCHUP_BACKEND(Name) \
    class Name : public KetchupBackend<Name> \
    { \
    public: \
        static void CreateFolders(); \
        virtual void Load() override; \
    }

KETCHUP_BACKEND(KetchupAdvance);
KETCHUP_BACKEND(KetchupAnniversary);
KETCHUP_BACKEND(KetchupContra);
KETCHUP_BACKEND(KetchupContraArcade);
KETCHUP_BACKEND(KetchupDarius);
KETCHUP_BACKEND(KetchupDominusArcade);
KETCHUP_BACKEND(KetchupDS);
KETCHUP_BACKEND(KetchupGB);
KETCHUP_BACKEND(KetchupGDarius);
KETCHUP_BACKEND(KetchupGDariusArcade);
KETCHUP_BACKEND(KetchupGradius);
KETCHUP_BACKEND(KetchupGradiusArcade);
KETCHUP_BACKEND(KetchupNamco1);
KETCHUP_BACKEND(KetchupNamco2);
KETCHUP_BACKEND(KetchupNES);
KETCHUP_BACKEND(KetchupNightStrikers);
KETCHUP_BACKEND(KetchupNightStrikersArcade);
KETCHUP_BACKEND(KetchupRayz);

#undef KETCHUP_BACKEND
