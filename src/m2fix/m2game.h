#pragma once

#include "stdafx.h"

#include "m2fixbase.h"
#include "m2machine.h"
#include "ketchup.h"

class M2Game : public M2FixBase
{
public:
	M2Game() {}

	static auto & GetInstance()
	{
		static M2Game instance;
		return instance;
	}

	virtual std::vector<std::reference_wrapper<M2Machine>> MachineInstances()
	{
		return { M2Machine::GetInstance() };
	}

	virtual std::vector<Ketchup_TitleInfo> *SQKetchupHook() { return nullptr; }
	// Patches the fix writes to the disc image itself, alongside the mods
	// folder's PPFs. Keyed by title, version and disk; see Ketchup_DiskPatch.
	virtual std::vector<Ketchup_DiskPatch> *SQKetchupPatches() { return nullptr; }
	// `packages` are the ids of the ketchup.json packages found in `root`.
	virtual Ketchup_PatchPlan SQKetchupPlan(const std::filesystem::path &root,
		const Ketchup_TitleInfo &title, const Ketchup_VersionInfo &version, const Ketchup_DiskInfo &disk,
		const std::set<std::string> &packages)
	{
		Ketchup_PatchPlan plan;
		for (const auto &entry : std::filesystem::directory_iterator(root)) {
			if (entry.is_regular_file()) plan.patches.push_back({ entry.path(), {} });
		}
		std::sort(plan.patches.begin(), plan.patches.end(), [](const auto &first, const auto &second) {
			return first.path < second.path;
		});
		return plan;
	}
	// Disc-image regions whose incoming collection patches should be reported.
	virtual void SQPatchWatchHook() {}

	virtual void SQOnMemoryDefine() {}
	virtual void SQOnUpdateGadgets() {}
	virtual void SQOnInitSystemFirst() {}
	virtual void SQOnInitSystemLast() {}
	// A game starts or ends; `folders` are its mod folders, as for game scripts and assets.
	virtual void SQOnBeginGameplay(std::span<const std::filesystem::path> folders) {}
	virtual void SQOnEndGameplay() {}
	// A Squirrel-side setRamValue is about to run. Return true to have the
	// caller's Squirrel call stack logged (the game decides which writes matter).
	// The game may redirect `offset` or change `value` before the native write.
	virtual bool SQOnRamWrite(unsigned width, unsigned &offset, unsigned &value) { return false; }
	// Likewise for a Squirrel-side getRamValue.
	virtual bool SQOnRamRead(unsigned width, unsigned offset) { return false; }
	// A selected official CD patch is about to register. True filters the write.
	virtual bool SQFilterCdRomPatch(const std::filesystem::path &image, uint64_t offset,
		std::span<const unsigned char> bytes, std::string_view file) { return false; }
	virtual bool SQFilterRamPatch(const std::filesystem::path &image, uint32_t offset, size_t size) { return false; }
	// A selected official high-resolution texture is about to register.
	virtual bool SQFilterTexturePatch(unsigned id) { return false; }

	virtual std::any EPIModuleHook() { return {}; }
	// Guest callbacks added to the game's user modules (a PSX_ModuleTables), for addresses with no native handler.
	virtual std::any EPIAdditionalModuleHook() { return {}; }

	virtual void EPIOnLoadImage(void *image, unsigned int size) {}
	virtual bool EPIOnMachineCommand(std::any machine, int cmd, unsigned int **args) { return true; }
	virtual bool EPIOnCommandCPU(std::any cpu, int cmd, unsigned int **args) { return true; }

};
