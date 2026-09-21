#pragma once

#include "mgs1_hud_mapping.h"
#include <array>
#include <cmath>
#include <cstring>
#include <deque>
#include <string>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <wrl/client.h>

namespace MGS1HUDPSX
{
    using Microsoft::WRL::ComPtr;
    constexpr unsigned Scale = 4;

    inline bool SurfaceHeight(unsigned height)
    {
        return height == 240 || height == 256;
    }

    enum class Kind
    {
        World,
        HUD,
        Mixed,
        Unsupported
    };

    struct Plan
    {
        Kind Type = Kind::World;
        unsigned HUD = 0;
        std::vector<MGS1HUDMapping::Span> Runs;
    };

    inline Plan DrawPlan(std::span<const MGS1HUDMapping::Span> spans)
    {
        Plan plan;
        for (const auto & span : spans) {
            if (!span.Count || span.Start > UINT_MAX - span.Count
                || (!plan.Runs.empty() && span.Start != plan.Runs.back().Start + plan.Runs.back().Count)) {
                return { Kind::Unsupported };
            }
            if (!plan.Runs.empty() && span.Group.has_value() == plan.Runs.back().Group.has_value()) {
                plan.Runs.back().Count += span.Count;
            } else {
                plan.Runs.push_back(span);
            }
            if (span.Group) {
                plan.HUD += span.Count;
            }
        }
        if (std::any_of(plan.Runs.begin(), plan.Runs.end(), [](const auto & run) { return run.Count % 3 != 0; })) {
            return { Kind::Unsupported };
        }
        if (plan.HUD) {
            plan.Type = std::any_of(plan.Runs.begin(), plan.Runs.end(), [](const auto & run) { return !run.Group; })
                ? Kind::Mixed
                : Kind::HUD;
        }
        return plan;
    }

    struct Vertex
    {
        float X, Y, U, V;
    };

    using Quad = std::array<Vertex, 4>;
    static_assert(sizeof(Quad) == 64);

    class QuadUploads
    {
        struct Entry
        {
            ComPtr<ID3D11Resource> Resource;
            Quad Data;
        };

        struct Map
        {
            ID3D11DeviceContext *Context;
            ComPtr<ID3D11Resource> Resource;
            const void *Data;
        };

        std::deque<Entry> Entries;
        std::vector<Map> Maps;

    public:
        void Forget(ID3D11Resource *resource)
        {
            std::erase_if(Entries, [resource](const auto & entry) { return entry.Resource.Get() == resource; });
        }

        void Record(ID3D11Resource *resource, const void *data)
        {
            Forget(resource);
            if (!data) {
                return;
            }
            Quad quad;
            std::memcpy(quad.data(), data, sizeof(quad));
            for (const auto & vertex : quad) {
                if (!std::isfinite(vertex.X) || !std::isfinite(vertex.Y) || !std::isfinite(vertex.U)
                    || !std::isfinite(vertex.V)) {
                    return;
                }
            }
            if (Entries.size() == 128) {
                Entries.pop_front();
            }
            Entries.push_back({ resource, quad });
        }

        void Mapped(ID3D11DeviceContext *context, ID3D11Resource *resource, const void *data)
        {
            Forget(resource);
            std::erase_if(Maps, [context, resource](const auto & map) {
                return map.Context == context && map.Resource.Get() == resource;
            });
            Maps.push_back({ context, resource, data });
        }

        void Unmapping(ID3D11DeviceContext *context, ID3D11Resource *resource)
        {
            for (const auto & map : Maps) {
                if (map.Context == context && map.Resource.Get() == resource) {
                    Record(resource, map.Data);
                }
            }
            std::erase_if(Maps, [context, resource](const auto & map) {
                return map.Context == context && map.Resource.Get() == resource;
            });
        }

        const Quad *Find(ID3D11Resource *resource) const
        {
            for (const auto & entry : Entries) {
                if (entry.Resource.Get() == resource) {
                    return &entry.Data;
                }
            }
            return nullptr;
        }
    };

    class TargetState
    {
        ID3D11DeviceContext *Context;

    public:
        std::array<ID3D11RenderTargetView *, 8> Views {};
        ComPtr<ID3D11DepthStencilView> Depth;
        std::array<D3D11_VIEWPORT, 16> Viewports {};
        std::array<D3D11_RECT, 16> Scissors {};
        unsigned ViewportCount = 16, ScissorCount = 16;

        explicit TargetState(ID3D11DeviceContext *context) : Context(context)
        {
            context->OMGetRenderTargets(static_cast<unsigned>(Views.size()), Views.data(), Depth.GetAddressOf());
            context->RSGetViewports(&ViewportCount, Viewports.data());
            context->RSGetScissorRects(&ScissorCount, Scissors.data());
        }

