#include "m2hook.h"
#include <d3dcompiler.h>
#include <d3d11.h>
#include <d3d11shader.h>
#include <wrl/client.h>
#include <array>
#include <cmath>
#include <vector>
#include <iostream>
#include "psx_dither.h"
#include "mgs1_dither.h"
#include "mgs1in4_dither.h"
#include "mgs1_render_capture.h"

using Microsoft::WRL::ComPtr;

namespace
{
    uintptr_t CapturePolygon = 0;
    uintptr_t CaptureLine = 0;
}

uintptr_t MGS1RenderCapture::PolygonEntry() { return CapturePolygon; }
uintptr_t MGS1RenderCapture::LineEntry() { return CaptureLine; }

void Check(HRESULT result)
{
    if (FAILED(result)) throw std::runtime_error("D3D11 operation failed: " + std::to_string(result));
}

void CheckBindings(const void *original, size_t originalSize, ID3DBlob *replacement)
{
    ComPtr<ID3D11ShaderReflection> originalReflection, replacementReflection;
    Check(D3DReflect(original, originalSize, IID_PPV_ARGS(&originalReflection)));
    Check(D3DReflect(replacement->GetBufferPointer(), replacement->GetBufferSize(), IID_PPV_ARGS(&replacementReflection)));
    D3D11_SHADER_DESC description{};
    Check(originalReflection->GetDesc(&description));
    for (unsigned index = 0; index < description.BoundResources; ++index)
    {
        D3D11_SHADER_INPUT_BIND_DESC expected{}, actual{};
        Check(originalReflection->GetResourceBindingDesc(index, &expected));
        if (FAILED(replacementReflection->GetResourceBindingDescByName(expected.Name, &actual))
            || actual.Type != expected.Type || actual.BindPoint != expected.BindPoint || actual.BindCount != expected.BindCount)
        {
            for (auto *reflection : { originalReflection.Get(), replacementReflection.Get() })
            {
                D3D11_SHADER_DESC shader{};
                Check(reflection->GetDesc(&shader));
                std::cerr << (reflection == originalReflection.Get() ? "Original" : "Replacement") << " bindings:\n";
                for (unsigned binding = 0; binding < shader.BoundResources; ++binding)
                {
                    D3D11_SHADER_INPUT_BIND_DESC resource{};
                    Check(reflection->GetResourceBindingDesc(binding, &resource));
                    std::cerr << resource.Name << " type=" << resource.Type << " slot=" << resource.BindPoint << '\n';
                }
            }
            throw std::runtime_error(std::string("Shader reflection binding mismatch: ") + expected.Name);
        }
    }
    for (unsigned index = 0; index < description.ConstantBuffers; ++index)
    {
        auto *originalBuffer = originalReflection->GetConstantBufferByIndex(index);
        D3D11_SHADER_BUFFER_DESC expectedBuffer{}, actualBuffer{};
        Check(originalBuffer->GetDesc(&expectedBuffer));
        auto *replacementBuffer = replacementReflection->GetConstantBufferByName(expectedBuffer.Name);
        if (FAILED(replacementBuffer->GetDesc(&actualBuffer)) || actualBuffer.Size != expectedBuffer.Size
            || actualBuffer.Variables != expectedBuffer.Variables)
            throw std::runtime_error(std::string("Shader constant-buffer mismatch: ") + expectedBuffer.Name);
        for (unsigned variable = 0; variable < expectedBuffer.Variables; ++variable)
        {
            auto *originalVariable = originalBuffer->GetVariableByIndex(variable);
            D3D11_SHADER_VARIABLE_DESC expected{}, actual{};
            Check(originalVariable->GetDesc(&expected));
            auto *replacementVariable = replacementBuffer->GetVariableByName(expected.Name);
            if (FAILED(replacementVariable->GetDesc(&actual)) || actual.StartOffset != expected.StartOffset || actual.Size != expected.Size)
                throw std::runtime_error(std::string("Shader variable layout mismatch: ") + expected.Name);
            D3D11_SHADER_TYPE_DESC expectedType{}, actualType{};
            Check(originalVariable->GetType()->GetDesc(&expectedType));
            Check(replacementVariable->GetType()->GetDesc(&actualType));
            if (actualType.Class != expectedType.Class || actualType.Type != expectedType.Type
                || actualType.Rows != expectedType.Rows || actualType.Columns != expectedType.Columns
                || actualType.Elements != expectedType.Elements)
                throw std::runtime_error(std::string("Shader variable type mismatch: ") + expected.Name);
        }
    }
}

