#pragma once

#include "m2hook.h"
#include "m2game.h"

#include "m2utils.h"
#include "m2config.h"

#include "sqhook.h"
#include "epi.h"

#include "config.h"
#include "borderless.h"
#include "dx11.h"
#include "dx9.h"
#include "stereo_audio_fix.h"
#ifndef _WIN64
#include "alt_f4_hang_fix.h"
#endif
#include "color_correction.hpp"

#include "versionchecker.h"
#include "ketchup_assets.h"

#include "mgs1.h"
#include "mgs1in4.h"
#include "collection.h"

enum class M2System
{
    None,
    PlayStation,
    NES,
    SNES,
    MegaDrive,
    MegaCD,
    MasterSystem,
    Arcade,
    Other,
    GameBoy,
    GBA,
    DS,
    Count
};

enum class M2FixGame
{
    Unknown,
    MGS1,
    MGSR,
    MGS1in4,
    MGSGB,
    Contra,
    Dracula,
    DraculaAdvance,
    DraculaDominus,
    Ray,
    Darius,
    Darius101,
    Gradius,
    NightStrikers,
    NMA1,
    NMA2,
};

struct M2FixInfo
{
    int id;
    std::string_view classname;
    std::string_view module;
    std::string_view title;
    M2Game & game;
};

class M2Fix
{
public:
    M2Fix() {}

    static auto & GetInstance()
    {
        static M2Fix instance;
        return instance;
    }

    static std::string FixName()
    {
        return std::string(GetInstance().m_sFixName);
    }

    static std::string FixVersion()
    {
        return std::string(GetInstance().m_sFixVer);
    }

    static std::string LogFile()
    {
        return std::string(GetInstance().m_sLogFile);
    }

    static std::string ConfigFile()
    {
        return std::string(GetInstance().m_sConfigFile);
    }

    static const char* SystemName(M2System system)
    {
        switch (system) {
            case M2System::PlayStation: return "PlayStation";
            case M2System::NES: return "NES";
            case M2System::SNES: return "SNES";
            case M2System::MegaDrive: return "MegaDrive";
            case M2System::MegaCD: return "MegaCD";
            case M2System::MasterSystem: return "MasterSystem";
            case M2System::Arcade: return "Arcade";
            case M2System::Other: return "Other";
            case M2System::GameBoy: return "GameBoy";
            case M2System::GBA: return "GBA";
            case M2System::DS: return "DS";
            default: return "None";
        }
    }

    static M2System SystemForCore(std::string_view core)
    {
        if (core.empty()) return M2System::None;
        if (core == "psx") return M2System::PlayStation;
        if (core == "nes") return M2System::NES;
        if (core == "sfc_cga") return M2System::SNES;
        if (core == "md") return M2System::MegaDrive;
        if (core == "megacd") return M2System::MegaCD;
        if (core == "sms") return M2System::MasterSystem;
        if (core == "gameboy") return M2System::GameBoy;
        if (core == "gba") return M2System::GBA;
        if (core == "dra01" || core == "dra02" || core == "dra03") return M2System::DS;

        if (core == "contra" || core == "scontra" ||      // Contra Anniversary Collection
            core == "ac_dracula" ||                       // Castlevania Anniversary Collection
            core == "remake_dracula" ||                   // Castlevania Dominus Collection
            core == "darius" || core == "darius2" ||      // Darius Cozmic Collection Arcade
            core == "f3" ||                               // Darius Cozmic Collection Arcade & Ray'z Arcade Chronology
            core == "fx_101" ||                           // G-Darius HD
            core == "fx" || core == "gnet" ||             // Ray'z Arcade Chronology
            core == "nightstr" || core == "spacegun" || core == "opwolf" || core == "opthunder" ||        // Operation Night Strikers
            core == "gradius" || core == "gradius2" || core == "gradius3" || core == "salamander" || core == "salamander2" || core == "salamander2cnv" || core == "salamander3") return M2System::Arcade; // Gradius Origins

        return M2System::Other; // fallback for future M2 cores that we don't have mapped yet.
    }

    static M2FixGame Game()
    {
        return GetInstance().m_eGame;
    }

    static M2FixInfo *GameInfo()
    {
        return GetInstance().m_kGame;
    }

    static M2Game & GameInstance()
    {
        return GameInfo()->game;
    }

