#include "mgs1_supersampling.h"
#include "mgs1_supersampling_shader.h"
#include "m2fix.h"
#include "dx11.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <cstring>
#include <mutex>
#include <vector>
#include <wrl/client.h>

using Microsoft::WRL::ComPtr;

namespace
{
    using MGS1SupersamplingShader::Variant;

    struct Replacement
    {
        std::atomic<ID3D11PixelShader *> Game = nullptr;
        std::atomic<ID3D11PixelShader *> Shader = nullptr;
    };

    // Shaders live for the process; held references keep these pointers valid.
    std::array<Replacement, 8> Replacements;
    std::mutex Creation;
    std::array<ComPtr<ID3DBlob>, 2> Codes;
    std::vector<uint64_t> Reported;

    // The game's shader for the draw in flight, restored once every callback has seen the draw.
    struct Bound
    {
        ID3D11DeviceContext *Context = nullptr;
        ComPtr<ID3D11PixelShader> Shader;
    };
    thread_local Bound Swapped;

    ID3DBlob *Compile(Variant variant)
    {
        auto & code = Codes[static_cast<size_t>(variant)];
        if (code || !DX11::D3DCompile) {
            return code.Get();
        }
        const D3D_SHADER_MACRO macros[] = {
            { "MODULATED", variant == Variant::Modulated ? "1" : "0" },
            { nullptr, nullptr },
        };
        ComPtr<ID3DBlob> errors;
        const auto result = DX11::D3DCompile(MGS1SupersamplingShader::PixelSource,
            std::strlen(MGS1SupersamplingShader::PixelSource), "MGS1Supersampling", macros, nullptr, "main", "ps_4_0",
            D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &errors);
        if (FAILED(result)) {
            spdlog::error("[MGS 1] [Supersampling] Unavailable: shader failed to compile: {}",
                errors ? static_cast<const char *>(errors->GetBufferPointer()) : "unknown");
            code.Reset();
        }
        return code.Get();
    }

    void PixelShaderCreated(
        ID3D11Device *device, const void *bytecode, SIZE_T size, ID3D11ClassLinkage *linkage, ID3D11PixelShader *shader)
    {
        const auto variant = MGS1SupersamplingShader::Recognise(bytecode, size);
        if (!variant || linkage) {
            return;
        }
        std::scoped_lock lock(Creation);
        auto *code = Compile(*variant);
        if (!code) {
            return;
        }
        ComPtr<ID3D11PixelShader> replacement;
        if (FAILED(device->CreatePixelShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr, &replacement))) {
            spdlog::error("[MGS 1] [Supersampling] Unavailable: shader could not be created.");
            return;
        }
        for (auto & entry : Replacements) {
            if (!entry.Game.load(std::memory_order_relaxed)) {
                shader->AddRef();
                entry.Shader.store(replacement.Detach(), std::memory_order_relaxed);
                entry.Game.store(shader, std::memory_order_release);
                spdlog::info("[MGS 1] [Supersampling] Presentation shader found ({}).",
                    *variant == Variant::Modulated ? "modulated" : "plain");
                return;
            }
        }
    }

    ID3D11PixelShader *Find(ID3D11PixelShader *shader)
    {
        for (const auto & entry : Replacements) {
            const auto *game = entry.Game.load(std::memory_order_acquire);
            if (!game) {
                break;
            }
            if (game == shader) {
                return entry.Shader.load(std::memory_order_relaxed);
            }
        }
        return nullptr;
    }

    // Only single-sampled, single-mip render targets are rescaled; anything else keeps the game's shader.
    bool Supported(ID3D11ShaderResourceView *view, D3D11_TEXTURE2D_DESC & desc)
    {
        D3D11_SHADER_RESOURCE_VIEW_DESC viewDesc{};
        view->GetDesc(&viewDesc);
        if (viewDesc.ViewDimension != D3D11_SRV_DIMENSION_TEXTURE2D) {
            return false;
        }
        ComPtr<ID3D11Resource> resource;
        view->GetResource(&resource);
        ComPtr<ID3D11Texture2D> texture;
        if (!resource || FAILED(resource.As(&texture))) {
            return false;
        }
        texture->GetDesc(&desc);
        return (desc.BindFlags & D3D11_BIND_RENDER_TARGET) && desc.MipLevels == 1 && desc.SampleDesc.Count == 1;
    }

    // Logs each distinct source/destination size once, so a player log shows what is being smoothed.
    void Report(ID3D11DeviceContext *context, const D3D11_TEXTURE2D_DESC & desc)
    {
        D3D11_VIEWPORT viewport{};
        unsigned count = 1;
        context->RSGetViewports(&count, &viewport);
        if (!count) {
            return;
        }
        const auto width = static_cast<unsigned>(viewport.Width), height = static_cast<unsigned>(viewport.Height);
        const uint64_t key = uint64_t(desc.Width) << 48 | uint64_t(desc.Height) << 32 | width << 16 | height;
        std::scoped_lock lock(Creation);
        if (Reported.size() >= 8 || std::find(Reported.begin(), Reported.end(), key) != Reported.end()) {
            return;
        }
        Reported.push_back(key);
        spdlog::info("[MGS 1] [Supersampling] Drawing a {}x{} picture into {}x{}{}.", desc.Width, desc.Height, width,
            height, desc.Width > width || desc.Height > height ? " (smoothed where it is reduced)" : "");
    }

    // Binds the replacement without issuing the draw, so later callbacks (the HUD's scene
    // resolve and presentation swap) still see the game's draw and their own draws are filtered too.
    bool Bind(ID3D11DeviceContext *context)
    {
        if (Swapped.Context) {
            return false;
        }
        ComPtr<ID3D11PixelShader> shader;
        context->PSGetShader(&shader, nullptr, nullptr);
        auto *replacement = shader ? Find(shader.Get()) : nullptr;
        if (!replacement) {
            return false;
        }
        ComPtr<ID3D11ShaderResourceView> view;
        context->PSGetShaderResources(0, 1, &view);
        D3D11_TEXTURE2D_DESC desc{};
        if (!view || !Supported(view.Get(), desc)) {
            return false;
        }
        Report(context, desc);
        context->PSSetShader(replacement, nullptr, 0);
        Swapped = { context, std::move(shader) };
        return false;
    }

    void Restore(ID3D11DeviceContext *context)
    {
        if (Swapped.Context != context) {
            return;
        }
        context->PSSetShader(Swapped.Shader.Get(), nullptr, 0);
        Swapped = {};
    }
}

void MGS1Supersampling::Load()
{
    if (M2Fix::Game() != M2FixGame::MGS1 || !M2Config::bInternalSupersampling) {
        return;
    }
    const bool registered = DX11::RegisterCallbacks({
        .Draw = [](ID3D11DeviceContext *context, unsigned, unsigned) { return Bind(context); },
        .DrawIndexed = [](ID3D11DeviceContext *context, unsigned, unsigned, int) { return Bind(context); },
        .Drawn = Restore,
        .PixelShaderCreated = PixelShaderCreated,
    });
    if (registered) {
        DX11::LoadInstance();
        spdlog::info("[MGS 1] [Supersampling] Enabled.");
    } else {
        spdlog::error("[MGS 1] [Supersampling] Unavailable: the renderer had already started.");
    }
}