void RenderTests(ID3DBlob *vertexCode, ID3DBlob *pixelCode, float ditherScale)
{
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    Check(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0,
        D3D11_SDK_VERSION, &device, nullptr, &context));
    ComPtr<ID3D11VertexShader> vertexShader;
    ComPtr<ID3D11PixelShader> pixelShader;
    Check(device->CreateVertexShader(vertexCode->GetBufferPointer(), vertexCode->GetBufferSize(), nullptr, &vertexShader));
    Check(device->CreatePixelShader(pixelCode->GetBufferPointer(), pixelCode->GetBufferSize(), nullptr, &pixelShader));
    const D3D11_INPUT_ELEMENT_DESC elements[] = {
        { "COLOR", 0, DXGI_FORMAT_R8G8B8A8_UINT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "POSITION", 0, DXGI_FORMAT_R16G16_SINT, 0, 4, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "TEXCOORD", 0, DXGI_FORMAT_R16G16_UINT, 0, 8, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "TEXCOORD", 1, DXGI_FORMAT_R16G16_UINT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0 }
    };
    ComPtr<ID3D11InputLayout> layout;
    Check(device->CreateInputLayout(elements, 4, vertexCode->GetBufferPointer(), vertexCode->GetBufferSize(), &layout));
    context->IASetInputLayout(layout.Get());
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->VSSetShader(vertexShader.Get(), nullptr, 0);
    context->PSSetShader(pixelShader.Get(), nullptr, 0);
    D3D11_RASTERIZER_DESC rasterDesc{};
    rasterDesc.FillMode = D3D11_FILL_SOLID;
    rasterDesc.CullMode = D3D11_CULL_NONE;
    rasterDesc.DepthClipEnable = TRUE;
    ComPtr<ID3D11RasterizerState> raster;
    Check(device->CreateRasterizerState(&rasterDesc, &raster));
    context->RSSetState(raster.Get());
    std::vector<uint32_t> palette(1024 * 1024);
    palette[3 * 1024 + 16] = 0xFF808080;
    D3D11_TEXTURE2D_DESC paletteDesc{};
    paletteDesc.Width = paletteDesc.Height = 1024;
    paletteDesc.MipLevels = paletteDesc.ArraySize = paletteDesc.SampleDesc.Count = 1;
    paletteDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    paletteDesc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA textureData{ palette.data(), 1024 * 4, 0 };
    ComPtr<ID3D11Texture2D> paletteTexture, indexTexture;
    Check(device->CreateTexture2D(&paletteDesc, &textureData, &paletteTexture));
    paletteDesc.Width = paletteDesc.Height = 1;
    textureData.SysMemPitch = 4;
    Check(device->CreateTexture2D(&paletteDesc, &textureData, &indexTexture));
    ComPtr<ID3D11ShaderResourceView> paletteView, indexView;
    Check(device->CreateShaderResourceView(paletteTexture.Get(), nullptr, &paletteView));
    Check(device->CreateShaderResourceView(indexTexture.Get(), nullptr, &indexView));
    ID3D11ShaderResourceView *textures[] = { paletteView.Get(), indexView.Get() };
    context->PSSetShaderResources(0, 2, textures);
    D3D11_SAMPLER_DESC samplerDesc{};
    samplerDesc.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
    samplerDesc.AddressU = samplerDesc.AddressV = samplerDesc.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    samplerDesc.MaxLOD = D3D11_FLOAT32_MAX;
    ComPtr<ID3D11SamplerState> sampler;
    Check(device->CreateSamplerState(&samplerDesc, &sampler));
    ID3D11SamplerState *samplers[] = { sampler.Get(), sampler.Get() };
    context->PSSetSamplers(0, 2, samplers);
    unsigned cases = 0;
    for (unsigned scale : { 1u, 2u, 4u })
        for (unsigned phase = 0; phase < 16; ++phase)
            for (unsigned shade : { 0u, 1u, 4u, 7u, 8u, 127u, 128u, 250u, 255u })
                for (unsigned control : { 0u, 0x10u, 0x11u, 0x20u, 0x40u, 0x60u, 0x80u })
            {
                const unsigned width = 8 * scale, height = 4 * scale;
                D3D11_TEXTURE2D_DESC desc{};
                desc.Width = width;
                desc.Height = height;
                desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
                desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
                desc.BindFlags = D3D11_BIND_RENDER_TARGET;
                ComPtr<ID3D11Texture2D> target, mask, staging;
                Check(device->CreateTexture2D(&desc, nullptr, &target));
                Check(device->CreateTexture2D(&desc, nullptr, &mask));
                ComPtr<ID3D11RenderTargetView> targetView, maskView;
                Check(device->CreateRenderTargetView(target.Get(), nullptr, &targetView));
                Check(device->CreateRenderTargetView(mask.Get(), nullptr, &maskView));
                ID3D11RenderTargetView *views[] = { targetView.Get(), maskView.Get() };
                context->OMSetRenderTargets(2, views, nullptr);
                const D3D11_VIEWPORT viewport{ 0, 0, float(width), float(height), 0, 1 };
                context->RSSetViewports(1, &viewport);
                struct Vertex { uint32_t Color; short X, Y; uint32_t Tex, Clut; };
                static_assert(sizeof(Vertex) == 16);
                const uint32_t color = shade * 0x010101 | (control << 24);
                const uint32_t originalClut = (3 << 16) | 16;
                const uint32_t clut = PSXDither::PackPhase(originalClut, (phase & 3) | ((phase >> 2) << 11));
                const std::array<Vertex, 12> vertices = {{
                    { color | PSXDither::ControlFlag, 0, 0, 0, clut },
                    { color | PSXDither::ControlFlag, 64, 0, 0, clut },
                    { color | PSXDither::ControlFlag, 0, 64, 0, clut },
                    { color | PSXDither::ControlFlag, 64, 0, 0, clut },
                    { color | PSXDither::ControlFlag, 64, 64, 0, clut },
                    { color | PSXDither::ControlFlag, 0, 64, 0, clut },
                    { color, 64, 0, 0, originalClut }, { color, 128, 0, 0, originalClut }, { color, 64, 64, 0, originalClut },
                    { color, 128, 0, 0, originalClut }, { color, 128, 64, 0, originalClut }, { color, 64, 64, 0, originalClut }
                }};
                D3D11_BUFFER_DESC bufferDesc{};
                bufferDesc.ByteWidth = sizeof(vertices);
                bufferDesc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
                D3D11_SUBRESOURCE_DATA initial{ vertices.data(), 0, 0 };
                ComPtr<ID3D11Buffer> vertexBuffer, transform;
                Check(device->CreateBuffer(&bufferDesc, &initial, &vertexBuffer));
                const unsigned stride = sizeof(Vertex), offset = 0;
                context->IASetVertexBuffers(0, 1, vertexBuffer.GetAddressOf(), &stride, &offset);
                const float matrix[16] = { .25f, 0, 0, -1, 0, -.5f, 0, 1, 0, 0, 1, 0, 0, 0, 0, 1 };
                bufferDesc.ByteWidth = sizeof(matrix);
                bufferDesc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
                initial.pSysMem = matrix;
                Check(device->CreateBuffer(&bufferDesc, &initial, &transform));
                context->VSSetConstantBuffers(0, 1, transform.GetAddressOf());
                const float sentinel[] = { 1, 0, 1, 1 };
                context->ClearRenderTargetView(targetView.Get(), sentinel);
                context->ClearRenderTargetView(maskView.Get(), sentinel);
                context->Draw(12, 0);
                desc.BindFlags = 0;
                desc.Usage = D3D11_USAGE_STAGING;
                desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
                Check(device->CreateTexture2D(&desc, nullptr, &staging));
                context->CopyResource(staging.Get(), target.Get());
                D3D11_MAPPED_SUBRESOURCE mapped{};
                Check(context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped));
                bool matched = true;
                for (unsigned row = 0; row < height; ++row)
                    for (unsigned column = 0; column < width; ++column)
                    {
                        const auto *pixel = static_cast<const unsigned char *>(mapped.pData) + row * mapped.RowPitch + column * 4;
                        const int quantized = PSXDither::Quantize(shade,
                            static_cast<unsigned>(std::floor((column + 0.5f) / scale * ditherScale + (phase & 3))),
                            static_cast<unsigned>(std::floor((row + 0.5f) / scale * ditherScale + (phase >> 2))), true);
                        const unsigned expanded = column < 4 * scale ? (quantized << 3) | (quantized >> 2) : shade;
                        const float factor = control == 0x20 ? .5f : control == 0x60 ? .25f : control == 0x80 ? 0.f : 1.f;
                        const int expected = static_cast<int>(std::nearbyint(expanded * factor));
                        for (unsigned channel = 0; channel < 3; ++channel)
                            matched &= std::abs(int(pixel[channel]) - expected) <= (factor == 1 ? 0 : 1);
                    }
                context->Unmap(staging.Get(), 0);
                if (!matched) throw std::runtime_error("WARP pixel mismatch: scale=" + std::to_string(scale)
                    + " phase=" + std::to_string(phase) + " shade=" + std::to_string(shade) + " control=" + std::to_string(control));
                context->CopyResource(staging.Get(), mask.Get());
                Check(context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped));
                for (unsigned row = 0; row < height; ++row)
                    for (unsigned column = 0; column < width; ++column)
                        matched &= *(static_cast<const unsigned char *>(mapped.pData) + row * mapped.RowPitch + column * 4)
                            == (control == 0x10 ? 255 : 0);
                context->Unmap(staging.Get(), 0);
                if (!matched) throw std::runtime_error("WARP mask output mismatch");
                ++cases;
            }
    std::cout << cases << " WARP renders passed: phases, scaling, clamps, mixed flags, palette sampling, blend factors and mask output\n";
}

