#include "m2fix.h"

#include "dx11.h"
#include "color_correction.hpp"

#if defined(M2FIX_USE_IMGUI)
#include "imgui.h"
#include "backends/imgui_impl_win32.h"
#include "backends/imgui_impl_dx11.h"
#endif

bool DX11::HookDevice(ID3D11Device *device)
{
    Callbacks.Start();
    auto &hooks = M2Hook::GetInstance();
    bool installed = true;
#define DEVICE_HOOK(name) installed = hooks.VirtualInlineHook<0, DX11::Device::name>( \
    device, &ID3D11Device::name, "[D3D11] ID3D11Device::" #name, false) && installed
    DEVICE_HOOK(CreateBuffer);
    DEVICE_HOOK(CreateTexture2D);
    DEVICE_HOOK(CreateVertexShader);
    DEVICE_HOOK(CreatePixelShader);
    DEVICE_HOOK(CreateShaderResourceView);
    DEVICE_HOOK(CreateRenderTargetView);
    DEVICE_HOOK(CreateSamplerState);
    DEVICE_HOOK(CreateDeferredContext);
#undef DEVICE_HOOK
    if (installed) spdlog::info("[D3D11] Device hooks succeeded.");
    if (installed) Callbacks.DeviceCreated(device);
    return installed;
}

