#pragma once

#include "m2fixbase.h"
#include "dx11_callbacks.h"

#include <d3d11.h>
#include <d3d11_4.h>
#include <d3dcompiler.h>
#include <wrl/client.h>

class DX11 : public M2FixBase
{
public:
	static auto & GetInstance(DX11 *instance = nullptr)
	{
		static DX11 _instance_;
		static DX11 *_instance = nullptr;
		if (instance) _instance = instance;
		if (!instance && !_instance) {
			_instance = &_instance_;
		}
		return *_instance;
	}

	static void LoadInstance(DX11 *instance = nullptr) {
		GetInstance(instance).Load();
	}

	virtual void Load() override;

	static bool RegisterCallbacks(DX11Callbacks::Callbacks callbacks)
	{
		if (Callbacks.Register(callbacks)) return true;
		spdlog::error("[D3D11] Callbacks must be registered before the graphics device is created.");
		return false;
	}
	static inline pD3DCompile D3DCompile = nullptr;

	template<typename Install>
	static bool HookImmediateDispatch(ID3D11DeviceContext *context, Install install)
	{
		Microsoft::WRL::ComPtr<ID3D11Multithread> multithread;
		const HRESULT result = context->QueryInterface(IID_PPV_ARGS(&multithread));
		if (FAILED(result))
		{
			spdlog::error("[D3D11] Could not hook multithread protection (HRESULT 0x{:08X}).",
				static_cast<unsigned>(result));
			return false;
		}
		Microsoft::WRL::ComPtr<ID3D11InputLayout> layout;
		context->IAGetInputLayout(&layout);
		struct Restore
		{
			ID3D11DeviceContext *Context;
			ID3D11Multithread *Multithread;
			ID3D11InputLayout *Layout;
			BOOL Protected;
			~Restore()
			{
				Multithread->SetMultithreadProtected(Protected);
				Context->IASetInputLayout(Layout);
			}
		} restore { context, multithread.Get(), layout.Get(), multithread->GetMultithreadProtected() };
		// Rebinding the same layout resolves lazy dispatch without changing pipeline state.
		multithread->SetMultithreadProtected(FALSE);
		context->IASetInputLayout(layout.Get());
		bool installed = install.template operator()<0>();
		multithread->SetMultithreadProtected(TRUE);
		context->IASetInputLayout(layout.Get());
		installed = install.template operator()<1>() && installed;
		multithread->Enter();
		struct Leave
		{
			ID3D11Multithread *Multithread;
			~Leave() { Multithread->Leave(); }
		} leave { multithread.Get() };
		installed = install.template operator()<2>() && installed;
		return installed;
	}

private:
	static inline DX11Callbacks::Registry Callbacks;

protected:
	static bool HookDevice(ID3D11Device *device);
	static bool HookContext(ID3D11DeviceContext *context);
	template<class Context, unsigned Variant>
	static bool HookContext(ID3D11DeviceContext *context, const char *label);
	static bool HookSwapChain(IDXGISwapChain *swapChain);
	static bool HookFactory(IDXGIFactory *factory);
#if defined(M2FIX_USE_IMGUI)
	static void Overlay(ID3D11DeviceContext *pContext);
#endif
	static void RenderPresentOverlay(IDXGISwapChain *swapChain);

	class Immediate {
	public:
		static HRESULT WINAPI Map(ID3D11DeviceContext *, ID3D11Resource *, UINT, D3D11_MAP, UINT,
			D3D11_MAPPED_SUBRESOURCE *);
		static void WINAPI Unmap(ID3D11DeviceContext *, ID3D11Resource *, UINT);
		static void WINAPI CopyResource(ID3D11DeviceContext *, ID3D11Resource *, ID3D11Resource *);
		static void WINAPI UpdateSubresource(
			ID3D11DeviceContext *pContext,
			ID3D11Resource      *pDstResource,
			UINT                DstSubresource,
			D3D11_BOX           *pDstBox,
			void                *pSrcData,
			UINT                SrcRowPitch,
			UINT                SrcDepthPitch
		);