void RenderStandalone(const MGS1Dither::Addresses &addresses, ID3DBlob *vertexCode, const std::array<ComPtr<ID3DBlob>, 8> &pixelCodes, float ditherScale)
{
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    Check(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0,
        D3D11_SDK_VERSION, &device, nullptr, &context));
    ComPtr<ID3D11VertexShader> originalVS, patchedVS;
    Check(device->CreateVertexShader(addresses.Vertex.data(), addresses.Vertex.size(), nullptr, &originalVS));
    Check(device->CreateVertexShader(vertexCode->GetBufferPointer(), vertexCode->GetBufferSize(), nullptr, &patchedVS));
    const D3D11_INPUT_ELEMENT_DESC elements[] = {
        { "COLOR", 0, DXGI_FORMAT_R8G8B8A8_UINT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "POSITION", 0, DXGI_FORMAT_R16G16B16A16_SINT, 0, 4, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "TEXCOORD", 0, DXGI_FORMAT_R16G16_SINT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "COLOR", 1, DXGI_FORMAT_R8G8B8A8_UINT, 0, 16, D3D11_INPUT_PER_VERTEX_DATA, 0 }
    };
    ComPtr<ID3D11InputLayout> layout, originalLayout;
    Check(device->CreateInputLayout(elements, 4, vertexCode->GetBufferPointer(), vertexCode->GetBufferSize(), &layout));
    Check(device->CreateInputLayout(elements, 4, addresses.Vertex.data(), addresses.Vertex.size(), &originalLayout));
    context->IASetInputLayout(layout.Get());
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    D3D11_RASTERIZER_DESC rasterDesc{};
    rasterDesc.FillMode = D3D11_FILL_SOLID;
    rasterDesc.CullMode = D3D11_CULL_NONE;
    rasterDesc.DepthClipEnable = TRUE;
    ComPtr<ID3D11RasterizerState> raster;
    Check(device->CreateRasterizerState(&rasterDesc, &raster));
    context->RSSetState(raster.Get());
    std::vector<uint32_t> texels(1024 * 1024);
    for (unsigned index = 0; index < texels.size(); ++index)
        texels[index] = ((index % 3 == 0 ? 128u : 255u) << 24) | ((index * 13) & 255)
            | (((index * 7) & 255) << 8) | (((index * 5) & 255) << 16);
    D3D11_TEXTURE2D_DESC textureDesc{};
    textureDesc.Width = textureDesc.Height = 1024;
    textureDesc.MipLevels = textureDesc.ArraySize = textureDesc.SampleDesc.Count = 1;
    textureDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    textureDesc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA initial{ texels.data(), 4096, 0 };
    ComPtr<ID3D11Texture2D> texture;
    Check(device->CreateTexture2D(&textureDesc, &initial, &texture));
    ComPtr<ID3D11ShaderResourceView> view;
    Check(device->CreateShaderResourceView(texture.Get(), nullptr, &view));
    ID3D11ShaderResourceView *views[] = { view.Get(), view.Get(), view.Get(), view.Get(), view.Get(), view.Get() };
    context->PSSetShaderResources(0, 6, views);
    D3D11_SAMPLER_DESC samplerDesc{};
    samplerDesc.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
    samplerDesc.AddressU = samplerDesc.AddressV = samplerDesc.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    samplerDesc.MaxLOD = D3D11_FLOAT32_MAX;
    ComPtr<ID3D11SamplerState> sampler;
    Check(device->CreateSamplerState(&samplerDesc, &sampler));
    ID3D11SamplerState *samplers[] = { sampler.Get(), sampler.Get(), sampler.Get(), sampler.Get(), sampler.Get(), sampler.Get() };
    context->PSSetSamplers(0, 6, samplers);
    unsigned comparisons = 0;
    for (unsigned variant = 0; variant < 9; ++variant)
    {
        ComPtr<ID3D11PixelShader> originalPS, patchedPS;
        Check(device->CreatePixelShader(addresses.Pixels[variant].data(),
            addresses.Pixels[variant].size(), nullptr, &originalPS));
        if (variant == 8) patchedPS = originalPS;
        else Check(device->CreatePixelShader(pixelCodes[variant]->GetBufferPointer(), pixelCodes[variant]->GetBufferSize(), nullptr, &patchedPS));
        for (unsigned scale : { 1u, 2u, 4u })
            for (unsigned control : { 0u, 1u, 2u, 3u, 6u, 10u, 64u, 128u, 192u })
            {
                const unsigned width = 4 * scale;
                D3D11_TEXTURE2D_DESC desc{};
                desc.Width = desc.Height = width;
                desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
                desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
                desc.BindFlags = D3D11_BIND_RENDER_TARGET;
                ComPtr<ID3D11Texture2D> target, staging;
                Check(device->CreateTexture2D(&desc, nullptr, &target));
                ComPtr<ID3D11RenderTargetView> targetView;
                Check(device->CreateRenderTargetView(target.Get(), nullptr, &targetView));
                context->OMSetRenderTargets(1, targetView.GetAddressOf(), nullptr);
                const D3D11_VIEWPORT viewport{ 0, 0, float(width), float(width), 0, 1 };
                context->RSSetViewports(1, &viewport);
                desc.BindFlags = 0;
                desc.Usage = D3D11_USAGE_STAGING;
                desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
                Check(device->CreateTexture2D(&desc, nullptr, &staging));
                struct Vertex { uint32_t Color; short X, Y, Depth; uint16_t Clut; short U, V; uint32_t Range; };
                static_assert(sizeof(Vertex) == 20);
                std::vector<unsigned char> reference;
                const unsigned phases = variant == 1 && control == 0 ? 16 : 0;
                for (unsigned pass = 0; pass < 2 + phases; ++pass)
                {
                    const bool dither = pass >= 2;
                    const unsigned phase = dither ? pass - 2 : 0;
                    const uint32_t color = 0x808080 | ((control | (dither ? 16 : 0)) << 24);
                    const auto coordU = static_cast<short>(8 | ((phase & 3) << 14));
                    const auto coordV = static_cast<short>(8 | ((phase >> 2) << 14));
                    const std::array<Vertex, 6> vertices = {{
                        { color, 0, 0, 1, 208, coordU, coordV, 0xFFFF0000 },
                        { color, 64, 0, 1, 208, coordU, coordV, 0xFFFF0000 },
                        { color, 0, 64, 1, 208, coordU, coordV, 0xFFFF0000 },
                        { color, 64, 0, 1, 208, coordU, coordV, 0xFFFF0000 },
                        { color, 64, 64, 1, 208, coordU, coordV, 0xFFFF0000 },
                        { color, 0, 64, 1, 208, coordU, coordV, 0xFFFF0000 }
                    }};
                    D3D11_BUFFER_DESC bufferDesc{};
                    bufferDesc.ByteWidth = sizeof(vertices);
                    bufferDesc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
                    initial.pSysMem = vertices.data();
                    ComPtr<ID3D11Buffer> vertexBuffer, constants;
                    Check(device->CreateBuffer(&bufferDesc, &initial, &vertexBuffer));
                    const unsigned stride = 20, offset = 0;
                    context->IASetVertexBuffers(0, 1, vertexBuffer.GetAddressOf(), &stride, &offset);
                    const float transform[20] = { .5f, 0, 0, -1, 0, -.5f, 0, 1, 0, 0, 1, 0, 0, 0, 0, 1,
                        0, 0, 1.f/8192, 1.f/8192 };
                    bufferDesc.ByteWidth = sizeof(transform);
                    bufferDesc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
                    initial.pSysMem = transform;
                    Check(device->CreateBuffer(&bufferDesc, &initial, &constants));
                    context->VSSetConstantBuffers(0, 1, constants.GetAddressOf());
                    context->IASetInputLayout(pass == 0 ? originalLayout.Get() : layout.Get());
                    context->VSSetShader(pass == 0 ? originalVS.Get() : patchedVS.Get(), nullptr, 0);
                    context->PSSetShader(pass == 0 ? originalPS.Get() : patchedPS.Get(), nullptr, 0);
                    const float clear[] = { 1, 0, 1, 1 };
                    context->ClearRenderTargetView(targetView.Get(), clear);
                    context->Draw(6, 0);
                    context->CopyResource(staging.Get(), target.Get());
                    D3D11_MAPPED_SUBRESOURCE mapped{};
                    Check(context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped));
                    std::vector<unsigned char> pixels(width * width * 4);
                    for (unsigned row = 0; row < width; ++row)
                        memcpy(pixels.data() + row * width * 4, static_cast<const char *>(mapped.pData) + row * mapped.RowPitch, width * 4);
                    context->Unmap(staging.Get(), 0);
                    if (pass == 0) { reference = pixels; continue; }
                    for (unsigned row = 0; row < width; ++row)
                        for (unsigned column = 0; column < width; ++column)
                            for (unsigned channel = 0; channel < 4; ++channel)
                            {
                                const auto index = (row * width + column) * 4 + channel;
                                int expected = reference[index];
                                if (dither && channel < 3)
                                {
                                    const auto rgb5 = PSXDither::Quantize(128,
                                        static_cast<unsigned>(std::floor((column + 0.5f) / scale * ditherScale + (phase & 3))),
                                        static_cast<unsigned>(std::floor((row + 0.5f) / scale * ditherScale + (phase >> 2))), true);
                                    expected = (rgb5 << 3) | (rgb5 >> 2);
                                }
                                if (std::abs(int(pixels[index]) - expected) > (dither ? 0 : 1))
                                {
                                    throw std::runtime_error("Standalone render mismatch variant=" + std::to_string(variant)
                                        + " control=" + std::to_string(control) + " pass=" + std::to_string(pass)
                                        + " channel=" + std::to_string(channel) + " expected=" + std::to_string(expected)
                                        + " actual=" + std::to_string(pixels[index]));
                                }
                            }
                    ++comparisons;
                }
            }
    }
    std::cout << comparisons << " standalone shader comparisons passed\n";
}

