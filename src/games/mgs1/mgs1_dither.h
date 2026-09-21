#pragma once

#include "m2fixbase.h"
#include "m2/psx.h"
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <atomic>
#include <d3dcompiler.h>
#include <wrl/client.h>

class M2Hook;

class MGS1Dither : public M2FixBase
{
public:
    static MGS1Dither & GetInstance()
    {
        static MGS1Dither instance;
        return instance;
    }

    static void LoadInstance() { GetInstance().Load(); }

    virtual void Load() override;

    struct Addresses
    {
        uintptr_t DitherPolygon;
        uintptr_t DitherLine;
        uintptr_t DitherAppend;
        uintptr_t DitherPage;
        uintptr_t PixelShader;
        uintptr_t VertexMetadata;
        uintptr_t VertexLayout;
        uintptr_t VertexShader;
        std::string_view Vertex;
        std::array<std::string_view, 9> Pixels;
        std::array<std::string_view, 8> Sources;
    };

    static std::optional<Addresses> Resolve(const M2Hook & hooks, uintptr_t pointerBase = 0);

    static void PrepareVertices(M2_VertexGPU_MGS1 *vertices, unsigned count, unsigned offset, bool enabled);

    static const char Interface[];
    static const char VertexBody[];
    static const char PixelDither[];

    static const std::pair<std::string_view, std::string_view> PixelEntryReplacement;
    static const std::pair<std::string_view, std::string_view> FlatPixelReplacement;
    static const std::pair<std::string_view, std::string_view> TexturedPixelReplacement;

    static std::string VertexSource(float scale = 1.0f);
    static std::string PixelSource(std::string source, unsigned variant);

    static void ReplaceAll(std::string & source, std::string_view from, std::string_view to);
#ifdef _WIN64
    template<class Emit>
    static decltype(auto) WithPrimitive(void *gpu, const unsigned *packet, Emit && emit)
    {
        PrimitiveScope scope(gpu, packet);
        return std::forward<Emit>(emit)();
    }
#endif

private:
#ifdef _WIN64
    struct DitherState
    {
        Microsoft::WRL::ComPtr<ID3DBlob> VertexCode;
        std::array<Microsoft::WRL::ComPtr<ID3DBlob>, 8> PixelCodes;
        std::array<std::string_view, 9> Pixels;
        std::atomic<bool> Active = false;
    };

    struct PrimitiveState
    {
        M2_SceneGPU_MGS1 *Owner = nullptr;
        unsigned Offset = 0;
        bool Enabled = false;
    };

    struct PrimitiveScope
    {
        PrimitiveState Previous;
        PrimitiveScope(void *gpu, const unsigned *packet);
        ~PrimitiveScope();
    };

    static thread_local PrimitiveState Primitive;
    static inline DitherState Dither;

    static int64_t DitherPolygon(void *gpu, const unsigned *packet);
    static int64_t DitherLine(void *gpu, const unsigned *packet);
    static int64_t DitherAppend(M2_SceneGPU_MGS1 *scene, const M2_VertexGPU_MGS1 *vertices, unsigned count);
    static void DitherPage(safetyhook::Context & ctx);
    static void DitherVertexBytes(safetyhook::Context & ctx);
    static void DitherVertexLayout(safetyhook::Context & ctx);
    static void DitherPixelBytes(safetyhook::Context & ctx);
#endif
};