		static void WINAPI CopySubresourceRegion(
			ID3D11DeviceContext *pContext,
			ID3D11Resource      *pDstResource,
			UINT                DstSubresource,
			UINT                DstX,
			UINT                DstY,
			UINT                DstZ,
			ID3D11Resource      *pSrcResource,
			UINT                SrcSubresource,
			D3D11_BOX           *pSrcBox
		);

		static void WINAPI VSSetShaderResources(
			ID3D11DeviceContext      *pContext,
			UINT                     StartSlot,
			UINT                     NumViews,
			ID3D11ShaderResourceView **ppShaderResourceViews
		);

		static void WINAPI PSSetShaderResources(
			ID3D11DeviceContext      *pContext,
			UINT                     StartSlot,
			UINT                     NumViews,
			ID3D11ShaderResourceView **ppShaderResourceViews
		);

		static void WINAPI VSSetSamplers(
			ID3D11DeviceContext *pContext,
			UINT                StartSlot,
			UINT                NumSamplers,
			ID3D11SamplerState  **ppSamplers
		);

		static void WINAPI PSSetSamplers(
			ID3D11DeviceContext *pContext,
			UINT                StartSlot,
			UINT                NumSamplers,
			ID3D11SamplerState  **ppSamplers
		);

		static void WINAPI RSSetViewports(
			ID3D11DeviceContext *pContext,
			UINT                NumViewports,
			D3D11_VIEWPORT      *pViewports
		);

		static void WINAPI RSSetScissorRects(
			ID3D11DeviceContext *pContext,
			UINT                NumRects,
			D3D11_RECT          *pRects
		);

		static void WINAPI ClearRenderTargetView(
			ID3D11DeviceContext    *pContext,
			ID3D11RenderTargetView *pRenderTargetView,
			FLOAT                  ColorRGBA[4]
		);

		static void WINAPI Draw(
			ID3D11DeviceContext *pContext,
			UINT                VertexCount,
			UINT                StartVertexLocation
		);

		static void WINAPI VSSetShader(
			ID3D11DeviceContext *pContext,
			ID3D11VertexShader  *pVertexShader,
			ID3D11ClassInstance **ppClassInstances,
			UINT                NumClassInstances
		);

		static void WINAPI PSSetShader(
			ID3D11DeviceContext *pContext,
			ID3D11PixelShader   *pPixelShader,
			ID3D11ClassInstance **ppClassInstances,
			UINT                NumClassInstances
		);

		static void WINAPI IASetPrimitiveTopology(
			ID3D11DeviceContext      *pContext,
			D3D11_PRIMITIVE_TOPOLOGY Topology
		);

		static void WINAPI IASetInputLayout(
			ID3D11DeviceContext *pContext,
			ID3D11InputLayout   *pInputLayout
		);

		static void WINAPI IASetIndexBuffer(
			ID3D11DeviceContext *pContext,
			ID3D11Buffer        *pIndexBuffer,
			DXGI_FORMAT         Format,
			UINT                Offset
		);

		static void WINAPI IASetVertexBuffers(
			ID3D11DeviceContext *pContext,
			UINT                StartSlot,
			UINT                NumBuffers,
			ID3D11Buffer        **ppVertexBuffers,
			UINT                *pStrides,
			UINT                *pOffsets
		);

		static void WINAPI OMSetRenderTargets(
			ID3D11DeviceContext    *pContext,
			UINT                   NumViews,
			ID3D11RenderTargetView **ppRenderTargetViews,
			ID3D11DepthStencilView *pDepthStencilView
		);

		static void WINAPI ClearDepthStencilView(
			ID3D11DeviceContext    *pContext,
			ID3D11DepthStencilView *pDepthStencilView,
			UINT                   ClearFlags,
			FLOAT                  Depth,
			UINT8                  Stencil
		);

		static void WINAPI ExecuteCommandList(
			ID3D11DeviceContext *pContext,
			ID3D11CommandList   *pCommandList,
			BOOL                RestoreContextState
		);