template<typename Resolve>
void CheckDiscovery(const M2Hook &hooks, Resolve resolve)
{
    const auto base = reinterpret_cast<uintptr_t>(hooks.ModuleAddress());
    const auto original = resolve(hooks);
    std::vector<unsigned char> copy(reinterpret_cast<const unsigned char *>(base),
        reinterpret_cast<const unsigned char *>(base + hooks.ModuleSize()));
    M2Hook changed(reinterpret_cast<HMODULE>(copy.data()));
    const auto polygon = original.DitherPolygon - base;
    const auto spare = copy.size() - 128;
    const auto reject = [&](auto check) {
        bool rejected = false;
        try { check(); } catch (const std::exception &) { rejected = true; }
        if (!rejected) throw std::runtime_error("Invalid discovery input was accepted");
    };
    std::memcpy(copy.data() + spare, copy.data() + polygon, 80);
    reject([&] { resolve(changed); });
    copy[polygon] ^= 0xFF;
    if (resolve(changed).DitherPolygon != reinterpret_cast<uintptr_t>(copy.data() + spare))
        throw std::runtime_error("Moved polygon signature was not resolved");
    copy[spare] ^= 0xFF;
    reject([&] { resolve(changed); });
    reject([&] { PSXDither::Relative(hooks, base + hooks.ModuleSize() - 2, 3, 7); });
    reject([&] { PSXDither::Source(hooks, base + hooks.ModuleSize()); });
    std::cout << "Missing/ambiguous/moved signatures and reference bounds passed\n";
}

