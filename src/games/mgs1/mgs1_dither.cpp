#include "mgs1_dither.h"
#include "mgs1_render_capture.h"
#include "m2hook.h"
#include "m2config.h"
#include "psx_dither.h"

const std::pair<std::string_view, std::string_view> MGS1Dither::TexturedPixelReplacement = {
    "o_Color = (o_Color.a < 1.0 ?", "o_Color.rgb = ApplyDither(o_Color.rgb, input); o_Color = (o_Color.a < 1.0 ?"
};

const std::pair<std::string_view, std::string_view> MGS1Dither::FlatPixelReplacement = {
    "o_Color = float4(128.0/255 * input.f_Color.rgb * input.f_Alpha.x, input.f_Alpha.y);",
    "o_Color = float4(ApplyDither(128.0/255 * input.f_Color.rgb, input) * input.f_Alpha.x, input.f_Alpha.y);"
};

const std::pair<std::string_view, std::string_view> MGS1Dither::PixelEntryReplacement = { "void main(void){",
    "float4 main(Interpolants input) : SV_Target0 { float4 o_Color;" };

const char MGS1Dither::PixelDither[] = R"(
float3 ApplyDither(float3 color, Interpolants input) {
    if (input.ditherEnabled == 0) return color;
    static const int ditherTable[16] = { -4, 0, -3, 1, 2, -2, 3, -1, -3, 1, -4, 0, 3, -1, 2, -2 };
    int2 pixel = int2(floor(input.nativePixel));
    int adjustment = ditherTable[(pixel.y & 3) * 4 + (pixel.x & 3)];
    uint3 rgb5 = uint3(clamp(floor(color * 255.0 + 0.0001) + adjustment, 0.0, 255.0)) >> 3;
    return float3((rgb5 << 3) | (rgb5 >> 2)) / 255.0;
}
)";

const char MGS1Dither::VertexBody[] = R"(
struct Vertex {
    uint4 color : COLOR0;
    int4 position : POSITION0;
    int2 uvInput : TEXCOORD0;
    uint4 range : COLOR1;
};
Interpolants main(Vertex input) {
    Interpolants output;
    uint control = input.color.a;
    output.ditherEnabled = (control >> 4) & 1;
    int2 uvInput = input.uvInput;
    int2 phase = int2(0, 0);
    if (output.ditherEnabled != 0) {
        phase = (uvInput >> 14) & 3;
        uvInput &= 16383;
    }
    output.nativePixel = float2(input.position.xy) / 16.0 + float2(phase);
    output.position = mul(float4(float2(input.position.xy) / 16.0, 0, 1), WorldViewProj)
        * max(float(input.position.z), 1.0);
    output.f_Color = float4(float3(input.color.rgb) / 128.0, (control >> 2) & 3);
    output.i_TexRange = input.range;
    output.f_Clut = float2((input.position.w & 63) << 4, (input.position.w >> 6) & 1023) / 1024.0;
    uint blend = (control >> 6) & 3;
    output.f_Alpha = blend == 0 ? float2(1, 0) : blend == 1 ? float2(.25, 0)
        : blend == 2 ? float2(0, 0) : float2(.5, .5);
    uint textureKind = control & 3;
    float2 uv = float2(uvInput) + 1.0 / 1024.0;
    output.f_TexCoord = float3(textureKind == 3 ? ViewPort.xy + ViewPort.zw * uv : uv / 8192.0, textureKind);
    return output;
}
)";

const char MGS1Dither::Interface[] = R"(
float4x4 WorldViewProj;
float4 ViewPort;
struct Interpolants {
    float4 position : SV_Position;
    float4 f_Color : COLOR0;
    nointerpolation int4 i_TexRange : COLOR1;
    float3 f_TexCoord : TEXCOORD0;
    nointerpolation float2 f_Clut : TEXCOORD1;
    float2 f_Alpha : TEXCOORD2;
    noperspective float2 nativePixel : TEXCOORD3;
    nointerpolation uint ditherEnabled : TEXCOORD4;
};
)";