        ~TargetState()
        {
            for (auto *view : Views) {
                if (view) {
                    view->Release();
                }
            }
        }

        void Restore() const
        {
            Context->OMSetRenderTargets(static_cast<unsigned>(Views.size()), Views.data(), Depth.Get());
            Context->RSSetViewports(ViewportCount, Viewports.data());
            Context->RSSetScissorRects(ScissorCount, Scissors.data());
        }

        bool Supported(bool allowDepth = false, unsigned height = 256) const
        {
            return Views[0] && (allowDepth || !Depth) && ViewportCount == 1 && ScissorCount == 1
                && Viewports[0].TopLeftX == 0 && Viewports[0].TopLeftY == 0 && SurfaceHeight(height)
                && Viewports[0].Width == 320 && Viewports[0].Height == height && Scissors[0].left >= 0
                && Scissors[0].top >= 0 && Scissors[0].right <= 320 && Scissors[0].bottom <= static_cast<LONG>(height)
                && Scissors[0].left <= Scissors[0].right && Scissors[0].top <= Scissors[0].bottom
                && std::none_of(Views.begin() + 1, Views.end(), [](auto *view) { return view != nullptr; });
        }

        void Bind(ID3D11DeviceContext *context, ID3D11RenderTargetView *view) const
        {
            context->OMSetRenderTargets(1, &view, nullptr);
            auto viewport = Viewports[0];
            viewport.Width *= Scale;
            viewport.Height *= Scale;
            auto scissor = Scissors[0];
            scissor.left *= Scale;
            scissor.right *= Scale;
            scissor.top *= Scale;
            scissor.bottom *= Scale;
            context->RSSetViewports(1, &viewport);
            context->RSSetScissorRects(1, &scissor);
        }

        TargetState(const TargetState &) = delete;
        TargetState & operator=(const TargetState &) = delete;
    };

    class Targets : public TargetState
    {
    public:
        using TargetState::TargetState;

        ~Targets() { Restore(); }
    };

    // Isolates replay pipeline changes so subsequent native draws see their original state.
    class CopyState
    {
        ID3D11DeviceContext *Context;
        TargetState SavedTargets;
        ComPtr<ID3D11VertexShader> VS;
        ComPtr<ID3D11PixelShader> PS;
        ComPtr<ID3D11GeometryShader> GS;
        ComPtr<ID3D11HullShader> HS;
        ComPtr<ID3D11DomainShader> DS;
        std::array<std::array<ID3D11ClassInstance *, 256>, 5> Instances {};
        std::array<unsigned, 5> Counts { 256, 256, 256, 256, 256 };
        ComPtr<ID3D11InputLayout> Layout;
        D3D11_PRIMITIVE_TOPOLOGY Topology;
        std::array<ID3D11ShaderResourceView *, 2> Sources {};
        ComPtr<ID3D11BlendState> Blend;
        std::array<float, 4> BlendFactor {};
        unsigned SampleMask = 0, StencilRef = 0;
        ComPtr<ID3D11DepthStencilState> Depth;
        ComPtr<ID3D11RasterizerState> Rasterizer;

    public:
        explicit CopyState(ID3D11DeviceContext *context) : Context(context), SavedTargets(context)
        {
            context->VSGetShader(VS.GetAddressOf(), Instances[0].data(), &Counts[0]);
            context->PSGetShader(PS.GetAddressOf(), Instances[1].data(), &Counts[1]);
            context->GSGetShader(GS.GetAddressOf(), Instances[2].data(), &Counts[2]);
            context->HSGetShader(HS.GetAddressOf(), Instances[3].data(), &Counts[3]);
            context->DSGetShader(DS.GetAddressOf(), Instances[4].data(), &Counts[4]);
            context->IAGetInputLayout(Layout.GetAddressOf());
            context->IAGetPrimitiveTopology(&Topology);
            context->PSGetShaderResources(0, static_cast<unsigned>(Sources.size()), Sources.data());
            context->OMGetBlendState(Blend.GetAddressOf(), BlendFactor.data(), &SampleMask);
            context->OMGetDepthStencilState(Depth.GetAddressOf(), &StencilRef);
            context->RSGetState(Rasterizer.GetAddressOf());
        }

        ~CopyState()
        {
            Restore();
            for (auto & instances : Instances) {
                for (auto *instance : instances) {
                    if (instance) {
                        instance->Release();
                    }
                }
            }
            for (auto *source : Sources) {
                if (source) {
                    source->Release();
                }
            }
        }

        void RestoreBlend() { Context->OMSetBlendState(Blend.Get(), BlendFactor.data(), SampleMask); }

