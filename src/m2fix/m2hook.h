#pragma once

#include "stdafx.h"
#include <atomic>

template<unsigned Variant, auto Function, typename Args = typename FunctionTraits<decltype(Function)>::ArgTypes>
struct M2VirtualInlineAdapter;

class M2Hook
{
public:
    M2Hook(HMODULE module = nullptr)
        : m_module(module)
    {
        new (&m_vmtHooks) decltype(m_vmtHooks) {};
        new (&m_vmHooks)  decltype(m_vmHooks)  {};
    }

    virtual ~M2Hook() {}

    static auto & GetInstance(std::optional<std::string> name = std::nullopt, HMODULE module = nullptr)
    {
        static std::map<std::optional<std::string>, M2Hook> instances;
        if (name && name->empty()) name = std::nullopt;
        if (instances.count(name) == 0) {
            if (!module) module = GetModuleHandle(name ? name->c_str() : nullptr);
            instances.try_emplace(name, module);
        }
        return instances[name];
    }

    static void Attach(HINSTANCE hinstDLL)
    {
        GetInstance(".", reinterpret_cast<HMODULE>(hinstDLL));
    }

    template<typename Function>
    bool Hook(const char *signature, std::ptrdiff_t offset, Function && function, const char *label = nullptr)
    {
        void *addr = reinterpret_cast<void *>(Scan(signature, offset, label));
        if (!addr) return false;

        return Hook(addr, function, label);
    }

    template<typename Function>
    bool Hook(void *addr, Function && function, const char *label = nullptr)
    {
        if (m_hooks.contains(function)) {
            if (label) spdlog::warn("{} hook failed: callback already registered.", label);
            return false;
        }
        auto && hook = safetyhook::InlineHook::create(addr, function, safetyhook::InlineHook::StartDisabled);

        // Publish the trampoline before the target can reach the callback.
        bool enabled = false;
        if (hook) {
            auto & stored = m_hooks[function] = std::move(*hook);
            enabled = static_cast<bool>(stored.enable());
            if (!enabled) m_hooks.erase(function);
        }

        if (label && enabled)  spdlog::info("{} hook succeeded.", label);
        if (label && !enabled) spdlog::warn("{} hook failed.", label);
        return enabled;
    }

    bool MidHook(const char *signature, std::ptrdiff_t offset, safetyhook::MidHookFn function, const char *label = nullptr)
    {
        void *addr = reinterpret_cast<void *>(Scan(signature, offset, label));
        if (!addr) return false;

        return MidHook(addr, function, label);
    }

    bool MidHook(void *addr, safetyhook::MidHookFn function, const char *label = nullptr)
    {
        if (m_midHooks.contains(addr)) {
            if (label) spdlog::warn("{} hook failed: address already hooked.", label);
            return false;
        }
        auto && hook = safetyhook::MidHook::create(addr, function);

        if (label && hook)  spdlog::info("{} hook succeeded.", label);
        if (label && !hook) spdlog::warn("{} hook failed.", label);
        if (!hook) return false;

        m_midHooks[addr] = std::move(*hook);
        return true;
    }

    void ClearHooks()
    {
        m_midHooks.clear();
        m_hooks.clear();
        std::lock_guard lock(m_virtualInlineMutex);
        m_virtualInlineHooks.clear();
        m_virtualInlineTargets.clear();
        m_hasVirtualInlineHooks = false;
    }

    template<typename Object>
    bool VirtualTableHook(Object && object, const char *label = nullptr)
    {
        auto && hook = safetyhook::VmtHook::create(object);

        if (label && hook)  spdlog::info("{} hook succeeded.", label);
        if (label && !hook) spdlog::warn("{} hook failed.", label);
        if (!hook) return false;

        m_vmtHooks[object] = std::move(*hook);
        return true;
    }

