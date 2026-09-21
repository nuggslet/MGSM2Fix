#pragma once

#include "m2fix.h"
#include "mgs1_hud_common.h"
#include "mgs1_hud_radar.h"
#include "mgs1_hud_draw.h"
#include "mgs1_hud_mapping.h"
#include "mgs1_hud_psx.h"
#include <array>
#include <fstream>
#include <mutex>
#include <unordered_map>

#ifdef _WIN64
// Owns diagnostic history only; submission identities and replay state belong to the runtime.
class MGS1HUDCapture
{
    struct WordRecord
    {
        uintptr_t GPU = 0;
        unsigned int Word = 0;
        unsigned int Position = 0;
        std::array<unsigned int, 16> FIFO {};
        unsigned int DrawTopLeft = 0;
        unsigned int DrawBottomRight = 0;
        unsigned int DrawOffset = 0;
        unsigned int ScreenArea = 0;
        unsigned int ScreenRangeW = 0;
        unsigned int ScreenRangeH = 0;
        unsigned int Status = 0;
        unsigned int PC = 0;
        unsigned int ReturnAddress = 0;
        unsigned int Accelerator = 0;
        int RenderOriginX = 0;
        int RenderOriginY = 0;
        int RenderWidth = 0;
        int RenderHeight = 0;
        int DisplayOriginX = 0;
        int DisplayOriginY = 0;
        int DisplayWidth = 0;
        int DisplayHeight = 0;
        unsigned int ScreenWidth = 0;
        unsigned int ScreenHeight = 0;
        unsigned int ScreenScaleX = 0;
        unsigned int ScreenScaleY = 0;
        unsigned int ScreenMode = 0;
        uint64_t Sequence = 0;
    };

    static constexpr size_t CaptureMultiplier = 32;
    static constexpr size_t CaptureEventLimit = 256 * CaptureMultiplier;
    static constexpr size_t CaptureDrawLimit = 2048 * CaptureMultiplier;
    static inline std::array<WordRecord, 32768 * CaptureMultiplier> Records {};
    static inline std::mutex CaptureMutex;
    static inline size_t Count = 0;
    static inline bool Capturing = false;
    static inline bool Completed = false;
    static inline bool TriggerDown = false;
    static inline uint64_t CaptureSequence = 0;
    static inline std::vector<nlohmann::json> DrawRecords;
    static inline std::vector<nlohmann::json> GroupRecords;
    static inline unsigned DroppedDraws = 0;
    static inline unsigned DroppedGroups = 0;
    static inline std::vector<nlohmann::json> UploadRecords;
    static inline unsigned DroppedUploads = 0;
    static inline std::vector<nlohmann::json> MappingRecords;
    static inline unsigned DroppedMappings = 0;
    static inline std::unordered_map<unsigned, unsigned> CapturedGroupIDs;

    static void Append(std::vector<nlohmann::json> & records, unsigned & dropped, size_t limit, nlohmann::json record)
    {
        if (!Capturing || Completed) {
            return;
        }
        if (records.size() == limit) {
            ++dropped;
            return;
        }
        record["sequence"] = ++CaptureSequence;
        record["gp0_words_seen"] = Count;
        records.push_back(std::move(record));
    }

    static void Mapping(nlohmann::json record)
    {
        std::lock_guard lock(CaptureMutex);
        Append(MappingRecords, DroppedMappings, CaptureEventLimit, std::move(record));
    }

    static void Upload(nlohmann::json record)
    {
        std::lock_guard lock(CaptureMutex);
        Append(UploadRecords, DroppedUploads, CaptureEventLimit, std::move(record));
    }

