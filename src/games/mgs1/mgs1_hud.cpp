#include "mgs1_hud.h"
#include "m2fix.h"
#include "mgs1_hud_common.h"
#include "mgs1_hud_radar.h"
#include "mgs1_hud_bar.h"
#include "mgs1_hud_panel.h"
#include "mgs1_hud_subtitle.h"
#include "mgs1_hud_mapping.h"
#include "mgs1_hud_psx.h"
#include "mgs1_render_capture.h"
#include <algorithm>
#include <atomic>
#include <unordered_map>
#include <unordered_set>
#include "dx11.h"

#ifdef _WIN64
#include "mgs1_hud_group.h"
#include "mgs1_hud_capture.h"

// Packet classifiers identify HUD geometry; submission mapping carries those identities
// into D3D draws. SD replay increases recognized HUD density while retaining native world rendering.
namespace
{
    struct MappedBuffer
    {
        ID3D11DeviceContext *Context = nullptr;
        ID3D11Resource *Resource = nullptr;
        const void *Data = nullptr;
        unsigned Bytes = 0;
    };

    struct SubmissionMapping
    {
        MGS1HUDGroup::PendingGroups Groups;
        MGS1HUDMapping::Submission Binding;
        uint64_t Generation = 0;
        bool Active = false;
        std::vector<MappedBuffer> Maps;
        MappedBuffer Upload;
        MGS1HUDMapping::Upload UploadRange;
        const char *UploadKind = nullptr;
        bool Ready = false;
        uintptr_t CommandBuffer = 0;

        void End()
        {
            Binding.End();
            Maps.clear();
            Upload = {};
            UploadRange = {};
            UploadKind = nullptr;
            Ready = false;
            CommandBuffer = 0;
            Active = false;
        }
    };

    thread_local SubmissionMapping Mapping;
    thread_local uintptr_t Executing = 0;

    struct QueuedSubmission
    {
        SubmissionMapping State;
        Microsoft::WRL::ComPtr<ID3D11Resource> Resource;
        MGS1HUDMapping::CommandSnapshot Commands;
    };

    std::mutex QueueMutex;
    std::unordered_map<uintptr_t, QueuedSubmission> Queued;
    std::unordered_set<uintptr_t> AmbiguousQueues;
    std::atomic<uint64_t> NextGeneration = 0;
    thread_local MGS1HUDPSX::Scenes QualityScenes;
    thread_local MGS1HUDPSX::QuadUploads Quads;
    thread_local bool InternalDraw = false;
    thread_local bool QualityBlocked = false;
    thread_local bool QualityDisabled = false;
    thread_local std::unordered_set<std::string> QualityWarnings;

    bool QualityEnabled()
    {
        return M2Config::bInternalWidescreenHUD && M2Fix::Game() == M2FixGame::MGS1;
    }

    struct InternalScope
    {
        bool Previous = InternalDraw;

        InternalScope() { InternalDraw = true; }

        ~InternalScope() { InternalDraw = Previous; }
    };

    void DiscardScene(MGS1HUDPSX::Renderer & quality, const char *reason, HRESULT result = S_FALSE)
    {
        quality.ResetFrame();
        if (QualityWarnings.emplace(reason).second) {
            spdlog::warn("[MGS 1] [HUD] [PSX] Skipped for this scene: {} (HRESULT 0x{:08X}). The original HUD is shown.", reason,
                static_cast<unsigned>(result));
        }
    }

    void RejectQuality(const char *reason, HRESULT result = S_FALSE)
    {
        if (auto *quality = QualityScenes.Native()) {
            DiscardScene(*quality, reason, result);
        }
        QualityBlocked = true;
    }

    bool IsQuad(ID3D11Resource *resource)
    {
        D3D11_RESOURCE_DIMENSION dimension;
        resource->GetType(&dimension);
        if (dimension != D3D11_RESOURCE_DIMENSION_BUFFER) {
            return false;
        }
        D3D11_BUFFER_DESC desc {};
        static_cast<ID3D11Buffer *>(resource)->GetDesc(&desc);
        return desc.ByteWidth == sizeof(MGS1HUDPSX::Quad) && (desc.BindFlags & D3D11_BIND_VERTEX_BUFFER);
    }

    void ResourceWritten(ID3D11Resource *resource)
    {
        if (InternalDraw || !QualityEnabled() || !resource) {
            return;
        }
        auto *quality = QualityScenes.Native();
        if (quality && quality->Active() && resource == quality->Source()) {
            RejectQuality("external resource write overwrites the native scene");
        }
        QualityScenes.Written(resource);
    }

    void TargetWritten(ID3D11DeviceContext *context)
    {
        Microsoft::WRL::ComPtr<ID3D11RenderTargetView> target;
        context->OMGetRenderTargets(1, target.GetAddressOf(), nullptr);
        Microsoft::WRL::ComPtr<ID3D11Resource> resource;
        if (target) {
            target->GetResource(resource.GetAddressOf());
        }
        ResourceWritten(resource.Get());
    }

    std::pair<MGS1HUDPSX::Renderer *, unsigned> SampledScene(ID3D11DeviceContext *context, bool presentation)
    {
        std::array<ID3D11ShaderResourceView *, 8> views {};
        context->PSGetShaderResources(0, static_cast<unsigned>(views.size()), views.data());
        MGS1HUDPSX::Renderer *found = nullptr;
        unsigned foundSlot = 0, matches = 0;
        for (unsigned slot = 0; slot < views.size(); ++slot) {
            if (!views[slot]) {
                continue;
            }
            Microsoft::WRL::ComPtr<ID3D11Resource> input;
            views[slot]->GetResource(input.GetAddressOf());
            auto *owner =
                presentation ? QualityScenes.FindPresentation(input.Get()) : QualityScenes.FindSource(input.Get());
            if (owner) {
                found = owner;
                foundSlot = slot;
                ++matches;
            }
            views[slot]->Release();
        }
        return { matches == 1 ? found : nullptr, foundSlot };
    }

    bool FullPresentationCopy(ID3D11Resource *destination, ID3D11Resource *source, bool full)
    {
        if (InternalDraw || !QualityEnabled() || !full || !destination || !source || destination == source
            || !QualityScenes.FindPresentation(source)) {
            return false;
        }
        Microsoft::WRL::ComPtr<ID3D11Texture2D> input, output;
        if (FAILED(source->QueryInterface(IID_PPV_ARGS(input.GetAddressOf())))
            || FAILED(destination->QueryInterface(IID_PPV_ARGS(output.GetAddressOf())))) {
            return false;
        }
        D3D11_TEXTURE2D_DESC left {}, right {};
        input->GetDesc(&left);
        output->GetDesc(&right);
        return left.Width == 320 && left.Height == QualityScenes.FindPresentation(source)->NativeHeight()
            && left.Format == DXGI_FORMAT_B8G8R8A8_UNORM && left.MipLevels == 1 && left.ArraySize == 1
            && left.SampleDesc.Count == 1 && right.Width == left.Width && right.Height == left.Height
            && right.Format == left.Format && right.MipLevels == 1 && right.ArraySize == 1
            && right.SampleDesc.Count == 1;
    }
} // namespace