    template<typename Object, typename Method, typename Function>
    bool VirtualHook(Object && object, Method && method, Function && function, const char *label = nullptr)
    {
        if (m_vmtHooks.count(object) == 0) {
            if (label) spdlog::warn("{} hook failed.", label);
            return false;
        }

        const auto index = VirtualMethodIndex(method, label);
        if (!index) return false;
        auto && hook = safetyhook::create_vm(m_vmtHooks[object], *index, function);

        if (label) spdlog::info("{} (# {}) hook succeeded.", label, *index);

        m_vmHooks[function] = std::move(hook);
        return true;
    }

    template<unsigned Variant, auto Function, typename Object, typename Method>
    bool VirtualInlineHook(Object *object, Method method, const char *label = nullptr, bool logSuccess = true)
    {
        using Adapter = M2VirtualInlineAdapter<Variant, Function>;
        Adapter::Owner = this;
        return VirtualInlineHook(object, method, Adapter::Call, label, logSuccess);
    }

    template<typename Object, typename Method, typename Function>
    bool VirtualInlineHook(Object *object, Method method, Function function, const char *label = nullptr, bool logSuccess = true)
    {
        const auto index = VirtualMethodIndex(method, label);
        if (!index) return false;
        void *target = (*reinterpret_cast<void ***>(object))[*index];
        std::lock_guard lock(m_virtualInlineMutex);
        if (const auto found = m_virtualInlineTargets.find(target); found != m_virtualInlineTargets.end())
        {
            if (found->second != *index)
            {
                if (label) spdlog::warn("{} hook failed: shared implementation has incompatible virtual slots.", label);
                return false;
            }
            if (label && logSuccess) spdlog::info("{} (# {}) hook succeeded (shared implementation).", label, *index);
            return true;
        }
        if (m_virtualInlineHooks.contains(function))
        {
            if (label) spdlog::warn("{} hook failed: callback already registered.", label);
            return false;
        }
        auto created = safetyhook::InlineHook::create(target, function, safetyhook::InlineHook::StartDisabled);
        if (!created)
        {
            if (label) spdlog::warn("{} hook failed: could not create hook.", label);
            return false;
        }
        auto hook = std::make_shared<safetyhook::InlineHook>(std::move(*created));
        m_virtualInlineHooks.emplace(function, hook);
        m_hasVirtualInlineHooks = true;
        const auto enabled = hook->enable();
        if (!enabled)
        {
            m_virtualInlineHooks.erase(function);
            m_hasVirtualInlineHooks = !m_virtualInlineHooks.empty();
            if (label) spdlog::warn("{} hook failed: could not enable hook.", label);
            return false;
        }
        m_virtualInlineTargets.emplace(target, *index);
        if (label && logSuccess) spdlog::info("{} (# {}) hook succeeded.", label, *index);
        return true;
    }
private:
    template<typename Method>
    static std::optional<unsigned> VirtualMethodIndex(Method method, const char *label)
    {
        ZydisDecoder decoder {};
        ZyanStatus status;

#ifdef _WIN64
        status = ZydisDecoderInit(&decoder, ZYDIS_MACHINE_MODE_LONG_64, ZYDIS_STACK_WIDTH_64);
#else
        status = ZydisDecoderInit(&decoder, ZYDIS_MACHINE_MODE_LEGACY_32, ZYDIS_STACK_WIDTH_32);
#endif
        if (!ZYAN_SUCCESS(status)) {
            if (label) spdlog::warn("{} hook failed.", label);
            return std::nullopt;
        }

        unsigned char *thunk = reinterpret_cast<unsigned char *&>(method);
        ZydisDecodedInstruction instruction = {};
        while (instruction.mnemonic != ZYDIS_MNEMONIC_JMP) {
            if (!ZYAN_SUCCESS(
                ZydisDecoderDecodeInstruction(
                    &decoder, nullptr,
                    thunk, 15,
                    &instruction)
            )) {
                if (label) spdlog::warn("{} hook failed.", label);
                return std::nullopt;
            }
            thunk += instruction.length;
        }

        return static_cast<unsigned>(instruction.raw.disp.value / static_cast<int64_t>(sizeof(uintptr_t)));
    }

public:
    template<typename Object, typename Function>
    bool VirtualHook(Object && object, unsigned index, Function && function, const char *label = nullptr)
    {
        if (m_vmtHooks.count(object) == 0) {
            if (label) spdlog::warn("{} hook failed.", label);
            return false;
        }
        auto && hook = safetyhook::create_vm(m_vmtHooks[object], index, function);

        if (label) spdlog::info("{} hook succeeded.", label);

        m_vmHooks[function] = std::move(hook);
        return true;
    }

