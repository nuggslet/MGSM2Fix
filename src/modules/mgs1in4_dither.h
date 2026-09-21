#pragma once

#include "m2fixbase.h"
#include "m2/psx.h"
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <atomic>
#include <d3dcompiler.h>
#include <wrl/client.h>

class M2Hook;

class MGS1in4Dither : public M2FixBase
{
public:
    static MGS1in4Dither & GetInstance()
    {
        static MGS1in4Dither instance;
        return instance;
    }

    static void LoadInstance()
    {
        GetInstance().Load();
    }

    virtual void Load() override;

    struct Addresses
    {
        uintptr_t DitherPolygon;
        uintptr_t DitherLine;
        uintptr_t DitherPage;
        uintptr_t SupplyShader;
        std::string_view Vertex;
        std::string_view Pixel;
    };

    static Addresses Resolve(const M2Hook &hooks);

    static const std::pair<std::string_view, std::string_view> InterpolantsReplacement;
    static const std::pair<std::string_view, std::string_view> VertexDitherReplacement;
    static const std::pair<std::string_view, std::string_view> PixelDitherReplacement;

    static void PrepareShaders(std::string &vertex, std::string &pixel, float scale = 1.0f);

private:
#ifdef _WIN64
    struct DitherState
    {
        Microsoft::WRL::ComPtr<ID3DBlob> VertexCode;
        Microsoft::WRL::ComPtr<ID3DBlob> PixelCode;
        std::string_view VertexSource;
        std::string_view PixelSource;
        uintptr_t ShaderCompileResumeAddress = 0;
        std::atomic<bool> Active = false;
    };
    static inline DitherState Dither;

    static void MarkVertices(M2_SceneGPU_MGS1in4 *scene, unsigned first, unsigned drawOffset, bool enabled);
    static void DitherPolygon(M2_SceneGPU_MGS1in4 *scene, const unsigned *packet, int gouraud, int textured, int count);
    static void DitherLine(M2_SceneGPU_MGS1in4 *scene, const unsigned *packet, int count, int gouraud);
    static void DitherPage(safetyhook::Context &ctx);
    static void SupplyShader(safetyhook::Context &ctx);
#endif
};
