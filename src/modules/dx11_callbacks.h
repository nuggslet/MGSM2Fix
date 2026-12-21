#pragma once

#include <d3d11.h>
#include <vector>

namespace DX11Callbacks
{
    struct Copy
    {
        ID3D11Resource *Destination;
        ID3D11Resource *Source;
        bool WholeResource;
        unsigned DestinationSubresource = 0;
        unsigned X = 0, Y = 0, Z = 0;
        unsigned SourceSubresource = 0;
        const D3D11_BOX *Box = nullptr;
    };

    // Notifications follow native calls, except Unmapping and the clear notifications.
    // Creation and Map notifications require native success and a real output.
    // Arguments are borrowed; setters describe forwarded arguments, not queried state.
    struct Callbacks
    {
        void (*DeviceCreated)(ID3D11Device *) = nullptr;
        void (*ContextCreated)(ID3D11DeviceContext *) = nullptr;
        bool (*Draw)(ID3D11DeviceContext *, unsigned, unsigned) = nullptr;
        bool (*DrawIndexed)(ID3D11DeviceContext *, unsigned, unsigned, int) = nullptr;
        void (*Drawn)(ID3D11DeviceContext *) = nullptr;
        void (*BufferCreated)(const D3D11_BUFFER_DESC *, const D3D11_SUBRESOURCE_DATA *, ID3D11Buffer *) = nullptr;
        void (*Mapped)(ID3D11DeviceContext *, ID3D11Resource *, unsigned, D3D11_MAP,
            const D3D11_MAPPED_SUBRESOURCE *) = nullptr;
        void (*Unmapping)(ID3D11DeviceContext *, ID3D11Resource *, unsigned) = nullptr;
        void (*Unmapped)(ID3D11DeviceContext *, ID3D11Resource *, unsigned) = nullptr;
        void (*Updated)(ID3D11DeviceContext *, ID3D11Resource *, unsigned, const D3D11_BOX *,
            const void *, unsigned, unsigned) = nullptr;
        void (*Clearing)(ID3D11DeviceContext *, ID3D11RenderTargetView *, const FLOAT *) = nullptr;
        void (*Copied)(ID3D11DeviceContext *, const Copy &) = nullptr;
        void (*Texture2DCreated)(ID3D11Device *, const D3D11_TEXTURE2D_DESC *,
            const D3D11_SUBRESOURCE_DATA *, ID3D11Texture2D *) = nullptr;
        void (*VertexShaderCreated)(ID3D11Device *, const void *, SIZE_T,
            ID3D11ClassLinkage *, ID3D11VertexShader *) = nullptr;
        void (*PixelShaderCreated)(ID3D11Device *, const void *, SIZE_T,
            ID3D11ClassLinkage *, ID3D11PixelShader *) = nullptr;
        void (*ShaderResourceViewCreated)(ID3D11Device *, ID3D11Resource *,
            const D3D11_SHADER_RESOURCE_VIEW_DESC *, ID3D11ShaderResourceView *) = nullptr;
        void (*RenderTargetViewCreated)(ID3D11Device *, ID3D11Resource *,
            const D3D11_RENDER_TARGET_VIEW_DESC *, ID3D11RenderTargetView *) = nullptr;
        void (*SamplerStateCreated)(ID3D11Device *, const D3D11_SAMPLER_DESC *, ID3D11SamplerState *) = nullptr;
        void (*DeferredContextCreated)(ID3D11Device *, unsigned, ID3D11DeviceContext *) = nullptr;
        void (*VSShaderResourcesSet)(ID3D11DeviceContext *, unsigned, unsigned, ID3D11ShaderResourceView *const *) = nullptr;
        void (*PSShaderResourcesSet)(ID3D11DeviceContext *, unsigned, unsigned, ID3D11ShaderResourceView *const *) = nullptr;
        void (*VSSamplersSet)(ID3D11DeviceContext *, unsigned, unsigned, ID3D11SamplerState *const *) = nullptr;
        void (*PSSamplersSet)(ID3D11DeviceContext *, unsigned, unsigned, ID3D11SamplerState *const *) = nullptr;
        void (*ViewportsSet)(ID3D11DeviceContext *, unsigned, const D3D11_VIEWPORT *) = nullptr;
        void (*ScissorRectsSet)(ID3D11DeviceContext *, unsigned, const D3D11_RECT *) = nullptr;
        void (*VertexShaderSet)(ID3D11DeviceContext *, ID3D11VertexShader *, ID3D11ClassInstance *const *, unsigned) = nullptr;
        void (*PixelShaderSet)(ID3D11DeviceContext *, ID3D11PixelShader *, ID3D11ClassInstance *const *, unsigned) = nullptr;
        void (*PrimitiveTopologySet)(ID3D11DeviceContext *, D3D11_PRIMITIVE_TOPOLOGY) = nullptr;
        void (*InputLayoutSet)(ID3D11DeviceContext *, ID3D11InputLayout *) = nullptr;
        void (*IndexBufferSet)(ID3D11DeviceContext *, ID3D11Buffer *, DXGI_FORMAT, unsigned) = nullptr;
        void (*VertexBuffersSet)(ID3D11DeviceContext *, unsigned, unsigned, ID3D11Buffer *const *,
            const unsigned *, const unsigned *) = nullptr;
        void (*RenderTargetsSet)(ID3D11DeviceContext *, unsigned, ID3D11RenderTargetView *const *, ID3D11DepthStencilView *) = nullptr;
        void (*DepthStencilClearing)(ID3D11DeviceContext *, ID3D11DepthStencilView *, unsigned, FLOAT, UINT8) = nullptr;
        void (*CommandListExecuted)(ID3D11DeviceContext *, ID3D11CommandList *, BOOL) = nullptr;
        void (*CommandListFinished)(ID3D11DeviceContext *, BOOL, ID3D11CommandList *) = nullptr;
    };