template<class Context, unsigned Variant>
bool DX11::HookContext(ID3D11DeviceContext *context, const char *label)
{
    auto &hooks = M2Hook::GetInstance();
    bool installed = true;
#define CONTEXT_HOOK(name) installed = hooks.VirtualInlineHook<Variant, Context::name>( \
    context, &ID3D11DeviceContext::name, std::format("[D3D11] ID3D11DeviceContext::" #name " ({})", label).c_str(), false) \
    && installed
    CONTEXT_HOOK(Map);
    CONTEXT_HOOK(Unmap);
    CONTEXT_HOOK(CopyResource);
    CONTEXT_HOOK(CopySubresourceRegion);
    CONTEXT_HOOK(UpdateSubresource);
    CONTEXT_HOOK(ClearRenderTargetView);
    CONTEXT_HOOK(ClearDepthStencilView);
    CONTEXT_HOOK(Draw);
    CONTEXT_HOOK(DrawIndexed);
    CONTEXT_HOOK(VSSetShaderResources);
    CONTEXT_HOOK(PSSetShaderResources);
    CONTEXT_HOOK(VSSetSamplers);
    CONTEXT_HOOK(PSSetSamplers);
    CONTEXT_HOOK(RSSetViewports);
    CONTEXT_HOOK(RSSetScissorRects);
    CONTEXT_HOOK(VSSetShader);
    CONTEXT_HOOK(PSSetShader);
    CONTEXT_HOOK(IASetPrimitiveTopology);
    CONTEXT_HOOK(IASetInputLayout);
    CONTEXT_HOOK(IASetIndexBuffer);
    CONTEXT_HOOK(IASetVertexBuffers);
    CONTEXT_HOOK(OMSetRenderTargets);
    CONTEXT_HOOK(ExecuteCommandList);
    CONTEXT_HOOK(FinishCommandList);
#undef CONTEXT_HOOK
    return installed;
}

bool DX11::HookContext(ID3D11DeviceContext *context)
{
    Callbacks.Start();
    const bool installed = context->GetType() == D3D11_DEVICE_CONTEXT_DEFERRED
        ? HookContext<Deferred, 3>(context, "deferred")
        : HookImmediateDispatch(context, [context]<unsigned Variant>() {
            return HookContext<Immediate, Variant>(context, "immediate");
        });
    if (installed) spdlog::info("[D3D11] {} context hooks succeeded.",
        context->GetType() == D3D11_DEVICE_CONTEXT_DEFERRED ? "Deferred" : "Immediate");
    if (installed) Callbacks.ContextCreated(context);
    return installed;
}

bool DX11::HookSwapChain(IDXGISwapChain *swapChain)
{
    if (!swapChain) return false;
    swapChainHooked = M2Hook::GetInstance().VirtualInlineHook<0, DX11::SwapChain::Present>(
        swapChain, &IDXGISwapChain::Present, "[D3D11] IDXGISwapChain::Present");
    Microsoft::WRL::ComPtr<IDXGISwapChain1> swapChain1;
    if (SUCCEEDED(swapChain->QueryInterface(IID_PPV_ARGS(&swapChain1)))) {
        swapChainHooked = M2Hook::GetInstance().VirtualInlineHook<1, DX11::SwapChain::Present1>(
            swapChain1.Get(), &IDXGISwapChain1::Present1,
            "[D3D11] IDXGISwapChain1::Present1") && swapChainHooked;
    }
    return swapChainHooked;
}

bool DX11::HookFactory(IDXGIFactory *factory)
{
    if (!factory) return false;
    auto &hooks = M2Hook::GetInstance();
    bool installed = hooks.VirtualTableHook(factory, "[D3D11] IDXGIFactory")
        && hooks.VirtualHook(factory, &IDXGIFactory::CreateSwapChain,
            DX11::Factory::CreateSwapChain, "[D3D11] IDXGIFactory::CreateSwapChain");
    Microsoft::WRL::ComPtr<IDXGIFactory2> factory2;
    if (SUCCEEDED(factory->QueryInterface(IID_PPV_ARGS(&factory2)))) {
        installed = hooks.VirtualTableHook(factory2.Get(), "[D3D11] IDXGIFactory2")
            && hooks.VirtualHook(factory2.Get(), &IDXGIFactory2::CreateSwapChainForHwnd,
                DX11::Factory::CreateSwapChainForHwnd,
                "[D3D11] IDXGIFactory2::CreateSwapChainForHwnd") && installed;
    }
    return installed;
}

HRESULT WINAPI DX11::Factory::CreateSwapChain(
    IDXGIFactory *factory, IUnknown *device, const DXGI_SWAP_CHAIN_DESC *desc, IDXGISwapChain **swapChain)
{
    const auto result = M2Hook::GetInstance().VirtualInvoke<HRESULT>(
        CreateSwapChain, factory, device, desc, swapChain);
    if (SUCCEEDED(result) && swapChain && *swapChain && !swapChainHooked) HookSwapChain(*swapChain);
    return result;
}

HRESULT WINAPI DX11::Factory::CreateSwapChainForHwnd(
    IDXGIFactory2 *factory, IUnknown *device, HWND window, const DXGI_SWAP_CHAIN_DESC1 *desc,
    const DXGI_SWAP_CHAIN_FULLSCREEN_DESC *fullscreen, IDXGIOutput *restrictToOutput,
    IDXGISwapChain1 **swapChain)
{
    const auto result = M2Hook::GetInstance().VirtualInvoke<HRESULT>(
        CreateSwapChainForHwnd, factory, device, window, desc, fullscreen, restrictToOutput, swapChain);
    if (SUCCEEDED(result) && swapChain && *swapChain && !swapChainHooked) HookSwapChain(*swapChain);
    return result;
}

HRESULT WINAPI DX11::CreateDXGIFactory(const IID &riid, void **factory)
{
    const auto result = M2Hook::GetInstance().Invoke<HRESULT>(CreateDXGIFactory, riid, factory);
    if (SUCCEEDED(result) && factory && *factory) {
        Microsoft::WRL::ComPtr<IDXGIFactory> dxgi;
        if (SUCCEEDED(static_cast<IUnknown *>(*factory)->QueryInterface(IID_PPV_ARGS(&dxgi))))
            HookFactory(dxgi.Get());
    }
    return result;
}

HRESULT WINAPI DX11::CreateDXGIFactory1(const IID &riid, void **factory)
{
    const auto result = M2Hook::GetInstance().Invoke<HRESULT>(CreateDXGIFactory1, riid, factory);
    if (SUCCEEDED(result) && factory && *factory) {
        Microsoft::WRL::ComPtr<IDXGIFactory> dxgi;
        if (SUCCEEDED(static_cast<IUnknown *>(*factory)->QueryInterface(IID_PPV_ARGS(&dxgi))))
            HookFactory(dxgi.Get());
    }
    return result;
}

HRESULT WINAPI DX11::CreateDXGIFactory2(UINT flags, const IID &riid, void **factory)
{
    const auto result = M2Hook::GetInstance().Invoke<HRESULT>(CreateDXGIFactory2, flags, riid, factory);
    if (SUCCEEDED(result) && factory && *factory) {
        Microsoft::WRL::ComPtr<IDXGIFactory> dxgi;
        if (SUCCEEDED(static_cast<IUnknown *>(*factory)->QueryInterface(IID_PPV_ARGS(&dxgi))))
            HookFactory(dxgi.Get());
    }
    return result;
}

HRESULT WINAPI DX11::Device::CreateBuffer(ID3D11Device *device, const D3D11_BUFFER_DESC *desc,
    const D3D11_SUBRESOURCE_DATA *data, ID3D11Buffer **buffer)
{
    return GetInstance().CreateBuffer(CreateBuffer, device, desc, data, buffer);
}

HRESULT WINAPI DX11::CreateBuffer(
    HRESULT (WINAPI *function)(ID3D11Device *, const D3D11_BUFFER_DESC *, const D3D11_SUBRESOURCE_DATA *, ID3D11Buffer **),
    ID3D11Device *device, const D3D11_BUFFER_DESC *desc, const D3D11_SUBRESOURCE_DATA *data, ID3D11Buffer **buffer)
{
    const auto result = M2Hook::GetInstance().VirtualInvoke<HRESULT>(function, device, desc, data, buffer);
    if (!overlayRendering && SUCCEEDED(result) && buffer && *buffer)
        Callbacks.BufferCreated(desc, data, *buffer);
    return result;
}

HRESULT WINAPI DX11::Immediate::Map(ID3D11DeviceContext *context, ID3D11Resource *resource,
    UINT subresource, D3D11_MAP type, UINT flags, D3D11_MAPPED_SUBRESOURCE *mapped)
{
    return GetInstance().Map(Map, context, resource, subresource, type, flags, mapped);
}

HRESULT WINAPI DX11::Deferred::Map(ID3D11DeviceContext *context, ID3D11Resource *resource,
    UINT subresource, D3D11_MAP type, UINT flags, D3D11_MAPPED_SUBRESOURCE *mapped)
{
    return GetInstance().Map(Map, context, resource, subresource, type, flags, mapped);
}

HRESULT WINAPI DX11::Map(
    HRESULT (WINAPI *function)(ID3D11DeviceContext *, ID3D11Resource *, UINT, D3D11_MAP, UINT, D3D11_MAPPED_SUBRESOURCE *),
    ID3D11DeviceContext *context, ID3D11Resource *resource, UINT subresource, D3D11_MAP type,
    UINT flags, D3D11_MAPPED_SUBRESOURCE *mapped)
{
    const auto result = M2Hook::GetInstance().VirtualInvoke<HRESULT>(
        function, context, resource, subresource, type, flags, mapped);
    if (!overlayRendering && SUCCEEDED(result) && mapped && mapped->pData)
        Callbacks.Mapped(context, resource, subresource, type, mapped);
    return result;
}

void WINAPI DX11::Immediate::Unmap(ID3D11DeviceContext *context, ID3D11Resource *resource, UINT subresource)
{
    GetInstance().Unmap(Unmap, context, resource, subresource);
}

void WINAPI DX11::Deferred::Unmap(ID3D11DeviceContext *context, ID3D11Resource *resource, UINT subresource)
{
    GetInstance().Unmap(Unmap, context, resource, subresource);
}

void WINAPI DX11::Unmap(void (WINAPI *function)(ID3D11DeviceContext *, ID3D11Resource *, UINT),
    ID3D11DeviceContext *context, ID3D11Resource *resource, UINT subresource)
{
    if (!overlayRendering) Callbacks.Unmapping(context, resource, subresource);
    M2Hook::GetInstance().VirtualInvoke<void>(function, context, resource, subresource);
    if (!overlayRendering) Callbacks.Unmapped(context, resource, subresource);
}

void WINAPI DX11::Immediate::CopyResource(ID3D11DeviceContext *context,
    ID3D11Resource *destination, ID3D11Resource *source)
{
    GetInstance().CopyResource(CopyResource, context, destination, source);
}

void WINAPI DX11::Deferred::CopyResource(ID3D11DeviceContext *context,
    ID3D11Resource *destination, ID3D11Resource *source)
{
    GetInstance().CopyResource(CopyResource, context, destination, source);
}

void WINAPI DX11::CopyResource(
    void (WINAPI *function)(ID3D11DeviceContext *, ID3D11Resource *, ID3D11Resource *),
    ID3D11DeviceContext *context, ID3D11Resource *destination, ID3D11Resource *source)
{
    M2Hook::GetInstance().VirtualInvoke<void>(function, context, destination, source);
    if (!overlayRendering) Callbacks.Copied(context, {destination, source, true});
}

HRESULT WINAPI DX11::Device::CreateTexture2D(
    ID3D11Device           *pDevice,
    D3D11_TEXTURE2D_DESC   *pDesc,
    D3D11_SUBRESOURCE_DATA *pInitialData,
    ID3D11Texture2D        **ppTexture2D
) {
    return DX11::GetInstance().CreateTexture2D(
        DX11::Device::CreateTexture2D,
        pDevice,
        pDesc,
        pInitialData,
        ppTexture2D
    );
}

HRESULT WINAPI DX11::CreateTexture2D(
    HRESULT (WINAPI *pFunction)(
        ID3D11Device           *pDevice,
        D3D11_TEXTURE2D_DESC   *pDesc,
        D3D11_SUBRESOURCE_DATA *pInitialData,
        ID3D11Texture2D        **ppTexture2D
    ),
    ID3D11Device           *pDevice,
    D3D11_TEXTURE2D_DESC   *pDesc,
    D3D11_SUBRESOURCE_DATA *pInitialData,
    ID3D11Texture2D        **ppTexture2D
) {
    HRESULT res = M2Hook::GetInstance().VirtualInvoke<HRESULT>(
        pFunction,
        pDevice,
        pDesc,
        pInitialData,
        ppTexture2D
    );
    if (FAILED(res) || !ppTexture2D || !*ppTexture2D) return res;
    Callbacks.Texture2DCreated(pDevice, pDesc, pInitialData, *ppTexture2D);
    return res;
}

HRESULT WINAPI DX11::Device::CreateVertexShader(
    ID3D11Device       *pDevice,
    void               *pShaderBytecode,
    SIZE_T             BytecodeLength,
    ID3D11ClassLinkage *pClassLinkage,
    ID3D11VertexShader **ppVertexShader
) {
    return DX11::GetInstance().CreateVertexShader(
        DX11::Device::CreateVertexShader,
        pDevice,
        pShaderBytecode,
        BytecodeLength,
        pClassLinkage,
        ppVertexShader
    );
}

HRESULT WINAPI DX11::CreateVertexShader(
    HRESULT (WINAPI *pFunction)(
        ID3D11Device       *pDevice,
        void               *pShaderBytecode,
        SIZE_T             BytecodeLength,
        ID3D11ClassLinkage *pClassLinkage,
        ID3D11VertexShader **ppVertexShader
    ),
    ID3D11Device       *pDevice,
    void               *pShaderBytecode,
    SIZE_T             BytecodeLength,
    ID3D11ClassLinkage *pClassLinkage,
    ID3D11VertexShader **ppVertexShader
) {
    HRESULT res = M2Hook::GetInstance().VirtualInvoke<HRESULT>(
        pFunction,
        pDevice,
        pShaderBytecode,
        BytecodeLength,
        pClassLinkage,
        ppVertexShader
    );

    if (FAILED(res) || !ppVertexShader || !*ppVertexShader) return res;
    Callbacks.VertexShaderCreated(pDevice, pShaderBytecode, BytecodeLength, pClassLinkage, *ppVertexShader);
    ID3D11VertexShader *pVertexShader = *ppVertexShader;
    if (M2Config::iRendererLevel >= 3) {
        spdlog::info("[D3D11] ID3D11Device::CreateVertexShader({}, {}) -> {}",
            fmt::ptr(pShaderBytecode),
            BytecodeLength,
            fmt::ptr(pVertexShader)
        );
    }

    return res;
}

HRESULT WINAPI DX11::Device::CreatePixelShader(
    ID3D11Device       *pDevice,
    void               *pShaderBytecode,
    SIZE_T             BytecodeLength,
    ID3D11ClassLinkage *pClassLinkage,
    ID3D11PixelShader  **ppPixelShader
) {
    return DX11::GetInstance().CreatePixelShader(
        DX11::Device::CreatePixelShader,
        pDevice,
        pShaderBytecode,
        BytecodeLength,
        pClassLinkage,
        ppPixelShader
    );
}

HRESULT WINAPI DX11::CreatePixelShader(
    HRESULT (WINAPI *pFunction)(
        ID3D11Device       *pDevice,
        void               *pShaderBytecode,
        SIZE_T             BytecodeLength,
        ID3D11ClassLinkage *pClassLinkage,
        ID3D11PixelShader  **ppPixelShader
    ),
    ID3D11Device       *pDevice,
    void               *pShaderBytecode,
    SIZE_T             BytecodeLength,
    ID3D11ClassLinkage *pClassLinkage,
    ID3D11PixelShader  **ppPixelShader
) {
    HRESULT res = M2Hook::GetInstance().VirtualInvoke<HRESULT>(
        pFunction,
        pDevice,
        pShaderBytecode,
        BytecodeLength,
        pClassLinkage,
        ppPixelShader
    );

    if (FAILED(res) || !ppPixelShader || !*ppPixelShader) return res;
    Callbacks.PixelShaderCreated(pDevice, pShaderBytecode, BytecodeLength, pClassLinkage, *ppPixelShader);
    ID3D11PixelShader *pPixelShader = *ppPixelShader;
    if (M2Config::iRendererLevel >= 3) {
        spdlog::info("[D3D11] ID3D11Device::CreatePixelShader({}, {}) -> {}",
            fmt::ptr(pShaderBytecode),
            BytecodeLength,
            fmt::ptr(pPixelShader)
        );
    }

    return res;
}

void WINAPI DX11::Immediate::UpdateSubresource(
    ID3D11DeviceContext *pContext,
    ID3D11Resource      *pDstResource,
    UINT                DstSubresource,
    D3D11_BOX           *pDstBox,
    void                *pSrcData,
    UINT                SrcRowPitch,
    UINT                SrcDepthPitch
) {
    return DX11::GetInstance().UpdateSubresource(
        DX11::Immediate::UpdateSubresource,
        pContext,
        pDstResource,
        DstSubresource,
        pDstBox,
        pSrcData,
        SrcRowPitch,
        SrcDepthPitch
    );
}

void WINAPI DX11::Deferred::UpdateSubresource(
    ID3D11DeviceContext *pContext,
    ID3D11Resource      *pDstResource,
    UINT                DstSubresource,
    D3D11_BOX           *pDstBox,
    void                *pSrcData,
    UINT                SrcRowPitch,
    UINT                SrcDepthPitch
) {
    return DX11::GetInstance().UpdateSubresource(
        DX11::Deferred::UpdateSubresource,
        pContext,
        pDstResource,
        DstSubresource,
        pDstBox,
        pSrcData,
        SrcRowPitch,
        SrcDepthPitch
    );
}

void WINAPI DX11::UpdateSubresource(
    void (WINAPI *pFunction)(
        ID3D11DeviceContext *pContext,
        ID3D11Resource      *pDstResource,
        UINT                DstSubresource,
        D3D11_BOX           *pDstBox,
        void                *pSrcData,
        UINT                SrcRowPitch,
        UINT                SrcDepthPitch
    ),
    ID3D11DeviceContext *pContext,
    ID3D11Resource      *pDstResource,
    UINT                DstSubresource,
    D3D11_BOX           *pDstBox,
    void                *pSrcData,
    UINT                SrcRowPitch,
    UINT                SrcDepthPitch
) {
    if (M2Config::iRendererLevel >= 2) {
        spdlog::info("[D3D11] ID3D11DeviceContext::UpdateSubresource({}, {})",
            fmt::ptr(pDstResource),
            fmt::ptr(pSrcData)
        );
    }

    M2Hook::GetInstance().VirtualInvoke<void>(
        pFunction,
        pContext,
        pDstResource,
        DstSubresource,
        pDstBox,
        pSrcData,
        SrcRowPitch,
        SrcDepthPitch
    );

    if (!overlayRendering)
        Callbacks.Updated(pContext, pDstResource, DstSubresource, pDstBox, pSrcData, SrcRowPitch, SrcDepthPitch);
}

void WINAPI DX11::Immediate::CopySubresourceRegion(
    ID3D11DeviceContext *pContext,
    ID3D11Resource      *pDstResource,
    UINT                DstSubresource,
    UINT                DstX,
    UINT                DstY,
    UINT                DstZ,
    ID3D11Resource      *pSrcResource,
    UINT                SrcSubresource,
    D3D11_BOX           *pSrcBox
) {
    return DX11::GetInstance().CopySubresourceRegion(
        DX11::Immediate::CopySubresourceRegion,
        pContext,
        pDstResource,
        DstSubresource,
        DstX,
        DstY,
        DstZ,
        pSrcResource,
        SrcSubresource,
        pSrcBox
    );
}

void WINAPI DX11::Deferred::CopySubresourceRegion(
    ID3D11DeviceContext *pContext,
    ID3D11Resource      *pDstResource,
    UINT                DstSubresource,
    UINT                DstX,
    UINT                DstY,
    UINT                DstZ,
    ID3D11Resource      *pSrcResource,
    UINT                SrcSubresource,
    D3D11_BOX           *pSrcBox
) {
    return DX11::GetInstance().CopySubresourceRegion(
        DX11::Deferred::CopySubresourceRegion,
        pContext,
        pDstResource,
        DstSubresource,
        DstX,
        DstY,
        DstZ,
        pSrcResource,
        SrcSubresource,
        pSrcBox
    );
}

void WINAPI DX11::CopySubresourceRegion(
    void (WINAPI *pFunction)(
        ID3D11DeviceContext *pContext,
        ID3D11Resource      *pDstResource,
        UINT                DstSubresource,
        UINT                DstX,
        UINT                DstY,
        UINT                DstZ,
        ID3D11Resource      *pSrcResource,
        UINT                SrcSubresource,
        D3D11_BOX           *pSrcBox
    ),
    ID3D11DeviceContext *pContext,
    ID3D11Resource      *pDstResource,
    UINT                DstSubresource,
    UINT                DstX,
    UINT                DstY,
    UINT                DstZ,
    ID3D11Resource      *pSrcResource,
    UINT                SrcSubresource,
    D3D11_BOX           *pSrcBox
) {
    M2Hook::GetInstance().VirtualInvoke<void>(
        pFunction,
        pContext,
        pDstResource,
        DstSubresource,
        DstX,
        DstY,
        DstZ,
        pSrcResource,
        SrcSubresource,
        pSrcBox
    );
    if (!overlayRendering)
        Callbacks.Copied(pContext, {
            pDstResource, pSrcResource, false, DstSubresource, DstX, DstY, DstZ, SrcSubresource, pSrcBox});
}

HRESULT WINAPI DX11::Device::CreateRenderTargetView(
    ID3D11Device                  *pDevice,
    ID3D11Resource                *pResource,
    D3D11_RENDER_TARGET_VIEW_DESC *pDesc,
    ID3D11RenderTargetView        **ppRTView
) {
    return DX11::GetInstance().CreateRenderTargetView(
        DX11::Device::CreateRenderTargetView,
        pDevice,
        pResource,
        pDesc,
        ppRTView
    );
}

HRESULT WINAPI DX11::CreateRenderTargetView(
    HRESULT (WINAPI *pFunction)(
        ID3D11Device                  *pDevice,
        ID3D11Resource                *pResource,
        D3D11_RENDER_TARGET_VIEW_DESC *pDesc,
        ID3D11RenderTargetView        **ppRTView
    ),
    ID3D11Device                  *pDevice,
    ID3D11Resource                *pResource,
    D3D11_RENDER_TARGET_VIEW_DESC *pDesc,
    ID3D11RenderTargetView        **ppRTView
) {
    HRESULT res = M2Hook::GetInstance().VirtualInvoke<HRESULT>(
        pFunction,
        pDevice,
        pResource,
        pDesc,
        ppRTView
    );

    if (FAILED(res) || !ppRTView || !*ppRTView) return res;
    Callbacks.RenderTargetViewCreated(pDevice, pResource, pDesc, *ppRTView);
    ID3D11RenderTargetView *pRTView = *ppRTView;
    if (M2Config::iRendererLevel >= 2) {
        spdlog::info("[D3D11] ID3D11Device::CreateRenderTargetView({}, {}) -> {}",
            fmt::ptr(pResource),
            fmt::ptr(pDesc),
            fmt::ptr(pRTView)
        );
    }

    return res;
}

HRESULT WINAPI DX11::Device::CreateShaderResourceView(
    ID3D11Device                    *pDevice,
    ID3D11Resource                  *pResource,
    D3D11_SHADER_RESOURCE_VIEW_DESC *pDesc,
    ID3D11ShaderResourceView        **ppSRView
) {
    return DX11::GetInstance().CreateShaderResourceView(
        DX11::Device::CreateShaderResourceView,
        pDevice,
        pResource,
        pDesc,
        ppSRView
    );
}

HRESULT WINAPI DX11::CreateShaderResourceView(
    HRESULT (WINAPI *pFunction)(
        ID3D11Device                    *pDevice,
        ID3D11Resource                  *pResource,
        D3D11_SHADER_RESOURCE_VIEW_DESC *pDesc,
        ID3D11ShaderResourceView        **ppSRView
    ),
    ID3D11Device                    *pDevice,
    ID3D11Resource                  *pResource,
    D3D11_SHADER_RESOURCE_VIEW_DESC *pDesc,
    ID3D11ShaderResourceView        **ppSRView
) {
    HRESULT res = M2Hook::GetInstance().VirtualInvoke<HRESULT>(
        pFunction,
        pDevice,
        pResource,
        pDesc,
        ppSRView
    );

    if (FAILED(res) || !ppSRView || !*ppSRView) return res;
    Callbacks.ShaderResourceViewCreated(pDevice, pResource, pDesc, *ppSRView);
    if (M2Config::iRendererLevel >= 3) {
        spdlog::info("[D3D11] ID3D11Device::CreateShaderResourceView({}, {}) -> {}",
            fmt::ptr(pResource),
            fmt::ptr(pDesc),
            fmt::ptr(*ppSRView)
        );
    }

    return res;
}

HRESULT WINAPI DX11::Device::CreateSamplerState(
    ID3D11Device       *pDevice,
    D3D11_SAMPLER_DESC *pSamplerDesc,
    ID3D11SamplerState **ppSamplerState
) {
    return DX11::GetInstance().CreateSamplerState(
        DX11::Device::CreateSamplerState,
        pDevice,
        pSamplerDesc,
        ppSamplerState
    );
}

HRESULT WINAPI DX11::CreateSamplerState(
    HRESULT (WINAPI *pFunction)(
        ID3D11Device       *pDevice,
        D3D11_SAMPLER_DESC *pSamplerDesc,
        ID3D11SamplerState **ppSamplerState
    ),
    ID3D11Device       *pDevice,
    D3D11_SAMPLER_DESC *pSamplerDesc,
    ID3D11SamplerState **ppSamplerState
) {
    HRESULT res = M2Hook::GetInstance().VirtualInvoke<HRESULT>(
        pFunction,
        pDevice,
        pSamplerDesc,
        ppSamplerState
    );

    if (FAILED(res) || !ppSamplerState || !*ppSamplerState) return res;
    Callbacks.SamplerStateCreated(pDevice, pSamplerDesc, *ppSamplerState);
    ID3D11SamplerState *pSamplerState = *ppSamplerState;
    if (M2Config::iRendererLevel >= 2) {
        spdlog::info("[D3D11] ID3D11Device::CreateSamplerState({}) -> {}",
            fmt::ptr(pSamplerDesc),
            fmt::ptr(pSamplerState)
        );
    }

    return res;
}

void WINAPI DX11::Immediate::VSSetShaderResources(
    ID3D11DeviceContext      *pContext,
    UINT                     StartSlot,
    UINT                     NumViews,
    ID3D11ShaderResourceView **ppShaderResourceViews
) {
    return DX11::GetInstance().VSSetShaderResources(
        DX11::Immediate::VSSetShaderResources,
        pContext,
        StartSlot,
        NumViews,
        ppShaderResourceViews
    );
}

void WINAPI DX11::Deferred::VSSetShaderResources(
    ID3D11DeviceContext      *pContext,
    UINT                     StartSlot,
    UINT                     NumViews,
    ID3D11ShaderResourceView **ppShaderResourceViews
) {
    return DX11::GetInstance().VSSetShaderResources(
        DX11::Deferred::VSSetShaderResources,
        pContext,
        StartSlot,
        NumViews,
        ppShaderResourceViews
    );
}

void WINAPI DX11::VSSetShaderResources(
    void (WINAPI *pFunction)(
        ID3D11DeviceContext      *pContext,
        UINT                     StartSlot,
        UINT                     NumViews,
        ID3D11ShaderResourceView **ppShaderResourceViews
    ),
    ID3D11DeviceContext      *pContext,
    UINT                     StartSlot,
    UINT                     NumViews,
    ID3D11ShaderResourceView **ppShaderResourceViews
) {
    if (M2Config::iRendererLevel >= 3) {
        if (NumViews > 4) {
            spdlog::info("[D3D11] ID3D11DeviceContext::VSSetShaderResources({}, {})",
                NumViews,
                fmt::ptr(ppShaderResourceViews)
            );
        } else {
            for (UINT View = 0; View < NumViews; ++View) {
                spdlog::info("[D3D11] ID3D11DeviceContext::VSSetShaderResources({}->{}, {})",
                    NumViews,
                    View,
                    fmt::ptr(ppShaderResourceViews[View])
                );
            }
        }
    }

    M2Hook::GetInstance().VirtualInvoke<void>(
        pFunction,
        pContext,
        StartSlot,
        NumViews,
        ppShaderResourceViews
    );
    Callbacks.VSShaderResourcesSet(pContext, StartSlot, NumViews, ppShaderResourceViews);
}

void WINAPI DX11::Immediate::PSSetShaderResources(
    ID3D11DeviceContext      *pContext,
    UINT                     StartSlot,
    UINT                     NumViews,
    ID3D11ShaderResourceView **ppShaderResourceViews
) {
    return DX11::GetInstance().PSSetShaderResources(
        DX11::Immediate::PSSetShaderResources,
        pContext,
        StartSlot,
        NumViews,
        ppShaderResourceViews
    );
}

void WINAPI DX11::Deferred::PSSetShaderResources(
    ID3D11DeviceContext      *pContext,
    UINT                     StartSlot,
    UINT                     NumViews,
    ID3D11ShaderResourceView **ppShaderResourceViews
) {
    return DX11::GetInstance().PSSetShaderResources(
        DX11::Deferred::PSSetShaderResources,
        pContext,
        StartSlot,
        NumViews,
        ppShaderResourceViews
    );
}

void WINAPI DX11::PSSetShaderResources(
    void (WINAPI *pFunction)(
        ID3D11DeviceContext      *pContext,
        UINT                     StartSlot,
        UINT                     NumViews,
        ID3D11ShaderResourceView **ppShaderResourceViews
    ),
    ID3D11DeviceContext      *pContext,
    UINT                     StartSlot,
    UINT                     NumViews,
    ID3D11ShaderResourceView **ppShaderResourceViews
) {
    if (M2Config::iRendererLevel >= 3) {
        if (NumViews > 4) {
            spdlog::info("[D3D11] ID3D11DeviceContext::PSSetShaderResources({}, {})",
                NumViews,
                fmt::ptr(ppShaderResourceViews)
            );
        } else {
            for (UINT View = 0; View < NumViews; ++View) {
                spdlog::info("[D3D11] ID3D11DeviceContext::PSSetShaderResources({}->{}, {})",
                    NumViews,
                    View,
                    fmt::ptr(ppShaderResourceViews[View])
                );
            }
        }
    }

    M2Hook::GetInstance().VirtualInvoke<void>(
        pFunction,
        pContext,
        StartSlot,
        NumViews,
        ppShaderResourceViews
    );
    Callbacks.PSShaderResourcesSet(pContext, StartSlot, NumViews, ppShaderResourceViews);
}

void WINAPI DX11::Immediate::VSSetSamplers(
    ID3D11DeviceContext *pContext,
    UINT                StartSlot,
    UINT                NumSamplers,
    ID3D11SamplerState  **ppSamplers
) {
    return DX11::GetInstance().VSSetSamplers(
        DX11::Immediate::VSSetSamplers,
        pContext,
        StartSlot,
        NumSamplers,
        ppSamplers
    );
}

void WINAPI DX11::Deferred::VSSetSamplers(
    ID3D11DeviceContext *pContext,
    UINT                StartSlot,
    UINT                NumSamplers,
    ID3D11SamplerState  **ppSamplers
) {
    return DX11::GetInstance().VSSetSamplers(
        DX11::Deferred::VSSetSamplers,
        pContext,
        StartSlot,
        NumSamplers,
        ppSamplers
    );
}

void WINAPI DX11::VSSetSamplers(
    void (WINAPI *pFunction)(
        ID3D11DeviceContext *pContext,
        UINT                StartSlot,
        UINT                NumSamplers,
        ID3D11SamplerState  **ppSamplers
    ),
    ID3D11DeviceContext *pContext,
    UINT                StartSlot,
    UINT                NumSamplers,
    ID3D11SamplerState  **ppSamplers
) {
    if (M2Config::iRendererLevel >= 2) {
        for (UINT Sampler = 0; Sampler < NumSamplers; ++Sampler) {
            spdlog::info("[D3D11] ID3D11DeviceContext::VSSetSamplers({}->{}, {})",
                NumSamplers,
                Sampler,
                fmt::ptr(ppSamplers[Sampler])
            );
        }
    }

    M2Hook::GetInstance().VirtualInvoke<void>(
        pFunction,
        pContext,
        StartSlot,
        NumSamplers,
        ppSamplers
    );
    Callbacks.VSSamplersSet(pContext, StartSlot, NumSamplers, ppSamplers);
}

void WINAPI DX11::Immediate::PSSetSamplers(
    ID3D11DeviceContext *pContext,
    UINT                StartSlot,
    UINT                NumSamplers,
    ID3D11SamplerState  **ppSamplers
) {
    return DX11::GetInstance().PSSetSamplers(
        DX11::Immediate::PSSetSamplers,
        pContext,
        StartSlot,
        NumSamplers,
        ppSamplers
    );
}

void WINAPI DX11::Deferred::PSSetSamplers(
    ID3D11DeviceContext *pContext,
    UINT                StartSlot,
    UINT                NumSamplers,
    ID3D11SamplerState  **ppSamplers
) {
    return DX11::GetInstance().PSSetSamplers(
        DX11::Deferred::PSSetSamplers,
        pContext,
        StartSlot,
        NumSamplers,
        ppSamplers
    );
}

void WINAPI DX11::PSSetSamplers(
    void (WINAPI *pFunction)(
        ID3D11DeviceContext *pContext,
        UINT                StartSlot,
        UINT                NumSamplers,
        ID3D11SamplerState  **ppSamplers
    ),
    ID3D11DeviceContext *pContext,
    UINT                StartSlot,
    UINT                NumSamplers,
    ID3D11SamplerState  **ppSamplers
) {
    if (M2Config::iRendererLevel >= 2) {
        for (UINT Sampler = 0; Sampler < NumSamplers; ++Sampler) {
            spdlog::info("[D3D11] ID3D11DeviceContext::PSSetSamplers({}->{}, {})",
                NumSamplers,
                Sampler,
                fmt::ptr(ppSamplers[Sampler])
            );
        }
    }

    M2Hook::GetInstance().VirtualInvoke<void>(
        pFunction,
        pContext,
        StartSlot,
        NumSamplers,
        ppSamplers
    );
    Callbacks.PSSamplersSet(pContext, StartSlot, NumSamplers, ppSamplers);
}

void WINAPI DX11::Immediate::RSSetViewports(
    ID3D11DeviceContext *pContext,
    UINT                NumViewports,
    D3D11_VIEWPORT      *pViewports
) {
    return DX11::GetInstance().RSSetViewports(
        DX11::Immediate::RSSetViewports,
        pContext,
        NumViewports,
        pViewports
    );
}

void WINAPI DX11::Deferred::RSSetViewports(
    ID3D11DeviceContext *pContext,
    UINT                NumViewports,
    D3D11_VIEWPORT      *pViewports
) {
    return DX11::GetInstance().RSSetViewports(
        DX11::Deferred::RSSetViewports,
        pContext,
        NumViewports,
        pViewports
    );
}

void WINAPI DX11::RSSetViewports(
    void (WINAPI *pFunction)(
        ID3D11DeviceContext *pContext,
        UINT                NumViewports,
        D3D11_VIEWPORT      *pViewports
    ),
    ID3D11DeviceContext *pContext,
    UINT                NumViewports,
    D3D11_VIEWPORT      *pViewports
) {
    if (M2Config::iRendererLevel >= 2) {
        for (UINT Viewport = 0; Viewport < NumViewports; ++Viewport) {
            spdlog::info("[D3D11] ID3D11DeviceContext::RSSetViewports({}->{}, {} {} {} {})",
                NumViewports,
                Viewport,
                pViewports[Viewport].TopLeftX,
                pViewports[Viewport].TopLeftY,
                pViewports[Viewport].Width,
                pViewports[Viewport].Height
            );
        }
    }

    M2Hook::GetInstance().VirtualInvoke<void>(
        pFunction,
        pContext,
        NumViewports,
        pViewports
    );
    Callbacks.ViewportsSet(pContext, NumViewports, pViewports);
}

void WINAPI DX11::Immediate::RSSetScissorRects(
    ID3D11DeviceContext *pContext,
    UINT                NumRects,
    D3D11_RECT          *pRects
) {
    return DX11::GetInstance().RSSetScissorRects(
        DX11::Immediate::RSSetScissorRects,
        pContext,
        NumRects,
        pRects
    );
}

void WINAPI DX11::Deferred::RSSetScissorRects(
    ID3D11DeviceContext *pContext,
    UINT                NumRects,
    D3D11_RECT          *pRects
) {
    return DX11::GetInstance().RSSetScissorRects(
        DX11::Deferred::RSSetScissorRects,
        pContext,
        NumRects,
        pRects
    );
}

void WINAPI DX11::RSSetScissorRects(
    void (WINAPI *pFunction)(
        ID3D11DeviceContext *pContext,
        UINT                NumRects,
        D3D11_RECT          *pRects
    ),
    ID3D11DeviceContext *pContext,
    UINT                NumRects,
    D3D11_RECT          *pRects
) {
    if (M2Config::iRendererLevel >= 2) {
        for (UINT Rect = 0; Rect < NumRects; ++Rect) {
            spdlog::info("[D3D11] ID3D11DeviceContext::RSSetScissorRects({}->{}, {} {} {} {})",
                NumRects,
                Rect,
                pRects[Rect].left,
                pRects[Rect].top,
                pRects[Rect].right,
                pRects[Rect].bottom
            );
        }
    }

    M2Hook::GetInstance().VirtualInvoke<void>(
        pFunction,
        pContext,
        NumRects,
        pRects
    );
    Callbacks.ScissorRectsSet(pContext, NumRects, pRects);
}

void WINAPI DX11::Immediate::ClearRenderTargetView(
    ID3D11DeviceContext    *pContext,
    ID3D11RenderTargetView *pRenderTargetView,
    FLOAT                  ColorRGBA[4]
) {
    return DX11::GetInstance().ClearRenderTargetView(
        DX11::Immediate::ClearRenderTargetView,
        pContext,
        pRenderTargetView,
        ColorRGBA
    );
}

void WINAPI DX11::Deferred::ClearRenderTargetView(
    ID3D11DeviceContext    *pContext,
    ID3D11RenderTargetView *pRenderTargetView,
    FLOAT                  ColorRGBA[4]
) {
    return DX11::GetInstance().ClearRenderTargetView(
        DX11::Deferred::ClearRenderTargetView,
        pContext,
        pRenderTargetView,
        ColorRGBA
    );
}

void WINAPI DX11::ClearRenderTargetView(
    void (WINAPI *pFunction)(
        ID3D11DeviceContext    *pContext,
        ID3D11RenderTargetView *pRenderTargetView,
        FLOAT                  ColorRGBA[4]
    ),
    ID3D11DeviceContext    *pContext,
    ID3D11RenderTargetView *pRenderTargetView,
    FLOAT                  ColorRGBA[4]
) {
    if (M2Config::iRendererLevel >= 2) {
        spdlog::info("[D3D11] ID3D11DeviceContext::ClearRenderTargetView({}, {}, {}, {}, {})",
            fmt::ptr(pRenderTargetView),
            ColorRGBA[0],
            ColorRGBA[1],
            ColorRGBA[2],
            ColorRGBA[3]
        );
    }

    if (!overlayRendering) Callbacks.Clearing(pContext, pRenderTargetView, ColorRGBA);
    return M2Hook::GetInstance().VirtualInvoke<void>(
        pFunction,
        pContext,
        pRenderTargetView,
        ColorRGBA
    );
}

void WINAPI DX11::Immediate::Draw(
    ID3D11DeviceContext *pContext,
    UINT                VertexCount,
    UINT                StartVertexLocation
) {
    return DX11::GetInstance().Draw(
        DX11::Immediate::Draw,
        pContext,
        VertexCount,
        StartVertexLocation
    );
}

void WINAPI DX11::Deferred::Draw(
    ID3D11DeviceContext *pContext,
    UINT                VertexCount,
    UINT                StartVertexLocation
) {
    return DX11::GetInstance().Draw(
        DX11::Deferred::Draw,
        pContext,
        VertexCount,
        StartVertexLocation
    );
}

void WINAPI DX11::Draw(
    void (WINAPI *pFunction)(
        ID3D11DeviceContext *pContext,
        UINT                VertexCount,
        UINT                StartVertexLocation
    ),
    ID3D11DeviceContext *pContext,
    UINT                VertexCount,
    UINT                StartVertexLocation
) {
    const bool handled = !overlayRendering
        && Callbacks.Draw(pContext, VertexCount, StartVertexLocation);
    if (!handled) {
        if (M2Config::iRendererLevel >= 2) {
            spdlog::info("[D3D11] ID3D11DeviceContext::Draw({}, {})",
                VertexCount,
                StartVertexLocation
            );
        }
        M2Hook::GetInstance().VirtualInvoke<void>(
            pFunction,
            pContext,
            VertexCount,
            StartVertexLocation
        );
    }
    if (!overlayRendering) Callbacks.Drawn(pContext);
}

void WINAPI DX11::Immediate::VSSetShader(
    ID3D11DeviceContext *pContext,
    ID3D11VertexShader  *pVertexShader,
    ID3D11ClassInstance **ppClassInstances,
    UINT                NumClassInstances
) {
    return DX11::GetInstance().VSSetShader(
        DX11::Immediate::VSSetShader,
        pContext,
        pVertexShader,
        ppClassInstances,
        NumClassInstances
    );
}

void WINAPI DX11::Deferred::VSSetShader(
    ID3D11DeviceContext *pContext,
    ID3D11VertexShader  *pVertexShader,
    ID3D11ClassInstance **ppClassInstances,
    UINT                NumClassInstances
) {
    return DX11::GetInstance().VSSetShader(
        DX11::Deferred::VSSetShader,
        pContext,
        pVertexShader,
        ppClassInstances,
        NumClassInstances
    );
}

void WINAPI DX11::VSSetShader(
    void (WINAPI *pFunction)(
        ID3D11DeviceContext *pContext,
        ID3D11VertexShader  *pVertexShader,
        ID3D11ClassInstance **ppClassInstances,
        UINT                NumClassInstances
    ),
    ID3D11DeviceContext *pContext,
    ID3D11VertexShader  *pVertexShader,
    ID3D11ClassInstance **ppClassInstances,
    UINT                NumClassInstances
) {
    if (M2Config::iRendererLevel >= 2) {
        spdlog::info("[D3D11] ID3D11DeviceContext::VSSetShader({})",
            fmt::ptr(pVertexShader)
        );
    }

    M2Hook::GetInstance().VirtualInvoke<void>(
        pFunction,
        pContext,
        pVertexShader,
        ppClassInstances,
        NumClassInstances
    );
    Callbacks.VertexShaderSet(pContext, pVertexShader, ppClassInstances, NumClassInstances);
}

void WINAPI DX11::Immediate::PSSetShader(
    ID3D11DeviceContext *pContext,
    ID3D11PixelShader   *pPixelShader,
    ID3D11ClassInstance **ppClassInstances,
    UINT                NumClassInstances
) {
    return DX11::GetInstance().PSSetShader(
        DX11::Immediate::PSSetShader,
        pContext,
        pPixelShader,
        ppClassInstances,
        NumClassInstances
    );
}

void WINAPI DX11::Deferred::PSSetShader(
    ID3D11DeviceContext *pContext,
    ID3D11PixelShader   *pPixelShader,
    ID3D11ClassInstance **ppClassInstances,
    UINT                NumClassInstances
) {
    return DX11::GetInstance().PSSetShader(
        DX11::Deferred::PSSetShader,
        pContext,
        pPixelShader,
        ppClassInstances,
        NumClassInstances
    );
}

void WINAPI DX11::PSSetShader(
    void (WINAPI *pFunction)(
        ID3D11DeviceContext *pContext,
        ID3D11PixelShader   *pPixelShader,
        ID3D11ClassInstance **ppClassInstances,
        UINT                NumClassInstances
    ),
    ID3D11DeviceContext *pContext,
    ID3D11PixelShader   *pPixelShader,
    ID3D11ClassInstance **ppClassInstances,
    UINT                NumClassInstances
) {
    if (M2Config::iRendererLevel >= 2) {
        spdlog::info("[D3D11] ID3D11DeviceContext::PSSetShader({})",
            fmt::ptr(pPixelShader)
        );
    }

    M2Hook::GetInstance().VirtualInvoke<void>(
        pFunction,
        pContext,
        pPixelShader,
        ppClassInstances,
        NumClassInstances
    );
    Callbacks.PixelShaderSet(pContext, pPixelShader, ppClassInstances, NumClassInstances);
}

void WINAPI DX11::Immediate::IASetPrimitiveTopology(
    ID3D11DeviceContext      *pContext,
    D3D11_PRIMITIVE_TOPOLOGY Topology
) {
    return DX11::GetInstance().IASetPrimitiveTopology(
        DX11::Immediate::IASetPrimitiveTopology,
        pContext,
        Topology
    );
}

void WINAPI DX11::Deferred::IASetPrimitiveTopology(
    ID3D11DeviceContext      *pContext,
    D3D11_PRIMITIVE_TOPOLOGY Topology
) {
    return DX11::GetInstance().IASetPrimitiveTopology(
        DX11::Deferred::IASetPrimitiveTopology,
        pContext,
        Topology
    );
}

void WINAPI DX11::IASetPrimitiveTopology(
    void (WINAPI *pFunction)(
        ID3D11DeviceContext      *pContext,
        D3D11_PRIMITIVE_TOPOLOGY Topology
    ),
    ID3D11DeviceContext      *pContext,
    D3D11_PRIMITIVE_TOPOLOGY Topology
) {
    if (M2Config::iRendererLevel >= 2) {
        spdlog::info("[D3D11] ID3D11DeviceContext::IASetPrimitiveTopology({})",
            static_cast<int>(Topology)
        );
    }

    M2Hook::GetInstance().VirtualInvoke<void>(
        pFunction,
        pContext,
        Topology
    );
    Callbacks.PrimitiveTopologySet(pContext, Topology);
}

void WINAPI DX11::Immediate::IASetInputLayout(
    ID3D11DeviceContext *pContext,
    ID3D11InputLayout   *pInputLayout
) {
    return DX11::GetInstance().IASetInputLayout(
        DX11::Immediate::IASetInputLayout,
        pContext,
        pInputLayout
    );
}

void WINAPI DX11::Deferred::IASetInputLayout(
    ID3D11DeviceContext *pContext,
    ID3D11InputLayout   *pInputLayout
) {
    return DX11::GetInstance().IASetInputLayout(
        DX11::Deferred::IASetInputLayout,
        pContext,
        pInputLayout
    );
}

void WINAPI DX11::IASetInputLayout(
    void (WINAPI *pFunction)(
        ID3D11DeviceContext *pContext,
        ID3D11InputLayout   *pInputLayout
    ),
    ID3D11DeviceContext *pContext,
    ID3D11InputLayout   *pInputLayout
) {
    if (M2Config::iRendererLevel >= 2) {
        spdlog::info("[D3D11] ID3D11DeviceContext::IASetInputLayout({})",
            fmt::ptr(pInputLayout)
        );
    }

    M2Hook::GetInstance().VirtualInvoke<void>(
        pFunction,
        pContext,
        pInputLayout
    );
    Callbacks.InputLayoutSet(pContext, pInputLayout);
}

void WINAPI DX11::Immediate::IASetIndexBuffer(
    ID3D11DeviceContext *pContext,
    ID3D11Buffer        *pIndexBuffer,
    DXGI_FORMAT         Format,
    UINT                Offset
) {
    return DX11::GetInstance().IASetIndexBuffer(
        DX11::Immediate::IASetIndexBuffer,
        pContext,
        pIndexBuffer,
        Format,
        Offset
    );
}

void WINAPI DX11::Deferred::IASetIndexBuffer(
    ID3D11DeviceContext *pContext,
    ID3D11Buffer        *pIndexBuffer,
    DXGI_FORMAT         Format,
    UINT                Offset
) {
    return DX11::GetInstance().IASetIndexBuffer(
        DX11::Deferred::IASetIndexBuffer,
        pContext,
        pIndexBuffer,
        Format,
        Offset
    );
}

void WINAPI DX11::IASetIndexBuffer(
    void (WINAPI *pFunction)(
        ID3D11DeviceContext *pContext,
        ID3D11Buffer        *pIndexBuffer,
        DXGI_FORMAT         Format,
        UINT                Offset
    ),
    ID3D11DeviceContext *pContext,
    ID3D11Buffer        *pIndexBuffer,
    DXGI_FORMAT         Format,
    UINT                Offset
) {
    if (M2Config::iRendererLevel >= 2) {
        spdlog::info("[D3D11] ID3D11DeviceContext::IASetIndexBuffer({})",
            fmt::ptr(pIndexBuffer),
            static_cast<int>(Format),
            Offset
        );
    }

    M2Hook::GetInstance().VirtualInvoke<void>(
        pFunction,
        pContext,
        pIndexBuffer,
        Format,
        Offset
    );
    Callbacks.IndexBufferSet(pContext, pIndexBuffer, Format, Offset);
}

void WINAPI DX11::Immediate::IASetVertexBuffers(
    ID3D11DeviceContext *pContext,
    UINT                StartSlot,
    UINT                NumBuffers,
    ID3D11Buffer        **ppVertexBuffers,
    UINT                *pStrides,
    UINT                *pOffsets
) {
    return DX11::GetInstance().IASetVertexBuffers(
        DX11::Immediate::IASetVertexBuffers,
        pContext,
        StartSlot,
        NumBuffers,
        ppVertexBuffers,
        pStrides,
        pOffsets
    );
}

void WINAPI DX11::Deferred::IASetVertexBuffers(
    ID3D11DeviceContext *pContext,
    UINT                StartSlot,
    UINT                NumBuffers,
    ID3D11Buffer        **ppVertexBuffers,
    UINT                *pStrides,
    UINT                *pOffsets
) {
    return DX11::GetInstance().IASetVertexBuffers(
        DX11::Deferred::IASetVertexBuffers,
        pContext,
        StartSlot,
        NumBuffers,
        ppVertexBuffers,
        pStrides,
        pOffsets
    );
}

void WINAPI DX11::IASetVertexBuffers(
    void (WINAPI *pFunction)(
        ID3D11DeviceContext *pContext,
        UINT                StartSlot,
        UINT                NumBuffers,
        ID3D11Buffer        **ppVertexBuffers,
        UINT                *pStrides,
        UINT                *pOffsets
    ),
    ID3D11DeviceContext *pContext,
    UINT                StartSlot,
    UINT                NumBuffers,
    ID3D11Buffer        **ppVertexBuffers,
    UINT                *pStrides,
    UINT                *pOffsets
) {
    if (M2Config::iRendererLevel >= 2) {
        spdlog::info("[D3D11] ID3D11DeviceContext::IASetVertexBuffers({}, {}, {}, {}, {})",
            StartSlot,
            NumBuffers,
            fmt::ptr(ppVertexBuffers),
            fmt::ptr(pStrides),
            fmt::ptr(pOffsets)
        );
    }

    M2Hook::GetInstance().VirtualInvoke<void>(
        pFunction,
        pContext,
        StartSlot,
        NumBuffers,
        ppVertexBuffers,
        pStrides,
        pOffsets
    );
    Callbacks.VertexBuffersSet(pContext, StartSlot, NumBuffers, ppVertexBuffers, pStrides, pOffsets);
}

void WINAPI DX11::Immediate::OMSetRenderTargets(
    ID3D11DeviceContext    *pContext,
    UINT                   NumViews,
    ID3D11RenderTargetView **ppRenderTargetViews,
    ID3D11DepthStencilView *pDepthStencilView
) {
    return DX11::GetInstance().OMSetRenderTargets(
        DX11::Immediate::OMSetRenderTargets,
        pContext,
        NumViews,
        ppRenderTargetViews,
        pDepthStencilView
    );
}

void WINAPI DX11::Deferred::OMSetRenderTargets(
    ID3D11DeviceContext    *pContext,
    UINT                   NumViews,
    ID3D11RenderTargetView **ppRenderTargetViews,
    ID3D11DepthStencilView *pDepthStencilView
) {
    return DX11::GetInstance().OMSetRenderTargets(
        DX11::Deferred::OMSetRenderTargets,
        pContext,
        NumViews,
        ppRenderTargetViews,
        pDepthStencilView
    );
}

void WINAPI DX11::OMSetRenderTargets(
    void (WINAPI *pFunction)(
        ID3D11DeviceContext    *pContext,
        UINT                   NumViews,
        ID3D11RenderTargetView **ppRenderTargetViews,
        ID3D11DepthStencilView *pDepthStencilView
    ),
    ID3D11DeviceContext    *pContext,
    UINT                   NumViews,
    ID3D11RenderTargetView **ppRenderTargetViews,
    ID3D11DepthStencilView *pDepthStencilView
) {
    if (M2Config::iRendererLevel >= 2) {
        for (UINT View = 0; View < NumViews; ++View) {
            spdlog::info("[D3D11] ID3D11DeviceContext::OMSetRenderTargets({}->{}, {}, {})",
                NumViews,
                View,
                fmt::ptr(ppRenderTargetViews[View]),
                fmt::ptr(pDepthStencilView)
            );
        }
    }

    M2Hook::GetInstance().VirtualInvoke<void>(
        pFunction,
        pContext,
        NumViews,
        ppRenderTargetViews,
        pDepthStencilView
    );
    Callbacks.RenderTargetsSet(pContext, NumViews, ppRenderTargetViews, pDepthStencilView);
}

void WINAPI DX11::Immediate::ClearDepthStencilView(
    ID3D11DeviceContext    *pContext,
    ID3D11DepthStencilView *pDepthStencilView,
    UINT                   ClearFlags,
    FLOAT                  Depth,
    UINT8                  Stencil
) {
    return DX11::GetInstance().ClearDepthStencilView(
        DX11::Immediate::ClearDepthStencilView,
        pContext,
        pDepthStencilView,
        ClearFlags,
        Depth,
        Stencil
    );
}

void WINAPI DX11::Deferred::ClearDepthStencilView(
    ID3D11DeviceContext    *pContext,
    ID3D11DepthStencilView *pDepthStencilView,
    UINT                   ClearFlags,
    FLOAT                  Depth,
    UINT8                  Stencil
) {
    return DX11::GetInstance().ClearDepthStencilView(
        DX11::Deferred::ClearDepthStencilView,
        pContext,
        pDepthStencilView,
        ClearFlags,
        Depth,
        Stencil
    );
}

void WINAPI DX11::ClearDepthStencilView(
    void (WINAPI *pFunction)(
        ID3D11DeviceContext    *pContext,
        ID3D11DepthStencilView *pDepthStencilView,
        UINT                   ClearFlags,
        FLOAT                  Depth,
        UINT8                  Stencil
    ),
    ID3D11DeviceContext    *pContext,
    ID3D11DepthStencilView *pDepthStencilView,
    UINT                   ClearFlags,
    FLOAT                  Depth,
    UINT8                  Stencil
) {
    if (M2Config::iRendererLevel >= 2) {
        spdlog::info("[D3D11] ID3D11DeviceContext::ClearDepthStencilView({}, {}, {}, {})",
            fmt::ptr(pDepthStencilView),
            ClearFlags,
            Depth,
            Stencil
        );
    }

    Callbacks.DepthStencilClearing(pContext, pDepthStencilView, ClearFlags, Depth, Stencil);
    return M2Hook::GetInstance().VirtualInvoke<void>(
        pFunction,
        pContext,
        pDepthStencilView,
        ClearFlags,
        Depth,
        Stencil
    );
}

void WINAPI DX11::Immediate::ExecuteCommandList(
    ID3D11DeviceContext *pContext,
    ID3D11CommandList   *pCommandList,
    BOOL                RestoreContextState
) {
    return DX11::GetInstance().ExecuteCommandList(
        DX11::Immediate::ExecuteCommandList,
        pContext,
        pCommandList,
        RestoreContextState
    );
}

void WINAPI DX11::Deferred::ExecuteCommandList(
    ID3D11DeviceContext *pContext,
    ID3D11CommandList   *pCommandList,
    BOOL                RestoreContextState
) {
    return DX11::GetInstance().ExecuteCommandList(
        DX11::Deferred::ExecuteCommandList,
        pContext,
        pCommandList,
        RestoreContextState
    );
}

void WINAPI DX11::ExecuteCommandList(
    void (WINAPI *pFunction)(
        ID3D11DeviceContext *pContext,
        ID3D11CommandList   *pCommandList,
        BOOL                RestoreContextState
    ),
    ID3D11DeviceContext *pContext,
    ID3D11CommandList   *pCommandList,
    BOOL                RestoreContextState
) {
    M2Hook::GetInstance().VirtualInvoke<void>(
        pFunction,
        pContext,
        pCommandList,
        RestoreContextState
    );
    Callbacks.CommandListExecuted(pContext, pCommandList, RestoreContextState);

    if (M2Config::iRendererLevel >= 2) {
        spdlog::info("[D3D11] ID3D11DeviceContext::ExecuteCommandList({}, {})",
            fmt::ptr(pCommandList),
            RestoreContextState
        );
    }
}

void WINAPI DX11::Immediate::DrawIndexed(
    ID3D11DeviceContext *pContext,
    UINT                IndexCount,
    UINT                StartIndexLocation,
    INT                 BaseVertexLocation
) {
    return DX11::GetInstance().DrawIndexed(
        DX11::Immediate::DrawIndexed,
        pContext,
        IndexCount,
        StartIndexLocation,
        BaseVertexLocation
    );
}

void WINAPI DX11::Deferred::DrawIndexed(
    ID3D11DeviceContext *pContext,
    UINT                IndexCount,
    UINT                StartIndexLocation,
    INT                 BaseVertexLocation
) {
    return DX11::GetInstance().DrawIndexed(
        DX11::Deferred::DrawIndexed,
        pContext,
        IndexCount,
        StartIndexLocation,
        BaseVertexLocation
    );
}

#if defined(M2FIX_USE_IMGUI)
void DX11::Overlay(ID3D11DeviceContext *pContext)
{
    if (!pContext) {
        if (!overlayDisabled) return;
        overlayDisabled = false;

        ImGui::CreateContext();
        ImGuiIO & io = ImGui::GetIO();
        io.IniFilename = nullptr;
        io.LogFilename = nullptr;
        io.DisplaySize = ImVec2(1.0f, 1.0f);
        io.DeltaTime = 1.0f / 60.0f;
        ImGui::StyleColorsLight();
        return;
    }

    if (overlayDisabled || !pContext || pContext->GetType() != D3D11_DEVICE_CONTEXT_IMMEDIATE
        || !Device || !ImGui::GetCurrentContext()) return;
    overlayRendering = true;
    struct Leave {
        ~Leave() { overlayRendering = false; }
    } leave;

    if (overlayContext != pContext) {
        ImGuiIO &io = ImGui::GetIO();
        if (io.BackendRendererUserData) ImGui_ImplDX11_Shutdown();
        if (!ImGui_ImplDX11_Init(Device, pContext)) {
            spdlog::error("[D3D11] Could not start the version watermark overlay.");
            overlayDisabled = true;
            return;
        }
        overlayContext = pContext;
    }

    ImGuiIO &io = ImGui::GetIO();
    io.DeltaTime = 1.0f / 60.0f;
    ImGui_ImplDX11_NewFrame();
    ImGui::NewFrame();

    ImGui::SetNextWindowPos(ImVec2(8.0f, 8.0f), ImGuiCond_Always);
    ImGui::Begin(
        "MGSM2FixWatermark",
        nullptr,
        ImGuiWindowFlags_NoTitleBar      |
        ImGuiWindowFlags_NoResize        |
        ImGuiWindowFlags_NoMove          |
        ImGuiWindowFlags_NoScrollbar     |
        ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_NoInputs
    );

    const auto watermark = fmt::format("{} v{}",
        M2Fix::GetInstance().FixName(),
        M2Fix::GetInstance().FixVersion()
    );

    ImGui::TextUnformatted(watermark.c_str());
    ImGui::End();

    ImGui::Render();
    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());

}
#endif

