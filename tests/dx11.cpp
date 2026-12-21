#include "m2hook.h"
#include "dx11.h"
#include <d3d11sdklayers.h>
#include <d3dcompiler.h>
#include <wrl/client.h>

namespace
{
    using Microsoft::WRL::ComPtr;

    void Require(bool condition, const char *message)
    {
        if (!condition) throw std::runtime_error(message);
    }

    void CheckDebugQueue(ID3D11InfoQueue *queue)
    {
        for (UINT64 i = 0; i < queue->GetNumStoredMessages(); ++i) {
            SIZE_T bytes = 0;
            Require(SUCCEEDED(queue->GetMessage(i, nullptr, &bytes)), "Debug message sizing failed");
            std::vector<std::max_align_t> storage((bytes + sizeof(std::max_align_t) - 1) / sizeof(std::max_align_t));
            auto *message = reinterpret_cast<D3D11_MESSAGE *>(storage.data());
            Require(SUCCEEDED(queue->GetMessage(i, message, &bytes)), "Debug message read failed");
            if (message->Severity <= D3D11_MESSAGE_SEVERITY_ERROR) {
                std::cerr << message->pDescription << '\n';
                Require(false, "Unified interception produced a D3D11 error");
            }
        }
        queue->ClearStoredMessages();
    }

    struct Interception : DX11
    {
        using DX11::HookDevice;
        using DX11::HookContext;
    };

    struct Events
    {
        unsigned Maps = 0, Unmapping = 0, Unmapped = 0, Updates = 0;
        unsigned Copies = 0, Regions = 0, Clears = 0, Draws = 0, Indexed = 0, Drawn = 0;
        unsigned VSResources = 0, PSResources = 0, VSSamplers = 0, PSSamplers = 0;
        unsigned Viewports = 0, Scissors = 0, VertexShaders = 0, PixelShaders = 0;
        unsigned Topologies = 0, Layouts = 0, Indices = 0, Vertices = 0, Targets = 0;
        unsigned DepthClears = 0, Finished = 0, Executed = 0;
        const void *MappedData = nullptr;
    };

    Events Counts[2];
    unsigned Devices = 0, Contexts = 0, Buffers = 0;
    unsigned Textures = 0, VertexShaders = 0, PixelShaders = 0, ResourceViews = 0;
    unsigned TargetViews = 0, Samplers = 0, DeferredFactories = 0;
    ID3D11CommandList *LastCommands = nullptr;
    BOOL FinishRestore = FALSE, ExecuteRestore = TRUE;
    bool Internal = false;

    std::array<unsigned, 8> CopyBaseline(
        ID3D11Device *device, ID3D11DeviceContext *immediate, ID3D11DeviceContext *context, HRESULT &mapFailure
    )
    {
        const unsigned initial[8] { 1, 2, 3, 4, 5, 6, 7, 8 };
        const unsigned replacement[8] { 33, 44, 55, 66, 77, 88, 99, 111 };
        D3D11_BUFFER_DESC desc {};
        desc.ByteWidth = sizeof(initial);
        desc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
        const D3D11_SUBRESOURCE_DATA data { initial, 0, 0 };
        ComPtr<ID3D11Buffer> source, destination, readback;
        Require(SUCCEEDED(device->CreateBuffer(&desc, &data, &source))
            && SUCCEEDED(device->CreateBuffer(&desc, &data, &destination)), "Baseline buffers failed");
        D3D11_MAPPED_SUBRESOURCE mapped {};
        mapFailure = context->Map(source.Get(), 0, D3D11_MAP_READ, 0, &mapped);
        Require(FAILED(mapFailure), "Invalid Map baseline unexpectedly succeeded");
        const D3D11_BOX box { 8, 0, 0, 16, 1, 1 };
        context->UpdateSubresource(source.Get(), 0, &box, replacement, 0, 0);
        context->CopyResource(destination.Get(), source.Get());
        context->CopySubresourceRegion(destination.Get(), 0, 16, 0, 0, source.Get(), 0, &box);
        if (context != immediate) {
            ComPtr<ID3D11CommandList> commands;
            Require(SUCCEEDED(context->FinishCommandList(FALSE, &commands)), "Baseline recording failed");
            immediate->ExecuteCommandList(commands.Get(), TRUE);
        }
        desc.BindFlags = 0;
        desc.Usage = D3D11_USAGE_STAGING;
        desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        Require(SUCCEEDED(device->CreateBuffer(&desc, nullptr, &readback)), "Baseline readback buffer failed");
        immediate->CopyResource(readback.Get(), destination.Get());
        Require(SUCCEEDED(immediate->Map(readback.Get(), 0, D3D11_MAP_READ, 0, &mapped)), "Baseline readback failed");
        std::array<unsigned, 8> result;
        std::memcpy(result.data(), mapped.pData, sizeof(result));
        immediate->Unmap(readback.Get(), 0);
        return result;
    }

