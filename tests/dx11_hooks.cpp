#include "m2hook.h"
#include "dx11.h"
#include "mgs1_hud_draw.h"
#include <d3d11.h>
#include <d3d11sdklayers.h>
#include <d3dcompiler.h>
#include <d3d11_4.h>
#include <wrl/client.h>

namespace
{
    M2Hook Hooks;
    unsigned VirtualCalls = 0, AliasCalls = 0, MapCalls = 0, CopyCalls = 0;
    unsigned UpdateCalls = 0, DrawCalls = 0;
    DX11Callbacks::Registry *DrawCallbacks = nullptr;
    unsigned NativeDrawCalls = 0;

    void Require(bool condition, const char *message)
    {
        if (!condition) throw std::runtime_error(message);
    }

    struct VirtualTarget
    {
        __declspec(noinline) virtual int Value(int a, int b, int c, int d, int e, int f)
        {
            return a + b * 2 + c * 3 + d * 4 + e * 5 + f * 6;
        }
    };

    int VirtualReplacement(VirtualTarget *self, int a, int b, int c, int d, int e, int f)
    {
        ++VirtualCalls;
        return Hooks.VirtualInvoke<int>(VirtualReplacement, self, a, b, c, d, e, f) + 10;
    }

    int AliasReplacement(VirtualTarget *, int, int, int, int, int, int)
    {
        ++AliasCalls;
        return -1;
    }

    __declspec(noinline) int CallVirtual(VirtualTarget *object)
    {
        return object->Value(1, 2, 3, 4, 5, 6);
    }

    void TestVirtualInline()
    {
        VirtualTarget one, two;
        auto *vtable = *reinterpret_cast<void ***>(&one);
        Require(CallVirtual(&one) == 91, "Virtual original result failed");
        Require(Hooks.VirtualInlineHook(&one, &VirtualTarget::Value, VirtualReplacement),
            "Virtual-inline hook creation failed");
        Require(*reinterpret_cast<void ***>(&one) == vtable && *reinterpret_cast<void ***>(&two) == vtable,
            "Virtual-inline installation replaced an object vtable");
        Require(CallVirtual(&one) == 101 && CallVirtual(&two) == 101 && VirtualCalls == 2,
            "Virtual-inline register/stack argument forwarding failed");
        Require(Hooks.VirtualInlineHook(&two, &VirtualTarget::Value, AliasReplacement),
            "Shared implementation alias was rejected");
        Require(CallVirtual(&two) == 101 && VirtualCalls == 3 && AliasCalls == 0,
            "Shared implementation was hooked twice");
        Hooks.ClearHooks();
        Require(CallVirtual(&one) == 91 && CallVirtual(&two) == 91,
            "Virtual-inline cleanup did not restore implementation");
        Require(Hooks.VirtualInlineHook(&one, &VirtualTarget::Value, VirtualReplacement),
            "Virtual-inline cleanup did not permit reinstallation");
        Hooks.ClearHooks();
        std::cout << "Virtual-inline vtable identity, shared implementation, argument forwarding and cleanup passed\n";
    }

    HRESULT WINAPI MapReplacement(ID3D11DeviceContext *context, ID3D11Resource *resource,
        UINT subresource, D3D11_MAP type, UINT flags, D3D11_MAPPED_SUBRESOURCE *mapped)
    {
        ++MapCalls;
        return Hooks.VirtualInvoke<HRESULT>(MapReplacement, context, resource, subresource, type, flags, mapped);
    }

    void WINAPI CopyReplacement(ID3D11DeviceContext *context, ID3D11Resource *destination,
        UINT subresource, UINT x, UINT y, UINT z, ID3D11Resource *source, UINT sourceSubresource, const D3D11_BOX *box)
    {
        ++CopyCalls;
        Hooks.VirtualInvoke<void>(CopyReplacement, context, destination, subresource, x, y, z, source, sourceSubresource, box);
    }

