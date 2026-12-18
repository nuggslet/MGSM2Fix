#include "mgs1_supersampling_shader.h"
#include <d3d11.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "d3dcompiler.lib")

using Microsoft::WRL::ComPtr;
using MGS1SupersamplingShader::Variant;

namespace
{
    void Check(HRESULT result, const char *what)
    {
        if (FAILED(result)) throw std::runtime_error(std::string(what) + " failed: " + std::to_string(result));
    }

    void Expect(bool condition, const std::string & message)
    {
        if (!condition) throw std::runtime_error(message);
    }

    constexpr char VertexSource[] = R"(
struct Output { float4 Position : SV_Position; float4 Color : COLOR0; float2 TexCoord : TEXCOORD0; };
Output main(uint id : SV_VertexID)
{
    Output output;
    float2 uv = float2(id & 1, id >> 1);
    output.Position = float4(uv * float2(2, -2) + float2(-1, 1), 0, 1);
    output.Color = float4(0.5, 1, 1, 1);
    output.TexCoord = uv;
    return output;
}
)";

    ComPtr<ID3DBlob> Compile(const char *source, const char *target, const D3D_SHADER_MACRO *macros = nullptr)
    {
        ComPtr<ID3DBlob> code, errors;
        if (FAILED(D3DCompile(source, std::strlen(source), nullptr, macros, nullptr, "main", target,
                D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &errors)))
            throw std::runtime_error(errors ? static_cast<const char *>(errors->GetBufferPointer()) : "compile failed");
        return code;
    }

    uint32_t Pack(float r, float g, float b, float a)
    {
        auto byte = [](float value) { return static_cast<uint32_t>(std::lround(value * 255.0f)); };
        return byte(r) | byte(g) << 8 | byte(b) << 16 | byte(a) << 24;
    }

    float Channel(uint32_t texel, int channel) { return ((texel >> (channel * 8)) & 0xFF) / 255.0f; }

    struct Renderer
    {
        ComPtr<ID3D11Device> Device;
        ComPtr<ID3D11DeviceContext> Context;
        ComPtr<ID3D11VertexShader> Vertex;
        ComPtr<ID3D11SamplerState> Point;

        Renderer()
        {
            Check(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION,
                      &Device, nullptr, &Context),
                "D3D11CreateDevice");
            auto code = Compile(VertexSource, "vs_4_0");
            Check(Device->CreateVertexShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr, &Vertex),
                "CreateVertexShader");
            D3D11_SAMPLER_DESC sampler{};
            sampler.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
            sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
            sampler.MaxLOD = D3D11_FLOAT32_MAX;
            Check(Device->CreateSamplerState(&sampler, &Point), "CreateSamplerState");
        }

        std::vector<uint32_t> Render(Variant variant, const std::vector<uint32_t> & source, unsigned sourceSize,
            unsigned targetSize)
        {
            const D3D_SHADER_MACRO macros[] = {
                { "MODULATED", variant == Variant::Modulated ? "1" : "0" },
                { nullptr, nullptr },
            };
            auto code = Compile(MGS1SupersamplingShader::PixelSource, "ps_4_0", macros);
            ComPtr<ID3D11PixelShader> pixel;
            Check(Device->CreatePixelShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr, &pixel),
                "CreatePixelShader");

            D3D11_TEXTURE2D_DESC desc{};
            desc.Width = desc.Height = sourceSize;
            desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
            desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
            desc.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
            D3D11_SUBRESOURCE_DATA data{ source.data(), sourceSize * 4, 0 };
            ComPtr<ID3D11Texture2D> input, output, staging;
            Check(Device->CreateTexture2D(&desc, &data, &input), "CreateTexture2D input");
            desc.Width = desc.Height = targetSize;
            desc.BindFlags = D3D11_BIND_RENDER_TARGET;
            Check(Device->CreateTexture2D(&desc, nullptr, &output), "CreateTexture2D output");
            desc.BindFlags = 0;
            desc.Usage = D3D11_USAGE_STAGING;
            desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
            Check(Device->CreateTexture2D(&desc, nullptr, &staging), "CreateTexture2D staging");
            ComPtr<ID3D11ShaderResourceView> view;
            ComPtr<ID3D11RenderTargetView> target;
            Check(Device->CreateShaderResourceView(input.Get(), nullptr, &view), "CreateShaderResourceView");
            Check(Device->CreateRenderTargetView(output.Get(), nullptr, &target), "CreateRenderTargetView");

            D3D11_VIEWPORT viewport{ 0, 0, float(targetSize), float(targetSize), 0, 1 };
            Context->OMSetRenderTargets(1, target.GetAddressOf(), nullptr);
            Context->RSSetViewports(1, &viewport);
            Context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
            Context->VSSetShader(Vertex.Get(), nullptr, 0);
            Context->PSSetShader(pixel.Get(), nullptr, 0);
            Context->PSSetShaderResources(0, 1, view.GetAddressOf());
            Context->PSSetSamplers(0, 1, Point.GetAddressOf());
            Context->Draw(4, 0);
            Context->CopyResource(staging.Get(), output.Get());

            D3D11_MAPPED_SUBRESOURCE mapped{};
            Check(Context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped), "Map");
            std::vector<uint32_t> pixels(targetSize * targetSize);
            for (unsigned y = 0; y < targetSize; ++y)
                std::memcpy(&pixels[y * targetSize], static_cast<const uint8_t *>(mapped.pData) + y * mapped.RowPitch,
                    targetSize * 4);
            Context->Unmap(staging.Get(), 0);
            return pixels;
        }
    };

    bool Near(uint32_t actual, uint32_t expected)
    {
        for (int channel = 0; channel < 4; ++channel)
            if (std::abs(int((actual >> (channel * 8)) & 0xFF) - int((expected >> (channel * 8)) & 0xFF)) > 1)
                return false;
        return true;
    }

    std::vector<uint32_t> Source(unsigned size)
    {
        std::vector<uint32_t> pixels(size * size);
        for (unsigned y = 0; y < size; ++y)
            for (unsigned x = 0; x < size; ++x)
                pixels[y * size + x] = ((x + y) & 1) ? Pack(1, 1, 1, 1) : Pack(x / float(size), 0, y / float(size), 1);
        return pixels;
    }

    uint32_t Average(const std::vector<uint32_t> & source, unsigned size, unsigned x0, unsigned y0, unsigned extent)
    {
        double sum[4] = {};
        for (unsigned y = y0; y < y0 + extent; ++y)
            for (unsigned x = x0; x < x0 + extent; ++x)
                for (int channel = 0; channel < 4; ++channel) {
                    const double value = Channel(source[y * size + x], channel);
                    sum[channel] += channel < 3 ? std::pow(value, 2.2) : value;
                }
        float result[4];
        for (int channel = 0; channel < 4; ++channel) {
            const double mean = sum[channel] / (extent * extent);
            result[channel] = float(channel < 3 ? std::pow(mean, 1.0 / 2.2) : mean);
        }
        return Pack(result[0], result[1], result[2], result[3]);
    }

    void TestRecognition()
    {
        for (const auto & known : MGS1SupersamplingShader::PresentShaders) {
            std::vector<uint8_t> blob(32);
            std::memcpy(blob.data(), "DXBC", 4);
            std::memcpy(blob.data() + 4, known.Checksum.data(), known.Checksum.size());
            const auto variant = MGS1SupersamplingShader::Recognise(blob.data(), blob.size());
            Expect(variant && *variant == known.Type, "known presentation shader not recognised");
            blob[10] ^= 1;
            Expect(!MGS1SupersamplingShader::Recognise(blob.data(), blob.size()), "altered shader recognised");
        }
        Expect(!MGS1SupersamplingShader::Recognise(nullptr, 0), "empty shader recognised");
    }

    void TestIdentity(Renderer & renderer)
    {
        const auto source = Source(8);
        const auto pixels = renderer.Render(Variant::Plain, source, 8, 8);
        for (size_t index = 0; index < pixels.size(); ++index)
            Expect(pixels[index] == source[index], "1:1 output differs from the source at " + std::to_string(index));
    }

    void TestMinification(Renderer & renderer, Variant variant)
    {
        for (unsigned factor : { 2u, 4u }) {
            const unsigned size = 16, target = size / factor;
            const auto source = Source(size);
            const auto pixels = renderer.Render(variant, source, size, target);
            for (unsigned y = 0; y < target; ++y)
                for (unsigned x = 0; x < target; ++x) {
                    auto expected = Average(source, size, x * factor, y * factor, factor);
                    if (variant == Variant::Modulated)
                        expected = Pack(Channel(expected, 0) * 0.5f, Channel(expected, 1), Channel(expected, 2),
                            Channel(expected, 3));
                    Expect(Near(pixels[y * target + x], expected),
                        "minified pixel mismatch at " + std::to_string(x) + "," + std::to_string(y) + " factor "
                            + std::to_string(factor));
                }
        }
    }
}

int main()
{
    try {
        TestRecognition();
        Renderer renderer;
        TestIdentity(renderer);
        TestMinification(renderer, Variant::Plain);
        TestMinification(renderer, Variant::Modulated);
    } catch (const std::exception & error) {
        std::cerr << "test_mgs1_supersampling: " << error.what() << '\n';
        return 1;
    }
    std::cout << "test_mgs1_supersampling: passed\n";
    return 0;
}