    static void Main(HINSTANCE hinstDLL)
    {
        M2Hook::Attach(hinstDLL);

        M2Fix::CheckModules();
        M2Fix::Logging();
        M2Utils::LogSystemInfo();

        M2Config::LoadInstance();
        M2Utils::CompatibilityWarnings();
        if (M2Config::bBreak) __debugbreak();

        if (M2Fix::DetectGame())
        {
            M2Utils::CreateSteamAppId();

            spdlog::info("{} v{} started for {}.",
                M2Fix::FixName(),
                M2Fix::FixVersion(),
                M2Fix::GameInfo()->title
            );
            spdlog::info("----------");

            if (M2Config::bConsole) M2Fix::Console();

            SetProcessDPIAware(); // fixes window size when launched through vs debug when DPI scaling is > 100%

            EPI::LoadInstance();
            SQHook<>::LoadInstance();
            Ketchup::Assets::Load();

            static DX11 dx11;
            DX11::LoadInstance(&dx11);

            static DX9 dx9;
            DX9::LoadInstance(&dx9);

            ColorCorrection::Setup();
            StereoAudioFix::Setup();

#ifndef _WIN64
            AltF4HangFix::Setup();
#endif
            if (M2Config::bExternalEnabled) Config::LoadInstance();
            if (M2Config::bExternalBorderless) Borderless::LoadInstance();

            auto & Game = M2Fix::GameInstance();
            for (auto & Machine : Game.MachineInstances()) {
                Machine.get().Load();
            }
            Game.Load();

            spdlog::info("----------");
        }

        if (M2Config::bShouldCheckForUpdates)
        {
            LatestVersionChecker checker;
            checker.checkForUpdates();
            spdlog::info("----------");
        }
    }

    static void Logging()
    {
        auto path = M2Hook::GetInstance().ModuleLocation().parent_path();

        try {
            spdlog::init_thread_pool(8192, 1);
            auto sink = std::make_shared<spdlog::sinks::basic_file_sink_mt>((path / LogFile()).string(), true);
            auto logger = std::make_shared<spdlog::async_logger>(FixName(), sink, spdlog::thread_pool(), spdlog::async_overflow_policy::block);
            spdlog::set_default_logger(logger);
        }
        catch (const spdlog::spdlog_ex & ex) {
            std::string message = fmt::format("Log initialisation failed: {}.", ex.what());
            MessageBox(NULL, message.c_str(), m_sFixName.data(), MB_ICONERROR | MB_OK);
            std::exit(1);
        }

        spdlog::flush_on(spdlog::level::debug);
        spdlog::info("{} v{} loaded.", FixName(), FixVersion());
        spdlog::info("----------");
    }

    static void CheckModules()
    {
        auto path = M2Hook::GetInstance(".").ModuleLocation().parent_path();
        auto name = M2Hook::GetInstance(".").ModuleLocation().filename();
#ifndef _WIN64
        std::string name_double = fmt::format("{}32.asi", m_sFixName);
#else
        std::string name_double = fmt::format("{}64.asi", m_sFixName);
#endif
        bool has_single = std::filesystem::exists(path / fmt::format("{}.asi", m_sFixName));
        bool has_double = std::filesystem::exists(path / name_double);
        if (has_single && has_double) {
            if (name == name_double) {
                std::string title = fmt::format(
                    "{}: Duplicate Install",
                    m_sFixName
                );
                std::string message = fmt::format(
                    "{}.asi and {} both exist. One of them must be deleted as the current configuration is loading the mod twice.",
                    m_sFixName, name_double
                );
                MessageBox(NULL, message.c_str(), title.c_str(), MB_ICONERROR | MB_OK);
                std::exit(1);
            }
            Sleep(INFINITE);
        }
    }

    static BOOL WINAPI ConsoleHandler(DWORD dwCtrlType)
    {
        switch (dwCtrlType) {
            case CTRL_C_EVENT:
                __debugbreak();
                return TRUE;
            default: break;
        }
        return FALSE;
    }