    template<typename Return, typename Function, typename ... Args>
    Return VirtualInvoke(Function && function, Args ... args)
    {
        if (m_hasVirtualInlineHooks)
        {
            std::shared_ptr<safetyhook::InlineHook> inlineHook;
            {
                std::lock_guard lock(m_virtualInlineMutex);
                void *key = function;
                for (auto *call = m_virtualInlineCall; call; call = call->Previous)
                    if (call->Owner == this && call->Function == key)
                    {
                        key = call->Key;
                        break;
                    }
                if (const auto found = m_virtualInlineHooks.find(key); found != m_virtualInlineHooks.end())
                    inlineHook = found->second;
            }
            if (inlineHook) {
                if constexpr (CallingConvention_v<Function> == CallingConvention::Fastcall)
                    return inlineHook->fastcall<Return>(std::forward<Args>(args) ...);
                else if constexpr (CallingConvention_v<Function> == CallingConvention::Stdcall)
                    return inlineHook->stdcall<Return>(std::forward<Args>(args) ...);
                else if constexpr (CallingConvention_v<Function> == CallingConvention::Cdecl)
                    return inlineHook->ccall<Return>(std::forward<Args>(args) ...);
                else
                    return inlineHook->call<Return>(std::forward<Args>(args) ...);
            }
        }
        auto & hook = m_vmHooks[function];
        if constexpr (CallingConvention_v<Function> == CallingConvention::Fastcall) {
            return hook.fastcall<Return>(std::forward<Args>(args) ...);
        }
        else if constexpr (CallingConvention_v<Function> == CallingConvention::Stdcall) {
            return hook.stdcall<Return>(std::forward<Args>(args) ...);
        }
        else if constexpr (CallingConvention_v<Function> == CallingConvention::Cdecl) {
            return hook.ccall<Return>(std::forward<Args>(args) ...);
        }
        return hook.call<Return>(std::forward<Args>(args) ...);
    }

    template<typename Function>
    void VirtualClear(Function && function)
    {
        m_vmHooks.erase(function);
    }

    template<typename Return, typename Function, typename ... Args>
    Return Invoke(Function && function, Args ... args)
    {
        auto & hook = m_hooks[function];
        if constexpr (CallingConvention_v<Function> == CallingConvention::Fastcall) {
            return hook.fastcall<Return>(std::forward<Args>(args) ...);
        }
        else if constexpr (CallingConvention_v<Function> == CallingConvention::Stdcall) {
            return hook.stdcall<Return>(std::forward<Args>(args) ...);
        }
        else if constexpr (CallingConvention_v<Function> == CallingConvention::Cdecl) {
            return hook.ccall<Return>(std::forward<Args>(args) ...);
        }
        return hook.call<Return>(std::forward<Args>(args) ...);
    }

    // The callback of a thiscall target is declared __fastcall(this, edx, ...),
    // so its own convention cannot name the one the original expects.
    template<typename Return, typename Function, typename ... Args>
    Return InvokeThis(Function && function, Args ... args)
    {
        return m_hooks[function].thiscall<Return>(std::forward<Args>(args) ...);
    }

    // For originals whose register convention only hand-written assembly can express.
    template<typename Function>
    uintptr_t Trampoline(Function && function)
    {
        return m_hooks[function].trampoline().address();
    }

    uintptr_t Scan(const char *signature, std::ptrdiff_t offset, const char *label = nullptr) const
    {
        uint8_t *result = PatternScan(m_module, signature);
        if (!result) {
            if (label) spdlog::warn("{} pattern scan failed.", label);
            return 0;
        }

        result += offset;
        if (label) spdlog::info("{} is {}.", label, fmt::ptr(result));
        return (uintptr_t) result;
    }

