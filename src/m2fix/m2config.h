#pragma once

#include "stdafx.h"

#include "m2fixbase.h"
#include "mgs1_official_settings.h"
#include "mgs1_official_textures.h"

enum class M2System;

// What to do about the collection's replacement for MGS1's Option -> SCREEN
// help texture. See [Patches] BrightnessText in the ini.
enum class M2BrightnessText
{
    Collection,   // leave it alone
    Fixed,        // its four lines, at the position the game draws them
    Original,     // the game's own six lines, at that same position
};

class M2Config : public M2FixBase
{
public:
    M2Config()
    {
        bPatchesRemoveUnderpants = true;
        bPatchesEnableMosaic = true;
        bPatchesRestoreGhosts = true;
        bPatchesRestoreMedicine = true;
        bPatchesThinTexturedQuads = true;
        eBrightnessText = M2BrightnessText::Fixed;
    }

    static auto & GetInstance()
    {
        static M2Config instance;
        return instance;
    }

    static void LoadInstance()
    {
        GetInstance().Load();
    }

    virtual void Load() override;

public:
    static inline bool bDebuggerEnabled;
    static inline int iDebuggerPort;
    static inline bool bDebuggerAutoUpdate;
    static inline bool bDebuggerExclusive;
    static inline std::optional<bool> bSmoothing;
    static inline std::optional<bool> bScanline;
    static inline std::optional<bool> bDotMatrix;
    static inline bool bDithering = true;
    static inline float fDitheringScale = 1.0f;
    static inline bool bBreak;
    static inline bool bConsole;
    static inline bool bError;
    static inline int iLevel;
    static inline int iNativeLevel;
    static inline int iEmulatorLevel;
    static inline int iRendererLevel;
    static inline bool bHUDCapture = false;
    static inline bool bRenderCapture = false;
    static inline int iRenderFPS = 30;
    static inline bool bFreecam = false;
    static inline float fFreecamSpeed = 10000.0f;
    static inline float fFreecamMouseSensitivity = 0.2f;
    static inline bool bGamePAL60 = false;
    static inline bool bGameFirstPerson = false;
    static inline MGS1Official::Settings mOfficialPatches;
    static inline MGS1OfficialTextures::Settings mOfficialTextures;
    static inline bool bKetchupEnabled = false;
    static inline bool bKetchupAssets = false;
    static inline bool bKetchupScripts = false;
    static inline std::string sKetchupInventoryDirectory;
    static inline bool bExternalEnabled;
    static inline int iExternalWidth;
    static inline int iExternalHeight;
    static inline bool bExternalWindowed;
    static inline bool bExternalBorderless;
    static inline bool bInternalEnabled;
    static inline bool bInternalBorderless;
    static inline int iInternalHeight;
    static inline bool bInternalWidescreen;
    static inline bool bInternalWidescreenHUD = false;
    static std::map<M2System, bool> mColorCorrection;
    static inline std::optional<bool> bAnalog;
    static inline std::optional<bool> bSwapSticks;
    static inline bool bRemoveDeadzone;
    static inline bool bForceStereoAudio = true;
    static inline bool bLauncherSkipNotice;
    static inline bool bLauncherStartGame;
    static inline bool bGameStageSelect;
    static inline std::string sGameStageSelect;   // the menu stage to open: "select", or select1..4 / selectd
    static inline bool bGameEnglishText;
    static inline bool bCheatsUnlockBriefing;
    static inline bool bCheatsUnlockVRMissions = false;
    static inline bool bCheatsUnlockVRExtras = false;
    static inline bool bCheatsUnlockVRMovies = false;
    static inline bool bCheatsUnlockTitleBonuses = false;
    static inline bool bPatchesIntegralEnglish = true;
    static inline bool bPatchesIntegralVREnglish = true;
    static inline bool bPatchesGrenadeDelay = true;
    static inline std::vector<int> vCheatsGiveItems;
    static inline std::vector<int> vCheatsGiveWeapons;
    static inline bool bPatchesDisableRAM;
    static inline bool bPatchesDisableCDROM;
    static inline bool bPatchesDisableFont;
    static inline bool bPatchesRemoveUnderpants;
    static inline bool bPatchesEnableMosaic;
    static inline bool bPatchesRestoreGhosts;
    static inline bool bPatchesRestoreMedicine;
    // Given a value here as well: the GPU hook reads it on every polygon.
    static inline bool bPatchesThinTexturedQuads = true;
    // Given a value here, not just in the constructor: an enum's zero is
    // Collection, so a read before the singleton is first constructed would
    // otherwise see the wrong default.
    static inline M2BrightnessText eBrightnessText = M2BrightnessText::Fixed;
    static inline bool bShouldCheckForUpdates;
    static inline bool bConsoleUpdateNotifications;
    static inline bool bDisableWindowsFullscreenOptimization;
    static inline bool bDisableWindowsSlideshowWarning;

    static inline std::string sFullscreenMode;
    static inline std::string sExternalWidth;
    static inline std::string sExternalHeight;

private:
    inipp::Ini<char> m_ini;
};