    HRESULT WINAPI DeferredMapReplacement(ID3D11DeviceContext *context, ID3D11Resource *resource,
        UINT subresource, D3D11_MAP type, UINT flags, D3D11_MAPPED_SUBRESOURCE *mapped)
    {
        ++MapCalls;
        return Hooks.VirtualInvoke<HRESULT>(DeferredMapReplacement, context, resource, subresource, type, flags, mapped);
    }

    void WINAPI UpdateReplacement(ID3D11DeviceContext *context, ID3D11Resource *resource, UINT subresource,
        const D3D11_BOX *box, const void *source, UINT rowPitch, UINT depthPitch)
    {
        ++UpdateCalls;
        Hooks.VirtualInvoke<void>(UpdateReplacement, context, resource, subresource, box, source, rowPitch, depthPitch);
    }

    void WINAPI DrawReplacement(ID3D11DeviceContext *context, UINT count, UINT start)
    {
        ++DrawCalls;
        if (DrawCallbacks && DrawCallbacks->Draw(context, count, start)) return;
        ++NativeDrawCalls;
        Hooks.VirtualInvoke<void>(DrawReplacement, context, count, start);
    }

    void TestCallbacks()
    {
        DX11Callbacks::Registry empty;
        empty.Start();
        Require(!empty.Draw(nullptr, 3, 1) && !empty.DrawIndexed(nullptr, 6, 2, -1),
            "Empty callbacks consumed a native draw");
        Require(!empty.Register({}), "Registration remained mutable after startup");
        DX11Callbacks::Registry callbacks;
        Require(callbacks.Register({}), "Empty optional callbacks were rejected");
        static std::vector<unsigned> order;
        order.clear();
        Require(callbacks.Register({
            [](ID3D11Device *) { order.push_back(1); },
            [](ID3D11DeviceContext *) { order.push_back(2); },
            [](ID3D11DeviceContext *, unsigned count, unsigned start) {
                Require(count == 3 && start == 1, "Draw arguments changed");
                order.push_back(3);
                return false;
            },
            [](ID3D11DeviceContext *, unsigned count, unsigned start, int base) {
                Require(count == 6 && start == 2 && base == -1, "Indexed arguments changed");
                order.push_back(4);
                return false;
            }
        }), "Observer registration failed");
        Require(callbacks.Register({
            nullptr, nullptr,
            [](ID3D11DeviceContext *, unsigned, unsigned) { order.push_back(5); return true; },
            [](ID3D11DeviceContext *, unsigned, unsigned, int) { order.push_back(6); return true; }
        }), "Replacement registration failed");
        Require(callbacks.Register({
            nullptr, nullptr,
            [](ID3D11DeviceContext *, unsigned, unsigned) { throw std::runtime_error("Handled draw dispatched twice"); return false; },
            [](ID3D11DeviceContext *, unsigned, unsigned, int) { throw std::runtime_error("Handled indexed draw dispatched twice"); return false; }
        }), "Trailing callback registration failed");
        callbacks.Start();
        callbacks.DeviceCreated(nullptr);
        callbacks.ContextCreated(nullptr);
        Require(callbacks.Draw(nullptr, 3, 1) && callbacks.DrawIndexed(nullptr, 6, 2, -1),
            "Replacement did not consume draws");
        Require(order == std::vector<unsigned> { 1, 2, 3, 5, 4, 6 }, "Callback order changed");
        Require(!callbacks.Register({}), "Late callback registration succeeded");
        std::cout << "D3D11 callbacks: startup sealing, optional notifications, ordered dispatch and handled draws passed\n";
    }

