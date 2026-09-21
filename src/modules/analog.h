#pragma once

#include "m2fixbase.h"

class Analog : public M2FixBase
{
public:
	static auto & GetInstance()
	{
		static Analog instance;
		return instance;
	}

	static void LoadInstance() {
		GetInstance().Load();
	}

	virtual void Load() override;

	static unsigned char *GetPadState();

private:
	static inline unsigned char *PadState = nullptr;
#ifndef _WIN64
	static uintptr_t __fastcall ReadPad(unsigned char *addr, unsigned int id, unsigned char *state);
#else
	static uintptr_t __fastcall ReadPad(unsigned char *state, unsigned int id, unsigned char *addr);
#endif
};