template<typename Resolve>
void CheckCaptureDiscovery(const M2Hook &hooks, Resolve resolve)
{
    const auto base = reinterpret_cast<uintptr_t>(hooks.ModuleAddress());
    const auto original = resolve(hooks);
    for (unsigned captured = 1; captured <= 3; ++captured)
    {
        std::vector<unsigned char> copy(reinterpret_cast<const unsigned char *>(base),
            reinterpret_cast<const unsigned char *>(base + hooks.ModuleSize()));
        M2Hook changed(reinterpret_cast<HMODULE>(copy.data()));
        const auto polygon = reinterpret_cast<uintptr_t>(copy.data()) + original.DitherPolygon - base;
        const auto line = reinterpret_cast<uintptr_t>(copy.data()) + original.DitherLine - base;
        if (captured & 1) std::memset(reinterpret_cast<void *>(polygon), 0xCC, 14);
        if (captured & 2) std::memset(reinterpret_cast<void *>(line), 0xCC, 14);
        bool rejected = false;
        try { resolve(changed); } catch (const std::exception &) { rejected = true; }
        if (!rejected) throw std::runtime_error("Overwritten emitter signatures were accepted without ownership");

        CapturePolygon = (captured & 1) ? polygon : 0;
        CaptureLine = (captured & 2) ? line : 0;
        const auto resolved = resolve(changed);
        CapturePolygon = CaptureLine = 0;
        if (resolved.DitherPolygon != polygon || resolved.DitherLine != line
            || resolved.DitherAppend - reinterpret_cast<uintptr_t>(copy.data()) != original.DitherAppend - base)
            throw std::runtime_error("Capture-owned emitter discovery failed");
    }
    std::cout << "Capture-owned polygon/line/both discovery passed with overwritten entry signatures\n";
}