    void TestRepeatedCalls(D3D_DRIVER_TYPE driver, bool deferred)
    {
        using Microsoft::WRL::ComPtr;
        ComPtr<ID3D11Device> device;
        ComPtr<ID3D11DeviceContext> context;
        Require(SUCCEEDED(D3D11CreateDevice(nullptr, driver, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
            nullptr, 0, D3D11_SDK_VERSION, &device, nullptr, &context)), "Repeated-call device creation failed");
        ComPtr<ID3D11DeviceContext> immediate = context;
        if (deferred)
        {
            context.Reset();
            Require(SUCCEEDED(device->CreateDeferredContext(0, &context)), "Repeated-call deferred creation failed");
        }
        auto *vtable = *reinterpret_cast<void ***>(context.Get());
        const auto install = [&]<unsigned Variant>() {
            return Hooks.VirtualInlineHook<Variant, UpdateReplacement>(context.Get(), &ID3D11DeviceContext::UpdateSubresource)
                && Hooks.VirtualInlineHook<Variant, DrawReplacement>(context.Get(), &ID3D11DeviceContext::Draw);
        };
        ComPtr<ID3D11Multithread> multithread;
        if (!deferred)
        {
            Require(SUCCEEDED(context.As(&multithread)), "Multithread interface unavailable");
            const BOOL originalProtection = multithread->GetMultithreadProtected();
            Require(DX11::HookImmediateDispatch(context.Get(), install), "Protection dispatch interception failed");
            Require(multithread->GetMultithreadProtected() == originalProtection, "Hook installation changed protection");
        }
        else Require(install.template operator()<0>(), "Deferred interception failed");
        ComPtr<ID3DBlob> vs, ps, errors;
        const char shader[] =
            "float4 VS(uint id:SV_VertexID):SV_Position {"
            "return float4(id==1 ? 3:-1, id==2 ? 3:-1, 0, 1);}"
            "float4 PS():SV_Target {return float4(1,0,0,1);}";
        Require(SUCCEEDED(D3DCompile(shader, sizeof(shader), nullptr, nullptr, nullptr, "VS", "vs_4_0",
            0, 0, &vs, &errors)), "Repeated-call vertex shader compile failed");
        Require(SUCCEEDED(D3DCompile(shader, sizeof(shader), nullptr, nullptr, nullptr, "PS", "ps_4_0",
            0, 0, &ps, &errors)), "Repeated-call pixel shader compile failed");
        ComPtr<ID3D11VertexShader> vertexShader;
        ComPtr<ID3D11PixelShader> pixelShader;
        Require(SUCCEEDED(device->CreateVertexShader(vs->GetBufferPointer(), vs->GetBufferSize(), nullptr, &vertexShader))
            && SUCCEEDED(device->CreatePixelShader(ps->GetBufferPointer(), ps->GetBufferSize(), nullptr, &pixelShader)),
            "Repeated-call shader creation failed");
        D3D11_TEXTURE2D_DESC texture {};
        texture.Width = texture.Height = 16;
        texture.MipLevels = texture.ArraySize = texture.SampleDesc.Count = 1;
        texture.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        texture.BindFlags = D3D11_BIND_RENDER_TARGET;
        ComPtr<ID3D11Texture2D> target;
        ComPtr<ID3D11RenderTargetView> view;
        Require(SUCCEEDED(device->CreateTexture2D(&texture, nullptr, &target))
            && SUCCEEDED(device->CreateRenderTargetView(target.Get(), nullptr, &view)), "Repeated-call target creation failed");
        auto *rtv = view.Get();
        context->OMSetRenderTargets(1, &rtv, nullptr);
        D3D11_VIEWPORT viewport { 0, 0, 16, 16, 0, 1 };
        context->RSSetViewports(1, &viewport);
        context->VSSetShader(vertexShader.Get(), nullptr, 0);
        context->PSSetShader(pixelShader.Get(), nullptr, 0);
        context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        D3D11_BUFFER_DESC desc {};
        desc.ByteWidth = 32;
        desc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
        ComPtr<ID3D11Buffer> buffer;
        Require(SUCCEEDED(device->CreateBuffer(&desc, nullptr, &buffer)), "Repeated-call buffer creation failed");
        if (multithread)
        {
            multithread->SetMultithreadProtected(TRUE);
            const auto before = MGS1HUDDraw::Snapshot(context.Get(), 3, 0);
            Require(DX11::HookImmediateDispatch(context.Get(), install), "Protection dispatch reinstallation failed");
            Require(multithread->GetMultithreadProtected()
                && MGS1HUDDraw::Snapshot(context.Get(), 3, 0) == before,
                "Dispatch installation changed existing protection or pipeline state");
            multithread->SetMultithreadProtected(FALSE);
        }
        UpdateCalls = DrawCalls = 0;
        const unsigned values[8] { 11, 22, 33, 44, 55, 66, 77, 88 };
        for (unsigned i = 0; i < 4096; ++i)
        {
            if (multithread && i % 128 == 32) multithread->SetMultithreadProtected(TRUE);
            if (multithread && i % 128 == 64) multithread->Enter();
            context->UpdateSubresource(buffer.Get(), 0, nullptr, values, 0, 0);
            context->Draw(3, 0);
            if (multithread && i % 128 == 95) multithread->Leave();
            if (multithread && i % 128 == 96) multithread->SetMultithreadProtected(FALSE);
            if (i % 64 == 0)
            {
                if (deferred)
                {
                    ComPtr<ID3D11CommandList> commands;
                    Require(SUCCEEDED(context->FinishCommandList(TRUE, &commands)), "Repeated-call command recording failed");
                    immediate->ExecuteCommandList(commands.Get(), TRUE);
                }
                else context->Flush();
            }
        }
        std::cout << "Repeated calls driver=" << driver << ", deferred=" << deferred
            << ": uploads=" << UpdateCalls << ", draws=" << DrawCalls << '\n';
        Require(UpdateCalls == 4096 && DrawCalls == 4096, "Repeated D3D11 calls bypassed interception");
        Require(*reinterpret_cast<void ***>(context.Get()) == vtable, "Repeated-call context vtable changed");
        DX11Callbacks::Registry callbacks;
        static unsigned observed = 0, replaced = 0;
        static bool internal = false;
        observed = replaced = 0;
        Require(callbacks.Register({
            nullptr, nullptr,
            [](ID3D11DeviceContext *context, unsigned count, unsigned start) {
                if (internal) return false;
                Require(count == 3 && start == 0, "Intercepted draw arguments changed");
                ++observed;
                return false;
            }
        }), "Draw observer registration failed");
        Require(callbacks.Register({
            nullptr, nullptr,
            [](ID3D11DeviceContext *context, unsigned count, unsigned start) {
                if (internal || observed % 2) return false;
                ++replaced;
                internal = true;
                context->Draw(count, start);
                internal = false;
                return true;
            }
        }), "Draw replacement registration failed");
        callbacks.Start();
        ComPtr<ID3D11Query> statistics;
        const D3D11_QUERY_DESC query { D3D11_QUERY_PIPELINE_STATISTICS, 0 };
        Require(SUCCEEDED(device->CreateQuery(&query, &statistics)), "Callback statistics query creation failed");
        context->Begin(statistics.Get());
        DrawCalls = NativeDrawCalls = 0;
        DrawCallbacks = &callbacks;
        for (unsigned i = 0; i < 16; ++i) context->Draw(3, 0);
        DrawCallbacks = nullptr;
        context->End(statistics.Get());
        std::cout << "Callback counts: observed=" << observed << ", replaced=" << replaced
            << ", intercepted=" << DrawCalls << ", native=" << NativeDrawCalls << '\n';
        Require(observed == 16 && replaced == 8 && DrawCalls == 16 && NativeDrawCalls == 8,
            "Callback dispatch lost/duplicated native draws or recaptured internal replay");
        if (deferred)
        {
            ComPtr<ID3D11CommandList> commands;
            Require(SUCCEEDED(context->FinishCommandList(TRUE, &commands)), "Callback command recording failed");
            immediate->ExecuteCommandList(commands.Get(), TRUE);
        }
        immediate->Flush();
        D3D11_QUERY_DATA_PIPELINE_STATISTICS actual {};
        HRESULT queryResult;
        const auto deadline = GetTickCount64() + 5000;
        while ((queryResult = immediate->GetData(statistics.Get(), &actual, sizeof(actual), 0)) == S_FALSE
            && GetTickCount64() < deadline)
            SwitchToThread();
        Require(queryResult == S_OK && actual.IAVertices == 48 && actual.IAPrimitives == 16,
            "Callback fallthrough/replacement did not execute exactly 16 native triangles");
        std::cout << "D3D11 callback interception: native fallthrough and reentrant replacement execute exactly once\n";
        Hooks.ClearHooks();
        Require(device->GetDeviceRemovedReason() == S_OK, "Repeated-call interception removed device");
    }

