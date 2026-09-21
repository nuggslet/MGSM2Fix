#pragma once

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <system_error>
#include <vector>
#include <windows.h>

namespace Ketchup::NativeFile
{
    class ReadLock
    {
    public:
        explicit ReadLock(const std::filesystem::path & path)
            : handle(CreateFileW(
                  path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr))
        {
            if (handle == INVALID_HANDLE_VALUE) {
                throw std::system_error(
                    static_cast<int>(GetLastError()), std::system_category(), "Lock native cache input");
            }
        }
        ~ReadLock() { CloseHandle(handle); }
        ReadLock(const ReadLock &) = delete;
        ReadLock & operator=(const ReadLock &) = delete;
        std::vector<unsigned char> Read(size_t limit) const
        {
            LARGE_INTEGER size {}, start {};
            if (!GetFileSizeEx(handle, &size) || size.QuadPart < 0 || static_cast<uint64_t>(size.QuadPart) > limit) {
                throw std::runtime_error("Invalid locked native cache input size");
            }
            if (!SetFilePointerEx(handle, start, nullptr, FILE_BEGIN)) {
                throw std::system_error(
                    static_cast<int>(GetLastError()), std::system_category(), "Seek native cache input");
            }
            std::vector<unsigned char> bytes(static_cast<size_t>(size.QuadPart));
            DWORD read = 0;
            if (!ReadFile(handle, bytes.data(), static_cast<DWORD>(bytes.size()), &read, nullptr)
                || read != bytes.size()) {
                throw std::runtime_error("Cannot read complete locked native cache input");
            }
            return bytes;
        }

    private:
        HANDLE handle;
    };

    inline std::string NativePath(const std::filesystem::path & path)
    {
        auto absolute = std::filesystem::absolute(path).wstring();
        // The native queue replaces backslash bytes, which can also occur inside DBCS characters.
        std::replace(absolute.begin(), absolute.end(), L'\\', L'/');
        const bool utf8 = GetACP() == CP_UTF8;
        BOOL substituted = FALSE;
        const auto flags = utf8 ? WC_ERR_INVALID_CHARS : WC_NO_BEST_FIT_CHARS;
        const auto count = WideCharToMultiByte(
            CP_ACP, flags, absolute.c_str(), -1, nullptr, 0, nullptr, utf8 ? nullptr : &substituted);
        if (count <= 0 || substituted) {
            throw std::runtime_error("Cache path is not representable by the native ANSI file API");
        }
        std::string result(static_cast<size_t>(count), '\0');
        if (!WideCharToMultiByte(
                CP_ACP, flags, absolute.c_str(), -1, result.data(), count, nullptr, utf8 ? nullptr : &substituted)
            || substituted) {
            throw std::runtime_error("Cannot encode cache path for the native ANSI file API");
        }
        result.pop_back();
        if (result.find('\\') != std::string::npos) {
            throw std::runtime_error(
                "Cache path contains an ANSI character corrupted by native separator normalization");
        }
        const auto native =
            CreateFileA(result.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
        if (native == INVALID_HANDLE_VALUE) {
            throw std::system_error(
                static_cast<int>(GetLastError()), std::system_category(), "Native loader cannot open cache input");
        }
        CloseHandle(native);
        return result;
    }
} // namespace Ketchup::NativeFile