void CheckCaptureStartup(const M2Hook &hooks, const MGS1Dither::Addresses &addresses)
{
    const auto base = reinterpret_cast<uintptr_t>(hooks.ModuleAddress());
    std::vector<unsigned char> copy(reinterpret_cast<const unsigned char *>(base),
        reinterpret_cast<const unsigned char *>(base + hooks.ModuleSize()));
    const auto copyBase = reinterpret_cast<uintptr_t>(copy.data());
    const auto *dos = reinterpret_cast<const IMAGE_DOS_HEADER *>(copy.data());
    const auto *nt = reinterpret_cast<const IMAGE_NT_HEADERS64 *>(copy.data() + dos->e_lfanew);
    const auto relocations = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_BASERELOC];
    if (!relocations.Size || relocations.VirtualAddress > copy.size()
        || relocations.Size > copy.size() - relocations.VirtualAddress)
        throw std::runtime_error("Invalid startup fixture relocation directory");
    const auto end = size_t(relocations.VirtualAddress) + relocations.Size;
    for (size_t offset = relocations.VirtualAddress; offset < end;)
    {
        if (end - offset < sizeof(IMAGE_BASE_RELOCATION))
            throw std::runtime_error("Truncated startup fixture relocation block");
        IMAGE_BASE_RELOCATION block {};
        std::memcpy(&block, copy.data() + offset, sizeof(block));
        if (block.SizeOfBlock < sizeof(block) || block.SizeOfBlock > end - offset
            || (block.SizeOfBlock - sizeof(block)) % sizeof(uint16_t))
            throw std::runtime_error("Invalid startup fixture relocation block");
        for (size_t entry = offset + sizeof(block); entry < offset + block.SizeOfBlock; entry += sizeof(uint16_t))
        {
            uint16_t relocation;
            std::memcpy(&relocation, copy.data() + entry, sizeof(relocation));
            if ((relocation >> 12) == IMAGE_REL_BASED_ABSOLUTE) continue;
            const auto target = size_t(block.VirtualAddress) + (relocation & 0xFFF);
            if ((relocation >> 12) != IMAGE_REL_BASED_DIR64 || target > copy.size() - sizeof(uint64_t))
                throw std::runtime_error("Unsupported startup fixture relocation");
            uint64_t pointer;
            std::memcpy(&pointer, copy.data() + target, sizeof(pointer));
            pointer += copyBase - nt->OptionalHeader.ImageBase;
            std::memcpy(copy.data() + target, &pointer, sizeof(pointer));
        }
        offset += block.SizeOfBlock;
    }

    const auto polygon = copyBase + addresses.DitherPolygon - base;
    const auto line = copyBase + addresses.DitherLine - base;
    std::memset(reinterpret_cast<void *>(polygon), 0xCC, 14);
    std::memset(reinterpret_cast<void *>(line), 0xCC, 14);
    CapturePolygon = polygon;
    CaptureLine = line;
    auto &module = M2Hook::GetInstance("mgs1_dither", reinterpret_cast<HMODULE>(copy.data()));
    MGS1Dither::LoadInstance();
    const bool appendHooked = std::memcmp(copy.data() + addresses.DitherAppend - base,
        reinterpret_cast<const void *>(addresses.DitherAppend), 14) != 0;
    const bool emittersPreserved = std::all_of(reinterpret_cast<const unsigned char *>(polygon),
        reinterpret_cast<const unsigned char *>(polygon + 14), [](unsigned char byte) { return byte == 0xCC; })
        && std::all_of(reinterpret_cast<const unsigned char *>(line),
            reinterpret_cast<const unsigned char *>(line + 14), [](unsigned char byte) { return byte == 0xCC; });
    module.ClearHooks();
    CapturePolygon = CaptureLine = 0;
    if (!appendHooked || !emittersPreserved)
        throw std::runtime_error("Dither startup failed or replaced a capture-owned emitter detour");
    std::cout << "Dither startup installed its append/shader hooks without replacing capture-owned emitters\n";
}