void DX11::RenderPresentOverlay(IDXGISwapChain *swapChain)
{
    if (!swapChain || !ImmediateContext || !Device) return;
    const bool previousRendering = overlayRendering;
    overlayRendering = true;
    struct RestoreRendering
    {
        bool Previous;
        ~RestoreRendering() { overlayRendering = Previous; }
    } restore { previousRendering };

    ColorCorrection::Draw(swapChain);

#if defined(M2FIX_USE_IMGUI)
    if (!M2Config::bConsole) return;
    auto &dx11 = DX11::GetInstance();
    Microsoft::WRL::ComPtr<ID3D11Texture2D> backBuffer;
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> renderTarget;
    if (SUCCEEDED(swapChain->GetBuffer(0, IID_PPV_ARGS(&backBuffer)))) {
        D3D11_TEXTURE2D_DESC desc {};
        backBuffer->GetDesc(&desc);
        if (desc.Width && desc.Height
            && SUCCEEDED(Device->CreateRenderTargetView(backBuffer.Get(), nullptr, &renderTarget))) {
            Microsoft::WRL::ComPtr<ID3D11RenderTargetView> previous;
            Microsoft::WRL::ComPtr<ID3D11DepthStencilView> depthStencil;
            ImmediateContext->OMGetRenderTargets(1, previous.GetAddressOf(), depthStencil.GetAddressOf());
            UINT viewportCount = 0;
            D3D11_VIEWPORT previousViewport {};
            ImmediateContext->RSGetViewports(&viewportCount, nullptr);
            if (viewportCount) {
                viewportCount = 1;
                ImmediateContext->RSGetViewports(&viewportCount, &previousViewport);
            }
            auto *target = renderTarget.Get();
            ImmediateContext->OMSetRenderTargets(1, &target, nullptr);
            D3D11_VIEWPORT viewport { 0.0f, 0.0f,
                static_cast<float>(desc.Width), static_cast<float>(desc.Height), 0.0f, 1.0f };
            ImmediateContext->RSSetViewports(1, &viewport);

            ImGuiIO &io = ImGui::GetIO();
            io.DisplaySize = ImVec2(viewport.Width, viewport.Height);
            dx11.Overlay(ImmediateContext);

            auto *previousTarget = previous.Get();
            ImmediateContext->OMSetRenderTargets(1, &previousTarget, depthStencil.Get());
            if (viewportCount) ImmediateContext->RSSetViewports(1, &previousViewport);
        }
    }
#endif
}

