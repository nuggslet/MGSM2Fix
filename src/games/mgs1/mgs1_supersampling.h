#pragma once

#include "m2fixbase.h"

class MGS1Supersampling : public M2FixBase
{
public:
    static MGS1Supersampling & GetInstance()
    {
        static MGS1Supersampling instance;
        return instance;
    }

    static void LoadInstance() { GetInstance().Load(); }

    virtual void Load() override;
};
