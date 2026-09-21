#include "mgs1_hud_capture.h"
#include <d3d11sdklayers.h>

namespace
{
    using nlohmann::json;
    using Microsoft::WRL::ComPtr;

    void Require(bool condition, const char *message)
    {
        if (!condition) throw std::runtime_error(message);
    }

    struct MappedBuffer
    {
        ID3D11DeviceContext *Context = nullptr;
        ID3D11Resource *Resource = nullptr;
    };

    struct Submission
    {
        MGS1HUDMapping::Submission Binding;
        uint64_t Generation = 11;
        bool Active = true;
        bool Ready = true;
        MappedBuffer Upload;
        MGS1HUDMapping::Upload UploadRange { 0, 6, 0 };
        const char *UploadKind = "Map";
        uintptr_t CommandBuffer = 0x9000;
    };

    void TestCapture()
    {
        using Capture = MGS1HUDCapture;
        M2Config::iInternalHeight = 240;
        M2Config::bInternalWidescreenHUD = true;
        auto gpu = std::make_unique<M2_EmuGPU_MGS1>();
        unsigned polls = 0;
        bool down = false;
        const auto trigger = [&] { ++polls; return down; };
        Capture::GP0(*gpu, 0xE1000000, trigger);
        Require(!Capture::Recording() && !polls, "Disabled capture polled its trigger");
        M2Config::bHUDCapture = true;
        gpu->State = 1;
        Capture::GP0(*gpu, 0xE1000000, trigger);
        gpu->State = 0;
        gpu->FIFOWritePosition = 16;
        Capture::GP0(*gpu, 0xE1000000, trigger);
        gpu->FIFOWritePosition = 1;
        Capture::GP0(*gpu, 0xE1000000, trigger);
        Require(!polls && !Capture::Recording(), "Invalid/non-boundary GP0 word polled its trigger");
        gpu->FIFOWritePosition = 0;
        Capture::GP0(*gpu, 0xE1000000, trigger);
        Capture::Presentation();
        Submission inactive;
        Capture::Draw(nullptr, 6, 0, false, 0, inactive, 0, []() -> Capture::SceneState {
            throw std::runtime_error("Inactive capture sampled runtime scene state");
        });
        Require(polls == 1 && !Capture::Recording() && Capture::Snapshot()["words"].empty()
            && Capture::Snapshot()["mapping_events"].empty(), "Armed capture recorded before F11");

        std::array<M2_VertexGPU_MGS1, 6> vertices {};
        M2_BufferGPU_MGS1 buffer { vertices.data(), vertices.size(), static_cast<unsigned>(vertices.size()) };
        M2_SceneGPU_MGS1 scene {};
        scene.VertexBuffer = &buffer;
        scene.RenderOriginX = 320;
        scene.RenderWidth = 320;
        scene.RenderHeight = 256;
        scene.DisplayOriginX = 12;
        scene.DisplayOriginY = 24;
        scene.DisplayWidth = 320;
        scene.DisplayHeight = 240;
        scene.DrawTopLeft = 0x10002;
        scene.DrawBottomRight = 0x30004;
        scene.DrawOffset = 0x50006;
        gpu->Scene = &scene;
        gpu->ScreenAreaVRAM = 0x70008;
        gpu->ScreenRangeW = 0x9000A;
        gpu->ScreenRangeH = 0xB000C;
        gpu->Status = 0xD000E;
        M2_EmuR3000 cpu {};
        cpu.PC0 = 0x80012340;
        cpu.Reg[31] = 0x80056780;
        cpu.Accelerator = 7;
        M2_EmuPSX emulator {};
        emulator.DevR3000 = &cpu;
        PSX::Emulator = &emulator;
        const std::array ranges { MGS1HUDCommon::Range { 0, 3, 269 } };
        const std::array clips { MGS1HUDRadar::Clip { 5, 16, 52 } };
        constexpr unsigned runtimeGroup = 0x80000001;
        Require(!Capture::Group(runtimeGroup, "radar", &scene, ranges, 320, 0.75, clips),
            "Armed group capture affected runtime registration");
        down = true;
        Capture::GP0(*gpu, 0xE1000000, trigger);
        Require(polls == 2 && Capture::Recording(), "F11 did not begin at a packet boundary");
        gpu->FIFOWritePosition = 1;
        gpu->FIFO[0] = 0xE1000000;
        Capture::GP0(*gpu, 0x12345678, trigger);
        Require(polls == 2, "Recording polled F11 again");
        const auto geometry = PSX::GetScreenGeometry();
        json expectedWords = json::array();
        for (unsigned i = 0; i < 2; ++i) {
            expectedWords.push_back({
                { "sequence", i + 1 }, { "gpu", reinterpret_cast<uintptr_t>(gpu.get()) },
                { "word", i ? 0x12345678u : 0xE1000000u }, { "fifo_position", i },
                { "fifo_prefix", i ? json::array({ 0xE1000000u }) : json::array() },
                { "draw_top_left", scene.DrawTopLeft }, { "draw_bottom_right", scene.DrawBottomRight },
                { "draw_offset", scene.DrawOffset }, { "screen_area", gpu->ScreenAreaVRAM },
                { "screen_range_w", gpu->ScreenRangeW }, { "screen_range_h", gpu->ScreenRangeH },
                { "status", gpu->Status }, { "pc", cpu.PC0 }, { "return_address", cpu.Reg[31] },
                { "accelerator", cpu.Accelerator }, { "screen_size", { geometry.Width, geometry.Height } },
                { "screen_scale_x", geometry.ScaleX }, { "screen_scale_y", geometry.ScaleY },
                { "screen_mode", geometry.Mode }, { "render_origin", { 320, 0 } }, { "render_size", { 320, 256 } },
                { "display_origin", { 12, 24 } }, { "display_size", { 320, 240 } }
            });
        }
        PSX::Emulator = nullptr;

        uint64_t sequence = 2;
        const auto expect = [&](json &records, json record) {
            record["sequence"] = ++sequence;
            record["gp0_words_seen"] = 2;
            records.push_back(std::move(record));
        };
        json groups = json::array(), events = json::array(), uploads = json::array(), draws = json::array();
        Require(Capture::Group(runtimeGroup, "radar", &scene, ranges, 320, 0.75, clips), "Group was not captured");
        expect(groups, { { "kind", "radar" }, { "scene", reinterpret_cast<uintptr_t>(&scene) },
            { "native_buffer", reinterpret_cast<uintptr_t>(&buffer) },
            { "native_data", reinterpret_cast<uintptr_t>(vertices.data()) }, { "native_length", 6 },
            { "render_origin", { 320, 0 } }, { "anchor", 320 }, { "scale", 0.75 },
            { "ranges", { { 0, 3, 269 } } }, { "clips", { { 5, 16, 52 } } }, { "mapping_group", 0 } });
        MGS1HUDMapping::CommandSnapshot commands;
        commands.Storage = 0x9000;
        commands.Data = 0x9100;
        commands.WordCount = 8;
        Capture::Submission("queued", 11, commands);
        expect(events, { { "event", "submission" }, { "status", "queued" }, { "generation", 11 },
            { "command_buffer", 0x9000 }, { "command_data", 0x9100 }, { "word_count", 8 } });
        Capture::Execution("matched", 0xA000, 0x9000, 11, 4, commands, commands, true);
        expect(events, { { "event", "execution" }, { "status", "matched" }, { "execution_context", 0xA000 },
            { "command_buffer", 0x9000 }, { "generation", 11 }, { "start", 4 },
            { "expected_command_data", 0x9100 }, { "expected_word_count", 8 },
            { "actual_command_data", 0x9100 }, { "actual_word_count", 8 }, { "binding_active", true } });
        MGS1HUDPSX::Renderer quality;
        Capture::DensityBegin(11, quality);
        expect(events, { { "event", "sd_density" }, { "status", "native_begin" }, { "generation", 11 },
            { "density", MGS1HUDPSX::Scale }, { "native_source", 0 },
            { "size", { 320 * MGS1HUDPSX::Scale, quality.NativeHeight() * MGS1HUDPSX::Scale } } });
        for (const auto &[result, group, status] : {
            std::tuple { S_OK, true, "native_replay" }, std::tuple { S_OK, false, "native_world_replay" },
            std::tuple { S_FALSE, true, "fallback" } })
        {
            Capture::DensityReplay(result, group, 11, 3, 6);
            expect(events, { { "event", "sd_density" }, { "status", status }, { "generation", 11 },
                { "start_vertex", 3 }, { "vertex_count", 6 } });
        }
        Capture::Presentation();
        expect(events, { { "event", "sd_density" }, { "status", "presentation" } });
        Capture::Presentation(true);
        expect(events, { { "event", "sd_density" }, { "status", "indexed_presentation" } });
        Capture::UnverifiedResolve();
        expect(events, { { "event", "sd_density" }, { "status", "unverified_resolve_quad" } });
        ComPtr<ID3D11Device> device;
        ComPtr<ID3D11DeviceContext> immediate, deferred;
        Require(SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, D3D11_CREATE_DEVICE_DEBUG,
            nullptr, 0, D3D11_SDK_VERSION, &device, nullptr, &immediate)), "Capture debug WARP creation failed");
        Require(SUCCEEDED(device->CreateDeferredContext(0, &deferred)), "Capture deferred creation failed");
        D3D11_BUFFER_DESC desc {};
        desc.ByteWidth = sizeof(vertices);
        desc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
        ComPtr<ID3D11Buffer> vertex;
        Require(SUCCEEDED(device->CreateBuffer(&desc, nullptr, &vertex)), "Capture vertex buffer failed");
        const auto resourceID = reinterpret_cast<uintptr_t>(vertex.Get());
        MGS1HUDPSX::Quad quad {};
        quad[0] = { 1, 2, 3, 4 };
        quad[3] = { 5, 6, 7, 8 };
        for (const auto &[result, status] : { std::pair { S_OK, "resolve" }, std::pair { S_FALSE, "unsupported_resolve" } }) {
            Capture::Resolve(result, quality, vertex.Get(), quad);
            expect(events, { { "event", "sd_density" }, { "status", status }, { "reason", quality.LastError() },
                { "native_source", 0 }, { "intermediate", resourceID }, { "quad", { { 1, 2, 3, 4 }, { 5, 6, 7, 8 } } } });
        }
        Capture::PresentationCopy(vertex.Get(), vertex.Get());
        expect(events, { { "event", "sd_density" }, { "status", "presentation_copy" },
            { "source", resourceID }, { "destination", resourceID } });

        Submission mapping;
        const std::array tags { MGS1HUDMapping::Tag { 0, 3, runtimeGroup }, MGS1HUDMapping::Tag { 3, 3, runtimeGroup + 1 } };
        Require(mapping.Binding.Begin(11, reinterpret_cast<uintptr_t>(vertices.data()), 6, tags), "Capture mapping failed");
        const std::optional<MGS1HUDMapping::Upload> range { MGS1HUDMapping::Upload { 1, 3, 20 } };
        for (const auto &matched : { range, std::optional<MGS1HUDMapping::Upload> {} }) {
            Capture::StagingCopy(11, 0x9000, 0x1000, 0x2000, 60, matched);
            expect(uploads, { { "generation", 11 }, { "upload_kind", "staging_copy" }, { "command_buffer", 0x9000 },
                { "staging_source", 0x1000 }, { "staging_destination", 0x2000 }, { "bytes", 60 },
                { "mapping_status", matched ? "matched" : "unmatched_staging_source" },
                { "native_start", matched ? json(1) : json(nullptr) }, { "native_count", matched ? json(3) : json(nullptr) } });
        }
        for (auto *context : { immediate.Get(), deferred.Get() }) {
            const auto contextID = reinterpret_cast<uintptr_t>(context);
            mapping.Upload = { context, vertex.Get() };
            const std::array<const MappedBuffer *, 2> matches { &mapping.Upload, nullptr };
            for (const auto *match : matches) {
                Capture::NativeCopy(11, 0x9000, 0x1000, 0x2000, 60, match, 1);
                expect(uploads, { { "generation", 11 }, { "upload_kind", "native_copy" }, { "native_source", 0x1000 },
                    { "staging_destination", 0x2000 }, { "bytes", 60 },
                    { "resource", match ? json(resourceID) : json(nullptr) },
                    { "context", match ? json(contextID) : json(nullptr) }, { "command_buffer", 0x9000 },
                    { "mapped_resource_verified", match != nullptr }, { "native_start", 1 } });
            }
            for (unsigned mode = 0; mode < 5; ++mode) {
                mapping.Active = mode != 4;
                const bool valid = mode != 2;
                const bool matched = mode == 0;
                const auto upload = matched ? range : std::optional<MGS1HUDMapping::Upload> {};
                const unsigned left = mode == 3 ? 100 : 20, right = 80;
                Capture::Updated(mapping, context, vertex.Get(), vertices.data(), desc.ByteWidth, left, right, valid, upload);
                expect(uploads, { { "generation", 11 }, { "upload_kind", "UpdateSubresource" },
                    { "mapping_status", !mapping.Active ? "no_submission" : !valid ? "invalid_source_box"
                        : !matched ? "unmatched_staging_source" : "matched" },
                    { "binding_active", mapping.Active }, { "staging_source", reinterpret_cast<uintptr_t>(vertices.data()) },
                    { "buffer_bytes", desc.ByteWidth }, { "buffer_interval", { left, right } },
                    { "bytes", right >= left ? json(right - left) : json(nullptr) },
                    { "resource", resourceID }, { "context", contextID }, { "command_buffer", 0x9000 },
                    { "gpu_resource_verified", matched }, { "native_start", matched ? json(1) : json(nullptr) },
                    { "native_count", matched ? json(3) : json(nullptr) }, { "buffer_byte_offset", left } });
            }
            auto *bound = vertex.Get();
            const UINT stride = 20, offset = 0;
            context->IASetVertexBuffers(0, 1, &bound, &stride, &offset);
            const auto before = MGS1HUDDraw::Snapshot(context, 6, 0);
            for (unsigned mode = 0; mode < 4; ++mode) {
                mapping.Active = mode != 3;
                mapping.Ready = mode != 2;
                mapping.UploadKind = mode == 0 ? "Map" : "UpdateSubresource";
                const bool indexed = mode == 1;
                auto expected = MGS1HUDDraw::Snapshot(context, 6, 0, indexed, -2);
                expected["binding_active"] = mapping.Active;
                expected["upload_ready"] = mapping.Ready;
                expected["execution_context"] = 0xA000;
                expected["sd_density_active"] = true;
                expected["sd_density_resolved"] = false;
                expected["sd_density_sampled_source"] = resourceID;
                if (mapping.Active) expected["mapping_generation"] = 11;
                if (mode == 0) {
                    expected["submission_generation"] = 11;
                    expected["upload_kind"] = "Map";
                    expected["native_spans"] = {
                        { { "start", 0 }, { "count", 3 }, { "group", 0 } },
                        { { "start", 3 }, { "count", 3 }, { "group", nullptr } }
                    };
                }
                Capture::Draw(context, 6, 0, indexed, -2, mapping, 0xA000, [&] {
                    return Capture::SceneState { true, false, vertex.Get() };
                });
                expect(draws, std::move(expected));
            }
            Require(before == MGS1HUDDraw::Snapshot(context, 6, 0), "Capture changed native pipeline state");
        }
        json expected {
            { "schema", 9 }, { "game", "MGS1" }, { "state_timing", "before GP0 word" },
            { "guest_context", "sampled; may be stale during DMA or accelerated execution" },
            { "words", expectedWords }, { "draws", draws }, { "groups", groups }, { "uploads", uploads },
            { "mapping_events", events }, { "dropped_draws", 0 }, { "dropped_groups", 0 },
            { "dropped_uploads", 0 }, { "dropped_mapping_events", 0 },
            { "draw_mapping",
                "native_spans require a submission-scoped native copy and verified Map/Unmap or staging UpdateSubresource into the bound vertex buffer; untagged draws remain unproven" },
            { "internal_height", 240 }, { "sd_quality", true }
        };
        Require(Capture::Snapshot() == expected, "Extracted capture changed schema-9 fields, nulls, IDs or sequence ordering");
        for (unsigned i = 1; i < 8192; ++i)
            Require(Capture::Group(0x90000000 + i, "radar", &scene, ranges, 320, 0.75, clips), "Group limit shrank");
        Require(!Capture::Group(0xFFFFFFFF, "radar", &scene, ranges, 320, 0.75, clips), "Group limit grew");
        for (size_t i = uploads.size(); i < 8193; ++i)
            Capture::StagingCopy(11, 0x9000, 0x1000, 0x2000, 60, range);
        for (size_t i = events.size(); i < 8193; ++i)
            Capture::Presentation();
        const auto full = Capture::Snapshot();
        Require(full["groups"].size() == 8192 && full["dropped_groups"] == 1
            && full["uploads"].size() == 8192 && full["dropped_uploads"] == 1
            && full["mapping_events"].size() == 8192 && full["dropped_mapping_events"] == 1
            && full["words"] == expectedWords && Capture::Recording()
            && mapping.Binding.Split(11, 0, 6).has_value(), "Capture limits affected words or runtime mapping");
        ComPtr<ID3D11InfoQueue> queue;
        Require(SUCCEEDED(device.As(&queue)), "Capture debug queue unavailable");
        for (UINT64 i = 0; i < queue->GetNumStoredMessages(); ++i) {
            SIZE_T bytes = 0;
            Require(SUCCEEDED(queue->GetMessage(i, nullptr, &bytes)), "Capture debug message sizing failed");
            std::vector<std::max_align_t> storage((bytes + sizeof(std::max_align_t) - 1) / sizeof(std::max_align_t));
            auto *message = reinterpret_cast<D3D11_MESSAGE *>(storage.data());
            Require(SUCCEEDED(queue->GetMessage(i, message, &bytes)), "Capture debug message read failed");
            Require(message->Severity > D3D11_MESSAGE_SEVERITY_ERROR, "Capture produced a D3D11 error");
        }
        std::cout << "HUD capture: F11 gating, exact schema-9 records/sequences/IDs/nulls, 8192-event limits,\n"
            "immediate/deferred state preservation and runtime mapping independence passed.\n";
    }
}

int main()
{
    try {
        TestCapture();
        return 0;
    }
    catch (const std::exception &error) {
        PSX::Emulator = nullptr;
        std::cerr << error.what() << '\n';
        return 1;
    }
}