#if defined(M2FIX_USE_IMGUI)
HRESULT WINAPI DX11::SwapChain::Present(IDXGISwapChain *swapChain, UINT syncInterval, UINT flags)
{
    DX11::GetInstance().RenderPresentOverlay(swapChain);
    return M2Hook::GetInstance().VirtualInvoke<HRESULT>(Present, swapChain, syncInterval, flags);
}
#else
HRESULT WINAPI DX11::SwapChain::Present(IDXGISwapChain *swapChain, UINT syncInterval, UINT flags)
{
    DX11::GetInstance().RenderPresentOverlay(swapChain);
    return M2Hook::GetInstance().VirtualInvoke<HRESULT>(Present, swapChain, syncInterval, flags);
}
#endif

HRESULT WINAPI DX11::SwapChain::Present1(
    IDXGISwapChain1 *swapChain, UINT syncInterval, UINT presentFlags,
    const DXGI_PRESENT_PARAMETERS *parameters)
{
    DX11::GetInstance().RenderPresentOverlay(swapChain);
    return M2Hook::GetInstance().VirtualInvoke<HRESULT>(
        Present1, swapChain, syncInterval, presentFlags, parameters);
}

void WINAPI DX11::DrawIndexed(
    void (WINAPI *pFunction)(
        ID3D11DeviceContext *pContext,
        UINT                IndexCount,
        UINT                StartIndexLocation,
        INT                 BaseVertexLocation
    ),
    ID3D11DeviceContext *pContext,
    UINT                IndexCount,
    UINT                StartIndexLocation,
    INT                 BaseVertexLocation
) {
    const bool handled = !overlayRendering
        && Callbacks.DrawIndexed(pContext, IndexCount, StartIndexLocation, BaseVertexLocation);
    if (!handled) {
        M2Hook::GetInstance().VirtualInvoke<void>(
            pFunction,
            pContext,
            IndexCount,
            StartIndexLocation,
            BaseVertexLocation
        );
        if (M2Config::iRendererLevel >= 3) {
            spdlog::info("[D3D11] ID3D11DeviceContext::DrawIndexed({}, {}, {})",
                IndexCount,
                StartIndexLocation,
                BaseVertexLocation
            );
        }
    }
    if (!overlayRendering) Callbacks.Drawn(pContext);
}