    uintptr_t Scan(void *data, size_t size, std::ptrdiff_t offset, const char *label = nullptr) const
    {
        auto signature = BufferToPattern(data, size);
        return Scan(signature.c_str(), offset, label);
    }

    size_t ModuleSize() const
    {
        if (!m_module) return 0;
        const auto *base = reinterpret_cast<const unsigned char *>(m_module);
        const auto *dos = reinterpret_cast<const IMAGE_DOS_HEADER *>(base);
        const auto *nt = reinterpret_cast<const IMAGE_NT_HEADERS *>(base + dos->e_lfanew);
        return nt->OptionalHeader.SizeOfImage;
    }

    bool Contains(uintptr_t address, size_t size) const
    {
        const auto base = reinterpret_cast<uintptr_t>(m_module);
        const auto length = ModuleSize();
        return address >= base && address - base <= length && size <= length - (address - base);
    }

    uintptr_t Find(const char *signature, std::ptrdiff_t offset, const char *label = nullptr) const
    {
        return FindBuffer(signature, offset, m_module, ModuleSize(), label);
    }

    uintptr_t FindBuffer(const char *signature, std::ptrdiff_t offset, void *buffer, size_t length, const char *label = nullptr) const
    {
        auto *match = PatternScanBuffer(buffer, length, signature, true);
        if (!match) {
            if (label) spdlog::warn("{} pattern scan failed: pattern missing or ambiguous.", label);
            return 0;
        }
        const auto position = static_cast<size_t>(match - static_cast<unsigned char *>(buffer));
        if ((offset < 0 && static_cast<size_t>(-(offset + 1)) + 1 > position)
            || (offset >= 0 && static_cast<size_t>(offset) >= length - position)) {
            if (label) spdlog::warn("{} pattern scan failed: offset outside scan range.", label);
            return 0;
        }
        const auto address = reinterpret_cast<uintptr_t>(match) + offset;
        if (label) spdlog::info("{} is {}.", label, fmt::ptr(reinterpret_cast<void *>(address)));
        return address;
    }

    template <typename ... Types>
    std::tuple<Types ...> Unpack(void *data, std::array<std::ptrdiff_t, sizeof...(Types)> offsets, const char *label = nullptr) const
    {
        std::tuple<Types ...> values;
        UnpackValue<offsets.size(), Types ...>::impl(values, offsets, data, label);
        return values;
    }

    template <typename ... Types>
    std::tuple<Types ...> Unpack(const char *signature, std::ptrdiff_t offset, std::array<std::ptrdiff_t, sizeof...(Types)> offsets, const char *label = nullptr) const
    {
        void *addr = reinterpret_cast<void *>(Scan(signature, offset, label));
        return Unpack<Types ...>(addr, offsets, label);
    }

    uintptr_t ScanBuffer(const char *signature, std::ptrdiff_t offset, void* buffer, size_t length, const char *label = nullptr) const
    {
        uint8_t *result = PatternScanBuffer(buffer, length, signature);
        if (!result) {
            if (label) spdlog::warn("{} pattern scan failed.", label);
            return 0;
        }

        result += offset;
        if (label) spdlog::info("{} is {}.", label, fmt::ptr(result));
        return (uintptr_t) result;
    }

    uintptr_t ScanBuffer(void *data, size_t size, std::ptrdiff_t offset, void* buffer, size_t length, const char *label = nullptr) const
    {
        auto signature = BufferToPattern(data, size);
        return ScanBuffer(signature.c_str(), offset, buffer, length, label);
    }

    bool Patch(const char *signature, std::ptrdiff_t offset, const char *data, const char *label = nullptr) const
    {
        void *addr = reinterpret_cast<void *>(Scan(signature, offset, label));
        if (!addr) return false;

        Patch(addr, data, label);
        return true;
    }

    void Patch(void *addr, const char *data, const char *label = nullptr) const
    {
        auto patch = PatternToBuffer(data);
        Patch(addr, patch.data(), patch.size(), label);
    }