std::optional<MGS1Dither::Addresses> MGS1Dither::Resolve(const M2Hook & hooks, uintptr_t pointerBase)
{
    Addresses result {};
    result.DitherPolygon = MGS1RenderCapture::PolygonEntry();
    if (!result.DitherPolygon) {
        result.DitherPolygon = hooks.Find("48 89 5C 24 18 55 56 57 41 54 41 55 41 56 41 57 "
                                          "48 8D 6C 24 ?? 48 81 EC ?? ?? ?? ?? 48 8B 05 ?? "
                                          "?? ?? ?? 48 33 C4 48 89 45 ?? 4C 8B B9 90 00 00 "
                                          "00 33 F6 44 8B 12",
            0, "[MGS 1] GPU::DitherPolygon");
    }
    result.DitherLine = MGS1RenderCapture::LineEntry();
    if (!result.DitherLine) {
        result.DitherLine = hooks.Find("48 89 54 24 10 57 48 81 EC ?? ?? ?? ?? 48 8B B9 "
                                       "90 00 00 00 4C 8B CA",
            0, "[MGS 1] GPU::DitherLine");
    }
    result.DitherAppend = hooks.Find("48 89 5C 24 10 48 89 6C 24 18 48 89 74 24 20 41 "
                                     "56 48 83 EC 40 8B 41 28 45 33 F6",
        0, "[MGS 1] GPU::DitherAppend");
    result.DitherPage = hooks.Find("66 41 89 47 20 E8 ?? ?? ?? ?? 85 C0 0F 84 ?? ?? "
                                   "?? ?? 8B 4C 24 24",
        0, "[MGS 1] GPU::DitherPage");

    const auto pixel = hooks.Find("48 8D 0D ?? ?? ?? ?? 48 03 D2 4C 63 44 D1 08 48 "
                                  "8B 14 D1 48 8B C8 E8",
        0, "[MGS 1] GPU::gPixelBytecode");
    result.PixelShader = pixel + 22;
    const auto vertex = hooks.Find("41 B8 ?? ?? ?? ?? 48 8D 15 ?? ?? ?? ?? 48 8B C8 "
                                   "48 8B D8 E8 ?? ?? ?? ?? 48 8D 4B 40",
        0, "[MGS 1] GPU::gVertexBytecode");
    result.VertexMetadata = vertex + 19;
    result.VertexLayout = hooks.Find("49 8B 07 FF 50 58 49 8B 0E 48 85 C9", 3, "[MGS 1] GPU::gVertexLayout");
    result.VertexShader = hooks.Find("41 B8 ?? ?? ?? ?? 49 8B CF FF 50 60 48 89 9F A8 "
                                     "00 00 00",
        9, "[MGS 1] GPU::gVertexShader");

    const auto shaderSource = hooks.Find("48 8D 1D ?? ?? ?? ?? 41 BE 0A 00 00 00 44 8B 03 "
                                         "4C 8B CE 48 8B 0F",
        0, "[MGS 1] GPU::gShaderSource");

    if (!result.DitherPolygon || !result.DitherLine || !result.DitherAppend || !result.DitherPage) {
        return {};
    }
    if (!pixel || !vertex || !result.VertexLayout || !result.VertexShader || !shaderSource) {
        return {};
    }

    const auto pixels = PSXDither::Relative(hooks, pixel, 3, 7);
    const auto sourceBase = PSXDither::Relative(hooks, shaderSource, 3, 7);
    if (!pixels || !sourceBase) {
        return {};
    }

    const auto sources = sourceBase + 8;
    if (!hooks.Contains(pixels, 9 * 16) || !hooks.Contains(sources, 8 * 16)) {
        spdlog::debug("[MGS 1] [Dithering] Shader table outside image.");
        return {};
    }

    const auto base = reinterpret_cast<uintptr_t>(hooks.ModuleAddress());
    if (!pointerBase) {
        pointerBase = base;
    }
    const auto bytecode = [&](uintptr_t address, uint32_t size) -> std::string_view {
        if (size < 32 || !hooks.Contains(address, size)
            || std::memcmp(reinterpret_cast<void *>(address), "DXBC", 4) != 0) {
            spdlog::debug("[MGS 1] [Dithering] Invalid shader bytecode.");
            return {};
        }

        uint32_t containerSize;
        std::memcpy(&containerSize, reinterpret_cast<void *>(address + 24), sizeof(containerSize));
        if (containerSize != size) {
            spdlog::debug("[MGS 1] [Dithering] Shader bytecode size mismatch.");
            return {};
        }

        return { reinterpret_cast<const char *>(address), size };
    };

    uint32_t vertexSize;
    std::memcpy(&vertexSize, reinterpret_cast<void *>(vertex + 2), sizeof(vertexSize));
    const auto vertexCode = PSXDither::Relative(hooks, vertex + 6, 3, 7);
    if (!vertexCode) {
        return {};
    }
    result.Vertex = bytecode(vertexCode, vertexSize);
    if (result.Vertex.empty()) {
        return {};
    }

    for (size_t index = 0; index < result.Pixels.size(); ++index) {
        uintptr_t address;
        uint32_t size;
        std::memcpy(&address, reinterpret_cast<void *>(pixels + index * 16), sizeof(address));
        std::memcpy(&size, reinterpret_cast<void *>(pixels + index * 16 + 8), sizeof(size));
        if (address < pointerBase || address - pointerBase >= hooks.ModuleSize()) {
            spdlog::debug("[MGS 1] [Dithering] Shader pointer outside image.");
            return {};
        }

        result.Pixels[index] = bytecode(base + (address - pointerBase), size);
        if (result.Pixels[index].empty()) {
            return {};
        }
    }

    for (size_t index = 0; index < result.Sources.size(); ++index) {
        uintptr_t address;
        std::memcpy(&address, reinterpret_cast<void *>(sources + index * 16), sizeof(address));
        if (address < pointerBase || address - pointerBase >= hooks.ModuleSize()) {
            spdlog::debug("[MGS 1] [Dithering] Source pointer outside image.");
            return {};
        }

        result.Sources[index] = PSXDither::Source(hooks, base + (address - pointerBase));
        if (result.Sources[index].empty()) {
            return {};
        }
        if (!result.Sources[index].starts_with("#version 330 core")) {
            spdlog::debug("[MGS 1] [Dithering] Invalid GLSL source.");
            return {};
        }
    }

    return result;
}