HRESULT WINAPI DX11::Immediate::FinishCommandList(
    ID3D11DeviceContext *pContext,
    BOOL                RestoreDeferredContextState,
    ID3D11CommandList   **ppCommandList
) {
    return DX11::GetInstance().FinishCommandList(
        DX11::Immediate::FinishCommandList,
        pContext,
        RestoreDeferredContextState,
        ppCommandList
    );
}

HRESULT WINAPI DX11::Deferred::FinishCommandList(
    ID3D11DeviceContext *pContext,
    BOOL                RestoreDeferredContextState,
    ID3D11CommandList   **ppCommandList
) {
    return DX11::GetInstance().FinishCommandList(
        DX11::Deferred::FinishCommandList,
        pContext,
        RestoreDeferredContextState,
        ppCommandList
    );
}

HRESULT WINAPI DX11::FinishCommandList(
    HRESULT (WINAPI *pFunction)(
        ID3D11DeviceContext *pContext,
        BOOL                RestoreDeferredContextState,
        ID3D11CommandList   **ppCommandList
    ),
    ID3D11DeviceContext *pContext,
    BOOL                RestoreDeferredContextState,
    ID3D11CommandList   **ppCommandList
) {
    HRESULT res = M2Hook::GetInstance().VirtualInvoke<HRESULT>(
        pFunction,
        pContext,
        RestoreDeferredContextState,
        ppCommandList
    );

    if (SUCCEEDED(res) && ppCommandList && *ppCommandList)
        Callbacks.CommandListFinished(pContext, RestoreDeferredContextState, *ppCommandList);
    if (M2Config::iRendererLevel >= 2) {
        spdlog::info("[D3D11] ID3D11DeviceContext::FinishCommandList({}, {})",
            RestoreDeferredContextState,
            fmt::ptr(ppCommandList)
        );
    }

    return res;
}