        const TargetState & Targets() const { return SavedTargets; }

        void Restore()
        {
            // Replay targets may alias the saved shader resources.
            Context->OMSetRenderTargets(0, nullptr, nullptr);
            Context->VSSetShader(VS.Get(), Instances[0].data(), Counts[0]);
            Context->PSSetShader(PS.Get(), Instances[1].data(), Counts[1]);
            Context->GSSetShader(GS.Get(), Instances[2].data(), Counts[2]);
            Context->HSSetShader(HS.Get(), Instances[3].data(), Counts[3]);
            Context->DSSetShader(DS.Get(), Instances[4].data(), Counts[4]);
            Context->IASetInputLayout(Layout.Get());
            Context->IASetPrimitiveTopology(Topology);
            Context->PSSetShaderResources(0, static_cast<unsigned>(Sources.size()), Sources.data());
            RestoreBlend();
            Context->OMSetDepthStencilState(Depth.Get(), StencilRef);
            Context->RSSetState(Rasterizer.Get());
            SavedTargets.Restore();
        }

        CopyState(const CopyState &) = delete;
        CopyState & operator=(const CopyState &) = delete;
    };

    // Maintains a high-density counterpart of one native scene without replacing the game's framebuffer.
    class Renderer
    {
        ComPtr<ID3D11Device> Device;
        ComPtr<ID3D11DeviceContext> Context;
        ComPtr<ID3D11Texture2D> Original, World, High, Resolved;
        ComPtr<ID3D11ShaderResourceView> WorldView, HighView, ResolvedView;
        ComPtr<ID3D11RenderTargetView> HighTarget, ResolvedTarget;
        ComPtr<ID3D11VertexShader> CopyVertex;
        ComPtr<ID3D11PixelShader> CopyPixel;
        ComPtr<ID3D11PixelShader> FragmentPixel;
        ComPtr<ID3D11GeometryShader> FragmentBounds;
        ComPtr<ID3D11Texture2D> Fragments, Coverage;
        ComPtr<ID3D11ShaderResourceView> FragmentView, CoverageView;
        ComPtr<ID3D11RenderTargetView> FragmentTarget;
        ComPtr<ID3D11DepthStencilView> CoverageTarget;
        ComPtr<ID3D11DepthStencilState> CoverageState;
        ComPtr<ID3D11RasterizerState> CopyRasterizer;
        ComPtr<ID3D11Buffer> QuadBuffer;
        std::vector<ComPtr<ID3D11Resource>> Intermediates;
        bool Started = false;
        unsigned Height = 256;
        std::string Error;

        HRESULT Texture(unsigned width, unsigned height, DXGI_FORMAT format, ComPtr<ID3D11Texture2D> & texture,
            ComPtr<ID3D11ShaderResourceView> & view, ID3D11RenderTargetView **target = nullptr)
        {
            D3D11_TEXTURE2D_DESC desc {};
            desc.Width = width;
            desc.Height = height;
            desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
            desc.Format = format;
            desc.BindFlags = D3D11_BIND_SHADER_RESOURCE | (target ? D3D11_BIND_RENDER_TARGET : 0);
            HRESULT result = Device->CreateTexture2D(&desc, nullptr, texture.ReleaseAndGetAddressOf());
            if (FAILED(result)) {
                return result;
            }
            result = Device->CreateShaderResourceView(texture.Get(), nullptr, view.ReleaseAndGetAddressOf());
            if (FAILED(result) || !target) {
                return result;
            }
            return Device->CreateRenderTargetView(texture.Get(), nullptr, target);
        }