void MGS1Dither::PrepareVertices(M2_VertexGPU_MGS1 *vertices, unsigned count, unsigned offset, bool enabled)
{
    for (unsigned index = 0; index < count; ++index) {
        if ((vertices[index].ColorAndControl & (3 << 24)) == 0) {
            continue;
        }
        if ((vertices[index].U < 0 || vertices[index].V < 0 || vertices[index].U >= 16384
                || vertices[index].V >= 16384)) {
            enabled = false;
        }
    }

    for (unsigned index = 0; index < count; ++index) {
        auto & vertex = vertices[index];
        vertex.ColorAndControl &= ~0x10000000;
        if (!enabled) {
            continue;
        }
        const bool textured = (vertex.ColorAndControl & (3 << 24)) != 0;
        vertex.ColorAndControl |= 0x10000000;
        vertex.U = static_cast<short>((textured ? vertex.U : 0) | ((offset & 3) << 14));
        vertex.V = static_cast<short>((textured ? vertex.V : 0) | (((offset >> 11) & 3) << 14));
    }
}

std::string MGS1Dither::VertexSource(float scale)
{
    auto source = std::string(Interface) + VertexBody;
    const auto literal = PSXDither::ScaleLiteral(scale);
    if (literal.empty()) {
        return {};
    }

    PSXDither::ReplaceOnce(source, "float2(input.position.xy) / 16.0 + float2(phase)",
        "float2(input.position.xy) / 16.0 * " + literal + " + float2(phase)");

    return source;
}

void MGS1Dither::ReplaceAll(std::string & source, std::string_view from, std::string_view to)
{
    size_t position = 0;
    while ((position = source.find(from, position)) != std::string::npos) {
        source.replace(position, from.size(), to);
        position += to.size();
    }
}

std::string MGS1Dither::PixelSource(std::string source, unsigned variant)
{
    const auto body = source.find(variant == 3 ? "const vec2 tex_size" : "void main(void)");
    if (body == std::string::npos) {
        spdlog::debug("[MGS 1] [Dithering] Pixel source body missing.");
        return {};
    }

    source.erase(0, body);
    ReplaceAll(source, "uvec", "uint");
    ReplaceAll(source, "vec", "float");
    ReplaceAll(source, "float4(0)", "float4(0, 0, 0, 0)");
    ReplaceAll(source, "const float2 tex_size", "static const float2 tex_size");
    ReplaceAll(source, "mix(", "lerp(");
    ReplaceAll(source, "fract(", "frac(");
    ReplaceAll(source, "col == float4(0.0, 0.0, 0.0, 1.0)", "all(col == float4(0.0, 0.0, 0.0, 1.0))");

    for (unsigned slot = 1; slot <= 6; ++slot) {
        const auto name = "binding_" + std::to_string(slot) + "_tex" + (slot == 1 ? "" : std::to_string(slot));
        const auto binding = "sam" + std::to_string(slot - 1);
        ReplaceAll(source, "texture(" + name + ",", binding + "Texture.Sample(" + binding + "Sampler,");
    }

    PSXDither::ReplaceOnce(source, PixelEntryReplacement.first, PixelEntryReplacement.second);
    for (const auto *field : { "f_Color", "f_TexCoord", "f_Clut", "f_Alpha", "i_TexRange" }) {
        ReplaceAll(source, field, std::string("input.") + field);
    }

    if (variant == 1) {
        PSXDither::ReplaceOnce(source, FlatPixelReplacement.first, FlatPixelReplacement.second);
    } else {
        PSXDither::ReplaceOnce(source, TexturedPixelReplacement.first, TexturedPixelReplacement.second);
    }

    const auto end = source.rfind('}');
    if (end == std::string::npos) {
        spdlog::debug("[MGS 1] [Dithering] Pixel source closing brace missing.");
        return {};
    }

    source.insert(end, "return o_Color;");

    std::string header = Interface;
    for (unsigned slot = 1; slot <= 6; ++slot) {
        const auto binding = "sam" + std::to_string(slot - 1);
        header += "Texture2D<float4> " + binding + "Texture : register(t" + std::to_string(slot - 1) + ");\n";
        header += "SamplerState " + binding + "Sampler : register(s" + std::to_string(slot - 1) + ");\n";
    }

    header += PixelDither;
    return header + source;
}