    void TestD3D11()
    {
        using Microsoft::WRL::ComPtr;
        ComPtr<ID3D11Device> device;
        ComPtr<ID3D11DeviceContext> context, deferred;
        Require(SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, D3D11_CREATE_DEVICE_DEBUG,
            nullptr, 0, D3D11_SDK_VERSION, &device, nullptr, &context)), "WARP debug device creation failed");
        Require(SUCCEEDED(device->CreateDeferredContext(0, &deferred)), "Deferred context creation failed");
        auto *deviceVtable = *reinterpret_cast<void ***>(device.Get());
        auto *contextVtable = *reinterpret_cast<void ***>(context.Get());
        auto *deferredVtable = *reinterpret_cast<void ***>(deferred.Get());
        const unsigned values[] = { 11, 22, 33, 44, 55, 66, 77, 88 };
        D3D11_BUFFER_DESC desc {};
        desc.ByteWidth = sizeof(values);
        desc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
        D3D11_SUBRESOURCE_DATA data { values, 0, 0 };
        ComPtr<ID3D11Buffer> source, staging, dynamic;
        Require(SUCCEEDED(device->CreateBuffer(&desc, &data, &source)), "Source buffer creation failed");
        desc.BindFlags = 0;
        desc.Usage = D3D11_USAGE_STAGING;
        desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        Require(SUCCEEDED(device->CreateBuffer(&desc, nullptr, &staging)), "Staging buffer creation failed");
        desc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
        desc.Usage = D3D11_USAGE_DYNAMIC;
        desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        Require(SUCCEEDED(device->CreateBuffer(&desc, nullptr, &dynamic)), "Dynamic buffer creation failed");
        D3D11_MAPPED_SUBRESOURCE rejected {};
        const HRESULT originalFailure = context->Map(source.Get(), 0, D3D11_MAP_READ, 0, &rejected);
        Require(FAILED(originalFailure), "Invalid original Map unexpectedly succeeded");
        {
            ComPtr<ID3D11InfoQueue> queue;
            Require(SUCCEEDED(device.As(&queue)), "Original debug info queue unavailable");
            queue->ClearStoredMessages();
        }
        Require(DX11::HookImmediateDispatch(context.Get(), [&]<unsigned Variant>() {
            return Hooks.VirtualInlineHook<Variant, MapReplacement>(context.Get(), &ID3D11DeviceContext::Map)
                && Hooks.VirtualInlineHook<Variant, CopyReplacement>(context.Get(), &ID3D11DeviceContext::CopySubresourceRegion);
        }), "D3D11 Map/copy dispatch interception failed");
        Require(Hooks.VirtualInlineHook(deferred.Get(), &ID3D11DeviceContext::Map, DeferredMapReplacement),
            "D3D11 deferred Map interception failed");
        const D3D11_BOX box { 4, 0, 0, 16, 1, 1 };
        context->CopySubresourceRegion(staging.Get(), 0, 8, 0, 0, source.Get(), 0, &box);
        D3D11_MAPPED_SUBRESOURCE mapped {};
        Require(SUCCEEDED(context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped)), "Hooked readback Map failed");
        Require(!memcmp(static_cast<const unsigned char *>(mapped.pData) + 8, values + 1, 12),
            "Hooked copy changed box, offset or register/stack arguments");
        context->Unmap(staging.Get(), 0);
        Require(SUCCEEDED(deferred->Map(dynamic.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped)),
            "Hooked deferred Map failed");
        memcpy(mapped.pData, values, sizeof(values));
        deferred->Unmap(dynamic.Get(), 0);
        Require(MapCalls == 2 && CopyCalls == 1, "Hooked D3D11 calls were lost or duplicated");
        ComPtr<ID3D11Multithread> multithread;
        Require(SUCCEEDED(context.As(&multithread)), "Debug multithread interface unavailable");
        const BOOL originalProtection = multithread->GetMultithreadProtected();
        for (unsigned mode = 0; mode < 3; ++mode)
        {
            multithread->SetMultithreadProtected(mode != 0);
            if (mode == 2) multithread->Enter();
            context->CopySubresourceRegion(staging.Get(), 0, 8, 0, 0, source.Get(), 0, &box);
            Require(SUCCEEDED(context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped)), "Protected readback Map failed");
            Require(!memcmp(static_cast<const unsigned char *>(mapped.pData) + 8, values + 1, 12),
                "Protected copy changed box, offset or stack arguments");
            context->Unmap(staging.Get(), 0);
            if (mode == 2) multithread->Leave();
        }
        multithread->SetMultithreadProtected(originalProtection);
        Require(MapCalls == 5 && CopyCalls == 4, "Protected Map/copy calls were lost or duplicated");
        ComPtr<ID3D11InfoQueue> queue;
        Require(SUCCEEDED(device.As(&queue)), "Debug info queue changed after interception");
        for (UINT64 i = 0; i < queue->GetNumStoredMessagesAllowedByRetrievalFilter(); ++i)
        {
            SIZE_T bytes = 0;
            Require(SUCCEEDED(queue->GetMessage(i, nullptr, &bytes)), "Debug message sizing failed");
            std::vector<std::max_align_t> storage((bytes + sizeof(std::max_align_t) - 1) / sizeof(std::max_align_t));
            auto *message = reinterpret_cast<D3D11_MESSAGE *>(storage.data());
            Require(SUCCEEDED(queue->GetMessage(i, message, &bytes)), "Debug message read failed");
            if (message->Severity <= D3D11_MESSAGE_SEVERITY_ERROR)
            {
                std::cerr << message->pDescription << '\n';
                Require(false, "D3D11 reported an interception error");
            }
        }
        Require(*reinterpret_cast<void ***>(device.Get()) == deviceVtable
            && *reinterpret_cast<void ***>(context.Get()) == contextVtable
            && *reinterpret_cast<void ***>(deferred.Get()) == deferredVtable,
            "D3D11 vtable identity changed");
        Require(context->Map(source.Get(), 0, D3D11_MAP_READ, 0, &mapped) == originalFailure,
            "Failed Map HRESULT was changed by interception");
        for (unsigned mode = 0; mode < 3; ++mode)
        {
            multithread->SetMultithreadProtected(mode != 0);
            if (mode == 2) multithread->Enter();
            Require(context->Map(source.Get(), 0, D3D11_MAP_READ, 0, &mapped) == originalFailure,
                "Protected failed Map HRESULT changed");
            if (mode == 2) multithread->Leave();
        }
        multithread->SetMultithreadProtected(originalProtection);
        Require(MapCalls == 9, "Protected failed Map calls were lost or duplicated");
        Hooks.ClearHooks();
        Require(device->GetDeviceRemovedReason() == S_OK, "Interception removed WARP device");
        std::cout << "D3D11 WARP inline interception: exact boxed readback, deferred Map, HRESULTs and vtable identity passed\n";
    }
}

int main(int argc, char **argv)
{
    try
    {
        TestVirtualInline();
        TestCallbacks();
        TestD3D11();
        for (bool deferred : { false, true })
        {
            TestRepeatedCalls(D3D_DRIVER_TYPE_WARP, deferred);
            if (argc > 1 && std::string(argv[1]) == "--hardware")
                TestRepeatedCalls(D3D_DRIVER_TYPE_HARDWARE, deferred);
        }
        return 0;
    }
    catch (const std::exception &error)
    {
        DrawCallbacks = nullptr;
        Hooks.ClearHooks();
        std::cerr << error.what() << '\n';
        return 1;
    }
}