HRESULT WINAPI DX11::Device::CreateDeferredContext(
    ID3D11Device        *pDevice,
    UINT                ContextFlags,
    ID3D11DeviceContext **ppDeferredContext
) {
    return DX11::GetInstance().CreateDeferredContext(
        DX11::Device::CreateDeferredContext,
        pDevice,
        ContextFlags,
        ppDeferredContext
    );
}

HRESULT WINAPI DX11::CreateDeferredContext(
    HRESULT (WINAPI *pFunction)(
        ID3D11Device        *pDevice,
        UINT                ContextFlags,
        ID3D11DeviceContext **ppDeferredContext
    ),
    ID3D11Device        *pDevice,
    UINT                ContextFlags,
    ID3D11DeviceContext **ppDeferredContext
) {
    HRESULT res = M2Hook::GetInstance().VirtualInvoke<HRESULT>(
        pFunction,
        pDevice,
        ContextFlags,
        ppDeferredContext
    );

    if (FAILED(res) || !ppDeferredContext || !*ppDeferredContext) return res;
    ID3D11DeviceContext *pDeferredContext = *ppDeferredContext;
    const bool first = !DeferredContext;
    if (first) DeferredContext = pDeferredContext;
    if (!(first ? HookContext(pDeferredContext)
        : HookContext<Deferred, 3>(pDeferredContext, "deferred"))) {
        spdlog::critical("[D3D11] Could not hook a deferred graphics context; the game cannot continue. Please report this with your log.");
        std::terminate();
    }
    Callbacks.DeferredContextCreated(pDevice, ContextFlags, pDeferredContext);

    if (M2Config::iRendererLevel >= 1) {
        spdlog::info("[D3D11] ID3D11Device::CreateDeferredContext() -> {}",
            fmt::ptr(pDeferredContext)
        );
    }
    return res;
}

