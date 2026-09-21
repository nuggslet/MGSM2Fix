#pragma once

#include "m2fixbase.h"
#include <span>
#include <d3d11.h>
#include "dx11_callbacks.h"
#include "mgs1_hud_mapping.h"

struct M2_EmuGPU_MGS1;
struct M2_SceneGPU_MGS1;
struct M2_BufferGPU_MGS1;
struct ID3D11DeviceContext;

namespace MGS1HUDCommon
{
    struct Range;
}

namespace MGS1HUDRadar
{
    struct Clip;
}

class MGS1HUD : public M2FixBase
{
public:
    static MGS1HUD & GetInstance()
    {
        static MGS1HUD instance;
        return instance;
    }

    static void LoadInstance() { GetInstance().Load(); }

    virtual void Load() override;
    static void CaptureDraw(
        ID3D11DeviceContext *context, unsigned count, unsigned start, bool indexed = false, int base = 0);
#ifdef _WIN64
    static std::vector<MGS1HUDMapping::Tag> CopyTags(const M2_BufferGPU_MGS1 *vertices);
    static void BindTags(M2_BufferGPU_MGS1 & vertices, std::span<const MGS1HUDMapping::Tag> tags);
    static bool HasSubmissionHook() { return SubmissionHook; }
    static bool RenderDraw(ID3D11DeviceContext *context, unsigned count, unsigned start);
    static bool RenderIndexed(ID3D11DeviceContext *context, unsigned count, unsigned start, int base);
#endif

private:
    static inline bool Active = false;
#ifdef _WIN64
    static inline bool SubmissionHook = false;
    static void RecordQuadUnmap(ID3D11DeviceContext *context, ID3D11Resource *resource);
    static void BufferCreated(const D3D11_BUFFER_DESC *desc, const D3D11_SUBRESOURCE_DATA *data, ID3D11Buffer *buffer);
    static void Clearing(ID3D11DeviceContext *context, ID3D11RenderTargetView *view, const FLOAT *color);
    static void Copied(ID3D11DeviceContext *context, const DX11Callbacks::Copy & copy);
    static int64_t Submit(void *hal, void **arguments);
    static int64_t Execute(void *commands, unsigned start);
    static void NativeCopy(safetyhook::Context & ctx);
    static void StagingCopy(safetyhook::Context & ctx);
    static void RecordMap(ID3D11DeviceContext *context, ID3D11Resource *resource, UINT subresource, D3D11_MAP type,
        const D3D11_MAPPED_SUBRESOURCE *mapped);
    static void RecordUnmap(ID3D11DeviceContext *context, ID3D11Resource *resource);
    static void RecordUpdateSubresource(ID3D11DeviceContext *context, ID3D11Resource *resource, UINT subresource,
        const D3D11_BOX *box, const void *source);
    static void RegisterGroup(const char *kind, M2_SceneGPU_MGS1 *scene, std::span<const MGS1HUDCommon::Range> ranges,
        int anchor, double scale, std::span<const MGS1HUDRadar::Clip> clips = {});
    static int64_t WriteGP0(M2_EmuGPU_MGS1 *gpu, unsigned word);
    static void TrackRadar(safetyhook::Context & ctx);
    static void CollectRadar(safetyhook::Context & ctx);
    static void CommitRadar();
    static void TrackLife(safetyhook::Context & ctx);
    static void CollectLife(safetyhook::Context & ctx);
    static void CommitLife();
    static void TrackSubtitles(safetyhook::Context & ctx);
    static void CollectSubtitles(safetyhook::Context & ctx);
    static void CommitSubtitles();
    static void TrackMenuDescription(safetyhook::Context & ctx);
    static void CollectMenuDescription(safetyhook::Context & ctx);
    static void CommitMenuDescription();
    static void TrackPanels(safetyhook::Context & ctx);
    static void CollectPanels(safetyhook::Context & ctx);
    static void CommitPanels();
    static void CaptureGP0(safetyhook::Context & ctx);
#endif
};