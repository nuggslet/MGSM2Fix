#include "config.h"

#include "m2fix.h"
#include "m2config.h"

#include <memory>

// std::string is compatible in Release configuration but it's not great to rely on API/ABI interop between two copies of the standard library.
// This enables Debug configuration and prevents damage that could be done to the game's object until our own copy (into our own std::string) is made.
template<typename T>
class M2InteropBasicString
{
private:
    static constexpr std::size_t BUFSIZE = 16 / sizeof(T);
    union {
        T *ptr;
        T buf[BUFSIZE] = { 0 };
    };
    std::size_t size;
    std::size_t capacity;

public:
    M2InteropBasicString(std::string_view str) {
        std::basic_string<T> s(str);
        std::memset(&buf[0], 0, sizeof(buf));
        size = s.size();
        capacity = s.capacity();
        if (capacity >= BUFSIZE) {
            ptr = new T[capacity + 1];
            std::memset(ptr, 0, (capacity + 1) * sizeof(T));
            std::memcpy(ptr, s.c_str(), size * sizeof(T));
            ptr[size] = T{};
        }
        else {
            std::memcpy(&buf[0], s.c_str(), size * sizeof(T));
        }
    }
    ~M2InteropBasicString() {
        // This is to detect which variant of the hook is used.
        // For `M2_GetCfgValue`, the string is not ours to free (not our allocator).
        if (M2Fix::GameInfo()->id != -1) return;
        if (capacity >= BUFSIZE) {
            delete[] ptr;
        }
    }
    constexpr const T *c_str() const noexcept {
        if (capacity >= BUFSIZE) {
            return ptr;
        }
        return &buf[0];
    }
};

#ifdef _WIN64
const char *Config::GetCfgValue(uintptr_t *ctx, const M2InteropString id, int index)
#else
const char * __fastcall Config::GetCfgValue(uintptr_t *ctx, uintptr_t _EDX, const M2InteropString id, int index)
#endif
{
    std::string key(id.c_str());

    // Game performs one look-up to check the key exists, and another to actually read the value.
    // Keep track of keys we've seen so we don't log the hit twice.
    static std::unordered_set<std::string> keys;
    if (keys.count(key) == 0) {
        spdlog::info("[M2] MWinResCfg::GetValue(\"{}\")", key);
        keys.insert(key);
    }

    if (key == "FORCE_TERMINATE_ON_CLOSE") return "1"; // Fixes alt-f4 not reliably exiting the main thread after main window is destroyed.

    if (key == "FULLSCREEN_MODE" || key == "BOOT_FULLSCREEN") {
        return M2Config::sFullscreenMode.c_str();
    }

    if (key == "FULLSCREEN_CURSOR" || key == "MOUSE_CURSOR") {
        return "0";
    }

    if (key == "WINDOW_VSYNC") {
        return "0";
    }

    // Cozmic's saved window position can cause newly created windows to end up off-screen if monitor enumeration has changed (yay for TV -> PC HDMI quirks.)
	// This forces it to always use your primary monitor for its creation origin.
    if (M2Fix::Game() == M2FixGame::Darius && M2Config::bExternalBorderless) {
        if (key == "LAST_WINDOW_POS_ENABLED") return "1";
        if (key == "LAST_WINDOW_POS_X" || key == "LAST_WINDOW_POS_Y") return "0";
    }

    if (key == "WINDOW_W" || key == "SCREEN_W" || key == "LAST_CLIENT_SIZE_X") {
        return M2Config::sExternalWidth.c_str();
    }

    if (key == "WINDOW_H" || key == "SCREEN_H" || key == "LAST_CLIENT_SIZE_Y") {
        return M2Config::sExternalHeight.c_str();
    }

#ifdef _WIN64
    return M2Hook::GetInstance().Invoke<const char *>(GetCfgValue, ctx, id, index);
#else
    return M2Hook::GetInstance().Invoke<const char *>(GetCfgValue, ctx, _EDX, id, index);
#endif
}

