#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <d3d11.h>
#include <wrl/client.h>
#include <nlohmann/json.hpp>

namespace MGS1HUDDraw
{
    inline nlohmann::json Snapshot(
        ID3D11DeviceContext *context, unsigned count, unsigned start, bool indexed = false, int base = 0)
    {
        nlohmann::json record { { "context", reinterpret_cast<uintptr_t>(context) },
            { "context_type", static_cast<unsigned>(context->GetType()) },
            { "draw_kind", indexed ? "DrawIndexed" : "Draw" }, { indexed ? "index_count" : "vertex_count", count },
            { indexed ? "start_index" : "start_vertex", start }, { "state_available", true } };
        if (indexed) {
            record["base_vertex"] = base;
        }
        D3D11_PRIMITIVE_TOPOLOGY topology;
        context->IAGetPrimitiveTopology(&topology);
        record["topology"] = static_cast<unsigned>(topology);
        Microsoft::WRL::ComPtr<ID3D11DepthStencilState> depthState;
        Microsoft::WRL::ComPtr<ID3D11DepthStencilView> depthView;
        unsigned stencilRef = 0;
        context->OMGetDepthStencilState(depthState.GetAddressOf(), &stencilRef);
        context->OMGetRenderTargets(0, nullptr, depthView.GetAddressOf());
        D3D11_DEPTH_STENCIL_DESC depthDesc {};
        if (depthState) {
            depthState->GetDesc(&depthDesc);
        } else {
            depthDesc.DepthEnable = TRUE;
            depthDesc.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
            depthDesc.DepthFunc = D3D11_COMPARISON_LESS;
        }
        record["depth_stencil"] = { { "view", reinterpret_cast<uintptr_t>(depthView.Get()) },
            { "depth_enabled", depthDesc.DepthEnable != FALSE },
            { "depth_func", static_cast<unsigned>(depthDesc.DepthFunc) },
            { "depth_write_mask", static_cast<unsigned>(depthDesc.DepthWriteMask) },
            { "stencil_enabled", depthDesc.StencilEnable != FALSE }, { "stencil_ref", stencilRef } };
        Microsoft::WRL::ComPtr<ID3D11BlendState> blend;
        std::array<float, 4> blendFactor {};
        unsigned sampleMask = 0;
        context->OMGetBlendState(blend.GetAddressOf(), blendFactor.data(), &sampleMask);
        D3D11_BLEND_DESC blendDesc {};
        if (blend) {
            blend->GetDesc(&blendDesc);
        } else {
            blendDesc.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
        }
        const auto & color = blendDesc.RenderTarget[0];
        record["blend"] = { { "enabled", color.BlendEnable != FALSE }, { "src", static_cast<unsigned>(color.SrcBlend) },
            { "dst", static_cast<unsigned>(color.DestBlend) }, { "op", static_cast<unsigned>(color.BlendOp) },
            { "src_alpha", static_cast<unsigned>(color.SrcBlendAlpha) },
            { "dst_alpha", static_cast<unsigned>(color.DestBlendAlpha) },
            { "alpha_op", static_cast<unsigned>(color.BlendOpAlpha) }, { "write_mask", color.RenderTargetWriteMask },
            { "alpha_to_coverage", blendDesc.AlphaToCoverageEnable != FALSE }, { "factor", blendFactor },
            { "sample_mask", sampleMask } };

        Microsoft::WRL::ComPtr<ID3D11RenderTargetView> target;
        context->OMGetRenderTargets(1, target.GetAddressOf(), nullptr);
        record["target_slot_0"] = nullptr;
        if (target) {
            Microsoft::WRL::ComPtr<ID3D11Resource> resource;
            target->GetResource(resource.GetAddressOf());
            Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
            if (SUCCEEDED(resource.As(&texture))) {
                D3D11_TEXTURE2D_DESC desc {};
                texture->GetDesc(&desc);
                D3D11_RENDER_TARGET_VIEW_DESC view {};
                target->GetDesc(&view);
                unsigned mip = 0;
                if (view.ViewDimension == D3D11_RTV_DIMENSION_TEXTURE2D) {
                    mip = view.Texture2D.MipSlice;
                }
                if (view.ViewDimension == D3D11_RTV_DIMENSION_TEXTURE2DARRAY) {
                    mip = view.Texture2DArray.MipSlice;
                }
                record["target_slot_0"] = { { "resource", reinterpret_cast<uintptr_t>(texture.Get()) },
                    { "texture_size", { desc.Width, desc.Height } },
                    { "view_size", { (std::max)(1u, desc.Width >> mip), (std::max)(1u, desc.Height >> mip) } },
                    { "mip", mip }, { "format", static_cast<unsigned>(desc.Format) },
                    { "samples", desc.SampleDesc.Count } };
            }
        }
        std::array<D3D11_VIEWPORT, D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE> viewports {};
        unsigned viewportCount = static_cast<unsigned>(viewports.size());
        context->RSGetViewports(&viewportCount, viewports.data());
        record["viewports"] = nlohmann::json::array();
        for (unsigned index = 0; index < viewportCount; ++index) {
            const auto & viewport = viewports[index];
            record["viewports"].push_back({ viewport.TopLeftX, viewport.TopLeftY, viewport.Width, viewport.Height,
                viewport.MinDepth, viewport.MaxDepth });
        }
        std::array<D3D11_RECT, D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE> scissors {};
        unsigned scissorCount = static_cast<unsigned>(scissors.size());
        context->RSGetScissorRects(&scissorCount, scissors.data());
        record["scissors"] = nlohmann::json::array();
        for (unsigned index = 0; index < scissorCount; ++index) {
            record["scissors"].push_back(
                { scissors[index].left, scissors[index].top, scissors[index].right, scissors[index].bottom });
        }
        Microsoft::WRL::ComPtr<ID3D11RasterizerState> rasterizer;
        context->RSGetState(rasterizer.GetAddressOf());
        D3D11_RASTERIZER_DESC rasterizerDesc {};
        if (rasterizer) {
            rasterizer->GetDesc(&rasterizerDesc);
        }
        record["scissor_enabled"] = rasterizerDesc.ScissorEnable != FALSE;

        Microsoft::WRL::ComPtr<ID3D11Buffer> buffer;
        unsigned stride = 0, offset = 0;
        context->IAGetVertexBuffers(0, 1, buffer.GetAddressOf(), &stride, &offset);
        record["vertex_slot_0"] = nullptr;
        if (buffer) {
            D3D11_BUFFER_DESC desc {};
            buffer->GetDesc(&desc);
            record["vertex_slot_0"] = { { "resource", reinterpret_cast<uintptr_t>(buffer.Get()) },
                { "bytes", desc.ByteWidth }, { "stride", stride }, { "offset", offset } };
        }
        if (indexed) {
            Microsoft::WRL::ComPtr<ID3D11Buffer> indices;
            DXGI_FORMAT format = DXGI_FORMAT_UNKNOWN;
            unsigned indexOffset = 0;
            context->IAGetIndexBuffer(indices.GetAddressOf(), &format, &indexOffset);
            record["index_buffer"] = { { "resource", reinterpret_cast<uintptr_t>(indices.Get()) },
                { "format", static_cast<unsigned>(format) }, { "offset", indexOffset } };
        }
        Microsoft::WRL::ComPtr<ID3D11Buffer> constants;
        context->VSGetConstantBuffers(0, 1, constants.GetAddressOf());
        record["vertex_constants_slot_0"] = reinterpret_cast<uintptr_t>(constants.Get());
        Microsoft::WRL::ComPtr<ID3D11SamplerState> sampler;
        context->PSGetSamplers(0, 1, sampler.GetAddressOf());
        record["sampler_slot_0"] = nullptr;
        if (sampler) {
            D3D11_SAMPLER_DESC desc {};
            sampler->GetDesc(&desc);
            record["sampler_slot_0"] = { { "filter", static_cast<unsigned>(desc.Filter) },
                { "address_u", static_cast<unsigned>(desc.AddressU) },
                { "address_v", static_cast<unsigned>(desc.AddressV) } };
        }
        Microsoft::WRL::ComPtr<ID3D11VertexShader> vertexShader;
        Microsoft::WRL::ComPtr<ID3D11PixelShader> pixelShader;
        context->VSGetShader(vertexShader.GetAddressOf(), nullptr, nullptr);
        context->PSGetShader(pixelShader.GetAddressOf(), nullptr, nullptr);
        record["vertex_shader"] = reinterpret_cast<uintptr_t>(vertexShader.Get());
        record["pixel_shader"] = reinterpret_cast<uintptr_t>(pixelShader.Get());
        record["pixel_resources"] = nlohmann::json::array();
        std::array<ID3D11ShaderResourceView *, 8> resources {};
        context->PSGetShaderResources(0, static_cast<unsigned>(resources.size()), resources.data());
        for (unsigned slot = 0; slot < resources.size(); ++slot) {
            Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> view;
            view.Attach(resources[slot]);
            if (!view) {
                continue;
            }
            Microsoft::WRL::ComPtr<ID3D11Resource> resource;
            view->GetResource(resource.GetAddressOf());
            nlohmann::json input { { "slot", slot }, { "resource", reinterpret_cast<uintptr_t>(resource.Get()) } };
            Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
            if (SUCCEEDED(resource.As(&texture))) {
                D3D11_TEXTURE2D_DESC desc {};
                texture->GetDesc(&desc);
                input["size"] = { desc.Width, desc.Height };
                input["format"] = static_cast<unsigned>(desc.Format);
            }
            record["pixel_resources"].push_back(std::move(input));
        }
        return record;
    }
} // namespace MGS1HUDDraw