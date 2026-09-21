#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <Windows.h>
#include <filesystem>
#include <span>
#include <system_error>

namespace Ketchup
{
    template<class CleanupError>
    void WriteNewFile(
        const std::filesystem::path & path, std::span<const unsigned char> bytes, CleanupError cleanupError)
    {
        if (bytes.size() > MAXDWORD) {
            throw std::out_of_range("Output exceeds a single bounded write");
        }
        struct Pending
        {
            std::filesystem::path path;
            CleanupError & cleanupError;
            HANDLE handle = INVALID_HANDLE_VALUE;
            bool created = false;
            bool committed = false;
            ~Pending()
            {
                if (handle != INVALID_HANDLE_VALUE) {
                    CloseHandle(handle);
                }
                if (!committed && created && !DeleteFileW(path.c_str())) {
                    cleanupError(GetLastError());
                }
            }
        } pending { path.wstring() + L".pending", cleanupError };
        pending.handle =
            CreateFileW(pending.path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (pending.handle == INVALID_HANDLE_VALUE) {
            throw std::system_error(static_cast<int>(GetLastError()), std::system_category(), "Create pending output");
        }
        pending.created = true;
        DWORD written = 0;
        if (!WriteFile(pending.handle, bytes.data(), static_cast<DWORD>(bytes.size()), &written, nullptr)
            || written != bytes.size() || !FlushFileBuffers(pending.handle)) {
            throw std::runtime_error("Could not write complete output");
        }
        if (!CloseHandle(pending.handle)) {
            throw std::system_error(static_cast<int>(GetLastError()), std::system_category(), "Close output");
        }
        pending.handle = INVALID_HANDLE_VALUE;
        if (!MoveFileW(pending.path.c_str(), path.c_str())) {
            throw std::system_error(static_cast<int>(GetLastError()), std::system_category(), "Publish new output");
        }
        pending.committed = true;
    }
} // namespace Ketchup