#ifdef _WIN64
thread_local MGS1Dither::PrimitiveState MGS1Dither::Primitive;

MGS1Dither::PrimitiveScope::PrimitiveScope(void *gpu, const unsigned *packet) : Previous(Primitive)
{
    auto *scene = *reinterpret_cast<M2_SceneGPU_MGS1 **>(static_cast<unsigned char *>(gpu) + 0x90);
    bool eligible = (scene->DrawMode & 0x200) && PSXDither::Eligible(*packet);
    Primitive = { scene, scene->DrawOffset, Dither.Active && scene->Type != 1 && eligible };
}

MGS1Dither::PrimitiveScope::~PrimitiveScope()
{
    Primitive = Previous;
}

int64_t MGS1Dither::DitherPolygon(void *gpu, const unsigned *packet)
{
    return WithPrimitive(
        gpu, packet, [&] { return M2Hook::GetInstance("mgs1_dither").Invoke<int64_t>(DitherPolygon, gpu, packet); });
}

int64_t MGS1Dither::DitherLine(void *gpu, const unsigned *packet)
{
    return WithPrimitive(
        gpu, packet, [&] { return M2Hook::GetInstance("mgs1_dither").Invoke<int64_t>(DitherLine, gpu, packet); });
}

int64_t MGS1Dither::DitherAppend(M2_SceneGPU_MGS1 *scene, const M2_VertexGPU_MGS1 *vertices, unsigned count)
{
    if (!Dither.Active || count > 6) {
        return M2Hook::GetInstance("mgs1_dither").Invoke<int64_t>(DitherAppend, scene, vertices, count);
    }
    std::array<M2_VertexGPU_MGS1, 6> buffer;
    memcpy(buffer.data(), vertices, count * sizeof(M2_VertexGPU_MGS1));
    PrepareVertices(buffer.data(), count, Primitive.Offset, Primitive.Owner == scene && Primitive.Enabled);
    return M2Hook::GetInstance("mgs1_dither").Invoke<int64_t>(DitherAppend, scene, buffer.data(), count);
}

void MGS1Dither::DitherPage(safetyhook::Context & ctx)
{
    const auto *scene = reinterpret_cast<const M2_SceneGPU_MGS1 *>(ctx.r15);
    if (Dither.Active && scene->Type != 1) {
        ctx.rax = (ctx.rax & ~0xFFFF) | PSXDither::MergeDrawMode(scene->DrawMode, static_cast<uint16_t>(ctx.rax));
    }
}

void MGS1Dither::DitherVertexBytes(safetyhook::Context & ctx)
{
    if (!Dither.Active) {
        return;
    }
    ctx.rdx = reinterpret_cast<uintptr_t>(Dither.VertexCode->GetBufferPointer());
    ctx.r8 = Dither.VertexCode->GetBufferSize();
}

void MGS1Dither::DitherVertexLayout(safetyhook::Context & ctx)
{
    if (!Dither.Active) {
        return;
    }
    ctx.r9 = reinterpret_cast<uintptr_t>(Dither.VertexCode->GetBufferPointer());
    *reinterpret_cast<size_t *>(ctx.rsp + 0x20) = Dither.VertexCode->GetBufferSize();
}