#ifdef _WIN64
int Config::GetCfgValueEx(uintptr_t *ctx, const M2InteropString *id)
#else
// Callers keep XMM values live across this lookup,
__declspec(naked) int __fastcall Config::GetCfgValueEx(uintptr_t *ctx, uintptr_t _EDX, const M2InteropString *id)
{
    __asm {
        push ebp
        mov ebp, esp
        sub esp, 512
        and esp, -16
        fxsave [esp]
        push dword ptr [ebp + 8]
        call GetCfgValueExImpl
        fxrstor [esp]
        mov esp, ebp
        pop ebp
        ret 4
    }
}

int __fastcall Config::GetCfgValueExImpl(uintptr_t *ctx, uintptr_t _EDX, const M2InteropString *id)
#endif
{
    std::string key(id->c_str());
    const std::uintptr_t base = ctx[1];

    // If we're here, the above (vastly preferable) hook cannot be done, due to game's optimisation level causing aggressive inlining.
    // This is a fallback approach where instead of returning `const char *` we return an out-of-bounds index into a `std::string` table.
    // Usual caveat around `std::string`: we actually use `M2InteropString` so that our Debug build can be compatible with a Release game.
    const char *value = nullptr;

    if (key == "FORCE_TERMINATE_ON_CLOSE") {  // Fixes alt-f4 not reliably exiting the main thread after main window is destroyed.
        value = "1";
    }

    if (key == "FULLSCREEN_MODE" || key == "BOOT_FULLSCREEN") {
        value = M2Config::sFullscreenMode.c_str();
    }

    if (key == "FULLSCREEN_CURSOR" || key == "MOUSE_CURSOR") {
        value = "0";
    }

    if (key == "WINDOW_VSYNC") {
        value = "0";
    }

    if (key == "WINDOW_W" || key == "SCREEN_W" || key == "LAST_CLIENT_SIZE_X") {
        value = M2Config::sExternalWidth.c_str();
    }

    if (key == "WINDOW_H" || key == "SCREEN_H" || key == "LAST_CLIENT_SIZE_Y") {
        value = M2Config::sExternalHeight.c_str();
    }

    // Game performs multiple lookups per key; log each key only once.
    static std::mutex keysMutex;
    static std::unordered_set<std::string> keys;
    {
        std::lock_guard<std::mutex> lock(keysMutex);
        if (keys.insert(key).second) {
            spdlog::info("[Config] MWinResCfg::GetValueEx(\"{}\"){}", key, value ? " [override]" : "");
        }
    }

    if (value) {
        struct Replacement {
            uintptr_t *ctx;
            std::uintptr_t base;
            std::string key;
            std::string value;
            std::unique_ptr<M2InteropString> result;
            std::unique_ptr<std::byte[]> buffer;
            unsigned int index;
        };
        struct ReplacementCache {
            std::mutex mutex;
            std::vector<Replacement> entries;
        };

        // The game's consumer lifetime is unknown; keep published allocations alive until process exit.
        static auto &cache = *new ReplacementCache;
        std::lock_guard<std::mutex> lock(cache.mutex);
        for (const Replacement &entry : cache.entries) {
            if (entry.ctx == ctx && entry.base == base && entry.key == key && entry.value == value) {
                return entry.index;
            }
        }
        auto result = std::make_unique<M2InteropString>(value);

        typedef struct {
            M2InteropString *a;
            M2InteropString *b;
        } M2InteropTable;

        constexpr std::uintptr_t addend = sizeof(M2InteropString);
        constexpr std::uintptr_t stride = addend + (sizeof(std::uintptr_t) * 3);

        // Over-allocate so that we can align to the table stride, to allow returning a whole integer number.
        auto buffer = std::make_unique<std::byte[]>(sizeof(M2InteropTable) + (stride - 1));
        std::uintptr_t address = reinterpret_cast<std::uintptr_t>(buffer.get());

        // Align the allocated address to the stride, thanks to above over-allocation.
        std::uintptr_t offset = stride - ((address - (base + addend)) % stride);
        if (offset == stride) offset = 0;
        address += offset;

        // Set up the table entry with our string value.
        M2InteropTable *table = reinterpret_cast<M2InteropTable *>(address);
        table->a = result.get();
        table->b = result.get();

        // Compute the actual return value - i.e. the table index.
        std::intptr_t distance = static_cast<std::intptr_t>(address) - (base + addend);
        unsigned int index = static_cast<std::uintptr_t>(distance) / stride;
        if (static_cast<std::uintptr_t>(distance) % stride != 0) {
            // Should never happen.
            spdlog::error("[Config] MWinResCfg::GetValueEx produced an invalid index.");
        }

        cache.entries.push_back({ ctx, base, key, value, std::move(result), std::move(buffer), index });
        return index;
    }

#ifdef _WIN64
    return M2Hook::GetInstance().Invoke<int>(GetCfgValueEx, ctx, id);
#else
    return M2Hook::GetInstance().Invoke<int>(GetCfgValueEx, ctx, _EDX, id);
#endif
}