		static HRESULT WINAPI FinishCommandList(
			ID3D11DeviceContext *pContext,
			BOOL                RestoreDeferredContextState,
			ID3D11CommandList   **ppCommandList
		);

		static void WINAPI DrawIndexed(
			ID3D11DeviceContext *pContext,
			UINT                IndexCount,
			UINT                StartIndexLocation,
			INT                 BaseVertexLocation
		);
	};

	class SwapChain
	{
	public:
		static HRESULT WINAPI Present(
			IDXGISwapChain *swapChain, UINT syncInterval, UINT flags);
		static HRESULT WINAPI Present1(
			IDXGISwapChain1 *swapChain, UINT syncInterval, UINT presentFlags,
			const DXGI_PRESENT_PARAMETERS *parameters);
	};

	class Factory
	{
	public:
		static HRESULT WINAPI CreateSwapChain(
			IDXGIFactory *factory, IUnknown *device, const DXGI_SWAP_CHAIN_DESC *desc,
			IDXGISwapChain **swapChain);
		static HRESULT WINAPI CreateSwapChainForHwnd(
			IDXGIFactory2 *factory, IUnknown *device, HWND window,
			const DXGI_SWAP_CHAIN_DESC1 *desc, const DXGI_SWAP_CHAIN_FULLSCREEN_DESC *fullscreen,
			IDXGIOutput *restrictToOutput, IDXGISwapChain1 **swapChain);
	};

	static HRESULT WINAPI CreateDXGIFactory(const IID &riid, void **factory);
	static HRESULT WINAPI CreateDXGIFactory1(const IID &riid, void **factory);
	static HRESULT WINAPI CreateDXGIFactory2(UINT flags, const IID &riid, void **factory);

	class Deferred {
	public:
		static HRESULT WINAPI Map(ID3D11DeviceContext *, ID3D11Resource *, UINT, D3D11_MAP, UINT,
			D3D11_MAPPED_SUBRESOURCE *);
		static void WINAPI Unmap(ID3D11DeviceContext *, ID3D11Resource *, UINT);
		static void WINAPI CopyResource(ID3D11DeviceContext *, ID3D11Resource *, ID3D11Resource *);
		static void WINAPI UpdateSubresource(
			ID3D11DeviceContext *pContext,
			ID3D11Resource      *pDstResource,
			UINT                DstSubresource,
			D3D11_BOX           *pDstBox,
			void                *pSrcData,
			UINT                SrcRowPitch,
			UINT                SrcDepthPitch
		);

		static void WINAPI CopySubresourceRegion(
			ID3D11DeviceContext *pContext,
			ID3D11Resource      *pDstResource,
			UINT                DstSubresource,
			UINT                DstX,
			UINT                DstY,
			UINT                DstZ,
			ID3D11Resource      *pSrcResource,
			UINT                SrcSubresource,
			D3D11_BOX           *pSrcBox
		);

		static void WINAPI VSSetShaderResources(
			ID3D11DeviceContext      *pContext,
			UINT                     StartSlot,
			UINT                     NumViews,
			ID3D11ShaderResourceView **ppShaderResourceViews
		);

		static void WINAPI PSSetShaderResources(
			ID3D11DeviceContext      *pContext,
			UINT                     StartSlot,
			UINT                     NumViews,
			ID3D11ShaderResourceView **ppShaderResourceViews
		);

		static void WINAPI VSSetSamplers(
			ID3D11DeviceContext *pContext,
			UINT                StartSlot,
			UINT                NumSamplers,
			ID3D11SamplerState  **ppSamplers
		);

		static void WINAPI PSSetSamplers(
			ID3D11DeviceContext *pContext,
			UINT                StartSlot,
			UINT                NumSamplers,
			ID3D11SamplerState  **ppSamplers
		);

		static void WINAPI RSSetViewports(
			ID3D11DeviceContext *pContext,
			UINT                NumViewports,
			D3D11_VIEWPORT      *pViewports
		);