    // Startup-only registration keeps render-thread dispatch immutable.
    // A handled draw stops dispatch; its callback owns execution of the replacement.
    // Draws a callback issues on the same context bypass dispatch, so state that later
    // callbacks must see is bound in Draw and restored in Drawn, which follows every dispatched draw.
    class Registry
    {
        std::vector<Callbacks> Entries;
        bool Started = false;

    public:
        bool Register(Callbacks callbacks)
        {
            if (Started) return false;
            Entries.push_back(callbacks);
            return true;
        }

        void Start()
        {
            Started = true;
        }

        void DeviceCreated(ID3D11Device *device) const
        {
            for (const auto &entry : Entries)
                if (entry.DeviceCreated) entry.DeviceCreated(device);
        }

        void ContextCreated(ID3D11DeviceContext *context) const
        {
            for (const auto &entry : Entries)
                if (entry.ContextCreated) entry.ContextCreated(context);
        }

        bool Draw(ID3D11DeviceContext *context, unsigned count, unsigned start) const
        {
            for (const auto &entry : Entries)
                if (entry.Draw && entry.Draw(context, count, start)) return true;
            return false;
        }

        bool DrawIndexed(ID3D11DeviceContext *context, unsigned count, unsigned start, int base) const
        {
            for (const auto &entry : Entries)
                if (entry.DrawIndexed && entry.DrawIndexed(context, count, start, base)) return true;
            return false;
        }

        void Drawn(ID3D11DeviceContext *context) const
        {
            for (const auto &entry : Entries)
                if (entry.Drawn) entry.Drawn(context);
        }

        void BufferCreated(
            const D3D11_BUFFER_DESC *desc, const D3D11_SUBRESOURCE_DATA *data, ID3D11Buffer *buffer
        ) const
        {
            for (const auto &entry : Entries)
                if (entry.BufferCreated) entry.BufferCreated(desc, data, buffer);
        }

        void Mapped(ID3D11DeviceContext *context, ID3D11Resource *resource, unsigned subresource,
            D3D11_MAP type, const D3D11_MAPPED_SUBRESOURCE *mapped) const
        {
            for (const auto &entry : Entries)
                if (entry.Mapped) entry.Mapped(context, resource, subresource, type, mapped);
        }

        void Unmapping(ID3D11DeviceContext *context, ID3D11Resource *resource, unsigned subresource) const
        {
            for (const auto &entry : Entries)
                if (entry.Unmapping) entry.Unmapping(context, resource, subresource);
        }