    // Called with CaptureMutex held, including when the final GP0 word completes capture.
    static nlohmann::json Document()
    {
        nlohmann::json words = nlohmann::json::array();
        for (size_t index = 0; index < Count; ++index) {
            const auto & record = Records[index];
            words.push_back({ { "sequence", record.Sequence }, { "gpu", record.GPU }, { "word", record.Word },
                { "fifo_position", record.Position },
                { "fifo_prefix",
                    std::vector<unsigned int>(record.FIFO.begin(), record.FIFO.begin() + record.Position) },
                { "draw_top_left", record.DrawTopLeft }, { "draw_bottom_right", record.DrawBottomRight },
                { "draw_offset", record.DrawOffset }, { "screen_area", record.ScreenArea },
                { "screen_range_w", record.ScreenRangeW }, { "screen_range_h", record.ScreenRangeH },
                { "status", record.Status }, { "pc", record.PC }, { "return_address", record.ReturnAddress },
                { "accelerator", record.Accelerator }, { "screen_size", { record.ScreenWidth, record.ScreenHeight } },
                { "screen_scale_x", record.ScreenScaleX }, { "screen_scale_y", record.ScreenScaleY },
                { "screen_mode", record.ScreenMode } });
            words.back()["render_origin"] = { record.RenderOriginX, record.RenderOriginY };
            words.back()["render_size"] = { record.RenderWidth, record.RenderHeight };
            words.back()["display_origin"] = { record.DisplayOriginX, record.DisplayOriginY };
            words.back()["display_size"] = { record.DisplayWidth, record.DisplayHeight };
        }
        return { { "schema", 9 }, { "game", "MGS1" }, { "state_timing", "before GP0 word" },
            { "guest_context", "sampled; may be stale during DMA or accelerated execution" },
            { "words", std::move(words) }, { "draws", DrawRecords }, { "groups", GroupRecords },
            { "dropped_draws", DroppedDraws }, { "dropped_groups", DroppedGroups }, { "uploads", UploadRecords },
            { "dropped_uploads", DroppedUploads }, { "mapping_events", MappingRecords },
            { "dropped_mapping_events", DroppedMappings },
            { "draw_mapping",
                "native_spans require a submission-scoped native copy and verified Map/Unmap or staging UpdateSubresource into the bound vertex buffer; untagged draws remain unproven" },
            { "internal_height", M2Config::iInternalHeight }, { "sd_quality", M2Config::bInternalWidescreenHUD } };
    }

    static void Save()
    {
        try {
            auto document = Document();
            const auto path =
                std::filesystem::path(M2Hook::GetInstance().ModulePath()).parent_path() / "MGSM2Fix-hud.json";
            std::ofstream output(path);
            output.exceptions(std::ios::failbit | std::ios::badbit);
            output << document.dump(2);
            output.close();
            spdlog::info("[MGS 1] [HUD] Capture saved to {}.", path.string());
            spdlog::debug("[MGS 1] [HUD] Capture holds {} GP0 words, {} draw states and {} HUD groups.", Count,
                DrawRecords.size(), GroupRecords.size());
        }
        catch (const std::exception & error) {
            spdlog::error("[MGS 1] [HUD] Capture save failed: {}.", error.what());
        }
    }

public:
    static bool Recording()
    {
        std::lock_guard lock(CaptureMutex);
        return Capturing && !Completed;
    }

    static nlohmann::json Snapshot()
    {
        std::lock_guard lock(CaptureMutex);
        return Document();
    }