    static void Console()
    {
        FILE *dummy = {};
        AllocConsole();
        freopen_s(&dummy, "CONIN$", "r", stdin);
        freopen_s(&dummy, "CONOUT$", "w", stdout);

        auto title = fmt::format("{} v{} - {}", m_sFixName, m_sFixVer, m_kGame->title);
        SetConsoleTitle(title.c_str());

        auto console = CreateFileA("CONOUT$", GENERIC_WRITE | GENERIC_READ,
            FILE_SHARE_WRITE, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL
        );

        auto window = GetConsoleWindow();
        SetWindowPos(window, HWND_TOPMOST, 0, 0, 0, 0,
            SWP_DRAWFRAME | SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW
        );
        ShowWindow(window, SW_NORMAL);

        SetConsoleMode(window, ENABLE_ECHO_INPUT | ENABLE_LINE_INPUT);

        CONSOLE_FONT_INFOEX font = { sizeof(font) };
        GetCurrentConsoleFontEx(console, false, &font);
        font.dwFontSize.X = 12;
        font.dwFontSize.Y = 12;
        SetCurrentConsoleFontEx(console, false, &font);

        RECT rect = {};
        GetWindowRect(window, &rect);
        int width = rect.right - rect.left;
        int height = rect.bottom - rect.top;
        MoveWindow(window, rect.left, rect.top, width, height, true);

        COLORREF key = {}; BYTE alpha = {}; DWORD flags = {};
        GetLayeredWindowAttributes(window, &key, &alpha, &flags);
        alpha = (256 / 5) * 4;
        flags = LWA_ALPHA;
        SetLayeredWindowAttributes(window, key, alpha, flags);

        SetConsoleCtrlHandler(ConsoleHandler, true);

        auto logger = spdlog::default_logger();
        auto sink = std::make_shared<spdlog::sinks::wincolor_stdout_sink_mt>();
        logger->sinks().push_back(sink);
    }

    static std::string Command()
    {
        if (_kbhit() == 0) return {};

        std::string command;
        std::getline(std::cin, command);

        return command;
    }

    static bool DetectGame()
    {
        spdlog::info("[Module] Name: {}", M2Hook::GetInstance().ModuleName());
        spdlog::info("[Module] Path: {}", M2Hook::GetInstance().ModulePath());
        spdlog::info("[Module] Address: {}", M2Hook::GetInstance().ModuleAddress());
        spdlog::info("[Module] Timestamp: {} ({})",
            M2Hook::GetInstance().ModuleVersion(),
            M2Hook::GetInstance().ModuleTimestamp()
        );
        spdlog::info("----------");

        uintptr_t _classname = M2Hook::GetInstance().Scan(
            "43 4C 41 53 53 4E 41 4D 45 20 3D 20",
            0xC // `CLASSNAME = `
        );
        for (auto & [type, info] : M2Fix::GetInstance().m_kGames)
        {
            std::string module = M2Hook::GetInstance().ModuleName();
            if (!info.module.empty() && module != info.module) {
                continue;
            }

            if (_classname == 0)
            {
                if (!info.classname.empty()) break;

                m_eGame = type;
                m_kGame = &info;

                spdlog::info("Detected game: {} (Steam app {}).", info.title, info.id);
                return true;
            }

            std::string_view classname = M2Hook::ReadUntilTabOrCRLF(_classname);
            if (info.classname == classname)
            {
                m_eGame = type;
                m_kGame = &info;

                if (m_kGame->title.empty()) {
                    m_kGame->title = M2Hook::ReadUntilTabOrCRLF(
                        M2Hook::GetInstance().Scan(
                            "43 41 50 54 49 4F 4E 20 3D 20",
                            0xA
                        )); // `CAPTION = `
                }

                const std::string_view path = M2Hook::ReadUntilTabOrCRLF(
                    M2Hook::GetInstance().Scan(
                        "42 41 43 4B 55 50 5F 42 41 53 45 5F 50 41 54 48 20 3D 20",
                        0x13
                    )); // `BACKUP_BASE_PATH = `

                if (path.find("?Epic_AccountID?") != std::string::npos) {
                    m_kGame->id = -1;
                    spdlog::info("Detected game: {} (Epic Games).", info.title);
                }
                else {
                    spdlog::info("Detected game: {} (Steam app {}).", info.title, info.id);
                }

                return true;
            }
        }

        spdlog::critical("Failed to detect supported game, {} isn't supported by {}.",
            M2Hook::GetInstance().ModuleIdentifier(),
            m_sFixName
        );

        std::string title = fmt::format(
            "{}: Unsupported Game",
            M2Fix::GetInstance().FixName()
        );

        std::string message = fmt::format(
            "Failed to detect {} as a game supported by {}."
            "\n\n",
            M2Hook::GetInstance().ModuleIdentifier(),
            m_sFixName
        );

        if (M2Hook::GetInstance().Scan(
            "53 71 75 69 72 72 65 6C 20 32 2E 32 2E 34 20 73 74 61 62 6C 65",
            0 /* `Squirrel 2.2.4 stable` */) != 0) {
            message += fmt::format(
                "This may be due to a {} bug, faulty install, a recent game update or the game is a fresh release requiring an update to {}."
                "\n\n",
                m_sFixName, m_sFixName
            );
        } else {
            message += fmt::format(
                "The game does not appear to use the Squirrel virtual machine, which means it will likely never be compatible with {}."
                "\n\n",
                m_sFixName
            );
        }

        if (!M2Utils::IsSteamOS()) {
            message += fmt::format(
                "Want to visit the {} issue tracker?",
                m_sFixName
            );
            if (MessageBoxA(nullptr, message.c_str(), title.c_str(), MB_ICONERROR | MB_OKCANCEL) == IDOK) {
                ShellExecuteA(0, NULL, (std::string(PRIMARY_REPO_URL) + "/issues").c_str(), NULL, NULL, SW_SHOWDEFAULT);
            }
        }
        else {
            message += fmt::format(
                "Visit {} for the {} issue tracker.",
                std::string(PRIMARY_REPO_URL) + "/issues",
                m_sFixName
            );
            MessageBoxA(nullptr, message.c_str(), title.c_str(), MB_ICONERROR | MB_OK);
        }

        return false;
    }

private:
    static constexpr std::string_view m_sFixName    = FIX_NAME;
    static constexpr std::string_view m_sFixVer     = VERSION_STRING;
    static constexpr std::string_view m_sLogFile    = FIX_NAME ".log";
    static constexpr std::string_view m_sConfigFile = FIX_NAME ".ini";