        void Unmapped(ID3D11DeviceContext *context, ID3D11Resource *resource, unsigned subresource) const
        {
            for (const auto &entry : Entries)
                if (entry.Unmapped) entry.Unmapped(context, resource, subresource);
        }

        void Updated(ID3D11DeviceContext *context, ID3D11Resource *resource, unsigned subresource,
            const D3D11_BOX *box, const void *source, unsigned rowPitch, unsigned depthPitch) const
        {
            for (const auto &entry : Entries)
                if (entry.Updated) entry.Updated(context, resource, subresource, box, source, rowPitch, depthPitch);
        }

        void Clearing(ID3D11DeviceContext *context, ID3D11RenderTargetView *view, const FLOAT *color) const
        {
            for (const auto &entry : Entries)
                if (entry.Clearing) entry.Clearing(context, view, color);
        }

        void Copied(ID3D11DeviceContext *context, const Copy &copy) const
        {
            for (const auto &entry : Entries)
                if (entry.Copied) entry.Copied(context, copy);
        }

        void Texture2DCreated(ID3D11Device *device, const D3D11_TEXTURE2D_DESC *desc,
            const D3D11_SUBRESOURCE_DATA *data, ID3D11Texture2D *texture) const
        {
            for (const auto &entry : Entries)
                if (entry.Texture2DCreated) entry.Texture2DCreated(device, desc, data, texture);
        }

        void VertexShaderCreated(ID3D11Device *device, const void *bytecode, SIZE_T size,
            ID3D11ClassLinkage *linkage, ID3D11VertexShader *shader) const
        {
            for (const auto &entry : Entries)
                if (entry.VertexShaderCreated) entry.VertexShaderCreated(device, bytecode, size, linkage, shader);
        }

        void PixelShaderCreated(ID3D11Device *device, const void *bytecode, SIZE_T size,
            ID3D11ClassLinkage *linkage, ID3D11PixelShader *shader) const
        {
            for (const auto &entry : Entries)
                if (entry.PixelShaderCreated) entry.PixelShaderCreated(device, bytecode, size, linkage, shader);
        }

        void ShaderResourceViewCreated(ID3D11Device *device, ID3D11Resource *resource,
            const D3D11_SHADER_RESOURCE_VIEW_DESC *desc, ID3D11ShaderResourceView *view) const
        {
            for (const auto &entry : Entries)
                if (entry.ShaderResourceViewCreated) entry.ShaderResourceViewCreated(device, resource, desc, view);
        }

        void RenderTargetViewCreated(ID3D11Device *device, ID3D11Resource *resource,
            const D3D11_RENDER_TARGET_VIEW_DESC *desc, ID3D11RenderTargetView *view) const
        {
            for (const auto &entry : Entries)
                if (entry.RenderTargetViewCreated) entry.RenderTargetViewCreated(device, resource, desc, view);
        }

        void SamplerStateCreated(ID3D11Device *device, const D3D11_SAMPLER_DESC *desc, ID3D11SamplerState *sampler) const
        {
            for (const auto &entry : Entries)
                if (entry.SamplerStateCreated) entry.SamplerStateCreated(device, desc, sampler);
        }

        void DeferredContextCreated(ID3D11Device *device, unsigned flags, ID3D11DeviceContext *context) const
        {
            for (const auto &entry : Entries)
                if (entry.DeferredContextCreated) entry.DeferredContextCreated(device, flags, context);
        }

        void VSShaderResourcesSet(ID3D11DeviceContext *context, unsigned start, unsigned count,
            ID3D11ShaderResourceView *const *views) const
        {
            for (const auto &entry : Entries)
                if (entry.VSShaderResourcesSet) entry.VSShaderResourcesSet(context, start, count, views);
        }

        void PSShaderResourcesSet(ID3D11DeviceContext *context, unsigned start, unsigned count,
            ID3D11ShaderResourceView *const *views) const
        {
            for (const auto &entry : Entries)
                if (entry.PSShaderResourcesSet) entry.PSShaderResourcesSet(context, start, count, views);
        }