    template<class Trigger>
    static void GP0(const M2_EmuGPU_MGS1 & gpu, unsigned word, Trigger trigger)
    {
        if (!M2Config::bHUDCapture) {
            return;
        }
        std::lock_guard lock(CaptureMutex);
        if (Completed) {
            return;
        }
        const unsigned position = gpu.FIFOWritePosition;
        if (gpu.State != 0 || position >= 16) {
            return;
        }
        if (!Capturing && position == 0) {
            const bool down = trigger();
            if (down && !TriggerDown) {
                Capturing = true;
            }
            TriggerDown = down;
        }
        if (!Capturing) {
            return;
        }
        auto & record = Records[Count++];
        record.Sequence = ++CaptureSequence;
        record.GPU = reinterpret_cast<uintptr_t>(&gpu);
        record.Word = word;
        record.Position = position;
        std::copy_n(gpu.FIFO, position, record.FIFO.begin());
        record.ScreenArea = gpu.ScreenAreaVRAM;
        record.ScreenRangeW = gpu.ScreenRangeW;
        record.ScreenRangeH = gpu.ScreenRangeH;
        record.Status = gpu.Status;
        const auto geometry = PSX::GetScreenGeometry();
        record.ScreenWidth = geometry.Width;
        record.ScreenHeight = geometry.Height;
        record.ScreenScaleX = geometry.ScaleX;
        record.ScreenScaleY = geometry.ScaleY;
        record.ScreenMode = geometry.Mode;
        if (gpu.Scene) {
            record.DrawTopLeft = gpu.Scene->DrawTopLeft;
            record.DrawBottomRight = gpu.Scene->DrawBottomRight;
            record.DrawOffset = gpu.Scene->DrawOffset;
            record.RenderOriginX = gpu.Scene->RenderOriginX;
            record.RenderOriginY = gpu.Scene->RenderOriginY;
            record.RenderWidth = gpu.Scene->RenderWidth;
            record.RenderHeight = gpu.Scene->RenderHeight;
            record.DisplayOriginX = gpu.Scene->DisplayOriginX;
            record.DisplayOriginY = gpu.Scene->DisplayOriginY;
            record.DisplayWidth = gpu.Scene->DisplayWidth;
            record.DisplayHeight = gpu.Scene->DisplayHeight;
        }
        if (PSX::Emulator && PSX::Emulator->DevR3000) {
            const auto *cpu = PSX::Emulator->DevR3000;
            record.PC = cpu->PC0;
            record.ReturnAddress = cpu->Reg[31];
            record.Accelerator = cpu->Accelerator;
        }
        if (Count == Records.size()) {
            Completed = true;
            Capturing = false;
            Save();
        }
    }

    static void GP0(const M2_EmuGPU_MGS1 & gpu, unsigned word)
    {
        GP0(gpu, word, [] { return (GetAsyncKeyState(VK_F11) & 0x8000) != 0; });
    }

    static bool Group(unsigned runtimeGroup, const char *kind, M2_SceneGPU_MGS1 *scene,
        std::span<const MGS1HUDCommon::Range> ranges, int anchor, double scale,
        std::span<const MGS1HUDRadar::Clip> clips)
    {
        if (!M2Config::bHUDCapture) {
            return false;
        }
        std::lock_guard lock(CaptureMutex);
        if (!Capturing || Completed) {
            return false;
        }
        if (GroupRecords.size() == CaptureEventLimit) {
            ++DroppedGroups;
            return false;
        }
        const unsigned group = static_cast<unsigned>(GroupRecords.size());
        nlohmann::json record { { "kind", kind }, { "scene", reinterpret_cast<uintptr_t>(scene) },
            { "native_buffer", reinterpret_cast<uintptr_t>(scene->VertexBuffer) },
            { "native_data", reinterpret_cast<uintptr_t>(scene->VertexBuffer->Data) },
            { "native_length", scene->VertexBuffer->Length },
            { "render_origin", { scene->RenderOriginX, scene->RenderOriginY } }, { "anchor", anchor },
            { "scale", scale }, { "ranges", nlohmann::json::array() }, { "clips", nlohmann::json::array() },
            { "mapping_group", group } };
        for (const auto & range : ranges) {
            record["ranges"].push_back({ range.Start, range.Count, range.Offset });
        }
        for (const auto & clip : clips) {
            record["clips"].push_back({ clip.Start, clip.Left, clip.Width });
        }
        Append(GroupRecords, DroppedGroups, CaptureEventLimit, std::move(record));
        CapturedGroupIDs.emplace(runtimeGroup, group);
        return true;
    }

    struct SceneState
    {
        bool Active;
        bool Resolved;
        ID3D11Resource *Source;
    };