bool MGS1HUD::RenderDraw(ID3D11DeviceContext *context, unsigned count, unsigned start)
{
    if (InternalDraw || !QualityEnabled() || QualityDisabled) {
        return false;
    }
    if (Mapping.Active) {
        if (QualityBlocked) {
            TargetWritten(context);
            return false;
        }
        auto *quality = QualityScenes.Native();
        const bool active = quality && quality->Active();
        Microsoft::WRL::ComPtr<ID3D11Buffer> vertices;
        unsigned stride = 0, offset = 0;
        context->IAGetVertexBuffers(0, 1, vertices.GetAddressOf(), &stride, &offset);
        if (!Mapping.Ready || Mapping.Upload.Context != context || vertices.Get() != Mapping.Upload.Resource) {
            if (active) {
                RejectQuality("unmapped draw after the HUD began");
            }
            TargetWritten(context);
            return false;
        }
        const auto spans =
            Mapping.Binding.SplitUpload(Mapping.Generation, Mapping.UploadRange, stride, offset, start, count);
        if (!spans) {
            if (active) {
                RejectQuality("draw outside the verified upload");
            }
            TargetWritten(context);
            return false;
        }
        const auto plan = MGS1HUDPSX::DrawPlan(*spans);
        if (plan.Type == MGS1HUDPSX::Kind::World && !active) {
            TargetWritten(context);
            return false;
        }
        if (plan.Type == MGS1HUDPSX::Kind::Unsupported) {
            RejectQuality("mixed-resolution boundary splits a triangle");
            return false;
        }
        D3D11_PRIMITIVE_TOPOLOGY topology;
        context->IAGetPrimitiveTopology(&topology);
        D3D11_VIEWPORT viewport {};
        unsigned viewportCount = 1;
        context->RSGetViewports(&viewportCount, &viewport);
        if (viewportCount != 1 || viewport.Width != 320 || (viewport.Height != 240 && viewport.Height != 256)
            || (active && viewport.Height != quality->NativeHeight())) {
            if (active) {
                RejectQuality("viewport changed during the HUD");
            }
            return false;
        }
        if (topology != D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST) {
            RejectQuality("unsupported native HUD topology");
            return false;
        }
        InternalScope internal;
        if (!active) {
            Microsoft::WRL::ComPtr<ID3D11RenderTargetView> target;
            context->OMGetRenderTargets(1, target.GetAddressOf(), nullptr);
            Microsoft::WRL::ComPtr<ID3D11Resource> resource;
            if (target) {
                target->GetResource(resource.GetAddressOf());
            }
            if (!resource) {
                RejectQuality("missing native render target");
                return false;
            }
            quality = &QualityScenes.Select(resource.Get());
            Microsoft::WRL::ComPtr<ID3D11Device> device;
            context->GetDevice(device.GetAddressOf());
            {
                HMODULE compiler = LoadLibraryExA("d3dcompiler_47.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
                const auto compile = compiler
                    ? reinterpret_cast<decltype(&D3DCompile)>(GetProcAddress(compiler, "D3DCompile"))
                    : nullptr;
                const HRESULT result = compile
                    ? quality->Initialize(device.Get(), compile, static_cast<unsigned>(viewport.Height))
                    : HRESULT_FROM_WIN32(ERROR_MOD_NOT_FOUND);
                if (compiler) {
                    FreeLibrary(compiler);
                }
                if (FAILED(result)) {
                    spdlog::error("[MGS 1] [HUD] [PSX] Initialization failed (HRESULT 0x{:08X}): {}. The original HUD is shown.",
                        static_cast<unsigned>(result), quality->LastError());
                    QualityDisabled = true;
                    return false;
                }
            }
        }
        bool begun = active;
        unsigned consumed = 0;
        for (const auto & run : plan.Runs) {
            const unsigned first = start + consumed;
            if (!begun && !run.Group) {
                context->Draw(run.Count, first);
                consumed += run.Count;
                continue;
            }
            if (!begun) {
                const HRESULT result = quality->Begin(context);
                if (result != S_OK) {
                    RejectQuality("unsupported native render target or viewport", result);
                    context->Draw(count - consumed, first);
                    return true;
                }
                begun = true;
                MGS1HUDCapture::DensityBegin(Mapping.Generation, *quality);
            }
            const HRESULT result = run.Group ? quality->Replay(context, run.Count, first)
                                             : quality->ReplayNative(context, run.Count, first);
            MGS1HUDCapture::DensityReplay(result, run.Group.has_value(), Mapping.Generation, first, run.Count);
            if (result != S_OK) {
                RejectQuality("unsupported mixed-resolution replay state", result);
                context->Draw(count - consumed, first);
                return true;
            }
            context->Draw(run.Count, first);
            consumed += run.Count;
        }
        return true;
    }
    const auto [presented, presentationSlot] = SampledScene(context, true);
    if (presented) {
        Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> original;
        context->PSGetShaderResources(presentationSlot, 1, original.GetAddressOf());
        auto *replacement = presented->PresentationView();
        InternalScope internal;
        context->PSSetShaderResources(presentationSlot, 1, &replacement);
        context->Draw(count, start);
        auto *restore = original.Get();
        context->PSSetShaderResources(presentationSlot, 1, &restore);
        MGS1HUDCapture::Presentation();
        return true;
    }
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> target;
    context->OMGetRenderTargets(1, target.GetAddressOf(), nullptr);
    Microsoft::WRL::ComPtr<ID3D11Resource> destination;
    if (target) {
        target->GetResource(destination.GetAddressOf());
    }
    const auto [quality, resolveSlot] = SampledScene(context, false);
    if (quality) {
        Microsoft::WRL::ComPtr<ID3D11Texture2D> output;
        D3D11_TEXTURE2D_DESC desc {};
        if (destination && SUCCEEDED(destination.As(&output))) {
            output->GetDesc(&desc);
        }
        if (desc.Width != 320 || desc.Height != quality->NativeHeight() || desc.Format != DXGI_FORMAT_B8G8R8A8_UNORM) {
            ResourceWritten(destination.Get());
            return false;
        }
        Microsoft::WRL::ComPtr<ID3D11Buffer> buffer;
        unsigned stride = 0, offset = 0;
        context->IAGetVertexBuffers(0, 1, buffer.GetAddressOf(), &stride, &offset);
        const auto *quad = Quads.Find(buffer.Get());
        if (count != 4 || start || stride != sizeof(MGS1HUDPSX::Vertex) || offset || !quad) {
            DiscardScene(*quality, "unverified scene resolve quad");
            MGS1HUDCapture::UnverifiedResolve();
            return false;
        }
        InternalScope internal;
        const HRESULT result = quality->Resolve(context, resolveSlot, *quad);
        MGS1HUDCapture::Resolve(result, *quality, destination.Get(), *quad);
        if (result == S_OK) {
            QualityScenes.Resolved(destination.Get(), *quality);
        } else {
            const auto reason = quality->LastError();
            DiscardScene(*quality, "unsupported scene resolve state", result);
            if (QualityWarnings.emplace(reason).second) {
                spdlog::debug("[MGS 1] [HUD] [PSX] Resolve rejected: {}.", reason);
            }
        }
    } else {
        ResourceWritten(destination.Get());
    }
    return false;
}

bool MGS1HUD::RenderIndexed(ID3D11DeviceContext *context, unsigned count, unsigned start, int base)
{
    if (InternalDraw || !QualityEnabled() || QualityDisabled) {
        return false;
    }
    if (Mapping.Active) {
        RejectQuality("indexed draw inside the native HUD pass");
        return false;
    }
    const auto [quality, slot] = SampledScene(context, true);
    if (!quality) {
        Microsoft::WRL::ComPtr<ID3D11RenderTargetView> target;
        context->OMGetRenderTargets(1, target.GetAddressOf(), nullptr);
        Microsoft::WRL::ComPtr<ID3D11Resource> destination;
        if (target) {
            target->GetResource(destination.GetAddressOf());
        }
        ResourceWritten(destination.Get());
        return false;
    }
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> original;
    context->PSGetShaderResources(slot, 1, original.GetAddressOf());
    auto *replacement = quality->PresentationView();
    InternalScope internal;
    context->PSSetShaderResources(slot, 1, &replacement);
    context->DrawIndexed(count, start, base);
    auto *restore = original.Get();
    context->PSSetShaderResources(slot, 1, &restore);
    MGS1HUDCapture::Presentation(true);
    return true;
}

void MGS1HUD::BufferCreated(const D3D11_BUFFER_DESC *desc, const D3D11_SUBRESOURCE_DATA *data, ID3D11Buffer *buffer)
{
    if (!InternalDraw && QualityEnabled() && buffer && desc && data && desc->ByteWidth == sizeof(MGS1HUDPSX::Quad)
        && (desc->BindFlags & D3D11_BIND_VERTEX_BUFFER)) {
        Quads.Record(buffer, data->pSysMem);
    }
}

void MGS1HUD::Clearing(ID3D11DeviceContext *, ID3D11RenderTargetView *view, const FLOAT *)
{
    if (view) {
        Microsoft::WRL::ComPtr<ID3D11Resource> resource;
        view->GetResource(resource.GetAddressOf());
        ResourceWritten(resource.Get());
    }
}

void MGS1HUD::Copied(ID3D11DeviceContext *context, const DX11Callbacks::Copy & copy)
{
    auto *destination = copy.Destination;
    auto *source = copy.Source;
    const auto *presentation = QualityScenes.FindPresentation(source);
    const auto *box = copy.Box;
    const bool full = copy.WholeResource
        || (!copy.DestinationSubresource && !copy.SourceSubresource && !copy.X && !copy.Y && !copy.Z
            && (!box
                || (presentation && !box->left && !box->top && !box->front && box->right == 320
                    && box->bottom == presentation->NativeHeight() && box->back == 1)));
    const bool propagate =
        context->GetType() == D3D11_DEVICE_CONTEXT_IMMEDIATE && FullPresentationCopy(destination, source, full);
    ResourceWritten(destination);
    if (!InternalDraw && QualityEnabled() && IsQuad(destination)) {
        Quads.Forget(destination);
    }
    if (propagate) {
        QualityScenes.Copied(destination, source);
        MGS1HUDCapture::PresentationCopy(source, destination);
    }
}

int64_t MGS1HUD::Submit(void *hal, void **arguments)
{
    MGS1RenderCapture::BeforeHAL(arguments);
    auto & hooks = M2Hook::GetInstance("mgs1_hud");
    if (QualityEnabled()) {
        QualityScenes.EndSubmission();
        QualityBlocked = false;
    }
    if (!arguments) {
        Mapping.End();
        Mapping.Groups.Clear();
        return hooks.Invoke<int64_t>(Submit, hal, arguments);
    }
    if (Mapping.Active) {
        Mapping.End();
        Mapping.Groups.Clear();
        return hooks.Invoke<int64_t>(Submit, hal, arguments);
    }
    auto *vertices = static_cast<M2_BufferGPU_MGS1 *>(arguments[4]);
    const auto tags = Mapping.Groups.Take(vertices);
    if (vertices && vertices->Data && vertices->Length <= vertices->Capacity && !tags.empty()) {
        Mapping.Generation = ++NextGeneration;
        Mapping.Active = Mapping.Binding.Begin(
            Mapping.Generation, reinterpret_cast<uintptr_t>(vertices->Data), vertices->Length, tags);
        if (arguments[0]) {
            Mapping.CommandBuffer = reinterpret_cast<uintptr_t>(*static_cast<void **>(arguments[0]));
        }
    }

    struct Scope
    {
        ~Scope() { Mapping.End(); }
    } scope;

    const auto result = hooks.Invoke<int64_t>(Submit, hal, arguments);
    if (Mapping.Active && Mapping.CommandBuffer) {
        const auto *storage = reinterpret_cast<const M2_RenderCommandStorage_MGS1 *>(Mapping.CommandBuffer);
        const MGS1HUDMapping::CommandSnapshot snapshot(storage);
        const char *status = "queued";
        {
            std::lock_guard lock(QueueMutex);
            if (Queued.contains(Mapping.CommandBuffer)) {
                Queued.erase(Mapping.CommandBuffer);
                AmbiguousQueues.insert(Mapping.CommandBuffer);
                status = "duplicate_submission";
            } else if (AmbiguousQueues.contains(Mapping.CommandBuffer)) {
                status = "ambiguous_command_buffer";
            } else if (Queued.size() >= 64) {
                status = "queue_limit";
            } else {
                QueuedSubmission queued { Mapping, Mapping.Upload.Resource, snapshot };
                Queued.emplace(Mapping.CommandBuffer, std::move(queued));
            }
        }
        MGS1HUDCapture::Submission(status, Mapping.Generation, snapshot);
    }
    return result;
}

std::vector<MGS1HUDMapping::Tag> MGS1HUD::CopyTags(const M2_BufferGPU_MGS1 *vertices)
{
    return Mapping.Groups.Copy(vertices);
}

void MGS1HUD::BindTags(M2_BufferGPU_MGS1 & vertices, std::span<const MGS1HUDMapping::Tag> tags)
{
    Mapping.Groups.Replace(vertices, tags);
}

int64_t MGS1HUD::Execute(void *commands, unsigned start)
{
    auto & hooks = M2Hook::GetInstance("mgs1_hud");
    const uintptr_t owner = reinterpret_cast<uintptr_t>(commands);
    if (Executing == owner && owner) {
        return hooks.Invoke<int64_t>(Execute, commands, start);
    }
    // Native execution receives a context, not the command-storage object used at submission.
    const auto *execution = static_cast<const M2_RenderExecution_MGS1 *>(commands);
    const auto *storage = execution ? execution->Storage : nullptr;
    const uintptr_t commandBuffer = reinterpret_cast<uintptr_t>(storage);
    QueuedSubmission queued;
    bool foundQueue = false;
    bool ambiguous = false;
    {
        std::lock_guard lock(QueueMutex);
        ambiguous = AmbiguousQueues.erase(commandBuffer) != 0;
        if (const auto found = Queued.find(commandBuffer); found != Queued.end()) {
            foundQueue = true;
            queued = std::move(found->second);
            Queued.erase(found);
        }
    }
    auto previous = std::move(Mapping);
    const uintptr_t previousOwner = Executing;
    Mapping = std::move(queued.State);
    Executing = owner;
    const bool matches = queued.Commands.Matches(storage);
    const char *status = previousOwner ? "nested_execution"
        : !foundQueue                  ? (ambiguous ? "ambiguous_command_buffer" : "unmatched_command_buffer")
        : !matches                     ? "changed_commands"
        : !Mapping.Active              ? "inactive_submission"
                                       : "matched";
    if (previousOwner || !matches) {
        Mapping.End();
    }
    const MGS1HUDMapping::CommandSnapshot actual(storage);
    MGS1HUDCapture::Execution(
        status, owner, commandBuffer, Mapping.Generation, start, queued.Commands, actual, Mapping.Active);

    struct Scope
    {
        SubmissionMapping & Previous;
        uintptr_t Owner;

        ~Scope()
        {
            Mapping.End();
            Mapping = std::move(Previous);
            Executing = Owner;
        }
    } scope { previous, previousOwner };

    return hooks.Invoke<int64_t>(Execute, commands, start);
}

void MGS1HUD::RecordMap(ID3D11DeviceContext *context, ID3D11Resource *resource, UINT subresource, D3D11_MAP type,
    const D3D11_MAPPED_SUBRESOURCE *mapped)
{
    if (InternalDraw) {
        return;
    }
    if (type != D3D11_MAP_READ && !subresource) {
        ResourceWritten(resource);
    }
    if (QualityEnabled() && resource && !subresource && type != D3D11_MAP_READ && mapped && mapped->pData
        && IsQuad(resource)) {
        Quads.Mapped(context, resource, mapped->pData);
    }
    if (resource) {
        std::lock_guard lock(QueueMutex);
        std::erase_if(Queued, [resource](const auto & entry) { return entry.second.Resource.Get() == resource; });
    }
    if (!Mapping.Active || !resource || subresource || !mapped || !mapped->pData) {
        return;
    }
    std::erase_if(Mapping.Maps,
        [context, resource](const auto & entry) { return entry.Context == context && entry.Resource == resource; });
    if (Mapping.Upload.Context == context && Mapping.Upload.Resource == resource) {
        Mapping.Upload = {};
        Mapping.Ready = false;
    }
    if (type == D3D11_MAP_READ) {
        return;
    }
    D3D11_RESOURCE_DIMENSION dimension;
    resource->GetType(&dimension);
    if (dimension != D3D11_RESOURCE_DIMENSION_BUFFER) {
        return;
    }
    D3D11_BUFFER_DESC desc {};
    static_cast<ID3D11Buffer *>(resource)->GetDesc(&desc);
    if (!(desc.BindFlags & D3D11_BIND_VERTEX_BUFFER)) {
        return;
    }
    Mapping.Maps.push_back({ context, resource, mapped->pData, desc.ByteWidth });
}

void MGS1HUD::RecordUnmap(ID3D11DeviceContext *context, ID3D11Resource *resource)
{
    if (Mapping.Active && Mapping.Upload.Context == context && Mapping.Upload.Resource == resource) {
        Mapping.Ready = true;
    }
    std::erase_if(Mapping.Maps,
        [context, resource](const auto & entry) { return entry.Context == context && entry.Resource == resource; });
}

void MGS1HUD::RecordQuadUnmap(ID3D11DeviceContext *context, ID3D11Resource *resource)
{
    if (!InternalDraw && QualityEnabled()) {
        Quads.Unmapping(context, resource);
    }
}

void MGS1HUD::RecordUpdateSubresource(
    ID3D11DeviceContext *context, ID3D11Resource *resource, UINT subresource, const D3D11_BOX *box, const void *source)
{
    if (InternalDraw) {
        return;
    }
    if (!resource || subresource) {
        return;
    }
    ResourceWritten(resource);
    if (QualityEnabled() && IsQuad(resource)) {
        if (!box
            || (box->left == 0 && box->right == sizeof(MGS1HUDPSX::Quad) && box->top == 0 && box->bottom == 1
                && box->front == 0 && box->back == 1)) {
            Quads.Record(resource, source);
        } else {
            Quads.Forget(resource);
        }
    }
    {
        std::lock_guard lock(QueueMutex);
        std::erase_if(Queued, [resource](const auto & entry) { return entry.second.Resource.Get() == resource; });
    }
    if (!Mapping.Active && !MGS1HUDCapture::Recording()) {
        return;
    }
    if (Mapping.Upload.Resource == resource) {
        Mapping.Upload = {};
        Mapping.Ready = false;
    }
    D3D11_RESOURCE_DIMENSION dimension;
    resource->GetType(&dimension);
    if (dimension != D3D11_RESOURCE_DIMENSION_BUFFER) {
        return;
    }
    D3D11_BUFFER_DESC desc {};
    static_cast<ID3D11Buffer *>(resource)->GetDesc(&desc);
    if (!(desc.BindFlags & D3D11_BIND_VERTEX_BUFFER)) {
        return;
    }
    const bool validSource = source && (!box || (!box->top && !box->front && box->bottom == 1 && box->back == 1));
    const unsigned left = box ? box->left : 0;
    const unsigned right = box ? box->right : desc.ByteWidth;
    const auto upload = validSource ? Mapping.Binding.MatchStagingUpload(Mapping.Generation,
                                          reinterpret_cast<uintptr_t>(source), desc.ByteWidth, left, right)
                                    : std::optional<MGS1HUDMapping::Upload> {};
    if (upload) {
        Mapping.Upload = { context, resource, source, desc.ByteWidth };
        Mapping.UploadRange = *upload;
        Mapping.UploadKind = "UpdateSubresource";
        Mapping.Ready = true;
    }
    MGS1HUDCapture::Updated(Mapping, context, resource, source, desc.ByteWidth, left, right, validSource, upload);
}

void MGS1HUD::StagingCopy(safetyhook::Context & ctx)
{
    if (!Mapping.Active) {
        return;
    }
    const auto range =
        Mapping.Binding.RecordStagingCopy(Mapping.Generation, ctx.rdx, ctx.rcx, static_cast<size_t>(ctx.r8));
    if (range) {
        Mapping.Upload = {};
        Mapping.Ready = false;
    }
    MGS1HUDCapture::StagingCopy(Mapping.Generation, Mapping.CommandBuffer, ctx.rdx, ctx.rcx, ctx.r8, range);
}

void MGS1HUD::NativeCopy(safetyhook::Context & ctx)
{
    if (!Mapping.Active) {
        return;
    }
    Mapping.Upload = {};
    Mapping.Ready = false;
    const auto start = Mapping.Binding.MatchUpload(Mapping.Generation, ctx.rdx, static_cast<size_t>(ctx.r8));
    Mapping.Binding.RecordCopy(Mapping.Generation, ctx.rdx, ctx.rcx, static_cast<size_t>(ctx.r8));
    if (!start) {
        return;
    }
    const MappedBuffer *match = nullptr;
    for (const auto & entry : Mapping.Maps) {
        if (reinterpret_cast<uintptr_t>(entry.Data) != ctx.rcx || ctx.r8 > entry.Bytes) {
            continue;
        }
        if (match) {
            return;
        }
        match = &entry;
    }
    if (match) {
        Mapping.Upload = *match;
        Mapping.UploadRange = { *start, static_cast<unsigned>(ctx.r8 / 20), 0 };
        Mapping.UploadKind = "Map";
    }
    MGS1HUDCapture::NativeCopy(Mapping.Generation, Mapping.CommandBuffer, ctx.rdx, ctx.rcx, ctx.r8, match, *start);
}

void MGS1HUD::CaptureDraw(ID3D11DeviceContext *context, unsigned count, unsigned start, bool indexed, int base)
{
    if (InternalDraw) {
        return;
    }
    if (!M2Config::bHUDCapture || M2Fix::Game() != M2FixGame::MGS1) {
        return;
    }
    MGS1HUDCapture::Draw(context, count, start, indexed, base, Mapping, Executing, [context] {
        const auto [scene, sceneSlot] = SampledScene(context, false);
        const auto [presentation, presentationSlot] = SampledScene(context, true);
        return MGS1HUDCapture::SceneState { (QualityScenes.Native() && QualityScenes.Native()->Active()) || scene,
            presentation != nullptr, scene ? scene->Source() : nullptr };
    });
}

void MGS1HUD::RegisterGroup(const char *kind, M2_SceneGPU_MGS1 *scene, std::span<const MGS1HUDCommon::Range> ranges,
    int anchor, double scale, std::span<const MGS1HUDRadar::Clip> clips)
{
    Mapping.Groups.Register(scene, ranges, QualityEnabled(), M2Config::bHUDCapture,
        [&](unsigned group) { return MGS1HUDCapture::Group(group, kind, scene, ranges, anchor, scale, clips); });
}

namespace
{
    double HUDScale(const M2_EmuGPU_MGS1 & gpu)
    {
        const auto *scene = gpu.Scene;
        if (!M2Config::bInternalWidescreen || gpu.State || !scene || scene->Type == 1 || scene->RenderWidth != 320
            || scene->RenderHeight != 256 || scene->RenderOriginY != 0
            || (scene->RenderOriginX != 0 && scene->RenderOriginX != 320)) {
            return 0;
        }
        const auto geometry = PSX::GetScreenGeometry();
        return MGS1HUDCommon::HorizontalScale(geometry.Mode, geometry.ScaleX, geometry.ScaleY);
    }

    struct RadarRuntime
    {
        MGS1HUDRadar::Tracker Tracker;
        uintptr_t GPU = 0;
        M2_SceneGPU_MGS1 *Scene = nullptr;
        MGS1HUDRadar::Part Part = MGS1HUDRadar::Part::None;
        std::vector<MGS1HUDCommon::Range> Ranges;
        M2_SceneGPU_MGS1 *Owner = nullptr;
        M2_BufferGPU_MGS1 *VertexBuffer = nullptr;
        M2_BufferGPU_MGS1 *ClipBuffer = nullptr;
        std::vector<MGS1HUDRadar::Clip> Clips;
        bool Complete = false;
        bool Reported = false;
        double Scale = 1;

        void Discard()
        {
            Ranges.clear();
            Clips.clear();
            Owner = nullptr;
            VertexBuffer = ClipBuffer = nullptr;
            Complete = false;
        }
    };

    thread_local RadarRuntime Radar;

    using MGS1HUDGroup::FlatRuntime;
    thread_local FlatRuntime<MGS1HUDBar::Tracker> Life;
    thread_local FlatRuntime<MGS1HUDSubtitle::Tracker> Subtitles;
    thread_local FlatRuntime<MGS1HUDPanel::Tracker> Panels;

    struct DescriptionRuntime : FlatRuntime<MGS1HUDPanel::DescriptionTracker>
    {
        std::vector<MGS1HUDCommon::Range> LifeRanges;
        bool LifePrimitive = false;

        void Discard()
        {
            FlatRuntime::Discard();
            LifeRanges.clear();
            LifePrimitive = false;
        }
    };

    thread_local DescriptionRuntime MenuDescription;
} // namespace

int64_t MGS1HUD::WriteGP0(M2_EmuGPU_MGS1 *gpu, unsigned word)
{
    struct Scope
    {
        M2_SceneGPU_MGS1 *Scene = Radar.Scene;
        MGS1HUDRadar::Part Part = Radar.Part;
        M2_SceneGPU_MGS1 *LifeScene = Life.Scene;
        M2_SceneGPU_MGS1 *SubtitleScene = Subtitles.Scene;
        M2_SceneGPU_MGS1 *PanelScene = Panels.Scene;
        M2_SceneGPU_MGS1 *DescriptionScene = MenuDescription.Scene;
        bool DescriptionLifePrimitive = MenuDescription.LifePrimitive;

        ~Scope()
        {
            Radar.Scene = Scene;
            Radar.Part = Part;
            Life.Scene = LifeScene;
            Subtitles.Scene = SubtitleScene;
            Panels.Scene = PanelScene;
            MenuDescription.Scene = DescriptionScene;
            MenuDescription.LifePrimitive = DescriptionLifePrimitive;
        }
    } scope;

    safetyhook::Context context {};
    context.rcx = reinterpret_cast<uintptr_t>(gpu);
    context.rdx = word;
    CaptureGP0(context);
    const auto result = M2Hook::GetInstance("mgs1_hud").Invoke<int64_t>(WriteGP0, gpu, word);
    if (Radar.Complete) {
        CommitRadar();
    }
    if (Life.Complete) {
        CommitLife();
    }
    if (Subtitles.Complete) {
        CommitSubtitles();
    }
    if (Panels.Complete) {
        CommitPanels();
    }
    if (MenuDescription.Complete) {
        CommitMenuDescription();
    }
    return result;
}

void MGS1HUD::TrackMenuDescription(safetyhook::Context & ctx)
{
    MenuDescription.Scene = nullptr;
    MenuDescription.Complete = false;
    MenuDescription.LifePrimitive = false;
    if (!QualityEnabled()) {
        return;
    }
    const auto *gpu = reinterpret_cast<const M2_EmuGPU_MGS1 *>(ctx.rcx);
    if (MenuDescription.GPU != ctx.rcx) {
        MenuDescription = {};
        MenuDescription.GPU = ctx.rcx;
    }
    const auto *scene = gpu->Scene;
    const double scale = HUDScale(*gpu);
    if (!scale || (MenuDescription.Classifier.Stage && scale != MenuDescription.Scale)) {
        MenuDescription.Classifier.Reset();
        MenuDescription.Discard();
        return;
    }
    if (Panels.Complete && Panels.Classifier.SelectedEmpty
        && MGS1HUDPanel::DescriptionTracker::Boundary(Panels.Anchor, static_cast<unsigned>(ctx.rdx),
            gpu->FIFOWritePosition, gpu->FIFO, Panels.Classifier.Height)) {
        MenuDescription.Discard();
        MenuDescription.Classifier.Arm(Panels.Anchor);
        MenuDescription.Anchor = Panels.Anchor == 320 ? 34 : 76;
        MenuDescription.Scale = scale;
    }
    const bool life = MenuDescription.Classifier.Stage == 6;
    const auto part = MenuDescription.Classifier.AcceptWord(static_cast<unsigned>(ctx.rdx), gpu->FIFOWritePosition,
        gpu->FIFO, scene->DrawTopLeft, scene->DrawBottomRight, scene->DrawOffset, scene->RenderOriginX);
    if (MenuDescription.Classifier.Failed) {
        MenuDescription.Discard();
    }
    MenuDescription.Complete = part == MGS1HUDPanel::Part::Complete;
    if (part == MGS1HUDPanel::Part::Primitive) {
        MenuDescription.Scene = gpu->Scene;
    }
    MenuDescription.LifePrimitive = life && part == MGS1HUDPanel::Part::Primitive;
}

void MGS1HUD::CollectMenuDescription(safetyhook::Context & ctx)
{
    auto *scene = reinterpret_cast<M2_SceneGPU_MGS1 *>(ctx.rbx);
    if (scene != MenuDescription.Scene) {
        return;
    }
    const unsigned count = static_cast<unsigned>(ctx.rsi);
    if (!MenuDescription.Collect(scene, count)) {
        MenuDescription.Discard();
        return;
    }
    if (MenuDescription.LifePrimitive) {
        MenuDescription.LifeRanges.push_back(MenuDescription.Ranges.back());
    }
}

void MGS1HUD::CommitMenuDescription()
{
    const auto *vertices = MenuDescription.VertexBuffer;
    bool valid = MenuDescription.VertexCount().has_value();
    // Only LIFE needs aspect correction; the rest of the description retains its native layout.
    if (valid && M2Config::bInternalWidescreenHUD
        && !MGS1HUDBar::Tracker::TransformGroup(static_cast<M2_VertexGPU_MGS1 *>(vertices->Data), vertices->Length,
            MenuDescription.LifeRanges, MenuDescription.Scale, MenuDescription.Anchor)) {
        spdlog::warn(
            "[MGS 1] [HUD] Could not correct the menu LIFE bar; it is shown unchanged.");
        valid = false;
    }
    if (valid) {
        RegisterGroup("menu_description", MenuDescription.Owner, MenuDescription.Ranges, 0, 1);
    }
    MenuDescription.Discard();
}

void MGS1HUD::TrackLife(safetyhook::Context & ctx)
{
    Life.Scene = nullptr;
    Life.Complete = false;
    if (!M2Config::bInternalWidescreenHUD || M2Fix::Game() != M2FixGame::MGS1) {
        return;
    }
    const auto *gpu = reinterpret_cast<const M2_EmuGPU_MGS1 *>(ctx.rcx);
    Life.Track(*gpu, static_cast<unsigned>(ctx.rdx), HUDScale(*gpu));
}

void MGS1HUD::CollectLife(safetyhook::Context & ctx)
{
    auto *scene = reinterpret_cast<M2_SceneGPU_MGS1 *>(ctx.rbx);
    Life.Collect(scene, static_cast<unsigned>(ctx.rsi));
}

void MGS1HUD::CommitLife()
{
    if (Life.VertexCount()
        && MGS1HUDBar::Tracker::TransformGroup(static_cast<M2_VertexGPU_MGS1 *>(Life.VertexBuffer->Data),
            Life.VertexBuffer->Length, Life.Ranges, Life.Scale)) {
        RegisterGroup(Life.Classifier.Description().Name, Life.Owner, Life.Ranges, 0, Life.Scale);
        if (!Life.Reported) {
            Life.Reported = true;
            spdlog::debug("[MGS 1] [HUD] Complete status bar group corrected at scale {}.", Life.Scale);
        }
    }
    Life.Discard();
}

void MGS1HUD::TrackSubtitles(safetyhook::Context & ctx)
{
    Subtitles.Scene = nullptr;
    Subtitles.Complete = false;
    if (!QualityEnabled()) {
        return;
    }
    const auto *gpu = reinterpret_cast<const M2_EmuGPU_MGS1 *>(ctx.rcx);
    Subtitles.Track(*gpu, static_cast<unsigned>(ctx.rdx), HUDScale(*gpu));
}

void MGS1HUD::CollectSubtitles(safetyhook::Context & ctx)
{
    Subtitles.Collect(reinterpret_cast<M2_SceneGPU_MGS1 *>(ctx.rbx), static_cast<unsigned>(ctx.rsi));
}

void MGS1HUD::CommitSubtitles()
{
    // Subtitles need SD density recovery without widescreen repositioning.
    if (Subtitles.VertexCount() == 30) {
        RegisterGroup("subtitles", Subtitles.Owner, Subtitles.Ranges, 0, 1);
    } else {
        spdlog::warn(
            "[MGS 1] [HUD] [PSX] Could not sharpen the subtitles; they are shown unchanged.");
    }
    Subtitles.Discard();
}

void MGS1HUD::TrackPanels(safetyhook::Context & ctx)
{
    Panels.Scene = nullptr;
    Panels.Complete = false;
    if (!M2Config::bInternalWidescreenHUD || M2Fix::Game() != M2FixGame::MGS1) {
        return;
    }
    const auto *gpu = reinterpret_cast<const M2_EmuGPU_MGS1 *>(ctx.rcx);
    const auto *scene = gpu->Scene;
    if (Panels.GPU != ctx.rcx) {
        Panels = {};
        Panels.GPU = ctx.rcx;
    }
    const double scale = HUDScale(*gpu);
    if (!scale || gpu->FIFOWritePosition >= 16
        || ((Panels.Classifier.Stage || Panels.Pending) && scale != Panels.Scale)) {
        Panels.Classifier.Reset();
        Panels.Discard();
        return;
    }
    Panels.Scale = scale;
    const unsigned stage = Panels.Classifier.Stage;
    const auto part = Panels.Classifier.AcceptWord(static_cast<unsigned>(ctx.rdx), gpu->FIFOWritePosition, gpu->FIFO,
        scene->DrawTopLeft, scene->DrawBottomRight, scene->DrawOffset, scene->RenderOriginX);
    if ((!stage && Panels.Classifier.Stage && !Panels.Pending) || Panels.Classifier.Failed
        || (!Panels.Classifier.Stage && part != MGS1HUDPanel::Part::Complete && !Panels.Pending)) {
        Panels.Discard();
    }
    Panels.Anchor = Panels.Classifier.Anchor;
    if (part == MGS1HUDPanel::Part::Complete) {
        Panels.Pending = Panels.Anchor < 0;
        Panels.Complete = !Panels.Pending;
    }
    if (part == MGS1HUDPanel::Part::Primitive) {
        Panels.Scene = gpu->Scene;
    }
}

void MGS1HUD::CollectPanels(safetyhook::Context & ctx)
{
    auto *scene = reinterpret_cast<M2_SceneGPU_MGS1 *>(ctx.rbx);
    Panels.Collect(scene, static_cast<unsigned>(ctx.rsi));
}

void MGS1HUD::CommitPanels()
{
    if (M2Config::bInternalWidescreenHUD && Panels.VertexCount()
        && MGS1HUDBar::Tracker::TransformGroup(static_cast<M2_VertexGPU_MGS1 *>(Panels.VertexBuffer->Data),
            Panels.VertexBuffer->Length, Panels.Ranges, Panels.Scale, Panels.Anchor)) {
        RegisterGroup("panels", Panels.Owner, Panels.Ranges, Panels.Anchor, Panels.Scale);
        if (!Panels.Reported) {
            Panels.Reported = true;
            spdlog::debug("[MGS 1] [HUD] Complete bottom panel group corrected at scale {}.", Panels.Scale);
        }
    }
    Panels.Discard();
}

void MGS1HUD::TrackRadar(safetyhook::Context & ctx)
{
    Radar.Scene = nullptr;
    Radar.Part = MGS1HUDRadar::Part::None;
    Radar.Complete = false;
    if (!M2Config::bInternalWidescreenHUD || M2Fix::Game() != M2FixGame::MGS1) {
        return;
    }
    const auto *gpu = reinterpret_cast<const M2_EmuGPU_MGS1 *>(ctx.rcx);
    const auto *scene = gpu->Scene;
    if (Radar.GPU != ctx.rcx) {
        Radar = {};
        Radar.GPU = ctx.rcx;
    }
    Radar.Scale = HUDScale(*gpu);
    if (!Radar.Scale || gpu->FIFOWritePosition >= 16) {
        Radar.Tracker.Reset();
        Radar.Discard();
        return;
    }
    const unsigned position = gpu->FIFOWritePosition;
    const unsigned word = static_cast<unsigned>(ctx.rdx);
    const bool seen = Radar.Tracker.Seen;
    Radar.Part = Radar.Tracker.AcceptWord(
        word, position, gpu->FIFO, scene->DrawTopLeft, scene->DrawBottomRight, scene->DrawOffset, scene->RenderOriginX);
    if ((!seen && Radar.Tracker.Seen) || (!Radar.Tracker.Seen && Radar.Part != MGS1HUDRadar::Part::Border)) {
        Radar.Discard();
    }
    Radar.Complete = Radar.Part == MGS1HUDRadar::Part::Border && !Radar.Tracker.Seen;
    if (Radar.Part != MGS1HUDRadar::Part::None) {
        Radar.Scene = gpu->Scene;
    }
}

void MGS1HUD::CollectRadar(safetyhook::Context & ctx)
{
    CollectLife(ctx);
    CollectSubtitles(ctx);
    CollectPanels(ctx);
    CollectMenuDescription(ctx);
    auto *scene = reinterpret_cast<M2_SceneGPU_MGS1 *>(ctx.rbx);
    const unsigned count = static_cast<unsigned>(ctx.rsi);
    if (scene != Radar.Scene) {
        return;
    }
    auto *vertices = scene->VertexBuffer;
    auto *commands = scene->CommandBuffer;
    if (!count || count > 6 || !vertices || !commands || !vertices->Data || !commands->Data
        || vertices->Length > vertices->Capacity || count > vertices->Capacity - vertices->Length
        || commands->Length > commands->Capacity || commands->Length < 5
        || (Radar.Owner && (Radar.Owner != scene || Radar.VertexBuffer != vertices || Radar.ClipBuffer != commands))) {
        Radar.Tracker.Reset();
        Radar.Discard();
        Radar.Scene = nullptr;
        return;
    }
    if (!Radar.Owner) {
        Radar.Owner = scene;
        Radar.VertexBuffer = vertices;
        Radar.ClipBuffer = commands;
    }
    if (Radar.Part == MGS1HUDRadar::Part::Interior) {
        const unsigned left = (scene->DrawTopLeft & 0x3FF) - scene->RenderOriginX;
        const unsigned width = (scene->DrawBottomRight & 0x3FF) - (scene->DrawTopLeft & 0x3FF) + 1;
        if (Radar.Clips.empty() || Radar.Clips.back().Left != left || Radar.Clips.back().Width != width) {
            const auto *clip = static_cast<const unsigned *>(commands->Data) + commands->Length - 5;
            if (clip[0] != 4 || clip[1] != left || clip[2] != 16 || clip[3] != width || clip[4] != 52) {
                Radar.Tracker.Reset();
                Radar.Discard();
                Radar.Scene = nullptr;
                return;
            }
            Radar.Clips.push_back({ commands->Length - 5, left, width });
        }
    }
    Radar.Ranges.push_back(
        { vertices->Length, count, static_cast<int>(scene->DrawOffset & 0x7FF) - scene->RenderOriginX });
}

void MGS1HUD::CommitRadar()
{
    const auto commit = [] {
        if (!Radar.Owner || Radar.Clips.empty() || Radar.Ranges.empty()
            || Radar.Owner->VertexBuffer != Radar.VertexBuffer || Radar.Owner->CommandBuffer != Radar.ClipBuffer
            || !Radar.VertexBuffer->Data || !Radar.ClipBuffer->Data
            || Radar.VertexBuffer->Length > Radar.VertexBuffer->Capacity
            || Radar.ClipBuffer->Length > Radar.ClipBuffer->Capacity) {
            return;
        }
        auto *vertices = static_cast<M2_VertexGPU_MGS1 *>(Radar.VertexBuffer->Data);
        auto *commands = static_cast<unsigned *>(Radar.ClipBuffer->Data);
        if (MGS1HUDRadar::TransformGroup(vertices, Radar.VertexBuffer->Length, Radar.Ranges, commands,
                Radar.ClipBuffer->Length, Radar.Clips, Radar.Scale)) {
            RegisterGroup("radar", Radar.Owner, Radar.Ranges, 320, Radar.Scale, Radar.Clips);
            if (!Radar.Reported) {
                Radar.Reported = true;
                spdlog::debug("[MGS 1] [HUD] Complete radar group corrected at scale {}.", Radar.Scale);
            }
        }
    };
    commit();
    Radar.Discard();
}

void MGS1HUD::CaptureGP0(safetyhook::Context & ctx)
{
    TrackRadar(ctx);
    TrackLife(ctx);
    TrackSubtitles(ctx);
    TrackPanels(ctx);
    TrackMenuDescription(ctx);
    const auto *gpu = reinterpret_cast<const M2_EmuGPU_MGS1 *>(ctx.rcx);
    MGS1HUDCapture::GP0(*gpu, static_cast<unsigned>(ctx.rdx));
}

void MGS1HUD::Load()
{
    if (Active || M2Fix::Game() != M2FixGame::MGS1
        || (!M2Config::bHUDCapture && !M2Config::bInternalWidescreenHUD && M2Config::iRenderFPS != 60)) {
        return;
    }
    auto & hooks = M2Hook::GetInstance("mgs1_hud", GetModuleHandle(nullptr));
    const bool hud = M2Config::bHUDCapture || M2Config::bInternalWidescreenHUD;
    const auto address = hud
        ? hooks.Find("40 53 48 83 EC 40 44 8B CA 48 8B D9 48 63 51 6C 83 FA 10 7C 25", 0, "[MGS 1] [HUD] GPU::WriteGP0")
        : 0;
    if (hud && !address) {
        return;
    }
    const bool correction = M2Config::bInternalWidescreenHUD;
    if (correction) {
        const auto append = hooks.Find("48 8B 4B 18 44 8B C6 48 8B D5", 0, "[MGS 1] [HUD] AppendVertices tail");
        if (!append || !hooks.MidHook(reinterpret_cast<void *>(append), CollectRadar, "[MGS 1] [HUD] CollectRadar")) {
            return;
        }
    }
    // Corrected geometry is mapped into its D3D draws, for 4x density and for capture.
    const bool mapping = correction;
    if (mapping || M2Config::iRenderFPS == 60) {
        const auto submit = hooks.Find(
            "4C 8B DC 49 89 5B ?? 55 56 57 41 54 41 55 41 56 41 57 49 8D AB", 0, "[MGS 1] [HUD] HAL submission");
        if (!submit || !hooks.Hook(reinterpret_cast<void *>(submit), Submit, "[MGS 1] [HUD] HAL submission")) {
            hooks.ClearHooks();
            return;
        }
        if (mapping) {
            const auto copy =
                hooks.Find("E8 ?? ?? ?? ?? 49 8B 45 ?? 48 8B 08", 0, "[MGS 1] [HUD] Native vertex upload");
            const auto stagingCopy = hooks.Find(
                "47 8B 44 A5 14 43 8B 54 A5 08 49 03 52 30 43 8B 4C A5 10 49 03 49 30 E8 ?? ?? ?? ?? 83 C6 06", 0x17,
                "[MGS 1] [HUD] Renderer staging copy");
            const auto execute = hooks.Find(
                "48 89 5C 24 ?? 55 56 57 41 54 41 55 41 56 41 57 48 8D 6C 24 ?? 48 81 EC 60 01 00 00 0F 29 B4 24 ?? ?? ?? ?? 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 45 ?? 8B F2",
                0, "[MGS 1] [HUD] Renderer command execution");
            if (!copy || !stagingCopy || !execute
                || !hooks.Hook(reinterpret_cast<void *>(execute), Execute, "[MGS 1] [HUD] Renderer command execution")
                || !hooks.MidHook(reinterpret_cast<void *>(copy), NativeCopy, "[MGS 1] [HUD] Native vertex upload")
                || !hooks.MidHook(
                    reinterpret_cast<void *>(stagingCopy), StagingCopy, "[MGS 1] [HUD] Renderer staging copy")) {
                hooks.ClearHooks();
                return;
            }
        }
        SubmissionHook = true;
    }
    Active = hud ? correction ? hooks.Hook(reinterpret_cast<void *>(address), WriteGP0, "[MGS 1] [HUD] WriteGP0")
                              : hooks.MidHook(reinterpret_cast<void *>(address), CaptureGP0, "[MGS 1] [HUD] CaptureGP0")
                 : SubmissionHook;
    if (!Active) {
        hooks.ClearHooks();
        SubmissionHook = false;
    }
    if (Active && (M2Config::bHUDCapture || QualityEnabled())) {
        const bool registered =
            DX11::RegisterCallbacks({ .Draw =
                                          [](ID3D11DeviceContext *context, unsigned count, unsigned start) {
                                              CaptureDraw(context, count, start);
                                              return RenderDraw(context, count, start);
                                          },
                .DrawIndexed =
                    [](ID3D11DeviceContext *context, unsigned count, unsigned start, int base) {
                        CaptureDraw(context, count, start, true, base);
                        return RenderIndexed(context, count, start, base);
                    },
                .BufferCreated = BufferCreated,
                .Mapped = RecordMap,
                .Unmapping =
                    [](ID3D11DeviceContext *context, ID3D11Resource *resource, unsigned subresource) {
                        if (!subresource) {
                            RecordQuadUnmap(context, resource);
                        }
                    },
                .Unmapped =
                    [](ID3D11DeviceContext *context, ID3D11Resource *resource, unsigned subresource) {
                        if (!subresource) {
                            RecordUnmap(context, resource);
                        }
                    },
                .Updated = [](ID3D11DeviceContext *context, ID3D11Resource *resource, unsigned subresource,
                               const D3D11_BOX *box, const void *source, unsigned,
                               unsigned) { RecordUpdateSubresource(context, resource, subresource, box, source); },
                .Clearing = Clearing,
                .Copied = Copied });
        if (registered) {
            DX11::LoadInstance();
        } else {
            hooks.ClearHooks();
            SubmissionHook = false;
            Active = false;
        }
    }
    if (Active && M2Config::bHUDCapture) {
        spdlog::info("[MGS 1] [HUD] Capture ready; press F11 during gameplay.");
    }
    if (correction) {
        if (Active) {
            spdlog::info("[MGS 1] [HUD] Widescreen HUD enabled.");
            spdlog::debug("[MGS 1] [HUD] Radar, status bars and item/weapon panels corrected at 4x density; "
                          "unmatched groups and the SD world are unchanged.");
        } else {
            spdlog::error("[MGS 1] [HUD] Widescreen HUD unavailable; the original HUD is shown.");
        }
    }
}
#else
void MGS1HUD::CaptureDraw(ID3D11DeviceContext *, unsigned, unsigned, bool, int) {}

void MGS1HUD::Load() {}
#endif