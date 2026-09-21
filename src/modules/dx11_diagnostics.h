#pragma once

#include <d3d11.h>
#include <d3d11sdklayers.h>
#include <wrl/client.h>
#include <spdlog/spdlog.h>
#include <atomic>
#include <cstddef>
#include <mutex>
#include <iterator>
#include <unordered_set>
#include <vector>

namespace DX11Diagnostics
{
    class Reporter
    {
        std::mutex Mutex;
        std::unordered_set<unsigned> ReportedMessages;
        std::atomic<ULONGLONG> NextPoll = 0;
        bool RemovalReported = false;
        bool QueueFailureReported = false;
        bool OverflowReported = false;

    public:
        void Configure(ID3D11Device *device)
        {
            spdlog::debug("[D3D11] [Diagnostics] Device {}: debug layer {}, flags 0x{:X}.",
                fmt::ptr(device), (device->GetCreationFlags() & D3D11_CREATE_DEVICE_DEBUG) != 0,
                device->GetCreationFlags());
            if (!(device->GetCreationFlags() & D3D11_CREATE_DEVICE_DEBUG)) return;
            Microsoft::WRL::ComPtr<ID3D11InfoQueue> queue;
            HRESULT result = device->QueryInterface(IID_PPV_ARGS(&queue));
            if (FAILED(result))
            {
                spdlog::warn("[D3D11] [Diagnostics] Debug message queue unavailable (HRESULT 0x{:08X}).", static_cast<unsigned>(result));
                return;
            }
            D3D11_MESSAGE_SEVERITY severities[] = {
                D3D11_MESSAGE_SEVERITY_CORRUPTION, D3D11_MESSAGE_SEVERITY_ERROR, D3D11_MESSAGE_SEVERITY_WARNING
            };
            D3D11_INFO_QUEUE_FILTER filter {};
            filter.AllowList.NumSeverities = static_cast<UINT>(std::size(severities));
            filter.AllowList.pSeverityList = severities;
            result = queue->AddStorageFilterEntries(&filter);
            if (FAILED(result))
                spdlog::warn("[D3D11] [Diagnostics] Could not filter debug messages (HRESULT 0x{:08X}).", static_cast<unsigned>(result));
            result = queue->SetMessageCountLimit(512);
            if (FAILED(result))
                spdlog::warn("[D3D11] [Diagnostics] Could not limit debug messages (HRESULT 0x{:08X}).", static_cast<unsigned>(result));
        }

        void Poll(ID3D11DeviceContext *context)
        {
            const auto now = GetTickCount64();
            auto next = NextPoll.load();
            if (now < next || !NextPoll.compare_exchange_strong(next, now + 250)) return;
            Microsoft::WRL::ComPtr<ID3D11Device> device;
            context->GetDevice(&device);
            Drain(device.Get());
        }

        void Drain(ID3D11Device *device, bool force = false)
        {
            std::lock_guard lock(Mutex);
            bool logged = false;
            const HRESULT reason = device->GetDeviceRemovedReason();
            if (FAILED(reason) && !RemovalReported)
            {
                RemovalReported = true;
                spdlog::error("[D3D11] [Diagnostics] Graphics device lost (HRESULT 0x{:08X}, device {}).",
                    static_cast<unsigned>(reason), fmt::ptr(device));
                logged = true;
            }
            if (device->GetCreationFlags() & D3D11_CREATE_DEVICE_DEBUG)
            {
                Microsoft::WRL::ComPtr<ID3D11InfoQueue> queue;
                HRESULT result = device->QueryInterface(IID_PPV_ARGS(&queue));
                if (SUCCEEDED(result))
                {
                    const auto count = queue->GetNumStoredMessagesAllowedByRetrievalFilter();
                    for (UINT64 i = 0; i < count; ++i)
                    {
                        SIZE_T bytes = 0;
                        result = queue->GetMessage(i, nullptr, &bytes);
                        if (FAILED(result)) break;
                        std::vector<std::max_align_t> storage((bytes + sizeof(std::max_align_t) - 1) / sizeof(std::max_align_t));
                        auto *message = reinterpret_cast<D3D11_MESSAGE *>(storage.data());
                        result = queue->GetMessage(i, message, &bytes);
                        if (FAILED(result)) break;
                        if (message->Severity > D3D11_MESSAGE_SEVERITY_WARNING) continue;
                        const auto key = static_cast<unsigned>(message->ID) * 8 + static_cast<unsigned>(message->Severity);
                        if (!ReportedMessages.emplace(key).second) continue;
                        const auto level = message->Severity <= D3D11_MESSAGE_SEVERITY_ERROR
                            ? spdlog::level::err : spdlog::level::warn;
                        spdlog::log(level, "[D3D11] [Debug Layer] {} (ID {}, severity {}).",
                            message->pDescription, static_cast<unsigned>(message->ID), static_cast<unsigned>(message->Severity));
                        logged = true;
                    }
                    if (queue->GetNumMessagesDiscardedByMessageCountLimit() && !OverflowReported)
                    {
                        OverflowReported = true;
                        spdlog::warn("[D3D11] [Diagnostics] Too many debug messages; some were lost.");
                        logged = true;
                    }
                    queue->ClearStoredMessages();
                }
                if (FAILED(result) && !QueueFailureReported)
                {
                    QueueFailureReported = true;
                    spdlog::warn("[D3D11] [Diagnostics] Could not read debug messages (HRESULT 0x{:08X}).", static_cast<unsigned>(result));
                    logged = true;
                }
            }
            if (logged || force) spdlog::default_logger()->flush();
        }

        void TextureResult(ID3D11Device *device, const D3D11_TEXTURE2D_DESC *desc,
            HRESULT result, const void *caller)
        {
            const bool movieCandidate = desc && desc->Format == DXGI_FORMAT_B8G8R8X8_UNORM && desc->Width >= 640;
            if (!FAILED(result) && !movieCandidate) return;
            spdlog::log(FAILED(result) ? spdlog::level::err : spdlog::level::debug,
                "[D3D11] [Diagnostics] CreateTexture2D result 0x{:08X} (device {}, caller {}, descriptor {}, device removed reason 0x{:08X}).",
                static_cast<unsigned>(result), fmt::ptr(device), fmt::ptr(caller), fmt::ptr(desc),
                static_cast<unsigned>(device->GetDeviceRemovedReason()));
            if (desc)
                spdlog::log(FAILED(result) ? spdlog::level::err : spdlog::level::debug,
                    "[D3D11] [Diagnostics] Texture {}x{}, format {}, mips {}, array {}, samples {}/{}, usage {}, bind 0x{:X}, CPU 0x{:X}, misc 0x{:X}.",
                    desc->Width, desc->Height, static_cast<unsigned>(desc->Format), desc->MipLevels, desc->ArraySize,
                    desc->SampleDesc.Count, desc->SampleDesc.Quality, static_cast<unsigned>(desc->Usage),
                    desc->BindFlags, desc->CPUAccessFlags, desc->MiscFlags);
            Drain(device, true);
        }
    };
}