		static void WINAPI RSSetScissorRects(
			ID3D11DeviceContext *pContext,
			UINT                NumRects,
			D3D11_RECT          *pRects
		);

		static void WINAPI ClearRenderTargetView(
			ID3D11DeviceContext    *pContext,
			ID3D11RenderTargetView *pRenderTargetView,
			FLOAT                  ColorRGBA[4]
		);

		static void WINAPI Draw(
			ID3D11DeviceContext *pContext,
			UINT                VertexCount,
			UINT                StartVertexLocation
		);

		static void WINAPI VSSetShader(
			ID3D11DeviceContext *pContext,
			ID3D11VertexShader  *pVertexShader,
			ID3D11ClassInstance **ppClassInstances,
			UINT                NumClassInstances
		);

		static void WINAPI PSSetShader(
			ID3D11DeviceContext *pContext,
			ID3D11PixelShader   *pPixelShader,
			ID3D11ClassInstance **ppClassInstances,
			UINT                NumClassInstances
		);

		static void WINAPI IASetPrimitiveTopology(
			ID3D11DeviceContext      *pContext,
			D3D11_PRIMITIVE_TOPOLOGY Topology
		);

		static void WINAPI IASetInputLayout(
			ID3D11DeviceContext *pContext,
			ID3D11InputLayout   *pInputLayout
		);

		static void WINAPI IASetIndexBuffer(
			ID3D11DeviceContext *pContext,
			ID3D11Buffer        *pIndexBuffer,
			DXGI_FORMAT         Format,
			UINT                Offset
		);

		static void WINAPI IASetVertexBuffers(
			ID3D11DeviceContext *pContext,
			UINT                StartSlot,
			UINT                NumBuffers,
			ID3D11Buffer        **ppVertexBuffers,
			UINT                *pStrides,
			UINT                *pOffsets
		);

		static void WINAPI OMSetRenderTargets(
			ID3D11DeviceContext    *pContext,
			UINT                   NumViews,
			ID3D11RenderTargetView **ppRenderTargetViews,
			ID3D11DepthStencilView *pDepthStencilView
		);

		static void WINAPI ClearDepthStencilView(
			ID3D11DeviceContext    *pContext,
			ID3D11DepthStencilView *pDepthStencilView,
			UINT                   ClearFlags,
			FLOAT                  Depth,
			UINT8                  Stencil
		);

		static void WINAPI ExecuteCommandList(
			ID3D11DeviceContext *pContext,
			ID3D11CommandList   *pCommandList,
			BOOL                RestoreContextState
		);

		static HRESULT WINAPI FinishCommandList(
			ID3D11DeviceContext *pContext,
			BOOL                RestoreDeferredContextState,
			ID3D11CommandList   **ppCommandList
		);

		static void WINAPI DrawIndexed(
			ID3D11DeviceContext *pContext,
			UINT                IndexCount,
			UINT                StartIndexLocation,
			INT                 BaseVertexLocation
		);
	};

	class Device {
	public:
		static HRESULT WINAPI CreateBuffer(ID3D11Device *, const D3D11_BUFFER_DESC *,
			const D3D11_SUBRESOURCE_DATA *, ID3D11Buffer **);
		static HRESULT WINAPI CreateTexture2D(
			ID3D11Device           *pDevice,
			D3D11_TEXTURE2D_DESC   *pDesc,
			D3D11_SUBRESOURCE_DATA *pInitialData,
			ID3D11Texture2D        **ppTexture2D
		);

		static HRESULT WINAPI CreateVertexShader(
			ID3D11Device       *pDevice,
			void               *pShaderBytecode,
			SIZE_T             BytecodeLength,
			ID3D11ClassLinkage *pClassLinkage,
			ID3D11VertexShader **ppVertexShader
		);

		static HRESULT WINAPI CreatePixelShader(
			ID3D11Device       *pDevice,
			void               *pShaderBytecode,
			SIZE_T             BytecodeLength,
			ID3D11ClassLinkage *pClassLinkage,
			ID3D11PixelShader  **ppPixelShader
		);