    Events &For(ID3D11DeviceContext *context)
    {
        return Counts[context->GetType() == D3D11_DEVICE_CONTEXT_DEFERRED];
    }

    void CheckDevice(ID3D11DeviceChild *child, ID3D11Device *expected)
    {
        Require(child && expected, "Creation notification lost its device/output");
        ComPtr<ID3D11Device> device;
        child->GetDevice(&device);
        Require(device.Get() == expected, "Creation notification device/output mismatch");
    }

    void TestInterception()
    {
        DX11Callbacks::Callbacks callbacks;
        callbacks.DeviceCreated = [](ID3D11Device *device) {
            Require(device != nullptr, "Missing device notification argument");
            ++Devices;
        };
        callbacks.ContextCreated = [](ID3D11DeviceContext *context) {
            Require(context != nullptr, "Missing context notification argument");
            ++Contexts;
        };
        callbacks.BufferCreated = [](const D3D11_BUFFER_DESC *desc, const D3D11_SUBRESOURCE_DATA *, ID3D11Buffer *buffer) {
            D3D11_BUFFER_DESC actual {};
            buffer->GetDesc(&actual);
            Require(desc && actual.ByteWidth == desc->ByteWidth, "Buffer notification preceded successful creation");
            ++Buffers;
        };
        callbacks.Texture2DCreated = [](ID3D11Device *device, const D3D11_TEXTURE2D_DESC *desc,
            const D3D11_SUBRESOURCE_DATA *data, ID3D11Texture2D *texture) {
            CheckDevice(texture, device);
            D3D11_TEXTURE2D_DESC actual {};
            texture->GetDesc(&actual);
            Require(desc && !data && actual.Width == desc->Width && actual.Height == desc->Height
                && actual.Format == desc->Format, "Texture creation arguments changed");
            ++Textures;
        };
        callbacks.VertexShaderCreated = [](ID3D11Device *device, const void *code, SIZE_T size,
            ID3D11ClassLinkage *linkage, ID3D11VertexShader *shader) {
            CheckDevice(shader, device);
            Require(code && size && !linkage, "Vertex shader creation arguments changed");
            ++VertexShaders;
        };
        callbacks.PixelShaderCreated = [](ID3D11Device *device, const void *code, SIZE_T size,
            ID3D11ClassLinkage *linkage, ID3D11PixelShader *shader) {
            CheckDevice(shader, device);
            Require(code && size && !linkage, "Pixel shader creation arguments changed");
            ++PixelShaders;
        };
        callbacks.ShaderResourceViewCreated = [](ID3D11Device *device, ID3D11Resource *resource,
            const D3D11_SHADER_RESOURCE_VIEW_DESC *desc, ID3D11ShaderResourceView *view) {
            CheckDevice(view, device);
            ComPtr<ID3D11Resource> actual;
            view->GetResource(&actual);
            Require(!desc && actual.Get() == resource, "SRV creation arguments changed");
            ++ResourceViews;
        };
        callbacks.RenderTargetViewCreated = [](ID3D11Device *device, ID3D11Resource *resource,
            const D3D11_RENDER_TARGET_VIEW_DESC *desc, ID3D11RenderTargetView *view) {
            CheckDevice(view, device);
            ComPtr<ID3D11Resource> actual;
            view->GetResource(&actual);
            Require(!desc && actual.Get() == resource, "RTV creation arguments changed");
            ++TargetViews;
        };
        callbacks.SamplerStateCreated = [](ID3D11Device *device, const D3D11_SAMPLER_DESC *desc,
            ID3D11SamplerState *sampler) {
            CheckDevice(sampler, device);
            D3D11_SAMPLER_DESC actual {};
            sampler->GetDesc(&actual);
            Require(desc && actual.Filter == desc->Filter && actual.AddressU == desc->AddressU,
                "Sampler creation arguments changed");
            ++Samplers;
        };
        callbacks.DeferredContextCreated = [](ID3D11Device *device, unsigned flags, ID3D11DeviceContext *context) {
            CheckDevice(context, device);
            Require(!flags && context->GetType() == D3D11_DEVICE_CONTEXT_DEFERRED,
                "Deferred factory arguments changed");
            ++DeferredFactories;
        };
        callbacks.VSShaderResourcesSet = [](ID3D11DeviceContext *context, unsigned start, unsigned count,
            ID3D11ShaderResourceView *const *views) {
            Require(start == 2 && count <= 1 && (!count || views), "VS resource arguments changed");
            ComPtr<ID3D11ShaderResourceView> actual;
            if (count) {
                context->VSGetShaderResources(start, 1, &actual);
                Require(actual.Get() == views[0], "VS resource notification preceded binding");
            }
            ++For(context).VSResources;
        };
        callbacks.PSShaderResourcesSet = [](ID3D11DeviceContext *context, unsigned start, unsigned count,
            ID3D11ShaderResourceView *const *views) {
            Require(start == 2 && count <= 1 && (!count || views), "PS resource arguments changed");
            ComPtr<ID3D11ShaderResourceView> actual;
            if (count) {
                context->PSGetShaderResources(start, 1, &actual);
                Require(actual.Get() == views[0], "PS resource notification preceded binding");
            }
            ++For(context).PSResources;
        };
        callbacks.VSSamplersSet = [](ID3D11DeviceContext *context, unsigned start, unsigned count,
            ID3D11SamplerState *const *samplers) {
            Require(start == 2 && count <= 1 && (!count || samplers), "VS sampler arguments changed");
            ComPtr<ID3D11SamplerState> actual;
            if (count) {
                context->VSGetSamplers(start, 1, &actual);
                Require(actual.Get() == samplers[0], "VS sampler notification preceded binding");
            }
            ++For(context).VSSamplers;
        };
        callbacks.PSSamplersSet = [](ID3D11DeviceContext *context, unsigned start, unsigned count,
            ID3D11SamplerState *const *samplers) {
            Require(start == 2 && count <= 1 && (!count || samplers), "PS sampler arguments changed");
            ComPtr<ID3D11SamplerState> actual;
            if (count) {
                context->PSGetSamplers(start, 1, &actual);
                Require(actual.Get() == samplers[0], "PS sampler notification preceded binding");
            }
            ++For(context).PSSamplers;
        };
        callbacks.ViewportsSet = [](ID3D11DeviceContext *context, unsigned count, const D3D11_VIEWPORT *views) {
            Require(count <= 1 && (!count || views), "Viewport arguments changed");
            UINT actualCount = 1;
            D3D11_VIEWPORT actual {};
            context->RSGetViewports(&actualCount, &actual);
            Require(actualCount == count && (!count || (actual.TopLeftX == views[0].TopLeftX
                && actual.TopLeftY == views[0].TopLeftY && actual.Width == views[0].Width
                && actual.Height == views[0].Height && actual.MinDepth == views[0].MinDepth
                && actual.MaxDepth == views[0].MaxDepth)), "Viewport notification preceded binding");
            ++For(context).Viewports;
        };
        callbacks.ScissorRectsSet = [](ID3D11DeviceContext *context, unsigned count, const D3D11_RECT *rects) {
            Require(count <= 1 && (!count || rects), "Scissor arguments changed");
            UINT actualCount = 1;
            D3D11_RECT actual {};
            context->RSGetScissorRects(&actualCount, &actual);
            Require(actualCount == count && (!count || (actual.left == rects[0].left
                && actual.top == rects[0].top && actual.right == rects[0].right
                && actual.bottom == rects[0].bottom)), "Scissor notification preceded binding");
            ++For(context).Scissors;
        };
        callbacks.VertexShaderSet = [](ID3D11DeviceContext *context, ID3D11VertexShader *shader,
            ID3D11ClassInstance *const *instances, unsigned count) {
            Require(!instances && !count, "VS class-instance arguments changed");
            ComPtr<ID3D11VertexShader> actual;
            context->VSGetShader(&actual, nullptr, nullptr);
            Require(actual.Get() == shader, "VS notification preceded binding");
            ++For(context).VertexShaders;
        };
        callbacks.PixelShaderSet = [](ID3D11DeviceContext *context, ID3D11PixelShader *shader,
            ID3D11ClassInstance *const *instances, unsigned count) {
            Require(!instances && !count, "PS class-instance arguments changed");
            ComPtr<ID3D11PixelShader> actual;
            context->PSGetShader(&actual, nullptr, nullptr);
            Require(actual.Get() == shader, "PS notification preceded binding");
            ++For(context).PixelShaders;
        };
        callbacks.PrimitiveTopologySet = [](ID3D11DeviceContext *context, D3D11_PRIMITIVE_TOPOLOGY topology) {
            D3D11_PRIMITIVE_TOPOLOGY actual {};
            context->IAGetPrimitiveTopology(&actual);
            Require(actual == topology, "Topology notification preceded binding");
            ++For(context).Topologies;
        };
        callbacks.InputLayoutSet = [](ID3D11DeviceContext *context, ID3D11InputLayout *layout) {
            ComPtr<ID3D11InputLayout> actual;
            context->IAGetInputLayout(&actual);
            Require(actual.Get() == layout, "Layout notification preceded binding");
            ++For(context).Layouts;
        };
        callbacks.IndexBufferSet = [](ID3D11DeviceContext *context, ID3D11Buffer *buffer, DXGI_FORMAT format, unsigned offset) {
            ComPtr<ID3D11Buffer> actual;
            DXGI_FORMAT actualFormat {};
            UINT actualOffset = 0;
            context->IAGetIndexBuffer(&actual, &actualFormat, &actualOffset);
            Require(actual.Get() == buffer && actualFormat == format && actualOffset == offset,
                "Index notification preceded binding");
            ++For(context).Indices;
        };
        callbacks.VertexBuffersSet = [](ID3D11DeviceContext *context, unsigned start, unsigned count,
            ID3D11Buffer *const *buffers, const unsigned *strides, const unsigned *offsets) {
            Require(start == 1 && count <= 1 && (!count || (buffers && strides && offsets)),
                "Vertex buffer arguments changed");
            if (count) {
                ComPtr<ID3D11Buffer> actual;
                UINT stride = 0, offset = 0;
                context->IAGetVertexBuffers(start, 1, &actual, &stride, &offset);
                Require(actual.Get() == buffers[0] && stride == strides[0] && offset == offsets[0],
                    "Vertex buffer notification preceded binding");
            }
            ++For(context).Vertices;
        };
        callbacks.RenderTargetsSet = [](ID3D11DeviceContext *context, unsigned count,
            ID3D11RenderTargetView *const *views, ID3D11DepthStencilView *depth) {
            Require(count <= 1 && (!count || views), "Render target arguments changed");
            ComPtr<ID3D11RenderTargetView> actual;
            ComPtr<ID3D11DepthStencilView> actualDepth;
            context->OMGetRenderTargets(1, &actual, &actualDepth);
            Require(actual.Get() == (count ? views[0] : nullptr) && actualDepth.Get() == depth,
                "Render target notification preceded binding");
            ++For(context).Targets;
        };
        callbacks.DepthStencilClearing = [](ID3D11DeviceContext *context, ID3D11DepthStencilView *view,
            unsigned flags, FLOAT depth, UINT8 stencil) {
            Require(view && flags == (D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL) && depth == 1 && !stencil,
                "Depth clear arguments changed");
            ++For(context).DepthClears;
        };
        callbacks.CommandListFinished = [](ID3D11DeviceContext *context, BOOL restore, ID3D11CommandList *commands) {
            Require(context->GetType() == D3D11_DEVICE_CONTEXT_DEFERRED && commands && restore == FinishRestore,
                "Finished command-list arguments changed");
            LastCommands = commands;
            ++For(context).Finished;
        };
        callbacks.CommandListExecuted = [](ID3D11DeviceContext *context, ID3D11CommandList *commands, BOOL restore) {
            Require(context->GetType() == D3D11_DEVICE_CONTEXT_IMMEDIATE && commands == LastCommands
                && restore == ExecuteRestore, "Executed command-list arguments changed");
            LastCommands = nullptr;
            ++For(context).Executed;
        };
        callbacks.Mapped = [](ID3D11DeviceContext *context, ID3D11Resource *, unsigned subresource,
            D3D11_MAP, const D3D11_MAPPED_SUBRESOURCE *mapped) {
            Require(subresource == 0 && mapped && mapped->pData, "Successful Map notification lost its data");
            auto &events = For(context);
            ++events.Maps;
            events.MappedData = mapped->pData;
        };
        callbacks.Unmapping = [](ID3D11DeviceContext *context, ID3D11Resource *, unsigned subresource) {
            auto &events = For(context);
            Require(!subresource && events.MappedData && events.Unmapping == events.Unmapped,
                "Unmapping did not precede Unmapped");
            volatile auto value = *static_cast<const unsigned char *>(events.MappedData);
            (void)value;
            ++events.Unmapping;
        };
        callbacks.Unmapped = [](ID3D11DeviceContext *context, ID3D11Resource *, unsigned) {
            auto &events = For(context);
            Require(events.Unmapping == events.Unmapped + 1, "Unmapped notification order changed");
            events.MappedData = nullptr;
            ++events.Unmapped;
        };
        callbacks.Updated = [](ID3D11DeviceContext *context, ID3D11Resource *, unsigned subresource,
            const D3D11_BOX *box, const void *data, unsigned row, unsigned depth) {
            Require(!subresource && box && box->left == 8 && box->right == 16 && data && !row && !depth,
                "Boxed upload notification arguments changed");
            ++For(context).Updates;
        };
        callbacks.Clearing = [](ID3D11DeviceContext *context, ID3D11RenderTargetView *view, const FLOAT *color) {
            Require(view && color && color[0] == 0 && color[3] == 1, "Clear notification arguments changed");
            ++For(context).Clears;
        };
        callbacks.Copied = [](ID3D11DeviceContext *context, const DX11Callbacks::Copy &copy) {
            Require(copy.Destination && copy.Source, "Copy notification lost resource identities");
            if (copy.WholeResource) ++For(context).Copies;
            else {
                Require(!copy.DestinationSubresource && !copy.SourceSubresource && copy.X == 16
                    && !copy.Y && !copy.Z && copy.Box && copy.Box->left == 8 && copy.Box->right == 16,
                    "Region-copy notification arguments changed");
                ++For(context).Regions;
            }
        };
        callbacks.Draw = [](ID3D11DeviceContext *context, unsigned count, unsigned start) {
            if (Internal) return false;
            Require(count == 3 && !start, "Draw notification arguments changed");
            auto &events = For(context);
            if (++events.Draws % 2) return false;
            Internal = true;
            context->Draw(count, start);
            Internal = false;
            return true;
        };
        callbacks.DrawIndexed = [](ID3D11DeviceContext *context, unsigned count, unsigned start, int base) {
            if (Internal) return false;
            Require(count == 3 && !start && !base, "Indexed notification arguments changed");
            auto &events = For(context);
            if (++events.Indexed % 2) return false;
            Internal = true;
            context->DrawIndexed(count, start, base);
            Internal = false;
            return true;
        };
        callbacks.Drawn = [](ID3D11DeviceContext *context) {
            Require(!Internal, "Callback-issued draw was dispatched again");
            ++For(context).Drawn;
        };
        Require(DX11::RegisterCallbacks({}) && DX11::RegisterCallbacks(callbacks),
            "Startup callback registration failed");
        ComPtr<ID3D11Device> device;
        ComPtr<ID3D11DeviceContext> immediate, deferred;
        Require(SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr,
            D3D11_CREATE_DEVICE_DEBUG, nullptr, 0, D3D11_SDK_VERSION, &device, nullptr, &immediate)),
            "Debug WARP creation failed");
        ComPtr<ID3D11InfoQueue> queue;
        Require(SUCCEEDED(device.As(&queue)), "Debug queue unavailable");
        ComPtr<ID3D11DeviceContext> baselineDeferred;
        Require(SUCCEEDED(device->CreateDeferredContext(0, &baselineDeferred)), "Baseline deferred creation failed");
        HRESULT mapFailures[2];
        const std::array golden {
            CopyBaseline(device.Get(), immediate.Get(), immediate.Get(), mapFailures[0]),
            CopyBaseline(device.Get(), immediate.Get(), baselineDeferred.Get(), mapFailures[1])
        };
        baselineDeferred.Reset();
        D3D11_BUFFER_DESC invalid {};
        ComPtr<ID3D11Buffer> rejected;
        const auto bufferFailure = device->CreateBuffer(&invalid, nullptr, &rejected);
        Require(FAILED(bufferFailure), "Invalid-buffer baseline unexpectedly succeeded");
        queue->ClearStoredMessages();
        auto *deviceVtable = *reinterpret_cast<void ***>(device.Get());
        auto *immediateVtable = *reinterpret_cast<void ***>(immediate.Get());
        Require(Interception::HookDevice(device.Get()) && Interception::HookContext(immediate.Get()),
            "Production device/immediate installation failed");
        Require(*reinterpret_cast<void ***>(device.Get()) == deviceVtable
            && *reinterpret_cast<void ***>(immediate.Get()) == immediateVtable, "Production installation replaced a vtable");
        Require(device->CreateBuffer(&invalid, nullptr, &rejected) == bufferFailure && Buffers == 0,
            "Failed CreateBuffer changed HRESULT or notified success");
        queue->ClearStoredMessages();
        Require(SUCCEEDED(device->CreateDeferredContext(0, &deferred)), "Hooked deferred factory failed");
        Require(Devices == 1 && Contexts == 2, "Production creation notifications were lost/duplicated");
        ComPtr<ID3D11DeviceContext> additional;
        Require(SUCCEEDED(device->CreateDeferredContext(0, &additional))
            && DeferredFactories == 2 && Contexts == 2, "Later deferred creation notification was lost");
        additional.Reset();
        ComPtr<ID3D11CommandList> rejectedCommands;
        Require(FAILED(immediate->FinishCommandList(FALSE, &rejectedCommands)) && !Counts[0].Finished,
            "Failed command-list completion emitted a success notification");
        D3D11_TEXTURE2D_DESC invalidTexture {};
        ComPtr<ID3D11Texture2D> rejectedTexture;
        ComPtr<ID3D11VertexShader> rejectedShader;
        Require(FAILED(device->CreateTexture2D(&invalidTexture, nullptr, &rejectedTexture))
            && FAILED(device->CreateVertexShader(nullptr, 0, nullptr, &rejectedShader))
            && !Textures && !VertexShaders, "Failed creation emitted a success notification");
        queue->ClearStoredMessages();

        const unsigned initial[8] { 1, 2, 3, 4, 5, 6, 7, 8 };
        const unsigned replacement[8] { 33, 44, 55, 66, 77, 88, 99, 111 };
        const D3D11_BOX box { 8, 0, 0, 16, 1, 1 };
        for (auto *context : { immediate.Get(), deferred.Get() })
        {
            const auto before = For(context);
            D3D11_BUFFER_DESC desc {};
            desc.ByteWidth = sizeof(initial);
            desc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
            const D3D11_SUBRESOURCE_DATA data { initial, 0, 0 };
            ComPtr<ID3D11Buffer> source, destination, dynamic;
            Require(SUCCEEDED(device->CreateBuffer(&desc, &data, &source))
                && SUCCEEDED(device->CreateBuffer(&desc, &data, &destination)), "Default buffers failed");
            const auto created = Buffers;
            Require(device->CreateBuffer(&desc, &data, nullptr) == S_FALSE && Buffers == created,
                "Validation-only buffer creation changed HRESULT or emitted a creation event");
            desc.Usage = D3D11_USAGE_DYNAMIC;
            desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
            Require(SUCCEEDED(device->CreateBuffer(&desc, nullptr, &dynamic)), "Dynamic buffer failed");
            D3D11_MAPPED_SUBRESOURCE mapped {};
            const auto maps = For(context).Maps;
            CheckDebugQueue(queue.Get());
            Require(context->Map(source.Get(), 0, D3D11_MAP_READ, 0, &mapped)
                == mapFailures[context == deferred.Get()]
                && For(context).Maps == maps, "Failed Map emitted a success notification");
            queue->ClearStoredMessages();
            Require(SUCCEEDED(context->Map(dynamic.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped)),
                "Dynamic Map failed");
            std::memcpy(mapped.pData, initial, sizeof(initial));
            context->Unmap(dynamic.Get(), 0);
            context->UpdateSubresource(source.Get(), 0, &box, replacement, 0, 0);
            context->CopyResource(destination.Get(), source.Get());
            context->CopySubresourceRegion(destination.Get(), 0, 16, 0, 0, source.Get(), 0, &box);

            ComPtr<ID3DBlob> vs, ps;
            constexpr char shader[] =
                "float4 VS(float2 xy:POSITION,uint id:SV_VertexID):SV_Position {"
                "return float4((id==1 ? 3:-1)+xy.x,(id==2 ? 3:-1)+xy.y,0,1);}"
                "float4 PS():SV_Target {return float4(1,0,0,1);}";
            Require(SUCCEEDED(D3DCompile(shader, sizeof(shader), nullptr, nullptr, nullptr, "VS", "vs_4_0",
                0, 0, &vs, nullptr)) && SUCCEEDED(D3DCompile(shader, sizeof(shader), nullptr, nullptr, nullptr,
                "PS", "ps_4_0", 0, 0, &ps, nullptr)), "Shader compilation failed");
            ComPtr<ID3D11VertexShader> vertex;
            ComPtr<ID3D11PixelShader> pixel;
            Require(SUCCEEDED(device->CreateVertexShader(vs->GetBufferPointer(), vs->GetBufferSize(), nullptr, &vertex))
                && SUCCEEDED(device->CreatePixelShader(ps->GetBufferPointer(), ps->GetBufferSize(), nullptr, &pixel)),
                "Hooked shader creation failed");
            Require(device->CreateVertexShader(vs->GetBufferPointer(), vs->GetBufferSize(), nullptr, nullptr) == S_FALSE
                && device->CreatePixelShader(ps->GetBufferPointer(), ps->GetBufferSize(), nullptr, nullptr) == S_FALSE,
                "Validation-only shader creation changed native results");
            const D3D11_INPUT_ELEMENT_DESC element { "POSITION", 0, DXGI_FORMAT_R32G32_FLOAT,
                1, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 };
            ComPtr<ID3D11InputLayout> layout;
            Require(SUCCEEDED(device->CreateInputLayout(&element, 1, vs->GetBufferPointer(),
                vs->GetBufferSize(), &layout)), "Input layout creation failed");
            context->IASetInputLayout(layout.Get());
            context->IASetInputLayout(nullptr);
            context->IASetInputLayout(layout.Get());
            auto *vertexBuffer = source.Get();
            const UINT stride = 8, offset = 4;
            context->IASetVertexBuffers(1, 0, nullptr, nullptr, nullptr);
            context->IASetVertexBuffers(1, 1, &vertexBuffer, &stride, &offset);
            D3D11_TEXTURE2D_DESC texture {};
            texture.Width = texture.Height = 16;
            texture.MipLevels = texture.ArraySize = texture.SampleDesc.Count = 1;
            texture.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
            texture.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
            ComPtr<ID3D11Texture2D> target;
            ComPtr<ID3D11RenderTargetView> view;
            ComPtr<ID3D11ShaderResourceView> sampled;
            Require(SUCCEEDED(device->CreateTexture2D(&texture, nullptr, &target))
                && SUCCEEDED(device->CreateRenderTargetView(target.Get(), nullptr, &view))
                && SUCCEEDED(device->CreateShaderResourceView(target.Get(), nullptr, &sampled)),
                "Hooked target/view creation failed");
            Require(device->CreateTexture2D(&texture, nullptr, nullptr) == S_FALSE
                && device->CreateRenderTargetView(target.Get(), nullptr, nullptr) == S_FALSE
                && device->CreateShaderResourceView(target.Get(), nullptr, nullptr) == S_FALSE,
                "Validation-only texture/view creation changed native results");
            D3D11_SAMPLER_DESC samplerDesc {};
            samplerDesc.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
            samplerDesc.AddressU = samplerDesc.AddressV = samplerDesc.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
            samplerDesc.MaxLOD = D3D11_FLOAT32_MAX;
            Require(device->CreateSamplerState(&samplerDesc, nullptr) == S_FALSE,
                "Validation-only sampler creation changed native result");
            ComPtr<ID3D11SamplerState> sampler;
            Require(SUCCEEDED(device->CreateSamplerState(&samplerDesc, &sampler)), "Hooked sampler creation failed");
            for (auto *state : { sampler.Get(), static_cast<ID3D11SamplerState *>(nullptr) }) {
                context->VSSetSamplers(2, 1, &state);
                context->PSSetSamplers(2, 1, &state);
            }
            context->VSSetSamplers(2, 0, nullptr);
            context->PSSetSamplers(2, 0, nullptr);
            for (auto *resourceView : { sampled.Get(), static_cast<ID3D11ShaderResourceView *>(nullptr) }) {
                context->VSSetShaderResources(2, 1, &resourceView);
                context->PSSetShaderResources(2, 1, &resourceView);
            }
            context->VSSetShaderResources(2, 0, nullptr);
            context->PSSetShaderResources(2, 0, nullptr);
            auto depthDesc = texture;
            depthDesc.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
            depthDesc.BindFlags = D3D11_BIND_DEPTH_STENCIL;
            ComPtr<ID3D11Texture2D> depth;
            ComPtr<ID3D11DepthStencilView> depthView;
            Require(SUCCEEDED(device->CreateTexture2D(&depthDesc, nullptr, &depth))
                && SUCCEEDED(device->CreateDepthStencilView(depth.Get(), nullptr, &depthView)),
                "Depth target creation failed");
            context->ClearDepthStencilView(depthView.Get(), D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 1, 0);
            auto *rtv = view.Get();
            context->OMSetRenderTargets(0, nullptr, nullptr);
            context->OMSetRenderTargets(1, &rtv, depthView.Get());
            const D3D11_VIEWPORT viewport { 1, 2, 12, 12, 0, 1 };
            context->RSSetViewports(0, nullptr);
            context->RSSetViewports(1, &viewport);
            const D3D11_RECT scissor { 3, 4, 11, 12 };
            context->RSSetScissorRects(0, nullptr);
            context->RSSetScissorRects(1, &scissor);
            context->VSSetShader(vertex.Get(), nullptr, 0);
            context->VSSetShader(nullptr, nullptr, 0);
            context->VSSetShader(vertex.Get(), nullptr, 0);
            context->PSSetShader(pixel.Get(), nullptr, 0);
            context->PSSetShader(nullptr, nullptr, 0);
            context->PSSetShader(pixel.Get(), nullptr, 0);
            context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_LINELIST);
            context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
            desc = {};
            desc.ByteWidth = 12;
            desc.BindFlags = D3D11_BIND_INDEX_BUFFER;
            const unsigned indices[3] { 0, 1, 2 };
            const D3D11_SUBRESOURCE_DATA indexData { indices, 0, 0 };
            ComPtr<ID3D11Buffer> index;
            Require(SUCCEEDED(device->CreateBuffer(&desc, &indexData, &index)), "Index buffer failed");
            context->IASetIndexBuffer(index.Get(), DXGI_FORMAT_R32_UINT, 0);
            const float clear[4] { 0, 0, 0, 1 };
            context->ClearRenderTargetView(view.Get(), clear);
            ComPtr<ID3D11Query> query;
            const D3D11_QUERY_DESC queryDesc { D3D11_QUERY_PIPELINE_STATISTICS, 0 };
            Require(SUCCEEDED(device->CreateQuery(&queryDesc, &query)), "Statistics query failed");
            context->Begin(query.Get());
            ComPtr<ID3D11Multithread> multithread;
            BOOL protectedBefore = FALSE;
            if (context == immediate.Get()) {
                Require(SUCCEEDED(context->QueryInterface(IID_PPV_ARGS(&multithread))), "Multithread interface unavailable");
                protectedBefore = multithread->GetMultithreadProtected();
            }
            for (unsigned i = 0; i < 8; ++i) {
                if (multithread) {
                    multithread->SetMultithreadProtected(i % 3 != 0);
                    if (i % 3 == 2) multithread->Enter();
                }
                context->Draw(3, 0);
                context->DrawIndexed(3, 0, 0);
                if (multithread && i % 3 == 2) multithread->Leave();
            }
            if (multithread) multithread->SetMultithreadProtected(protectedBefore);
            context->End(query.Get());
            if (context == deferred.Get()) {
                ComPtr<ID3D11CommandList> commands;
                Require(SUCCEEDED(context->FinishCommandList(FALSE, &commands)), "Hooked FinishCommandList failed");
                immediate->ExecuteCommandList(commands.Get(), TRUE);
            }
            immediate->Flush();
            D3D11_QUERY_DATA_PIPELINE_STATISTICS statistics {};
            HRESULT result;
            const auto deadline = GetTickCount64() + 5000;
            while ((result = immediate->GetData(query.Get(), &statistics, sizeof(statistics), 0)) == S_FALSE
                && GetTickCount64() < deadline) SwitchToThread();
            Require(result == S_OK && statistics.IAVertices == 48 && statistics.IAPrimitives == 16,
                "Production hooks lost/duplicated native or replacement draws");
            desc = {};
            desc.ByteWidth = sizeof(initial);
            desc.Usage = D3D11_USAGE_STAGING;
            desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
            ComPtr<ID3D11Buffer> readback;
            Require(SUCCEEDED(device->CreateBuffer(&desc, nullptr, &readback)), "Readback buffer failed");
            immediate->CopyResource(readback.Get(), destination.Get());
            Require(SUCCEEDED(immediate->Map(readback.Get(), 0, D3D11_MAP_READ, 0, &mapped)), "Readback Map failed");
            const auto &expected = golden[context == deferred.Get()];
            Require(std::memcmp(mapped.pData, expected.data(), sizeof(expected)) == 0,
                "Hooked boxed upload/copies differ from the same native context mode");
            immediate->Unmap(readback.Get(), 0);
            const auto &events = For(context);
            std::cout << "Production context=" << context->GetType() << ": maps=" << events.Maps
                << ", unmapping=" << events.Unmapping << ", unmapped=" << events.Unmapped
                << ", updates=" << events.Updates << ", regions=" << events.Regions
                << ", clears=" << events.Clears << ", draws=" << events.Draws
                << ", indexed=" << events.Indexed << '\n';
            Require(events.Updates == 1 && events.Regions == 1 && events.Clears == 1
                && events.Draws == 8 && events.Indexed == 8 && events.Drawn == 16 && events.Maps == events.Unmapped
                && events.Unmapping == events.Unmapped, "Production resource/draw callbacks were lost/duplicated");
            Require(events.VSResources == before.VSResources + 3 && events.PSResources == before.PSResources + 3
                && events.VSSamplers == before.VSSamplers + 3 && events.PSSamplers == before.PSSamplers + 3
                && events.Viewports == before.Viewports + 2 && events.Scissors == before.Scissors + 2
                && events.VertexShaders == before.VertexShaders + 3 && events.PixelShaders == before.PixelShaders + 3
                && events.Topologies == before.Topologies + 2 && events.Layouts == before.Layouts + 3
                && events.Indices == before.Indices + 1 && events.Vertices == before.Vertices + 2
                && events.Targets == before.Targets + 2 && events.DepthClears == before.DepthClears + 1,
                "Pipeline/depth notifications were lost/duplicated");
            context->ClearState();
            CheckDebugQueue(queue.Get());
        }
        Require(Buffers == 10 && Counts[0].Copies == 3 && Counts[1].Copies == 1
            && Counts[0].Maps == 3 && Counts[1].Maps == 1,
            "Successful buffer/map/full-copy notifications were lost/duplicated");
        FinishRestore = TRUE;
        ExecuteRestore = FALSE;
        ComPtr<ID3D11CommandList> commands;
        Require(SUCCEEDED(deferred->FinishCommandList(FinishRestore, &commands)), "Empty command-list completion failed");
        immediate->ExecuteCommandList(commands.Get(), ExecuteRestore);
        Require(Textures == 4 && VertexShaders == 2 && PixelShaders == 2 && ResourceViews == 2
            && TargetViews == 2 && Samplers == 2 && Counts[1].Finished == 2 && Counts[0].Executed == 2
            && !LastCommands, "Creation/command-list notifications were lost/duplicated");
        CheckDebugQueue(queue.Get());
        Require(device->GetDeviceRemovedReason() == S_OK, "Unified interception removed the device");
        std::cout << "Production D3D11 hooks: shared device/immediate/deferred installation, success-only notifications,\n"
            "all hooked factories/pipeline setters/command lists, valid pre-Unmap data,\n"
            "exact boxed uploads/copies and 16 native triangles per context passed.\n";
    }
}

int main()
{
    try {
        TestInterception();
        return 0;
    }
    catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
