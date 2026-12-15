#include "mgs1in4_dither.h"
#include "m2hook.h"
#include "m2config.h"
#include "psx_dither.h"
#include <stdexcept>

const std::pair<std::string_view, std::string_view> MGS1in4Dither::PixelDitherReplacement = {
"    color = color.a < 1 ?",
R"(
    if (Input.ditherEnabled != 0)
    {
        static const int ditherMatrix[16] = {
            -4, 0, -3, 1, 2, -2, 3, -1, -3, 1, -4, 0, 3, -1, 2, -2
        };
        int2 nativePixel = int2(floor(Input.nativePixel));
        int adjustment = ditherMatrix[(nativePixel.y & 3) * 4 + (nativePixel.x & 3)];
        uint3 rgb5 = uint3(clamp(floor(color.rgb * 255.0 + 0.0001) + adjustment, 0.0, 255.0)) >> 3;
        color.rgb = float3((rgb5 << 3) | (rgb5 >> 2)) / 255.0;
    }
    color = color.a < 1 ?)"
};

const std::pair<std::string_view, std::string_view> MGS1in4Dither::VertexDitherReplacement = {
"o.clut = 1.0/1024 * input.clut;",
"o.ditherEnabled = (input.color.a >> 2) & 1;\n"
"    int2 phase = int2((input.clut.x >> 10) & 3, (input.clut.x >> 12) & 3);\n"
"    o.nativePixel = float2(input.pos) / 16.0 + float2(phase);\n"
"    o.clut = 1.0/1024 * (o.ditherEnabled != 0 ? (input.clut & 1023) : input.clut);"
};

const std::pair<std::string_view, std::string_view> MGS1in4Dither::InterpolantsReplacement = {
"float2 alpha : TEXCOORD2;",
"float2 alpha : TEXCOORD2;\n"
"    noperspective float2 nativePixel : TEXCOORD3;\n"
"    nointerpolation uint ditherEnabled : TEXCOORD4;"
};

MGS1in4Dither::Addresses MGS1in4Dither::Resolve(const M2Hook &hooks)
{
    Addresses result {};
    result.DitherPolygon = PSXDither::Find(hooks,
        "40 55 53 56 48 8D 6C 24 ?? 48 81 EC ?? ?? ?? ?? "
        "48 8B 05 ?? ?? ?? ?? 48 33 C4",
        0, "[MGS 4] GPU::DitherPolygon"
    );
    result.DitherLine = PSXDither::Find(hooks,
        "44 89 4C 24 20 53 55 56 41 56 41 57 48 81 EC ?? "
        "?? ?? ?? 33 DB 45 8B F9",
        0, "[MGS 4] GPU::DitherLine"
    );
    result.DitherPage = PSXDither::Find(hooks,
        "66 89 8E B0 00 00 00 48 8B CE E8 ?? ?? ?? ?? 85 "
        "C0 0F 84 ?? ?? ?? ?? 44 8B 7D A0",
        0, "[MGS 4] GPU::DitherPage"
    );
    result.SupplyShader = PSXDither::Find(hooks,
        "4C 89 AC 24 10 01 00 00 FF 15 ?? ?? ?? ?? 41 8B "
        "CE 83 E9 01",
        8, "[MGS 4] GPU::SupplyShader"
    );
    const auto shaderSource = PSXDither::Find(hooks,
        "48 8D 0D ?? ?? ?? ?? EB 15 48 8D 05 ?? ?? ?? ?? "
        "4C 8D 05 ?? ?? ?? ?? 48 8D 0D ?? ?? ?? ?? 48 89 "
        "7C 24 60",
        0, "[MGS 4] GPU::gShaderSource"
    );

    result.Pixel  = PSXDither::Source(hooks, PSXDither::Relative(hooks, shaderSource, 3, 7));
    result.Vertex = PSXDither::Source(hooks, PSXDither::Relative(hooks, shaderSource + 23, 3, 7));
    return result;
}

void MGS1in4Dither::PrepareShaders(std::string &vertex, std::string &pixel, float scale)
{
    if (vertex.find("nativePixel") != std::string::npos || pixel.find("nativePixel") != std::string::npos)
    {
        throw std::runtime_error("the game's shaders were already modified");
    }

    PSXDither::ReplaceOnce(vertex, InterpolantsReplacement.first, InterpolantsReplacement.second);
    PSXDither::ReplaceOnce(pixel,  InterpolantsReplacement.first, InterpolantsReplacement.second);
    PSXDither::ReplaceOnce(vertex, VertexDitherReplacement.first, VertexDitherReplacement.second);
    PSXDither::ReplaceOnce(pixel,  PixelDitherReplacement.first,  PixelDitherReplacement.second);
    PSXDither::ReplaceOnce(vertex,
        "float2(input.pos) / 16.0 + float2(phase)",
        "float2(input.pos) / 16.0 * " + PSXDither::ScaleLiteral(scale) + " + float2(phase)"
    );
}

#ifdef _WIN64
void MGS1in4Dither::MarkVertices(M2_SceneGPU_MGS1in4 *scene, unsigned first, unsigned drawOffset, bool enabled)
{
    if (!enabled || !scene->VertexBuffer) return;
    if (first > scene->VertexWritePosition || scene->VertexWritePosition > 20000) return;

    for (unsigned index = first; index < scene->VertexWritePosition; ++index)
    {
        auto &vertex = scene->VertexBuffer[index];
        vertex.ColorAndControl |= PSXDither::ControlFlag;
        const auto clut = ((vertex.ColorAndControl >> 27) & 3) == 2 ? vertex.Clut : 0;
        vertex.Clut = PSXDither::PackPhase(clut, drawOffset);
    }
}