    template<class Submission, class Sample>
    static void Draw(ID3D11DeviceContext *context, unsigned count, unsigned start, bool indexed, int base,
        const Submission & mapping, uintptr_t executing, Sample sample)
    {
        std::lock_guard lock(CaptureMutex);
        if (!Capturing || Completed) {
            return;
        }
        if (DrawRecords.size() == CaptureDrawLimit) {
            ++DroppedDraws;
            return;
        }
        auto record = MGS1HUDDraw::Snapshot(context, count, start, indexed, base);
        record["binding_active"] = mapping.Active;
        record["upload_ready"] = mapping.Ready;
        record["execution_context"] = executing;
        const auto scene = sample();
        record["sd_density_active"] = scene.Active;
        record["sd_density_resolved"] = scene.Resolved;
        record["sd_density_sampled_source"] =
            scene.Source ? nlohmann::json(reinterpret_cast<uintptr_t>(scene.Source)) : nlohmann::json(nullptr);
        if (mapping.Active) {
            record["mapping_generation"] = mapping.Generation;
        }
        if (!indexed && mapping.Active && mapping.Ready && mapping.Upload.Context == context
            && record.contains("vertex_slot_0") && !record["vertex_slot_0"].is_null()) {
            const auto & vertex = record["vertex_slot_0"];
            if (vertex["resource"].get<uintptr_t>() == reinterpret_cast<uintptr_t>(mapping.Upload.Resource)) {
                const auto spans = mapping.Binding.SplitUpload(mapping.Generation, mapping.UploadRange,
                    vertex["stride"].get<unsigned>(), vertex["offset"].get<unsigned>(), start, count);
                if (spans) {
                    record["submission_generation"] = mapping.Generation;
                    record["upload_kind"] = mapping.UploadKind;
                    record["native_spans"] = nlohmann::json::array();
                    for (const auto & span : *spans) {
                        const auto group = span.Group ? CapturedGroupIDs.find(*span.Group) : CapturedGroupIDs.end();
                        record["native_spans"].push_back({ { "start", span.Start }, { "count", span.Count },
                            { "group",
                                group != CapturedGroupIDs.end() ? nlohmann::json(group->second)
                                                                : nlohmann::json(nullptr) } });
                    }
                }
            }
        }
        Append(DrawRecords, DroppedDraws, CaptureDrawLimit, std::move(record));
    }

    static void Submission(const char *status, uint64_t generation, const MGS1HUDMapping::CommandSnapshot & snapshot)
    {
        Mapping({ { "event", "submission" }, { "status", status }, { "generation", generation },
            { "command_buffer", snapshot.Storage }, { "command_data", snapshot.Data },
            { "word_count", snapshot.WordCount } });
    }

    static void Execution(const char *status, uintptr_t owner, uintptr_t commandBuffer, uint64_t generation,
        unsigned start, const MGS1HUDMapping::CommandSnapshot & expected,
        const MGS1HUDMapping::CommandSnapshot & actual, bool active)
    {
        Mapping({ { "event", "execution" }, { "status", status }, { "execution_context", owner },
            { "command_buffer", commandBuffer }, { "generation", generation }, { "start", start },
            { "expected_command_data", expected.Data }, { "expected_word_count", expected.WordCount },
            { "actual_command_data", actual.Data }, { "actual_word_count", actual.WordCount },
            { "binding_active", active } });
    }

    template<class Submission>
    static void Updated(const Submission & mapping, ID3D11DeviceContext *context, ID3D11Resource *resource,
        const void *source, unsigned bytes, unsigned left, unsigned right, bool validSource,
        const std::optional<MGS1HUDMapping::Upload> & upload)
    {
        if (!Recording()) {
            return;
        }
        Upload({ { "generation", mapping.Generation }, { "upload_kind", "UpdateSubresource" },
            { "mapping_status",
                !mapping.Active    ? "no_submission"
                    : !validSource ? "invalid_source_box"
                    : !upload      ? "unmatched_staging_source"
                                   : "matched" },
            { "binding_active", mapping.Active }, { "staging_source", reinterpret_cast<uintptr_t>(source) },
            { "buffer_bytes", bytes }, { "buffer_interval", { left, right } },
            { "bytes", right >= left ? nlohmann::json(right - left) : nlohmann::json(nullptr) },
            { "resource", reinterpret_cast<uintptr_t>(resource) }, { "context", reinterpret_cast<uintptr_t>(context) },
            { "command_buffer", mapping.CommandBuffer }, { "gpu_resource_verified", upload.has_value() },
            { "native_start", upload ? nlohmann::json(upload->Start) : nlohmann::json(nullptr) },
            { "native_count", upload ? nlohmann::json(upload->Count) : nlohmann::json(nullptr) },
            { "buffer_byte_offset", left } });
    }