HRESULT WINAPI DX11::Device::CreateDevice(
    IDXGIAdapter        *pAdapter,
    D3D_DRIVER_TYPE     DriverType,
    HMODULE             Software,
    UINT                Flags,
    D3D_FEATURE_LEVEL   *pFeatureLevels,
    UINT                FeatureLevels,
    UINT                SDKVersion,
    ID3D11Device        **ppDevice,
    D3D_FEATURE_LEVEL   *pFeatureLevel,
    ID3D11DeviceContext **ppImmediateContext
) {
    return DX11::GetInstance().CreateDevice(
        DX11::Device::CreateDevice,
        pAdapter,
        DriverType,
        Software,
        Flags,
        pFeatureLevels,
        FeatureLevels,
        SDKVersion,
        ppDevice,
        pFeatureLevel,
        ppImmediateContext
    );
}

HRESULT WINAPI DX11::CreateDevice(
    HRESULT (WINAPI *pFunction)(
        IDXGIAdapter        *pAdapter,
        D3D_DRIVER_TYPE     DriverType,
        HMODULE             Software,
        UINT                Flags,
        D3D_FEATURE_LEVEL   *pFeatureLevels,
        UINT                FeatureLevels,
        UINT                SDKVersion,
        ID3D11Device        **ppDevice,
        D3D_FEATURE_LEVEL   *pFeatureLevel,
        ID3D11DeviceContext **ppImmediateContext
    ),
    IDXGIAdapter        *pAdapter,
    D3D_DRIVER_TYPE     DriverType,
    HMODULE             Software,
    UINT                Flags,
    D3D_FEATURE_LEVEL   *pFeatureLevels,
    UINT                FeatureLevels,
    UINT                SDKVersion,
    ID3D11Device        **ppDevice,
    D3D_FEATURE_LEVEL   *pFeatureLevel,
    ID3D11DeviceContext **ppImmediateContext
) {
    //Flags |= D3D11_CREATE_DEVICE_DEBUG;

    HRESULT res = M2Hook::GetInstance().Invoke<HRESULT>(
        pFunction,
        pAdapter,
        DriverType,
        Software,
        Flags,
        pFeatureLevels,
        FeatureLevels,
        SDKVersion,
        ppDevice,
        pFeatureLevel,
        ppImmediateContext
    );

    if (FAILED(res) || !ppDevice || !*ppDevice || !ppImmediateContext || !*ppImmediateContext) return res;
    ID3D11Device *pDevice = *ppDevice;
    Device = pDevice;
    ID3D11DeviceContext *pImmediateContext = *ppImmediateContext;
    ImmediateContext = pImmediateContext;
    if (!HookDevice(pDevice) || !HookContext(pImmediateContext)) {
        spdlog::critical("[D3D11] Could not hook the graphics device; the game cannot continue. Please report this with your log.");
        std::terminate();
    }

    if (M2Config::iRendererLevel >= 1) {
        spdlog::info("[D3D11] D3D11CreateDevice({}, {}, {}) -> {}",
            static_cast<int>(DriverType),
            static_cast<int>(Flags),
            static_cast<int>(SDKVersion),
            fmt::ptr(pDevice)
        );
    }
    ColorCorrection::Init();

    return res;
}