    void Patch(void *addr, void *data, size_t size, const char *label = nullptr) const
    {
        PatchBytes((uintptr_t) addr, reinterpret_cast<const char *>(data), size);
        if (label) spdlog::info("{} patched.", label);
    }

    std::string BufferToPattern(void *data, size_t size) const
    {
        std::ostringstream stream;
        stream << std::setfill('0') << std::hex;
        for (size_t i = 0; i < size; i++) {
            stream << " " << std::setw(2) << static_cast<int>((reinterpret_cast<unsigned char *>(data))[i]);
        }
        std::string pattern = stream.str();
        pattern.erase(pattern.begin());
        return pattern;
    }

    std::vector<char> PatternToBuffer(const char *pattern) const
    {
        auto buffer = PatternToByte(pattern);
        std::vector<char> data;
        for (auto i : buffer) data.push_back(i);
        return data;
    }

    void *ModuleAddress() const
    {
        return m_module;
    }

    uint32_t ModuleTimestamp() const
    {
        return ModuleTimestamp(m_module);
    }

    std::string ModuleVersion() const
    {
        return ModuleVersion(m_module);
    }

    std::filesystem::path ModuleLocation() const
    {
        char path[MAX_PATH] = { 0 };
        GetModuleFileName(m_module, path, MAX_PATH);
        return path;
    }

    std::string ModulePath() const
    {
        return ModuleLocation().string();
    }

    std::string ModuleName() const
    {
        return ModuleLocation().filename().string();
    }

    std::string ModuleIdentifier() const
    {
        auto path = ModuleLocation().parent_path().filename() / ModuleName();
        return path.string();
    }

    void *ModuleResource(unsigned int id, const char *type, size_t *size = nullptr) const
    {
        HRSRC resource = FindResource(m_module, MAKEINTRESOURCE(id), type);
        if (!resource) return nullptr;

        HGLOBAL global = LoadResource(m_module, resource);
        if (!global) return nullptr;

        void *p = LockResource(global);
        if (!p) return nullptr;

        if (size) *size = SizeofResource(m_module, resource);
        return p;
    }

    static std::string EnvironmentVariable(const std::string &name)
    {
        static std::map<std::string, std::string> variables;
        if (variables.size() == 0)
        {
            auto envFree = [](char *p) { FreeEnvironmentStrings(p); };
            auto envBlock = std::unique_ptr<char, decltype(envFree)>{
                GetEnvironmentStrings(), envFree
            };

            for (char *i = envBlock.get(); *i != 0; ++i)
            {
                std::string key, value;
                for (; *i != '='; ++i) key += *i;
                ++i;
                for (; *i != 0; ++i) value += *i;
                variables[key] = value;
            }
        }

        return variables[name];
    }

    static std::string_view ReadUntilTabOrCRLF(uintptr_t address)
    {
        const char* ptr = reinterpret_cast<const char*>(address);
        const char* start = ptr;

        while (true)
        {
            unsigned char b = *ptr;
            if (b == 0x09) break;                      // tab
            if (b == 0x0D && *(ptr + 1) == 0x0A) break; // CRLF
            ++ptr;
        }

        return std::string_view(start, ptr - start);
    }


    static void DumpBytes(uintptr_t address, size_t length)
    {
        if (address == 0 || length == 0)
        {
            spdlog::error("Invalid address or length.");
            return;
        }

        unsigned char* base = reinterpret_cast<unsigned char*>(address);

        spdlog::info("Dumping {} bytes from process memory at address 0x{:X}:",
                     length, address);

        std::string line;
        for (size_t i = 0; i < length; ++i)
        {
            if (i % 16 == 0)
            {
                if (!line.empty())
                {
                    spdlog::info("{}", line);
                    line.clear();
                }
                line = fmt::format("0x{:08X}  ",
                                   static_cast<unsigned int>(address + i));
            }
            line += fmt::format("{:02X} ", base[i]);
        }
        if (!line.empty())
        {
            spdlog::info("{}", line);
        }
    }


private:
    template<size_t N, typename ... Types>
    struct UnpackValue
    {
        static void impl(std::tuple<Types ...> & values, const std::array<std::ptrdiff_t, sizeof...(Types)> & offsets, void *data, const char *label = nullptr)
        {
            auto *buffer = reinterpret_cast<uint8_t *>(data);

            // ???
            std::get<N - 1>(values) = {};
            std::remove_reference_t<decltype(std::get<N - 1>(values))> value = {};
            std::memcpy(&value, &buffer[offsets[N - 1]], sizeof(value));
            std::get<N - 1>(values) = value;

            if (label) {
                spdlog::info("{}[{}] = {}.", label, N - 1, fmt::ptr(value));
            }

            return UnpackValue<N - 1, Types ...>::impl(values, offsets, data, label);
        }
    };