#ifdef _WIN64
int Config::GetCfgInt(uintptr_t *ctx, const M2InteropString *id) //// Fixes alt-f4 not reliably exiting the main thread after main window is destroyed. Ray'z bypasses the regular GetCfgValue() stuff.
{
    const bool forceClose = std::string_view(id->c_str()) == "FORCE_TERMINATE_ON_CLOSE";
    const int value = M2Hook::GetInstance().Invoke<int>(GetCfgInt, ctx, id);
    return forceClose ? 1 : value;
}
#endif

void Config::Load()
{
    switch (M2Fix::Game())
    {
#ifndef _WIN64
        case M2FixGame::MGS1:
        case M2FixGame::Contra:
        case M2FixGame::Dracula:
        case M2FixGame::DraculaAdvance:
        case M2FixGame::Darius:
        case M2FixGame::Darius101:
        case M2FixGame::NMA1:
        case M2FixGame::NMA2:
        {
            bool ret = false;

            ret = M2Hook::GetInstance().Hook(
                "50 C6 01 00 E8 ?? ?? ?? FF 8B CF E8 ?? ?? ?? ?? 85 "
                "C0 78 1E 8B 57 04 8D 34 C0 8B 45 20 8D 0C 40",
                -0x48, GetCfgValue, "[Config-32A] MWinResCfg::GetValue"
            );
            if (!ret) {
                ret = M2Hook::GetInstance().Hook(
                    "51 8B 51 04 8B 41 08 2B C2 89 14 24 C1 F8 02 55",
                    0, GetCfgValueEx, "[Config-32] MWinResCfg::GetValueEx"
                );
            }

            break;
        }

        case M2FixGame::NightStrikers:
        {
            M2Hook::GetInstance().Hook(
                "8B 57 04 8D 34 C0 8B 45 20 8D 0C 40 8B 44 B2 18",
                -0x47, GetCfgValue, "[Config-32B] MWinResCfg::GetValue"
            );

            break;
        }

#else
        case M2FixGame::Ray:
        {
            M2Hook::GetInstance().Hook(
                "48 89 5C 24 ?? 57 48 83 EC ?? 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 44 24 ?? 48 8B FA 48 8B D9 48 89 54 24 ?? 48 8D 4C 24 ?? E8 ?? ?? ?? ?? 48 8B D0 48 8B CB E8 ?? ?? ?? ?? 48 85 C0",
                0, GetCfgInt, "[Config-64] MWinResCfg::GetInt"
            );
        }
        [[fallthrough]];

        case M2FixGame::MGS1:
        case M2FixGame::MGSR:
        case M2FixGame::DraculaDominus:
        case M2FixGame::Gradius:
        {
            M2Hook::GetInstance().Hook(
                "48 33 C4 48 89 44 24 50 48 8B FA 48 8B D9 48 89 "
                "54 24 48 48 8D 4C 24 28 E8 ?? ?? ?? ?? 48 8B D0 "
                "48 8B CB E8 ?? ?? ?? ?? 85 C0 78 25 48 98 48 6B",
                -0x11, GetCfgValue, "[Config-64A] MWinResCfg::GetValue"
            );

            break;
        }

        case M2FixGame::MGSGB:
        {
            M2Hook::GetInstance().Hook(
                "48 33 C4 48 89 44 24 50 49 63 F0 48 8B FA 48 8B "
                "D9 48 89 54 24 48 48 8D 4C 24 28 E8 ?? ??",
                -0x16, GetCfgValue, "[Config-64B] MWinResCfg::GetValue"
            );

            break;
        }

#endif
        default: break;
    }
}