    public:
        HRESULT Initialize(ID3D11Device *device, decltype(&D3DCompile) compile, unsigned height = 256)
        {
            if (!SurfaceHeight(height)) {
                return E_INVALIDARG;
            }
            if (Device.Get() == device && Height == height && CopyVertex && CopyPixel && QuadBuffer && World && High
                && Resolved && FragmentPixel && FragmentBounds && FragmentTarget && CoverageTarget && CoverageView
                && CoverageState) {
                return S_OK;
            }
            ResetFrame();
            Height = height;
            Device = device;
            if (!compile) {
                return E_POINTER;
            }
            constexpr char vertex[] =
                "float4 main(uint id:SV_VertexID):SV_Position {"
                "float2 p=float2((id<<1)&2,id&2); return float4(p*float2(2,-2)+float2(-1,1),0,1); }";
            constexpr char pixel[] =
                "Texture2D<float4> world:register(t0);"
                "float4 main(float4 p:SV_Position):SV_Target { return world.Load(int3(uint2(p.xy)/4,0)); }";
            for (unsigned stage = 0; stage < 2; ++stage) {
                ComPtr<ID3DBlob> code, errors;
                const HRESULT result =
                    compile(stage ? pixel : vertex, stage ? sizeof(pixel) - 1 : sizeof(vertex) - 1, nullptr, nullptr,
                        nullptr, "main", stage ? "ps_5_0" : "vs_5_0", 0, 0, code.GetAddressOf(), errors.GetAddressOf());
                if (FAILED(result)) {
                    Error =
                        errors ? static_cast<const char *>(errors->GetBufferPointer()) : "shader compilation failed";
                    return result;
                }
                const HRESULT created = stage
                    ? device->CreatePixelShader(
                          code->GetBufferPointer(), code->GetBufferSize(), nullptr, CopyPixel.ReleaseAndGetAddressOf())
                    : device->CreateVertexShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr,
                          CopyVertex.ReleaseAndGetAddressOf());
                if (FAILED(created)) {
                    return created;
                }
            }
            constexpr char fragments[] =
                "Texture2D<float4> fragments:register(t0);Texture2D<uint4> coverage:register(t1);"
                "float4 main(float4 p:SV_Position):SV_Target { int3 xy=int3(uint2(p.xy)/4,0);"
                "if(coverage.Load(xy).g==0) discard;return fragments.Load(xy); }";
            // Expand native coverage, not the triangle's high-resolution rasterization.
            const std::string bounds = "struct V {float4 p:SV_Position;};"
                                       "[maxvertexcount(4)] void main(triangle float4 p[3]:SV_Position,"
                                       "inout TriangleStream<V> output) {"
                                       "float2 lo=float2(-1,-1),hi=float2(1,1);"
                                       "if(p[0].w>0 && p[1].w>0 && p[2].w>0) {"
                                       "float2 a=p[0].xy/p[0].w,b=p[1].xy/p[1].w,c=p[2].xy/p[2].w;"
                                       "float2 size=float2(160,"
                + std::to_string(Height / 2)
                + ");"
                  "lo=(floor((min(a,min(b,c))+1)*size)-1)/size-1;"
                  "hi=(ceil((max(a,max(b,c))+1)*size)+1)/size-1;"
                  "lo=max(lo,-1);hi=min(hi,1); }"
                  "V v;v.p=float4(lo.x,hi.y,0,1);output.Append(v);v.p=float4(hi.x,hi.y,0,1);output.Append(v);"
                  "v.p=float4(lo.x,lo.y,0,1);output.Append(v);v.p=float4(hi.x,lo.y,0,1);output.Append(v); }";
            for (unsigned stage = 0; stage < 2; ++stage) {
                ComPtr<ID3DBlob> code, errors;
                const HRESULT result = compile(stage ? bounds.data() : fragments,
                    stage ? bounds.size() : sizeof(fragments) - 1, nullptr, nullptr, nullptr, "main",
                    stage ? "gs_5_0" : "ps_5_0", 0, 0, code.GetAddressOf(), errors.GetAddressOf());
                if (FAILED(result)) {
                    Error = errors ? static_cast<const char *>(errors->GetBufferPointer())
                                   : "fragment shader compilation failed";
                    return result;
                }
                const HRESULT created = stage
                    ? device->CreateGeometryShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr,
                          FragmentBounds.ReleaseAndGetAddressOf())
                    : device->CreatePixelShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr,
                          FragmentPixel.ReleaseAndGetAddressOf());
                if (FAILED(created)) {
                    return created;
                }
            }
            HRESULT result = Texture(320, Height, DXGI_FORMAT_R32G32B32A32_FLOAT, Fragments, FragmentView,
                FragmentTarget.ReleaseAndGetAddressOf());
            if (FAILED(result)) {
                return result;
            }
            D3D11_TEXTURE2D_DESC coverage {};
            coverage.Width = 320;
            coverage.Height = Height;
            coverage.MipLevels = coverage.ArraySize = coverage.SampleDesc.Count = 1;
            coverage.Format = DXGI_FORMAT_R24G8_TYPELESS;
            coverage.BindFlags = D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_SHADER_RESOURCE;
            result = device->CreateTexture2D(&coverage, nullptr, Coverage.ReleaseAndGetAddressOf());
            if (FAILED(result)) {
                return result;
            }
            D3D11_DEPTH_STENCIL_VIEW_DESC coverageTarget {};
            coverageTarget.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
            coverageTarget.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
            result = device->CreateDepthStencilView(
                Coverage.Get(), &coverageTarget, CoverageTarget.ReleaseAndGetAddressOf());
            if (FAILED(result)) {
                return result;
            }
            D3D11_SHADER_RESOURCE_VIEW_DESC coverageView {};
            coverageView.Format = DXGI_FORMAT_X24_TYPELESS_G8_UINT;
            coverageView.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
            coverageView.Texture2D.MipLevels = 1;
            result =
                device->CreateShaderResourceView(Coverage.Get(), &coverageView, CoverageView.ReleaseAndGetAddressOf());
            if (FAILED(result)) {
                return result;
            }
            D3D11_DEPTH_STENCIL_DESC coverageState {};
            coverageState.StencilEnable = TRUE;
            coverageState.StencilReadMask = coverageState.StencilWriteMask = 0xFF;
            coverageState.FrontFace.StencilFunc = D3D11_COMPARISON_ALWAYS;
            coverageState.FrontFace.StencilPassOp = coverageState.FrontFace.StencilFailOp =
                coverageState.FrontFace.StencilDepthFailOp = D3D11_STENCIL_OP_REPLACE;
            coverageState.BackFace = coverageState.FrontFace;
            result = device->CreateDepthStencilState(&coverageState, CoverageState.ReleaseAndGetAddressOf());
            if (FAILED(result)) {
                return result;
            }
            D3D11_RASTERIZER_DESC rasterizer {};
            rasterizer.FillMode = D3D11_FILL_SOLID;
            rasterizer.CullMode = D3D11_CULL_NONE;
            rasterizer.DepthClipEnable = TRUE;
            result = device->CreateRasterizerState(&rasterizer, CopyRasterizer.ReleaseAndGetAddressOf());
            if (FAILED(result)) {
                return result;
            }
            D3D11_BUFFER_DESC buffer {};
            buffer.ByteWidth = sizeof(Quad);
            buffer.BindFlags = D3D11_BIND_VERTEX_BUFFER;
            result = device->CreateBuffer(&buffer, nullptr, QuadBuffer.ReleaseAndGetAddressOf());
            if (FAILED(result)) {
                return result;
            }
            result = Texture(320, Height, DXGI_FORMAT_R8G8B8A8_UNORM, World, WorldView);
            if (FAILED(result)) {
                return result;
            }
            result = Texture(320 * Scale, Height * Scale, DXGI_FORMAT_R8G8B8A8_UNORM, High, HighView,
                HighTarget.ReleaseAndGetAddressOf());
            if (FAILED(result)) {
                return result;
            }
            return Texture(320 * Scale, Height * Scale, DXGI_FORMAT_B8G8R8A8_UNORM, Resolved, ResolvedView,
                ResolvedTarget.ReleaseAndGetAddressOf());
        }

        void ResetFrame()
        {
            Started = false;
            Original.Reset();
            Intermediates.clear();
            Context.Reset();
        }

        bool Active() const { return Started; }

        unsigned NativeHeight() const { return Height; }

        ID3D11Resource *Source() const { return Original.Get(); }

        ID3D11Resource *PresentationSource() const
        {
            return Intermediates.empty() ? nullptr : Intermediates.front().Get();
        }

        bool Presents(ID3D11Resource *resource) const
        {
            return resource && std::any_of(Intermediates.begin(), Intermediates.end(), [resource](const auto & entry) {
                return entry.Get() == resource;
            });
        }

        void ForgetPresentation(ID3D11Resource *resource = nullptr)
        {
            std::erase_if(
                Intermediates, [resource](const auto & entry) { return !resource || entry.Get() == resource; });
        }

        void CopyPresentation(ID3D11Resource *destination)
        {
            if (!Presents(destination)) {
                Intermediates.emplace_back(destination);
            }
        }

        ID3D11ShaderResourceView *PresentationView() const { return ResolvedView.Get(); }

        ID3D11Texture2D *HighTexture() const { return High.Get(); }

        const std::string & LastError() const { return Error; }

        HRESULT Begin(ID3D11DeviceContext *context)
        {
            ResetFrame();
            CopyState state(context);
            const auto & targets = state.Targets();
            if (!targets.Supported(false, Height) || !CopyVertex || !CopyPixel) {
                return S_FALSE;
            }
            ComPtr<ID3D11Resource> resource;
            targets.Views[0]->GetResource(resource.GetAddressOf());
            HRESULT result = resource.As(&Original);
            if (FAILED(result)) {
                return result;
            }
            D3D11_TEXTURE2D_DESC desc {};
            Original->GetDesc(&desc);
            D3D11_RENDER_TARGET_VIEW_DESC view {};
            targets.Views[0]->GetDesc(&view);
            if (desc.Format != DXGI_FORMAT_R8G8B8A8_UNORM || desc.SampleDesc.Count != 1 || desc.ArraySize != 1
                || desc.Width < 320 || desc.Height < Height || view.ViewDimension != D3D11_RTV_DIMENSION_TEXTURE2D
                || view.Texture2D.MipSlice != 0) {
                return S_FALSE;
            }
            context->OMSetRenderTargets(0, nullptr, nullptr);
            const D3D11_BOX box { 0, 0, 0, 320, Height, 1 };
            context->CopySubresourceRegion(World.Get(), 0, 0, 0, 0, Original.Get(), 0, &box);
            auto *target = HighTarget.Get();
            context->OMSetRenderTargets(1, &target, nullptr);
            const D3D11_VIEWPORT viewport { 0, 0, 320.0f * Scale, static_cast<float>(Height * Scale), 0, 1 };
            context->RSSetViewports(1, &viewport);
            context->RSSetState(CopyRasterizer.Get());
            context->OMSetBlendState(nullptr, nullptr, UINT_MAX);
            context->OMSetDepthStencilState(nullptr, 0);
            context->IASetInputLayout(nullptr);
            context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
            context->VSSetShader(CopyVertex.Get(), nullptr, 0);
            context->PSSetShader(CopyPixel.Get(), nullptr, 0);
            context->GSSetShader(nullptr, nullptr, 0);
            context->HSSetShader(nullptr, nullptr, 0);
            context->DSSetShader(nullptr, nullptr, 0);
            auto *source = WorldView.Get();
            context->PSSetShaderResources(0, 1, &source);
            context->Draw(3, 0);
            Context = context;
            Started = true;
            return S_OK;
        }

        HRESULT Replay(ID3D11DeviceContext *context, unsigned count, unsigned start)
        {
            if (!Started || Context.Get() != context) {
                return S_FALSE;
            }
            Targets targets(context);
            if (!targets.Supported(false, Height)) {
                return S_FALSE;
            }
            ComPtr<ID3D11Resource> resource;
            targets.Views[0]->GetResource(resource.GetAddressOf());
            if (resource.Get() != Original.Get()) {
                return S_FALSE;
            }
            targets.Bind(context, HighTarget.Get());
            context->Draw(count, start);
            return S_OK;
        }

        HRESULT ReplayNative(ID3D11DeviceContext *context, unsigned count, unsigned start)
        {
            if (!Started || Context.Get() != context || !count || count % 3 || start > UINT_MAX - count) {
                return S_FALSE;
            }
            CopyState state(context);
            const auto & targets = state.Targets();
            if (!targets.Supported(false, Height)) {
                return S_FALSE;
            }
            ComPtr<ID3D11Resource> resource;
            targets.Views[0]->GetResource(resource.GetAddressOf());
            if (resource.Get() != Original.Get()) {
                return S_FALSE;
            }
            D3D11_PRIMITIVE_TOPOLOGY topology;
            context->IAGetPrimitiveTopology(&topology);
            ComPtr<ID3D11GeometryShader> geometry;
            ComPtr<ID3D11HullShader> hull;
            ComPtr<ID3D11DomainShader> domain;
            context->GSGetShader(geometry.GetAddressOf(), nullptr, nullptr);
            context->HSGetShader(hull.GetAddressOf(), nullptr, nullptr);
            context->DSGetShader(domain.GetAddressOf(), nullptr, nullptr);
            if (topology != D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST || geometry || hull || domain) {
                return S_FALSE;
            }
            ComPtr<ID3D11BlendState> blend;
            context->OMGetBlendState(blend.GetAddressOf(), nullptr, nullptr);
            D3D11_BLEND_DESC blending {};
            if (blend) {
                blend->GetDesc(&blending);
            }
            const auto & output = blending.RenderTarget[0];
            if (output.BlendEnable
                && (output.SrcBlend >= D3D11_BLEND_SRC1_COLOR || output.DestBlend >= D3D11_BLEND_SRC1_COLOR
                    || output.SrcBlendAlpha >= D3D11_BLEND_SRC1_COLOR
                    || output.DestBlendAlpha >= D3D11_BLEND_SRC1_COLOR)) {
                return S_FALSE;
            }
            // Blended triangles must remain separate: overlapping fragments blend in submission order.
            const unsigned batch = output.BlendEnable ? 3 : count;
            for (unsigned offset = 0; offset < count; offset += batch) {
                // Alpha cannot prove coverage: transparent world writes can still replace HUD pixels.
                context->ClearDepthStencilView(CoverageTarget.Get(), D3D11_CLEAR_STENCIL, 1, 0);
                auto *fragmentTarget = FragmentTarget.Get();
                context->OMSetRenderTargets(1, &fragmentTarget, CoverageTarget.Get());
                context->OMSetBlendState(nullptr, nullptr, UINT_MAX);
                context->OMSetDepthStencilState(CoverageState.Get(), 1);
                context->Draw(batch, start + offset);
                context->OMSetDepthStencilState(nullptr, 0);
                targets.Bind(context, HighTarget.Get());
                context->RSSetState(CopyRasterizer.Get());
                state.RestoreBlend();
                context->GSSetShader(FragmentBounds.Get(), nullptr, 0);
                context->PSSetShader(FragmentPixel.Get(), nullptr, 0);
                const std::array<ID3D11ShaderResourceView *, 2> fragments { FragmentView.Get(), CoverageView.Get() };
                context->PSSetShaderResources(0, static_cast<unsigned>(fragments.size()), fragments.data());
                context->Draw(batch, start + offset);
                state.Restore();
            }
            return S_OK;
        }

        HRESULT Resolve(ID3D11DeviceContext *context, unsigned slot, const Quad & quad)
        {
            Error.clear();
            const auto reject = [this](std::string reason) {
                Error = std::move(reason);
                return S_FALSE;
            };
            if (!Started || Context.Get() != context) {
                return reject("resolve context does not own the reconstructed scene");
            }
            Targets targets(context);
            if (!targets.Supported(true, Height)) {
                return reject("unsupported resolve targets/viewport/scissor: depth="
                    + std::to_string(targets.Depth != nullptr) + ", viewports=" + std::to_string(targets.ViewportCount)
                    + ", scissors=" + std::to_string(targets.ScissorCount));
            }
            if (targets.Depth) {
                ComPtr<ID3D11DepthStencilState> depth;
                context->OMGetDepthStencilState(depth.GetAddressOf(), nullptr);
                D3D11_DEPTH_STENCIL_DESC state {};
                if (depth) {
                    depth->GetDesc(&state);
                } else {
                    state.DepthEnable = TRUE;
                    state.DepthFunc = D3D11_COMPARISON_LESS;
                }
                if (state.StencilEnable || (state.DepthEnable && state.DepthFunc != D3D11_COMPARISON_ALWAYS)) {
                    return reject("resolve depth/stencil can reject fragments: depth_enabled="
                        + std::to_string(state.DepthEnable) + ", depth_func=" + std::to_string(state.DepthFunc)
                        + ", stencil_enabled=" + std::to_string(state.StencilEnable));
                }
            }
            ComPtr<ID3D11Resource> destination;
            targets.Views[0]->GetResource(destination.GetAddressOf());
            ComPtr<ID3D11Texture2D> texture;
            if (FAILED(destination.As(&texture))) {
                return reject("resolve destination is not Texture2D");
            }
            D3D11_TEXTURE2D_DESC desc {}, original {};
            texture->GetDesc(&desc);
            Original->GetDesc(&original);
            if (desc.Width != 320 || desc.Height != Height || desc.Format != DXGI_FORMAT_B8G8R8A8_UNORM
                || desc.SampleDesc.Count != 1 || desc.ArraySize != 1 || desc.MipLevels != 1) {
                return reject("unsupported resolve texture: width=" + std::to_string(desc.Width)
                    + ", height=" + std::to_string(desc.Height) + ", format=" + std::to_string(desc.Format)
                    + ", samples=" + std::to_string(desc.SampleDesc.Count) + ", array=" + std::to_string(desc.ArraySize)
                    + ", mips=" + std::to_string(desc.MipLevels));
            }
            ComPtr<ID3D11BlendState> blend;
            context->OMGetBlendState(blend.GetAddressOf(), nullptr, nullptr);
            if (blend) {
                D3D11_BLEND_DESC state {};
                blend->GetDesc(&state);
                if (state.RenderTarget[0].BlendEnable
                    || state.RenderTarget[0].RenderTargetWriteMask != D3D11_COLOR_WRITE_ENABLE_ALL) {
                    const auto & target = state.RenderTarget[0];
                    return reject("unsupported resolve blend: enabled=" + std::to_string(target.BlendEnable)
                        + ", src=" + std::to_string(target.SrcBlend) + ", dst=" + std::to_string(target.DestBlend)
                        + ", op=" + std::to_string(target.BlendOp) + ", src_alpha="
                        + std::to_string(target.SrcBlendAlpha) + ", dst_alpha=" + std::to_string(target.DestBlendAlpha)
                        + ", alpha_op=" + std::to_string(target.BlendOpAlpha)
                        + ", write_mask=" + std::to_string(target.RenderTargetWriteMask)
                        + ", alpha_to_coverage=" + std::to_string(state.AlphaToCoverageEnable));
                }
            }
            Quad adjusted = quad;
            for (auto & vertex : adjusted) {
                if (!std::isfinite(vertex.X) || !std::isfinite(vertex.Y) || !std::isfinite(vertex.U)
                    || !std::isfinite(vertex.V) || vertex.U < 0 || vertex.V < 0
                    || vertex.U > 320.0f / original.Width + .00001f
                    || vertex.V > static_cast<float>(Height) / original.Height + .00001f) {
                    return reject(
                        "resolve quad UV is outside the reconstructed region or contains non-finite coordinates");
                }
                vertex.U *= original.Width / 320.0f;
                vertex.V *= static_cast<float>(original.Height) / Height;
            }
            ComPtr<ID3D11Buffer> buffer;
            unsigned stride = 0, offset = 0;
            context->IAGetVertexBuffers(0, 1, buffer.GetAddressOf(), &stride, &offset);
            ComPtr<ID3D11ShaderResourceView> source;
            context->PSGetShaderResources(slot, 1, source.GetAddressOf());
            if (stride != sizeof(Vertex) || offset || !source) {
                return reject("unsupported resolve vertex binding or missing source view");
            }
            ComPtr<ID3D11Resource> input;
            source->GetResource(input.GetAddressOf());
            D3D11_SHADER_RESOURCE_VIEW_DESC inputView {};
            source->GetDesc(&inputView);
            if (input.Get() != Original.Get() || inputView.ViewDimension != D3D11_SRV_DIMENSION_TEXTURE2D
                || inputView.Texture2D.MostDetailedMip != 0) {
                return reject("resolve source resource/view does not match the reconstructed scene");
            }

            struct Restore
            {
                ID3D11DeviceContext *Context;
                ID3D11Buffer *Buffer;
                unsigned Stride, Offset, Slot;
                ID3D11ShaderResourceView *Source;

                ~Restore()
                {
                    Context->IASetVertexBuffers(0, 1, &Buffer, &Stride, &Offset);
                    Context->PSSetShaderResources(Slot, 1, &Source);
                }
            } restore { context, buffer.Get(), stride, offset, slot, source.Get() };

            context->UpdateSubresource(QuadBuffer.Get(), 0, nullptr, adjusted.data(), 0, 0);
            auto *quadBuffer = QuadBuffer.Get();
            const unsigned quadStride = sizeof(Vertex), quadOffset = 0;
            context->IASetVertexBuffers(0, 1, &quadBuffer, &quadStride, &quadOffset);
            auto *high = HighView.Get();
            context->PSSetShaderResources(slot, 1, &high);
            targets.Bind(context, ResolvedTarget.Get());
            const float clear[4] {};
            context->ClearRenderTargetView(ResolvedTarget.Get(), clear);
            context->Draw(4, 0);
            ForgetPresentation(destination.Get());
            Intermediates.push_back(destination);
            return S_OK;
        }
    };

    // Retains reconstruction by native texture because resolve and presentation can consume an earlier submission.
    class Scenes
    {
        struct Entry
        {
            ComPtr<ID3D11Resource> Resource;
            Renderer Value;
        };

        std::deque<Entry> Entries;
        Renderer *Current = nullptr;

    public:
        Renderer *Native() const { return Current; }

        void EndSubmission() { Current = nullptr; }

        Renderer *FindSource(ID3D11Resource *resource)
        {
            for (auto & entry : Entries) {
                if (entry.Value.Active() && entry.Value.Source() == resource) {
                    return &entry.Value;
                }
            }
            return nullptr;
        }

        Renderer *FindPresentation(ID3D11Resource *resource)
        {
            for (auto & entry : Entries) {
                if (entry.Value.Presents(resource)) {
                    return &entry.Value;
                }
            }
            return nullptr;
        }

        Renderer & Select(ID3D11Resource *resource)
        {
            for (auto & entry : Entries) {
                if (entry.Resource.Get() == resource) {
                    Current = &entry.Value;
                    return entry.Value;
                }
            }
            Current = nullptr;
            if (Entries.size() == 3) {
                Entries.pop_front();
            }
            Entries.emplace_back();
            Entries.back().Resource = resource;
            Current = &Entries.back().Value;
            return *Current;
        }

        void Written(ID3D11Resource *resource)
        {
            for (auto & entry : Entries) {
                if (entry.Resource.Get() == resource) {
                    entry.Value.ResetFrame();
                } else {
                    entry.Value.ForgetPresentation(resource);
                }
            }
        }

        void Resolved(ID3D11Resource *resource, Renderer & owner)
        {
            for (auto & entry : Entries) {
                if (&entry.Value != &owner) {
                    entry.Value.ForgetPresentation(resource);
                }
            }
        }

        void Copied(ID3D11Resource *destination, ID3D11Resource *source)
        {
            auto *owner = FindPresentation(source);
            Written(destination);
            if (owner && owner->Active()) {
                owner->CopyPresentation(destination);
            }
        }
    };
} // namespace MGS1HUDPSX
