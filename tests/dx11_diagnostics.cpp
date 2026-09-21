#include "dx11_diagnostics.h"
#include <spdlog/sinks/ostream_sink.h>
#include <cassert>
#include <sstream>

int main()
{
    std::ostringstream output;
    auto sink = std::make_shared<spdlog::sinks::ostream_sink_mt>(output);
    spdlog::set_default_logger(std::make_shared<spdlog::logger>("test", sink));
    spdlog::set_level(spdlog::level::debug);
    Microsoft::WRL::ComPtr<ID3D11Device> device;
    HRESULT result = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr,
        D3D11_CREATE_DEVICE_DEBUG, nullptr, 0, D3D11_SDK_VERSION, &device, nullptr, nullptr);
    assert(SUCCEEDED(result));
    DX11Diagnostics::Reporter reporter;
    reporter.Configure(device.Get());
    Microsoft::WRL::ComPtr<ID3D11InfoQueue> queue;
    result = device.As(&queue);
    assert(SUCCEEDED(result));
    queue->ClearStoredMessages();
    queue->AddApplicationMessage(D3D11_MESSAGE_SEVERITY_INFO, "filtered-info");
    queue->AddApplicationMessage(D3D11_MESSAGE_SEVERITY_WARNING, "diagnostic-warning");
    queue->AddApplicationMessage(D3D11_MESSAGE_SEVERITY_WARNING, "duplicate-warning");
    queue->AddApplicationMessage(D3D11_MESSAGE_SEVERITY_ERROR, "diagnostic-error");
    reporter.Drain(device.Get(), true);
    assert(output.str().find("diagnostic-warning") != std::string::npos);
    assert(output.str().find("diagnostic-error") != std::string::npos);
    assert(output.str().find("duplicate-warning") == std::string::npos);
    assert(output.str().find("filtered-info") == std::string::npos);
    assert(queue->GetNumStoredMessages() == 0);

    D3D11_TEXTURE2D_DESC desc {};
    desc.Height = 704;
    desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
    desc.Format = DXGI_FORMAT_B8G8R8X8_UNORM;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
    result = device->CreateTexture2D(&desc, nullptr, &texture);
    assert(FAILED(result));
    reporter.TextureResult(device.Get(), &desc, result, nullptr);
    assert(output.str().find("CreateTexture2D result 0x80070057") != std::string::npos);
    assert(output.str().find("Texture 0x704") != std::string::npos);
    assert(output.str().find("Graphics device lost") == std::string::npos);

    desc.Width = 1280;
    result = device->CreateTexture2D(&desc, nullptr, &texture);
    assert(SUCCEEDED(result));
    reporter.TextureResult(device.Get(), &desc, result, nullptr);
    assert(output.str().find("Texture 1280x704") != std::string::npos);
    assert(device->GetDeviceRemovedReason() == S_OK);
    Microsoft::WRL::ComPtr<ID3D11Device> normalDevice;
    result = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr,
        0, nullptr, 0, D3D11_SDK_VERSION, &normalDevice, nullptr, nullptr);
    assert(SUCCEEDED(result));
    DX11Diagnostics::Reporter normalReporter;
    normalReporter.Configure(normalDevice.Get());
    normalReporter.Drain(normalDevice.Get(), true);
    assert(output.str().find("debug layer false") != std::string::npos);
    puts("D3D11 diagnostics WARP tests passed.");
}