    template<typename ... Types>
    struct UnpackValue<0, Types ...>
    {
        static void impl(std::tuple<Types ...> & values, const std::array<std::ptrdiff_t, sizeof...(Types)> & offsets, void *data, const char *label = nullptr)
        {}
    };

    template<typename T>
    static void Write(uintptr_t address, T value)
    {
        DWORD oldProtect;
        VirtualProtect(reinterpret_cast<LPVOID>(address), sizeof(T), PAGE_EXECUTE_WRITECOPY, &oldProtect);
        *(reinterpret_cast<T*>(address)) = value;
        VirtualProtect(reinterpret_cast<LPVOID>(address), sizeof(T), oldProtect, &oldProtect);
    }

    static void PatchBytes(uintptr_t address, const char* pattern, unsigned int numBytes)
    {
        DWORD oldProtect;
        VirtualProtect(reinterpret_cast<LPVOID>(address), numBytes, PAGE_EXECUTE_READWRITE, &oldProtect);
        memcpy(reinterpret_cast<LPVOID>(address), pattern, numBytes);
        VirtualProtect(reinterpret_cast<LPVOID>(address), numBytes, oldProtect, &oldProtect);
    }

    static uint32_t ModuleTimestamp(HMODULE module)
    {
        auto dosHeader = reinterpret_cast<PIMAGE_DOS_HEADER>(module);
        auto ntHeaders = reinterpret_cast<PIMAGE_NT_HEADERS>(
            reinterpret_cast<unsigned char *>(module) + dosHeader->e_lfanew
        );
        return ntHeaders->FileHeader.TimeDateStamp;
    }

    static std::string ModuleVersion(HMODULE module)
    {
        uint32_t timestamp = ModuleTimestamp(module);
        // Convert the timestamp to a human-readable date format (YYYY-MM-DD)
        std::time_t time = static_cast<std::time_t>(timestamp);
        std::tm* tm = std::gmtime(&time); // Convert to UTC time
        std::ostringstream oss;
        oss << std::put_time(tm, "%Y-%m-%d");
        return oss.str();
    }

    static std::vector<int> PatternToByte(const char *pattern)
    {
        auto bytes = std::vector<int>{};
        auto start = const_cast<char *>(pattern);
        auto end = const_cast<char *>(pattern) + strlen(pattern);

        for (auto current = start; current < end; ++current) {
            if (*current == '?') {
                ++current;
                if (*current == '?')
                    ++current;
                bytes.push_back(-1);
            }
            else {
                bytes.push_back(strtoul(current, &current, 16));
            }
        }
        return bytes;
    };

    // CSGOSimple's pattern scan
    // https://github.com/OneshotGH/CSGOSimple-master/blob/master/CSGOSimple/helpers/utils.cpp
    static unsigned char *PatternScanBuffer(void *buffer, size_t size, const char *signature, bool unique = false)
    {
        auto patternBytes = PatternToByte(signature);
        auto scanBytes = reinterpret_cast<unsigned char *>(buffer);

        auto s = patternBytes.size();
        auto d = patternBytes.data();

        if (!buffer || s == 0 || s > size) return nullptr;
        unsigned char *result = nullptr;
        for (size_t i = 0; i <= size - s; ++i) {
            bool found = true;
            for (unsigned j = 0; j < s; ++j) {
                if (scanBytes[i + j] != d[j] && d[j] != -1) {
                    found = false;
                    break;
                }
            }
            if (found) {
                if (!unique) return &scanBytes[i];
                if (result) return nullptr;
                result = &scanBytes[i];
            }
        }
        return result;
    }