HRESULT WINAPI DX11::CreateDeviceAndSwapChain(
    IDXGIAdapter *pAdapter,
    D3D_DRIVER_TYPE DriverType,
    HMODULE Software,
    UINT Flags,
    const D3D_FEATURE_LEVEL *pFeatureLevels,
    UINT FeatureLevels,
    UINT SDKVersion,
    const DXGI_SWAP_CHAIN_DESC *pSwapChainDesc,
    IDXGISwapChain **ppSwapChain,
    ID3D11Device **ppDevice,
    D3D_FEATURE_LEVEL *pFeatureLevel,
    ID3D11DeviceContext **ppImmediateContext)
{
    const auto result = M2Hook::GetInstance().Invoke<HRESULT>(
        CreateDeviceAndSwapChain, pAdapter, DriverType, Software, Flags, pFeatureLevels,
        FeatureLevels, SDKVersion, pSwapChainDesc, ppSwapChain, ppDevice, pFeatureLevel,
        ppImmediateContext);
    if (FAILED(result) || !ppDevice || !*ppDevice || !ppImmediateContext || !*ppImmediateContext) return result;

    Device = *ppDevice;
    ImmediateContext = *ppImmediateContext;
    if (!HookDevice(Device) || !HookContext(ImmediateContext)) {
        spdlog::critical("[D3D11] Could not hook the graphics device; the game cannot continue. Please report this with your log.");
        std::terminate();
    }
    if (ppSwapChain && *ppSwapChain && !swapChainHooked && !HookSwapChain(*ppSwapChain)) {
        spdlog::error("[D3D11] Could not hook swap chain presentation.");
    }
    ColorCorrection::Init();
    return result;
}

void DX11::Load()
{
    if (loaded) return;
    loaded = true;
    HMODULE d3dCompiler = LoadLibraryExA("d3dcompiler_47.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    D3DCompile = d3dCompiler
        ? reinterpret_cast<pD3DCompile>(GetProcAddress(d3dCompiler, "D3DCompile")) : nullptr;
    if (!D3DCompile) {
        spdlog::error("[D3D11] D3DCompile is unavailable; shader effects are disabled.");
    }
#if defined(M2FIX_USE_IMGUI)
    Overlay(nullptr);
#endif

    HMODULE d3d11 = LoadLibraryA("d3d11.dll");
    if (!d3d11) {
        spdlog::warn("[D3D11] Failed to load d3d11.dll.");
        return;
    }

    auto d3d11_CreateDevice = reinterpret_cast<PFN_D3D11_CREATE_DEVICE>(
        GetProcAddress(d3d11, "D3D11CreateDevice")
    );
    if (!d3d11_CreateDevice) {
        spdlog::info("[D3D11] D3D11CreateDevice lookup failed.");
        return;
    }
    M2Hook::GetInstance().Hook(
        d3d11_CreateDevice,
        DX11::Device::CreateDevice, "[D3D11] D3D11CreateDevice"
    );
    auto d3d11_CreateDeviceAndSwapChain = reinterpret_cast<PFN_D3D11_CREATE_DEVICE_AND_SWAP_CHAIN>(
        GetProcAddress(d3d11, "D3D11CreateDeviceAndSwapChain"));
    if (d3d11_CreateDeviceAndSwapChain) {
        M2Hook::GetInstance().Hook(
            d3d11_CreateDeviceAndSwapChain,
            DX11::CreateDeviceAndSwapChain, "[D3D11] D3D11CreateDeviceAndSwapChain");
    }

    HMODULE dxgi = LoadLibraryA("dxgi.dll");
    if (dxgi) {
        for (const auto &[name, replacement] : std::array {
            std::pair{"CreateDXGIFactory", reinterpret_cast<void *>(DX11::CreateDXGIFactory)},
            std::pair{"CreateDXGIFactory1", reinterpret_cast<void *>(DX11::CreateDXGIFactory1)},
            std::pair{"CreateDXGIFactory2", reinterpret_cast<void *>(DX11::CreateDXGIFactory2)},
        }) {
            if (auto *function = GetProcAddress(dxgi, name)) {
                const auto label = std::string("[D3D11] ") + name;
                M2Hook::GetInstance().Hook(function, replacement, label.c_str());
            }
        }
    }
}

// Forces the games to run on the user's dedicated GPU in the event that they have
// a secondary integrated GPU that isn't properly configured in their nvidia/amd display drivers.
extern "C" {
    __declspec(dllexport) DWORD NvOptimusEnablement = 0x00000001;
    __declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}