    static void StagingCopy(uint64_t generation, uintptr_t commands, uintptr_t source, uintptr_t destination,
        uintptr_t bytes, const std::optional<MGS1HUDMapping::Upload> & range)
    {
        if (!Recording()) {
            return;
        }
        Upload({ { "generation", generation }, { "upload_kind", "staging_copy" }, { "command_buffer", commands },
            { "staging_source", source }, { "staging_destination", destination }, { "bytes", bytes },
            { "mapping_status", range ? "matched" : "unmatched_staging_source" },
            { "native_start", range ? nlohmann::json(range->Start) : nlohmann::json(nullptr) },
            { "native_count", range ? nlohmann::json(range->Count) : nlohmann::json(nullptr) } });
    }

    template<class Buffer>
    static void NativeCopy(uint64_t generation, uintptr_t commands, uintptr_t source, uintptr_t destination,
        uintptr_t bytes, const Buffer *match, unsigned start)
    {
        if (!Recording()) {
            return;
        }
        Upload({ { "generation", generation }, { "upload_kind", "native_copy" }, { "native_source", source },
            { "staging_destination", destination }, { "bytes", bytes },
            { "resource",
                match ? nlohmann::json(reinterpret_cast<uintptr_t>(match->Resource)) : nlohmann::json(nullptr) },
            { "context",
                match ? nlohmann::json(reinterpret_cast<uintptr_t>(match->Context)) : nlohmann::json(nullptr) },
            { "command_buffer", commands }, { "mapped_resource_verified", match != nullptr },
            { "native_start", start } });
    }

    static void DensityBegin(uint64_t generation, const MGS1HUDPSX::Renderer & quality)
    {
        Mapping({ { "event", "sd_density" }, { "status", "native_begin" }, { "generation", generation },
            { "density", MGS1HUDPSX::Scale }, { "native_source", reinterpret_cast<uintptr_t>(quality.Source()) },
            { "size", { 320 * MGS1HUDPSX::Scale, quality.NativeHeight() * MGS1HUDPSX::Scale } } });
    }

    static void DensityReplay(HRESULT result, bool group, uint64_t generation, unsigned first, unsigned count)
    {
        Mapping({ { "event", "sd_density" },
            { "status",
                result != S_OK ? "fallback"
                    : group    ? "native_replay"
                               : "native_world_replay" },
            { "generation", generation }, { "start_vertex", first }, { "vertex_count", count } });
    }

    static void Presentation(bool indexed = false)
    {
        Mapping({ { "event", "sd_density" }, { "status", indexed ? "indexed_presentation" : "presentation" } });
    }

    static void UnverifiedResolve() { Mapping({ { "event", "sd_density" }, { "status", "unverified_resolve_quad" } }); }

    static void Resolve(HRESULT result, const MGS1HUDPSX::Renderer & quality, ID3D11Resource *destination,
        const MGS1HUDPSX::Quad & quad)
    {
        Mapping({ { "event", "sd_density" }, { "status", result == S_OK ? "resolve" : "unsupported_resolve" },
            { "reason", quality.LastError() }, { "native_source", reinterpret_cast<uintptr_t>(quality.Source()) },
            { "intermediate", reinterpret_cast<uintptr_t>(destination) },
            { "quad",
                { { quad[0].X, quad[0].Y, quad[0].U, quad[0].V }, { quad[3].X, quad[3].Y, quad[3].U, quad[3].V } } } });
    }

    static void PresentationCopy(ID3D11Resource *source, ID3D11Resource *destination)
    {
        Mapping({ { "event", "sd_density" }, { "status", "presentation_copy" },
            { "source", reinterpret_cast<uintptr_t>(source) },
            { "destination", reinterpret_cast<uintptr_t>(destination) } });
    }
};
#endif