int main(int argc, char **argv)
{
    try
    {
        if (argc < 2) throw std::runtime_error("Pass the game executable path");
        const float ditherScale = argc > 3 ? std::stof(argv[3]) : 1.0f;
        PSXDither::ScaleLiteral(ditherScale);
        for (float invalid : { 0.0f, -1.0f, 4.01f, INFINITY, NAN })
        {
            bool rejected = false;
            try { PSXDither::ScaleLiteral(invalid); }
            catch (const std::exception &) { rejected = true; }
            if (!rejected) throw std::runtime_error("Invalid dither scale was accepted");
        }
        std::cout << "Dither scale: " << ditherScale << '\n';
        const auto image = LoadLibraryExA(argv[1], nullptr, LOAD_LIBRARY_AS_IMAGE_RESOURCE);
        if (!image) throw std::runtime_error("Cannot map game executable as a resource");
        const auto base = reinterpret_cast<uintptr_t>(image) & ~uintptr_t(3);
        M2Hook hooks(reinterpret_cast<HMODULE>(base));
        if (argc >= 3 && std::string_view(argv[2]) == "--mgs1")
        {
            const auto *dos = reinterpret_cast<const IMAGE_DOS_HEADER *>(base);
            const auto *nt = reinterpret_cast<const IMAGE_NT_HEADERS64 *>(base + dos->e_lfanew);
            const auto resolve = [&](const M2Hook &module) {
                const auto resolved = MGS1Dither::Resolve(module, nt->OptionalHeader.ImageBase);
                if (!resolved) throw std::exception {};
                return *resolved;
            };
            const auto addresses = resolve(hooks);
            if (addresses.DitherPolygon != base + 0x103EE0 || addresses.DitherLine != base + 0x104AC0
                || addresses.DitherAppend != base + 0x102180 || addresses.DitherPage != base + 0x104151
                || addresses.PixelShader != base + 0xFD249 || addresses.VertexMetadata != base + 0xFD289
                || addresses.VertexLayout != base + 0xFD2E1 || addresses.VertexShader != base + 0xFD310)
                throw std::runtime_error("Standalone hook target mismatch");
            CheckDiscovery(hooks, resolve);
            CheckCaptureDiscovery(hooks, resolve);
            {
                std::vector<unsigned char> copy(reinterpret_cast<const unsigned char *>(base),
                    reinterpret_cast<const unsigned char *>(base + hooks.ModuleSize()));
                M2Hook changed(reinterpret_cast<HMODULE>(copy.data()));
                const auto smoothing = PSXDither::Find(changed,
                    "44 89 74 24 28 39 75 83 0F 84 2F 06 00 00 8B FE", 0, "GPU_SetSmoothing");
                const auto polygonCommand = PSXDither::Find(changed,
                    "48 C1 E8 02 4C 8D 15 ?? ?? ?? ?? 83 E0 07 42 0F B6 84 10 ?? ?? ?? ?? 44 3B C0 7C 0F 48 8B CB E8",
                    0x1C, "GPU_PolygonCommand");
                std::memset(reinterpret_cast<void *>(smoothing), 0xCC, 14);
                std::memset(reinterpret_cast<void *>(polygonCommand), 0xCC, 14);
                if (resolve(changed).DitherPolygon - reinterpret_cast<uintptr_t>(copy.data())
                    != addresses.DitherPolygon - base)
                    throw std::runtime_error("Machine GPU hooks changed dither discovery");
                std::cout << "Dither discovery tolerates earlier machine GPU hooks\n";
            }
            for (unsigned phase = 0; phase < 16; ++phase)
                for (unsigned control = 0; control < 256; ++control)
                {
                    M2_VertexGPU_MGS1 vertex{ .ColorAndControl = control << 24, .U = 123, .V = 456 };
                    MGS1Dither::PrepareVertices(&vertex, 1, (phase & 3) | ((phase >> 2) << 11), true);
                    if ((vertex.ColorAndControl & ~0x10000000u) != ((control << 24) & ~0x10000000u)
                        || !(vertex.ColorAndControl & 0x10000000u)
                        || ((static_cast<unsigned short>(vertex.U) >> 14) & 3) != (phase & 3)
                        || ((static_cast<unsigned short>(vertex.V) >> 14) & 3) != (phase >> 2)
                        || (vertex.U & 16383) != ((control & 3) ? 123 : 0)
                        || (vertex.V & 16383) != ((control & 3) ? 456 : 0))
                        throw std::runtime_error("Vertex metadata round trip failed");
                    vertex = { .ColorAndControl = control << 24, .U = 123, .V = 456 };
                    MGS1Dither::PrepareVertices(&vertex, 1, 0, false);
                    if ((vertex.ColorAndControl & 0x10000000u) || vertex.U != 123 || vertex.V != 456)
                        throw std::runtime_error("Unmarked vertex preservation failed");
                }
            M2_VertexGPU_MGS1 outside{ .ColorAndControl = 0x11000000, .U = -1, .V = 16384 };
            MGS1Dither::PrepareVertices(&outside, 1, 0, true);
            if ((outside.ColorAndControl & 0x10000000u) || outside.U != -1 || outside.V != 16384)
                throw std::runtime_error("Out-of-range UV fallback failed");
            ComPtr<ID3DBlob> vertexCode;
            std::array<ComPtr<ID3DBlob>, 8> pixelCodes;
            for (unsigned stage = 0; stage <= 8; ++stage)
            {
                auto source = stage == 0 ? MGS1Dither::VertexSource(ditherScale) : MGS1Dither::PixelSource(
                    std::string(addresses.Sources[stage - 1]), stage - 1);
                ComPtr<ID3DBlob> code, errors;
                const auto result = D3DCompile(source.data(), source.size(), nullptr, nullptr, nullptr, "main",
                    stage == 0 ? "vs_5_0" : "ps_5_0", 0, 0, &code, &errors);
                if (errors) std::cerr << static_cast<const char *>(errors->GetBufferPointer());
                Check(result);
                const auto original = stage == 0 ? addresses.Vertex : addresses.Pixels[stage - 1];
                CheckBindings(original.data(), original.size(), code.Get());
                (stage == 0 ? vertexCode : pixelCodes[stage - 1]) = code;
                std::cout << "MGS1 stage " << stage << " compiled\n";
            }
            RenderStandalone(addresses, vertexCode.Get(), pixelCodes, ditherScale);
            std::cout << "Shader resource names, binding slots and constant-buffer layouts match original DXBC\n";
            CheckCaptureStartup(hooks, addresses);
            FreeLibrary(image);
            return 0;
        }
        const auto addresses = MGS1in4Dither::Resolve(hooks);
        if (addresses.DitherPolygon != base + 0x9710 || addresses.DitherLine != base + 0xA470
            || addresses.DitherPage != base + 0x9856 || addresses.SupplyShader != base + 0x2E272
            || addresses.Vertex.data() != reinterpret_cast<const char *>(base + 0x3193F0)
            || addresses.Pixel.data() != reinterpret_cast<const char *>(base + 0x3197B0))
            throw std::runtime_error("Flashback target mismatch");
        CheckDiscovery(hooks, [](const M2Hook &module) { return MGS1in4Dither::Resolve(module); });
        std::string vertex(addresses.Vertex);
        std::string pixel(addresses.Pixel);
        FreeLibrary(image);
        MGS1in4Dither::PrepareShaders(vertex, pixel, ditherScale);
        for (unsigned previous = 0; previous < 65536; ++previous)
        {
            const auto merged = PSXDither::MergeDrawMode(static_cast<uint16_t>(previous), 0x09A5);
            if ((merged & ~0x09FF) != (previous & ~0x09FF) || (merged & 0x09FF) != 0x09A5)
                throw std::runtime_error("Draw mode preservation failed");
        }
        for (unsigned phaseX = 0; phaseX < 4; ++phaseX)
            for (unsigned phaseY = 0; phaseY < 4; ++phaseY)
            {
                const auto packed = PSXDither::PackPhase(0x01FF03F0, phaseX | (phaseY << 11));
                if ((packed & 0x03FF03FF) != 0x01FF03F0 || ((packed >> 10) & 3) != phaseX
                    || ((packed >> 12) & 3) != phaseY)
                    throw std::runtime_error("CLUT phase packing failed");
            }
        ComPtr<ID3DBlob> vertexCode, pixelCode;
        for (const auto &stage : { std::pair{ &vertex, "vs_5_0" }, std::pair{ &pixel, "ps_5_0" } })
        {
            ComPtr<ID3DBlob> code, errors;
            const auto result = D3DCompile(stage.first->data(), stage.first->size(), nullptr, nullptr, nullptr,
                stage.first == &vertex ? "VSMain" : "PSMain", stage.second, 0,
                0, &code, &errors);
            if (errors) std::cerr << static_cast<const char *>(errors->GetBufferPointer());
            if (FAILED(result)) throw std::runtime_error("Shader compilation failed");
            std::cout << stage.second << " compiled: " << code->GetBufferSize() << " bytes\n";
            (stage.first == &vertex ? vertexCode : pixelCode) = code;
        }
        RenderTests(vertexCode.Get(), pixelCode.Get(), ditherScale);
        bool rejected = false;
        try { MGS1in4Dither::PrepareShaders(vertex, pixel); }
        catch (const std::exception &) { rejected = true; }
        if (!rejected) throw std::runtime_error("Modified sources were not rejected");
        std::cout << "Draw mode, CLUT phase, shader compilation and source guards passed\n";
        return 0;
    }
    catch (const std::exception &error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}