		static HRESULT WINAPI CreateRenderTargetView(
			ID3D11Device                  *pDevice,
			ID3D11Resource                *pResource,
			D3D11_RENDER_TARGET_VIEW_DESC *pDesc,
			ID3D11RenderTargetView        **ppRTView
		);

		static HRESULT WINAPI CreateShaderResourceView(
			ID3D11Device                    *pDevice,
			ID3D11Resource                  *pResource,
			D3D11_SHADER_RESOURCE_VIEW_DESC *pDesc,
			ID3D11ShaderResourceView        **ppSRView
		);

		static HRESULT WINAPI CreateSamplerState(
			ID3D11Device       *pDevice,
			D3D11_SAMPLER_DESC *pSamplerDesc,
			ID3D11SamplerState **ppSamplerState
		);

		static HRESULT WINAPI CreateDeferredContext(
			ID3D11Device        *pDevice,
			UINT                ContextFlags,
			ID3D11DeviceContext **ppDeferredContext
		);

		static HRESULT WINAPI CreateDevice(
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
		);
	};

	virtual HRESULT WINAPI CreateBuffer(
		HRESULT (WINAPI *function)(ID3D11Device *, const D3D11_BUFFER_DESC *, const D3D11_SUBRESOURCE_DATA *, ID3D11Buffer **),
		ID3D11Device *device, const D3D11_BUFFER_DESC *desc, const D3D11_SUBRESOURCE_DATA *data, ID3D11Buffer **buffer
	);
	virtual HRESULT WINAPI Map(
		HRESULT (WINAPI *function)(ID3D11DeviceContext *, ID3D11Resource *, UINT, D3D11_MAP, UINT, D3D11_MAPPED_SUBRESOURCE *),
		ID3D11DeviceContext *context, ID3D11Resource *resource, UINT subresource, D3D11_MAP type,
		UINT flags, D3D11_MAPPED_SUBRESOURCE *mapped
	);
	virtual void WINAPI Unmap(
		void (WINAPI *function)(ID3D11DeviceContext *, ID3D11Resource *, UINT),
		ID3D11DeviceContext *context, ID3D11Resource *resource, UINT subresource
	);
	virtual void WINAPI CopyResource(
		void (WINAPI *function)(ID3D11DeviceContext *, ID3D11Resource *, ID3D11Resource *),
		ID3D11DeviceContext *context, ID3D11Resource *destination, ID3D11Resource *source
	);

	virtual void WINAPI UpdateSubresource(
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
	);

	virtual void WINAPI CopySubresourceRegion(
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
	);

	virtual void WINAPI VSSetShaderResources(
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
	);

	virtual void WINAPI PSSetShaderResources(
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
	);

	virtual void WINAPI VSSetSamplers(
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
	);

	virtual void WINAPI PSSetSamplers(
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
	);

	virtual void WINAPI RSSetViewports(
		void (WINAPI *pFunction)(
			ID3D11DeviceContext *pContext,
			UINT                NumViewports,
			D3D11_VIEWPORT      *pViewports
		),
		ID3D11DeviceContext *pContext,
		UINT                NumViewports,
		D3D11_VIEWPORT      *pViewports
	);

	virtual void WINAPI RSSetScissorRects(
		void (WINAPI *pFunction)(
			ID3D11DeviceContext *pContext,
			UINT                NumRects,
			D3D11_RECT          *pRects
		),
		ID3D11DeviceContext *pContext,
		UINT                NumRects,
		D3D11_RECT          *pRects
	);

	virtual void WINAPI ClearRenderTargetView(
		void (WINAPI *pFunction)(
			ID3D11DeviceContext    *pContext,
			ID3D11RenderTargetView *pRenderTargetView,
			FLOAT                  ColorRGBA[4]
		),
		ID3D11DeviceContext    *pContext,
		ID3D11RenderTargetView *pRenderTargetView,
		FLOAT                  ColorRGBA[4]
	);