        void VSSamplersSet(ID3D11DeviceContext *context, unsigned start, unsigned count, ID3D11SamplerState *const *samplers) const
        {
            for (const auto &entry : Entries)
                if (entry.VSSamplersSet) entry.VSSamplersSet(context, start, count, samplers);
        }

        void PSSamplersSet(ID3D11DeviceContext *context, unsigned start, unsigned count, ID3D11SamplerState *const *samplers) const
        {
            for (const auto &entry : Entries)
                if (entry.PSSamplersSet) entry.PSSamplersSet(context, start, count, samplers);
        }

        void ViewportsSet(ID3D11DeviceContext *context, unsigned count, const D3D11_VIEWPORT *viewports) const
        {
            for (const auto &entry : Entries)
                if (entry.ViewportsSet) entry.ViewportsSet(context, count, viewports);
        }

        void ScissorRectsSet(ID3D11DeviceContext *context, unsigned count, const D3D11_RECT *rects) const
        {
            for (const auto &entry : Entries)
                if (entry.ScissorRectsSet) entry.ScissorRectsSet(context, count, rects);
        }

        void VertexShaderSet(ID3D11DeviceContext *context, ID3D11VertexShader *shader,
            ID3D11ClassInstance *const *instances, unsigned count) const
        {
            for (const auto &entry : Entries)
                if (entry.VertexShaderSet) entry.VertexShaderSet(context, shader, instances, count);
        }

        void PixelShaderSet(ID3D11DeviceContext *context, ID3D11PixelShader *shader,
            ID3D11ClassInstance *const *instances, unsigned count) const
        {
            for (const auto &entry : Entries)
                if (entry.PixelShaderSet) entry.PixelShaderSet(context, shader, instances, count);
        }

        void PrimitiveTopologySet(ID3D11DeviceContext *context, D3D11_PRIMITIVE_TOPOLOGY topology) const
        {
            for (const auto &entry : Entries)
                if (entry.PrimitiveTopologySet) entry.PrimitiveTopologySet(context, topology);
        }

        void InputLayoutSet(ID3D11DeviceContext *context, ID3D11InputLayout *layout) const
        {
            for (const auto &entry : Entries)
                if (entry.InputLayoutSet) entry.InputLayoutSet(context, layout);
        }

        void IndexBufferSet(ID3D11DeviceContext *context, ID3D11Buffer *buffer, DXGI_FORMAT format, unsigned offset) const
        {
            for (const auto &entry : Entries)
                if (entry.IndexBufferSet) entry.IndexBufferSet(context, buffer, format, offset);
        }

        void VertexBuffersSet(ID3D11DeviceContext *context, unsigned start, unsigned count,
            ID3D11Buffer *const *buffers, const unsigned *strides, const unsigned *offsets) const
        {
            for (const auto &entry : Entries)
                if (entry.VertexBuffersSet) entry.VertexBuffersSet(context, start, count, buffers, strides, offsets);
        }

        void RenderTargetsSet(ID3D11DeviceContext *context, unsigned count,
            ID3D11RenderTargetView *const *views, ID3D11DepthStencilView *depth) const
        {
            for (const auto &entry : Entries)
                if (entry.RenderTargetsSet) entry.RenderTargetsSet(context, count, views, depth);
        }

        void DepthStencilClearing(ID3D11DeviceContext *context, ID3D11DepthStencilView *view,
            unsigned flags, FLOAT depth, UINT8 stencil) const
        {
            for (const auto &entry : Entries)
                if (entry.DepthStencilClearing) entry.DepthStencilClearing(context, view, flags, depth, stencil);
        }

        void CommandListExecuted(ID3D11DeviceContext *context, ID3D11CommandList *commands, BOOL restore) const
        {
            for (const auto &entry : Entries)
                if (entry.CommandListExecuted) entry.CommandListExecuted(context, commands, restore);
        }

        void CommandListFinished(ID3D11DeviceContext *context, BOOL restore, ID3D11CommandList *commands) const
        {
            for (const auto &entry : Entries)
                if (entry.CommandListFinished) entry.CommandListFinished(context, restore, commands);
        }
    };
}