void MGS1Dither::DitherPixelBytes(safetyhook::Context & ctx)
{
    if (!Dither.Active) {
        return;
    }
    for (size_t index = 0; index < Dither.PixelCodes.size(); ++index) {
        if (ctx.rdx == reinterpret_cast<uintptr_t>(Dither.Pixels[index].data())
            && ctx.r8 == Dither.Pixels[index].size()) {
            ctx.rdx = reinterpret_cast<uintptr_t>(Dither.PixelCodes[index]->GetBufferPointer());
            ctx.r8 = Dither.PixelCodes[index]->GetBufferSize();
            return;
        }
    }
}

void MGS1Dither::Load()
{
    if (Dither.Active || !M2Config::bDithering) {
        return;
    }
    auto & hooks = M2Hook::GetInstance("mgs1_dither", GetModuleHandle(nullptr));
    HMODULE compiler = nullptr;

    try {
        const auto resolved = Resolve(hooks);
        if (!resolved) {
            throw std::runtime_error("the game's renderer was not recognized");
        }

        const auto & addresses = *resolved;
        Dither.Pixels = addresses.Pixels;

        compiler = LoadLibraryExA("d3dcompiler_47.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        const auto compile =
            compiler ? reinterpret_cast<decltype(&D3DCompile)>(GetProcAddress(compiler, "D3DCompile")) : nullptr;
        if (!compile) {
            throw std::runtime_error("the Direct3D shader compiler (d3dcompiler_47.dll) is unavailable");
        }

        for (unsigned stage = 0; stage <= 8; ++stage) {
            auto source = stage == 0 ? VertexSource(M2Config::fDitheringScale)
                                     : PixelSource(std::string(addresses.Sources[stage - 1]), stage - 1);

            if (source.empty()) {
                throw std::runtime_error("the game's shaders could not be adapted");
            }

            Microsoft::WRL::ComPtr<ID3DBlob> code, errors;
            const auto result = compile(source.data(), source.size(), nullptr, nullptr, nullptr, "main",
                stage == 0 ? "vs_5_0" : "ps_5_0", 0, 0, &code, &errors);

            if (FAILED(result)) {
                throw std::runtime_error(fmt::format("shader compilation failed ({})",
                    errors ? static_cast<const char *>(errors->GetBufferPointer()) : "no details"));
            }

            (stage == 0 ? Dither.VertexCode : Dither.PixelCodes[stage - 1]) = std::move(code);
        }
        if ((MGS1RenderCapture::PolygonEntry() != addresses.DitherPolygon
                && !hooks.Hook(
                    reinterpret_cast<void *>(addresses.DitherPolygon), DitherPolygon, "[MGS 1] GPU::DitherPolygon"))
            || (MGS1RenderCapture::LineEntry() != addresses.DitherLine
                && !hooks.Hook(reinterpret_cast<void *>(addresses.DitherLine), DitherLine, "[MGS 1] GPU::DitherLine"))
            || !hooks.Hook(
                reinterpret_cast<void *>(addresses.DitherAppend), DitherAppend, "[MGS 1] GPU::DitherAppend")) {
            throw std::runtime_error("could not hook the game's renderer");
        }

        const std::array<std::tuple<size_t, safetyhook::MidHookFn, std::string_view>, 5> sites = { {
            { addresses.DitherPage, DitherPage, "[MGS 1] GPU::DitherPage" },
            { addresses.PixelShader, DitherPixelBytes, "[MGS 1] GPU::gPixelShader" },
            { addresses.VertexMetadata, DitherVertexBytes, "[MGS 1] GPU::gVertexMetadata" },
            { addresses.VertexLayout, DitherVertexLayout, "[MGS 1] GPU::gVertexLayout" },
            { addresses.VertexShader, DitherVertexBytes, "[MGS 1] GPU::gVertexShader" },
        } };

        for (size_t index = 0; index < sites.size(); ++index) {
            if (!hooks.MidHook(reinterpret_cast<void *>(std::get<0>(sites[index])), std::get<1>(sites[index]),
                    std::get<2>(sites[index]).data())) {
                throw std::runtime_error("could not hook the game's renderer");
            }
        }

        Dither.Active = true;
        spdlog::info("[MGS 1] [Dithering] PSX dithering enabled.");
    }
    catch (const std::exception & error) {
        spdlog::error("[MGS 1] [Dithering] PSX dithering disabled: {}.",
            dynamic_cast<const std::runtime_error *>(&error) ? error.what() : "this game version is not supported");
        Dither.Active = false;
        hooks.ClearHooks();
        Dither.VertexCode.Reset();
        for (auto & code : Dither.PixelCodes) {
            code.Reset();
        }
        if (compiler) {
            FreeLibrary(compiler);
        }
    }
}
#endif

#ifndef _WIN64
void MGS1Dither::Load() {}
#endif