    static unsigned char *PatternScan(void *module, const char *signature)
    {
        auto dosHeader = reinterpret_cast<PIMAGE_DOS_HEADER>(module);
        auto ntHeaders = reinterpret_cast<PIMAGE_NT_HEADERS>(
            reinterpret_cast<unsigned char *>(module) + dosHeader->e_lfanew
        );
        auto sizeOfImage = ntHeaders->OptionalHeader.SizeOfImage;
        return PatternScanBuffer(module, sizeOfImage, signature);
    }

    HMODULE m_module;
    std::map<void *, safetyhook::InlineHook> m_hooks;
    std::map<void *, safetyhook::MidHook>    m_midHooks;
    template<unsigned Variant, auto Function, typename Args> friend struct M2VirtualInlineAdapter;
    struct VirtualInlineCall
    {
        M2Hook *Owner;
        void *Function;
        void *Key;
        const void *Object;
        VirtualInlineCall *Previous;
    };
    inline static thread_local VirtualInlineCall *m_virtualInlineCall = nullptr;
    std::atomic<bool> m_hasVirtualInlineHooks = false;
    std::mutex m_virtualInlineMutex;
    std::map<void *, std::shared_ptr<safetyhook::InlineHook>> m_virtualInlineHooks;
    std::map<void *, unsigned> m_virtualInlineTargets;
    union {
        struct {
            std::map<void *, safetyhook::VmtHook> m_vmtHooks;
            std::map<void *, safetyhook::VmHook>  m_vmHooks;
        };
    };
};

template<unsigned Variant, auto Function, typename... Args>
struct M2VirtualInlineAdapter<Variant, Function, std::tuple<Args...>>
{
    using Traits = FunctionTraits<decltype(Function)>;
    using Return = typename Traits::ReturnType;
    static_assert(!Traits::IsVariadic, "Virtual-inline adapters require fixed-argument callbacks.");
    inline static M2Hook *Owner = nullptr;

private:
    static Return Invoke(Args... args)
    {
        const void *object = std::get<0>(std::forward_as_tuple(args...));
        auto *previous = M2Hook::m_virtualInlineCall;
        // Dispatch wrappers can forward to another intercepted implementation of the same method.
        for (auto *call = previous; call; call = call->Previous)
            if (call->Owner == Owner && call->Function == reinterpret_cast<void *>(Function) && call->Object == object)
                return Owner->VirtualInvoke<Return>(Call, args...);
        M2Hook::VirtualInlineCall call { Owner, reinterpret_cast<void *>(Function),
            reinterpret_cast<void *>(Call), object, previous };
        struct Scope
        {
            M2Hook::VirtualInlineCall *Previous;
            ~Scope() { M2Hook::m_virtualInlineCall = Previous; }
        } scope { previous };
        M2Hook::m_virtualInlineCall = &call;
        return Function(args...);
    }

    static Return __cdecl CallCdecl(Args... args) noexcept(Traits::IsNoexcept)
    {
        return Invoke(args...);
    }

    static Return __stdcall CallStdcall(Args... args) noexcept(Traits::IsNoexcept)
    {
        return Invoke(args...);
    }

    static Return __fastcall CallFastcall(Args... args) noexcept(Traits::IsNoexcept)
    {
        return Invoke(args...);
    }

public:
    static constexpr auto Call = [] {
        if constexpr (Traits::CallingConvention == CallingConvention::Fastcall)
            return CallFastcall;
        else if constexpr (Traits::CallingConvention == CallingConvention::Stdcall)
            return CallStdcall;
        else {
            static_assert(Traits::CallingConvention == CallingConvention::Cdecl,
                "Virtual-inline adapters support cdecl, stdcall and fastcall callbacks.");
            return CallCdecl;
        }
    }();
};