	virtual void WINAPI Draw(
		void (WINAPI *pFunction)(
			ID3D11DeviceContext *pContext,
			UINT                VertexCount,
			UINT                StartVertexLocation
		),
		ID3D11DeviceContext *pContext,
		UINT                VertexCount,
		UINT                StartVertexLocation
	);

	virtual void WINAPI VSSetShader(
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
	);

	virtual void WINAPI PSSetShader(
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
	);

	virtual void WINAPI IASetPrimitiveTopology(
		void (WINAPI *pFunction)(
			ID3D11DeviceContext      *pContext,
			D3D11_PRIMITIVE_TOPOLOGY Topology
		),
		ID3D11DeviceContext      *pContext,
		D3D11_PRIMITIVE_TOPOLOGY Topology
	);

	virtual void WINAPI IASetInputLayout(
		void (WINAPI *pFunction)(
			ID3D11DeviceContext *pContext,
			ID3D11InputLayout   *pInputLayout
		),
		ID3D11DeviceContext *pContext,
		ID3D11InputLayout   *pInputLayout
	);

	virtual void WINAPI IASetIndexBuffer(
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
	);

	virtual void WINAPI IASetVertexBuffers(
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
	);

	virtual void WINAPI OMSetRenderTargets(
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
	);

	virtual void WINAPI ClearDepthStencilView(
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
	);

	virtual void WINAPI ExecuteCommandList(
		void (WINAPI *pFunction)(
			ID3D11DeviceContext *pContext,
			ID3D11CommandList   *pCommandList,
			BOOL                RestoreContextState
		),
		ID3D11DeviceContext *pContext,
		ID3D11CommandList   *pCommandList,
		BOOL                RestoreContextState
	);

	virtual HRESULT WINAPI FinishCommandList(
		HRESULT (WINAPI *pFunction)(
			ID3D11DeviceContext *pContext,
			BOOL                RestoreDeferredContextState,
			ID3D11CommandList   **ppCommandList
		),
		ID3D11DeviceContext *pContext,
		BOOL                RestoreDeferredContextState,
		ID3D11CommandList   **ppCommandList
	);

	virtual void WINAPI DrawIndexed(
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
	);

	virtual HRESULT WINAPI CreateTexture2D(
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
	);

	virtual HRESULT WINAPI CreateVertexShader(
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
	);

	virtual HRESULT WINAPI CreatePixelShader(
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
	);

	virtual HRESULT WINAPI CreateRenderTargetView(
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
	);

	virtual HRESULT WINAPI CreateShaderResourceView(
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
	);

	virtual HRESULT WINAPI CreateSamplerState(
		HRESULT (WINAPI *pFunction)(
			ID3D11Device       *pDevice,
			D3D11_SAMPLER_DESC *pSamplerDesc,
			ID3D11SamplerState **ppSamplerState
		),
		ID3D11Device       *pDevice,
		D3D11_SAMPLER_DESC *pSamplerDesc,
		ID3D11SamplerState **ppSamplerState
	);

	virtual HRESULT WINAPI CreateDeferredContext(
		HRESULT (WINAPI *pFunction)(
			ID3D11Device        *pDevice,
			UINT                ContextFlags,
			ID3D11DeviceContext **ppDeferredContext
		),
		ID3D11Device        *pDevice,
		UINT                ContextFlags,
		ID3D11DeviceContext **ppDeferredContext
	);

	virtual HRESULT WINAPI CreateDevice(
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
	);

	static HRESULT WINAPI CreateDeviceAndSwapChain(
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
		ID3D11DeviceContext **ppImmediateContext);

public:
	static inline ID3D11Device        *Device           = nullptr;
	static inline ID3D11DeviceContext *ImmediateContext = nullptr;
	static inline ID3D11DeviceContext *DeferredContext  = nullptr;

	static inline bool loaded = false;
	static inline bool overlayDisabled = true;
	static inline thread_local bool overlayRendering = false;
	static inline ID3D11DeviceContext *overlayContext = nullptr;
	static inline bool swapChainHooked = false;
};