    std::multimap<M2FixGame, M2FixInfo> m_kGames = {
        { M2FixGame::MGS1,               { 2131630, "MGS1",                         "METAL GEAR SOLID.exe",      "",                   MGS1::GetInstance()                       } },
        { M2FixGame::MGS1in4,            { 2492670, "",                             "mgs1.exe",                  "METAL GEAR SOLID 4", MGS1in4::GetInstance()                    } },
        { M2FixGame::MGSR,               { 2306740, "MGSBC",                        "MGS MC1 Bonus Content.exe", "",                   Collection::MGSR::GetInstance()           } },
        { M2FixGame::MGSGB,              { 3036720, "MGSBC",                        "MGS MC2 Bonus Content.exe", "",                   Collection::MGSGB::GetInstance()          } },
        { M2FixGame::Contra,             { 1018020, "CONTRACOLLECTION",             "",                          "",                   Collection::Contra::GetInstance()         } },
        { M2FixGame::Dracula,            { 1018010, "CASTLEVANIACOLLECTION",        "",                          "",                   Collection::Dracula::GetInstance()        } },
        { M2FixGame::DraculaAdvance,     { 1552550, "CASTLEVANIAADVANCECOLLECTION", "",                          "",                   Collection::DraculaAdvance::GetInstance() } },
        { M2FixGame::DraculaDominus,     { 2369900, "CASTLEVANIADOMINUSCOLLECTION", "",                          "",                   Collection::DraculaDominus::GetInstance() } },
        { M2FixGame::Ray,                { 2478020, "RAC",                          "",                          "",                   Collection::Ray::GetInstance()            } },
        { M2FixGame::Darius,             { 1638330, "DariusCozmicCollection",       "",                          "",                   Collection::Darius::GetInstance()         } },
        { M2FixGame::Darius101,          { 1640160, "GDarius",                      "",                          "",                   Collection::Darius101::GetInstance()      } },
        { M2FixGame::Gradius,            { 2897590, "GRADIUSORIGINCOLLECTION",      "",                          "",                   Collection::Gradius::GetInstance()        } },
        { M2FixGame::NightStrikers,      { 3099790, "OPERATIONNIGHTSTRIKERS",       "",                          "",                   Collection::NightStrikers::GetInstance()  } },
        { M2FixGame::NMA1,               { 1250250, "NAMCOMUSEUMARC1",              "",                          "",                   Collection::NMA1::GetInstance()           } },
        { M2FixGame::NMA2,               { 1254620, "NAMCOMUSEUMARC2",              "",                          "",                   Collection::NMA2::GetInstance()           } },
    };

    static inline M2FixInfo *m_kGame;
    static inline M2FixGame m_eGame;
};