void MGS1in4Dither::DitherPolygon(M2_SceneGPU_MGS1in4 *scene, const unsigned *packet, int gouraud, int textured, int count)
{
    const auto first = scene->VertexWritePosition;
    const auto offset = scene->DrawOffset;
    const bool eligible = (scene->DrawMode & 0x200) && PSXDither::Eligible(*packet);
    const bool enabled = Dither.Active && scene->Type != 1 && eligible;
    M2Hook::GetInstance("mgs1in4_dither").Invoke<void>(DitherPolygon, scene, packet, gouraud, textured, count);
    MarkVertices(scene, first, offset, enabled);
}

void MGS1in4Dither::DitherLine(M2_SceneGPU_MGS1in4 *scene, const unsigned *packet, int count, int gouraud)
{
    const auto first = scene->VertexWritePosition;
    const auto offset = scene->DrawOffset;
    const bool eligible = (scene->DrawMode & 0x200);
    const bool enabled = Dither.Active && scene->Type != 1 && eligible;
    M2Hook::GetInstance("mgs1in4_dither").Invoke<void>(DitherLine, scene, packet, count, gouraud);
    MarkVertices(scene, first, offset, enabled);
}

void MGS1in4Dither::DitherPage(safetyhook::Context &ctx)
{
    const auto *scene = reinterpret_cast<const M2_SceneGPU_MGS1in4 *>(ctx.rsi);
    if (Dither.Active && scene->Type != 1) {
        ctx.rcx = (ctx.rcx & ~0xFFFF) | PSXDither::MergeDrawMode(scene->DrawMode, static_cast<uint16_t>(ctx.rcx));
    }
}

void MGS1in4Dither::SupplyShader(safetyhook::Context &ctx)
{
    if (!Dither.Active) return;

    ID3DBlob *code = nullptr;
    if (ctx.rcx == reinterpret_cast<uintptr_t>(Dither.VertexSource.data()) && ctx.rdx == Dither.VertexSource.size()) {
        code = Dither.VertexCode.Get();
    }
    if (ctx.rcx == reinterpret_cast<uintptr_t>(Dither.PixelSource.data())  && ctx.rdx == Dither.PixelSource.size()) {
        code = Dither.PixelCode.Get();
    }
    if (!code) return;

    auto **output = *reinterpret_cast<ID3DBlob ***>(ctx.rsp + 0x48);
    auto **errors = *reinterpret_cast<ID3DBlob ***>(ctx.rsp + 0x50);
    code->AddRef();
    *output = code;
    if (errors) *errors = nullptr;
    ctx.rax = S_OK;
    ctx.rip = Dither.ShaderCompileResumeAddress;
}

void MGS1in4Dither::Load()
{
    if (Dither.Active || !M2Config::bDithering) return;
    auto &hooks = M2Hook::GetInstance("mgs1in4_dither", GetModuleHandle(nullptr));

    try
    {
        const auto addresses = Resolve(hooks);
        Dither.VertexSource = addresses.Vertex;
        Dither.PixelSource = addresses.Pixel;
        std::string vertex(addresses.Vertex);
        std::string pixel(addresses.Pixel);
        PrepareShaders(vertex, pixel, M2Config::fDitheringScale);

        const auto supplyShader = addresses.SupplyShader;
        const auto import = PSXDither::Relative(hooks, supplyShader, 2, 6);
        if (!hooks.Contains(import, sizeof(void *))) {
            throw std::runtime_error("D3DCompile was not found");
        }

        const auto compile = *reinterpret_cast<decltype(&D3DCompile) *>(import);
        for (const auto &stage : { std::pair { &vertex, "vs_5_0" }, std::pair { &pixel, "ps_5_0" } })
        {
            Microsoft::WRL::ComPtr<ID3DBlob> code, errors;
            const auto result = compile(
                stage.first->data(), stage.first->size(), nullptr, nullptr, nullptr,
                stage.first == &vertex ? "VSMain" : "PSMain", stage.second, 0, 0, &code, &errors
            );

            if (FAILED(result)) {
                throw std::runtime_error(errors ? static_cast<const char *>(errors->GetBufferPointer()) : "shader compilation failed");
            }
            (stage.first == &vertex ? Dither.VertexCode : Dither.PixelCode) = std::move(code);
        }

        Dither.ShaderCompileResumeAddress = supplyShader + 6;
        if (!hooks.Hook(reinterpret_cast<void *>(addresses.DitherPolygon), DitherPolygon, "[MGS 4] GPU::DitherPolygon")
         || !hooks.Hook(reinterpret_cast<void *>(addresses.DitherLine),    DitherLine,    "[MGS 4] GPU::DitherLine")
         || !hooks.MidHook(reinterpret_cast<void *>(addresses.DitherPage), DitherPage,    "[MGS 4] GPU::DitherPage")
         || !hooks.MidHook(reinterpret_cast<void *>(supplyShader),         SupplyShader,  "[MGS 4] GPU::SupplyShader"))
        {
            throw std::runtime_error("GPU hooks failed");
        }

        Dither.Active = true;
        spdlog::info("[MGS 4] [Dithering] PSX dithering enabled.");
    }
    catch (const std::exception &error)
    {
        spdlog::error("[MGS 4] [Dithering] PSX dithering disabled: {}.",
            dynamic_cast<const std::runtime_error *>(&error) ? error.what() : "this game version is not supported");
        Dither.Active = false;
        hooks.ClearHooks();
        Dither.VertexCode.Reset();
        Dither.PixelCode.Reset();
    }
}
#endif
#ifndef _WIN64
void MGS1in4Dither::Load()
{
}
#endif
