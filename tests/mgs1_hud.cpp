#include "mgs1_hud_common.h"
#include "mgs1_hud_radar.h"
#include "mgs1_hud_bar.h"
#include "mgs1_hud_panel.h"
#include "mgs1_hud_subtitle.h"
#include <cassert>
#include <climits>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <nlohmann/json.hpp>
#include "mgs1_hud_mapping.h"
#include "mgs1_hud_psx.h"
#ifdef _WIN64
#include "m2/psx.h"
#include "mgs1_hud_group.h"
#endif
#ifdef HUD_DRAW_TEST
#include "mgs1_hud_draw.h"
#ifdef HUD_D3D_DEBUG_TEST
#include <d3d11sdklayers.h>
#endif
#endif

#ifdef NDEBUG
#error HUD tests require assertions to be enabled.
#endif

namespace
{
    struct TestVertex
    {
        short X, Y, Perspective, U, V;
        uint32_t Color, Texture;
    };
    constexpr std::array<TestVertex, 4> CounterVertices {{
        { 256, 96, 0, 128, 106, 0x66808080u, 0x5FBEu },
        { 416, 96, 0, 138, 106, 0x66808080u, 0x5FBEu },
        { 256, 352, 0, 128, 122, 0x66808080u, 0x5FBEu },
        { 416, 352, 0, 138, 122, 0x66808080u, 0x5FBEu }
    }};
    constexpr std::array<MGS1HUDCommon::Range, 1> CounterRanges {{ { 0, 4, 269 } }};

    struct CaptureFixture
    {
        std::string_view Name;
        bool ItemMenu = false;

        bool Is(std::string_view name) const { return Name == name; }
    };

    constexpr std::array CaptureFixtures {
        CaptureFixture { "" },
        CaptureFixture { "famas-equipped" },
        CaptureFixture { "famas-firing" },
        CaptureFixture { "famas-variable" },
        CaptureFixture { "gunner" },
        CaptureFixture { "gunner-damage" },
        CaptureFixture { "gunner-sd-death" },
        CaptureFixture { "hind" },
        CaptureFixture { "item-animation", true },
        CaptureFixture { "item-description", true },
        CaptureFixture { "item-menu", true },
        CaptureFixture { "item-shuffle", true },
        CaptureFixture { "left-description", true },
        CaptureFixture { "left-many", true },
        CaptureFixture { "left-menu-gaps", true },
        CaptureFixture { "left-overlap", true },
        CaptureFixture { "left-rotation", true },
        CaptureFixture { "life" },
        CaptureFixture { "life-growth", true },
        CaptureFixture { "liquid" },
        CaptureFixture { "mantis-meryl", true },
        CaptureFixture { "menu-life", true },
        CaptureFixture { "menu-life-width", true },
        CaptureFixture { "meryl" },
        CaptureFixture { "meryl-damage", true },
        CaptureFixture { "meryl-short" },
        CaptureFixture { "mg-rex" },
        CaptureFixture { "mg-rex-appearance" },
        CaptureFixture { "mine-detector", true },
        CaptureFixture { "mine-detector-equipped" },
        CaptureFixture { "mine-detector-late", true },
        CaptureFixture { "mine-detector-palettes", true },
        CaptureFixture { "nikita", true },
        CaptureFixture { "nikita-alternate", true },
        CaptureFixture { "nikita-equipped" },
        CaptureFixture { "nikita-no-use", true },
        CaptureFixture { "nikita-opening", true },
        CaptureFixture { "ninja", true },
        CaptureFixture { "no-item-crossing", true },
        CaptureFixture { "ntsc-menu", true },
        CaptureFixture { "ntsc-sd", true },
        CaptureFixture { "ntsc-unclassified" },
        CaptureFixture { "ocelot", true },
        CaptureFixture { "ocelot-ammo", true },
        CaptureFixture { "ocelot-reload", true },
        CaptureFixture { "ocelot-sd-subtitles", true },
        CaptureFixture { "ocelot-slide", true },
        CaptureFixture { "oxygen" },
        CaptureFixture { "oxygen-slide" },
        CaptureFixture { "ownership-pal-hd" },
        CaptureFixture { "ownership-ntsc-sd", true },
        CaptureFixture { "pal-key", true },
        CaptureFixture { "pal-key-life", true },
        CaptureFixture { "panel-slide" },
        CaptureFixture { "panels" },
        CaptureFixture { "panels-card" },
        CaptureFixture { "psg1-equipped" },
        CaptureFixture { "psg1-menu", true },
        CaptureFixture { "psg1-variable", true },
        CaptureFixture { "ration-frozen", true },
        CaptureFixture { "ration-frozen-equipped" },
        CaptureFixture { "raven" },
        CaptureFixture { "right-menu-palettes", true },
        CaptureFixture { "right-opening" },
        CaptureFixture { "sd-pal-protected" },
        CaptureFixture { "sd-deferred" },
        CaptureFixture { "scope-cycle", true },
        CaptureFixture { "socom-animation", true },
        CaptureFixture { "stinger", true },
        CaptureFixture { "stinger-equipped" },
        CaptureFixture { "stinger-no-use", true },
        CaptureFixture { "stinger-opening", true },
        CaptureFixture { "stinger-raised", true },
        CaptureFixture { "stun-opening", true },
        CaptureFixture { "suppressor", true },
        CaptureFixture { "time", true },
        CaptureFixture { "time-second", true },
        CaptureFixture { "time-third", true },
        CaptureFixture { "warning" },
        CaptureFixture { "weapon-description", true },
        CaptureFixture { "weapon-menu", true },
        CaptureFixture { "wolf-meryl" }
    };

    const CaptureFixture *FindFixture(std::string_view name)
    {
        const auto found = std::find_if(CaptureFixtures.begin(), CaptureFixtures.end(),
            [name](const auto &fixture) { return fixture.Is(name); });
        return found != CaptureFixtures.end() ? &*found : nullptr;
    }

    enum class Suite { All, Classifiers, Mapping, GPU, Capture, Signatures };

    struct Options
    {
        Suite Selected = Suite::All;
        std::string_view CapturePath;
        std::string_view ImagePath;
        const CaptureFixture *Fixture = &CaptureFixtures.front();
        bool Help = false;
    };

    bool ParseOptions(std::span<const std::string_view> arguments, Options &options, std::string &error)
    {
        options = {};
        error.clear();
        const auto fail = [&](std::string message) {
            error = std::move(message);
            return false;
        };
        if (arguments.size() == 1 && arguments.front() == "--help")
        {
            options.Help = true;
            return true;
        }
        if (!arguments.empty() && arguments.front() == "--suite")
        {
            if (arguments.size() < 2) return fail("--suite requires a suite name.");
            constexpr std::array names { "all", "classifiers", "mapping", "gpu", "capture", "signatures" };
            const auto found = std::find(names.begin(), names.end(), arguments[1]);
            if (found == names.end()) return fail("Unknown test suite: " + std::string(arguments[1]));
            options.Selected = static_cast<Suite>(found - names.begin());
            arguments = arguments.subspan(2);
        }
        else if (!arguments.empty() && arguments.front().starts_with("--"))
            return fail("Unknown option: " + std::string(arguments.front()));

        std::string_view fixtureName;
        switch (options.Selected)
        {
            case Suite::All:
                if (arguments.size() > 3) return fail("Expected at most capture, executable and fixture arguments.");
                if (!arguments.empty()) options.CapturePath = arguments[0];
                if (arguments.size() > 1) options.ImagePath = arguments[1];
                if (arguments.size() > 2) fixtureName = arguments[2];
                break;
            case Suite::Capture:
                if (arguments.empty() || arguments.size() > 2) return fail("Capture suite requires a capture path and optional fixture name.");
                options.CapturePath = arguments[0];
                if (arguments.size() > 1) fixtureName = arguments[1];
                break;
            case Suite::Signatures:
                if (arguments.size() != 1) return fail("Signatures suite requires an executable path.");
                options.ImagePath = arguments[0];
                break;
            default:
                if (!arguments.empty()) return fail("This suite takes no positional arguments.");
                break;
        }
        if ((!arguments.empty() && arguments[0].empty())
            || (options.Selected == Suite::All && arguments.size() > 1 && arguments[1].empty()))
            return fail("Test input paths must not be empty.");
        options.Fixture = FindFixture(fixtureName);
        if (!options.Fixture) return fail("Unknown capture fixture: " + std::string(fixtureName));
        return true;
    }

    void Usage(std::ostream &output)
    {
        output << "Usage:\n"
            "  mgs1_hud [capture.json [game.exe [fixture]]]\n"
            "  mgs1_hud --suite all [capture.json [game.exe [fixture]]]\n"
            "  mgs1_hud --suite classifiers|mapping|gpu\n"
            "  mgs1_hud --suite capture capture.json [fixture]\n"
            "  mgs1_hud --suite signatures game.exe\n";
    }
}

static void TestOptions()
{
    Options options;
    std::string error;
    const auto parse = [&](std::initializer_list<std::string_view> arguments) {
        return ParseOptions({ arguments.begin(), arguments.size() }, options, error);
    };
    assert(parse({}) && options.Selected == Suite::All && options.CapturePath.empty() && options.ImagePath.empty());
    assert(parse({ "capture.json", "game.exe", "ntsc-sd" }) && options.Selected == Suite::All
        && options.CapturePath == "capture.json" && options.ImagePath == "game.exe" && options.Fixture->Is("ntsc-sd"));
    assert(parse({ "--suite", "all", "capture.json", "game.exe", "life-growth" })
        && options.Selected == Suite::All && options.Fixture->Is("life-growth"));
    assert(parse({ "--suite", "capture", "capture.json", "ownership-pal-hd" })
        && options.Selected == Suite::Capture && options.CapturePath == "capture.json"
        && options.ImagePath.empty() && options.Fixture->Is("ownership-pal-hd"));
    assert(parse({ "--suite", "capture", "capture.json" }) && options.Fixture->Name.empty());
    assert(parse({ "--suite", "signatures", "game.exe" }) && options.Selected == Suite::Signatures
        && options.CapturePath.empty() && options.ImagePath == "game.exe");
    assert(parse({ "--suite", "classifiers" }) && options.Selected == Suite::Classifiers);
    assert(parse({ "--suite", "mapping" }) && options.Selected == Suite::Mapping);
    assert(parse({ "--suite", "gpu" }) && options.Selected == Suite::GPU);
    assert(parse({ "--help" }) && options.Help);
    for (const auto arguments : {
        std::initializer_list<std::string_view> { "--suite" },
        { "--suite", "unknown" }, { "--unknown" }, { "--suite", "capture" },
        { "--suite", "signatures" }, { "--suite", "mapping", "unexpected" },
        { "--suite", "capture", "capture.json", "unknown-fixture" },
        { "capture.json", "game.exe", "unknown-fixture" },
        { "--suite", "capture", "" }, { "capture.json", "" },
        { "capture.json", "game.exe", "life", "unexpected" }
    })
        assert(!parse(arguments) && !error.empty());
}

static void TestMetadata()
{
    assert(MGS1HUDCommon::XY(16, 28) == 0x001C0010u);
    assert(MGS1HUDCommon::XY(-1, -1) == 0xFFFFFFFFu);
    assert(MGS1HUDCommon::XY(-32768, 32767) == 0x7FFF8000u);
    assert(MGS1HUDCommon::XY(32767, -32768) == 0x80007FFFu);
    for (int origin : { -320, 1, 319, 321, 640 })
        assert(!MGS1HUDCommon::FramebufferHeight(MGS1HUDCommon::FramebufferBottom(240, origin), origin));
    static_assert(MGS1HUDBar::Part::Complete == MGS1HUDCommon::Part::Complete);
    static_assert(MGS1HUDPanel::Part::Complete == MGS1HUDCommon::Part::Complete);
    static_assert(MGS1HUDSubtitle::Part::Complete == MGS1HUDCommon::Part::Complete);
    for (const auto &entry : CaptureFixtures)
    {
        assert(FindFixture(entry.Name) == &entry);
        assert(entry.Is(entry.Name));
    }
    assert(FindFixture("") && !FindFixture("")->ItemMenu);
    assert(!FindFixture("unknown-fixture"));
    assert(!FindFixture("ntsc-SD"));
    using BarKind = MGS1HUDBar::Kind;
    {
        constexpr std::array<const char *, 18> names {
            "none", "life", "oxygen", "meryl", "mantis", "gunner", "baker", "ocelot", "ninja",
            "wolf", "hind", "raven", "mg_rex", "liquid", "time", "ocelot_ammo", "ocelot_reload", "status_bar"
        };
        constexpr std::array<size_t, 18> lengths { 0, 4, 2, 5, 6, 6, 5, 6, 5, 4, 4, 5, 6, 6, 4, 0, 0, 0 };
        static_assert(MGS1HUDBar::Labels.size() == names.size());
        for (size_t index = 0; index < names.size(); ++index)
        {
            MGS1HUDBar::Tracker tracker;
            tracker.Identity = static_cast<BarKind>(index);
            assert(tracker.Description().Name == std::string(names[index]));
            assert(tracker.Description().Text.size() == lengths[index]);
            assert(tracker.IsAmmo() == (tracker.Identity == BarKind::Ammo || tracker.Identity == BarKind::AmmoReload));
            tracker.Reset();
            assert(tracker.Identity == BarKind::None);
        }
    }
}

static void TestMapping()
{
#ifdef _WIN64
    {
        std::array<M2_VertexGPU_MGS1, 18> vertices {};
        M2_BufferGPU_MGS1 buffer { vertices.data(), vertices.size(), static_cast<unsigned>(vertices.size()) };
        M2_SceneGPU_MGS1 scene {};
        scene.VertexBuffer = &buffer;
        const std::array<MGS1HUDCommon::Range, 2> ranges {{ { 12, 3, 0 }, { 3, 6, 0 } }};
        std::vector<unsigned> runtimeIDs;
        std::map<unsigned, unsigned> capturedIDs;
        for (bool quality : { false, true })
        for (unsigned phase = 0; phase < 5; ++phase)
        {
            MGS1HUDGroup::PendingGroups groups;
            unsigned observed = 0;
            groups.Register(&scene, ranges, quality, phase != 0, [&](unsigned group) {
                ++observed;
                if (phase != 2) return false;
                capturedIDs.emplace(group, static_cast<unsigned>(capturedIDs.size()));
                return true;
            });
            assert(observed == (phase != 0 ? 1u : 0u));
            const auto tags = groups.Take(&buffer);
            const bool needed = quality || phase == 2;
            assert(tags.size() == (needed ? 2u : 0u) && groups.Take(&buffer).empty());
            if (needed)
            {
                assert(tags[0].Start == 3 && tags[0].Count == 6 && tags[1].Start == 12 && tags[1].Count == 3
                    && tags[0].Group == tags[1].Group && (tags[0].Group & 0x80000000u));
                const unsigned id = tags[0].Group;
                assert(std::find(runtimeIDs.begin(), runtimeIDs.end(), id) == runtimeIDs.end());
                runtimeIDs.push_back(id);
                if (phase == 2) assert(capturedIDs.at(id) < capturedIDs.size() && capturedIDs.at(id) != id);
                else assert(!capturedIDs.contains(id));
                MGS1HUDMapping::Submission submission;
                assert(submission.Begin(1, reinterpret_cast<uintptr_t>(buffer.Data), buffer.Length, tags));
                const auto spans = submission.Split(1, 0, buffer.Length);
                assert(spans && spans->size() == 5 && spans->at(1).Group == id && spans->at(3).Group == id);
            }
        }
        MGS1HUDGroup::PendingGroups groups;
        const auto noCapture = [](unsigned) { assert(false); return false; };
        groups.Register(&scene, ranges, true, false, noCapture);
        buffer.Data = vertices.data() + 1;
        assert(groups.Take(&buffer).empty());
        buffer.Data = vertices.data();
        groups.Register(&scene, ranges, true, false, noCapture);
        auto other = buffer;
        assert(groups.Take(&other).empty() && groups.Take(&buffer).empty());
        groups.Register(&scene, ranges, true, false, noCapture);
        groups.Clear();
        assert(groups.Take(&buffer).empty());
        groups.Register(&scene, ranges, true, false, noCapture);
        assert(groups.Take(nullptr).empty() && groups.Take(&buffer).empty());
        std::cout << "Runtime group registration: capture off/armed/recording/full/completed with quality on/off;"
            " independent unique IDs, unchanged diagnostic indices, sorted one-shot tags and stale-owner/data rejection passed.\n";
    }
    for (int origin : { 0, 320 })
    for (unsigned height : { 224u, 240u, 256u })
    {
        std::array<M2_VertexGPU_MGS1, 96> vertices {};
        M2_BufferGPU_MGS1 buffer { vertices.data(), vertices.size(), 0 };
        M2_SceneGPU_MGS1 scene {};
        scene.VertexBuffer = &buffer;
        scene.DrawTopLeft = 0xE3000000u + origin;
        scene.DrawBottomRight = 0xE4000000u + MGS1HUDCommon::FramebufferBottom(height, origin);
        scene.DrawOffset = 0xE5000000u + origin;
        scene.RenderOriginX = origin;
        auto gpuStorage = std::make_unique<M2_EmuGPU_MGS1>();
        auto &gpu = *gpuStorage;
        gpu.Scene = &scene;
        const auto feed = [&](auto &runtime, const std::array<uint32_t, 8> &packet, unsigned length) {
            for (unsigned position = 0; position < length; ++position)
            {
                gpu.FIFOWritePosition = position;
                std::copy_n(packet.begin(), position, gpu.FIFO);
                runtime.Track(gpu, packet[position], .75);
            }
            if (runtime.Scene == &scene)
                for (unsigned count : { 4u, 1u, 1u })
                {
                    assert(runtime.Collect(&scene, count));
                    buffer.Length += count;
                }
        };
        const auto xy = MGS1HUDCommon::XY;
        const std::array<std::array<uint32_t, 8>, 11> packets {{
            { 0x60000000u, xy(56, 16), 0x00070001u },
            { 0x60000000u, xy(16, 22), 0x00010028u },
            { 0x60000000u, xy(16, 16), 0x00010028u },
            { 0x60000000u, xy(15, 16), 0x00070001u },
            { 0x62181800u, xy(16, 17), 0x00050028u },
            { 0x387F8F10u, xy(16, 17), 0x6BA814u, xy(57, 17),
                0x7F8F10u, xy(16, 22), 0x6BA814u, xy(57, 22) },
            { 0x62000000u, xy(19, 19), 0x00070018u },
            { 0x64FFFFFFu, xy(36, 20), 0x7FFCED18u, 0x00050006u },
            { 0x64FFFFFFu, xy(30, 20), 0x7FFCED1Eu, 0x00050006u },
            { 0x64FFFFFFu, xy(27, 20), 0x7FFCED30u, 0x00050006u },
            { 0x64FFFFFFu, xy(20, 20), 0x7FFCED42u, 0x00050006u }
        }};
        MGS1HUDGroup::FlatRuntime<MGS1HUDBar::Tracker> life;
        assert(!life.VertexCount());
        for (unsigned index = 0; index < packets.size(); ++index)
            feed(life, packets[index], index == 5 ? 8 : index >= 7 ? 4 : 3);
        assert(life.Complete && life.Owner == &scene && life.VertexBuffer == &buffer
            && life.VertexCount() == 66 && life.Ranges.size() == 33 && life.Scale == .75);
        auto invalid = life;
        ++invalid.Ranges[1].Start;
        assert(!invalid.VertexCount());
        invalid = life;
        invalid.Ranges.back().Count = 2;
        assert(!invalid.VertexCount());
        invalid = life;
        invalid.Ranges.front().Count = 0;
        assert(!invalid.VertexCount());
        auto otherScene = scene;
        assert(!life.Collect(&otherScene, 1) && life.VertexCount() == 66);
        auto otherBuffer = buffer;
        scene.VertexBuffer = &otherBuffer;
        assert(!life.VertexCount());
        invalid = life;
        assert(!invalid.Collect(&scene, 1) && !invalid.Classifier.Stage && !invalid.Scene && !invalid.VertexCount());
        scene.VertexBuffer = &buffer;
        for (unsigned count : { 0u, 7u, 31u })
        {
            invalid = life;
            assert(!invalid.Collect(&scene, count) && !invalid.Scene && !invalid.VertexCount());
        }
        buffer.Capacity = buffer.Length;
        invalid = life;
        assert(!invalid.Collect(&scene, 1) && !invalid.VertexCount());
        --buffer.Capacity;
        assert(!life.VertexCount());
        buffer.Capacity = vertices.size();
        buffer.Data = nullptr;
        assert(!life.VertexCount());
        buffer.Data = vertices.data();
        life.Discard();
        assert(!life.VertexCount() && !life.Owner && !life.VertexBuffer && !life.Complete);
        buffer.Length = 0;
        feed(life, packets[0], 3);
        assert(life.Classifier.Stage == 1 && life.VertexCount() == 6);
        life.Track(gpu, 0, .5);
        assert(!life.Classifier.Stage && !life.Scene && !life.VertexCount());
        feed(life, packets[0], 3);
        life.Track(gpu, 0, 0);
        assert(!life.Classifier.Stage && !life.VertexCount());
        feed(life, packets[0], 3);
        gpu.FIFOWritePosition = 16;
        life.Track(gpu, 0, .75);
        assert(!life.Classifier.Stage && !life.Scene && !life.VertexCount());
        feed(life, packets[0], 3);
        auto otherGPUStorage = std::make_unique<M2_EmuGPU_MGS1>();
        auto &otherGPU = *otherGPUStorage;
        otherGPU.Scene = &scene;
        otherGPU.FIFOWritePosition = 0;
        life.Reported = true;
        life.Track(otherGPU, 0xE100041Fu, .75);
        assert(life.GPU == reinterpret_cast<uintptr_t>(&otherGPU) && !life.Reported && !life.Classifier.Stage
            && !life.VertexCount());

        MGS1HUDGroup::FlatRuntime<MGS1HUDSubtitle::Tracker> subtitles;
        buffer.Length = 0;
        feed(subtitles, { 0xE100041Fu }, 1);
        const int y = static_cast<int>(height) - 32;
        const std::array<std::pair<int, int>, 5> positions {{ { 95, y - 1 }, { 95, y + 1 },
            { 96, y }, { 94, y }, { 95, y } }};
        for (unsigned index = 0; index < positions.size(); ++index)
            feed(subtitles, { index == 4 ? 0x64808080u : 0x64000000u,
                xy(positions[index].first, positions[index].second), 0x7FBC0000u, 0x00120100u }, 4);
        assert(subtitles.Complete && subtitles.VertexCount() == 30 && subtitles.Ranges.size() == 15);
    }
    std::cout << "Shared flat group runtime: LIFE/subtitle collection, ownership, range validation,"
        " scale/FIFO/GPU transitions and discard checks passed at both origins and all drawing heights.\n";
    {
        std::array<unsigned, 4> words { 1, 2, 3, 4 };
        M2_RenderCommandStorage_MGS1 storage {};
        storage._00[1] = 0x100000000;
        storage.Commands = words.data();
        storage.WordCount = static_cast<unsigned>(words.size());
        void *argument = &storage;
        void *arguments[] { &argument };
        const auto *submitted = static_cast<const M2_RenderCommandStorage_MGS1 *>(*static_cast<void **>(arguments[0]));
        const MGS1HUDMapping::CommandSnapshot queued(submitted);
        M2_RenderExecution_MGS1 execution { nullptr, &storage };
        assert(queued.Storage == reinterpret_cast<uintptr_t>(execution.Storage));
        assert(queued.Storage != reinterpret_cast<uintptr_t>(&execution));
        assert(queued.Matches(execution.Storage));
        assert(queued.Data == reinterpret_cast<uintptr_t>(words.data()) && queued.WordCount == 4);
        auto other = storage;
        assert(!queued.Matches(&other));
        assert(!queued.Matches(static_cast<const M2_RenderCommandStorage_MGS1 *>(nullptr)));
        ++storage.WordCount;
        assert(!queued.Matches(execution.Storage));
        --storage.WordCount;
        storage.Commands = words.data() + 1;
        assert(!queued.Matches(execution.Storage));
        storage.Commands = words.data();
        assert(queued.Matches(execution.Storage));
        std::cout << "Native command storage versus stack execution context regression passed.\n";
    }
#endif
    {
        MGS1HUDMapping::Submission submission;
        const std::array<MGS1HUDMapping::Tag, 2> tags {{ { 3, 6, 1 }, { 12, 3, 2 } }};
        assert(submission.Begin(1, 0x1000, 18, tags));
        assert(submission.MatchUpload(1, 0x1000, 360) == 0);
        assert(submission.MatchUpload(1, 0x103C, 120) == 3);
        assert(!submission.MatchUpload(2, 0x1000, 360));
        assert(!submission.MatchUpload(1, 0x1001, 20));
        assert(!submission.MatchUpload(1, 0x1000, 361));
        assert(!submission.MatchUpload(1, 0x1000, 0));
        const auto spans = submission.Split(1, 0, 18);
        assert(spans && spans->size() == 5);
        unsigned cursor = 0;
        for (const auto &span : *spans)
        {
            assert(span.Start == cursor && span.Count);
            cursor += span.Count;
        }
        assert(cursor == 18 && !spans->at(0).Group && spans->at(1).Group == 1);
        assert(!spans->at(2).Group && spans->at(3).Group == 2 && !spans->at(4).Group);
        const auto partial = submission.Split(1, 6, 9);
        assert(partial && partial->size() == 3 && partial->at(0).Start == 6 && partial->at(0).Count == 3);
        assert(!submission.Split(2, 0, 18) && !submission.Split(1, 17, 2));
        submission.End();
        assert(!submission.MatchUpload(1, 0x1000, 360) && !submission.Split(1, 0, 18));
        const std::array<MGS1HUDMapping::Tag, 2> overlap {{ { 3, 6, 1 }, { 6, 6, 2 } }};
        assert(!submission.Begin(2, 0x1000, 18, overlap));
        assert(!submission.Begin(2, UINTPTR_MAX - 10, 18, tags));
        assert(submission.Begin(2, 0x1000, 18, tags));
        assert(!submission.MatchUpload(1, 0x1000, 360));
        std::cout << "Submission generation, exact upload interval and ordered mixed-batch mapping checks passed.\n";

        assert(submission.RecordCopy(2, 0x1000, 0x2000, 360));
        const auto full = submission.MatchStagingUpload(2, 0x2000, 4096, 0, 4096);
        assert(full && full->Start == 0 && full->Count == 18 && full->ByteOffset == 0);
        const auto mapped = submission.SplitUpload(2, *full, 20, 0, 0, 18);
        assert(mapped && mapped->size() == 5 && mapped->at(1).Group == 1 && mapped->at(3).Group == 2);
        const auto boxed = submission.MatchStagingUpload(2, 0x203C, 4096, 40, 160);
        assert(boxed && boxed->Start == 3 && boxed->Count == 6 && boxed->ByteOffset == 40);
        const auto boxedDraw = submission.SplitUpload(2, *boxed, 20, 20, 1, 6);
        assert(boxedDraw && boxedDraw->size() == 1 && boxedDraw->front().Group == 1);
        assert(!submission.SplitUpload(2, *boxed, 20, 0, 1, 6));
        assert(!submission.SplitUpload(2, *boxed, 20, 40, 0, 7));
        assert(!submission.SplitUpload(2, *boxed, 16, 40, 0, 6));
        assert(!submission.SplitUpload(2, *boxed, 20, 41, 0, 6));
        assert(!submission.SplitUpload(2, *boxed, 20, UINT_MAX - 15, UINT_MAX, 6));
        assert(!submission.MatchStagingUpload(1, 0x2000, 4096, 0, 4096));
        assert(!submission.MatchStagingUpload(2, 0x2001, 4096, 0, 4096));
        assert(!submission.MatchStagingUpload(2, 0x2000 + 360, 4096, 0, 4096));
        assert(!submission.MatchStagingUpload(2, 0x2000, 4096, 1, 121));
        assert(!submission.MatchStagingUpload(2, 0x2000, 4096, 0, 119));
        assert(!submission.MatchStagingUpload(2, 0x2000, 4096, 0, 4097));
        assert(!submission.MatchStagingUpload(2, 0x2000, 4096, 100, 100));
        assert(!submission.RecordCopy(2, 0x1000, UINTPTR_MAX - 10, 360));
        assert(!submission.MatchStagingUpload(2, 0x2000, 4096, 0, 4096));
        assert(submission.RecordCopy(2, 0x103C, 0x2000, 120));
        const auto slice = submission.MatchStagingUpload(2, 0x2000, 4096, 0, 4096);
        assert(slice && slice->Start == 3 && slice->Count == 6);
        assert(submission.RecordCopy(2, 0x1000, 0x3000, 360));
        assert(!submission.MatchStagingUpload(2, 0x2000, 4096, 0, 4096));
        assert(submission.Begin(3, 0x1000, 18, tags));
        assert(!submission.MatchStagingUpload(3, 0x3000, 4096, 0, 4096));
        std::cout << "CPU staging to whole/boxed GPU upload checks passed, including unused capacity and stale copies.\n";
        assert(submission.RecordCopy(3, 0x1000, 0x3000, 360));
        const auto copied = submission.RecordStagingCopy(3, 0x3000, 0x10000, 4096);
        assert(copied && copied->Start == 0 && copied->Count == 18);
        assert(!submission.MatchStagingUpload(3, 0x3000, 4096, 0, 4096));
        assert(submission.MatchStagingUpload(3, 0x10000, 4096, 0, 4096)->Count == 18);
        assert(!submission.RecordStagingCopy(2, 0x10000, 0x20000, 4096));
        assert(!submission.RecordStagingCopy(3, 0x90000, 0x80000, 4096));
        assert(!submission.RecordStagingCopy(3, 0x10000, UINTPTR_MAX - 10, 4096));
        assert(!submission.RecordStagingCopy(3, 0x10000, 0x20000, 119));
        assert(submission.MatchStagingUpload(3, 0x10000, 4096, 0, 4096));
        const auto copiedSlice = submission.RecordStagingCopy(3, 0x1003C, 0x20000, 120);
        assert(copiedSlice && copiedSlice->Start == 3 && copiedSlice->Count == 6);
        const auto copiedUpload = submission.MatchStagingUpload(3, 0x20000, 4096, 40, 160);
        assert(copiedUpload && copiedUpload->Start == 3 && copiedUpload->Count == 6);
        assert(submission.SplitUpload(3, *copiedUpload, 20, 40, 0, 6)->front().Group == 1);
        assert(!submission.RecordStagingCopy(3, 0x90000, 0x20002, 20));
        assert(!submission.MatchStagingUpload(3, 0x20000, 4096, 0, 4096));
        submission.End();
        assert(!submission.RecordStagingCopy(3, 0x10000, 0x20000, 4096));
        std::cout << "Renderer staging-copy chain checks passed, including partial copies and untracked overwrites.\n";
    }
    {
        using namespace MGS1HUDPSX;
        const std::array<MGS1HUDMapping::Span, 4> mixed {{ { 0, 6, {} }, { 6, 4, 1 }, { 10, 1, 1 }, { 11, 1, 1 } }};
        const auto plan = DrawPlan(mixed);
        assert(plan.Type == Kind::Mixed && plan.HUD == 6 && plan.Runs.size() == 2
            && !plan.Runs.front().Group && plan.Runs.front().Count == 6);
        const std::array<MGS1HUDMapping::Span, 2> foreign {{ { 0, 6, 1 }, { 6, 6, {} } }};
        const auto interleaved = DrawPlan(foreign);
        assert(interleaved.Type == Kind::Mixed && interleaved.Runs.size() == 2 && interleaved.Runs.front().Group);
        const std::array<MGS1HUDMapping::Span, 5> alternating {{
            { 12, 6, {} }, { 18, 4, 1 }, { 22, 2, 2 }, { 24, 3, {} }, { 27, 6, 3 }
        }};
        const auto alternatingPlan = DrawPlan(alternating);
        assert(alternatingPlan.Type == Kind::Mixed && alternatingPlan.HUD == 12
            && alternatingPlan.Runs.size() == 4 && !alternatingPlan.Runs.front().Group
            && alternatingPlan.Runs.front().Count == 6 && alternatingPlan.Runs[1].Count == 6);
        const std::array<MGS1HUDMapping::Span, 2> gap {{ { 0, 6, 1 }, { 7, 6, {} } }};
        assert(DrawPlan(gap).Type == Kind::Unsupported);
        const std::array<MGS1HUDMapping::Span, 2> broken {{ { 0, 1, {} }, { 1, 5, 1 } }};
        assert(DrawPlan(broken).Type == Kind::Unsupported);
        std::cout << "Ordered draw-plan merging and triangle-boundary checks passed.\n";
    }
}

#ifdef HUD_DRAW_TEST
static void TestGPU()
{
    {
        Microsoft::WRL::ComPtr<ID3D11Device> device;
        Microsoft::WRL::ComPtr<ID3D11DeviceContext> context;
        UINT flags = 0;
#ifdef HUD_D3D_DEBUG_TEST
        flags |= D3D11_CREATE_DEVICE_DEBUG;
#endif
        assert(SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, flags, nullptr, 0,
            D3D11_SDK_VERSION, device.GetAddressOf(), nullptr, context.GetAddressOf())));
#ifdef HUD_D3D_DEBUG_TEST
        Microsoft::WRL::ComPtr<ID3D11InfoQueue> debugQueue;
        assert(SUCCEEDED(device.As(&debugQueue)));
        D3D11_MESSAGE_SEVERITY severities[] = { D3D11_MESSAGE_SEVERITY_CORRUPTION, D3D11_MESSAGE_SEVERITY_ERROR };
        D3D11_INFO_QUEUE_FILTER debugFilter {};
        debugFilter.AllowList.NumSeverities = 2;
        debugFilter.AllowList.pSeverityList = severities;
        assert(SUCCEEDED(debugQueue->AddStorageFilterEntries(&debugFilter)));
#endif
        const auto empty = MGS1HUDDraw::Snapshot(context.Get(), 3, 7);
        assert(empty.at("target_slot_0").is_null() && empty.at("vertex_slot_0").is_null());
        D3D11_TEXTURE2D_DESC textureDesc {};
        textureDesc.Width = 640;
        textureDesc.Height = 512;
        textureDesc.MipLevels = 2;
        textureDesc.ArraySize = 1;
        textureDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        textureDesc.SampleDesc.Count = 1;
        textureDesc.BindFlags = D3D11_BIND_RENDER_TARGET;
        Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
        assert(SUCCEEDED(device->CreateTexture2D(&textureDesc, nullptr, texture.GetAddressOf())));
        D3D11_RENDER_TARGET_VIEW_DESC viewDesc {};
        viewDesc.Format = textureDesc.Format;
        viewDesc.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D;
        viewDesc.Texture2D.MipSlice = 1;
        Microsoft::WRL::ComPtr<ID3D11RenderTargetView> target;
        assert(SUCCEEDED(device->CreateRenderTargetView(texture.Get(), &viewDesc, target.GetAddressOf())));
        auto *targetPointer = target.Get();
        context->OMSetRenderTargets(1, &targetPointer, nullptr);
        const D3D11_VIEWPORT viewport { 10, 20, 300, 200, 0, 1 };
        const D3D11_RECT scissor { 11, 22, 290, 190 };
        context->RSSetViewports(1, &viewport);
        context->RSSetScissorRects(1, &scissor);
        D3D11_RASTERIZER_DESC rasterizerDesc {};
        rasterizerDesc.FillMode = D3D11_FILL_SOLID;
        rasterizerDesc.CullMode = D3D11_CULL_NONE;
        rasterizerDesc.ScissorEnable = TRUE;
        Microsoft::WRL::ComPtr<ID3D11RasterizerState> rasterizer;
        assert(SUCCEEDED(device->CreateRasterizerState(&rasterizerDesc, rasterizer.GetAddressOf())));
        context->RSSetState(rasterizer.Get());
        context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_LINELIST);
        D3D11_BUFFER_DESC bufferDesc {};
        bufferDesc.ByteWidth = 2000;
        bufferDesc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
        Microsoft::WRL::ComPtr<ID3D11Buffer> buffer;
        assert(SUCCEEDED(device->CreateBuffer(&bufferDesc, nullptr, buffer.GetAddressOf())));
        auto *bufferPointer = buffer.Get();
        const unsigned stride = 20, offset = 40;
        context->IASetVertexBuffers(0, 1, &bufferPointer, &stride, &offset);
        const auto snapshot = MGS1HUDDraw::Snapshot(context.Get(), 12, 8);
        assert(snapshot.at("target_slot_0").at("texture_size") == nlohmann::json::array({ 640, 512 }));
        assert(snapshot.at("target_slot_0").at("view_size") == nlohmann::json::array({ 320, 256 }));
        assert(snapshot.at("viewports").at(0) == nlohmann::json::array({ 10, 20, 300, 200, 0, 1 }));
        assert(snapshot.at("scissors").at(0) == nlohmann::json::array({ 11, 22, 290, 190 }));
        assert(snapshot.at("scissor_enabled").get<bool>());
        assert(snapshot.at("vertex_slot_0").at("stride") == 20 && snapshot.at("vertex_slot_0").at("offset") == 40);
        assert(snapshot.at("vertex_count") == 12 && snapshot.at("start_vertex") == 8);
        assert(snapshot.at("topology") == D3D11_PRIMITIVE_TOPOLOGY_LINELIST);
        assert(MGS1HUDDraw::Snapshot(context.Get(), 12, 8) == snapshot);
        {
            std::array<uint32_t, 500> staging {};
            for (unsigned index = 0; index < staging.size(); ++index) staging[index] = index + 1;
            MGS1HUDMapping::Submission submission;
            const std::array<MGS1HUDMapping::Tag, 1> tags {{ { 3, 6, 1 } }};
            const auto address = reinterpret_cast<uintptr_t>(staging.data());
            assert(submission.Begin(1, 0x1000, 18, tags));
            assert(submission.RecordCopy(1, 0x1000, address, 360));
            std::array<uint32_t, 500> rendererStaging {};
            std::copy(staging.begin(), staging.end(), rendererStaging.begin());
            const auto rendererAddress = reinterpret_cast<uintptr_t>(rendererStaging.data());
            assert(submission.RecordStagingCopy(1, address, rendererAddress, sizeof(rendererStaging)));
            context->UpdateSubresource(buffer.Get(), 0, nullptr, rendererStaging.data(), 0, 0);
            const auto full = submission.MatchStagingUpload(1, rendererAddress, bufferDesc.ByteWidth, 0, bufferDesc.ByteWidth);
            assert(full && full->Count == 18);
            const auto spans = submission.SplitUpload(1, *full, stride, offset, 1, 6);
            assert(spans && spans->size() == 1 && spans->front().Group == 1);
            const D3D11_BOX box { 40, 0, 0, 160, 1, 1 };
            context->UpdateSubresource(buffer.Get(), 0, &box, rendererStaging.data() + 15, 0, 0);
            const auto partial = submission.MatchStagingUpload(1, rendererAddress + 60, bufferDesc.ByteWidth, box.left, box.right);
            assert(partial && partial->Start == 3 && partial->Count == 6 && partial->ByteOffset == 40);
            const auto partialSpans = submission.SplitUpload(1, *partial, stride, offset, 0, 6);
            assert(partialSpans && partialSpans->size() == 1 && partialSpans->front().Group == 1);
            D3D11_BUFFER_DESC readbackDesc = bufferDesc;
            readbackDesc.Usage = D3D11_USAGE_STAGING;
            readbackDesc.BindFlags = 0;
            readbackDesc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
            Microsoft::WRL::ComPtr<ID3D11Buffer> readback;
            assert(SUCCEEDED(device->CreateBuffer(&readbackDesc, nullptr, readback.GetAddressOf())));
            context->CopyResource(readback.Get(), buffer.Get());
            D3D11_MAPPED_SUBRESOURCE data {};
            assert(SUCCEEDED(context->Map(readback.Get(), 0, D3D11_MAP_READ, 0, &data)));
            const auto *actual = static_cast<const uint32_t *>(data.pData);
            assert(std::equal(staging.begin() + 15, staging.begin() + 45, actual + 10));
            context->Unmap(readback.Get(), 0);
            assert(MGS1HUDDraw::Snapshot(context.Get(), 12, 8) == snapshot);
            std::cout << "D3D11 WARP two-copy staging upload/readback checks passed; HUD spans and pipeline state preserved.\n";
        }
        const auto indexed = MGS1HUDDraw::Snapshot(context.Get(), 18, 4, true, -2);
        assert(indexed.at("draw_kind") == "DrawIndexed" && indexed.at("index_count") == 18);
        assert(indexed.at("start_index") == 4 && indexed.at("base_vertex") == -2);
        assert(indexed.at("index_buffer").at("resource") == 0);
        Microsoft::WRL::ComPtr<ID3D11DeviceContext> deferred;
        assert(SUCCEEDED(device->CreateDeferredContext(0, deferred.GetAddressOf())));
        const auto deferredSnapshot = MGS1HUDDraw::Snapshot(deferred.Get(), 3, 0);
        assert(deferredSnapshot.at("state_available").get<bool>() && deferredSnapshot.at("target_slot_0").is_null());
        context->ClearState();
        std::cout << "D3D11 WARP draw snapshot checks passed; pipeline state unchanged.\n";
        auto immediate = context;
        for (bool deferredMode : { false, true })
        for (unsigned height : { 256u, 240u })
        {
            context = deferredMode ? deferred : immediate;
            context->ClearState();
            const auto execute = [&] {
                if (!deferredMode) return;
                Microsoft::WRL::ComPtr<ID3D11CommandList> commands;
                assert(SUCCEEDED(context->FinishCommandList(TRUE, commands.GetAddressOf())));
                immediate->ExecuteCommandList(commands.Get(), TRUE);
            };
            std::cout << "SD rendering mode: " << (deferredMode ? "deferred command list" : "immediate")
                << ", height=" << height << '\n';
            using namespace MGS1HUDPSX;
            Renderer renderer;
            const HRESULT initialized = renderer.Initialize(device.Get(), &D3DCompile, height);
            if (FAILED(initialized)) std::cerr << "SD initialization failed: " << std::hex << initialized
                << std::dec << ' ' << renderer.LastError() << '\n';
            assert(SUCCEEDED(initialized));
            D3D11_TEXTURE2D_DESC nativeDesc {};
            nativeDesc.Width = 640; nativeDesc.Height = height * 2;
            nativeDesc.MipLevels = nativeDesc.ArraySize = nativeDesc.SampleDesc.Count = 1;
            nativeDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
            nativeDesc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
            std::vector<uint32_t> world(nativeDesc.Width * nativeDesc.Height);
            for (unsigned y = 0; y < nativeDesc.Height; ++y)
                for (unsigned x = 0; x < nativeDesc.Width; ++x)
                    world[y * nativeDesc.Width + x] = 0xFF000000u | ((x * 3 + y * 7) % 64)
                        | (((x + y) % 64) << 8) | (((x * 5) % 64) << 16);
            const D3D11_SUBRESOURCE_DATA worldData { world.data(), nativeDesc.Width * 4, 0 };
            Microsoft::WRL::ComPtr<ID3D11Texture2D> native;
            assert(SUCCEEDED(device->CreateTexture2D(&nativeDesc, &worldData, native.GetAddressOf())));
            Microsoft::WRL::ComPtr<ID3D11RenderTargetView> nativeTarget;
            Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> nativeView;
            assert(SUCCEEDED(device->CreateRenderTargetView(native.Get(), nullptr, nativeTarget.GetAddressOf())));
            assert(SUCCEEDED(device->CreateShaderResourceView(native.Get(), nullptr, nativeView.GetAddressOf())));
            auto read = [&](ID3D11Texture2D *source) {
                execute();
                D3D11_TEXTURE2D_DESC desc {};
                source->GetDesc(&desc);
                desc.BindFlags = desc.MiscFlags = 0;
                desc.Usage = D3D11_USAGE_STAGING;
                desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
                Microsoft::WRL::ComPtr<ID3D11Texture2D> copy;
                assert(SUCCEEDED(device->CreateTexture2D(&desc, nullptr, copy.GetAddressOf())));
                immediate->CopyResource(copy.Get(), source);
                D3D11_MAPPED_SUBRESOURCE mapped {};
                assert(SUCCEEDED(immediate->Map(copy.Get(), 0, D3D11_MAP_READ, 0, &mapped)));
                std::vector<uint32_t> pixels(desc.Width * desc.Height);
                for (unsigned row = 0; row < desc.Height; ++row)
                    std::memcpy(pixels.data() + row * desc.Width,
                        static_cast<const unsigned char *>(mapped.pData) + row * mapped.RowPitch, desc.Width * 4);
                immediate->Unmap(copy.Get(), 0);
                return pixels;
            };
            const std::string vs =
                "struct V { float4 p:SV_Position; float2 uv:TEXCOORD0; };"
                "V main(float2 p:POSITION,float2 uv:TEXCOORD0) { V v;"
                "v.p=float4(p.x/160-1,1-p.y/" + std::to_string(height / 2) + ",0,1);v.uv=uv;return v; }";
            constexpr char ps[] =
                "Texture2D<float4> image:register(t0);SamplerState texSampler:register(s0);"
                "float4 main(float4 p:SV_Position,float2 uv:TEXCOORD0):SV_Target { return image.Sample(texSampler,uv); }";
            Microsoft::WRL::ComPtr<ID3DBlob> vcode, pcode;
            assert(SUCCEEDED(D3DCompile(vs.data(), vs.size(), nullptr, nullptr, nullptr, "main", "vs_5_0", 0, 0, vcode.GetAddressOf(), nullptr)));
            assert(SUCCEEDED(D3DCompile(ps, sizeof(ps) - 1, nullptr, nullptr, nullptr, "main", "ps_5_0", 0, 0, pcode.GetAddressOf(), nullptr)));
            Microsoft::WRL::ComPtr<ID3D11VertexShader> vertex;
            Microsoft::WRL::ComPtr<ID3D11PixelShader> pixel;
            assert(SUCCEEDED(device->CreateVertexShader(vcode->GetBufferPointer(), vcode->GetBufferSize(), nullptr, vertex.GetAddressOf())));
            assert(SUCCEEDED(device->CreatePixelShader(pcode->GetBufferPointer(), pcode->GetBufferSize(), nullptr, pixel.GetAddressOf())));
            const D3D11_INPUT_ELEMENT_DESC elements[] {
                { "POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 },
                { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 8, D3D11_INPUT_PER_VERTEX_DATA, 0 }
            };
            Microsoft::WRL::ComPtr<ID3D11InputLayout> layout;
            assert(SUCCEEDED(device->CreateInputLayout(elements, 2, vcode->GetBufferPointer(), vcode->GetBufferSize(), layout.GetAddressOf())));
            const std::array<Vertex, 6> glyph {{
                { 100, 40, 0, 0 }, { 102.2f, 40, 1, 0 }, { 100, 44, 0, 1 },
                { 100, 44, 0, 1 }, { 102.2f, 40, 1, 0 }, { 102.2f, 44, 1, 1 }
            }};
            D3D11_BUFFER_DESC glyphDesc {};
            glyphDesc.ByteWidth = sizeof(glyph);
            glyphDesc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
            const D3D11_SUBRESOURCE_DATA glyphData { glyph.data(), 0, 0 };
            Microsoft::WRL::ComPtr<ID3D11Buffer> glyphBuffer;
            assert(SUCCEEDED(device->CreateBuffer(&glyphDesc, &glyphData, glyphBuffer.GetAddressOf())));
            auto imageDesc = nativeDesc;
            imageDesc.Width = 3; imageDesc.Height = 1;
            imageDesc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
            const std::array<uint32_t, 3> colors { 0x800000FF, 0x8000FF00, 0x80FF0000 };
            const D3D11_SUBRESOURCE_DATA imageData { colors.data(), 12, 0 };
            Microsoft::WRL::ComPtr<ID3D11Texture2D> image;
            Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> imageView;
            assert(SUCCEEDED(device->CreateTexture2D(&imageDesc, &imageData, image.GetAddressOf())));
            assert(SUCCEEDED(device->CreateShaderResourceView(image.Get(), nullptr, imageView.GetAddressOf())));
            D3D11_SAMPLER_DESC point {};
            point.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
            point.AddressU = point.AddressV = point.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
            point.MaxLOD = D3D11_FLOAT32_MAX;
            Microsoft::WRL::ComPtr<ID3D11SamplerState> sampler;
            assert(SUCCEEDED(device->CreateSamplerState(&point, sampler.GetAddressOf())));
            D3D11_BLEND_DESC alpha {};
            alpha.RenderTarget[0].BlendEnable = TRUE;
            alpha.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
            alpha.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
            alpha.RenderTarget[0].BlendOp = alpha.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
            alpha.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
            alpha.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ZERO;
            alpha.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
            Microsoft::WRL::ComPtr<ID3D11BlendState> blend;
            assert(SUCCEEDED(device->CreateBlendState(&alpha, blend.GetAddressOf())));
            D3D11_DEPTH_STENCIL_DESC depthDesc {};
            depthDesc.DepthFunc = D3D11_COMPARISON_ALWAYS;
            Microsoft::WRL::ComPtr<ID3D11DepthStencilState> depth;
            assert(SUCCEEDED(device->CreateDepthStencilState(&depthDesc, depth.GetAddressOf())));
            auto *rtv = nativeTarget.Get();
            auto *vb = glyphBuffer.Get();
            auto *srv = imageView.Get();
            auto *ss = sampler.Get();
            const unsigned stride = sizeof(Vertex), zero = 0;
            const D3D11_VIEWPORT viewport { 0, 0, 320, static_cast<float>(height), 0, 1 };
            const D3D11_RECT scissor { 0, 0, 320, static_cast<LONG>(height) };
            context->OMSetRenderTargets(1, &rtv, nullptr);
            context->RSSetViewports(1, &viewport);
            context->RSSetScissorRects(1, &scissor);
            context->RSSetState(rasterizer.Get());
            context->IASetInputLayout(layout.Get());
            context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
            context->IASetVertexBuffers(0, 1, &vb, &stride, &zero);
            context->VSSetShader(vertex.Get(), nullptr, 0);
            context->PSSetShader(pixel.Get(), nullptr, 0);
            context->PSSetShaderResources(0, 1, &srv);
            context->PSSetSamplers(0, 1, &ss);
            const std::array<float, 4> blendFactor { .1f, .2f, .3f, .4f };
            context->OMSetBlendState(blend.Get(), blendFactor.data(), UINT_MAX);
            context->OMSetDepthStencilState(depth.Get(), 17);
            auto checkState = [&](ID3D11BlendState *expectedBlend, const std::array<float, 4> &expectedFactor) {
                Microsoft::WRL::ComPtr<ID3D11BlendState> actualBlend;
                Microsoft::WRL::ComPtr<ID3D11DepthStencilState> actualDepth;
                Microsoft::WRL::ComPtr<ID3D11RasterizerState> actualRasterizer;
                Microsoft::WRL::ComPtr<ID3D11SamplerState> actualSampler;
                std::array<float, 4> actualFactor {};
                unsigned mask = 0, reference = 0;
                context->OMGetBlendState(actualBlend.GetAddressOf(), actualFactor.data(), &mask);
                context->OMGetDepthStencilState(actualDepth.GetAddressOf(), &reference);
                context->RSGetState(actualRasterizer.GetAddressOf());
                context->PSGetSamplers(0, 1, actualSampler.GetAddressOf());
                assert(actualBlend.Get() == expectedBlend && actualFactor == expectedFactor && mask == UINT_MAX);
                assert(actualDepth.Get() == depth.Get() && reference == 17);
                assert(actualRasterizer.Get() == rasterizer.Get() && actualSampler.Get() == sampler.Get());
            };
            {
                auto alternateDesc = imageDesc;
                alternateDesc.BindFlags |= D3D11_BIND_RENDER_TARGET;
                Microsoft::WRL::ComPtr<ID3D11Texture2D> alternate;
                Microsoft::WRL::ComPtr<ID3D11RenderTargetView> alternateTarget;
                Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> alternateView;
                assert(SUCCEEDED(device->CreateTexture2D(&alternateDesc, &imageData, alternate.GetAddressOf())));
                assert(SUCCEEDED(device->CreateRenderTargetView(alternate.Get(), nullptr, alternateTarget.GetAddressOf())));
                assert(SUCCEEDED(device->CreateShaderResourceView(alternate.Get(), nullptr, alternateView.GetAddressOf())));
                auto *alternateSource = alternateView.Get();
                context->PSSetShaderResources(1, 1, &alternateSource);
                const auto originalState = MGS1HUDDraw::Snapshot(context.Get(), 6, 0);
                {
                    CopyState state(context.Get());
                    for (unsigned repetition = 0; repetition < 2; ++repetition)
                    {
                        ID3D11ShaderResourceView *empty = nullptr;
                        context->PSSetShaderResources(1, 1, &empty);
                        auto *target = alternateTarget.Get();
                        context->OMSetRenderTargets(1, &target, nullptr);
                        const D3D11_VIEWPORT alteredViewport { 0, 0, 3, 1, 0, 1 };
                        const D3D11_RECT alteredScissor { 0, 0, 3, 1 };
                        context->RSSetViewports(1, &alteredViewport);
                        context->RSSetScissorRects(1, &alteredScissor);
                        context->PSSetShader(nullptr, nullptr, 0);
                        context->OMSetBlendState(nullptr, nullptr, UINT_MAX);
                        context->OMSetDepthStencilState(nullptr, 0);
                        state.Restore();
                        assert(MGS1HUDDraw::Snapshot(context.Get(), 6, 0) == originalState);
                        checkState(blend.Get(), blendFactor);
                    }
                }
                assert(MGS1HUDDraw::Snapshot(context.Get(), 6, 0) == originalState);
                std::cout << "Full pipeline guard: repeatable target/viewport/scissor restoration and"
                    " render-target-to-SRV hazard ordering passed.\n";
            }
            const auto before = MGS1HUDDraw::Snapshot(context.Get(), 6, 0);
            assert(renderer.Begin(context.Get()) == S_OK);
            assert(MGS1HUDDraw::Snapshot(context.Get(), 6, 0) == before);
            checkState(blend.Get(), blendFactor);
            const auto seeded = read(renderer.HighTexture());
            for (unsigned y = 0; y < height * Scale; ++y)
                for (unsigned x = 0; x < 1280; ++x)
                    assert(seeded[y * 1280 + x] == world[(y / 4) * 640 + x / 4]);
            assert(renderer.Replay(context.Get(), 6, 0) == S_OK);
            assert(MGS1HUDDraw::Snapshot(context.Get(), 6, 0) == before);
            checkState(blend.Get(), blendFactor);
            const auto high = read(renderer.HighTexture());
            unsigned green = 0;
            for (unsigned y = 0; y < height * Scale; ++y)
                for (unsigned x = 0; x < 1280; ++x)
                {
                    const uint32_t actual = high[y * 1280 + x];
                    const uint32_t background = world[(y / 4) * 640 + x / 4];
                    if (x >= 400 && x < 409 && y >= 160 && y < 176)
                    {
                        const uint32_t color = colors[(x - 400) / 3];
                        for (unsigned channel = 0; channel < 3; ++channel)
                        {
                            const int expected = ((((color >> (8 * channel)) & 255) * 128)
                                + (((background >> (8 * channel)) & 255) * 127) + 127) / 255;
                            assert(std::abs(static_cast<int>((actual >> (8 * channel)) & 255) - expected) <= 1);
                        }
                        assert((actual >> 24) == 128);
                        green += ((actual >> 8) & 255) >= 128 && (actual & 255) < 128 && ((actual >> 16) & 255) < 128;
                    }
                    else assert(actual == background);
                }
            assert(green == 48);
            {
                std::array<Vertex, 12> overlapping;
                std::copy(glyph.begin(), glyph.end(), overlapping.begin());
                std::copy(glyph.begin(), glyph.end(), overlapping.begin() + 6);
                auto overlayDesc = glyphDesc;
                overlayDesc.ByteWidth = sizeof(overlapping);
                const D3D11_SUBRESOURCE_DATA overlayData { overlapping.data(), 0, 0 };
                Microsoft::WRL::ComPtr<ID3D11Buffer> overlayBuffer;
                assert(SUCCEEDED(device->CreateBuffer(&overlayDesc, &overlayData, overlayBuffer.GetAddressOf())));
                const std::array<uint32_t, 3> overlayColors { 0, 0x8000FF00, 0x80FF0000 };
                const D3D11_SUBRESOURCE_DATA overlayImageData { overlayColors.data(), 12, 0 };
                Microsoft::WRL::ComPtr<ID3D11Texture2D> overlayImage;
                Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> overlayView;
                assert(SUCCEEDED(device->CreateTexture2D(&imageDesc, &overlayImageData, overlayImage.GetAddressOf())));
                assert(SUCCEEDED(device->CreateShaderResourceView(overlayImage.Get(), nullptr, overlayView.GetAddressOf())));
                constexpr char discardSource[] =
                    "Texture2D<float4> image:register(t0);SamplerState texSampler:register(s0);"
                    "float4 main(float4 p:SV_Position,float2 uv:TEXCOORD0):SV_Target {"
                    "if(p.y<42) discard;return image.Sample(texSampler,uv); }";
                Microsoft::WRL::ComPtr<ID3DBlob> discardCode;
                Microsoft::WRL::ComPtr<ID3D11PixelShader> discardShader;
                assert(SUCCEEDED(D3DCompile(discardSource, sizeof(discardSource) - 1, nullptr, nullptr, nullptr,
                    "main", "ps_5_0", 0, 0, discardCode.GetAddressOf(), nullptr)));
                assert(SUCCEEDED(device->CreatePixelShader(discardCode->GetBufferPointer(), discardCode->GetBufferSize(),
                    nullptr, discardShader.GetAddressOf())));
                const std::array<D3D11_RECT, 2> clips {{ scissor, { 101, 40, 102, 43 } }};
                const std::array<D3D11_BLEND_OP, 3> operations {
                    D3D11_BLEND_OP_ADD, D3D11_BLEND_OP_SUBTRACT, D3D11_BLEND_OP_REV_SUBTRACT
                };
                for (unsigned discard = 0; discard < 2; ++discard)
                for (const auto &clip : clips)
                {
                    Microsoft::WRL::ComPtr<ID3D11Texture2D> reference;
                    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> referenceTarget;
                    assert(SUCCEEDED(device->CreateTexture2D(&nativeDesc, &worldData, reference.GetAddressOf())));
                    assert(SUCCEEDED(device->CreateRenderTargetView(reference.Get(), nullptr, referenceTarget.GetAddressOf())));
                    auto *overlayVertices = overlayBuffer.Get();
                    context->IASetVertexBuffers(0, 1, &overlayVertices, &stride, &zero);
                    auto *source = overlayView.Get();
                    context->PSSetShaderResources(0, 1, &source);
                    context->PSSetShader(discard ? discardShader.Get() : pixel.Get(), nullptr, 0);
                    context->RSSetScissorRects(1, &clip);
                    auto *referenceRT = referenceTarget.Get();
                    context->OMSetRenderTargets(1, &referenceRT, nullptr);
                    context->OMSetBlendState(nullptr, nullptr, UINT_MAX);
                    context->Draw(12, 0);
                    const auto nativeFragments = read(reference.Get());
                    context->OMSetRenderTargets(1, &rtv, nullptr);
                    for (unsigned mode = 0; mode < 7; ++mode)
                    {
                        const bool sourceAlpha = mode == 1 || mode == 6;
                        auto overlayBlend = alpha;
                        overlayBlend.RenderTarget[0].BlendEnable = mode != 0;
                        overlayBlend.RenderTarget[0].BlendOp = operations[mode % operations.size()];
                        overlayBlend.RenderTarget[0].SrcBlend = sourceAlpha ? D3D11_BLEND_SRC_ALPHA : D3D11_BLEND_ONE;
                        overlayBlend.RenderTarget[0].DestBlend = sourceAlpha || mode == 5
                            ? D3D11_BLEND_INV_SRC_ALPHA : D3D11_BLEND_ONE;
                        if (mode == 4) overlayBlend.RenderTarget[0].RenderTargetWriteMask
                            = D3D11_COLOR_WRITE_ENABLE_RED | D3D11_COLOR_WRITE_ENABLE_BLUE;
                        Microsoft::WRL::ComPtr<ID3D11BlendState> overlayState;
                        assert(SUCCEEDED(device->CreateBlendState(&overlayBlend, overlayState.GetAddressOf())));
                        context->RSSetScissorRects(1, &scissor);
                        context->PSSetShader(pixel.Get(), nullptr, 0);
                        context->PSSetShaderResources(0, 1, &srv);
                        context->OMSetBlendState(blend.Get(), blendFactor.data(), UINT_MAX);
                        assert(renderer.Begin(context.Get()) == S_OK);
                        assert(renderer.Replay(context.Get(), 6, 0) == S_OK);
                        context->RSSetScissorRects(1, &clip);
                        context->PSSetShader(discard ? discardShader.Get() : pixel.Get(), nullptr, 0);
                        context->PSSetShaderResources(0, 1, &source);
                        context->PSSetShaderResources(1, 1, &srv);
                        context->OMSetBlendState(overlayState.Get(), blendFactor.data(), UINT_MAX);
                        const auto originalState = MGS1HUDDraw::Snapshot(context.Get(), 12, 0);
                        assert(renderer.ReplayNative(context.Get(), 12, 0) == S_OK);
                        assert(MGS1HUDDraw::Snapshot(context.Get(), 12, 0) == originalState);
                        checkState(overlayState.Get(), blendFactor);
                        Microsoft::WRL::ComPtr<ID3D11GeometryShader> restoredGeometry;
                        context->GSGetShader(restoredGeometry.GetAddressOf(), nullptr, nullptr);
                        assert(!restoredGeometry);
                        assert(read(native.Get()) == world);
                        const auto composited = read(renderer.HighTexture());
                        unsigned covered = 0;
                        for (unsigned y = 0; y < height * Scale; ++y)
                            for (unsigned x = 0; x < 1280; ++x)
                            {
                                const auto lowIndex = (y / Scale) * 640 + x / Scale;
                                const uint32_t fragment = nativeFragments[lowIndex];
                                uint32_t expected = high[y * 1280 + x];
                                if (fragment != world[lowIndex])
                                {
                                    ++covered;
                                    for (unsigned repetition = 0; repetition < 2; ++repetition)
                                        for (unsigned channel = 0; channel < 4; ++channel)
                                        {
                                            if (!(overlayBlend.RenderTarget[0].RenderTargetWriteMask & (1u << channel))) continue;
                                            const unsigned shift = channel * 8;
                                            const float src = static_cast<float>((fragment >> shift) & 255);
                                            const float dst = static_cast<float>((expected >> shift) & 255);
                                            const float alpha = static_cast<float>(fragment >> 24) / 255;
                                            float value = src;
                                            if (mode && channel < 3)
                                            {
                                                const float left = src * (sourceAlpha ? alpha : 1);
                                                const float right = dst * (sourceAlpha || mode == 5 ? 1 - alpha : 1);
                                                const auto operation = overlayBlend.RenderTarget[0].BlendOp;
                                                value = operation == D3D11_BLEND_OP_ADD ? left + right
                                                    : operation == D3D11_BLEND_OP_SUBTRACT ? left - right : right - left;
                                            }
                                            const auto byte = static_cast<unsigned>(std::round(std::clamp(value, 0.0f, 255.0f)));
                                            expected = (expected & ~(255u << shift)) | (byte << shift);
                                        }
                                }
                                const auto actual = composited[y * 1280 + x];
                                for (unsigned channel = 0; channel < 4; ++channel)
                                {
                                    if (std::abs(static_cast<int>((actual >> (8 * channel)) & 255)
                                        - static_cast<int>((expected >> (8 * channel)) & 255)) > 1)
                                        std::cerr << "Native composite mismatch: height=" << height << " discard=" << discard
                                            << " clip=" << clip.left << ',' << clip.right << " mode=" << mode << " xy=" << x << ',' << y
                                            << " actual=" << std::hex << actual << " expected=" << expected
                                            << " fragment=" << fragment << std::dec << '\n';
                                    assert(std::abs(static_cast<int>((actual >> (8 * channel)) & 255)
                                        - static_cast<int>((expected >> (8 * channel)) & 255)) <= 1);
                                }
                                if (fragment == world[lowIndex]) assert(actual == expected);
                            }
                        assert(covered == (clip.left == 0 ? (discard ? 64u : 128u) : (discard ? 16u : 48u)));
                        if (mode == 6 && !discard && clip.left == 0)
                        {
                            context->PSSetShader(pixel.Get(), nullptr, 0);
                            context->PSSetShaderResources(0, 1, &srv);
                            context->OMSetBlendState(blend.Get(), blendFactor.data(), UINT_MAX);
                            assert(renderer.Replay(context.Get(), 6, 0) == S_OK);
                            const auto laterHUD = read(renderer.HighTexture());
                            for (unsigned y = 0; y < height * Scale; ++y)
                                for (unsigned x = 0; x < 1280; ++x)
                                {
                                    const auto background = composited[y * 1280 + x];
                                    const auto actual = laterHUD[y * 1280 + x];
                                    if (x >= 400 && x < 409 && y >= 160 && y < 176)
                                    {
                                        const auto color = colors[(x - 400) / 3];
                                        for (unsigned channel = 0; channel < 3; ++channel)
                                        {
                                            const int expected = ((((color >> (8 * channel)) & 255) * 128)
                                                + (((background >> (8 * channel)) & 255) * 127) + 127) / 255;
                                            assert(std::abs(static_cast<int>((actual >> (8 * channel)) & 255) - expected) <= 1);
                                        }
                                        assert((actual >> 24) == 128);
                                    }
                                    else assert(actual == background);
                                }
                        }
                    }
                }
                context->RSSetScissorRects(1, &scissor);
                context->PSSetShader(pixel.Get(), nullptr, 0);
                context->PSSetShaderResources(0, 1, &srv);
                context->OMSetBlendState(blend.Get(), blendFactor.data(), UINT_MAX);
                auto *originalVertices = glyphBuffer.Get();
                context->IASetVertexBuffers(0, 1, &originalVertices, &stride, &zero);
                assert(renderer.Begin(context.Get()) == S_OK);
                assert(renderer.Replay(context.Get(), 6, 0) == S_OK);
                assert(read(renderer.HighTexture()) == high);
                std::cout << "SD interleaved world WARP (" << height << " lines): 28 overlap/clip/discard/blend cases;"
                    " native coverage, zero-alpha writes, sharp HUD preservation and unchanged native target/state passed.\n";
            }
            if (height == 240)
            {
                const D3D11_RECT activeClip { 0, 0, 320, 224 };
                context->RSSetScissorRects(1, &activeClip);
                const auto clippedBefore = MGS1HUDDraw::Snapshot(context.Get(), 6, 0);
                assert(renderer.Begin(context.Get()) == S_OK);
                assert(renderer.Replay(context.Get(), 6, 0) == S_OK);
                assert(MGS1HUDDraw::Snapshot(context.Get(), 6, 0) == clippedBefore);
                assert(read(renderer.HighTexture()) == high);
                context->RSSetScissorRects(1, &scissor);
                const D3D11_VIEWPORT wrongViewport { 0, 0, 320, 256, 0, 1 };
                context->RSSetViewports(1, &wrongViewport);
                assert(renderer.Replay(context.Get(), 6, 0) == S_FALSE);
                assert(renderer.ReplayNative(context.Get(), 6, 0) == S_FALSE);
                context->RSSetViewports(1, &viewport);
                assert(renderer.Initialize(device.Get(), &D3DCompile, 224) == E_INVALIDARG);
                assert(renderer.Active() && renderer.NativeHeight() == 240);
            }
            context->Draw(6, 0);
            const auto low = read(native.Get());
            unsigned lowGreen = 0;
            for (unsigned y = 40; y < 44; ++y)
                for (unsigned x = 100; x < 103; ++x) lowGreen += ((low[y * 640 + x] >> 8) & 255) >= 128;
            assert(lowGreen == 0);
            auto resolveDesc = nativeDesc;
            resolveDesc.Width = 320; resolveDesc.Height = height;
            resolveDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
            Microsoft::WRL::ComPtr<ID3D11Texture2D> intermediate;
            Microsoft::WRL::ComPtr<ID3D11RenderTargetView> intermediateTarget;
            assert(SUCCEEDED(device->CreateTexture2D(&resolveDesc, nullptr, intermediate.GetAddressOf())));
            assert(SUCCEEDED(device->CreateRenderTargetView(intermediate.Get(), nullptr, intermediateTarget.GetAddressOf())));
            const Quad quad {{ { 0, 0, 0, 0 }, { 320, 0, .5f, 0 },
                { 0, static_cast<float>(height), 0, .5f }, { 320, static_cast<float>(height), .5f, .5f } }};
            D3D11_BUFFER_DESC quadDesc {};
            quadDesc.ByteWidth = sizeof(quad); quadDesc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
            const D3D11_SUBRESOURCE_DATA quadData { quad.data(), 0, 0 };
            Microsoft::WRL::ComPtr<ID3D11Buffer> quadBuffer;
            assert(SUCCEEDED(device->CreateBuffer(&quadDesc, &quadData, quadBuffer.GetAddressOf())));
            QuadUploads archive;
            archive.Record(quadBuffer.Get(), quad.data());
            assert(archive.Find(quadBuffer.Get()) && archive.Find(quadBuffer.Get())->at(3).U == .5f);
            rtv = intermediateTarget.Get();
            vb = quadBuffer.Get();
            srv = nativeView.Get();
            context->OMSetRenderTargets(1, &rtv, nullptr);
            context->OMSetBlendState(nullptr, nullptr, UINT_MAX);
            context->IASetVertexBuffers(0, 1, &vb, &stride, &zero);
            context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
            context->PSSetShaderResources(0, 1, &srv);
            const auto resolveBefore = MGS1HUDDraw::Snapshot(context.Get(), 4, 0);
            assert(renderer.Resolve(context.Get(), 0, *archive.Find(quadBuffer.Get())) == S_OK);
            assert(renderer.PresentationSource() == intermediate.Get());
            assert(MGS1HUDDraw::Snapshot(context.Get(), 4, 0) == resolveBefore);
            const std::array<float, 4> defaultFactor { 1, 1, 1, 1 };
            checkState(nullptr, defaultFactor);
            Microsoft::WRL::ComPtr<ID3D11Resource> resolvedResource;
            renderer.PresentationView()->GetResource(resolvedResource.GetAddressOf());
            Microsoft::WRL::ComPtr<ID3D11Texture2D> resolvedTexture;
            assert(SUCCEEDED(resolvedResource.As(&resolvedTexture)));
            const auto resolved = read(resolvedTexture.Get());
            for (size_t index = 0; index < high.size(); ++index)
                assert(resolved[index] == ((high[index] & 0xFF00FF00)
                    | ((high[index] & 255) << 16) | ((high[index] >> 16) & 255)));
            Quad invalid = quad;
            invalid[3].U = 1;
            assert(renderer.Resolve(context.Get(), 0, invalid) == S_FALSE);
            assert(renderer.LastError() == "resolve quad UV is outside the reconstructed region or contains non-finite coordinates");
            assert(MGS1HUDDraw::Snapshot(context.Get(), 4, 0) == resolveBefore);
            checkState(nullptr, defaultFactor);
            context->OMSetBlendState(blend.Get(), blendFactor.data(), UINT_MAX);
            const auto blendedResolveBefore = MGS1HUDDraw::Snapshot(context.Get(), 4, 0);
            assert(renderer.Resolve(context.Get(), 0, quad) == S_FALSE);
            assert(renderer.LastError().find("unsupported resolve blend: enabled=1") == 0);
            assert(renderer.LastError().find("write_mask=15") != std::string::npos);
            assert(MGS1HUDDraw::Snapshot(context.Get(), 4, 0) == blendedResolveBefore);
            checkState(blend.Get(), blendFactor);
            context->OMSetBlendState(nullptr, nullptr, UINT_MAX);
            D3D11_TEXTURE2D_DESC resolveDepthDesc = resolveDesc;
            resolveDepthDesc.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
            resolveDepthDesc.BindFlags = D3D11_BIND_DEPTH_STENCIL;
            Microsoft::WRL::ComPtr<ID3D11Texture2D> resolveDepthTexture;
            Microsoft::WRL::ComPtr<ID3D11DepthStencilView> resolveDepthView;
            assert(SUCCEEDED(device->CreateTexture2D(&resolveDepthDesc, nullptr, resolveDepthTexture.GetAddressOf())));
            assert(SUCCEEDED(device->CreateDepthStencilView(resolveDepthTexture.Get(), nullptr, resolveDepthView.GetAddressOf())));
            context->ClearDepthStencilView(resolveDepthView.Get(), D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, .25f, 9);
            const auto depthPixels = read(resolveDepthTexture.Get());
            context->OMSetRenderTargets(1, &rtv, resolveDepthView.Get());
            const auto attachedDepthBefore = MGS1HUDDraw::Snapshot(context.Get(), 4, 0);
            assert(renderer.Resolve(context.Get(), 0, quad) == S_OK);
            assert(read(resolvedTexture.Get()) == resolved);
            assert(read(resolveDepthTexture.Get()) == depthPixels);
            assert(MGS1HUDDraw::Snapshot(context.Get(), 4, 0) == attachedDepthBefore);
            checkState(nullptr, defaultFactor);
            auto alwaysDesc = depthDesc;
            alwaysDesc.DepthEnable = TRUE;
            alwaysDesc.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
            Microsoft::WRL::ComPtr<ID3D11DepthStencilState> alwaysDepth;
            assert(SUCCEEDED(device->CreateDepthStencilState(&alwaysDesc, alwaysDepth.GetAddressOf())));
            context->OMSetDepthStencilState(alwaysDepth.Get(), 23);
            const auto alwaysBefore = MGS1HUDDraw::Snapshot(context.Get(), 4, 0);
            assert(renderer.Resolve(context.Get(), 0, quad) == S_OK);
            assert(read(resolvedTexture.Get()) == resolved);
            assert(read(resolveDepthTexture.Get()) == depthPixels);
            assert(MGS1HUDDraw::Snapshot(context.Get(), 4, 0) == alwaysBefore);
            auto testedDesc = alwaysDesc;
            testedDesc.DepthFunc = D3D11_COMPARISON_LESS;
            Microsoft::WRL::ComPtr<ID3D11DepthStencilState> testedDepth;
            assert(SUCCEEDED(device->CreateDepthStencilState(&testedDesc, testedDepth.GetAddressOf())));
            context->OMSetDepthStencilState(testedDepth.Get(), 29);
            const auto testedBefore = MGS1HUDDraw::Snapshot(context.Get(), 4, 0);
            assert(renderer.Resolve(context.Get(), 0, quad) == S_FALSE);
            assert(renderer.LastError().find("resolve depth/stencil can reject fragments:") == 0);
            assert(MGS1HUDDraw::Snapshot(context.Get(), 4, 0) == testedBefore);
            context->OMSetDepthStencilState(nullptr, 0);
            assert(renderer.Resolve(context.Get(), 0, quad) == S_FALSE);
            auto stencilDesc = depthDesc;
            stencilDesc.StencilEnable = TRUE;
            stencilDesc.StencilReadMask = stencilDesc.StencilWriteMask = 255;
            stencilDesc.FrontFace = stencilDesc.BackFace = {
                D3D11_STENCIL_OP_KEEP, D3D11_STENCIL_OP_KEEP, D3D11_STENCIL_OP_KEEP, D3D11_COMPARISON_EQUAL };
            Microsoft::WRL::ComPtr<ID3D11DepthStencilState> testedStencil;
            assert(SUCCEEDED(device->CreateDepthStencilState(&stencilDesc, testedStencil.GetAddressOf())));
            context->OMSetDepthStencilState(testedStencil.Get(), 9);
            const auto stencilBefore = MGS1HUDDraw::Snapshot(context.Get(), 4, 0);
            assert(renderer.Resolve(context.Get(), 0, quad) == S_FALSE);
            assert(MGS1HUDDraw::Snapshot(context.Get(), 4, 0) == stencilBefore);
            assert(read(resolveDepthTexture.Get()) == depthPixels);
            context->OMSetRenderTargets(1, &rtv, nullptr);
            context->OMSetDepthStencilState(depth.Get(), 17);
            std::cout << "SD resolve attached-depth WARP: disabled/ALWAYS depth produces identical color and leaves depth/stencil exact;"
                " LESS/default depth and stencil testing rejected; bindings restored.\n";
            renderer.ForgetPresentation();
            assert(!renderer.PresentationSource());
            Scenes scenes;
            auto bindNative = [&](ID3D11RenderTargetView *target) {
                context->OMSetRenderTargets(1, &target, nullptr);
                context->IASetVertexBuffers(0, 1, glyphBuffer.GetAddressOf(), &stride, &zero);
                context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
                auto *view = imageView.Get();
                context->PSSetShaderResources(0, 1, &view);
                context->OMSetBlendState(blend.Get(), blendFactor.data(), UINT_MAX);
            };
            bindNative(nativeTarget.Get());
            auto &firstScene = scenes.Select(native.Get());
            assert(SUCCEEDED(firstScene.Initialize(device.Get(), &D3DCompile, height)));
            assert(firstScene.Begin(context.Get()) == S_OK);
            assert(firstScene.Replay(context.Get(), 6, 0) == S_OK);
            const auto firstPixels = read(firstScene.HighTexture());
            scenes.EndSubmission();
            assert(!scenes.Native() && scenes.FindSource(native.Get()) == &firstScene);
            Microsoft::WRL::ComPtr<ID3D11Texture2D> secondNative;
            Microsoft::WRL::ComPtr<ID3D11RenderTargetView> secondTarget;
            Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> secondView;
            assert(SUCCEEDED(device->CreateTexture2D(&nativeDesc, &worldData, secondNative.GetAddressOf())));
            assert(SUCCEEDED(device->CreateRenderTargetView(secondNative.Get(), nullptr, secondTarget.GetAddressOf())));
            assert(SUCCEEDED(device->CreateShaderResourceView(secondNative.Get(), nullptr, secondView.GetAddressOf())));
            bindNative(secondTarget.Get());
            auto &secondScene = scenes.Select(secondNative.Get());
            assert(SUCCEEDED(secondScene.Initialize(device.Get(), &D3DCompile, height)));
            assert(secondScene.Begin(context.Get()) == S_OK);
            assert(secondScene.Replay(context.Get(), 6, 0) == S_OK);
            assert(scenes.Native() == &secondScene);
            assert(scenes.FindSource(native.Get()) == &firstScene);
            assert(read(firstScene.HighTexture()) == firstPixels);
            Microsoft::WRL::ComPtr<ID3D11Texture2D> thirdNative;
            Microsoft::WRL::ComPtr<ID3D11RenderTargetView> thirdTarget;
            Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> thirdView;
            assert(SUCCEEDED(device->CreateTexture2D(&nativeDesc, &worldData, thirdNative.GetAddressOf())));
            assert(SUCCEEDED(device->CreateRenderTargetView(thirdNative.Get(), nullptr, thirdTarget.GetAddressOf())));
            assert(SUCCEEDED(device->CreateShaderResourceView(thirdNative.Get(), nullptr, thirdView.GetAddressOf())));
            scenes.EndSubmission();
            bindNative(thirdTarget.Get());
            auto &thirdScene = scenes.Select(thirdNative.Get());
            assert(SUCCEEDED(thirdScene.Initialize(device.Get(), &D3DCompile, height)));
            assert(thirdScene.Begin(context.Get()) == S_OK);
            assert(thirdScene.Replay(context.Get(), 6, 0) == S_OK);
            assert(scenes.Native() == &thirdScene);
            assert(scenes.FindSource(native.Get()) == &firstScene);
            assert(scenes.FindSource(secondNative.Get()) == &secondScene);
            assert(read(firstScene.HighTexture()) == firstPixels);
            auto bindResolve = [&](ID3D11ShaderResourceView *view) {
                auto *target = intermediateTarget.Get();
                context->OMSetRenderTargets(1, &target, nullptr);
                context->OMSetBlendState(nullptr, nullptr, UINT_MAX);
                context->IASetVertexBuffers(0, 1, quadBuffer.GetAddressOf(), &stride, &zero);
                context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
                context->PSSetShaderResources(0, 1, &view);
            };
            bindResolve(nativeView.Get());
            assert(firstScene.Resolve(context.Get(), 0, quad) == S_OK);
            scenes.Resolved(intermediate.Get(), firstScene);
            assert(scenes.FindPresentation(intermediate.Get()) == &firstScene);
            Microsoft::WRL::ComPtr<ID3D11Resource> previousResolvedResource;
            firstScene.PresentationView()->GetResource(previousResolvedResource.GetAddressOf());
            Microsoft::WRL::ComPtr<ID3D11Texture2D> previousResolvedTexture;
            assert(SUCCEEDED(previousResolvedResource.As(&previousResolvedTexture)));
            const auto previousResolvedPixels = read(previousResolvedTexture.Get());
            for (size_t index = 0; index < firstPixels.size(); ++index)
                assert(previousResolvedPixels[index] == ((firstPixels[index] & 0xFF00FF00)
                    | ((firstPixels[index] & 255) << 16) | ((firstPixels[index] >> 16) & 255)));
            Microsoft::WRL::ComPtr<ID3D11Texture2D> delayedIntermediate;
            assert(SUCCEEDED(device->CreateTexture2D(&resolveDesc, nullptr, delayedIntermediate.GetAddressOf())));
            context->CopyResource(delayedIntermediate.Get(), intermediate.Get());
            scenes.Copied(delayedIntermediate.Get(), intermediate.Get());
            assert(scenes.FindPresentation(delayedIntermediate.Get()) == &firstScene);
            assert(firstScene.Resolve(context.Get(), 0, quad) == S_OK);
            assert(scenes.FindPresentation(delayedIntermediate.Get()) == &firstScene);
            bindResolve(secondView.Get());
            assert(secondScene.Resolve(context.Get(), 0, quad) == S_OK);
            scenes.Resolved(intermediate.Get(), secondScene);
            assert(scenes.FindPresentation(intermediate.Get()) == &secondScene);
            assert(scenes.FindPresentation(delayedIntermediate.Get()) == &firstScene);
            scenes.EndSubmission();
            assert(!scenes.Native() && scenes.FindSource(secondNative.Get()) == &secondScene);
            scenes.Written(native.Get());
            assert(!scenes.FindSource(native.Get()) && !scenes.FindPresentation(delayedIntermediate.Get()));
            assert(scenes.FindPresentation(intermediate.Get()) == &secondScene);
            auto *firstTexture = firstScene.HighTexture();
            assert(&scenes.Select(native.Get()) == &firstScene);
            assert(SUCCEEDED(firstScene.Initialize(device.Get(), &D3DCompile, height)));
            assert(firstScene.HighTexture() == firstTexture);
            scenes.EndSubmission();
            scenes.Written(intermediate.Get());
            assert(!scenes.FindPresentation(intermediate.Get()) && scenes.FindSource(secondNative.Get()) == &secondScene);
            const std::array<ID3D11Texture2D *, 3> nativeCycle { native.Get(), secondNative.Get(), thirdNative.Get() };
            const std::array<ID3D11RenderTargetView *, 3> targetCycle { nativeTarget.Get(), secondTarget.Get(), thirdTarget.Get() };
            const std::array<ID3D11ShaderResourceView *, 3> viewCycle { nativeView.Get(), secondView.Get(), thirdView.Get() };
            const std::array<Renderer *, 3> sceneCycle { &firstScene, &secondScene, &thirdScene };
            const std::array<ID3D11Texture2D *, 3> highCycle {
                firstScene.HighTexture(), secondScene.HighTexture(), thirdScene.HighTexture() };
            for (unsigned frame = 0; frame < 6; ++frame)
            {
                const unsigned current = frame % 3, worldTarget = (current + 1) % 3, previous = (current + 2) % 3;
                scenes.EndSubmission();
                scenes.Written(nativeCycle[worldTarget]);
                assert(!scenes.FindSource(nativeCycle[worldTarget]));
                bindNative(targetCycle[current]);
                auto &currentScene = scenes.Select(nativeCycle[current]);
                assert(&currentScene == sceneCycle[current]);
                assert(SUCCEEDED(currentScene.Initialize(device.Get(), &D3DCompile, height)));
                assert(currentScene.HighTexture() == highCycle[current]);
                assert(currentScene.Begin(context.Get()) == S_OK);
                assert(currentScene.Replay(context.Get(), 6, 0) == S_OK);
                auto *previousScene = scenes.FindSource(nativeCycle[previous]);
                assert(previousScene == sceneCycle[previous]);
                bindResolve(viewCycle[previous]);
                const auto previousBefore = MGS1HUDDraw::Snapshot(context.Get(), 4, 0);
                assert(previousScene->Resolve(context.Get(), 0, quad) == S_OK);
                scenes.Resolved(intermediate.Get(), *previousScene);
                assert(scenes.FindPresentation(intermediate.Get()) == previousScene);
                assert(MGS1HUDDraw::Snapshot(context.Get(), 4, 0) == previousBefore);
                Microsoft::WRL::ComPtr<ID3D11Resource> previousResource;
                previousScene->PresentationView()->GetResource(previousResource.GetAddressOf());
                Microsoft::WRL::ComPtr<ID3D11Texture2D> previousTexture;
                assert(SUCCEEDED(previousResource.As(&previousTexture)));
                const auto previousColor = read(previousScene->HighTexture());
                const auto previousBGRA = read(previousTexture.Get());
                for (size_t i = 0; i < previousColor.size(); ++i)
                    assert(previousBGRA[i] == ((previousColor[i] & 0xFF00FF00)
                        | ((previousColor[i] & 255) << 16) | ((previousColor[i] >> 16) & 255)));
            }
            std::cout << "SD mosaic WARP: six three-texture rotations retain the previous HUD scene;"
                " exact delayed BGRA resolve, selective world-write invalidation and allocation reuse passed.\n";
            bindNative(nativeTarget.Get());
            assert(firstScene.Begin(context.Get()) == S_OK);
            assert(firstScene.Replay(context.Get(), 6, 0) == S_OK);
            bindResolve(nativeView.Get());
            assert(firstScene.Resolve(context.Get(), 0, quad) == S_OK);
            scenes.Resolved(intermediate.Get(), firstScene);
            scenes.Copied(delayedIntermediate.Get(), intermediate.Get());
            Microsoft::WRL::ComPtr<ID3D11Texture2D> fourthNative;
            assert(SUCCEEDED(device->CreateTexture2D(&nativeDesc, &worldData, fourthNative.GetAddressOf())));
            scenes.EndSubmission();
            auto &fourthScene = scenes.Select(fourthNative.Get());
            assert(scenes.Native() == &fourthScene);
            assert(!scenes.FindSource(native.Get()));
            assert(!scenes.FindPresentation(intermediate.Get()));
            assert(!scenes.FindPresentation(delayedIntermediate.Get()));
            assert(scenes.FindSource(secondNative.Get()) == &secondScene);
            assert(scenes.FindSource(thirdNative.Get()) == &thirdScene);
            scenes.EndSubmission();
            std::cout << "SD scene cache WARP: a fourth native texture evicts only the oldest owner and its presentation aliases.\n";
            const std::string centeredVS =
                "struct V { float4 p:SV_Position; float2 uv:TEXCOORD0; };"
                "V main(float2 p:POSITION,float2 uv:TEXCOORD0) { V v;"
                "v.p=float4(p.x/160,-p.y/" + std::to_string(height / 2) + ",0,1);v.uv=uv;return v; }";
            Microsoft::WRL::ComPtr<ID3DBlob> centeredCode;
            Microsoft::WRL::ComPtr<ID3D11VertexShader> centeredShader;
            assert(SUCCEEDED(D3DCompile(centeredVS.data(), centeredVS.size(), nullptr, nullptr, nullptr,
                "main", "vs_5_0", 0, 0, centeredCode.GetAddressOf(), nullptr)));
            assert(SUCCEEDED(device->CreateVertexShader(centeredCode->GetBufferPointer(), centeredCode->GetBufferSize(),
                nullptr, centeredShader.GetAddressOf())));
            const float halfHeight = height / 2.0f;
            const Quad centeredQuad {{ { -160, -halfHeight, 0, 0 }, { 160, -halfHeight, .5f, 0 },
                { -160, halfHeight, 0, .5f }, { 160, halfHeight, .5f, .5f } }};
            bindResolve(nativeView.Get());
            context->VSSetShader(centeredShader.Get(), nullptr, 0);
            const auto centeredBefore = MGS1HUDDraw::Snapshot(context.Get(), 4, 0);
            assert(renderer.Resolve(context.Get(), 0, centeredQuad) == S_OK);
            assert(renderer.LastError().empty());
            assert(MGS1HUDDraw::Snapshot(context.Get(), 4, 0) == centeredBefore);
            assert(read(resolvedTexture.Get()) == resolved);
            std::cout << "SD alternating-target WARP: previous native scene survives submission and current-scene replay;"
                " delayed resolve/copy ownership and selective write invalidation passed.\n";
            if (deferredMode)
            {
                for (BOOL restoreDeferred : { FALSE, TRUE })
                for (BOOL restoreImmediate : { FALSE, TRUE })
                {
                    context->ClearState();
                    context->UpdateSubresource(native.Get(), 0, nullptr, world.data(), nativeDesc.Width * 4, 0);
                    context->RSSetViewports(1, &viewport);
                    context->RSSetScissorRects(1, &scissor);
                    context->RSSetState(rasterizer.Get());
                    context->IASetInputLayout(layout.Get());
                    context->VSSetShader(vertex.Get(), nullptr, 0);
                    context->PSSetShader(pixel.Get(), nullptr, 0);
                    context->PSSetSamplers(0, 1, &ss);
                    context->OMSetDepthStencilState(depth.Get(), 17);
                    bindNative(nativeTarget.Get());
                    assert(renderer.Begin(context.Get()) == S_OK);
                    assert(renderer.Replay(context.Get(), 6, 0) == S_OK);
                    context->Draw(6, 0);
                    bindResolve(nativeView.Get());
                    assert(renderer.Resolve(context.Get(), 0, quad) == S_OK);
                    context->Draw(4, 0);
                    const auto recorded = MGS1HUDDraw::Snapshot(context.Get(), 4, 0);
                    Microsoft::WRL::ComPtr<ID3D11CommandList> commands;
                    assert(SUCCEEDED(context->FinishCommandList(restoreDeferred, commands.GetAddressOf())));
                    if (restoreDeferred) assert(MGS1HUDDraw::Snapshot(context.Get(), 4, 0) == recorded);
                    else assert(MGS1HUDDraw::Snapshot(context.Get(), 4, 0).at("target_slot_0").is_null());
                    immediate->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_LINELIST);
                    const auto executionBefore = MGS1HUDDraw::Snapshot(immediate.Get(), 4, 0);
                    immediate->ExecuteCommandList(commands.Get(), restoreImmediate);
                    if (restoreImmediate) assert(MGS1HUDDraw::Snapshot(immediate.Get(), 4, 0) == executionBefore);
                    else assert(MGS1HUDDraw::Snapshot(immediate.Get(), 4, 0).at("topology")
                        == D3D11_PRIMITIVE_TOPOLOGY_UNDEFINED);
                    assert(read(native.Get()) == low);
                    assert(read(renderer.HighTexture()) == high);
                    assert(read(resolvedTexture.Get()) == resolved);
                }
                std::cout << "SD deferred WARP: complete frames execute with exact native/sharp/resolve pixels;"
                    " all FinishCommandList/ExecuteCommandList state-restoration combinations passed.\n";
            }
            context->ClearState();
            assert(renderer.Begin(deferred.Get()) == S_FALSE);
            assert(!renderer.Active());
            context->ClearState();
            execute();
            std::cout << "SD density WARP (" << height << " lines): all " << 1280 * height * Scale
                << " seeded world pixels exact; 48 recovered green HUD pixels versus 0 in SD;"
                " destination blending, BGRA resolve and pipeline restoration passed.\n";
        }
        context = immediate;
#ifdef HUD_D3D_DEBUG_TEST
        const auto errors = debugQueue->GetNumStoredMessagesAllowedByRetrievalFilter();
        for (UINT64 i = 0; i < errors; ++i)
        {
            SIZE_T bytes = 0;
            assert(SUCCEEDED(debugQueue->GetMessage(i, nullptr, &bytes)));
            std::vector<std::max_align_t> storage((bytes + sizeof(std::max_align_t) - 1) / sizeof(std::max_align_t));
            auto *message = reinterpret_cast<D3D11_MESSAGE *>(storage.data());
            assert(SUCCEEDED(debugQueue->GetMessage(i, message, &bytes)));
            std::cerr << "D3D11 debug error " << message->ID << ": " << message->pDescription << '\n';
        }
        assert(debugQueue->GetNumMessagesDiscardedByMessageCountLimit() == 0);
        assert(errors == 0);
        std::cout << "HUD WARP debug layer: no corruption/error messages.\n";
#endif
    }
}
#endif

static void TestRegionalBounds()
{
    using namespace MGS1HUDRadar;
    assert(MGS1HUDCommon::HorizontalScale(7, 4, 3) == .75);
    assert(MGS1HUDCommon::HorizontalScale(7, 8, 3) == .75);
    assert(MGS1HUDCommon::HorizontalScale(3, 4, 3) == .75);
    assert(MGS1HUDCommon::HorizontalScale(3, 8, 3) == .375);
    for (unsigned mode : { 0u, 3u, 7u })
    {
        assert(MGS1HUDCommon::HorizontalScale(mode, 0, 3) == 0);
        assert(MGS1HUDCommon::HorizontalScale(mode, 4, 0) == 0);
    }
    assert(MGS1HUDCommon::HorizontalScale(0, 4, 3) == 0);
    assert(MGS1HUDCommon::HorizontalScale(3, 3, 3) == 0);
    assert(MGS1HUDCommon::HorizontalScale(3, 3, 4) == 0);
    for (int origin : { 0, 320 })
    for (unsigned height : { 224u, 240u, 256u })
    {
        const uint32_t bottom = 0xE4000000u + MGS1HUDCommon::FramebufferBottom(height, origin);
        assert(MGS1HUDCommon::FramebufferHeight(bottom, origin) == height);
        assert(!MGS1HUDCommon::FramebufferHeight(bottom - 1, origin));
        assert(!MGS1HUDCommon::FramebufferHeight(0xE4000000u + MGS1HUDCommon::FramebufferBottom(height - 1, origin), origin));
        Tracker radar;
        assert(radar.Accept({ 0x62181800u, 0xFFE6FFDEu, 0x00340045u }, 0xE30040EBu + origin,
            0xE4010D2Fu + origin, 0xE501510Du + origin, origin) == Part::Interior);
        for (auto command : { 0xE3000000u + origin, bottom, 0xE5000000u + origin,
            0xE100021Fu, 0xE2000000u, 0xE6000000u })
            assert(radar.Accept({ command, 0, 0 }, 0, 0, 0, origin) == Part::None);
        for (const auto &packet : std::array<std::array<uint32_t, 3>, 4> {{
            { 0x60000000u, 0x004400EAu, 0x00010046u }, { 0x60000000u, 0x000F0130u, 0x00360001u },
            { 0x60000000u, 0x000F00EAu, 0x00010046u }, { 0x60000000u, 0x000F00EAu, 0x00350001u }
        }})
            assert(radar.Accept(packet, 0xE3000000u + origin, bottom, 0xE5000000u + origin, origin) == Part::Border);
        assert(!radar.Seen);

        const auto xy = MGS1HUDCommon::XY;
        for (int left : { -20, 12, 68, 256, 280 })
        for (int yOffset : { -216, -176, -132, -44, 0 })
        {
            if (yOffset && left != 12 && left != 256) continue;
            MGS1HUDPanel::Tracker panel;
            const int top = (std::max)(0, static_cast<int>(height) - 40 + yOffset);
            const std::array<std::array<uint32_t, 4>, 6> packets {{
                { 0x62000000u, xy(left + 14, top + 1), 0x00130023u },
                { 0x60000000u, xy(left, top + 20), 0x00090033u },
                { 0x60000000u, xy(left + 49, top + 1), 0x00130002u },
                { 0x60000000u, xy(left, top), 0x0014000Eu },
                { 0x60000000u, xy(left + 4, top), 0x0001002Fu },
                { 0x64808080u, xy(left + 26, top), left > 256 ? 0x787C9800u : 0x783C8000u, 0x0014000Cu }
            }};
            for (const auto &packet : packets)
            {
                const unsigned length = packet[0] >> 24 == 0x64 ? 4 : 3;
                for (unsigned i = 0; i < length; ++i)
                    assert(panel.AcceptWord(packet[i], i, packet.data(), 0xE3000000u + origin,
                        bottom, 0xE5000000u + origin, origin)
                        == (i + 1 == length ? MGS1HUDPanel::Part::Primitive : MGS1HUDPanel::Part::None));
            }
            auto changedHeight = panel;
            auto palKeyPanel = panel;
            assert(palKeyPanel.Accept({ 0x64404040u, xy(left + 20, top + 3), 0x793DB0C0u, 0x000E0018u })
                == MGS1HUDPanel::Part::Primitive);
            auto outOfBoundsKey = panel;
            assert(outOfBoundsKey.Accept({ 0x64404040u, xy(left + 28, top + 3), 0x793DB0C0u, 0x000E0018u })
                == MGS1HUDPanel::Part::None && outOfBoundsKey.Failed);
            auto frozenPanel = panel;
            assert(frozenPanel.Accept({ 0x64404040u, xy(left + 22, top + 1), 0x78FDB080u, 0x00120014u })
                == MGS1HUDPanel::Part::Primitive);
            auto frozenBanner = std::array<uint32_t, 4> { 0x64808080u, xy(left, top + 4), 0x78FCC800u, 0x000B0038u };
            auto withoutMenuIcon = panel;
            withoutMenuIcon.Icon = false;
            assert(withoutMenuIcon.Accept(frozenBanner) == MGS1HUDPanel::Part::None && withoutMenuIcon.Failed);
            auto equippedFrozen = panel;
            assert(equippedFrozen.Accept(frozenBanner)
                == (!panel.Departing && panel.Anchor == 0 ? MGS1HUDPanel::Part::Primitive : MGS1HUDPanel::Part::None));
            for (unsigned field = 0; field < frozenBanner.size(); ++field)
            {
                auto rejected = panel;
                auto changed = frozenBanner;
                ++changed[field];
                assert(rejected.Accept(changed) == MGS1HUDPanel::Part::None && rejected.Failed);
            }
            for (unsigned field = 0; field < frozenBanner.size(); ++field)
            {
                auto rejected = frozenPanel;
                auto changed = frozenBanner;
                ++changed[field];
                assert(rejected.Accept(changed) == MGS1HUDPanel::Part::None && rejected.Failed);
            }
            assert(frozenPanel.Accept(frozenBanner)
                == MGS1HUDPanel::Part::Primitive);
            const std::array<uint32_t, 4> noUseBanner {
                0x64808080u, xy(left, top + 4), 0x78BCB000u, 0x000B0038u };
            auto equippedNoUse = panel;
            assert(equippedNoUse.Accept(noUseBanner)
                == (!panel.Departing && panel.Anchor == 320 ? MGS1HUDPanel::Part::Primitive : MGS1HUDPanel::Part::None));
            auto iconlessNoUse = panel;
            iconlessNoUse.Icon = false;
            assert(iconlessNoUse.Accept(noUseBanner) == MGS1HUDPanel::Part::None && iconlessNoUse.Failed);
            for (unsigned field = 0; field < noUseBanner.size(); ++field)
            {
                auto rejected = frozenPanel;
                auto changed = noUseBanner;
                ++changed[field];
                assert(rejected.Accept(changed) == MGS1HUDPanel::Part::None && rejected.Failed);
            }
            for (uint32_t texture : { 0x78FDB080u, 0x78BDB040u, 0x787D98C0u, 0x783D9880u,
                0x79BC80C0u, 0x79FC9840u, 0x797C8080u, 0x793C8040u, 0x793DB0C0u })
            {
                auto variant = panel;
                assert(variant.Accept({ 0x64404040u, xy(left + 13, top + 4), texture, 0x000D0028u })
                    == MGS1HUDPanel::Part::Primitive);
                auto psgPanel = panel;
                auto menuStinger = panel;
                assert(menuStinger.Accept({ 0x64808080u, xy(left + 9, top), texture, 0x000F0034u })
                    == MGS1HUDPanel::Part::Primitive);
                const auto beforeBanner = menuStinger;
                assert(menuStinger.Accept(noUseBanner) == MGS1HUDPanel::Part::Primitive);
                assert(menuStinger.Anchor == beforeBanner.Anchor && menuStinger.MenuIcon == beforeBanner.MenuIcon
                    && menuStinger.Icon == beforeBanner.Icon);
                auto raisedStinger = panel;
                assert(raisedStinger.Accept({ 0x64808080u, xy(left + 9, top - 1), texture, 0x000F0034u })
                    == MGS1HUDPanel::Part::Primitive);
                for (const auto &sprite : std::array<std::array<uint32_t, 4>, 5> {{
                    { 0x64808080u, xy(left + 10, top - 1), texture, 0x000F0034u },
                    { 0x64808080u, xy(left + 9, top - 2), texture, 0x000F0034u },
                    { 0x64808080u, xy(left + 9, top - 1), texture, 0x000F0035u },
                    { 0x64808080u, xy(left + 9, top - 1), texture, 0x00100034u },
                    { 0x64808080u, xy(left + 9, top - 1), 0x787C9800u, 0x000F0034u }
                }})
                {
                    auto rejected = panel;
                    assert(rejected.Accept(sprite) == MGS1HUDPanel::Part::None && rejected.Failed);
                }
                auto menuNikita = panel;
                assert(menuNikita.Accept({ 0x64808080u, xy(left + 14, top - 1), texture, 0x00130028u })
                    == MGS1HUDPanel::Part::Primitive);
                assert(psgPanel.Accept({ 0x64808080u, xy(left + 2, top + 2), texture, 0x000D0034u })
                    == MGS1HUDPanel::Part::Primitive);
                auto equippedPSG1 = panel;
                assert(equippedPSG1.Accept({ 0x64808080u, xy(left + 2, top + 2), 0x787C9800u, 0x000D0034u })
                    == (panel.Anchor == 320 ? MGS1HUDPanel::Part::Primitive : MGS1HUDPanel::Part::None));
                for (const auto &sprite : std::array<std::array<uint32_t, 4>, 5> {{
                    { 0x64808080u, xy(left + 3, top + 2), texture, 0x000D0034u },
                    { 0x64808080u, xy(left + 2, top + 1), texture, 0x000D0034u },
                    { 0x64808080u, xy(left + 2, top + 2), texture, 0x000D0035u },
                    { 0x64808080u, xy(left + 2, top + 2), texture, 0x000E0034u },
                    { 0x64808080u, xy(left + 2, top + 2), 0x7FFCED18u, 0x000D0034u }
                }})
                {
                    auto rejected = panel;
                    assert(rejected.Accept(sprite) == MGS1HUDPanel::Part::None && rejected.Failed);
                }
                for (const auto &sprite : std::array<std::array<uint32_t, 4>, 6> {{
                    { 0x64808080u, xy(left + 3, top + 2), 0x787C9800u, 0x000D0034u },
                    { 0x64808080u, xy(left + 2, top + 1), 0x787C9800u, 0x000D0034u },
                    { 0x64808080u, xy(left + 2, top + 2), 0x787C9801u, 0x000D0034u },
                    { 0x64808080u, xy(left + 2, top + 2), 0x783C8000u, 0x000D0034u },
                    { 0x64808080u, xy(left + 2, top + 2), 0x787C9800u, 0x000D0035u },
                    { 0x64808080u, xy(left + 2, top + 2), 0x787C9800u, 0x000E0034u }
                }})
                {
                    auto rejected = panel;
                    assert(rejected.Accept(sprite) == MGS1HUDPanel::Part::None && rejected.Failed);
                }
                for (const auto &sprite : std::array<std::array<uint32_t, 4>, 6> {{
                    { 0x64404040u, xy(left + 14, top + 4), texture, 0x000D0028u },
                    { 0x64404040u, xy(left + 13, top + 3), texture, 0x000D0028u },
                    { 0x64404040u, xy(left + 13, top + 4), 0x78FCC800u, 0x000D0028u },
                    { 0x64404040u, xy(left + 13, top + 4), 0x7FFCED18u, 0x000D0028u },
                    { 0x64404040u, xy(left + 13, top + 4), texture, 0x000D0029u },
                    { 0x64404040u, xy(left + 13, top + 4), texture, 0x000E0028u }
                }})
                {
                    auto rejected = panel;
                    assert(rejected.Accept(sprite) == MGS1HUDPanel::Part::None && rejected.Failed);
                }
            }
            auto equippedMineDetector = panel;
            assert(equippedMineDetector.Accept({ 0x64808080u, xy(left + 13, top + 4), 0x783C8000u, 0x000D0028u })
                == (panel.Anchor == 0 ? MGS1HUDPanel::Part::Primitive : MGS1HUDPanel::Part::None));
            if (panel.Anchor == 0)
                assert(equippedMineDetector.Icon && !equippedMineDetector.MenuIcon
                    && equippedMineDetector.Anchor == panel.Anchor && equippedMineDetector.Departing == panel.Departing);
            for (const auto &sprite : std::array<std::array<uint32_t, 4>, 7> {{
                { 0x64808080u, xy(left + 12, top + 4), 0x783C8000u, 0x000D0028u },
                { 0x64808080u, xy(left + 14, top + 4), 0x783C8000u, 0x000D0028u },
                { 0x64808080u, xy(left + 13, top + 3), 0x783C8000u, 0x000D0028u },
                { 0x64808080u, xy(left + 13, top + 4), 0x783C8001u, 0x000D0028u },
                { 0x64808080u, xy(left + 13, top + 4), 0x787C9800u, 0x000D0028u },
                { 0x64808080u, xy(left + 13, top + 4), 0x783C8000u, 0x000D0027u },
                { 0x64808080u, xy(left + 13, top + 4), 0x783C8000u, 0x000E0028u }
            }})
            {
                auto rejected = panel;
                assert(rejected.Accept(sprite) == MGS1HUDPanel::Part::None && rejected.Failed);
            }
            auto nikitaPanel = panel;
            auto alternateNikita = panel;
            assert(alternateNikita.Accept({ 0x64808080u, xy(left + 14, top - 1), 0x79FC9840u, 0x00130028u })
                == MGS1HUDPanel::Part::Primitive);
            for (const auto &sprite : std::array<std::array<uint32_t, 4>, 5> {{
                { 0x64808080u, xy(left + 15, top - 1), 0x79FC9840u, 0x00130028u },
                { 0x64808080u, xy(left + 14, top - 2), 0x79FC9840u, 0x00130028u },
                { 0x64808080u, xy(left + 14, top - 1), 0x78FCC800u, 0x00130028u },
                { 0x64808080u, xy(left + 14, top - 1), 0x79FC9840u, 0x00130029u },
                { 0x64808080u, xy(left + 14, top - 1), 0x79FC9840u, 0x00140028u }
            }})
            {
                auto rejected = panel;
                assert(rejected.Accept(sprite) == MGS1HUDPanel::Part::None && rejected.Failed);
            }
            assert(nikitaPanel.Accept({ 0x64808080u, xy(left + 14, top - 1), 0x793C8040u, 0x00130028u })
                == MGS1HUDPanel::Part::Primitive);
            auto equippedNikita = panel;
            assert(equippedNikita.Accept({ 0x64808080u, xy(left + 14, top - 1), 0x787C9800u, 0x00130028u })
                == (panel.Anchor == 320 ? MGS1HUDPanel::Part::Primitive : MGS1HUDPanel::Part::None));
            for (const auto &sprite : std::array<std::array<uint32_t, 4>, 3> {{
                { 0x64808080u, xy(left + 14, top - 2), 0x787C9800u, 0x00130028u },
                { 0x64808080u, xy(left + 14, top - 1), 0x787C9801u, 0x00130028u },
                { 0x64808080u, xy(left + 14, top - 1), 0x783C8000u, 0x00130028u }
            }})
            {
                auto rejected = panel;
                assert(rejected.Accept(sprite) == MGS1HUDPanel::Part::None && rejected.Failed);
            }
            for (const auto &sprite : std::array<std::array<uint32_t, 4>, 5> {{
                { 0x64808080u, xy(left + 15, top - 1), 0x793C8040u, 0x00130028u },
                { 0x64808080u, xy(left + 14, top - 2), 0x793C8040u, 0x00130028u },
                { 0x64808080u, xy(left + 14, top - 1), 0x7FFCED18u, 0x00130028u },
                { 0x64808080u, xy(left + 14, top - 1), 0x793C8040u, 0x00130029u },
                { 0x64808080u, xy(left + 14, top - 1), 0x793C8040u, 0x00140028u }
            }})
            {
                auto rejected = panel;
                assert(rejected.Accept(sprite) == MGS1HUDPanel::Part::None && rejected.Failed);
            }
            auto stingerPanel = panel;
            auto magazineFrame = panel;
            magazineFrame.Icon = false;
            magazineFrame.MenuIcon = false;
            magazineFrame.Sprites = 0;
            for (unsigned magazineSize = 1; magazineSize <= 26; ++magazineSize)
            for (uint32_t texture : { 0x7FFCE8D8u, 0x7FFCE8DCu })
            for (unsigned changedMarker = 0; changedMarker <= magazineSize; ++changedMarker)
            for (unsigned field = 0; field < 4; ++field)
            {
                if (magazineSize <= 16 && changedMarker != magazineSize) continue;
                auto magazine = magazineFrame;
                for (unsigned marker = 0; marker < magazineSize; ++marker)
                {
                    std::array<uint32_t, 4> packet { marker < 23 ? 0x64808080u : 0x64202080u,
                        xy(left + 46 - 3 * static_cast<int>(magazineSize - 1 - marker), top + 20), texture, 0x00090004u };
                    if (marker == changedMarker) ++packet[field];
                    magazine.Accept(packet);
                }
                magazine.Accept({ 0x64808080u, xy(left + 6, top + 1), 0x787C9800u, 0x000F002Cu });
                assert(magazine.Accept({ 0xE100041Fu })
                    == ((panel.Anchor == 320 || (magazineSize <= 16 && !panel.Departing))
                        && changedMarker == magazineSize ? MGS1HUDPanel::Part::Complete : MGS1HUDPanel::Part::None));
            }
            for (unsigned magazineSize = 1; magazineSize <= 26; ++magazineSize)
            for (unsigned spent = 0; spent <= magazineSize; ++spent)
            for (unsigned unavailable = 0; unavailable <= magazineSize - spent; ++unavailable)
            {
                auto magazine = magazineFrame;
                for (unsigned marker = 0; marker < magazineSize; ++marker)
                    magazine.Accept({ marker < magazineSize - unavailable ? 0x64808080u : 0x64202080u,
                        xy(left + 46 - 3 * static_cast<int>(magazineSize - 1 - marker), top + 20),
                        marker < spent ? 0x7FFCE8DCu : 0x7FFCE8D8u, 0x00090004u });
                magazine.Accept({ 0x64808080u, xy(left + 6, top + 1), 0x787C9800u, 0x000F002Cu });
                assert(magazine.Accept({ 0xE100041Fu })
                    == (panel.Anchor == 320 || (magazineSize <= 16 && !panel.Departing)
                        ? MGS1HUDPanel::Part::Complete : MGS1HUDPanel::Part::None));
                if (panel.Anchor == 320 && magazineSize > 16)
                    assert(magazine.MagazineSize == magazineSize && magazine.MagazineMarkers == magazineSize);
            }
            auto oversizedMagazine = magazineFrame;
            assert(oversizedMagazine.Accept({ 0x64808080u, xy(left - 32, top + 20), 0x7FFCE8D8u, 0x00090004u })
                == MGS1HUDPanel::Part::None && oversizedMagazine.Failed);
            auto truncatedMagazine = magazineFrame;
            truncatedMagazine.Accept({ 0x64808080u, xy(left - 29, top + 20), 0x7FFCE8D8u, 0x00090004u });
            truncatedMagazine.Accept({ 0x64808080u, xy(left + 6, top + 1), 0x787C9800u, 0x000F002Cu });
            assert(truncatedMagazine.Accept({ 0xE100041Fu }) == MGS1HUDPanel::Part::None);
            assert(stingerPanel.Accept({ 0x64808080u, xy(left + 9, top), 0x793C8040u, 0x000F0034u })
                == MGS1HUDPanel::Part::Primitive);
            auto equippedStinger = panel;
            assert(equippedStinger.Accept({ 0x64808080u, xy(left + 9, top), 0x787C9800u, 0x000F0034u })
                == (panel.Anchor == 320 ? MGS1HUDPanel::Part::Primitive : MGS1HUDPanel::Part::None));
            if (panel.Anchor == 320)
                assert(equippedStinger.Accept(noUseBanner)
                    == (!panel.Departing ? MGS1HUDPanel::Part::Primitive : MGS1HUDPanel::Part::None));
            for (const auto &sprite : std::array<std::array<uint32_t, 4>, 3> {{
                { 0x64808080u, xy(left + 10, top), 0x787C9800u, 0x000F0034u },
                { 0x64808080u, xy(left + 9, top), 0x787C9801u, 0x000F0034u },
                { 0x64808080u, xy(left + 9, top), 0x783C8000u, 0x000F0034u }
            }})
            {
                auto rejected = panel;
                assert(rejected.Accept(sprite) == MGS1HUDPanel::Part::None && rejected.Failed);
            }
            for (const auto &sprite : std::array<std::array<uint32_t, 4>, 5> {{
                { 0x64808080u, xy(left + 10, top), 0x793C8040u, 0x000F0034u },
                { 0x64808080u, xy(left + 9, top + 1), 0x793C8040u, 0x000F0034u },
                { 0x64808080u, xy(left + 9, top), 0x7FFCED18u, 0x000F0034u },
                { 0x64808080u, xy(left + 9, top), 0x793C8040u, 0x000F0035u },
                { 0x64808080u, xy(left + 9, top), 0x793C8040u, 0x00100034u }
            }})
            {
                auto rejected = panel;
                assert(rejected.Accept(sprite) == MGS1HUDPanel::Part::None && rejected.Failed);
            }
            assert(changedHeight.AcceptWord(0xE100041Fu, 0, nullptr, 0xE3000000u + origin,
                0xE4000000u + MGS1HUDCommon::FramebufferBottom(height == 256 ? 224 : 256, origin),
                0xE5000000u + origin, origin) == MGS1HUDPanel::Part::None && changedHeight.Failed);
            assert(panel.AcceptWord(0xE3000000u + origin, 0, nullptr, 0xE3000000u + origin,
                bottom, 0xE5000000u + origin, origin) == MGS1HUDPanel::Part::Complete);
            assert(panel.Top == top);
            if (!yOffset && (left == 12 || left == 256))
            {
                auto selected = panel;
                selected.Stage = 5;
                selected.SelectedEmpty = true;
                const std::array<uint32_t, 4> boundary { 0x62000000u,
                    xy(left == 256 ? 34 : 76, MGS1HUDPanel::DescriptionY(height)), 0x005000D2u };
                auto wrongBoundary = selected;
                auto wrongPacket = boundary;
                wrongPacket[1] += 1u << 16;
                assert(wrongBoundary.Accept(wrongPacket, origin) == MGS1HUDPanel::Part::None && wrongBoundary.Failed);
                assert(selected.Accept(boundary, origin) == MGS1HUDPanel::Part::Complete);
                assert(MGS1HUDPanel::DescriptionTracker::Boundary(selected.Anchor, boundary[2], 2, boundary.data(), height));
            }
        }
    }
    std::cout << "Regional drawing bounds: 224/240/256-line radar restores and calculated panel lanes pass at both origins.\n";
    Tracker tracker;
    assert(tracker.Accept({ 0x62181800u, 0xFFE6FFDEu, 0x00340045u }, 0xE30040EBu, 0xE4010D2Fu, 0xE501510Du, 0) == Part::Interior);
    assert(tracker.Accept({ 0x4048A000u, 0, 0 }, 0xE30040EBu, 0xE4010D2Fu, 0xE501510Du, 0) == Part::Interior);
    assert(tracker.Accept({ 0xE3000000u, 0, 0 }, 0, 0, 0, 0) == Part::None);
    for (auto command : { 0xE403FD3Fu, 0xE5000000u, 0xE100021Fu, 0xE2000000u, 0xE6000000u })
        assert(tracker.Accept({ command, 0, 0 }, 0, 0, 0, 0) == Part::None);
    for (const auto &packet : std::array<std::array<uint32_t, 3>, 4> {{
        { 0x60000000u, 0x004400EAu, 0x00010046u }, { 0x60000000u, 0x000F0130u, 0x00360001u },
        { 0x60000000u, 0x000F00EAu, 0x00010046u }, { 0x60000000u, 0x000F00EAu, 0x00350001u }
    }})
        assert(tracker.Accept(packet, 0xE3000000u, 0xE403FD3Fu, 0xE5000000u, 0) == Part::Border);
    assert(tracker.Accept({ 0x62000000u, 0x00D9010Eu, 0x00130023u }, 0, 0x3FD3F, 0, 0) == Part::None);
    assert(tracker.Accept({ 0x60000000u, 0x004400EAu, 0x00010046u }, 0, 0x3FD3F, 0, 0) == Part::None);
    assert(tracker.Accept({ 0x62181800u, 0xFFE6FFDEu, 0x00340045u }, 0xE300422Bu, 0xE4010E6Fu, 0xE501524Du, 320) == Part::Interior);
    assert(tracker.Accept({ 0x4048A000u, 0, 0 }, 0, 0x3FD3F, 0, 0) == Part::None);
    assert(VertexX(235 * 16, .75) == 4100);
    assert(VertexX(-34 * 16, .75, 269) == -204);
    assert(VertexX(320 * 16, .75) == 5120);
    assert(VertexX(234 * 16, 1) == 234 * 16);
    const auto clip = ClipX(235, 69, .75);
    assert(clip[0] == 256 && clip[1] == 52);
}

static void TestBars()
{
    using namespace MGS1HUDRadar;
    using BarKind = MGS1HUDBar::Kind;
    using Vertex = TestVertex;
    for (int origin : { 0, 320 })
    for (unsigned height : { 224u, 240u, 256u })
    for (unsigned frameHeight : { 6u, 7u })
    for (int y : { 28, 40 })
    for (bool baker : { false, true })
    for (unsigned width = 1; width <= 128; ++width)
    for (unsigned fill : { 0u, width / 2, width })
    {
        if (baker && (y != 40 || frameHeight != 6 || width != 24)) continue;
        using BarPart = MGS1HUDBar::Part;
        const auto xy = MGS1HUDCommon::XY;
        std::array<std::array<uint32_t, 8>, 12> packets {{
            { 0x60000000u, xy(16 + width, y), (frameHeight << 16) + 1 },
            { 0x60000000u, xy(16, y + frameHeight - 1), 0x00010000u + width },
            { 0x60000000u, xy(16, y), 0x00010000u + width },
            { 0x60000000u, xy(15, y), (frameHeight << 16) + 1 },
            { 0x62181800u, xy(16, y + 1), ((frameHeight - 2) << 16) + width },
            { 0x385FBF1Fu, xy(16, y + 1), 0x5FBF1Fu, xy(16 + fill, y + 1),
                0x5FBF1Fu, xy(16, y + frameHeight - 1), 0x5FBF1Fu, xy(16 + fill, y + frameHeight - 1) },
            { 0x62000000u, xy(19, y + 3), 0x00070020u },
            { 0x64FFFFFFu, xy(44, y + 4), 0x7FFCED42u, 0x00050006u },
            { 0x64FFFFFFu, xy(38, y + 4), 0x7FFCED90u, 0x00050006u },
            { 0x64FFFFFFu, xy(32, y + 4), 0x7FFCED66u, 0x00050006u },
            { 0x64FFFFFFu, xy(26, y + 4), 0x7FFCED18u, 0x00050006u },
            { 0x64FFFFFFu, xy(20, y + 4), 0x7FFCED48u, 0x00050006u }
        }};
        if (baker)
        {
            constexpr std::array<uint32_t, 5> textures {
                0x7FFCED66u, 0x7FFCED18u, 0x7FFCED3Cu, 0x7FFCED00u, 0x7FFCED06u };
            for (unsigned glyph = 0; glyph < textures.size(); ++glyph) packets[7 + glyph][2] = textures[glyph];
        }
        for (unsigned changed = 0; changed <= packets.size(); ++changed)
        for (unsigned field = 0; field < 8; ++field)
        {
            if (changed < packets.size() && field >= (changed == 5 ? 8u : changed >= 7 ? 4u : 3u)) continue;
            MGS1HUDBar::Tracker meryl;
            unsigned completed = 0;
            for (unsigned index = 0; index < packets.size(); ++index)
            {
                auto packet = packets[index];
                if (index == changed) ++packet[field];
                const unsigned length = index == 5 ? 8 : index >= 7 ? 4 : 3;
                for (unsigned pos = 0; pos < length; ++pos)
                    completed += meryl.AcceptWord(packet[pos], pos, packet.data(), 0xE3000000u + origin,
                        0xE4000000u + MGS1HUDCommon::FramebufferBottom(height, origin), 0xE5000000u + origin, origin) == BarPart::Complete;
            }
            assert(completed == (changed == packets.size() ? 1u : 0u));
            if (completed)
            {
                assert(meryl.Identity == (baker ? BarKind::Baker : BarKind::Meryl) && !meryl.Stage);
                assert(meryl.Accept({ 0x60000000u, xy(16 + width, 16), 0x00070001u }) == BarPart::Primitive
                    && meryl.Identity == BarKind::None);
            }
        }
        MGS1HUDBar::Tracker truncated;
        for (unsigned index = 0; index + 1 < packets.size(); ++index)
            assert(truncated.Accept(packets[index]) == BarPart::Primitive);
        assert(truncated.Accept({ 0xE100061Fu }) == BarPart::None && !truncated.Stage);
        MGS1HUDBar::Tracker damage;
        for (unsigned index = 0; index < 6; ++index) damage.Accept(packets[index]);
        const std::array<uint32_t, 8> damagePacket {
            0x600000C8u, xy(16 + fill, y + 1), ((frameHeight - 2) << 16) + width - fill };
        for (unsigned field = 0; field < 3; ++field)
        {
            auto rejected = damage;
            auto changed = damagePacket;
            ++changed[field];
            assert(rejected.Accept(changed) == BarPart::None && !rejected.Stage);
        }
        auto wrongDamageHeight = damage;
        auto changedDamageHeight = damagePacket;
        changedDamageHeight[2] += 0x10000u;
        assert(wrongDamageHeight.Accept(changedDamageHeight) == BarPart::None);
        if (fill)
        {
            auto overlap = damage;
            assert(overlap.Accept({ 0x600000C8u, xy(16 + fill - 1, y + 1),
                ((frameHeight - 2) << 16) + width - fill + 1 }) == BarPart::Primitive);
        }
        assert(damage.Accept(damagePacket) == BarPart::Primitive && damage.DamageSeen);
        auto duplicateDamage = damage;
        assert(duplicateDamage.Accept(damagePacket) == BarPart::None && !duplicateDamage.Stage);
        auto incompleteDamage = damage;
        for (unsigned index = 6; index + 1 < packets.size(); ++index)
            assert(incompleteDamage.Accept(packets[index]) == BarPart::Primitive);
        assert(incompleteDamage.Accept({ 0xE100061Fu }) == BarPart::None && !incompleteDamage.Stage);
        for (unsigned index = 6; index < packets.size(); ++index)
            assert(damage.Accept(packets[index]) == (index + 1 == packets.size() ? BarPart::Complete : BarPart::Primitive));
        assert(damage.Identity == (baker ? BarKind::Baker : BarKind::Meryl) && !damage.Stage);
        if (width == 128 && frameHeight == 6 && y == 28)
        {
            auto mixed = packets;
            const uint32_t color = 31 | ((63 + fill / 2) << 8) | ((192 + 63 * fill / 128) << 16);
            mixed[5] = { 0x38C03F1Fu, xy(16, 29), color, xy(16 + fill, 29),
                0xC03F1Fu, xy(16, 33), color, xy(16 + fill, 33) };
            MGS1HUDBar::Tracker hybrid;
            for (unsigned index = 0; index < mixed.size(); ++index)
                assert(hybrid.Accept(mixed[index]) == (index + 1 == mixed.size() ? BarPart::Complete : BarPart::Primitive));
            assert(hybrid.Identity == BarKind::Meryl);
            MGS1HUDBar::Tracker oxygenDamage;
            for (unsigned index = 0; index < 6; ++index) oxygenDamage.Accept(mixed[index]);
            assert(oxygenDamage.Identity == BarKind::None && oxygenDamage.Accept(damagePacket) == BarPart::Primitive);
            for (unsigned index = 6; index < mixed.size(); ++index)
                assert(oxygenDamage.Accept(mixed[index]) == (index + 1 == mixed.size() ? BarPart::Complete : BarPart::Primitive));
            assert(oxygenDamage.Identity == BarKind::Meryl);
        }
        for (unsigned rejectedWidth : { 0u, MGS1HUDBar::Tracker::MaxWidth + 1 })
        {
            MGS1HUDBar::Tracker rejected;
            assert(rejected.Accept({ 0x60000000u, xy(16 + rejectedWidth, y), (frameHeight << 16) + 1 })
                == BarPart::None);
            assert(rejected.Identity == BarKind::None);
        }
        std::array<Vertex, 2> vertices {{
            { 16 * 16, static_cast<short>(y * 16), 1, 2, 3, 4, 5 },
            { static_cast<short>((16 + width) * 16), static_cast<short>((y + frameHeight - 1) * 16), 1, 2, 3, 4, 5 }
        }};
        const auto before = vertices;
        const std::array<MGS1HUDCommon::Range, 1> ranges {{ { 0, 2, 0 } }};
        assert(MGS1HUDBar::Tracker::TransformGroup(vertices.data(), 2, ranges, .75));
        assert(vertices[1].X - vertices[0].X == width * 12);
        for (unsigned index = 0; index < vertices.size(); ++index)
            assert(vertices[index].Y == before[index].Y && vertices[index].Perspective == before[index].Perspective
                && vertices[index].U == before[index].U && vertices[index].V == before[index].V
                && vertices[index].Color == before[index].Color && vertices[index].Texture == before[index].Texture);
    }
    for (int origin : { 0, 320 })
    for (unsigned height : { 224u, 240u, 256u })
    for (unsigned bossKind = 0; bossKind < 9; ++bossKind)
    for (unsigned fill = 0; fill <= 188; ++fill)
    for (uint32_t color : { 0x9F6F10u, 0xA3AF1Fu, 0xA2AC1Eu, 0xA2A91Eu, 0x7FDF1Fu, 0x87C31Bu, 0x83D11Du, 0x81DE1Eu, 0x88C21Bu })
    {
        const bool gunner = bossKind != 0;
        const bool ocelot = bossKind == 2;
        const bool ninja = bossKind == 3;
        const bool wolf = bossKind == 4;
        const bool hind = bossKind == 5;
        const bool raven = bossKind == 6;
        const bool rex = bossKind == 7;
        const bool liquid = bossKind == 8;
        constexpr std::array bossKinds { BarKind::Mantis, BarKind::Gunner, BarKind::Ocelot,
            BarKind::Ninja, BarKind::Wolf, BarKind::Hind, BarKind::Raven, BarKind::Rex, BarKind::Liquid };
        const auto expectedKind = bossKinds[bossKind];
        const unsigned width = liquid ? 96 : rex ? 187 : gunner ? 128 : 135;
        if (fill > width + 1) continue;
        using BarPart = MGS1HUDBar::Part;
        const auto xy = MGS1HUDCommon::XY;
        std::vector<std::array<uint32_t, 8>> packets {
            { 0x60000000u, xy(151, 28), 0x00070001u },
            { 0x60000000u, xy(16, 34), 0x00010087u },
            { 0x60000000u, xy(16, 28), 0x00010087u },
            { 0x60000000u, xy(15, 28), 0x00070001u },
            { 0x62181800u, xy(16, 29), 0x00050087u },
            { 0x389F6F10u, xy(16, 29), color, xy(16 + fill, 29),
                0x9F6F10u, xy(16, 34), color, xy(16 + fill, 34) },
            { 0x62000000u, xy(19, 31), 0x00070024u },
            { 0x64FFFFFFu, xy(48, 32), 0x7FFCED6Cu, 0x00050006u },
            { 0x64FFFFFFu, xy(45, 32), 0x7FFCED30u, 0x00050006u },
            { 0x64FFFFFFu, xy(38, 32), 0x7FFCED72u, 0x00050006u },
            { 0x64FFFFFFu, xy(32, 32), 0x7FFCED4Eu, 0x00050006u },
            { 0x64FFFFFFu, xy(26, 32), 0x7FFCED00u, 0x00050006u },
            { 0x64FFFFFFu, xy(20, 32), 0x7FFCED48u, 0x00050006u }
        };
        if (gunner)
        {
            packets[0][1] = xy(16 + width, 28);
            packets[1][2] = packets[2][2] = 0x00010000u + width;
            packets[4][2] = 0x00050000u + width;
            packets[6][2] = 0x00070026u;
            constexpr std::array<int, 6> positions { 50, 44, 38, 32, 26, 20 };
            constexpr std::array<uint32_t, 6> textures {
                0x7FFCED66u, 0x7FFCED18u, 0x7FFCED4Eu, 0x7FFCED4Eu, 0x7FFCED78u, 0x7FFCED24u };
            for (unsigned glyph = 0; glyph < positions.size(); ++glyph)
            {
                packets[7 + glyph][1] = xy(positions[glyph], 32);
                packets[7 + glyph][2] = textures[glyph];
            }
            if (ocelot)
            {
                constexpr std::array<uint32_t, 6> ocelotTextures {
                    0x7FFCED72u, 0x7FFCED54u, 0x7FFCED42u, 0x7FFCED18u, 0x7FFCED0Cu, 0x7FFCED54u };
                for (unsigned glyph = 0; glyph < ocelotTextures.size(); ++glyph)
                    packets[7 + glyph][2] = ocelotTextures[glyph];
            }
            if (ninja)
            {
                packets.resize(12);
                packets[6][2] = 0x0007001Eu;
                constexpr std::array<int, 5> ninjaPositions { 42, 36, 30, 27, 20 };
                constexpr std::array<uint32_t, 5> ninjaTextures {
                    0x7FFCED00u, 0x7FFCED36u, 0x7FFCED4Eu, 0x7FFCED30u, 0x7FFCED4Eu };
                for (unsigned glyph = 0; glyph < ninjaTextures.size(); ++glyph)
                {
                    packets[7 + glyph][1] = xy(ninjaPositions[glyph], 32);
                    packets[7 + glyph][2] = ninjaTextures[glyph];
                }
            }
            if (wolf)
            {
                packets.resize(11);
                packets[6][2] = 0x0007001Au;
                constexpr std::array<int, 4> wolfPositions { 38, 32, 26, 20 };
                constexpr std::array<uint32_t, 4> wolfTextures {
                    0x7FFCED1Eu, 0x7FFCED42u, 0x7FFCED54u, 0x7FFCED84u };
                for (unsigned glyph = 0; glyph < wolfTextures.size(); ++glyph)
                {
                    packets[7 + glyph][1] = xy(wolfPositions[glyph], 32);
                    packets[7 + glyph][2] = wolfTextures[glyph];
                }
            }
            if (hind)
            {
                packets.resize(11);
                packets[6][2] = 0x00070018u;
                constexpr std::array<int, 4> hindPositions { 36, 30, 27, 20 };
                constexpr std::array<uint32_t, 4> hindTextures {
                    0x7FFCED12u, 0x7FFCED4Eu, 0x7FFCED30u, 0x7FFCED2Au };
                for (unsigned glyph = 0; glyph < hindTextures.size(); ++glyph)
                {
                    packets[7 + glyph][1] = xy(hindPositions[glyph], 32);
                    packets[7 + glyph][2] = hindTextures[glyph];
                }
            }
            if (raven)
            {
                packets.resize(12);
                packets[6][2] = 0x00070020u;
                constexpr std::array<int, 5> ravenPositions { 44, 38, 32, 26, 20 };
                constexpr std::array<uint32_t, 5> ravenTextures {
                    0x7FFCED4Eu, 0x7FFCED18u, 0x7FFCED7Eu, 0x7FFCED00u, 0x7FFCED66u };
                for (unsigned glyph = 0; glyph < ravenTextures.size(); ++glyph)
                {
                    packets[7 + glyph][1] = xy(ravenPositions[glyph], 32);
                    packets[7 + glyph][2] = ravenTextures[glyph];
                }
            }
            if (rex)
            {
                constexpr std::array<uint32_t, 6> rexTextures {
                    0x7FFCED8Au, 0x7FFCED18u, 0x7FFCED66u, 0x7FFCE866u, 0x7FFCED24u, 0x7FFCED48u };
                for (unsigned glyph = 0; glyph < rexTextures.size(); ++glyph)
                    packets[7 + glyph][2] = rexTextures[glyph];
            }
            if (liquid)
            {
                packets[6][2] = 0x00070022u;
                constexpr std::array<int, 6> liquidPositions { 46, 43, 36, 30, 27, 20 };
                constexpr std::array<uint32_t, 6> liquidTextures {
                    0x7FFCED12u, 0x7FFCED30u, 0x7FFCED78u, 0x7FFCED60u, 0x7FFCED30u, 0x7FFCED42u };
                for (unsigned glyph = 0; glyph < liquidTextures.size(); ++glyph)
                {
                    packets[7 + glyph][1] = xy(liquidPositions[glyph], 32);
                    packets[7 + glyph][2] = liquidTextures[glyph];
                }
            }
        }
        if (rex && color == 0x81DE1Eu && (fill == 0 || fill == width / 2 || fill >= width))
        {
            for (int y = -36; y <= 28; y += 8)
            {
                auto sliding = packets;
                for (auto &packet : sliding)
                {
                    const auto shift = [&](unsigned field) {
                        packet[field] = xy(static_cast<int16_t>(packet[field]),
                            static_cast<int16_t>(packet[field] >> 16) + y - 28);
                    };
                    shift(1);
                    if (packet[0] >> 24 == 0x38) { shift(3); shift(5); shift(7); }
                }
                for (unsigned changed = 0; changed <= sliding.size(); ++changed)
                {
                    MGS1HUDBar::Tracker slide;
                    unsigned completed = 0;
                    for (unsigned index = 0; index < sliding.size(); ++index)
                    {
                        auto packet = sliding[index];
                        if (index == changed) packet[1] += 0x10000u;
                        const unsigned length = index == 5 ? 8 : index >= 7 ? 4 : 3;
                        for (unsigned pos = 0; pos < length; ++pos)
                            completed += slide.AcceptWord(packet[pos], pos, packet.data(), 0xE3000000u + origin,
                                0xE4000000u + MGS1HUDCommon::FramebufferBottom(height, origin), 0xE5000000u + origin, origin)
                                == BarPart::Complete;
                    }
                    assert(completed == (changed == sliding.size() ? 1u : 0u));
                    if (completed) assert((slide.Identity == BarKind::Rex) && !slide.Stage);
                }
                if (fill <= width)
                {
                    MGS1HUDBar::Tracker damage;
                    for (unsigned index = 0; index < 6; ++index) damage.Accept(sliding[index]);
                    assert(damage.Accept({ 0x600000C8u, xy(16 + fill, y + 1),
                        0x00050000u + width - fill }) == BarPart::Primitive);
                    for (unsigned index = 6; index < sliding.size(); ++index)
                        assert(damage.Accept(sliding[index]) == (index + 1 == sliding.size()
                            ? BarPart::Complete : BarPart::Primitive));
                    assert((damage.Identity == BarKind::Rex));
                }
            }
            for (int y : { -44, -37, -35, 27, 29, 44 })
            {
                MGS1HUDBar::Tracker rejected;
                assert(rejected.Accept({ 0x60000000u, xy(16 + width, y), 0x00070001u })
                    == BarPart::None && !rejected.Stage);
            }
        }
        for (unsigned changed = 0; changed <= packets.size(); ++changed)
        for (unsigned field = 0; field < 8; ++field)
        {
            if (changed < packets.size() && field >= (changed == 5 ? 8u : changed >= 7 ? 4u : 3u)) continue;
            MGS1HUDBar::Tracker boss;
            unsigned completed = 0;
            for (unsigned index = 0; index < packets.size(); ++index)
            {
                auto packet = packets[index];
                if (index == changed) ++packet[field];
                const unsigned length = index == 5 ? 8 : index >= 7 ? 4 : 3;
                for (unsigned pos = 0; pos < length; ++pos)
                    completed += boss.AcceptWord(packet[pos], pos, packet.data(), 0xE3000000u + origin,
                        0xE4000000u + MGS1HUDCommon::FramebufferBottom(height, origin), 0xE5000000u + origin, origin) == BarPart::Complete;
            }
            assert(completed == (changed == packets.size() ? 1u : 0u));
            if (completed)
            {
                assert(boss.Identity == expectedKind && !boss.Stage);
                assert(boss.Accept({ 0x60000000u, xy(72, 40), 0x00060001u }) == BarPart::Primitive
                    && boss.Identity == BarKind::None);
            }
        }
        const std::array<uint32_t, 8> rejectedColors {
            0x9F6F0Fu, 0x9F6F20u, 0x9F6E10u, 0x9FE010u, 0x7E6F10u, 0xA46F10u, 0xA0B010u, 0xA2AF20u };
        for (uint32_t rejectedColor : rejectedColors)
        {
            MGS1HUDBar::Tracker boss;
            for (unsigned index = 0; index < 5; ++index) boss.Accept(packets[index]);
            auto gradient = packets[5];
            gradient[2] = gradient[6] = rejectedColor;
            assert(boss.Accept(gradient) == BarPart::None && !boss.Stage);
        }
        auto overflow = packets[5];
        overflow[3] = xy(18 + width, 29);
        overflow[7] = xy(18 + width, 34);
        MGS1HUDBar::Tracker boss;
        for (unsigned index = 0; index < 5; ++index) boss.Accept(packets[index]);
        assert(boss.Accept(overflow) == BarPart::None);
        auto negative = packets[5];
        negative[3] = xy(15, 29);
        negative[7] = xy(15, 34);
        for (unsigned index = 0; index < 5; ++index) boss.Accept(packets[index]);
        assert(boss.Accept(negative) == BarPart::None);
        for (unsigned index = 0; index < 6; ++index) boss.Accept(packets[index]);
        if (fill > width)
        {
            auto invalidDamage = boss;
            assert(invalidDamage.Accept({ 0x600000C8u, xy(16 + fill, 29), 0x00050000u }) == BarPart::None);
            for (unsigned index = 6; index + 1 < packets.size(); ++index) boss.Accept(packets[index]);
            assert(boss.Accept({ 0xE100061Fu }) == BarPart::None && !boss.Stage);
            continue;
        }
        const std::array<uint32_t, 8> damagePacket {
            0x600000C8u, xy(16 + fill, 29), 0x00050000u + width - fill };
        for (unsigned field = 0; field < 3; ++field)
        {
            auto rejected = boss;
            auto changed = damagePacket;
            ++changed[field];
            assert(rejected.Accept(changed) == BarPart::None);
        }
        auto wrongHeight = boss;
        auto changedHeight = damagePacket;
        changedHeight[2] += 0x10000u;
        assert(wrongHeight.Accept(changedHeight) == BarPart::None);
        if (fill)
        {
            auto overlap = boss;
            assert(overlap.Accept({ 0x600000C8u, xy(16 + fill - 1, 29),
                0x00050000u + width + 1 - fill }) == BarPart::Primitive);
        }
        assert(boss.Accept(damagePacket) == BarPart::Primitive && boss.DamageSeen);
        auto duplicate = boss;
        assert(duplicate.Accept(damagePacket) == BarPart::None);
        auto incomplete = boss;
        for (unsigned index = 6; index + 1 < packets.size(); ++index) incomplete.Accept(packets[index]);
        assert(incomplete.Accept({ 0xE100061Fu }) == BarPart::None);
        for (unsigned index = 6; index < packets.size(); ++index)
            assert(boss.Accept(packets[index]) == (index + 1 == packets.size() ? BarPart::Complete : BarPart::Primitive));
        assert(boss.Identity == expectedKind);
        for (unsigned index = 0; index + 1 < packets.size(); ++index) boss.Accept(packets[index]);
        assert(boss.Accept({ 0xE100061Fu }) == BarPart::None && !boss.Stage);
    }
    for (int origin : { 0, 320 })
    for (unsigned height : { 224u, 240u, 256u })
    for (unsigned spent = 0; spent <= 6; ++spent)
    for (bool reload : { false, true })
    for (unsigned changed = 0; changed <= 6; ++changed)
    for (unsigned field = 0; field < 4; ++field)
    {
        if (reload && spent == 6) continue;
        MGS1HUDBar::Tracker ammo;
        unsigned completed = 0;
        for (unsigned index = 0; index < 6; ++index)
        {
            if (spent && index == spent)
            {
                const std::array<uint32_t, 1> page { 0xE100021Bu };
                assert(ammo.AcceptWord(page[0], 0, page.data(), 0xE3000000u + origin,
                    0xE4000000u + MGS1HUDCommon::FramebufferBottom(height, origin), 0xE5000000u + origin, origin)
                    == MGS1HUDBar::Part::None);
                if (changed >= index) assert(ammo.Stage == index && ammo.AmmoSwitch);
            }
            std::array<uint32_t, 4> packet { 0x64808080u,
                MGS1HUDCommon::XY(178 - 6 * index, 28),
                index < spent ? 0x3B3F12E4u : reload ? 0x3B3DF334u : 0x3B3EF1D8u, 0x000C0006u };
            if (index == changed) ++packet[field];
            for (unsigned pos = 0; pos < packet.size(); ++pos)
                completed += ammo.AcceptWord(packet[pos], pos, packet.data(), 0xE3000000u + origin,
                    0xE4000000u + MGS1HUDCommon::FramebufferBottom(height, origin), 0xE5000000u + origin, origin)
                    == MGS1HUDBar::Part::Complete;
        }
        assert(completed == (changed == 6 ? 1u : 0u));
        if (completed)
        {
            assert(ammo.Identity == (reload ? BarKind::AmmoReload : BarKind::Ammo)
                && ammo.AmmoSpent == spent && !ammo.Stage);
            assert(ammo.Accept({ 0x60000000u, MGS1HUDCommon::XY(144, 28), 0x00070001u })
                == MGS1HUDBar::Part::Primitive && ammo.Identity == BarKind::None);
        }
        MGS1HUDBar::Tracker truncated;
        for (unsigned index = 0; index < 5; ++index)
        {
            if (spent && index == spent)
                assert(truncated.Accept({ 0xE100021Bu }) == MGS1HUDBar::Part::None && truncated.Stage == index);
            assert(truncated.Accept({ 0x64808080u, MGS1HUDCommon::XY(178 - 6 * index, 28),
                index < spent ? 0x3B3F12E4u : reload ? 0x3B3DF334u : 0x3B3EF1D8u,
                0x000C0006u }) == MGS1HUDBar::Part::Primitive);
        }
        assert(truncated.Accept({ 0xE100061Fu }) == MGS1HUDBar::Part::None && !truncated.Stage);
    }
    for (unsigned mask = 0; mask < 64; ++mask)
    for (unsigned pageVariant = 0; pageVariant < 4; ++pageVariant)
    for (bool reload : { false, true })
    {
        MGS1HUDBar::Tracker ammo;
        unsigned completed = 0;
        bool switched = false;
        for (unsigned index = 0; index < 6; ++index)
        {
            if (index && (mask & 1) && !(mask & (1 << index)) && !switched)
            {
                switched = true;
                if (pageVariant != 1) ammo.Accept({ pageVariant == 2 ? 0xE100021Au : 0xE100021Bu });
                if (pageVariant == 3) ammo.Accept({ 0xE100021Bu });
            }
            completed += ammo.Accept({ 0x64808080u, MGS1HUDCommon::XY(178 - 6 * index, 28),
                mask & (1 << index) ? 0x3B3F12E4u : reload ? 0x3B3DF334u : 0x3B3EF1D8u,
                0x000C0006u }) == MGS1HUDBar::Part::Complete;
        }
        const bool ordered = (mask & (mask + 1)) == 0;
        assert(completed == (ordered && (!switched || pageVariant == 0) ? 1u : 0u));
    }
    for (unsigned changed = 0; changed < 6; ++changed)
    for (bool reload : { false, true })
    {
        MGS1HUDBar::Tracker mixed;
        for (unsigned index = 0; index < 6; ++index)
            assert(mixed.Accept({ 0x64808080u, MGS1HUDCommon::XY(178 - 6 * index, 28),
                reload != (index == changed) ? 0x3B3DF334u : 0x3B3EF1D8u, 0x000C0006u })
                != MGS1HUDBar::Part::Complete);
    }
    for (int origin : { 0, 320 })
    for (unsigned height : { 224u, 240u, 256u })
    for (unsigned width = 1; width <= MGS1HUDBar::Tracker::MaxWidth; ++width)
    for (unsigned fill : { 0u, width / 2, width, width + 1 })
    {
        if (fill > MGS1HUDBar::Tracker::MaxWidth + 1) continue;
        using BarPart = MGS1HUDBar::Part;
        const auto xy = MGS1HUDCommon::XY;
        const unsigned paletteFill = (std::min)(fill, 128u);
        const uint32_t color = 31 | ((63 + paletteFill / 2) << 8) | ((192 + 63 * paletteFill / 128) << 16);
        const std::array<std::array<uint32_t, 8>, 11> packets {{
            { 0x60000000u, xy(16 + width, 28), 0x00060001u },
            { 0x60000000u, xy(16, 33), 0x00010000u + width },
            { 0x60000000u, xy(16, 28), 0x00010000u + width },
            { 0x60000000u, xy(15, 28), 0x00060001u },
            { 0x62181800u, xy(16, 29), 0x00040000u + width },
            { 0x38C03F1Fu, xy(16, 29), color, xy(16 + fill, 29),
                0xC03F1Fu, xy(16, 33), color, xy(16 + fill, 33) },
            { 0x62000000u, xy(19, 31), 0x00070018u },
            { 0x64FFFFFFu, xy(36, 32), 0x7FFCED18u, 0x00050006u },
            { 0x64FFFFFFu, xy(30, 32), 0x7FFCED48u, 0x00050006u },
            { 0x64FFFFFFu, xy(27, 32), 0x7FFCED30u, 0x00050006u },
            { 0x64FFFFFFu, xy(20, 32), 0x7FFCED72u, 0x00050006u }
        }};
        for (unsigned changed = 0; changed <= packets.size(); ++changed)
        for (unsigned field = 0; field < 8; ++field)
        {
            if (changed < packets.size() && field >= (changed == 5 ? 8u : changed >= 7 ? 4u : 3u)) continue;
            MGS1HUDBar::Tracker timer;
            unsigned completed = 0;
            for (unsigned index = 0; index < packets.size(); ++index)
            {
                auto packet = packets[index];
                if (index == changed) ++packet[field];
                const unsigned length = index == 5 ? 8 : index >= 7 ? 4 : 3;
                for (unsigned pos = 0; pos < length; ++pos)
                    completed += timer.AcceptWord(packet[pos], pos, packet.data(), 0xE3000000u + origin,
                        0xE4000000u + MGS1HUDCommon::FramebufferBottom(height, origin), 0xE5000000u + origin, origin) == BarPart::Complete;
            }
            assert(completed == (changed == packets.size() ? 1u : 0u));
            if (completed)
            {
                assert(timer.Identity == BarKind::Time && !timer.Stage);
                assert(timer.Accept({ 0x60000000u, xy(72, 16), 0x00070001u }) == BarPart::Primitive && timer.Identity == BarKind::None);
            }
        }
        MGS1HUDBar::Tracker truncated;
        for (unsigned index = 0; index + 1 < packets.size(); ++index) truncated.Accept(packets[index]);
        assert(truncated.Accept({ 0xE100061Fu }) == BarPart::None && !truncated.Stage);
        MGS1HUDBar::Tracker timer;
        for (unsigned index = 0; index < 6; ++index) timer.Accept(packets[index]);
        assert(timer.Accept({ 0x600000C8u, xy(16 + fill, 29), 0x00040001u })
            == (fill < width ? BarPart::Primitive : BarPart::None));
        for (unsigned invalidFill : { width + 2, MGS1HUDBar::Tracker::MaxWidth + 2 })
        {
            MGS1HUDBar::Tracker overflow;
            for (unsigned index = 0; index < 5; ++index) overflow.Accept(packets[index]);
            auto gradient = packets[5];
            gradient[2] = gradient[6] = 0xFE7E1Fu;
            gradient[3] = xy(16 + invalidFill, 29);
            gradient[7] = xy(16 + invalidFill, 33);
            assert(overflow.Accept(gradient) == BarPart::None && !overflow.Stage);
        }
        for (int right : { -1, 15 })
        {
            MGS1HUDBar::Tracker rejected;
            for (unsigned index = 0; index < 5; ++index) rejected.Accept(packets[index]);
            auto gradient = packets[5];
            gradient[3] = xy(right, 29);
            gradient[7] = xy(right, 33);
            assert(rejected.Accept(gradient) == BarPart::None);
        }
        for (uint32_t rejectedColor : { 0xC03F1Eu, 0xC03F20u, 0xC03E1Fu, 0xC0801Fu, 0xBF3F1Fu })
        {
            MGS1HUDBar::Tracker rejected;
            for (unsigned index = 0; index < 5; ++index) rejected.Accept(packets[index]);
            auto gradient = packets[5];
            gradient[2] = gradient[6] = rejectedColor;
            assert(rejected.Accept(gradient) == BarPart::None);
        }
        for (uint32_t paletteColor : { 0xC03F1Fu, 0xFF7F1Fu, 0xFE7E1Fu, 0xEA6A1Fu })
        {
            MGS1HUDBar::Tracker timerPalette;
            for (unsigned index = 0; index < packets.size(); ++index)
            {
                auto packet = packets[index];
                if (index == 5) packet[2] = packet[6] = paletteColor;
                assert(timerPalette.Accept(packet)
                    == (index + 1 == packets.size() ? BarPart::Complete : BarPart::Primitive));
            }
            assert(timerPalette.Identity == BarKind::Time);
        }
    }
    for (unsigned width : { 0u, MGS1HUDBar::Tracker::MaxWidth + 1 })
    {
        MGS1HUDBar::Tracker rejected;
        assert(rejected.Accept({ 0x60000000u, MGS1HUDCommon::XY(16 + width, 28), 0x00060001u })
            == MGS1HUDBar::Part::None);
    }
    for (int origin : { 0, 320 })
    for (unsigned height : { 224u, 240u, 256u })
    for (int y = -28; y <= 28; y += 8)
    for (unsigned fill = 0; fill <= 128; ++fill)
    {
        using BarPart = MGS1HUDBar::Part;
        const auto xy = MGS1HUDCommon::XY;
        const uint32_t color = 31 | ((63 + fill / 2) << 8) | ((192 + 63 * fill / 128) << 16);
        const std::array<std::array<uint32_t, 8>, 9> packets {{
            { 0x60000000u, xy(144, y), 0x00060001u },
            { 0x60000000u, xy(16, y + 5), 0x00010080u },
            { 0x60000000u, xy(16, y), 0x00010080u },
            { 0x60000000u, xy(15, y), 0x00060001u },
            { 0x62181800u, xy(16, y + 1), 0x00040080u },
            { 0x38C03F1Fu, xy(16, y + 1), color, xy(16 + fill, y + 1),
                0xC03F1Fu, xy(16, y + 5), color, xy(16 + fill, y + 5) },
            { 0x62000000u, xy(19, y + 3), 0x0007000Eu },
            { 0x64FFFFFFu, xy(26, y + 4), 0x7FFCE80Cu, 0x00050006u },
            { 0x64FFFFFFu, xy(20, y + 4), 0x7FFCED54u, 0x00050006u }
        }};
        for (unsigned changed = 0; changed <= packets.size(); ++changed)
        for (unsigned field = 0; field < 8; ++field)
        {
            if (changed < packets.size() && field >= (changed == 5 ? 8u : changed >= 7 ? 4u : 3u)) continue;
            MGS1HUDBar::Tracker oxygen;
            unsigned completed = 0;
            for (unsigned index = 0; index < packets.size(); ++index)
            {
                auto packet = packets[index];
                if (index == changed) ++packet[field];
                const unsigned length = index == 5 ? 8 : index >= 7 ? 4 : 3;
                for (unsigned pos = 0; pos < length; ++pos)
                {
                    const auto part = oxygen.AcceptWord(packet[pos], pos, packet.data(), 0xE3000000u + origin,
                        0xE4000000u + MGS1HUDCommon::FramebufferBottom(height, origin), 0xE5000000u + origin, origin);
                    completed += part == BarPart::Complete;
                }
            }
            assert(completed == (changed == packets.size() ? 1u : 0u));
            if (completed) assert(oxygen.Identity == BarKind::Oxygen && !oxygen.Stage);
        }
        MGS1HUDBar::Tracker truncated;
        for (unsigned index = 0; index + 1 < packets.size(); ++index)
            assert(truncated.Accept(packets[index]) == BarPart::Primitive);
        assert(truncated.Accept({ 0xE100061Fu }) == BarPart::None && !truncated.Stage);
    }
    for (int y = -44; y <= 44; ++y)
    {
        if (y >= -40 && y <= 40 && y % 4 == 0) continue;
        MGS1HUDBar::Tracker oxygen;
        assert(oxygen.Accept({ 0x60000000u, MGS1HUDCommon::XY(144, y), 0x00060001u })
            == MGS1HUDBar::Part::None && !oxygen.Stage);
    }
    for (int y = -28; y <= 28; y += 8)
    {
        std::array<Vertex, 4> vertices {{
            { 16 * 16, static_cast<short>(y * 16), 1, 2, 3, 4, 5 },
            { 144 * 16, static_cast<short>((y + 5) * 16), 1, 2, 3, 4, 5 },
            { 20 * 16, static_cast<short>((y + 4) * 16), 1, 2, 3, 4, 5 },
            { 32 * 16, static_cast<short>((y + 9) * 16), 1, 2, 3, 4, 5 }
        }};
        const auto before = vertices;
        const std::array<MGS1HUDCommon::Range, 1> ranges {{ { 0, 4, 0 } }};
        assert(MGS1HUDBar::Tracker::TransformGroup(vertices.data(), 4, ranges, .75));
        assert(vertices[1].X - vertices[0].X == 128 * 12);
        for (unsigned index = 0; index < vertices.size(); ++index)
            assert(vertices[index].Y == before[index].Y && vertices[index].Perspective == before[index].Perspective
                && vertices[index].U == before[index].U && vertices[index].V == before[index].V
                && vertices[index].Color == before[index].Color && vertices[index].Texture == before[index].Texture);
    }
    for (int origin : { 0, 320 })
    for (unsigned height : { 224u, 240u, 256u })
    for (int y = -40; y <= 16; y += 8)
    for (unsigned width = 1; width <= 128; ++width)
    for (unsigned fill : { 0u, width / 2, width, width + 1 })
    for (bool damage : { false, true })
    {
        if (damage && fill > width) continue;
        using LifePart = MGS1HUDBar::Part;
        MGS1HUDBar::Tracker life;
        const auto xy = MGS1HUDCommon::XY;
        const auto accept = [&](std::array<uint32_t, 8> packet, unsigned length, LifePart expected)
        {
            for (unsigned index = 0; index < length; ++index)
                assert(life.AcceptWord(packet[index], index, packet.data(), 0xE3000000u + origin,
                    0xE4000000u + MGS1HUDCommon::FramebufferBottom(height, origin), 0xE5000000u + origin, origin)
                    == (index + 1 == length ? expected : LifePart::None));
        };
        accept({ 0x62000000u, 0x00D9010Eu, 0x00130023u }, 3, LifePart::None);
        accept({ 0x60000000u, xy(16 + width, y), 0x00070001u }, 3, LifePart::Primitive);
        auto broken = life;
        assert(broken.Accept({ 0x60000000u, xy(17, y + 6), 0x00010000u + width }) == LifePart::None);
        assert(!broken.Stage);
        assert(broken.AcceptWord(0xE5000000u, 0, nullptr, 0, 0, 0, origin) == LifePart::None);
        accept({ 0x60000000u, xy(16, y + 6), 0x00010000u + width }, 3, LifePart::Primitive);
        accept({ 0x60000000u, xy(16, y), 0x00010000u + width }, 3, LifePart::Primitive);
        accept({ 0x60000000u, xy(15, y), 0x00070001u }, 3, LifePart::Primitive);
        accept({ 0x62181800u, xy(16, y + 1), 0x00050000u + width }, 3, LifePart::Primitive);
        const uint32_t color = (16 + 15 * fill / 128) | ((143 + 80 * fill / 128) << 8)
            | ((127 - 64 * fill / 128) << 16);
        const std::array<uint32_t, 8> gradient { 0x387F8F10u, xy(16, y + 1), color, xy(16 + fill, y + 1),
            0x7F8F10u, xy(16, y + 6), color, xy(16 + fill, y + 6) };
        for (unsigned field = 0; field < gradient.size(); ++field)
        {
            auto rejected = life;
            auto changed = gradient;
            ++changed[field];
            assert(rejected.Accept(changed) == LifePart::None && !rejected.Stage);
        }
        auto oversized = life;
        auto excessiveFill = gradient;
        const unsigned excessive = width + 2;
        const uint32_t excessiveColor = (16 + 15 * excessive / 128) | ((143 + 80 * excessive / 128) << 8)
            | ((127 - 64 * excessive / 128) << 16);
        excessiveFill[2] = excessiveFill[6] = excessiveColor;
        excessiveFill[3] = xy(16 + excessive, y + 1);
        excessiveFill[7] = xy(16 + excessive, y + 6);
        assert(oversized.Accept(excessiveFill) == LifePart::None && !oversized.Stage);
        accept(gradient, 8, LifePart::Primitive);
        if (damage)
        {
            accept({ 0x600000C8u, xy(16 + fill, y + 1), 0x00050000u + width - fill }, 3, LifePart::Primitive);
            auto duplicate = life;
            assert(duplicate.Accept({ 0x600000C8u, xy(16 + fill, y + 1), 0x00050000u + width - fill }) == LifePart::None);
            assert(!duplicate.Stage);
        }
        accept({ 0x62000000u, xy(19, y + 3), 0x00070018u }, 3, LifePart::Primitive);
        constexpr std::array<int, 4> positions { 36, 30, 27, 20 };
        constexpr std::array<uint32_t, 4> textures { 0x7FFCED18u, 0x7FFCED1Eu, 0x7FFCED30u, 0x7FFCED42u };
        for (unsigned glyph = 0; glyph < positions.size(); ++glyph)
            accept({ damage ? 0x643030FFu : 0x64FFFFFFu, xy(positions[glyph], y + 4), textures[glyph], 0x00050006u },
                4, glyph == 3 ? LifePart::Complete : LifePart::Primitive);
        assert(!life.Stage);
    }
}

static void TestStatusBarStructure()
{
    using Tracker = MGS1HUDBar::Tracker;
    using Part = MGS1HUDBar::Part;
    using Kind = MGS1HUDBar::Kind;
    const auto xy = MGS1HUDCommon::XY;
    for (int left : { 16, 34, 76 })
    for (int y : { -40, -24, 0, 24, 40 })
    for (unsigned frameHeight : { 6u, 7u })
    for (unsigned width : { 1u, 129u, static_cast<unsigned>(319 - left) })
    for (unsigned fill : { 0u, width, width + 1 })
    {
        const int bottom = y + static_cast<int>(frameHeight) - 1;
        const std::vector<std::array<uint32_t, 8>> packets {
            { 0x60000000u, xy(left + width, y), (frameHeight << 16) + 1 },
            { 0x60000000u, xy(left, bottom), 0x00010000u + width },
            { 0x60000000u, xy(left, y), 0x00010000u + width },
            { 0x60000000u, xy(left - 1, y), (frameHeight << 16) + 1 },
            { 0x62181800u, xy(left, y + 1), ((frameHeight - 2) << 16) + width },
            { 0x385FBF1Fu, xy(left, y + 1), 0x5FBF1Fu, xy(left + fill, y + 1),
                0x5FBF1Fu, xy(left, bottom), 0x5FBF1Fu, xy(left + fill, bottom) },
            { 0x62000000u, xy(left + 3, y + 3), 0x00070014u },
            { 0x643030FFu, xy(left + 19, y + 4), 0x7FFCE87Eu, 0x00050006u },
            { 0x643030FFu, xy(left + 15, y + 4), 0x7FFCE84Eu, 0x00050006u },
            { 0x643030FFu, xy(left + 12, y + 4), 0x7FFCE878u, 0x00050006u },
            { 0x643030FFu, xy(left + 9, y + 4), 0x7FFCED30u, 0x00050006u },
            { 0x643030FFu, xy(left + 5, y + 4), 0x7FFCE83Cu, 0x00050006u }
        };
        Tracker tracker;
        for (size_t index = 0; index < packets.size(); ++index)
        {
            assert(tracker.Identity == Kind::None);
            const auto before = packets[index];
            assert(tracker.Accept(packets[index], left, y)
                == (index + 1 == packets.size() ? Part::Complete : Part::Primitive));
            assert(packets[index] == before);
        }
        assert(tracker.Identity == Kind::Unknown && !tracker.Stage);
        assert(std::string_view(tracker.Description().Name) == "status_bar");
        assert(!tracker.IsAmmo());
        if (fill == width + 1)
        {
            Tracker roundedDamage;
            for (unsigned index = 0; index < 6; ++index)
                assert(roundedDamage.Accept(packets[index], left, y) == Part::Primitive);
            assert(roundedDamage.Accept({ 0x600000C8u, xy(left + width, y + 1),
                (frameHeight - 2) << 16 }, left, y) == Part::Primitive);
            auto duplicate = roundedDamage;
            assert(duplicate.Accept({ 0x600000C8u, xy(left + width, y + 1),
                (frameHeight - 2) << 16 }, left, y) == Part::None);
            for (unsigned index = 6; index < packets.size(); ++index)
                assert(roundedDamage.Accept(packets[index], left, y)
                    == (index + 1 == packets.size() ? Part::Complete : Part::Primitive));
            assert(roundedDamage.Identity == Kind::Unknown);
        }
        for (int wrongLeft : { left - 1, left + 1 })
        {
            Tracker rejected;
            unsigned completed = 0;
            for (const auto &packet : packets)
                completed += rejected.Accept(packet, wrongLeft, y) == Part::Complete;
            assert(!completed);
        }
        for (int wrongY : { y - 4, y + 4 })
        {
            Tracker rejected;
            assert(rejected.Accept(packets.front(), left, wrongY) == Part::None);
        }
        for (unsigned extra : { 1u, 2u, 4u, 6u })
        {
            Tracker rejected;
            for (unsigned index = 0; index < 6; ++index) rejected.Accept(packets[index], left, y);
            auto shadow = packets[6];
            shadow[2] += extra;
            assert(rejected.Accept(shadow, left, y) == Part::Primitive);
            assert(rejected.Accept(packets[7], left, y) == Part::None);
        }
        for (unsigned changed : { 7u, 8u, 9u, 10u, 11u })
        for (unsigned field : { 0u, 1u, 2u, 3u })
        {
            Tracker rejected;
            unsigned completed = 0;
            for (size_t index = 0; index < packets.size(); ++index)
            {
                auto packet = packets[index];
                if (index == changed) ++packet[field];
                completed += rejected.Accept(packet, left, y) == Part::Complete;
            }
            assert(!completed);
        }
        for (int space : { 0, 1, 2, 3, 4, 5, 6, 7, 8, 10 })
        {
            Tracker spaced;
            for (unsigned index = 0; index < 6; ++index)
                assert(spaced.Accept(packets[index], left, y) == Part::Primitive);
            assert(spaced.Accept({ 0x62000000u, xy(left + 3, y + 3), 0x0007000Eu + space }, left, y) == Part::Primitive);
            assert(spaced.Accept({ 0x64FFFFFFu, xy(left + 10 + space, y + 4), 0x7FFCED06u, 0x00050006u },
                left, y) == Part::Primitive);
            const bool valid = space == 0 || space == 4 || space == 6 || space == 8 || space == 10;
            assert(spaced.Accept({ 0x64FFFFFFu, xy(left + 4, y + 4), 0x7FFCED00u, 0x00050006u }, left, y)
                == (valid ? Part::Complete : Part::None));
            assert(spaced.Identity == (valid ? Kind::Unknown : Kind::None));
        }
    }
    for (int y = -40; y <= 40; y += 4)
    {
        Tracker tracker;
        assert(tracker.Accept({ 0x60000000u, xy(145, y), 0x00060001u }) == Part::Primitive);
        assert(tracker.Identity == Kind::None);
    }
    for (int left : { -1, 0, 319, 320, 32767 })
    {
        Tracker rejected;
        assert(rejected.Accept({ 0x60000000u, xy(319, 24), 0x00070001u }, left, 24) == Part::None);
    }
    for (int left : { 16, 34, 76 })
    {
        Tracker rejected;
        assert(rejected.Accept({ 0x64808080u, xy(178, 28), 0x3B3EF1D8u, 0x000C0006u }, left, 24) == Part::None);
    }
    std::cout << "Status bars: origin-relative frames, canvas limits, unknown names, narrow glyphs, spaces and shadows passed.\n";
}

static void TestSlidingOcelot()
{
    using Tracker = MGS1HUDBar::Tracker;
    using Part = MGS1HUDBar::Part;
    using Kind = MGS1HUDBar::Kind;
    const auto xy = MGS1HUDCommon::XY;
    for (bool baker : { false, true })
    for (int origin : { 0, 320 })
    for (unsigned height : { 224u, 240u, 256u })
    for (unsigned distance = 0; distance <= 64; distance += 8)
    for (unsigned fill : { 0u, baker ? 12u : 64u, baker ? 24u : 128u })
    for (bool damage : { false, true })
    {
        const unsigned width = baker ? 24 : 128;
        const unsigned frameHeight = baker ? 6 : 7;
        const int y = (baker ? 40 : 28) - static_cast<int>(distance);
        const int bottom = y + static_cast<int>(frameHeight) - 1;
        const uint32_t left = baker ? 0x5FBF1Fu : 0x9F6F10u;
        const uint32_t right = baker ? 0x5FBF1Fu : 0x7FDF1Fu;
        std::vector<std::array<uint32_t, 8>> packets {
            { 0x60000000u, xy(16 + width, y), (frameHeight << 16) + 1 },
            { 0x60000000u, xy(16, bottom), 0x00010000u + width },
            { 0x60000000u, xy(16, y), 0x00010000u + width },
            { 0x60000000u, xy(15, y), (frameHeight << 16) + 1 },
            { 0x62181800u, xy(16, y + 1), ((frameHeight - 2) << 16) + width },
            { 0x38000000u | left, xy(16, y + 1), right, xy(16 + fill, y + 1),
                left, xy(16, bottom), right, xy(16 + fill, bottom) },
            { 0x62000000u, xy(19, y + 3), baker ? 0x00070020u : 0x00070026u }
        };
        constexpr std::array<int, 6> bossPositions { 50, 44, 38, 32, 26, 20 };
        constexpr std::array<int, 5> bakerPositions { 44, 38, 32, 26, 20 };
        constexpr std::array<uint32_t, 6> bossTextures {
            0x7FFCED72u, 0x7FFCED54u, 0x7FFCED42u, 0x7FFCED18u, 0x7FFCED0Cu, 0x7FFCED54u };
        constexpr std::array<uint32_t, 5> bakerTextures {
            0x7FFCED66u, 0x7FFCED18u, 0x7FFCED3Cu, 0x7FFCED00u, 0x7FFCED06u };
        for (unsigned glyph = 0; glyph < (baker ? 5u : 6u); ++glyph)
            packets.push_back({ 0x64FFFFFFu, xy(baker ? bakerPositions[glyph] : bossPositions[glyph], y + 4),
                baker ? bakerTextures[glyph] : bossTextures[glyph], 0x00050006u });
        if (damage)
            packets.insert(packets.begin() + 6, { 0x600000C8u, xy(16 + fill, y + 1),
                ((frameHeight - 2) << 16) + width - fill });
        const auto feed = [&](Tracker &tracker, const auto &packet) {
            const unsigned command = packet[0] >> 24;
            const unsigned length = command == 0x38 ? 8 : command == 0x64 ? 4 : 3;
            Part result = Part::None;
            for (unsigned pos = 0; pos < length; ++pos)
                result = tracker.AcceptWord(packet[pos], pos, packet.data(), 0xE3000000u + origin,
                    0xE4000000u + MGS1HUDCommon::FramebufferBottom(height, origin), 0xE5000000u + origin, origin);
            return result;
        };
        for (size_t changed = 0; changed <= packets.size(); ++changed)
        for (unsigned field = 0; field < 8; ++field)
        {
            if (changed == packets.size() && field) continue;
            if (changed < packets.size())
            {
                const unsigned command = packets[changed][0] >> 24;
                if (field >= (command == 0x38 ? 8u : command == 0x64 ? 4u : 3u)) continue;
            }
            Tracker tracker;
            unsigned complete = 0;
            for (size_t index = 0; index < packets.size(); ++index)
            {
                auto packet = packets[index];
                if (index == changed) ++packet[field];
                complete += feed(tracker, packet) == Part::Complete;
            }
            assert(complete == (changed == packets.size() ? 1u : 0u));
            if (complete) assert(tracker.Identity == (baker ? Kind::Baker : Kind::Ocelot) && !tracker.Stage);
        }
        Tracker truncated;
        for (size_t index = 0; index + 1 < packets.size(); ++index) feed(truncated, packets[index]);
        assert(truncated.Accept({ 0xE100061Fu }) == Part::None && truncated.Identity == Kind::None);
        if (distance)
        {
            auto otherLabel = packets;
            otherLabel[damage ? 8 : 7][2] = baker ? 0x7FFCED42u : 0x7FFCED66u;
            Tracker hybrid;
            unsigned completed = 0;
            for (const auto &packet : otherLabel) completed += feed(hybrid, packet) == Part::Complete;
            assert(completed == 1 && hybrid.Identity == Kind::Unknown);
        }
        for (int rejectedY : { y - 1, y + 1, -44, 48 })
        {
            Tracker rejected;
            auto packet = packets.front();
            packet[1] = xy(16 + width, rejectedY);
            assert(feed(rejected, packet) == Part::None && !rejected.Stage);
        }
    }
    std::cout << "Ocelot/Baker slide: structural labels, all nine eight-pixel positions, fill/damage and packet mutations"
        " passed at both origins and all drawing heights.\n";
}

static void TestDescriptions()
{
    using namespace MGS1HUDRadar;
    using Vertex = TestVertex;
    for (int origin : { 0, 320 })
    for (unsigned height : { 224u, 240u, 256u })
    for (int anchor : { 0, 320 })
    for (unsigned width = 1; width <= 128; ++width)
    for (unsigned fill : { 0u, width / 2, width })
    for (bool damage : { false, true })
    for (bool palIllustration : { false, true })
    {
        if (palIllustration && anchor != 0) continue;
        using MenuPart = MGS1HUDPanel::Part;
        const auto xy = MGS1HUDCommon::XY;
        const int left = anchor == 320 ? 34 : 76;
        const int tabWidth = anchor == 320 ? 40 : 32;
        const int descriptionY = MGS1HUDPanel::DescriptionY(height);
        std::vector<std::array<uint32_t, 8>> packets;
        for (unsigned copy = 0; copy < 2; ++copy)
        {
            packets.push_back({ 0x62000000u, xy(left, descriptionY), 0x005000D2u });
            packets.push_back({ 0x2A000000u, xy(left, descriptionY - 9), xy(left + tabWidth, descriptionY - 9),
                xy(left, descriptionY), xy(left + tabWidth + 10, descriptionY) });
        }
        packets.push_back({ 0xE100061Fu });
        packets.push_back({ 0x60000000u, xy(left + width, 24), 0x00070001u });
        packets.push_back({ 0x60000000u, xy(left, 30), 0x00010000u + width });
        packets.push_back({ 0x60000000u, xy(left, 24), 0x00010000u + width });
        packets.push_back({ 0x60000000u, xy(left - 1, 24), 0x00070001u });
        packets.push_back({ 0x62181800u, xy(left, 25), 0x00050000u + width });
        const uint32_t color = (16 + 15 * fill / 128) | ((143 + 80 * fill / 128) << 8) | ((127 - 64 * fill / 128) << 16);
        packets.push_back({ 0x387F8F10u, xy(left, 25), color, xy(left + fill, 25), 0x7F8F10u,
            xy(left, 30), color, xy(left + fill, 30) });
        if (damage) packets.push_back({ 0x600000C8u, xy(left + fill, 25), 0x00050000u + width - fill });
        packets.push_back({ 0x62000000u, xy(left + 3, 27), 0x00070018u });
        constexpr std::array<int, 4> lifeX { 20, 14, 11, 4 };
        constexpr std::array<uint32_t, 4> lifeTextures { 0x7FFCED18u, 0x7FFCED1Eu, 0x7FFCED30u, 0x7FFCED42u };
        for (unsigned i = 0; i < lifeX.size(); ++i)
            packets.push_back({ damage ? 0x643030FFu : 0x64FFFFFFu, xy(left + lifeX[i], 28), lifeTextures[i], 0x00050006u });
        constexpr std::array<uint32_t, 6> weaponTitle {
            0x7FFCED4Eu, 0x7FFCED54u, 0x7FFCED5Au, 0x7FFCED00u, 0x7FFCED18u, 0x7FFCED84u };
        constexpr std::array<int, 6> weaponX { 32, 26, 20, 14, 8, 2 };
        constexpr std::array<uint32_t, 5> itemTitle {
            0x7FFCED5Au, 0x7FFCED30u, 0x7FFCED78u, 0x7FFCED60u, 0x7FFCED18u };
        constexpr std::array<int, 5> itemX { 24, 21, 14, 8, 2 };
        const std::span<const uint32_t> title = anchor == 320
            ? std::span<const uint32_t>(weaponTitle) : std::span<const uint32_t>(itemTitle);
        const std::span<const int> titleX = anchor == 320
            ? std::span<const int>(weaponX) : std::span<const int>(itemX);
        for (unsigned i = 0; i < title.size(); ++i)
            packets.push_back({ 0x64808080u, xy(left + titleX[i], descriptionY - 7), title[i], 0x00050006u });
        packets.push_back({ 0x64808080u, xy(left + 10, descriptionY), 0x7FBC0000u, 0x005000C8u });
        if (palIllustration)
            packets.push_back({ 0x64808080u, xy(230, descriptionY + 12), 0x543C5100u, 0x001E0030u });
        packets.push_back({ 0xE3000000u + origin });
        packets.push_back({ 0xE4000000u + MGS1HUDCommon::FramebufferBottom(height, origin) });
        packets.push_back({ 0xE5000000u + origin });
        MGS1HUDPanel::DescriptionTracker menu;
        assert(menu.Accept(packets.front(), origin) == MenuPart::None && !menu.Stage);
        assert(MGS1HUDPanel::DescriptionTracker::Boundary(anchor, packets.front()[2], 2, packets.front().data(), height));
        assert(!MGS1HUDPanel::DescriptionTracker::Boundary(320 - anchor, packets.front()[2], 2, packets.front().data(), height));
        assert(!MGS1HUDPanel::DescriptionTracker::Boundary(-1, packets.front()[2], 2, packets.front().data(), height));
        menu.Arm(-1);
        assert(menu.Failed && !menu.Stage);
        menu.Arm(anchor);
        unsigned primitives = 0, completed = 0;
        std::vector<Vertex> descriptionVertices;
        std::vector<MGS1HUDCommon::Range> menuLifeRanges;
        for (const auto &packet : packets)
        {
            const bool lifePacket = menu.Stage == 6;
            if (lifePacket && menu.Life.Stage == 0)
            {
                auto shortFrame = menu;
                auto changedHeight = packet;
                changedHeight[2] = 0x00060001u;
                assert(shortFrame.Accept(changedHeight, origin) == MenuPart::None && shortFrame.Failed);
                for (unsigned rejectedWidth : { 0u, 129u })
                {
                    auto rejected = menu;
                    auto changedWidth = packet;
                    changedWidth[1] = xy(left + rejectedWidth, 24);
                    assert(rejected.Accept(changedWidth, origin) == MenuPart::None && rejected.Failed);
                }
                for (int rejectedY : { 16, 23, 25, 32 })
                {
                    auto rejected = menu;
                    auto changedY = packet;
                    changedY[1] = xy(left + width, rejectedY);
                    assert(rejected.Accept(changedY, origin) == MenuPart::None && rejected.Failed);
                }
            }
            auto bad = menu;
            auto changed = packet;
            changed[0] ^= 1;
            assert(bad.Accept(changed, origin) == MenuPart::None && bad.Failed && !bad.Stage);
            if (menu.Stage == 9 && packet[0] == 0x64808080u)
            {
                for (unsigned field = 1; field < 4; ++field)
                {
                    auto rejected = menu;
                    auto changedIllustration = packet;
                    ++changedIllustration[field];
                    assert(rejected.Accept(changedIllustration, origin) == MenuPart::None && rejected.Failed);
                }
                auto rightMenu = menu;
                rightMenu.Anchor = 320;
                assert(rightMenu.Accept(packet, origin) == MenuPart::None && rightMenu.Failed);
                auto duplicate = menu;
                assert(duplicate.Accept(packet, origin) == MenuPart::Primitive);
                assert(duplicate.Accept(packet, origin) == MenuPart::None && duplicate.Failed);
            }
            if (lifePacket && menu.Life.Stage)
            {
                auto rejected = menu;
                auto changedPosition = packet;
                changedPosition[1] = xy(left - 2, static_cast<int16_t>(packet[1] >> 16));
                assert(rejected.Accept(changedPosition, origin) == MenuPart::None && rejected.Failed);
                if (menu.Life.Stage == 5)
                {
                    auto green = menu;
                    auto changedPalette = packet;
                    changedPalette[0] = 0x385FBF1Fu;
                    changedPalette[2] = changedPalette[4] = changedPalette[6] = 0x5FBF1Fu;
                    assert(green.Accept(changedPalette, origin) == MenuPart::None && green.Failed);
                }
                if (menu.Life.Stage == 10)
                {
                    auto unknown = menu;
                    auto changedLabel = packet;
                    changedLabel[2] = 0x7FFCED48u;
                    assert(unknown.Accept(changedLabel, origin) == MenuPart::None && unknown.Failed);
                }
            }
            const unsigned command = packet[0] >> 24;
            const unsigned length = command == 0x38 ? 8 : command == 0x2A ? 5 : command == 0x64 ? 4
                : command == 0x60 || command == 0x62 ? 3 : 1;
            for (unsigned i = 0; i < length; ++i)
            {
                const auto part = menu.AcceptWord(packet[i], i, packet.data(),
                    0xE3000000u + origin, 0xE4000000u + MGS1HUDCommon::FramebufferBottom(height, origin), 0xE5000000u + origin, origin);
                assert(!menu.Failed);
                if (i + 1 != length) assert(part == MenuPart::None);
                primitives += part == MenuPart::Primitive;
                completed += part == MenuPart::Complete;
                if (part == MenuPart::Primitive)
                {
                    if (lifePacket && menu.Life.Stage == 1)
                        assert(menu.Life.Left == left && menu.Life.Y == 24 && menu.Life.Width == width);
                    const unsigned start = static_cast<unsigned>(descriptionVertices.size());
                    const int x = static_cast<int16_t>(packet[1]);
                    const int right = command == 0x38 ? static_cast<int16_t>(packet[3])
                        : command == 0x2A ? static_cast<int16_t>(packet[2])
                        : x + static_cast<int>((command == 0x64 ? packet[3] : packet[2]) & 0xFFFF);
                    for (unsigned vertex = 0; vertex < 6; ++vertex)
                        descriptionVertices.push_back({ static_cast<short>((vertex % 2 ? right : x) * 16),
                            384, 7, 8, 9, 10, 11 });
                    if (lifePacket) menuLifeRanges.push_back({ start, 6, 0 });
                }
            }
        }
        assert(primitives == 16 + title.size() + (damage ? 1 : 0) + (palIllustration ? 1 : 0)
            && completed == 1 && !menu.Stage);
        assert(menuLifeRanges.size() == (damage ? 12 : 11));
        const auto originalDescription = descriptionVertices;
        assert(MGS1HUDBar::Tracker::TransformGroup(descriptionVertices.data(),
            static_cast<unsigned>(descriptionVertices.size()), menuLifeRanges, .75, left));
        const unsigned lifeBegin = menuLifeRanges.front().Start;
        const unsigned lifeEnd = menuLifeRanges.back().Start + 6;
        for (unsigned i = 0; i < descriptionVertices.size(); ++i)
        {
            const auto &before = originalDescription[i];
            const auto &after = descriptionVertices[i];
            assert(after.X == (i >= lifeBegin && i < lifeEnd
                ? std::lround(left * 16 + (before.X - left * 16) * .75) : before.X));
            assert(after.Y == before.Y && after.Perspective == before.Perspective && after.U == before.U
                && after.V == before.V && after.Color == before.Color && after.Texture == before.Texture);
        }
        assert(descriptionVertices[lifeBegin].X == (left * 16 + width * 12));
        assert(descriptionVertices[lifeBegin + 6].X == left * 16);
        menu.Arm(anchor);
        assert(menu.AcceptWord(0xE5000000u, 0, nullptr, 0, 0, 0, origin) == MenuPart::None && menu.Failed);
    }
}

static void TestPanels()
{
    using namespace MGS1HUDRadar;
    using Vertex = TestVertex;
    for (int origin : { 0, 320 })
    for (int left : { 12, 256 })
    for (unsigned labels : { 1u, 13u })
    {
        using PanelPart = MGS1HUDPanel::Part;
        MGS1HUDPanel::Tracker panel;
        const auto xy = MGS1HUDCommon::XY;
        const auto accept = [&](std::array<uint32_t, 4> packet, unsigned length, PanelPart expected)
        {
            for (unsigned index = 0; index < length; ++index)
                assert(panel.AcceptWord(packet[index], index, packet.data(), 0xE3000000u + origin,
                    0xE403FD3Fu + origin, 0xE5000000u + origin, origin)
                    == (index + 1 == length ? expected : PanelPart::None));
        };
        accept({ 0x62181800u, xy(left + 14, 217), 0x00130023u }, 3, PanelPart::None);
        accept({ 0x62000000u, xy(left + 14, 217), 0x00130023u }, 3, PanelPart::Primitive);
        auto broken = panel;
        assert(broken.Accept({ 0x60000000u, xy(left + 1, 236), 0x00090033u }) == PanelPart::None);
        assert(!broken.Stage);
        auto wrongState = panel;
        assert(wrongState.AcceptWord(0xE100041Fu, 0, nullptr, 0xE3000001u + origin,
            0xE403FD3Fu + origin, 0xE5000000u + origin, origin) == PanelPart::None);
        assert(!wrongState.Stage);
        accept({ 0x60000000u, xy(left, 236), 0x00090033u }, 3, PanelPart::Primitive);
        accept({ 0x60000000u, xy(left + 49, 217), 0x00130002u }, 3, PanelPart::Primitive);
        accept({ 0x60000000u, xy(left, 216), 0x0014000Eu }, 3, PanelPart::Primitive);
        accept({ 0x60000000u, xy(left + 4, 216), 0x0001002Fu }, 3, PanelPart::Primitive);
        auto overhang = panel;
        assert(overhang.Accept({ 0x64808080u, xy(left + 47, 238), 0x7FFCE83Cu, 0x00050006u }) == PanelPart::Primitive);
        for (const auto &packet : std::array<std::array<uint32_t, 4>, 5> {{
            { 0x64808080u, xy(left + 48, 238), 0x7FFCE83Cu, 0x00050006u },
            { 0x64808080u, xy(left + 47, 237), 0x7FFCE83Cu, 0x00050006u },
            { 0x64808080u, xy(left + 47, 238), 0x783C8000u, 0x00050006u },
            { 0x64808080u, xy(left + 47, 238), 0x7FFCE83Cu, 0x00050007u },
            { 0x64808080u, xy(left + 47, 238), 0x7FFCE83Cu, 0x00060006u }
        }})
        {
            auto rejected = panel;
            assert(rejected.Accept(packet) == PanelPart::None && rejected.Failed);
        }
        auto empty = panel;
        assert(empty.Accept({ 0xE100061Fu }) == PanelPart::None && !empty.Stage);
        for (unsigned label = 0; label < labels; ++label)
            accept({ 0x64808080u, xy(left + 10 + label * 3, 236), 0x7FFCE8D8u, 0x00090004u }, 4, PanelPart::Primitive);
        auto noIcon = panel;
        assert(noIcon.Accept({ 0xE100041Fu }) == PanelPart::None && !noIcon.Stage);
        auto outside = panel;
        assert(outside.Accept({ 0x64808080u, xy(left + 50, 216), 0x783C8000u, 0x0014000Cu }) == PanelPart::None);
        assert(!outside.Stage);
        auto foreignTexture = panel;
        assert(foreignTexture.Accept({ 0x64808080u, xy(left + 26, 216), 0x12348000u, 0x0014000Cu }) == PanelPart::None);
        assert(!foreignTexture.Stage);
        accept({ 0x64808080u, xy(left + 26, 216), left == 12 ? 0x783C8000u : 0x787C9800u, 0x0014000Cu }, 4, PanelPart::Primitive);
        assert(panel.Stage && panel.Icon);
        auto noLife = panel;
        assert(noLife.AcceptWord(0xE3000000u + origin, 0, nullptr, 0xE3000000u + origin,
            0xE403FD3Fu + origin, 0xE5000000u + origin, origin) == PanelPart::Complete);
        assert(!noLife.Stage && noLife.Left == left);
        auto badRestore = panel;
        assert(badRestore.AcceptWord(0xE3000001u + origin, 0, nullptr, 0xE3000000u + origin,
            0xE403FD3Fu + origin, 0xE5000000u + origin, origin) == PanelPart::None);
        assert(!badRestore.Stage);
        accept({ left == 12 ? 0xE100041Fu : 0xE100061Fu }, 1, PanelPart::Complete);
        assert(!panel.Stage && panel.Left == left);
        accept({ 0x62000000u, xy(left + 14, 217), 0x00130023u }, 3, PanelPart::Primitive);
        assert(!panel.Icon && !panel.Sprites);
        accept({ 0xE3000000u + origin }, 1, PanelPart::None);
        assert(!panel.Stage);
    }
    for (int origin : { 0, 320 })
    for (unsigned height : { 224u, 240u, 256u })
    for (int menuAnchor : { -1, 0, 320 })
    for (int left : { 5, 12, 32, 236, 245, 246, 254, 255, 256, 263 })
    for (bool bottom : { false, true })
    {
        using PanelPart = MGS1HUDPanel::Part;
        const auto xy = MGS1HUDCommon::XY;
        const int top = static_cast<int>(height) - (bottom ? 40 : 84);
        const auto create = [&] {
            MGS1HUDPanel::Tracker panel;
            panel.Height = height;
            panel.MenuAnchor = menuAnchor;
            const std::array<std::array<uint32_t, 4>, 5> frame {{
                { 0x62000000u, xy(left + 14, top + 1), 0x00130023u },
                { 0x60000000u, xy(left, top + 20), 0x00090033u },
                { 0x60000000u, xy(left + 49, top + 1), 0x00130002u },
                { 0x60000000u, xy(left, top), 0x0014000Eu },
                { 0x60000000u, xy(left + 4, top), 0x0001002Fu }
            }};
            for (const auto &packet : frame)
                for (unsigned word = 0; word < 3; ++word)
                    panel.AcceptWord(packet[word], word, packet.data(), 0xE3000000u + origin,
                        0xE4000000u + ((height - 1) << 10) + 319 + origin, 0xE5000000u + origin, origin);
            return panel;
        };
        constexpr std::array<uint32_t, 5> textures {
            0x7FFCED18u, 0x7FFCED5Au, 0x7FFCED54u, 0x7FFCED0Cu, 0x7FFCED6Cu };
        std::array<std::array<uint32_t, 4>, 5> label {};
        for (unsigned i = 0; i < label.size(); ++i)
            label[i] = { 0x64808080u, xy(left + 44 - 6 * static_cast<int>(i), top + 22), textures[i], 0x00050006u };
        const bool frame = bottom || left == 12 || left == 256;
        const bool departing = left < 12 || left > 256;
        const bool supported = frame && (!departing || (menuAnchor >= 0 && menuAnchor != (left > 256 ? 320 : 0)));
        for (unsigned changed = 0; changed <= label.size(); ++changed)
        for (unsigned field = 0; field < 4; ++field)
        {
            auto panel = create();
            for (unsigned i = 0; i < label.size(); ++i) {
                auto packet = label[i];
                if (i == changed) ++packet[field];
                panel.Accept(packet, origin);
            }
            const auto result = panel.Accept({ 0xE100041Fu }, origin);
            assert(result == (supported && changed == label.size() ? PanelPart::Complete : PanelPart::None));
            if (result == PanelPart::Complete)
            {
                const int anchor = departing ? menuAnchor : left == 12 ? 0 : left == 256 ? 320 : menuAnchor;
                assert(panel.CompleteText() && !panel.Icon && !panel.Departing && panel.Sprites == 5
                    && panel.Anchor == anchor);
                assert(panel.MenuAnchor == (!bottom || menuAnchor == anchor ? anchor : -1));
            }
        }
        for (bool extra : { false, true }) {
            auto panel = create();
            for (unsigned i = extra ? 0 : 1; i < label.size(); ++i) panel.Accept(label[i], origin);
            if (extra) panel.Accept(label.back(), origin);
            assert(panel.Accept({ 0xE100041Fu }, origin) == PanelPart::None);
        }
        for (unsigned glyph = 0; glyph < 26 + 10 + 12; ++glyph)
        {
            const unsigned uv = glyph < 26 ? 0xED00 + glyph * 6
                : glyph < 36 ? 0xE800 + (glyph - 26) * 6 : 0xE83C + (glyph - 36) * 6;
            const bool padded = uv == 0xED30 || uv == 0xE83C || uv == 0xE842 || uv == 0xE848 || uv == 0xE854;
            const int advance = padded || uv == 0xE878 || uv == 0xE87E ? 3 : uv == 0xE84E ? 4 : 6;
            auto panel = create();
            panel.Accept({ 0x64808080u, xy(left + 50 - advance, top + 22), 0x7FFC0000u | uv, 0x00050006u });
            panel.Accept({ 0x64808080u, xy(left + 44 - advance - (padded ? 1 : 0), top + 22),
                0x7FFCED00u, 0x00050006u });
            assert(panel.Accept({ 0xE100041Fu }, origin) == (supported ? PanelPart::Complete : PanelPart::None));
        }
        if (supported)
        {
            auto unclosed = create();
            for (const auto &packet : label) unclosed.Accept(packet, origin);
            assert(unclosed.Stage && unclosed.CompleteText());
            if (unclosed.Anchor < 0 && !unclosed.Departing)
            {
                std::array<Vertex, 1> vertex {{ { 3200, 2944, 1, 2, 3, 4, 5 } }};
                const auto before = vertex;
                const std::array<MGS1HUDCommon::Range, 1> range {{ { 0, 1, 0 } }};
                assert(!MGS1HUDBar::Tracker::TransformGroup(vertex.data(), 1, range, .75, unclosed.Anchor));
                assert(std::memcmp(vertex.data(), before.data(), sizeof(vertex)) == 0);
            }
            assert(unclosed.Accept({ 0xE100041Eu }, origin) == PanelPart::None && unclosed.Failed);
            for (unsigned tile = 0; tile < 5; ++tile)
            {
                auto broken = create();
                broken.Stage = tile;
                const unsigned before = broken.Stage;
                assert(broken.Accept({ 0x60000000u, xy(left + 1, top + 1), 0x00130023u }, origin) == PanelPart::None);
                assert(broken.Failed && before == tile);
            }
            for (uint32_t texture : { 0x78BCB000u, 0x78FCC800u })
            {
                auto status = create();
                for (const auto &packet : label) status.Accept(packet, origin);
                const int anchor = departing ? menuAnchor : status.Anchor;
                const bool allowed = texture == 0x78BCB000u || anchor != 320;
                const std::array<uint32_t, 4> banner {
                    0x64808080u, xy(left, top + 4), texture, 0x000B0038u };
                assert(status.Accept(banner, origin) == (allowed ? PanelPart::Primitive : PanelPart::None));
                if (allowed)
                {
                    auto duplicate = status;
                    assert(duplicate.Accept(banner, origin) == PanelPart::None && duplicate.Failed);
                    assert(status.Accept({ 0xE100041Fu }, origin) == PanelPart::Complete);
                    assert(status.Anchor == anchor);
                }
            }
        }
    }
    {
        std::array<Vertex, 2> scope {{ { 255 * 16, 184 * 16, 1, 2, 3, 4, 5 },
            { 306 * 16, 213 * 16, 6, 7, 8, 9, 10 } }};
        const auto original = scope;
        const std::array<MGS1HUDCommon::Range, 1> ranges {{ { 0, 2, 0 } }};
        assert(MGS1HUDBar::Tracker::TransformGroup(scope.data(), 2, ranges, 0.75, 0));
        for (unsigned i = 0; i < scope.size(); ++i) {
            assert(scope[i].X == original[i].X * 3 / 4);
            scope[i].X = original[i].X;
            assert(std::memcmp(&scope[i], &original[i], sizeof(Vertex)) == 0);
        }
    }
    for (int origin : { 0, 320 })
    for (const auto &position : std::array<std::array<int, 2>, 6> {{
        { 12, 128 }, { 12, 172 }, { 68, 216 }, { 124, 216 }, { 180, 216 }, { 12, 216 }
    }})
    {
        using PanelPart = MGS1HUDPanel::Part;
        const auto xy = MGS1HUDCommon::XY;
        const int left = position[0], top = position[1];
        const bool selected = left == 12 && top == 216;
        MGS1HUDPanel::Tracker panel;
        const auto accept = [&](std::array<uint32_t, 4> packet, unsigned length, PanelPart expected)
        {
            for (unsigned index = 0; index < length; ++index)
                assert(panel.AcceptWord(packet[index], index, packet.data(), 0xE3000000u + origin,
                    0xE403FD3Fu + origin, 0xE5000000u + origin, origin)
                    == (index + 1 == length ? expected : PanelPart::None));
        };
        assert(panel.Accept({ 0x62000000u, xy(-38, 217), 0x00130023u }) == PanelPart::None);
        accept({ selected ? 0x62800000u : 0x62000000u, xy(left + 14, top + 1), 0x00130023u }, 3, PanelPart::Primitive);
        accept({ 0x60000000u, xy(left, top + 20), 0x00090033u }, 3, PanelPart::Primitive);
        accept({ 0x60000000u, xy(left + 49, top + 1), 0x00130002u }, 3, PanelPart::Primitive);
        accept({ 0x60000000u, xy(left, top), 0x0014000Eu }, 3, PanelPart::Primitive);
        accept({ 0x60000000u, xy(left + 4, top), 0x0001002Fu }, 3, PanelPart::Primitive);
        if (selected)
        {
            auto selectedIcon = panel;
            assert(selectedIcon.Accept({ 0x64808080u, xy(left + 14, top + 3), 0x793C8040u, 0x000E0018u }) == PanelPart::Primitive);
            auto description = selectedIcon;
            assert(description.Accept({ 0x62000000u, xy(76, 104), 0x005000D2u }) == PanelPart::Complete);
            auto badDescription = selectedIcon;
            assert(badDescription.Accept({ 0x62000000u, xy(77, 104), 0x005000D2u }) == PanelPart::None);
            assert(!badDescription.Stage);
            assert(selectedIcon.Accept({ 0xE100041Fu }) == PanelPart::Complete);
            auto notEmpty = panel;
            assert(notEmpty.Accept({ 0x64808080u, xy(56, 238), 0x7FFCED42u, 0x00050006u }) == PanelPart::Primitive);
            assert(notEmpty.Accept({ 0xE3000000u + origin }, origin) == PanelPart::Complete);
            constexpr std::array<int, 6> positions { 56, 50, 44, 41, 30, 24 };
            constexpr std::array<uint32_t, 6> textures {
                0x7FFCED48u, 0x7FFCED18u, 0x7FFCED72u, 0x7FFCED30u, 0x7FFCED54u, 0x7FFCED4Eu };
            for (unsigned glyph = 0; glyph < positions.size(); ++glyph)
                accept({ 0x64808080u, xy(positions[glyph], top + 22), textures[glyph], 0x00050006u }, 4, PanelPart::Primitive);
        }
        else
        {
            for (unsigned clut : { 0x783Du, 0x787Du, 0x79FCu, 0x79BCu, 0x797Cu, 0x793Cu })
            {
                auto iconVariant = panel;
                assert(iconVariant.Accept({ 0x64404040u, xy(left + 14, top + 3), (clut << 16) | 0x8040u, 0x000E0018u }) == PanelPart::Primitive);
                assert(iconVariant.Accept({ 0xE100041Fu }) == PanelPart::Complete);
            }
            accept({ 0x64404040u, xy(left + 14, top + 3), 0x793C8040u, 0x000E0018u }, 4, PanelPart::Primitive);
        }
        accept({ 0xE3000000u + origin }, 1, PanelPart::Complete);
        assert(!panel.Stage && panel.Left == left && panel.Top == top);
    }
    for (int origin : { 0, 320 })
    {
        MGS1HUDPanel::Tracker empty;
        const auto xy = MGS1HUDCommon::XY;
        assert(empty.Accept({ 0x62000000u, xy(26, 173), 0x00130023u }) == MGS1HUDPanel::Part::Primitive);
        for (const auto &packet : std::array<std::array<uint32_t, 4>, 4> {{
            { 0x60000000u, xy(12, 192), 0x00090033u }, { 0x60000000u, xy(61, 173), 0x00130002u },
            { 0x60000000u, xy(12, 172), 0x0014000Eu }, { 0x60000000u, xy(16, 172), 0x0001002Fu }
        }}) assert(empty.Accept(packet) == MGS1HUDPanel::Part::Primitive);
        constexpr std::array<int, 6> positions { 56, 50, 44, 41, 30, 24 };
        constexpr std::array<uint32_t, 6> textures {
            0x7FFCED48u, 0x7FFCED18u, 0x7FFCED72u, 0x7FFCED30u, 0x7FFCED54u, 0x7FFCED4Eu };
        for (unsigned glyph = 0; glyph < positions.size(); ++glyph)
            assert(empty.Accept({ 0x64808080u, xy(positions[glyph], 194), textures[glyph], 0x00050006u }) == MGS1HUDPanel::Part::Primitive);
        assert(empty.AcceptWord(0xE100041Fu, 0, nullptr, 0xE3000000u + origin,
            0xE403FD3Fu + origin, 0xE5000000u + origin, origin) == MGS1HUDPanel::Part::Complete);
    }
    for (unsigned height : { 224u, 240u, 256u })
    for (int left : { 12, 256, 52 })
    for (int top : { 25, static_cast<int>(height) - 40 })
    for (unsigned labelIndex : { 0u, 1u, 2u })
    {
        if (left == 52 && top == 25) continue;
        using PanelPart = MGS1HUDPanel::Part;
        const auto xy = MGS1HUDCommon::XY;
        MGS1HUDPanel::Tracker entering;
        entering.Height = height;
        for (const auto &packet : std::array<std::array<uint32_t, 4>, 5> {{
            { 0x62000000u, xy(left + 14, top + 1), 0x00130023u },
            { 0x60000000u, xy(left, top + 20), 0x00090033u },
            { 0x60000000u, xy(left + 49, top + 1), 0x00130002u },
            { 0x60000000u, xy(left, top), 0x0014000Eu },
            { 0x60000000u, xy(left + 4, top), 0x0001002Fu }
        }})
        {
            assert(entering.Accept(packet) == PanelPart::Primitive);
        }
        const std::array<std::array<uint32_t, 4>, 9> psgPackets {{
            { 0x64808080u, xy(left + 44, top + 22), 0x7FFCE806u, 0x00050006u },
            { 0x64808080u, xy(left + 38, top + 22), 0x7FFCED24u, 0x00050006u },
            { 0x64808080u, xy(left + 32, top + 22), 0x7FFCED6Cu, 0x00050006u },
            { 0x64808080u, xy(left + 26, top + 22), 0x7FFCED5Au, 0x00050006u },
            { 0x64575757u, xy(left + 22, top + 11), 0x7FFCE8AEu, 0x00070006u },
            { 0x64575757u, xy(left + 28, top + 11), 0x7FFCE8C0u, 0x00070006u },
            { 0x64575757u, xy(left + 16, top + 11), 0x7FFCE8E0u, 0x00070006u },
            { 0x64575757u, xy(left + 4, top + 11), 0x7FFCE8A8u, 0x00070006u },
            { 0x64575757u, xy(left + 10, top + 11), 0x7FFCE8D2u, 0x00070006u }
        }};
        const std::array<std::array<uint32_t, 4>, 11> nikitaPackets {{
            { 0x64808080u, xy(left + 44, top + 22), 0x7FFCED00u, 0x00050006u },
            { 0x64808080u, xy(left + 38, top + 22), 0x7FFCED72u, 0x00050006u },
            { 0x64808080u, xy(left + 35, top + 22), 0x7FFCED30u, 0x00050006u },
            { 0x64808080u, xy(left + 28, top + 22), 0x7FFCED3Cu, 0x00050006u },
            { 0x64808080u, xy(left + 25, top + 22), 0x7FFCED30u, 0x00050006u },
            { 0x64808080u, xy(left + 18, top + 22), 0x7FFCED4Eu, 0x00050006u },
            { 0x64575757u, xy(left + 22, top + 11), 0x7FFCE8AEu, 0x00070006u },
            { 0x64575757u, xy(left + 28, top + 11), 0x7FFCE8A8u, 0x00070006u },
            { 0x64575757u, xy(left + 16, top + 11), 0x7FFCE8E0u, 0x00070006u },
            { 0x64575757u, xy(left + 4, top + 11), 0x7FFCE8AEu, 0x00070006u },
            { 0x64575757u, xy(left + 10, top + 11), 0x7FFCE8A8u, 0x00070006u }
        }};
        const std::array<std::array<uint32_t, 4>, 11> stunPackets {{
            { 0x64808080u, xy(left + 44, top + 22), 0x7FFCED24u, 0x00050006u },
            { 0x64808080u, xy(left + 41, top + 22), 0x7FFCE83Cu, 0x00050006u },
            { 0x64808080u, xy(left + 34, top + 22), 0x7FFCED4Eu, 0x00050006u },
            { 0x64808080u, xy(left + 28, top + 22), 0x7FFCED78u, 0x00050006u },
            { 0x64808080u, xy(left + 22, top + 22), 0x7FFCED72u, 0x00050006u },
            { 0x64808080u, xy(left + 16, top + 22), 0x7FFCED6Cu, 0x00050006u },
            { 0x64575757u, xy(left + 22, top + 11), 0x7FFCE8A8u, 0x00070006u },
            { 0x64575757u, xy(left + 28, top + 11), 0x7FFCE8C6u, 0x00070006u },
            { 0x64575757u, xy(left + 16, top + 11), 0x7FFCE8E0u, 0x00070006u },
            { 0x64575757u, xy(left + 4, top + 11), 0x7FFCE8A2u, 0x00070006u },
            { 0x64575757u, xy(left + 10, top + 11), 0x7FFCE8C0u, 0x00070006u }
        }};
        const std::array<std::span<const std::array<uint32_t, 4>>, 3> labels {
            psgPackets, nikitaPackets, stunPackets };
        const auto label = labels[labelIndex];
        const bool column = left != 52 && top == 25;
        const std::array<uint32_t, 4> noUseBanner {
            0x64808080u, xy(left, top + 4), 0x78BCB000u, 0x000B0038u };
        auto name = entering;
        for (unsigned glyph = 0; glyph < (labelIndex == 0 ? 4u : 6u); ++glyph) name.Accept(label[glyph]);
        assert(name.CompleteText() && !name.Icon);
        for (unsigned currentDigits = 1; currentDigits <= 4; ++currentDigits)
        for (unsigned totalDigits = 1; totalDigits <= 4; ++totalDigits)
        for (uint32_t color : { 0x64575757u, 0x64002080u })
        {
            if (currentDigits + totalDigits > 6) continue;
            auto quantity = name;
            for (unsigned digit = 0; digit < totalDigits; ++digit)
                quantity.Accept({ color, xy(left + 10 + 6 * static_cast<int>(currentDigits + digit), top + 11),
                    0x7FFCE89Cu + digit * 6, 0x00070006u });
            assert(!quantity.CompleteText());
            quantity.Accept({ color, xy(left + 4 + 6 * static_cast<int>(currentDigits), top + 11),
                0x7FFCE8E0u, 0x00070006u });
            assert(!quantity.CompleteText());
            for (unsigned digit = 0; digit < currentDigits; ++digit)
                quantity.Accept({ color, xy(left + 4 + 6 * static_cast<int>(digit), top + 11),
                    0x7FFCE89Cu + digit * 6, 0x00070006u });
            assert(quantity.CompleteText());
            assert(quantity.Accept({ 0xE100041Fu }) == PanelPart::Complete);
        }
        auto timer = name;
        timer.Accept({ 0x64808080u, xy(left + 14, top + 10), 0x7FFCE8A2u, 0x00070006u });
        assert(timer.Accept({ 0xE100041Fu }) == PanelPart::Complete);
        auto level = name;
        level.Accept({ 0x64808080u, xy(left + 20, top + 12), 0x7FFCE8A2u, 0x00070006u });
        auto missingLevelText = level;
        assert(missingLevelText.Accept({ 0xE100041Fu }) == PanelPart::None);
        for (const auto &packet : std::array<std::array<uint32_t, 4>, 3> {{
            { 0x64808080u, xy(left + 17, top + 14), 0x7FFCE83Cu, 0x00050006u },
            { 0x64808080u, xy(left + 10, top + 14), 0x7FFCED7Eu, 0x00050006u },
            { 0x64808080u, xy(left + 4, top + 14), 0x7FFCED42u, 0x00050006u }
        }}) level.Accept(packet);
        assert(level.Accept({ 0xE100041Fu }) == PanelPart::Complete);
        if (labelIndex == 0)
        {
            constexpr std::array<unsigned, 4> digits { 4, 5, 7, 8 };
            for (unsigned ammo = 0; ammo < 10000; ++ammo)
            {
                auto packets = psgPackets;
                unsigned value = ammo;
                for (unsigned glyph : digits)
                {
                    packets[glyph][2] = 0x7FFCE89Cu + 6 * (value % 10);
                    value /= 10;
                }
                auto variant = entering;
                for (const auto &packet : packets) variant.Accept(packet);
                assert(variant.Accept({ 0xE100041Fu }) == PanelPart::Complete);
                assert(variant.CompleteText() && !variant.Icon && variant.Sprites == 9
                    && variant.Anchor == (left == 256 ? 320 : left == 12 ? 0 : -1)
                    && variant.MenuAnchor == (column ? left == 256 ? 320 : 0 : -1));
            }
            for (unsigned glyph : digits)
            for (uint32_t texture : { 0x7FFCE896u, 0x7FFCE8D8u, 0x7FFCE8E0u, 0x7FBCE89Cu })
            {
                auto variant = entering;
                auto packets = psgPackets;
                packets[glyph][2] = texture;
                for (const auto &packet : packets) variant.Accept(packet);
                assert(variant.Accept({ 0xE100041Fu }) == PanelPart::None);
            }
            auto digitSlash = entering;
            auto packets = psgPackets;
            packets[6][2] = 0x7FFCE89Cu;
            for (const auto &packet : packets) digitSlash.Accept(packet);
            assert(digitSlash.Accept({ 0xE100041Fu }) == PanelPart::None);
        }
        for (bool noUse : { false, true })
        for (unsigned changedGlyph = 0; changedGlyph <= label.size(); ++changedGlyph)
        for (unsigned field = 0; field < 4; ++field)
        {
            auto variant = entering;
            for (unsigned glyph = 0; glyph < label.size(); ++glyph)
            {
                auto packet = label[glyph];
                if (glyph == changedGlyph) ++packet[field];
                variant.Accept(packet);
            }
            if (noUse) variant.Accept(noUseBanner);
            const auto part = variant.Accept({ 0xE100041Fu });
            assert(part == (changedGlyph == label.size()
                ? PanelPart::Complete : PanelPart::None));
            if (part == PanelPart::Complete)
            {
                assert(!variant.Icon && variant.CompleteText()
                    && variant.MenuAnchor == (column ? left == 256 ? 320 : 0 : -1));
                assert(variant.Sprites == label.size() + (noUse ? 1u : 0u));
            }
        }
        for (unsigned field = 0; field < noUseBanner.size(); ++field)
        {
            auto variant = entering;
            for (const auto &packet : label) variant.Accept(packet);
            auto changed = noUseBanner;
            ++changed[field];
            assert(variant.Accept(changed) == PanelPart::None && variant.Failed);
            assert(variant.Accept({ 0xE100041Fu }) == PanelPart::None);
        }
        auto repeatedBanner = entering;
        for (const auto &packet : label) repeatedBanner.Accept(packet);
        repeatedBanner.Accept(noUseBanner);
        assert(repeatedBanner.Accept(noUseBanner) == PanelPart::None && repeatedBanner.Failed);
        auto earlyBanner = entering;
        for (unsigned glyph = 0; glyph + 1 < label.size(); ++glyph) earlyBanner.Accept(label[glyph]);
        assert(earlyBanner.Accept(noUseBanner) == PanelPart::None && earlyBanner.Failed);
        auto truncated = entering;
        for (unsigned glyph = 0; glyph + 1 < label.size(); ++glyph) truncated.Accept(label[glyph]);
        assert(truncated.Accept({ 0xE100041Fu }) == PanelPart::None && truncated.Failed);
        auto extra = entering;
        for (const auto &packet : label) extra.Accept(packet);
        extra.Accept(label.back());
        assert(extra.Accept({ 0xE100041Fu }) == PanelPart::None && extra.Failed);
    }
    std::array<Vertex, 2> menuSpacing {{ { 192, 3456, 0, 0, 0, 0, 0 }, { 1088, 3456, 0, 0, 0, 0, 0 } }};
    for (int origin : { 0, 320 })
    for (bool column : { false, true })
    for (int position = column ? 0 : 12; position <= (column ? 216 : 236); ++position)
    {
        MGS1HUDPanel::Tracker moving;
        const auto xy = MGS1HUDCommon::XY;
        const int left = column ? 12 : position;
        const int top = column ? position : 216;
        for (const auto &packet : std::array<std::array<uint32_t, 4>, 6> {{
            { 0x62000000u, xy(left + 14, top + 1), 0x00130023u },
            { 0x60000000u, xy(left, top + 20), 0x00090033u },
            { 0x60000000u, xy(left + 49, top + 1), 0x00130002u },
            { 0x60000000u, xy(left, top), 0x0014000Eu },
            { 0x60000000u, xy(left + 4, top), 0x0001002Fu },
            { 0x64404040u, xy(left + 14, top + 3), 0x793C8040u, 0x000E0018u }
        }})
        {
            const unsigned length = packet[0] >> 24 == 0x64 ? 4 : 3;
            for (unsigned index = 0; index < length; ++index)
                assert(moving.AcceptWord(packet[index], index, packet.data(), 0xE3000000u + origin,
                    0xE403FD3Fu + origin, 0xE5000000u + origin, origin)
                    == (index + 1 == length ? MGS1HUDPanel::Part::Primitive : MGS1HUDPanel::Part::None));
        }
        assert(moving.AcceptWord(0xE100041Fu, 0, nullptr, 0xE3000000u + origin,
            0xE403FD3Fu + origin, 0xE5000000u + origin, origin) == MGS1HUDPanel::Part::Complete);
        assert(moving.Left == left && moving.Top == top);
    }
    for (const auto &position : std::array<std::array<int, 2>, 5> {{
        { -52, 216 }, { 321, 216 }, { 12, -1 }, { 12, 217 }, { 13, 172 }
    }})
    {
        MGS1HUDPanel::Tracker outside;
        assert(outside.Accept({ 0x62000000u, MGS1HUDCommon::XY(position[0] + 14, position[1] + 1),
            0x00130023u }) == MGS1HUDPanel::Part::None);
    }
    for (int origin : { 0, 320 })
    {
        using PanelPart = MGS1HUDPanel::Part;
        MGS1HUDPanel::Tracker right;
        const auto xy = MGS1HUDCommon::XY;
        const auto frame = [&](int left, int top, bool selected)
        {
            for (const auto &packet : std::array<std::array<uint32_t, 4>, 5> {{
                { selected ? 0x62800000u : 0x62000000u, xy(left + 14, top + 1), 0x00130023u },
                { 0x60000000u, xy(left, top + 20), 0x00090033u },
                { 0x60000000u, xy(left + 49, top + 1), 0x00130002u },
                { 0x60000000u, xy(left, top), 0x0014000Eu },
                { 0x60000000u, xy(left + 4, top), 0x0001002Fu }
            }})
                for (unsigned index = 0; index < 3; ++index)
                    assert(right.AcceptWord(packet[index], index, packet.data(), 0xE3000000u + origin,
                        0xE403FD3Fu + origin, 0xE5000000u + origin, origin)
                        == (index == 2 ? PanelPart::Primitive : PanelPart::None));
        };
        for (int priorAnchor : { 0, 320 })
        for (int left : { 228, 242 })
        {
            right.MenuAnchor = priorAnchor;
            const int equippedLeft = priorAnchor ? 272 : -4;
            frame(equippedLeft, 216, false);
            assert(right.Accept({ 0x64808080u, xy(equippedLeft + 26, 216),
                priorAnchor ? 0x787C9800u : 0x783C8000u, 0x0014000Cu }) == PanelPart::Primitive);
            assert(right.Accept({ 0xE100041Fu }) == PanelPart::Complete);
            assert(right.Anchor == priorAnchor && right.MenuAnchor == -1);
            frame(left, 216, false);
            assert(right.Anchor == -1);
            for (const auto &packet : std::array<std::array<uint32_t, 4>, 2> {{
                { 0x64808080u, xy(left + 26, 216), 0x787C9800u, 0x0014000Cu },
                { 0xE100041Fu }
            }})
                assert(right.Accept(packet) == (packet[0] >> 24 == 0x64 ? PanelPart::Primitive : PanelPart::Complete));
            assert(right.Anchor == -1);
        }
        frame(200, 216, false);
        assert(right.Anchor == -1);
        constexpr std::array<int, 6> offsets { 44, 38, 32, 29, 18, 12 };
        constexpr std::array<uint32_t, 6> textures {
            0x7FFCED48u, 0x7FFCED18u, 0x7FFCED72u, 0x7FFCED30u, 0x7FFCED54u, 0x7FFCED4Eu };
        for (unsigned glyph = 0; glyph < offsets.size(); ++glyph)
            assert(right.Accept({ 0x64808080u, xy(200 + offsets[glyph], 238), textures[glyph], 0x00050006u }) == PanelPart::Primitive);
        assert(right.Accept({ 0xE100041Fu }) == PanelPart::Complete && right.Anchor == -1);
        std::array<Vertex, 2> pending {{ { 3200, 3456, 0, 1, 2, 3, 4 }, { 4096, 2752, 0, 1, 2, 3, 4 } }};
        const std::array<MGS1HUDCommon::Range, 2> pendingRanges {{ { 0, 1, 0 }, { 1, 1, 0 } }};
        assert(!MGS1HUDBar::Tracker::TransformGroup(pending.data(), 2, pendingRanges, .75, right.Anchor));
        assert(pending[0].X == 3200 && pending[1].X == 4096);
        frame(256, 172, false);
        assert(right.Anchor == 320);
        assert(right.Accept({ 0x64404040u, xy(283, 172), 0x797C8080u, 0x0015000Cu }) == PanelPart::Primitive);
        assert(right.Accept({ 0xE100041Fu }) == PanelPart::Complete);
        assert(MGS1HUDBar::Tracker::TransformGroup(pending.data(), 2, pendingRanges, .75, right.Anchor));
        assert(pending[0].X == 3680 && pending[1].X == 4352);
        for (int left = 32; left <= 256; ++left)
        {
            frame(left, 216, false);
            assert(right.Anchor == 320);
            assert(right.Accept({ 0x64404040u, xy(left + 14, 219), 0x793C8040u, 0x000C0018u }) == PanelPart::Primitive);
            assert(right.Accept({ 0xE100041Fu }) == PanelPart::Complete);
        }
        for (int top = 84; top <= 216; ++top)
        {
            frame(256, top, false);
            assert(right.Anchor == 320);
            assert(right.Accept({ 0x64404040u, xy(270, top + 3), 0x797C8080u, 0x0015000Cu }) == PanelPart::Primitive);
            assert(right.Accept({ 0xE100041Fu }) == PanelPart::Complete);
        }
        frame(256, 216, true);
        assert(right.Accept({ 0x64808080u, xy(280, 219), 0x793C8040u, 0x000C0018u }) == PanelPart::Primitive);
        auto badDescription = right;
        assert(badDescription.Accept({ 0x62000000u, xy(35, 104), 0x005000D2u }) == PanelPart::None);
        assert(badDescription.Failed && badDescription.Anchor == -1);
        assert(right.Accept({ 0x62000000u, xy(34, 104), 0x005000D2u }) == PanelPart::Complete);
        assert(right.Anchor == 320);
        assert(right.Accept({ 0xE3000000u + origin }, origin) == PanelPart::None);
        assert(right.Failed && right.Anchor == -1);
        frame(12, 216, false);
        assert(right.Anchor == 0);
        assert(right.Accept({ 0x64808080u, xy(38, 216), 0x783C8000u, 0x0014000Cu }) == PanelPart::Primitive);
        assert(right.Accept({ 0xE100041Fu }) == PanelPart::Complete && right.MenuAnchor == -1);
        frame(12, 114, false);
        assert(right.Accept({ 0x64404040u, xy(26, 117), 0x793C8040u, 0x000C0018u }) == PanelPart::Primitive);
        assert(right.Accept({ 0xE100041Fu }) == PanelPart::Complete && right.MenuAnchor == 0);
        for (int left : { 263, 207, 151, 95, 39, 161, 105, 49 })
        {
            frame(left, 216, false);
            assert(right.Anchor == (left > 256 ? 320 : 0));
            assert(right.Accept({ 0x64404040u, xy(left + 14, 219), 0x793C8040u, 0x000C0018u }) == PanelPart::Primitive);
            assert(right.Anchor == 0 && !right.Departing);
            assert(right.Accept({ 0xE100041Fu }) == PanelPart::Complete && right.MenuAnchor == 0);
        }
        assert(right.Accept({ 0xE3000000u + origin }, origin) == PanelPart::None);
        assert(right.MenuAnchor == -1);
    }
    const std::array<MGS1HUDCommon::Range, 1> menuRange {{ { 0, 2, 0 } }};
    for (int origin : { 0, 320 })
    for (int anchor : { 0, 320 })
    for (int left = anchor ? 257 : -51; left <= (anchor ? 320 : 11); ++left)
    {
        using PanelPart = MGS1HUDPanel::Part;
        const auto xy = MGS1HUDCommon::XY;
        MGS1HUDPanel::Tracker departing;
        assert(departing.Accept({ 0x62000000u, xy(left + 14, 217), 0x00130023u }) == PanelPart::Primitive);
        assert(departing.Departing && departing.Anchor == anchor);
        for (const auto &packet : std::array<std::array<uint32_t, 4>, 4> {{
            { 0x60000000u, xy(left, 236), 0x00090033u },
            { 0x60000000u, xy(left + 49, 217), 0x00130002u },
            { 0x60000000u, xy(left, 216), 0x0014000Eu },
            { 0x60000000u, xy(left + 4, 216), 0x0001002Fu }
        }}) assert(departing.Accept(packet) == PanelPart::Primitive);
        auto wrongSide = departing;
        assert(wrongSide.Accept({ 0x64808080u, xy(left + 27, 216),
            anchor ? 0x783C8000u : 0x787C9800u, 0x0015000Cu }) == PanelPart::None && wrongSide.Failed);
        auto menuIcon = departing;
        auto rationIcon = departing;
        assert(menuIcon.Accept({ 0x64808080u, xy(left + 27, 216), 0x793C8040u, 0x0015000Cu }) == PanelPart::Primitive);
        assert(menuIcon.Anchor == -1 && !menuIcon.Departing);
        assert(menuIcon.Accept({ 0xE100041Fu }) == PanelPart::Complete && menuIcon.MenuAnchor == -1);
        std::array<Vertex, 1> unanchored {{ { static_cast<short>(left * 16), 3456, 1, 2, 3, 4, 5 } }};
        const auto beforeUnanchored = unanchored;
        const std::array<MGS1HUDCommon::Range, 1> unanchoredRange {{ { 0, 1, 0 } }};
        assert(!MGS1HUDBar::Tracker::TransformGroup(unanchored.data(), 1, unanchoredRange, .75, menuIcon.Anchor));
        assert(unanchored[0].X == beforeUnanchored[0].X);
        const int columnLeft = anchor ? 12 : 256;
        for (const auto &packet : std::array<std::array<uint32_t, 4>, 5> {{
            { 0x62000000u, xy(columnLeft + 14, 129), 0x00130023u },
            { 0x60000000u, xy(columnLeft, 148), 0x00090033u },
            { 0x60000000u, xy(columnLeft + 49, 129), 0x00130002u },
            { 0x60000000u, xy(columnLeft, 128), 0x0014000Eu },
            { 0x60000000u, xy(columnLeft + 4, 128), 0x0001002Fu }
        }}) assert(menuIcon.Accept(packet) == PanelPart::Primitive);
        assert(menuIcon.Accept({ 0x64404040u, xy(columnLeft + 14, 131), 0x793C8040u, 0x000C0018u }) == PanelPart::Primitive);
        assert(menuIcon.Accept({ 0xE100041Fu }) == PanelPart::Complete && menuIcon.Anchor == 320 - anchor);
        assert(MGS1HUDBar::Tracker::TransformGroup(unanchored.data(), 1, unanchoredRange, .75, menuIcon.Anchor));
        assert(unanchored[0].X == static_cast<short>((menuIcon.Anchor * .25 + left * .75) * 16));
        auto crossing = departing;
        crossing.MenuAnchor = 320 - anchor;
        assert(crossing.Accept({ 0x64808080u, xy(left + 27, 216), 0x793C8040u, 0x0015000Cu }) == PanelPart::Primitive);
        assert(crossing.Anchor == 320 - anchor && !crossing.Departing);
        assert(crossing.Accept({ 0xE100041Fu }) == PanelPart::Complete && crossing.MenuAnchor == 320 - anchor);
        auto sameSide = departing;
        sameSide.MenuAnchor = anchor;
        assert(sameSide.Accept({ 0x64808080u, xy(left + 27, 216), 0x793C8040u, 0x0015000Cu }) == PanelPart::None);
        assert(rationIcon.Accept({ 0x64808080u, xy(left + 22, 217), 0x787D98C0u, 0x00120014u }) == PanelPart::Primitive);
        assert(rationIcon.Anchor == -1 && !rationIcon.Departing);
        auto missingIcon = departing;
        assert(missingIcon.Accept({ 0x64808080u, xy(left + 10, 238), 0x7FFCED42u, 0x00050006u }) == PanelPart::Primitive);
        assert(missingIcon.Accept({ 0xE3000000u + origin }, origin) == PanelPart::None);
        constexpr std::array<int, 6> emptyPositions { 44, 38, 32, 29, 18, 12 };
        constexpr std::array<uint32_t, 6> emptyTextures {
            0x7FFCED48u, 0x7FFCED18u, 0x7FFCED72u, 0x7FFCED30u, 0x7FFCED54u, 0x7FFCED4Eu };
        for (int menuAnchor : { -1, 0, 320 })
        {
            auto empty = departing;
            empty.MenuAnchor = menuAnchor;
            for (unsigned glyph = 0; glyph < emptyPositions.size(); ++glyph)
                assert(empty.Accept({ 0x64808080u, xy(left + emptyPositions[glyph], 238),
                    emptyTextures[glyph], 0x00050006u }) == PanelPart::Primitive);
            assert(empty.Accept({ 0xE3000000u + origin }, origin)
                == (menuAnchor == anchor ? PanelPart::None : PanelPart::Complete));
            if (menuAnchor != anchor)
            {
                assert(empty.Anchor == menuAnchor && empty.MenuAnchor == menuAnchor
                    && !empty.Departing && !empty.Icon && empty.EmptyLabel);
                std::array<Vertex, 1> vertex {{ { static_cast<short>(left * 16), 3456, 1, 2, 3, 4, 5 } }};
                assert(MGS1HUDBar::Tracker::TransformGroup(vertex.data(), 1, unanchoredRange, .75, empty.Anchor)
                    == (menuAnchor >= 0));
                assert(vertex[0].X == (menuAnchor < 0 ? left * 16
                    : std::lround(menuAnchor * 16 + (left * 16 - menuAnchor * 16) * .75)));
                if (menuAnchor < 0)
                {
                    for (const auto &packet : std::array<std::array<uint32_t, 4>, 6> {{
                        { 0x62000000u, xy(columnLeft + 14, 129), 0x00130023u },
                        { 0x60000000u, xy(columnLeft, 148), 0x00090033u },
                        { 0x60000000u, xy(columnLeft + 49, 129), 0x00130002u },
                        { 0x60000000u, xy(columnLeft, 128), 0x0014000Eu },
                        { 0x60000000u, xy(columnLeft + 4, 128), 0x0001002Fu },
                        { 0x64404040u, xy(columnLeft + 14, 131), 0x793C8040u, 0x000C0018u }
                    }}) assert(empty.Accept(packet) == PanelPart::Primitive);
                    assert(empty.Accept({ 0xE100041Fu }) == PanelPart::Complete && empty.Anchor == 320 - anchor);
                    assert(MGS1HUDBar::Tracker::TransformGroup(vertex.data(), 1, unanchoredRange, .75, empty.Anchor));
                    assert(vertex[0].X == std::lround(empty.Anchor * 16 + (left * 16 - empty.Anchor * 16) * .75));
                }
            }
        }
        for (unsigned glyphCount : { 5u, 7u })
        {
            auto invalidEmpty = departing;
            for (unsigned glyph = 0; glyph < glyphCount; ++glyph)
            {
                const unsigned index = glyph % emptyPositions.size();
                invalidEmpty.Accept({ 0x64808080u, xy(left + emptyPositions[index], 238),
                    emptyTextures[index], 0x00050006u });
            }
            assert(invalidEmpty.Accept({ 0xE3000000u + origin }, origin) == PanelPart::None);
        }
        for (unsigned changedGlyph = 0; changedGlyph < emptyPositions.size(); ++changedGlyph)
        for (unsigned field = 0; field < 4; ++field)
        {
            auto invalidEmpty = departing;
            for (unsigned glyph = 0; glyph < emptyPositions.size(); ++glyph)
            {
                std::array<uint32_t, 4> packet {
                    0x64808080u, xy(left + emptyPositions[glyph], 238), emptyTextures[glyph], 0x00050006u };
                if (glyph == changedGlyph) ++packet[field];
                invalidEmpty.Accept(packet);
            }
            assert(invalidEmpty.Accept({ 0xE3000000u + origin }, origin) == PanelPart::None);
        }
        assert(departing.Accept({ 0x64808080u, xy(left + 27, 216),
            anchor ? 0x787C9800u : 0x783C8000u, 0x0015000Cu }) == PanelPart::Primitive);
        assert(departing.Accept({ 0xE3000000u + origin }, origin) == PanelPart::Complete);
        std::array<Vertex, 2> moving {{
            { static_cast<short>(left * 16), 3456, 1, 2, 3, 4, 5 },
            { static_cast<short>((left + 51) * 16), 3920, 6, 7, 8, 9, 10 }
        }};
        const auto originalMoving = moving;
        assert(MGS1HUDBar::Tracker::TransformGroup(moving.data(), 2, menuRange, .75, departing.Anchor));
        for (unsigned i = 0; i < moving.size(); ++i)
        {
            assert(moving[i].X == std::lround(anchor * 16 + (originalMoving[i].X - anchor * 16) * .75));
            assert(moving[i].Y == originalMoving[i].Y && moving[i].Perspective == originalMoving[i].Perspective
                && moving[i].U == originalMoving[i].U && moving[i].V == originalMoving[i].V
                && moving[i].Color == originalMoving[i].Color && moving[i].Texture == originalMoving[i].Texture);
        }
    }
    assert(MGS1HUDBar::Tracker::TransformGroup(menuSpacing.data(), 2, menuRange, .75));
    assert(menuSpacing[0].X == 144 && menuSpacing[1].X == 816 && menuSpacing[1].X - menuSpacing[0].X == 672);
    for (int anchor : { 0, 320 })
    {
        std::array<Vertex, 2> panelVertices {{ { 4096, 3456, 3, 4, 5, 6, 7 }, { 4912, 3920, 4, 5, 6, 7, 8 } }};
        const auto originalPanel = panelVertices;
        const std::array<MGS1HUDCommon::Range, 2> panelRanges {{ { 0, 1, 0 }, { 1, 1, 0 } }};
        const std::array<MGS1HUDCommon::Range, 2> invalidPanelRanges {{ { 0, 1, 0 }, { 1, 1, 269 } }};
        assert(!MGS1HUDBar::Tracker::TransformGroup(panelVertices.data(), 2, invalidPanelRanges, .75, anchor));
        assert(panelVertices[0].X == originalPanel[0].X && panelVertices[1].X == originalPanel[1].X);
        assert(MGS1HUDBar::Tracker::TransformGroup(panelVertices.data(), 2, panelRanges, .75, anchor));
        assert(panelVertices[0].X == (anchor ? 4352 : 3072));
        assert(panelVertices[1].X == (anchor ? 4964 : 3684));
        assert(panelVertices[1].X - panelVertices[0].X == 612);
        for (unsigned index = 0; index < panelVertices.size(); ++index)
        {
            assert(panelVertices[index].Y == originalPanel[index].Y && panelVertices[index].Perspective == originalPanel[index].Perspective);
            assert(panelVertices[index].U == originalPanel[index].U && panelVertices[index].V == originalPanel[index].V);
            assert(panelVertices[index].Color == originalPanel[index].Color && panelVertices[index].Texture == originalPanel[index].Texture);
        }
    }
}

static void TestTransforms()
{
    using namespace MGS1HUDRadar;
    using Vertex = TestVertex;
    std::array<Vertex, 2> lifeVertices {{ { 256, 272, 3, 4, 5, 6, 7 }, { 768, 352, 4, 5, 6, 7, 8 } }};
    const auto originalLife = lifeVertices;
    const std::array<MGS1HUDCommon::Range, 2> lifeRanges {{ { 0, 1, 0 }, { 1, 1, 0 } }};
    const std::array<MGS1HUDCommon::Range, 2> invalidLifeRanges {{ { 0, 1, 0 }, { 2, 1, 0 } }};
    assert(!MGS1HUDBar::Tracker::TransformGroup(lifeVertices.data(), 2, invalidLifeRanges, .75));
    assert(lifeVertices[0].X == originalLife[0].X && lifeVertices[1].X == originalLife[1].X);
    assert(!MGS1HUDBar::Tracker::TransformGroup(lifeVertices.data(), 2, lifeRanges, 0));
    assert(!MGS1HUDBar::Tracker::TransformGroup(lifeVertices.data(), 2, lifeRanges, std::numeric_limits<double>::quiet_NaN()));
    assert(MGS1HUDBar::Tracker::TransformGroup(lifeVertices.data(), 2, lifeRanges, .75));
    assert(lifeVertices[0].X == 192 && lifeVertices[1].X == 576);
    for (unsigned index = 0; index < lifeVertices.size(); ++index)
    {
        assert(lifeVertices[index].Y == originalLife[index].Y && lifeVertices[index].Perspective == originalLife[index].Perspective);
        assert(lifeVertices[index].U == originalLife[index].U && lifeVertices[index].V == originalLife[index].V);
        assert(lifeVertices[index].Color == originalLife[index].Color && lifeVertices[index].Texture == originalLife[index].Texture);
    }
    std::array<Vertex, 2> vertices {{ { -544, 8, 3, 4, 5, 6, 7 }, { 3744, 9, 4, 5, 6, 7, 8 } }};
    const auto original = vertices;
    std::array<uint32_t, 5> nativeClip { 4, 235, 16, 69, 52 };
    const std::array<Clip, 1> nativeClips {{ { 0, 235, 69 } }};
    const auto originalClip = nativeClip;
    const std::array<MGS1HUDCommon::Range, 2> ranges {{ { 0, 1, 269 }, { 1, 1, 0 } }};
    const std::array<MGS1HUDCommon::Range, 2> invalidRanges {{ { 0, 1, 269 }, { 2, 1, 0 } }};
    assert(!TransformGroup(vertices.data(), 2, invalidRanges, nativeClip.data(), 5, nativeClips, .75));
    assert(vertices[0].X == original[0].X && vertices[1].X == original[1].X && nativeClip == originalClip);
    nativeClip[3] = 70;
    assert(!TransformGroup(vertices.data(), 2, ranges, nativeClip.data(), 5, nativeClips, .75));
    assert(vertices[0].X == original[0].X && vertices[1].X == original[1].X);
    nativeClip = originalClip;
    assert(TransformGroup(vertices.data(), 2, ranges, nativeClip.data(), 5, nativeClips, .75));
    assert(vertices[0].X == -204 && vertices[1].X == 4088);
    for (unsigned index = 0; index < vertices.size(); ++index)
    {
        assert(vertices[index].Y == original[index].Y && vertices[index].Perspective == original[index].Perspective);
        assert(vertices[index].U == original[index].U && vertices[index].V == original[index].V);
        assert(vertices[index].Color == original[index].Color && vertices[index].Texture == original[index].Texture);
    }
    assert((nativeClip == std::array<uint32_t, 5> { 4, 256, 16, 52, 52 }));
    auto counter = CounterVertices;
    const auto originalCounter = counter;
    const auto &counterRange = CounterRanges;
    nativeClip = originalClip;
    assert(TransformGroup(counter.data(), 4, counterRange, nativeClip.data(), 5, nativeClips, .75));
    assert(counter[0].X == 396 && counter[1].X == 516 && counter[1].X - counter[0].X == 120);
    for (unsigned index = 0; index < counter.size(); ++index)
    {
        assert(counter[index].Y == originalCounter[index].Y && counter[index].U == originalCounter[index].U);
        assert(counter[index].V == originalCounter[index].V && counter[index].Color == originalCounter[index].Color);
        assert(counter[index].Texture == originalCounter[index].Texture);
    }
    auto sweepVertices = originalCounter;
    std::array<uint32_t, 10> sweepCommands { 4, 235, 16, 16, 52, 4, 251, 16, 53, 52 };
    const std::array<Clip, 2> sweepClips {{ { 0, 235, 16 }, { 5, 251, 53 } }};
    sweepCommands[9] = 51;
    const auto invalidCommands = sweepCommands;
    assert(!TransformGroup(sweepVertices.data(), 4, counterRange, sweepCommands.data(), 10, sweepClips, .75));
    assert(sweepCommands == invalidCommands);
    for (unsigned index = 0; index < sweepVertices.size(); ++index)
        assert(sweepVertices[index].X == originalCounter[index].X);
    sweepCommands[9] = 52;
    assert(TransformGroup(sweepVertices.data(), 4, counterRange, sweepCommands.data(), 10, sweepClips, .75));
    assert((sweepCommands == std::array<uint32_t, 10> { 4, 256, 16, 13, 52, 4, 268, 16, 40, 52 }));
}

static void TestRadar()
{
    using namespace MGS1HUDRadar;
    for (int origin : { 0, 320 })
    {
        for (unsigned width = 0; width <= 69; ++width)
        for (bool cones : { false, true })
        {
            Tracker sweep;
            const uint32_t top = origin + 235 + (16u << 10);
            const uint32_t bottom = origin + 234 + width + (67u << 10);
            const uint32_t offset = origin + 269 + (42u << 11);
            assert(sweep.Accept({ 0x62181800u, 0xFFE6FFDEu, 0x00340045u }, top, bottom, offset, origin) == Part::Interior);
            assert(sweep.Transition == (width < 69));
            if (width < 69) assert(sweep.Split == 235 + width);
            assert(sweep.Accept({ 0x4048A000u, 0, 0 }, top, bottom, offset, origin) == Part::Interior);
            if (cones)
            {
                for (uint32_t color : { 0x3A000808u, 0x3A100000u })
                {
                    const std::array<uint32_t, 8> cone { color, 0x000CFFF8u, 0x00A0A0u, 0,
                        0, 0x00100000u, 0, 0x000C0008u };
                    for (unsigned index = 0; index < cone.size(); ++index)
                        assert(sweep.AcceptWord(cone[index], index, cone.data(), top, bottom, offset, origin)
                            == (index == 7 ? Part::Interior : Part::None));
                    assert(sweep.Seen && !sweep.SweepSeen);
                }
            }
            Tracker missingSweep = sweep;
            const uint32_t nextTop = origin + 235 + width + (16u << 10);
            assert(missingSweep.Accept({ 0xE3000000u + nextTop, 0, 0 }, top, bottom, offset, origin) == Part::None);
            assert(!missingSweep.Seen);
            const uint32_t position = 0xFFE60000u | static_cast<uint16_t>(static_cast<int>(width) - 58);
            assert(sweep.Accept({ 0x3A000000u, position, 0x0048A000u }, top, bottom, offset, origin) == Part::Interior);
            assert(sweep.SweepSeen && sweep.Split == 235 + width);
            if (width < 69)
            {
                Tracker duplicate = sweep;
                assert(duplicate.Accept({ 0x3A000000u, position, 0x0048A000u }, top, bottom, offset, origin) == Part::None);
                assert(!duplicate.Seen);
            }
            assert(sweep.Accept({ 0xE3000000u + nextTop, 0, 0 }, top, bottom, offset, origin) == Part::None);
            const uint32_t nextBottom = origin + 303 + (67u << 10);
            assert(sweep.Accept({ 0xE4000000u + nextBottom, 0, 0 }, nextTop, bottom, offset, origin) == Part::None);
            assert(sweep.Accept({ 0x62181800u, 0xFFE6FFDEu, 0x00340045u }, nextTop, nextBottom, offset, origin) == Part::Interior);
            assert(sweep.StatusPanel && sweep.SliceChange == 3);
            assert(sweep.Accept({ 0x42181800u, 0, 0 }, nextTop, nextBottom, offset, origin) == Part::Interior);
            for (auto command : { 0xE3000000u + origin, 0xE403FD3Fu + origin, 0xE5000000u + origin,
                                  0xE100021Fu, 0xE2000000u, 0xE6000000u })
                assert(sweep.Accept({ command, 0, 0 }, origin, 0x3FD3Fu + origin, origin, origin) == Part::None);
            for (const auto &packet : std::array<std::array<uint32_t, 3>, 4> {{
                { 0x60000000u, 0x004400EAu, 0x00010046u }, { 0x60000000u, 0x000F0130u, 0x00360001u },
                { 0x60000000u, 0x000F00EAu, 0x00010046u }, { 0x60000000u, 0x000F00EAu, 0x00350001u }
            }})
                assert(sweep.Accept(packet, origin, 0x3FD3Fu + origin, origin, origin) == Part::Border);
            assert(!sweep.Seen);
            auto endpointVertices = CounterVertices;
            std::array<uint32_t, 10> endpointCommands { 4, 235, 16, width, 52, 4, 235 + width, 16, 69 - width, 52 };
            const std::array<Clip, 2> endpointClips {{ { 0, 235, width }, { 5, 235 + width, 69 - width } }};
            assert(TransformGroup(endpointVertices.data(), 4, CounterRanges, endpointCommands.data(), 10, endpointClips, .75));
            if (!width) assert(endpointCommands[3] == 0);
            if (width == 69) assert(endpointCommands[8] == 0);
        }
        for (uint32_t background : { 0x620000DEu, 0x62006E6Eu, 0x6248A000u })
        {
            Tracker status;
            const uint32_t top = 0x40EBu + origin;
            const uint32_t bottom = 0x10D2Fu + origin;
            const uint32_t offset = 0x1510Du + origin;
            const std::array<uint32_t, 4> sprite { 0x66808080u, 0x00060010u, 0x5FBE6A80u, 0x0010000Au };
            assert(status.AcceptWord(sprite[3], 3, sprite.data(), top, bottom, offset, origin) == Part::None);
            assert(!status.Seen);
            assert(status.Accept({ background, 0xFFE6FFDEu, 0x00340045u }, top, bottom, offset, origin) == Part::Interior);
            assert(status.StatusPanel);
            const uint32_t line = 0x42000000u | (background & 0xFFFFFFu);
            assert(status.Accept({ line, 0x00130021u, 0x00130063u }, top, bottom, offset, origin) == Part::Interior);
            assert(status.Accept({ 0x62182589u, 0xFFEE0012u, 0x00030033u }, top, bottom, offset, origin) == Part::Interior);
            for (unsigned position = 0; position < sprite.size(); ++position)
                assert(status.AcceptWord(sprite[position], position, sprite.data(), top, bottom, offset, origin)
                    == (position == 3 ? Part::Interior : Part::None));
            for (auto command : { 0xE3000000u + origin, 0xE403FD3Fu + origin, 0xE5000000u + origin,
                                  0xE100021Fu, 0xE2000000u, 0xE6000000u })
                assert(status.Accept({ command, 0, 0 }, origin, 0x3FD3Fu + origin, origin, origin) == Part::None);
            for (const auto &packet : std::array<std::array<uint32_t, 3>, 4> {{
                { 0x60000000u, 0x004400EAu, 0x00010046u }, { 0x60000000u, 0x000F0130u, 0x00360001u },
                { 0x60000000u, 0x000F00EAu, 0x00010046u }, { 0x60000000u, 0x000F00EAu, 0x00350001u }
            }})
                assert(status.Accept(packet, origin, 0x3FD3Fu + origin, origin, origin) == Part::Border);
            assert(!status.Seen && !status.StatusPanel);
            assert(status.Accept({ 0x62000000u, 0x00D9010Eu, 0x00130023u }, origin, 0x3FD3Fu + origin, origin, origin) == Part::None);
            Tracker life;
            assert(life.Accept({ background, 0xFFE6FFDEu, 0x00340045u }, origin, 0x3FD3Fu + origin, origin, origin) == Part::None);
            assert(!life.Seen);
            assert(life.Accept({ 0x6200FFFFu, 0xFFE6FFDEu, 0x00340045u }, top, bottom, offset, origin) == Part::None);
            assert(!life.Seen);
        }
        for (unsigned frame = 0; frame < 8; ++frame)
        {
            Tracker camera;
            const uint32_t top = 0x40EBu + origin;
            const uint32_t bottom = 0x10D2Fu + origin;
            const uint32_t offset = 0x1510Du + origin;
            const std::array<uint32_t, 8> cone { 0x3A000000u, 0x000CFFF8u, 0x0048A000u, 0,
                0, 0x00100000u, 0, 0x000C0008u };
            assert(camera.AcceptWord(cone[0], 0, cone.data(), top, bottom, offset, origin) == Part::None);
            assert(!camera.Seen);
            assert(camera.Accept({ 0x62181800u, 0xFFE6FFDEu, 0x00340045u }, top, bottom, offset, origin) == Part::Interior);
            if (frame >= 2)
            {
                for (unsigned position = 0; position < cone.size(); ++position)
                {
                    const auto part = camera.AcceptWord(cone[position], position, cone.data(), top, bottom, offset, origin);
                    assert(part == (position == 7 ? Part::Interior : Part::None));
                    assert(camera.Seen);
                }
            }
            assert(camera.Accept({ 0x68000000u, 0, 0 }, top, bottom, offset, origin) == Part::Interior);
            for (auto command : { 0xE3000000u + origin, 0xE403FD3Fu + origin, 0xE5000000u + origin,
                                  0xE100021Fu, 0xE2000000u, 0xE6000000u })
                assert(camera.Accept({ command, 0, 0 }, origin, 0x3FD3Fu + origin, origin, origin) == Part::None);
            for (const auto &packet : std::array<std::array<uint32_t, 3>, 4> {{
                { 0x60000000u, 0x004400EAu, 0x00010046u }, { 0x60000000u, 0x000F0130u, 0x00360001u },
                { 0x60000000u, 0x000F00EAu, 0x00010046u }, { 0x60000000u, 0x000F00EAu, 0x00350001u }
            }})
                assert(camera.Accept(packet, origin, 0x3FD3Fu + origin, origin, origin) == Part::Border);
            assert(!camera.Seen);
        }
        Tracker outside;
        assert(outside.Accept({ 0x62181800u, 0xFFE6FFDEu, 0x00340045u }, 0x40EBu + origin,
            0x10D2Fu + origin, 0x1510Du + origin, origin) == Part::Interior);
        assert(outside.Accept({ 0x3A000000u, 0, 0 }, origin, 0x3FD3Fu + origin, origin, origin) == Part::None);
        assert(!outside.Seen);
        Tracker malformed;
        const auto top = 0x40EBu + origin;
        const auto bottom = 0x10D2Fu + origin;
        const auto offset = 0x1510Du + origin;
        assert(malformed.Accept({ 0x68000000u, 0, 0 }, top, bottom, offset, origin) == Part::None);
        assert(malformed.Accept({ 0x62181800u, 0xFFE6FFDEu, 0x00340045u }, top, bottom, offset, origin) == Part::Interior);
        assert(malformed.Accept({ 0xE3000000u + origin, 0, 0 }, top, bottom, offset, origin) == Part::None);
        assert(malformed.Accept({ 0xE5000000u + origin, 0, 0 }, 0, 0, 0, origin) == Part::None);
        assert(!malformed.Seen);
        assert(malformed.Accept({ 0x60000000u, 0x004400EAu, 0x00010046u }, origin, 0x3FD3Fu + origin, origin, origin) == Part::None);
    }
    for (int origin : { 0, 320 })
    for (unsigned height : { 224u, 240u, 256u })
    {
        const uint32_t top = 235u + origin + (16u << 10);
        const uint32_t bottom = 303u + origin + (67u << 10);
        const uint32_t offset = 269u + origin + (42u << 11);
        const std::array<uint32_t, 9> label {
            0x2E808080u, 0xFFE7FFDEu, 0x3BB64CB4u, 0xFFE70025u, 0x00534CFBu,
            0xFFF1FFDEu, 0x060B56B4u, 0xFFF10025u, 0x005656FBu
        };
        const std::array<uint32_t, 6> segment {
            0x4E182589u, 0x0014FFE3u, 0x0014FFE7u, 0x0015FFE8u, 0x0015FFE2u, 0x55555555u
        };
        const auto feed = [&](Tracker &tracker, const auto &packet, bool accepted, uint32_t drawingTop) {
            for (unsigned position = 0; position < packet.size(); ++position)
                assert(tracker.AcceptWord(packet[position], position, packet.data(), drawingTop, bottom, offset, origin)
                    == (accepted && position + 1 == packet.size() ? Part::Interior : Part::None));
        };
        Tracker warning;
        assert(warning.Accept({ 0x620000DEu, 0xFFE6FFDEu, 0x00340045u }, top, bottom, offset, origin) == Part::Interior);
        for (unsigned fade = 0; fade <= 128; fade += 16)
        {
            auto faded = label;
            faded[0] = 0x2E000000u | fade * 0x010101u;
            feed(warning, faded, true, top);
        }
        feed(warning, segment, true, top);
        auto dark = segment;
        dark[0] = 0x4E000818u;
        feed(warning, dark, true, top);
        for (auto command : { 0xE3000000u + origin, 0xE4000000u + MGS1HUDCommon::FramebufferBottom(height, origin),
                              0xE5000000u + origin, 0xE100021Fu, 0xE2000000u, 0xE6000000u })
            assert(warning.Accept({ command, 0, 0 }, origin, MGS1HUDCommon::FramebufferBottom(height, origin), origin, origin) == Part::None);
        for (const auto &packet : std::array<std::array<uint32_t, 3>, 4> {{
            { 0x60000000u, 0x004400EAu, 0x00010046u }, { 0x60000000u, 0x000F0130u, 0x00360001u },
            { 0x60000000u, 0x000F00EAu, 0x00010046u }, { 0x60000000u, 0x000F00EAu, 0x00350001u }
        }})
            assert(warning.Accept(packet, origin, MGS1HUDCommon::FramebufferBottom(height, origin), origin, origin) == Part::Border);
        assert(!warning.Seen);
        for (unsigned mutation = 0; mutation < 5; ++mutation)
        {
            Tracker rejected;
            if (mutation)
                assert(rejected.Accept({ mutation == 1 ? 0x62181800u : 0x620000DEu, 0xFFE6FFDEu, 0x00340045u },
                    top, bottom, offset, origin) == Part::Interior);
            auto invalid = segment;
            if (mutation == 2) invalid.back() = 0x50005000u;
            if (mutation == 3) invalid[1] = 0x00140026u;
            feed(rejected, invalid, false, mutation == 4 ? top + 1 : top);
            assert(!rejected.Seen);
        }
        Tracker badQuad;
        assert(badQuad.Accept({ 0x620000DEu, 0xFFE6FFDEu, 0x00340045u }, top, bottom, offset, origin) == Part::Interior);
        auto outside = label;
        outside[7] = 0x001A0025u;
        feed(badQuad, outside, false, top);
        assert(!badQuad.Seen);
        Tracker shortPolyline;
        assert(shortPolyline.Accept({ 0x620000DEu, 0xFFE6FFDEu, 0x00340045u }, top, bottom, offset, origin) == Part::Interior);
        const std::array<uint32_t, 4> shortSegment { segment[0], segment[1], segment[2], 0x55555555u };
        feed(shortPolyline, shortSegment, false, top);
        assert(!shortPolyline.Seen);
        for (bool normal : { false, true })
        {
            Tracker rejectedQuad;
            if (normal)
                assert(rejectedQuad.Accept({ 0x62181800u, 0xFFE6FFDEu, 0x00340045u }, top, bottom, offset, origin) == Part::Interior);
            feed(rejectedQuad, label, false, top);
            assert(!rejectedQuad.Seen);
        }
    }
}

static void TestSubtitles()
{
    using namespace MGS1HUDRadar;
    for (int origin : { 0, 320 })
    for (unsigned height : { 224u, 240u, 256u })
    for (int x : { 1, 95, 139, 318 })
    {
        using SubtitlePart = MGS1HUDSubtitle::Part;
        const auto xy = MGS1HUDCommon::XY;
        const int y = static_cast<int>(height) - 32;
        const std::array<std::array<uint32_t, 4>, 5> packets {{
            { 0x64000000u, xy(x, y - 1), 0x7FBC0000u, 0x00120100u },
            { 0x64000000u, xy(x, y + 1), 0x7FBC0000u, 0x00120100u },
            { 0x64000000u, xy(x + 1, y), 0x7FBC0000u, 0x00120100u },
            { 0x64000000u, xy(x - 1, y), 0x7FBC0000u, 0x00120100u },
            { 0x64808080u, xy(x, y), 0x7FBC0000u, 0x00120100u }
        }};
        const auto feed = [&](auto &tracker, const auto &packet, unsigned top) {
            SubtitlePart part = SubtitlePart::None;
            for (unsigned pos = 0; pos < packet.size(); ++pos)
                part = tracker.AcceptWord(packet[pos], pos, packet.data(), top,
                    0xE4000000u + MGS1HUDCommon::FramebufferBottom(height, origin), 0xE5000000u + origin, origin);
            return part;
        };
        for (unsigned changed = 0; changed <= 20; ++changed)
        {
            MGS1HUDSubtitle::Tracker tracker;
            assert(tracker.AcceptWord(0xE100041Fu, 0, nullptr, 0xE3000000u + origin,
                0xE4000000u + MGS1HUDCommon::FramebufferBottom(height, origin), 0xE5000000u + origin, origin) == SubtitlePart::None);
            unsigned complete = 0;
            for (unsigned index = 0; index < packets.size(); ++index)
            {
                auto packet = packets[index];
                if (changed / 4 == index) ++packet[changed % 4];
                complete += feed(tracker, packet, 0xE3000000u + origin) == SubtitlePart::Complete;
            }
            assert(complete == (changed == 20 ? 1u : 0u));
        }
        MGS1HUDSubtitle::Tracker missingPage;
        for (const auto &packet : packets)
            assert(feed(missingPage, packet, 0xE3000000u + origin) == SubtitlePart::None);
        for (unsigned changed = 0; changed < packets.size(); ++changed)
        {
            MGS1HUDSubtitle::Tracker clipped;
            clipped.AcceptWord(0xE100041Fu, 0, nullptr, 0xE3000000u + origin,
                0xE4000000u + MGS1HUDCommon::FramebufferBottom(height, origin), 0xE5000000u + origin, origin);
            for (unsigned index = 0; index < packets.size(); ++index)
                assert(feed(clipped, packets[index], 0xE3000000u + origin + (index == changed ? 1u : 0u))
                    != SubtitlePart::Complete);
        }
        MGS1HUDSubtitle::Tracker truncated;
        truncated.AcceptWord(0xE100041Fu, 0, nullptr, 0xE3000000u + origin,
            0xE4000000u + MGS1HUDCommon::FramebufferBottom(height, origin), 0xE5000000u + origin, origin);
        for (unsigned index = 0; index < 4; ++index)
            assert(feed(truncated, packets[index], 0xE3000000u + origin) == SubtitlePart::Primitive);
        assert(truncated.AcceptWord(0xE1000200u, 0, nullptr, 0xE3000000u + origin,
            0xE4000000u + MGS1HUDCommon::FramebufferBottom(height, origin), 0xE5000000u + origin, origin) == SubtitlePart::None);
        assert(!truncated.Stage);
    }
}

static void TestCapture(std::string_view path, const CaptureFixture &fixture)
{
    using namespace MGS1HUDRadar;
    using BarKind = MGS1HUDBar::Kind;
    using Vertex = TestVertex;
    {
        std::ifstream input;
        input.exceptions(std::ios::failbit | std::ios::badbit);
        input.open(std::string(path));
        const auto capture = nlohmann::json::parse(input);
        const bool ntscUnclassified = fixture.Is("ntsc-unclassified");
        const bool warningCapture = fixture.Is("warning");
        const bool liquidCapture = fixture.Is("liquid");
        const bool protectedPAL = fixture.Is("sd-pal-protected");
        const bool gunnerDeath = fixture.Is("gunner-sd-death");
        const bool lifeGrowth = fixture.Is("life-growth");
        const bool deferredFailure = fixture.Is("sd-deferred");
        if (ntscUnclassified) assert(capture.at("groups").empty());
        if (warningCapture || liquidCapture)
        {
            assert(std::none_of(capture.at("draws").begin(), capture.at("draws").end(),
                [](const auto &draw) { return draw.contains("native_spans"); }));
            std::cout << (warningCapture ? "Warning" : "Liquid")
                << " capture has no submission-mapped draws; GPU recovery is not proven by this fixture.\n";
        }
        if (capture.value("schema", 0) >= 6 && !ntscUnclassified && !warningCapture && !liquidCapture)
        {
            unsigned chains = 0, mappedDraws = 0;
            uint64_t previousCopySequence = 0;
            std::vector<unsigned> expected(capture.at("groups").size());
            std::vector<unsigned> observed(expected.size());
            for (const auto &copy : capture.at("uploads"))
            {
                if (copy.at("upload_kind") != "native_copy") continue;
                const auto generation = copy.at("generation").get<uint64_t>();
                const auto gpu = std::find_if(capture.at("uploads").begin(), capture.at("uploads").end(),
                    [generation](const auto &upload) {
                        return upload.at("upload_kind") == "UpdateSubresource"
                            && upload.at("generation").template get<uint64_t>() == generation;
                    });
                const auto sequence = copy.at("sequence").get<uint64_t>();
                if (gpu == capture.at("uploads").end())
                {
                    previousCopySequence = sequence;
                    continue;
                }
                std::vector<MGS1HUDMapping::Tag> tags;
                for (const auto &group : capture.at("groups"))
                {
                    const auto groupSequence = group.at("sequence").get<uint64_t>();
                    if (groupSequence <= previousCopySequence || groupSequence >= sequence
                        || group.at("native_data") != copy.at("native_source")) continue;
                    const unsigned id = group.at("mapping_group").get<unsigned>();
                    assert(id < expected.size());
                    for (const auto &range : group.at("ranges"))
                    {
                        tags.push_back({ range.at(0).get<unsigned>(), range.at(1).get<unsigned>(), id });
                        expected[id] += range.at(1).get<unsigned>();
                    }
                }
                std::sort(tags.begin(), tags.end(), [](const auto &left, const auto &right) { return left.Start < right.Start; });
                MGS1HUDMapping::Submission submission;
                const auto source = copy.at("native_source").get<uintptr_t>();
                const auto staging = copy.at("staging_destination").get<uintptr_t>();
                const auto bytes = copy.at("bytes").get<unsigned>();
                assert(submission.Begin(generation, source, bytes / 20, tags));
                assert(submission.RecordCopy(generation, source, staging, bytes));
                const auto gpuSource = gpu->at("staging_source").get<uintptr_t>();
                const unsigned bufferBytes = gpu->at("buffer_bytes").get<unsigned>();
                const unsigned left = gpu->at("buffer_interval").at(0).get<unsigned>();
                const unsigned right = gpu->at("buffer_interval").at(1).get<unsigned>();
                assert(staging != gpuSource);
                assert(!submission.MatchStagingUpload(generation, gpuSource, bufferBytes, left, right));
                assert(submission.RecordStagingCopy(generation, staging, gpuSource, gpu->at("bytes").get<unsigned>()));
                const auto upload = submission.MatchStagingUpload(generation, gpuSource, bufferBytes, left, right);
                assert(upload && upload->Start == 0 && upload->Count == bytes / 20);
                for (const auto &draw : capture.at("draws"))
                {
                    if (draw.value("mapping_generation", uint64_t {}) != generation
                        || draw.at("draw_kind") != "Draw" || !draw.contains("vertex_slot_0") || draw.at("vertex_slot_0").is_null()
                        || draw.at("vertex_slot_0").at("resource") != gpu->at("resource")) continue;
                    const auto spans = submission.SplitUpload(generation, *upload,
                        draw.at("vertex_slot_0").at("stride").get<unsigned>(),
                        draw.at("vertex_slot_0").at("offset").get<unsigned>(),
                        draw.at("start_vertex").get<unsigned>(), draw.at("vertex_count").get<unsigned>());
                    assert(spans);
                    ++mappedDraws;
                    for (const auto &span : *spans)
                        if (span.Group) observed.at(*span.Group) += span.Count;
                    if (draw.contains("native_spans"))
                    {
                        assert(draw.at("native_spans").size() == spans->size());
                        for (size_t index = 0; index < spans->size(); ++index)
                        {
                            const auto &actual = draw.at("native_spans").at(index);
                            const auto &span = spans->at(index);
                            assert(actual.at("start") == span.Start && actual.at("count") == span.Count);
                            assert(actual.at("group") == (span.Group ? nlohmann::json(*span.Group) : nlohmann::json(nullptr)));
                        }
                    }
                }
                ++chains;
                previousCopySequence = sequence;
            }
            assert(chains > 0 && std::any_of(expected.begin(), expected.end(), [](unsigned count) { return count > 0; }));
            if (deferredFailure)
            {
                assert(capture.at("schema") == 9 && capture.at("sd_quality") == true);
                assert(capture.at("internal_height") == 1440 && capture.at("words").size() == 1048576);
                assert(chains == 174 && mappedDraws == 0 && capture.at("groups").size() == 348);
                for (const auto *kind : { "radar", "panels" })
                    assert(std::count_if(capture.at("groups").begin(), capture.at("groups").end(),
                        [kind](const auto &group) { return group.at("kind") == kind; }) == 174);
                assert(capture.at("draws").size() == 12105 && capture.at("uploads").size() == 696);
                assert(capture.at("mapping_events").size() == 591);
                assert(capture.at("dropped_draws") == 0 && capture.at("dropped_groups") == 0
                    && capture.at("dropped_uploads") == 0 && capture.at("dropped_mapping_events") == 0);
                unsigned unavailable = 0, bound = 0, immediateDraws = 0, matched = 0;
                for (const auto &draw : capture.at("draws"))
                {
                    assert(!draw.contains("native_spans") && !draw.at("sd_density_active").get<bool>()
                        && !draw.at("sd_density_resolved").get<bool>());
                    if (draw.at("context_type") == D3D11_DEVICE_CONTEXT_DEFERRED)
                    {
                        assert(!draw.at("state_available").get<bool>() && !draw.contains("vertex_slot_0"));
                        ++unavailable;
                        bound += draw.at("binding_active").get<bool>() && draw.at("upload_ready").get<bool>();
                    }
                    else ++immediateDraws;
                }
                for (const auto &event : capture.at("mapping_events"))
                {
                    assert(event.at("event") != "sd_density");
                    matched += event.at("event") == "execution" && event.at("status") == "matched";
                }
                assert(unavailable == 10437 && bound == 8352 && immediateDraws == 1668 && matched == chains);
                assert(std::all_of(expected.begin(), expected.end(), [](unsigned count) { return count > 0; }));
                std::cout << "Deferred SD failure: all 174 upload chains and 348 HUD groups survive;"
                    " 8352 bound deferred draws lack state/density diagnostics. This fixture does not prove live recovery.\n";
            }
            else assert(mappedDraws > 0 && expected == observed);
            if (fixture.Is("ownership-pal-hd") || fixture.Is("ownership-ntsc-sd"))
            {
                const bool sd = fixture.Is("ownership-ntsc-sd");
                assert(capture.at("schema") == 8);
                assert(chains == (sd ? 174u : 154u) && mappedDraws == (sd ? 7830u : 4082u));
                assert(capture.at("groups").size() == (sd ? 1044u : 616u));
                assert(capture.at("draws").size() == (sd ? 10962u : 7412u));
                assert(capture.at("uploads").size() == 4 * chains);
                assert(capture.at("dropped_draws") == 0 && capture.at("dropped_groups") == 0
                    && capture.at("dropped_uploads") == 0 && capture.at("dropped_mapping_events") == 0);
                for (size_t index = 0; index < expected.size(); ++index)
                {
                    assert(capture.at("groups").at(index).at("mapping_group") == index);
                    assert(expected[index] > 0);
                }
                unsigned active = 0, resolved = 0, begins = 0, replays = 0, resolves = 0, matched = 0;
                for (const auto &draw : capture.at("draws"))
                {
                    active += draw.at("sd_density_active").get<bool>();
                    resolved += draw.at("sd_density_resolved").get<bool>();
                    if (sd && draw.contains("native_spans"))
                        assert(draw.at("viewports").at(0) == nlohmann::json::array({ 0, 0, 320, 240, 0, 1 }));
                }
                for (const auto &event : capture.at("mapping_events"))
                {
                    if (event.at("event") == "execution" && event.at("status") == "matched") ++matched;
                    if (event.at("event") != "sd_density") continue;
                    const auto &status = event.at("status");
                    assert(sd && (status == "native_begin" || status == "native_replay"
                        || status == "resolve" || status == "indexed_presentation"));
                    if (status == "native_begin")
                    {
                        ++begins;
                        assert(event.at("density") == 4 && event.at("size") == nlohmann::json::array({ 1280, 960 }));
                    }
                    replays += status == "native_replay";
                    resolves += status == "resolve";
                }
                assert(matched == chains && active == (sd ? 9570u : 0u) && resolved == (sd ? 348u : 0u));
                assert(begins == (sd ? 174u : 0u) && replays == (sd ? 3654u : 0u) && resolves == resolved);
                std::cout << "Ownership " << (sd ? "NTSC SD" : "PAL HD")
                    << ": exact capture IDs, complete group coverage, upload chains and density state preserved.\n";
            }
            if (protectedPAL)
            {
                assert(chains == 257 && mappedDraws == 10941);
                assert(capture.at("words").size() == 1048576 && capture.at("draws").size() == 16485
                    && capture.at("groups").size() == 771 && capture.at("uploads").size() == 1028
                    && capture.at("dropped_draws") == 0 && capture.at("dropped_groups") == 0
                    && capture.at("dropped_uploads") == 0);
                unsigned active = 0, resolved = 0;
                for (const auto &draw : capture.at("draws"))
                {
                    active += draw.value("sd_density_active", false);
                    resolved += draw.value("sd_density_resolved", false);
                    if (draw.contains("native_spans"))
                        assert(draw.at("viewports").at(0) == nlohmann::json::array({ 0, 0, 320, 256, 0, 1 }));
                }
                assert(active == 13613 && resolved == 616);
                assert(std::any_of(capture.at("mapping_events").begin(), capture.at("mapping_events").end(),
                    [](const auto &event) { return event.at("event") == "sd_density" && event.at("status") == "resolve"; }));
                assert(capture.at("dropped_mapping_events") == 2998);
                std::cout << "SD PAL protected dispatch: all 257 GPU uploads mapped; 13613 active density and 616 resolved draws."
                    " Diagnostic event limit reached; draw/upload/group records remain complete.\n";
            }
            if (!deferredFailure)
                std::cout << "Captured-address replay model: " << chains << " two-copy chains resolve "
                    << mappedDraws << " draws with exact HUD vertex coverage; live hook verification remains separate.\n";
        }
        const bool itemMenu = fixture.ItemMenu;
        const bool panelSlide = fixture.Is("panel-slide");
        const bool rightOpening = fixture.Is("right-opening");
        const bool leftRotation = fixture.Is("left-rotation");
        const bool leftOverlap = fixture.Is("left-overlap");
        const bool menuLife = fixture.Is("menu-life");
        const bool ntscMenu = fixture.Is("ntsc-menu");
        const bool ntscSD = fixture.Is("ntsc-sd");
        const bool suppressor = fixture.Is("suppressor");
        const bool leftMany = fixture.Is("left-many");
        const bool mineDetector = fixture.Is("mine-detector");
        const bool equippedMine = fixture.Is("mine-detector-equipped");
        const bool itemAnimation = fixture.Is("item-animation");
        const bool scopeCycle = fixture.Is("scope-cycle");
        const bool alternateNikita = fixture.Is("nikita-alternate");
        const bool lateMine = fixture.Is("mine-detector-late");
        const bool frozenRation = fixture.Is("ration-frozen");
        const bool leftGaps = fixture.Is("left-menu-gaps");
        const bool palKey = fixture.Is("pal-key");
        const bool minePalettes = fixture.Is("mine-detector-palettes");
        const bool frozenEquipped = fixture.Is("ration-frozen-equipped");
        const bool psg1Menu = fixture.Is("psg1-menu");
        const bool psg1Equipped = fixture.Is("psg1-equipped");
        const bool psg1Variable = fixture.Is("psg1-variable");
        const bool menuLifeWidth = fixture.Is("menu-life-width");
        const bool palKeyLife = fixture.Is("pal-key-life");
        const bool famasFiring = fixture.Is("famas-firing");
        const bool famasVariable = famasFiring || (fixture.Is("famas-variable"));
        const bool famasEquipped = famasVariable || (fixture.Is("famas-equipped"));
        const bool rightPalettes = fixture.Is("right-menu-palettes");
        const bool stingerOpening = fixture.Is("stinger-opening");
        const bool stingerRaised = fixture.Is("stinger-raised");
        const bool socomAnimation = fixture.Is("socom-animation");
        const bool noItemCrossing = fixture.Is("no-item-crossing");
        const bool stingerNoUse = fixture.Is("stinger-no-use");
        const bool nikitaOpening = fixture.Is("nikita-opening");
        const bool nikitaNoUse = fixture.Is("nikita-no-use");
        const bool stunOpening = fixture.Is("stun-opening");
        const bool stinger = fixture.Is("stinger");
        const bool equippedNikita = fixture.Is("nikita-equipped");
        const bool equippedStinger = fixture.Is("stinger-equipped");
        const bool equippedWeapon = equippedStinger || equippedNikita;
        const bool nikita = equippedNikita || (fixture.Is("nikita"));
        const bool descriptionCoverage = fixture.Is("weapon-description") || fixture.Is("left-description")
                || leftMany || psg1Variable || menuLifeWidth || palKeyLife;
        const bool oxygenSlide = fixture.Is("oxygen-slide");
        Tracker replay;
        unsigned interiors = 0, borders = 0, groups = 0;
        for (const auto &word : capture.at("words"))
        {
            const auto fifo = word.at("fifo_prefix").get<std::vector<uint32_t>>();
            const auto part = replay.AcceptWord(word.at("word").get<uint32_t>(), word.at("fifo_position").get<unsigned>(),
                fifo.data(), word.at("draw_top_left").get<uint32_t>(), word.at("draw_bottom_right").get<uint32_t>(),
                word.at("draw_offset").get<uint32_t>(), word.at("render_origin").at(0).get<int>());
            interiors += part == Part::Interior;
            borders += part == Part::Border;
            groups += part == Part::Border && !replay.Seen;
        }
        if (itemMenu || panelSlide) assert(interiors == 0 && borders == 0 && groups == 0);
        else if (oxygenSlide) assert(interiors > 0 && groups == 190 && borders == 4 * groups + 3
            && replay.Seen && replay.Border == 3);
        else assert(interiors > 0 && groups > 0 && borders == 4 * groups);
        if (warningCapture)
        {
            assert(groups == 240 && interiors == 12240 && borders == 960);
            assert(capture.at("internal_height") == 1440 && capture.at("words").size() == 1048576
                && capture.at("dropped_draws") == 0 && capture.at("dropped_groups") == 0
                && capture.at("dropped_uploads") == 0 && capture.at("dropped_mapping_events") == 0);
            assert(capture.at("groups").size() == 84);
            assert(std::all_of(capture.at("groups").begin(), capture.at("groups").end(),
                [](const auto &group) { return group.at("kind") == "life"; }));
            std::cout << "Warning: all 240 status panels recognized, including textured quads and four-point polylines.\n";
        }
        std::cout << "Trace: " << interiors << " interior primitives, " << borders << " border tiles, "
            << groups << " complete groups.\n";
        MGS1HUDBar::Tracker lifeReplay;
        unsigned lifePrimitives = 0, lifeGroups = 0;
        unsigned lifeOverhangs = 0, recordedLifeGrowth = 0;
        std::array<unsigned, 129> growthWidths {};
        unsigned oxygenGroups = 0, oxygenVertices = 0;
        unsigned merylGroups = 0, merylVertices = 0, merylDamageGroups = 0;
        unsigned mantisGroups = 0, mantisVertices = 0, mantisDamageGroups = 0;
        unsigned gunnerGroups = 0, gunnerVertices = 0, gunnerDamageGroups = 0, gunnerPreserved = 0;
        unsigned ocelotGroups = 0, bakerGroups = 0, ammoGroups = 0, ocelotVertices = 0;
        const bool ocelotSlide = fixture.Is("ocelot-slide");
        std::array<unsigned, 9> ocelotPositions {}, bakerPositions {};
        unsigned preservedSlideBars = 0;
        unsigned ninjaGroups = 0, ninjaVertices = 0;
        unsigned wolfGroups = 0, wolfVertices = 0;
        unsigned hindGroups = 0, hindVertices = 0, hindDamageGroups = 0, hindFullGroups = 0;
        unsigned ravenGroups = 0, ravenVertices = 0, ravenDamageGroups = 0, ravenFullGroups = 0;
        unsigned rexGroups = 0, rexVertices = 0, rexPreserved = 0;
        unsigned liquidGroups = 0, liquidDamageGroups = 0, liquidFullGroups = 0;
        std::array<unsigned, 9> rexPositions {};
        unsigned timeGroups = 0, timeVertices = 0, timeOverhangs = 0;
        const bool oxygenCapture = fixture.Is("oxygen");
        const bool merylShort = fixture.Is("meryl-short");
        const bool merylDamage = fixture.Is("meryl-damage");
        const bool mantisMeryl = fixture.Is("mantis-meryl");
        const bool gunnerDamage = fixture.Is("gunner-damage");
        const bool gunnerCapture = gunnerDamage || (fixture.Is("gunner"));
        const bool ninjaCapture = fixture.Is("ninja");
        const bool wolfCapture = fixture.Is("wolf-meryl");
        const bool hindCapture = fixture.Is("hind");
        const bool ravenCapture = fixture.Is("raven");
        const bool rexAppearance = fixture.Is("mg-rex-appearance");
        const bool rexCapture = rexAppearance || (fixture.Is("mg-rex"));
        const bool timeSecond = fixture.Is("time-second");
        const bool timeThird = fixture.Is("time-third");
        const bool timeCapture = timeSecond || timeThird || (fixture.Is("time"));
        const bool ocelotReload = fixture.Is("ocelot-reload");
        const bool ocelotAmmo = ocelotReload || (fixture.Is("ocelot-ammo"));
        const bool ocelotCapture = ocelotAmmo || (fixture.Is("ocelot"));
        const bool merylCapture = mantisMeryl || merylShort || merylDamage || (fixture.Is("meryl"));
        std::array<unsigned, 8> oxygenPositions {}, lifePositions {};
        std::array<unsigned, 7> ammoCounts {};
        for (const auto &word : capture.at("words"))
        {
            const auto fifo = word.at("fifo_prefix").get<std::vector<uint32_t>>();
            const int barY = lifeReplay.Y;
            const unsigned barWidth = lifeReplay.Width;
            const unsigned barFill = lifeReplay.Fill;
            const unsigned barFrameHeight = lifeReplay.FrameHeight;
            const bool barDamage = lifeReplay.DamageSeen;
            const auto part = lifeReplay.AcceptWord(word.at("word").get<uint32_t>(), word.at("fifo_position").get<unsigned>(),
                fifo.data(), word.at("draw_top_left").get<uint32_t>(), word.at("draw_bottom_right").get<uint32_t>(),
                word.at("draw_offset").get<uint32_t>(), word.at("render_origin").at(0).get<int>());
            lifePrimitives += part != MGS1HUDBar::Part::None;
            lifeGroups += part == MGS1HUDBar::Part::Complete;
            bool missingSlideBar = false;
            if (ocelotSlide && part == MGS1HUDBar::Part::Complete)
            {
                const bool baker = lifeReplay.Identity == BarKind::Baker;
                if (baker || lifeReplay.Identity == BarKind::Ocelot)
                {
                    const int distance = (baker ? 40 : 28) - barY;
                    assert(distance >= 0 && distance <= 24 && distance % 8 == 0 && !barDamage);
                    assert(barWidth == (baker ? 24u : 128u) && barFill == barWidth
                        && barFrameHeight == (baker ? 6u : 7u));
                    ++(baker ? bakerPositions : ocelotPositions)[distance / 8];
                    ++(baker ? bakerGroups : ocelotGroups);
                    const bool recorded = std::any_of(capture.at("groups").begin(), capture.at("groups").end(),
                        [&](const auto &group) { return group.at("kind") == (baker ? "baker" : "ocelot")
                            && group.at("sequence").template get<uint64_t>() == word.at("sequence").get<uint64_t>() + 1; });
                    assert(recorded == (distance == 0));
                    preservedSlideBars += recorded;
                    missingSlideBar = !recorded;
                }
                else if (lifeReplay.IsAmmo())
                {
                    assert(lifeReplay.Identity == BarKind::Ammo && lifeReplay.AmmoSpent <= 6);
                    ++ammoCounts[lifeReplay.AmmoSpent];
                    ++ammoGroups;
                }
                else assert(lifeReplay.Identity == BarKind::Life);
            }
            if (lifeGrowth && part == MGS1HUDBar::Part::Complete)
            {
                assert(barY == 16 && barWidth >= 40 && barWidth <= 48 && barFill <= barWidth + 1);
                ++growthWidths[barWidth];
                lifeOverhangs += barFill > barWidth;
                const bool recorded = std::any_of(capture.at("groups").begin(), capture.at("groups").end(),
                    [&](const auto &group) { return group.at("kind") == "life"
                        && group.at("sequence").template get<uint64_t>() == word.at("sequence").get<uint64_t>() + 1; });
                assert(recorded == (barFill <= barWidth));
                recordedLifeGrowth += recorded;
            }
            if (gunnerDeath && part == MGS1HUDBar::Part::Complete && (lifeReplay.Identity == BarKind::Gunner)) ++gunnerGroups;
            if (wolfCapture && part == MGS1HUDBar::Part::Complete && (lifeReplay.Identity == BarKind::Meryl))
            {
                assert(barY == 40 && barWidth == 64 && barFill == 32 && barFrameHeight == 6 && !barDamage);
                ++merylGroups;
            }
            if (oxygenSlide && part == MGS1HUDBar::Part::Complete)
            {
                const int distance = ((lifeReplay.Identity == BarKind::Oxygen) ? 28 : 16) - barY;
                assert(distance >= 0 && distance <= 56 && distance % 8 == 0);
                ++((lifeReplay.Identity == BarKind::Oxygen) ? oxygenPositions : lifePositions)[distance / 8];
            }
            if (part == MGS1HUDBar::Part::Complete
                && (((oxygenCapture || oxygenSlide) && (lifeReplay.Identity == BarKind::Oxygen)) || (merylCapture && (lifeReplay.Identity == BarKind::Meryl))
                    || (mantisMeryl && (lifeReplay.Identity == BarKind::Mantis)) || (gunnerCapture && (lifeReplay.Identity == BarKind::Gunner))
                    || (ocelotCapture && ((lifeReplay.Identity == BarKind::Ocelot) || (lifeReplay.Identity == BarKind::Baker) || lifeReplay.IsAmmo()))
                    || (ninjaCapture && (lifeReplay.Identity == BarKind::Ninja)) || (wolfCapture && (lifeReplay.Identity == BarKind::Wolf))
                    || (hindCapture && (lifeReplay.Identity == BarKind::Hind))
                    || (ravenCapture && (lifeReplay.Identity == BarKind::Raven))
                    || (rexCapture && (lifeReplay.Identity == BarKind::Rex))
                    || (liquidCapture && (lifeReplay.Identity == BarKind::Liquid))
                    || (timeCapture && (lifeReplay.Identity == BarKind::Time)) || missingSlideBar))
            {
                if (ocelotSlide)
                    assert(missingSlideBar);
                else if (ocelotCapture)
                {
                    assert(!barDamage);
                    if ((lifeReplay.Identity == BarKind::Ocelot))
                    {
                        assert(barY == 28 && barWidth == 128 && barFrameHeight == 7
                            && barFill == (ocelotAmmo && !ocelotReload ? 115u : 128u));
                        ++ocelotGroups;
                    }
                    else if ((lifeReplay.Identity == BarKind::Baker))
                    {
                        assert(barY == 40 && barWidth == 24 && barFrameHeight == 6 && barFill == 24);
                        ++bakerGroups;
                    }
                    else
                    {
                        assert(lifeReplay.IsAmmo() && lifeReplay.AmmoSpent <= 6);
                        assert((lifeReplay.Identity == BarKind::AmmoReload) == ocelotReload);
                        ++ammoGroups;
                        ++ammoCounts[lifeReplay.AmmoSpent];
                    }
                    if (ocelotAmmo && !lifeReplay.IsAmmo()) continue;
                }
                else if ((lifeReplay.Identity == BarKind::Meryl))
                {
                    assert(barY == (mantisMeryl ? 40 : 28) && barWidth == 56
                        && barFrameHeight == (merylShort || merylDamage || mantisMeryl ? 6u : 7u));
                    ++merylGroups;
                    merylDamageGroups += barDamage;
                    if (merylDamage && !barDamage) continue;
                }
                else if ((lifeReplay.Identity == BarKind::Mantis))
                {
                    assert(barY == 28 && barWidth == 135 && barFrameHeight == 7);
                    ++mantisGroups;
                    mantisDamageGroups += barDamage;
                }
                else if ((lifeReplay.Identity == BarKind::Gunner))
                {
                    assert(barY == 28 && barWidth == 128 && barFrameHeight == 7);
                    ++gunnerGroups;
                    gunnerDamageGroups += barDamage;
                    if (gunnerDamage && !barDamage && barFill == 128)
                    {
                        ++gunnerPreserved;
                        continue;
                    }
                }
                else if ((lifeReplay.Identity == BarKind::Ninja))
                {
                    assert(barY == 28 && barWidth == 128 && barFrameHeight == 7 && barFill == 128 && !barDamage);
                    ++ninjaGroups;
                }
                else if ((lifeReplay.Identity == BarKind::Wolf))
                {
                    assert(barY == 28 && barWidth == 128 && barFrameHeight == 7 && barFill == 128 && !barDamage);
                    ++wolfGroups;
                }
                else if ((lifeReplay.Identity == BarKind::Time))
                {
                    assert(barY == 28 && barFrameHeight == 6 && !barDamage);
                    if (timeThird) assert(barWidth == 140 && barFill >= 105 && barFill <= 140);
                    else if (timeSecond) assert(barWidth == 130 && barFill >= 82 && barFill <= 130);
                    else assert(barWidth >= 95 && barWidth <= 115 && barFill >= barWidth && barFill <= barWidth + 1);
                    ++timeGroups;
                    timeOverhangs += barFill > barWidth;
                }
                else if ((lifeReplay.Identity == BarKind::Hind))
                {
                    assert(barY == 28 && barWidth == 128 && barFrameHeight == 7
                        && (barFill == 128 || barFill == 120));
                    ++hindGroups;
                    hindDamageGroups += barDamage;
                    hindFullGroups += barFill == 128;
                }
                else if ((lifeReplay.Identity == BarKind::Raven))
                {
                    assert(barY == 28 && barWidth == 128 && barFrameHeight == 7
                        && (barFill == 128 || barFill == 112));
                    ++ravenGroups;
                    ravenDamageGroups += barDamage;
                    ravenFullGroups += barFill == 128;
                }
                else if ((lifeReplay.Identity == BarKind::Liquid))
                {
                    assert(barY == 28 && barWidth == 96 && barFrameHeight == 7
                        && (barFill == 95 || barFill == 96));
                    ++liquidGroups;
                    liquidDamageGroups += barDamage;
                    liquidFullGroups += barFill == 96;
                    continue;
                }
                else if ((lifeReplay.Identity == BarKind::Rex))
                {
                    assert(barWidth == 187 && barFrameHeight == 7 && barFill == 188 && !barDamage);
                    assert(barY >= -36 && barY <= 28 && (28 - barY) % 8 == 0);
                    if (!rexAppearance) assert(barY == 28);
                    ++rexGroups;
                    ++rexPositions[(28 - barY) / 8];
                    if (rexAppearance && barY == 28)
                    {
                        ++rexPreserved;
                        continue;
                    }
                }
                else ++oxygenGroups;
                if (oxygenSlide && barY == 28) continue;
                const unsigned vertices = (lifeReplay.Identity == BarKind::Time) ? 66 : (lifeReplay.Identity == BarKind::Wolf) || (lifeReplay.Identity == BarKind::Hind) ? (barDamage ? 72 : 66) : lifeReplay.IsAmmo() ? 36
                    : (lifeReplay.Identity == BarKind::Mantis) || (lifeReplay.Identity == BarKind::Gunner) || (lifeReplay.Identity == BarKind::Ocelot) || (lifeReplay.Identity == BarKind::Rex) ? (barDamage ? 84 : 78)
                    : (lifeReplay.Identity == BarKind::Meryl) || (lifeReplay.Identity == BarKind::Baker) || (lifeReplay.Identity == BarKind::Ninja) || (lifeReplay.Identity == BarKind::Raven) ? (barDamage ? 78 : 72) : 54;
                const nlohmann::json *next = nullptr;
                for (const auto &group : capture.at("groups"))
                    if (group.at("kind") == (wolfCapture || hindCapture || ravenCapture || rexCapture ? "radar" : ninjaCapture ? "panels"
                        : ocelotAmmo ? "ocelot" : ocelotCapture || ocelotSlide ? "life"
                        : gunnerCapture ? "radar" : mantisMeryl ? "panels"
                        : (lifeReplay.Identity == BarKind::Meryl) ? (merylDamage ? "panels" : "radar") : "life")
                        && group.at("sequence") > word.at("sequence"))
                    {
                        next = &group;
                        break;
                    }
                assert(next);
                const unsigned panelStart = next->at("ranges").front().at(0).get<unsigned>();
                assert(!(lifeReplay.Identity == BarKind::Mantis) || panelStart >= 72);
                unsigned following = (lifeReplay.Identity == BarKind::Mantis) ? 72 : 0;
                // Hind's trailing magenta marker remains native.
                if (hindCapture) following = 6;
                if ((ocelotCapture || ocelotSlide) && !ocelotAmmo)
                {
                    following = (lifeReplay.Identity == BarKind::Baker) ? 114 : lifeReplay.IsAmmo() ? 78 : 0;
                    for (const auto &group : capture.at("groups"))
                        if (group.at("kind") == "panels" && group.at("sequence") > word.at("sequence")
                            && group.at("sequence") < next->at("sequence"))
                            for (const auto &range : group.at("ranges")) following += range.at(1).get<unsigned>();
                }
                assert(panelStart >= following);
                const unsigned end = panelStart - following;
                assert(end >= vertices);
                uint64_t generation = 0;
                for (const auto &draw : capture.at("draws"))
                    for (const auto &span : draw.value("native_spans", nlohmann::json::array()))
                        if (span.at("group") == next->at("mapping_group"))
                            generation = draw.at("mapping_generation").get<uint64_t>();
                assert(generation);
                unsigned covered = 0;
                for (const auto &draw : capture.at("draws"))
                {
                    if (!draw.contains("native_spans") || draw.at("mapping_generation") != generation) continue;
                    for (const auto &span : draw.at("native_spans"))
                    {
                        const unsigned begin = span.at("start").get<unsigned>();
                        const unsigned limit = begin + span.at("count").get<unsigned>();
                        if (limit <= end - vertices || begin >= end) continue;
                        const unsigned first = (std::max)(begin, end - vertices);
                        const unsigned last = (std::min)(limit, end);
                        assert(first == end - vertices + covered && span.at("group").is_null());
                        covered += last - first;
                    }
                }
                assert(covered == vertices);
                if (ocelotCapture || ocelotSlide) ocelotVertices += covered;
                else if ((lifeReplay.Identity == BarKind::Meryl)) merylVertices += covered;
                else if ((lifeReplay.Identity == BarKind::Mantis)) mantisVertices += covered;
                else if ((lifeReplay.Identity == BarKind::Gunner)) gunnerVertices += covered;
                else if ((lifeReplay.Identity == BarKind::Ninja)) ninjaVertices += covered;
                else if ((lifeReplay.Identity == BarKind::Wolf)) wolfVertices += covered;
                else if ((lifeReplay.Identity == BarKind::Hind)) hindVertices += covered;
                else if ((lifeReplay.Identity == BarKind::Raven)) ravenVertices += covered;
                else if ((lifeReplay.Identity == BarKind::Rex)) rexVertices += covered;
                else if ((lifeReplay.Identity == BarKind::Time)) timeVertices += covered;
                else oxygenVertices += covered;
            }
        }
        if (oxygenCapture)
        {
            assert(oxygenGroups == 39 && lifeGroups == 78 && oxygenVertices == 2106);
            std::cout << "Oxygen: all 39 complete meters recognized across changing fill levels;"
                " 2106 previously untagged vertices recovered; all 39 LIFE groups preserved.\n";
        }
        if (timeCapture)
        {
            const unsigned frames = timeThird ? 112 : timeSecond ? 109 : 118;
            assert(timeGroups == frames && timeVertices == 66 * frames
                && timeOverhangs == (timeSecond || timeThird ? 0u : 4u) && lifeGroups == 2 * frames);
            assert(capture.at("words").size() == 1048576 && capture.at("dropped_draws") == 0
                && capture.at("dropped_groups") == 0 && capture.at("dropped_uploads") == 0
                && capture.at("dropped_mapping_events") == 0);
            std::cout << "TIME: all " << frames << " bars recognized; " << timeOverhangs << " one-pixel fill overhangs; "
                << timeVertices << " untagged vertices recovered; all Snake LIFE groups preserved.\n";
        }
        else if (liquidCapture)
        {
            assert(liquidGroups == 90 && liquidDamageGroups == 2 && liquidFullGroups == 39
                && lifeGroups == 180 && lifePrimitives == 2162);
            assert(groups == 90 && interiors == 4590 && borders == 360);
            assert(capture.at("internal_height") == 1440 && capture.at("words").size() == 1048576
                && capture.at("dropped_draws") == 0 && capture.at("dropped_groups") == 0
                && capture.at("dropped_uploads") == 0 && capture.at("dropped_mapping_events") == 0);
            std::cout << "Liquid: all 90 96-pixel bars recognized, including two damage strips;"
                " all 90 Snake LIFE and 90 Warning radar groups preserved; no GPU recovery claim.\n";
        }
        else if (rexCapture)
        {
            assert(rexGroups == (rexAppearance ? 63u : 61u)
                && rexVertices == (rexAppearance ? 624u : 4758u)
                && lifeGroups == (rexAppearance ? 125u : 122u));
            assert(std::count_if(capture.at("groups").begin(), capture.at("groups").end(),
                [](const auto &group) { return group.at("kind") == "life"; }) == (rexAppearance ? 62 : 61));
            if (rexAppearance)
            {
                const std::array<unsigned, 9> expected { 55, 1, 1, 1, 1, 1, 1, 1, 1 };
                assert(rexPositions == expected && rexPreserved == 55);
                assert(std::count_if(capture.at("groups").begin(), capture.at("groups").end(),
                    [](const auto &group) { return group.at("kind") == "mg_rex"; }) == 55);
            }
            assert(capture.at("words").size() == 1048576 && capture.at("dropped_draws") == 0
                && capture.at("dropped_groups") == 0 && capture.at("dropped_uploads") == 0
                && capture.at("dropped_mapping_events") == 0);
            if (rexAppearance)
                std::cout << "MG-REX appearance: all 63 bars recognized; all eight slide positions recovered,"
                    " including 624 untagged vertices; 55 settled REX and 62 Snake LIFE groups preserved.\n";
            else
                std::cout << "MG-REX: all 61 187-pixel bars recognized with one-pixel fill overhang;"
                    " 4758 untagged vertices recovered; all 61 Snake LIFE groups preserved;"
                    " reduced-health and damage coverage is synthetic.\n";
        }
        else if (ravenCapture)
        {
            assert(ravenGroups == 116 && ravenVertices == 8448 && ravenDamageGroups == 16
                && ravenFullGroups == 13 && lifeGroups == 232);
            assert(std::count_if(capture.at("groups").begin(), capture.at("groups").end(),
                [](const auto &group) { return group.at("kind") == "life"; }) == 116);
            assert(capture.at("words").size() == 1048576 && capture.at("dropped_draws") == 0
                && capture.at("dropped_groups") == 0 && capture.at("dropped_uploads") == 0
                && capture.at("dropped_mapping_events") == 0);
            std::cout << "Raven: all 116 boss bars recognized, including 16 damage overlays and reduced health;"
                " 8448 untagged vertices recovered; all 116 Snake LIFE groups preserved.\n";
        }
        else if (hindCapture)
        {
            assert(hindGroups == 112 && hindVertices == 7446 && hindDamageGroups == 9
                && hindFullGroups == 1 && lifeGroups == 224);
            assert(std::count_if(capture.at("groups").begin(), capture.at("groups").end(),
                [](const auto &group) { return group.at("kind") == "life"; }) == 112);
            assert(capture.at("words").size() == 1048576 && capture.at("dropped_draws") == 0
                && capture.at("dropped_groups") == 0 && capture.at("dropped_uploads") == 0
                && capture.at("dropped_mapping_events") == 0);
            std::cout << "Hind: all 112 boss bars recognized, including 9 damage overlays and reduced health;"
                " 7446 untagged vertices recovered; all 112 Snake LIFE groups preserved.\n";
        }
        else if (wolfCapture)
        {
            assert(wolfGroups == 160 && wolfVertices == 10560 && merylGroups == 160 && lifeGroups == 480);
            for (const char *kind : { "meryl", "life" })
                assert(std::count_if(capture.at("groups").begin(), capture.at("groups").end(),
                    [kind](const auto &group) { return group.at("kind") == kind; }) == 160);
            assert(capture.at("words").size() == 1048576 && capture.at("dropped_draws") == 0
                && capture.at("dropped_groups") == 0 && capture.at("dropped_uploads") == 0
                && capture.at("dropped_mapping_events") == 0);
            std::cout << "Wolf/Meryl: all 160 Wolf bars recognized; 10560 untagged vertices recovered;"
                " all 160 Meryl and 160 Snake LIFE groups preserved; damage coverage is synthetic.\n";
        }
        else if (ninjaCapture)
        {
            assert(ninjaGroups == 85 && ninjaVertices == 6120 && lifeGroups == 170);
            assert(capture.at("words").size() == 1048576 && capture.at("dropped_draws") == 0
                && capture.at("dropped_groups") == 0 && capture.at("dropped_uploads") == 0
                && capture.at("dropped_mapping_events") == 0);
            std::cout << "Ninja: all 85 boss bars recognized; 6120 untagged vertices recovered;"
                " all 85 Snake LIFE groups preserved; damage coverage is synthetic.\n";
        }
        else if (ocelotSlide)
        {
            const std::array<unsigned, 9> expected { 70, 1, 1, 1, 0, 0, 0, 0, 0 };
            const std::array<unsigned, 7> expectedAmmo { 61, 12, 0, 0, 0, 0, 0 };
            assert(ocelotPositions == expected && bakerPositions == expected);
            assert(ocelotGroups == 73 && bakerGroups == 73 && ammoGroups == 73
                && lifeGroups == 292 && lifePrimitives == 3066 && ocelotVertices == 450
                && preservedSlideBars == 140 && ammoCounts == expectedAmmo);
            assert(capture.at("groups").size() == 399 && capture.at("dropped_draws") == 0
                && capture.at("dropped_groups") == 0 && capture.at("dropped_uploads") == 0
                && capture.at("dropped_mapping_events") == 0);
            std::cout << "Ocelot slide: all 73 Ocelot and 73 Baker bars recognized; six moving bars recover"
                " exactly 450 untagged native vertices; 140 resting bars and all 73 LIFE/ammo pairs preserved.\n";
        }
        else if (ocelotCapture)
        {
            const unsigned frames = ocelotReload ? 64 : ocelotAmmo ? 70 : 79;
            std::array<unsigned, 7> expectedAmmo {};
            if (ocelotReload) expectedAmmo = { 10, 14, 14, 14, 12, 0, 0 };
            else expectedAmmo[ocelotAmmo ? 3 : 0] = frames;
            assert(ocelotGroups == frames && bakerGroups == frames && ammoGroups == frames
                && lifeGroups == 4 * frames && ocelotVertices == (ocelotReload ? 2304u : ocelotAmmo ? 2520u : 14694u)
                && ammoCounts == expectedAmmo);
            assert(capture.at("words").size() == 1048576 && capture.at("dropped_draws") == 0
                && capture.at("dropped_groups") == 0 && capture.at("dropped_uploads") == 0
                && capture.at("dropped_mapping_events") == 0);
            if (ocelotAmmo)
                for (const char *kind : { "baker", "ocelot", "life" })
                    assert(std::count_if(capture.at("groups").begin(), capture.at("groups").end(),
                        [kind](const auto &group) { return group.at("kind") == kind; }) == frames);
            std::cout << "Ocelot: all " << frames << " boss bars, Baker bars and ammo counters recognized; "
                << ocelotVertices << " untagged vertices recovered; "
                << (ocelotReload ? "all five captured reload stages verified; "
                    : ocelotAmmo ? "three spent/three loaded rounds verified; " : "")
                << "all Snake LIFE groups preserved.\n";
        }
        else if (gunnerCapture)
        {
            assert(gunnerGroups == (gunnerDamage ? 96u : 168u)
                && gunnerVertices == (gunnerDamage ? 4374u : 13104u)
                && lifeGroups == (gunnerDamage ? 192u : 336u)
                && gunnerDamageGroups == (gunnerDamage ? 1u : 0u)
                && gunnerPreserved == (gunnerDamage ? 40u : 0u));
            assert(capture.at("words").size() == 1048576 && capture.at("dropped_draws") == 0
                && capture.at("dropped_groups") == 0 && capture.at("dropped_uploads") == 0
                && capture.at("dropped_mapping_events") == 0);
            std::cout << "Gunner: all " << gunnerGroups << " complete bars recognized; " << gunnerVertices
                << " untagged vertices recovered; " << gunnerDamageGroups << " captured damage overlays; "
                << gunnerPreserved << " previously corrected Gunner groups preserved;"
                " all Snake LIFE groups preserved.\n";
        }
        else if (mantisMeryl)
        {
            std::cout << "Mantis/Meryl replay counts: " << mantisGroups << " Mantis, " << merylGroups
                << " Meryl, " << lifeGroups << " total; vertices " << mantisVertices << "/" << merylVertices
                << "; Meryl damage " << merylDamageGroups << std::endl;
            assert(mantisGroups == 88 && merylGroups == 88 && lifeGroups == 264
                && mantisVertices == 6870 && merylVertices == 6336
                && merylDamageGroups == 0 && mantisDamageGroups == 1);
            assert(capture.at("words").size() == 1048576 && capture.at("dropped_draws") == 0
                && capture.at("dropped_groups") == 0 && capture.at("dropped_uploads") == 0
                && capture.at("dropped_mapping_events") == 0);
            std::cout << "Mantis/Meryl: all 88 boss bars and 88 relocated Meryl bars recognized;"
                " including one boss damage overlay; 13206 untagged vertices recovered;"
                " all 88 Snake LIFE groups preserved.\n";
        }
        else if (merylCapture)
        {
            const unsigned frames = merylDamage ? 80 : merylShort ? 172 : 156;
            assert(merylGroups == frames && lifeGroups == 2 * frames
                && merylVertices == (merylDamage ? 234 : 72 * frames) && merylDamageGroups == (merylDamage ? 3u : 0u));
            assert(capture.at("words").size() == 1048576 && capture.at("dropped_draws") == 0
                && capture.at("dropped_groups") == 0 && capture.at("dropped_uploads") == 0
                && capture.at("dropped_mapping_events") == 0);
            std::cout << "Meryl (" << (merylShort || merylDamage ? 6 : 7) << "-pixel frame): all " << frames
                << " complete health bars recognized; " << merylVertices << " untagged vertices recovered;"
                " all " << frames << " Snake LIFE groups preserved.\n";
            if (merylDamage) std::cout << "Meryl damage: all three red-overlay frames corrected; 77 existing Meryl groups preserved.\n";
        }
        if (oxygenSlide)
        {
            const std::array<unsigned, 8> expected { 101, 1, 1, 1, 1, 1, 1, 1 };
            assert(oxygenPositions == expected && lifePositions == expected);
            assert(oxygenGroups == 108 && lifeGroups == 216 && oxygenVertices == 378);
            assert(capture.at("words").size() == 1048576 && capture.at("dropped_draws") == 0
                && capture.at("dropped_groups") == 0 && capture.at("dropped_uploads") == 0
                && capture.at("dropped_mapping_events") == 0);
            std::cout << "Oxygen slide: all 108 oxygen and 108 LIFE groups recognized through all seven moving positions;"
                " 378 previously untagged oxygen vertices recovered; LIFE positions unchanged.\n";
        }
        if (warningCapture) assert(lifeGroups == 84 && lifePrimitives == 924);
        if (lifeGroups)
            std::cout << "LIFE trace: " << lifePrimitives << " primitives, " << lifeGroups << " complete groups.\n";
        if (fixture.Is("life")) assert(lifeGroups > 0);
        if (lifeGrowth)
        {
            assert(lifeGroups == 42 && lifePrimitives == 462 && lifeOverhangs == 4 && recordedLifeGrowth == 38);
            assert(growthWidths[40] == 9 && growthWidths[48] == 26);
            for (unsigned width = 41; width < 48; ++width) assert(growthWidths[width] == 1);
            assert(capture.at("groups").size() == 38 && capture.at("dropped_draws") == 0
                && capture.at("dropped_groups") == 0 && capture.at("dropped_uploads") == 0
                && capture.at("dropped_mapping_events") == 0);
            std::cout << "LIFE growth: all 42 bars recognized across widths 40..48; four one-pixel overhangs"
                " recover the missing groups while preserving all 38 previously corrected bars."
                " Missing groups had no live mapping tags in this fixture; new runtime capture remains necessary.\n";
        }
        MGS1HUDPanel::Tracker panelReplay;
        MGS1HUDPanel::DescriptionTracker descriptionReplay;
        unsigned descriptionPrimitives = 0, descriptionGroups = 0, currentDescriptionPrimitives = 0;
        uint64_t descriptionStartSequence = 0;
        unsigned panelPrimitives = 0, leftGroups = 0, rightGroups = 0;
        unsigned unresolvedGroups = 0;
        unsigned departingGroups = 0;
        unsigned openingGroups = 0;
        unsigned rationGroups = 0;
        unsigned menuLifePrimitives = 0;
        unsigned menuLifeWidths = 0;
        unsigned palIllustrations = 0;
        unsigned iconlessSocomCards = 0;
        unsigned resolvedSocomCards = 0, socomVertices = 0;
        bool pendingSocomCard = false;
        uint64_t pendingSocomSequence = 0;
        unsigned selectedGroups = 0, selectedMappedVertices = 0;
        unsigned suppressorGroups = 0;
        unsigned suppressorVertices = 0;
        unsigned stingerGroups = 0, stingerVertices = 0;
        unsigned mineGroups = 0, mineVertices = 0;
        unsigned recoveredRightGroups = 0, recoveredRightVertices = 0;
        unsigned unanchoredOpeningPanels = 0;
        unsigned emptyOpeningPanels = 0;
        unsigned scopeGroups = 0, scopeVertices = 0;
        unsigned upperIconlessGroups = 0, upperIconlessVertices = 0;
        const auto untaggedPrefix = [&](const nlohmann::json &next, unsigned count)
        {
            const unsigned end = next.at("ranges").front().at(0).get<unsigned>();
            assert(end >= count);
            uint64_t generation = 0;
            for (const auto &draw : capture.at("draws"))
                for (const auto &span : draw.value("native_spans", nlohmann::json::array()))
                    if (span.at("group") == next.at("mapping_group"))
                        generation = draw.at("mapping_generation").get<uint64_t>();
            assert(generation);
            unsigned covered = 0;
            for (const auto &draw : capture.at("draws"))
            {
                if (!draw.contains("native_spans") || draw.at("mapping_generation") != generation) continue;
                for (const auto &span : draw.at("native_spans"))
                {
                    const unsigned begin = span.at("start").get<unsigned>();
                    const unsigned limit = begin + span.at("count").get<unsigned>();
                    if (limit <= end - count || begin >= end) continue;
                    const unsigned first = (std::max)(begin, end - count);
                    const unsigned last = (std::min)(limit, end);
                    assert(first == end - count + covered && span.at("group").is_null());
                    covered += last - first;
                }
            }
            assert(covered == count);
            return covered;
        };
        for (const auto &word : capture.at("words"))
        {
            const auto fifo = word.at("fifo_prefix").get<std::vector<uint32_t>>();
            const auto previousPanel = panelReplay;
            const auto part = panelReplay.AcceptWord(word.at("word").get<uint32_t>(), word.at("fifo_position").get<unsigned>(),
                fifo.data(), word.at("draw_top_left").get<uint32_t>(), word.at("draw_bottom_right").get<uint32_t>(),
                word.at("draw_offset").get<uint32_t>(), word.at("render_origin").at(0).get<int>());
            if (psg1Variable) assert(!previousPanel.Stage || !panelReplay.Failed);
            if (part == MGS1HUDPanel::Part::Complete && panelReplay.SelectedEmpty
                && MGS1HUDPanel::DescriptionTracker::Boundary(panelReplay.Anchor, word.at("word").get<uint32_t>(),
                    word.at("fifo_position").get<unsigned>(), fifo.data(), panelReplay.Height))
            {
                descriptionReplay.Arm(panelReplay.Anchor);
                currentDescriptionPrimitives = 0;
                descriptionStartSequence = word.at("sequence").get<uint64_t>();
            }
            const bool descriptionLife = descriptionReplay.Stage == 6;
            const auto detail = descriptionReplay.AcceptWord(word.at("word").get<uint32_t>(),
                word.at("fifo_position").get<unsigned>(), fifo.data(), word.at("draw_top_left").get<uint32_t>(),
                word.at("draw_bottom_right").get<uint32_t>(), word.at("draw_offset").get<uint32_t>(),
                word.at("render_origin").at(0).get<int>());
            currentDescriptionPrimitives += detail == MGS1HUDPanel::Part::Primitive;
            if (descriptionLife && detail == MGS1HUDPanel::Part::Primitive) ++menuLifePrimitives;
            if ((menuLifeWidth || palKeyLife) && descriptionLife && detail == MGS1HUDPanel::Part::Primitive
                && descriptionReplay.Life.Stage == 1)
            {
                assert(descriptionReplay.Anchor == (palKeyLife ? 0 : 320) && descriptionReplay.Life.Width == 88
                    && descriptionReplay.Life.Left == (palKeyLife ? 76 : 34) && descriptionReplay.Life.Y == 24);
                ++menuLifeWidths;
            }
            if (palKeyLife && detail == MGS1HUDPanel::Part::Primitive
                && descriptionReplay.Stage == 9 && descriptionReplay.PALIllustrationSeen)
                ++palIllustrations;
            if (detail == MGS1HUDPanel::Part::Complete)
            {
                descriptionPrimitives += currentDescriptionPrimitives;
                ++descriptionGroups;
                if (descriptionCoverage)
                {
                    const nlohmann::json *lastPanel = nullptr;
                    for (const auto &group : capture.at("groups"))
                        if (group.at("kind") == "panels" && group.at("sequence").get<uint64_t>() <= descriptionStartSequence + 1)
                            lastPanel = &group;
                    assert(lastPanel && lastPanel->at("kind") == "panels");
                    const auto &lastRange = lastPanel->at("ranges").back();
                    const unsigned start = lastRange.at(0).get<unsigned>() + lastRange.at(1).get<unsigned>();
                    uint64_t generation = 0;
                    for (const auto &draw : capture.at("draws"))
                        if (draw.contains("native_spans"))
                            for (const auto &span : draw.at("native_spans"))
                                if (span.at("group") == lastPanel->at("mapping_group"))
                                    generation = draw.at("mapping_generation").get<uint64_t>();
                    assert(generation);
                    unsigned covered = 0;
                    for (const auto &draw : capture.at("draws"))
                    {
                        if (!draw.contains("native_spans") || draw.at("mapping_generation") != generation) continue;
                        const unsigned begin = draw.at("start_vertex").get<unsigned>();
                        if (begin < start) continue;
                        assert(begin == start + covered);
                        for (const auto &span : draw.at("native_spans")) assert(span.at("group").is_null());
#ifdef HUD_DRAW_TEST
                        const std::array<MGS1HUDMapping::Span, 1> marked {{
                            { begin, draw.at("vertex_count").get<unsigned>(), 1 } }};
                        assert(MGS1HUDPSX::DrawPlan(marked).Type == MGS1HUDPSX::Kind::HUD);
#endif
                        covered += draw.at("vertex_count").get<unsigned>();
                    }
                    assert(covered == currentDescriptionPrimitives * 6);
                }
            }
            panelPrimitives += part == MGS1HUDPanel::Part::Primitive;
            if (part == MGS1HUDPanel::Part::Complete)
            {
                if (psg1Variable && !panelReplay.Icon && panelReplay.Left == 13 && panelReplay.Top == 216)
                {
                    assert(panelReplay.Anchor == -1 && panelReplay.MenuAnchor == -1
                        && panelReplay.Sprites == 12 && panelReplay.CompleteText());
                    assert(word.at("sequence") == 410454 || word.at("sequence") == 713928);
                    std::array<Vertex, 1> vertex {{ { 208, 3456, 1, 2, 3, 4, 5 } }};
                    const auto before = vertex;
                    const std::array<MGS1HUDCommon::Range, 1> range {{ { 0, 1, 0 } }};
                    assert(!MGS1HUDBar::Tracker::TransformGroup(vertex.data(), 1, range, .75, panelReplay.Anchor));
                    assert(std::memcmp(vertex.data(), before.data(), sizeof(vertex)) == 0);
                    ++iconlessSocomCards;
                    pendingSocomCard = true;
                    pendingSocomSequence = word.at("sequence").get<uint64_t>();
                }
                if (scopeCycle && !panelReplay.Icon
                    && ((panelReplay.Left == 255 && panelReplay.Top == 184)
                        || (panelReplay.Left == 12 && panelReplay.Top == 11 && panelReplay.Sprites == 7)))
                {
                    const bool upper = panelReplay.Left == 12;
                    const unsigned count = upper ? 72 : 60;
                    const int anchor = 0;
                    assert(panelReplay.Anchor == anchor && panelReplay.MenuAnchor == anchor
                        && panelReplay.Sprites == (upper ? 7u : 5u)
                        && !panelReplay.Departing && panelReplay.CompleteText());
                    const nlohmann::json *next = nullptr;
                    for (const auto &group : capture.at("groups"))
                        if (group.at("sequence") > word.at("sequence")) { next = &group; break; }
                    assert(next && next->at("kind") == "panels" && next->at("anchor") == anchor);
                    const unsigned covered = untaggedPrefix(*next, count);
                    if (upper) {
                        ++upperIconlessGroups;
                        upperIconlessVertices += covered;
                    } else {
                        ++scopeGroups;
                        scopeVertices += covered;
                    }
                }
                if ((psg1Equipped || famasEquipped) && panelReplay.Anchor == 320)
                {
                    assert(panelReplay.Left == 256 && panelReplay.Top == 216
                        && panelReplay.Icon && !panelReplay.MenuIcon
                        && panelReplay.Sprites == (famasEquipped ? famasVariable ? 33 : 34 : 11));
                    if (famasEquipped) assert(panelReplay.MagazineMarkers == (famasVariable ? 25 : 26));
                    const unsigned count = famasEquipped ? famasVariable ? 228 : 234 : 96;
                    const nlohmann::json *previous = nullptr;
                    for (const auto &group : capture.at("groups"))
                        if (group.at("kind") == "panels" && group.at("sequence") < word.at("sequence"))
                            previous = &group;
                    assert(previous && previous->at("anchor") == 0);
                    const auto &last = previous->at("ranges").back();
                    const unsigned start = last.at(0).get<unsigned>() + last.at(1).get<unsigned>();
                    uint64_t generation = 0;
                    for (const auto &draw : capture.at("draws"))
                        for (const auto &span : draw.value("native_spans", nlohmann::json::array()))
                            if (span.at("group") == previous->at("mapping_group"))
                                generation = draw.at("mapping_generation").get<uint64_t>();
                    assert(generation);
                    unsigned covered = 0;
                    for (const auto &draw : capture.at("draws"))
                    {
                        if (!draw.contains("native_spans") || draw.at("mapping_generation") != generation) continue;
                        const unsigned begin = draw.at("start_vertex").get<unsigned>();
                        const unsigned end = begin + draw.at("vertex_count").get<unsigned>();
                        if (end <= start || begin >= start + count) continue;
                        const unsigned first = (std::max)(begin, start);
                        const unsigned limit = (std::min)(end, start + count);
                        assert(first == start + covered);
                        for (const auto &span : draw.at("native_spans")) assert(span.at("group").is_null());
                        covered += limit - first;
                    }
                    assert(covered == count);
                    ++recoveredRightGroups;
                    recoveredRightVertices += covered;
                }
                if (noItemCrossing && panelReplay.EmptyLabel)
                {
                    assert(panelReplay.Anchor == -1 && !panelReplay.Departing && !panelReplay.Icon
                        && panelReplay.Sprites == 6 && panelReplay.Top == 216);
                    ++emptyOpeningPanels;
                }
                if (stingerOpening && (panelReplay.Left == 14 || panelReplay.Left == 5) && panelReplay.Top == 216)
                {
                    assert(panelReplay.Anchor == -1 && !panelReplay.Departing && panelReplay.MenuIcon);
                    ++unanchoredOpeningPanels;
                }
                if ((rightPalettes && panelReplay.Left == 256 && panelReplay.Top == 40)
                    || (stingerOpening && panelReplay.Left == 5 && panelReplay.Top == 216)
                    || (stingerRaised && panelReplay.Left == 32 && panelReplay.Top == 216)
                    || ((socomAnimation || psg1Variable) && panelReplay.Left == 256 && panelReplay.Top == 25)
                    || (noItemCrossing && panelReplay.Left == 5 && panelReplay.EmptyLabel)
                    || (stingerNoUse && panelReplay.Left == 32 && panelReplay.Top == 216)
                    || ((nikitaOpening || stunOpening || nikitaNoUse) && panelReplay.Left == 256 && panelReplay.Top == 25))
                {
                    const unsigned count = nikitaNoUse ? 498 : stunOpening ? 516 : nikitaOpening ? 492 : stingerNoUse ? 114 : noItemCrossing ? 66 : socomAnimation || psg1Variable ? 516 : stingerOpening || stingerRaised ? 108 : 480;
                    assert(panelReplay.Anchor == (stingerOpening || stingerRaised || noItemCrossing || stingerNoUse ? -1 : 320));
                    assert(nikitaNoUse ? panelReplay.CompleteText() && !panelReplay.Icon && panelReplay.Sprites == 12
                        : stunOpening ? panelReplay.CompleteText() && !panelReplay.Icon && panelReplay.Sprites == 11
                        : nikitaOpening ? panelReplay.CompleteText() && !panelReplay.Icon && panelReplay.Sprites == 11
                        : stingerNoUse ? panelReplay.MenuIcon && panelReplay.Sprites == 14
                        : noItemCrossing ? !panelReplay.Icon && panelReplay.EmptyLabel && panelReplay.Sprites == 6
                        : socomAnimation || psg1Variable ? panelReplay.CompleteText() && !panelReplay.Icon && panelReplay.Sprites == 9
                        : panelReplay.MenuIcon && panelReplay.Sprites == 13);
                    const nlohmann::json *next = nullptr;
                    for (const auto &group : capture.at("groups"))
                        if (group.at("kind") == "panels" && group.at("sequence") > word.at("sequence"))
                        {
                            next = &group;
                            break;
                        }
                    assert(next);
                    const unsigned end = next->at("ranges").front().at(0).get<unsigned>();
                    assert(end >= count);
                    uint64_t generation = 0;
                    for (const auto &draw : capture.at("draws"))
                        if (draw.contains("native_spans"))
                            for (const auto &span : draw.at("native_spans"))
                                if (span.at("group") == next->at("mapping_group"))
                                    generation = draw.at("mapping_generation").get<uint64_t>();
                    assert(generation || stingerRaised);
                    unsigned covered = 0;
                    for (const auto &draw : capture.at("draws"))
                    {
                        if (!draw.contains("native_spans") || draw.at("mapping_generation") != generation) continue;
                        const unsigned begin = draw.at("start_vertex").get<unsigned>();
                        const unsigned drawEnd = begin + draw.at("vertex_count").get<unsigned>();
                        if (drawEnd <= end - count || begin >= end) continue;
                        const unsigned overlapBegin = (std::max)(begin, end - count);
                        const unsigned overlapEnd = (std::min)(drawEnd, end);
                        assert(overlapBegin == end - count + covered);
                        for (const auto &span : draw.at("native_spans")) assert(span.at("group").is_null());
                        covered += overlapEnd - overlapBegin;
                    }
                    assert(covered == (generation ? count : 0));
                    recoveredRightGroups += generation != 0;
                    recoveredRightVertices += covered;
                }
                if (leftGaps || palKey || minePalettes) assert(panelReplay.Anchor == 0 && !panelReplay.Departing);
                if ((mineDetector && panelReplay.Left == 12 && panelReplay.Top == 128)
                    || (alternateNikita && panelReplay.Left == 256 && panelReplay.Top == 172)
                    || (lateMine && panelReplay.Left == 12 && panelReplay.Top == 84)
                    || (frozenRation && panelReplay.Left == 12 && panelReplay.Top == 128)
                    || ((leftGaps || palKey || minePalettes) && panelReplay.Left == 236 && panelReplay.Top == 216)
                    || (frozenEquipped && panelReplay.Left == 12 && panelReplay.Top == 216)
                    || (equippedMine && panelReplay.Left == 12 && panelReplay.Top == 216)
                    || (psg1Menu && panelReplay.SelectedEmpty))
                {
                    const unsigned count = psg1Menu ? 90 : alternateNikita || frozenRation || frozenEquipped ? 96 : 72;
                    assert(panelReplay.Anchor == (alternateNikita || psg1Menu ? 320 : 0) && panelReplay.MenuIcon == !(frozenEquipped || equippedMine)
                        && panelReplay.Sprites == (psg1Menu ? 10 : alternateNikita || frozenRation || frozenEquipped ? 11 : 7));
                    const nlohmann::json *previous = nullptr;
                    for (const auto &group : capture.at("groups"))
                        if (group.at("sequence") < word.at("sequence")) previous = &group;
                    assert(previous);
                    const auto &range = previous->at("ranges").back();
                    const unsigned start = range.at(0).get<unsigned>() + range.at(1).get<unsigned>();
                    uint64_t generation = 0;
                    for (const auto &draw : capture.at("draws"))
                        if (draw.contains("native_spans"))
                            for (const auto &span : draw.at("native_spans"))
                                if (span.at("group") == previous->at("mapping_group"))
                                    generation = draw.at("mapping_generation").get<uint64_t>();
                    assert(generation);
                    unsigned covered = 0;
                    for (const auto &draw : capture.at("draws"))
                    {
                        if (!draw.contains("native_spans") || draw.at("mapping_generation") != generation) continue;
                        for (const auto &span : draw.at("native_spans"))
                        {
                            const unsigned begin = span.at("start").get<unsigned>();
                            const unsigned end = begin + span.at("count").get<unsigned>();
                            if (end <= start || begin >= start + count) continue;
                            const unsigned first = (std::max)(begin, start);
                            const unsigned limit = (std::min)(end, start + count);
                            assert(first == start + covered && span.at("group").is_null());
                            covered += limit - first;
                        }
                    }
                    assert(covered == count);
                    ++mineGroups;
                    mineVertices += covered;
                }
                if (((stinger || nikita) && panelReplay.SelectedEmpty) || equippedWeapon)
                {
                    ++stingerGroups;
                    assert(panelReplay.Left == 256 && panelReplay.Top == 184 && panelReplay.Anchor == 320
                        && panelReplay.Icon && panelReplay.Sprites == (equippedStinger || nikita ? 14 : 15)
                        && panelReplay.MenuIcon == !equippedWeapon);
                    const uint64_t sequence = word.at("sequence").get<uint64_t>();
                    const nlohmann::json *lastPanel = nullptr;
                    for (const auto &group : capture.at("groups"))
                        if (group.at("kind") == (equippedWeapon ? "radar" : "panels")
                            && group.at("sequence").get<uint64_t>() < sequence)
                            lastPanel = &group;
                    assert(lastPanel);
                    const auto &lastRange = lastPanel->at("ranges").back();
                    const unsigned start = lastRange.at(0).get<unsigned>() + lastRange.at(1).get<unsigned>();
                    uint64_t generation = 0;
                    for (const auto &draw : capture.at("draws"))
                        if (draw.contains("native_spans"))
                            for (const auto &span : draw.at("native_spans"))
                                if (span.at("group") == lastPanel->at("mapping_group"))
                                    generation = draw.at("mapping_generation").get<uint64_t>();
                    assert(generation);
                    unsigned covered = 0;
                    for (const auto &draw : capture.at("draws"))
                    {
                        if (!draw.contains("native_spans") || draw.at("mapping_generation") != generation) continue;
                        const unsigned begin = draw.at("start_vertex").get<unsigned>();
                        if (begin < start || begin >= start + (equippedStinger || nikita ? 114 : 120)) continue;
                        assert(begin == start + covered);
                        for (const auto &span : draw.at("native_spans")) assert(span.at("group").is_null());
                        covered += draw.at("vertex_count").get<unsigned>();
                    }
                    assert(covered == (equippedStinger || nikita ? 114 : 120));
                    stingerVertices += covered;
                    std::array<Vertex, 4> bounds {{
                        { 256 * 16, 184 * 16, 1, 2, 3, 4, 5 }, { 307 * 16, 213 * 16, 1, 2, 3, 4, 5 },
                        { static_cast<short>((nikita ? 270 : 265) * 16), static_cast<short>((nikita ? 183 : 184) * 16), 1, 2, 3, 4, 5 },
                        { static_cast<short>((nikita ? 310 : 317) * 16), static_cast<short>((nikita ? 202 : 199) * 16), 1, 2, 3, 4, 5 }
                    }};
                    const auto before = bounds;
                    const std::array<MGS1HUDCommon::Range, 1> ranges {{ { 0, 4, 0 } }};
                    assert(MGS1HUDBar::Tracker::TransformGroup(bounds.data(), 4, ranges, .75, 320));
                    assert(bounds[1].X - bounds[0].X == 612 && bounds[3].X - bounds[2].X == (nikita ? 480 : 624));
                    for (unsigned i = 0; i < bounds.size(); ++i)
                        assert(bounds[i].Y == before[i].Y && bounds[i].Perspective == before[i].Perspective
                            && bounds[i].U == before[i].U && bounds[i].V == before[i].V
                            && bounds[i].Color == before[i].Color && bounds[i].Texture == before[i].Texture);
                }
                if (suppressor && panelReplay.SelectedEmpty)
                {
                    ++suppressorGroups;
                    assert(panelReplay.Left == 12 && panelReplay.Top == 216 && panelReplay.Anchor == 0
                        && panelReplay.MenuIcon && panelReplay.Sprites == 7);
                    const uint64_t sequence = word.at("sequence").get<uint64_t>();
                    const nlohmann::json *lastPanel = nullptr;
                    for (const auto &group : capture.at("groups"))
                        if (group.at("kind") == "panels" && group.at("sequence").get<uint64_t>() < sequence)
                            lastPanel = &group;
                    assert(lastPanel);
                    const auto &lastRange = lastPanel->at("ranges").back();
                    const unsigned start = lastRange.at(0).get<unsigned>() + lastRange.at(1).get<unsigned>();
                    uint64_t generation = 0;
                    for (const auto &draw : capture.at("draws"))
                        if (draw.contains("native_spans"))
                            for (const auto &span : draw.at("native_spans"))
                                if (span.at("group") == lastPanel->at("mapping_group"))
                                    generation = draw.at("mapping_generation").get<uint64_t>();
                    assert(generation);
                    unsigned covered = 0;
                    for (const auto &draw : capture.at("draws"))
                    {
                        if (!draw.contains("native_spans") || draw.at("mapping_generation") != generation) continue;
                        const unsigned begin = draw.at("start_vertex").get<unsigned>();
                        if (begin < start || begin >= start + 72) continue;
                        assert(begin == start + covered);
                        for (const auto &span : draw.at("native_spans")) assert(span.at("group").is_null());
#ifdef HUD_DRAW_TEST
                        const std::array<MGS1HUDMapping::Span, 1> marked {{
                            { begin, draw.at("vertex_count").get<unsigned>(), 1 } }};
                        assert(MGS1HUDPSX::DrawPlan(marked).Type == MGS1HUDPSX::Kind::HUD);
#endif
                        covered += draw.at("vertex_count").get<unsigned>();
                    }
                    assert(covered == 72);
                    suppressorVertices += covered;
                    std::array<Vertex, 4> bounds {{
                        { 12 * 16, 216 * 16, 1, 2, 3, 4, 5 }, { 65 * 16, 243 * 16, 1, 2, 3, 4, 5 },
                        { 68 * 16, 216 * 16, 1, 2, 3, 4, 5 }, { 119 * 16, 245 * 16, 1, 2, 3, 4, 5 }
                    }};
                    const auto before = bounds;
                    const std::array<MGS1HUDCommon::Range, 1> ranges {{ { 0, 4, 0 } }};
                    assert(MGS1HUDBar::Tracker::TransformGroup(bounds.data(), 4, ranges, .75));
                    assert(bounds[2].X - bounds[1].X == 36 && bounds[1].X - bounds[0].X == 636);
                    for (unsigned i = 0; i < bounds.size(); ++i)
                        assert(bounds[i].Y == before[i].Y && bounds[i].Perspective == before[i].Perspective
                            && bounds[i].U == before[i].U && bounds[i].V == before[i].V
                            && bounds[i].Color == before[i].Color && bounds[i].Texture == before[i].Texture);
                }
                if (ntscMenu && panelReplay.SelectedEmpty)
                {
                    ++selectedGroups;
                    assert(panelReplay.Height == 224 && panelReplay.Top == 184 && panelReplay.Anchor == 320
                        && panelReplay.Icon && panelReplay.Sprites == 6);
                    const uint64_t sequence = word.at("sequence").get<uint64_t>();
                    const nlohmann::json *lastPanel = nullptr;
                    for (const auto &group : capture.at("groups"))
                        if (group.at("kind") == "panels" && group.at("sequence").get<uint64_t>() < sequence)
                            lastPanel = &group;
                    assert(lastPanel);
                    const auto &lastRange = lastPanel->at("ranges").back();
                    const unsigned start = lastRange.at(0).get<unsigned>() + lastRange.at(1).get<unsigned>();
                    uint64_t generation = 0;
                    for (const auto &draw : capture.at("draws"))
                        if (draw.contains("native_spans"))
                            for (const auto &span : draw.at("native_spans"))
                                if (span.at("group") == lastPanel->at("mapping_group"))
                                    generation = draw.at("mapping_generation").get<uint64_t>();
                    unsigned covered = 0;
                    for (const auto &draw : capture.at("draws"))
                    {
                        if (!generation || draw.value("mapping_generation", uint64_t {}) != generation
                            || draw.at("start_vertex").get<unsigned>() < start
                            || draw.at("start_vertex").get<unsigned>() >= start + 66) continue;
                        assert(draw.at("start_vertex") == start + covered);
                        for (const auto &span : draw.at("native_spans")) assert(span.at("group").is_null());
                        covered += draw.at("vertex_count").get<unsigned>();
                    }
                    assert(covered == (selectedGroups == 6 ? 0 : 66));
                    selectedMappedVertices += covered;
                    std::array<Vertex, 4> bounds {{
                        { 200 * 16, 184 * 16, 1, 2, 3, 4, 5 }, { 251 * 16, 213 * 16, 1, 2, 3, 4, 5 },
                        { 256 * 16, 184 * 16, 1, 2, 3, 4, 5 }, { 307 * 16, 213 * 16, 1, 2, 3, 4, 5 }
                    }};
                    const auto before = bounds;
                    const std::array<MGS1HUDCommon::Range, 1> ranges {{ { 0, 4, 0 } }};
                    assert(MGS1HUDBar::Tracker::TransformGroup(bounds.data(), 4, ranges, .75, 320));
                    assert(bounds[2].X - bounds[1].X == 60 && bounds[3].X - bounds[2].X == 612);
                    for (unsigned i = 0; i < bounds.size(); ++i)
                        assert(bounds[i].Y == before[i].Y && bounds[i].Perspective == before[i].Perspective
                            && bounds[i].U == before[i].U && bounds[i].V == before[i].V
                            && bounds[i].Color == before[i].Color && bounds[i].Texture == before[i].Texture);
                }
                if (leftOverlap && panelReplay.Left == 68)
                {
                    assert(panelReplay.Anchor == 0 && panelReplay.MenuAnchor == 0 && panelReplay.Top == 216
                        && panelReplay.MenuIcon && panelReplay.Sprites == 10);
                    ++rationGroups;
                }
                if (rightOpening && (panelReplay.Left == 228 || panelReplay.Left == 242))
                {
                    assert(panelReplay.Anchor == -1 && panelReplay.Top == 216);
                    ++openingGroups;
                    const auto sequence = word.at("sequence").get<uint64_t>();
                    const auto captured = std::find_if(capture.at("groups").begin(), capture.at("groups").end(),
                        [sequence](const auto &group) {
                            return group.at("kind") == "panels" && group.at("sequence").template get<uint64_t>() == sequence + 1;
                        });
                    assert(captured != capture.at("groups").end() && captured->at("anchor") == 0);
                    unsigned count = 0;
                    for (const auto &range : captured->at("ranges")) count += range.at(1).template get<unsigned>();
                    assert(count == 66);
                    std::array<Vertex, 1> sliding {{ { static_cast<short>(panelReplay.Left * 16), 3456, 0, 1, 2, 3, 4 } }};
                    const std::array<MGS1HUDCommon::Range, 1> slidingRange {{ { 0, 1, 0 } }};
                    assert(!MGS1HUDBar::Tracker::TransformGroup(sliding.data(), 1, slidingRange, .75, panelReplay.Anchor));
                    assert(MGS1HUDBar::Tracker::TransformGroup(sliding.data(), 1, slidingRange, .75, 320));
                    assert(sliding[0].X == static_cast<short>((80 + panelReplay.Left * .75) * 16));
                }
                if (panelReplay.Departing)
                {
                    ++departingGroups;
                    if (panelSlide)
                    {
                        assert(panelReplay.Left == 256 + 16 * static_cast<int>(departingGroups) && panelReplay.Anchor == 320);
                        const auto sequence = word.at("sequence").get<uint64_t>();
                        const nlohmann::json *lastPanel = nullptr;
                        for (const auto &group : capture.at("groups"))
                            if (group.at("sequence").get<uint64_t>() < sequence) lastPanel = &group;
                        assert(lastPanel);
                        const auto &lastRange = lastPanel->at("ranges").back();
                        const unsigned start = lastRange.at(0).get<unsigned>() + lastRange.at(1).get<unsigned>();
                        uint64_t generation = 0;
                        for (const auto &draw : capture.at("draws"))
                            if (draw.contains("native_spans"))
                                for (const auto &span : draw.at("native_spans"))
                                    if (span.at("group") == lastPanel->at("mapping_group"))
                                        generation = draw.at("mapping_generation").get<uint64_t>();
                        assert(generation);
                        unsigned covered = 0;
                        for (const auto &draw : capture.at("draws"))
                        {
                            if (!draw.contains("native_spans") || draw.at("mapping_generation") != generation
                                || draw.at("start_vertex").get<unsigned>() < start) continue;
                            assert(draw.at("start_vertex") == start + covered);
                            for (const auto &span : draw.at("native_spans")) assert(span.at("group").is_null());
#ifdef HUD_DRAW_TEST
                            const std::array<MGS1HUDMapping::Span, 1> marked {{
                                { draw.at("start_vertex").get<unsigned>(), draw.at("vertex_count").get<unsigned>(), 1 } }};
                            assert(MGS1HUDPSX::DrawPlan(marked).Type == MGS1HUDPSX::Kind::HUD);
#endif
                            covered += draw.at("vertex_count").get<unsigned>();
                        }
                        assert(covered == 96);
                    }
                }
                if (panelReplay.Anchor < 0) ++unresolvedGroups;
                else
                {
                    if (pendingSocomCard)
                    {
                        assert(panelReplay.Anchor == 320 && panelReplay.Left == 256);
                        const nlohmann::json *next = nullptr;
                        for (const auto &group : capture.at("groups"))
                            if (group.at("sequence") > pendingSocomSequence) { next = &group; break; }
                        assert(next && next->at("kind") == "panels" && next->at("anchor") == 320
                            && next->at("sequence") == word.at("sequence").get<uint64_t>() + 1);
                        const unsigned covered = untaggedPrefix(*next, 102);
                        std::array<Vertex, 1> vertex {{ { 208, 3456, 1, 2, 3, 4, 5 } }};
                        const auto before = vertex;
                        const std::array<MGS1HUDCommon::Range, 1> range {{ { 0, 1, 0 } }};
                        assert(MGS1HUDBar::Tracker::TransformGroup(vertex.data(), 1, range, .75, panelReplay.Anchor));
                        assert(vertex[0].X == 1436);
                        vertex[0].X = before[0].X;
                        assert(std::memcmp(vertex.data(), before.data(), sizeof(vertex)) == 0);
                        ++resolvedSocomCards;
                        socomVertices += covered;
                        pendingSocomCard = false;
                    }
                    leftGroups += panelReplay.Anchor == 0 ? 1 + unresolvedGroups : 0;
                    rightGroups += panelReplay.Anchor == 320 ? 1 + unresolvedGroups : 0;
                    unresolvedGroups = 0;
                }
            }
            if (panelReplay.Failed)
            {
                assert(!pendingSocomCard);
                pendingSocomCard = false;
                unresolvedGroups = 0;
            }
        }
        if (fixture.Is("panels")) assert(leftGroups == 4 && rightGroups == 4 && panelPrimitives == 136);
        if (ntscMenu)
        {
            assert(leftGroups == 0 && rightGroups == 36 && panelPrimitives == 510
                && selectedGroups == 6 && selectedMappedVertices == 330
                && descriptionGroups == 5 && descriptionPrimitives == 110);
            std::cout << "Integral menu: all six selected panels recognized, 330 previously untagged vertices matched in five uploaded frames;"
                " corrected panel bounds do not overlap; five complete descriptions recognized.\n";
        }
        if (suppressor)
        {
            assert(suppressorGroups == 6 && suppressorVertices == 432
                && leftGroups == 42 && rightGroups == 0 && descriptionGroups == 6);
            std::cout << "Suppressor capture: six previously rejected selected panels and six descriptions recognized;"
                " 432 previously untagged panel vertices matched; corrected label bounds retain a 2.25-pixel gap to the next panel.\n";
        }
        if (leftMany)
        {
            assert(leftGroups == 54 && rightGroups == 0 && descriptionGroups == 6);
            unsigned recovered = 0;
            for (const auto &group : capture.at("groups"))
            {
                assert(group.at("kind") == "panels" && group.at("anchor") == 0);
                const unsigned end = group.at("ranges").front().at(0).get<unsigned>();
                uint64_t generation = 0;
                for (const auto &draw : capture.at("draws"))
                    if (draw.contains("native_spans"))
                        for (const auto &span : draw.at("native_spans"))
                            if (span.at("group") == group.at("mapping_group"))
                                generation = draw.at("mapping_generation").get<uint64_t>();
                assert(generation && end >= 312);
                unsigned covered = 0;
                for (const auto &draw : capture.at("draws"))
                {
                    if (!draw.contains("native_spans") || draw.at("mapping_generation") != generation) continue;
                    const unsigned begin = draw.at("start_vertex").get<unsigned>();
                    if (begin < end - 312 || begin >= end) continue;
                    assert(begin == end - 312 + covered);
                    for (const auto &span : draw.at("native_spans")) assert(span.at("group").is_null());
                    covered += draw.at("vertex_count").get<unsigned>();
                }
                assert(covered == 312);
                recovered += covered;
            }
            assert(recovered == 1872 && descriptionPrimitives == 126);
            std::cout << "Expanded left menu: all 54 panels and six 40-pixel LIFE descriptions recognized.\n";
        }
        if (mineDetector)
        {
            assert(leftGroups == 54 && rightGroups == 0 && descriptionGroups == 0);
            assert(mineGroups == 6 && mineVertices == 432);
            std::cout << "Alternate mine-detector palette: all 54 left menu panels recognized.\n";
        }
        if (equippedMine)
        {
            assert(leftGroups == 213 && rightGroups == 213 && descriptionGroups == 0 && unresolvedGroups == 0);
            assert(mineGroups == 213 && mineVertices == 15336);
            assert(capture.at("words").size() == 1048576 && capture.at("dropped_draws") == 0
                && capture.at("dropped_groups") == 0 && capture.at("dropped_uploads") == 0
                && capture.at("dropped_mapping_events") == 0);
            std::cout << "Equipped mine detector: all 213 left panels and 213 unchanged right panels recognized;"
                " 15336 previously untagged left-panel vertices recovered.\n";
        }
        if (itemAnimation)
        {
            assert(leftGroups == 54 && rightGroups == 0 && descriptionGroups == 0 && unresolvedGroups == 0);
            std::cout << "Item menu animation: all 54 panels retain the left anchor through upper-row and opposite-edge crossings.\n";
        }
        if (scopeCycle)
        {
            assert(scopeGroups == 9 && scopeVertices == 540 && leftGroups == 2565 && rightGroups == 0
                && upperIconlessGroups == 8 && upperIconlessVertices == 576
                && panelPrimitives == 32737 && descriptionGroups == 45 && unresolvedGroups == 0);
            std::cout << "Scope cycling: nine iconless Scope and eight body-armor cards recovered with verified left anchors;"
                " all 1116 previously untagged vertices covered.\n";
        }
        if (alternateNikita)
        {
            assert(leftGroups == 0 && rightGroups == 63 && descriptionGroups == 7 && unresolvedGroups == 0);
            assert(mineGroups == 7 && mineVertices == 672);
            std::cout << "Alternate Nikita: all 63 weapon-menu panels recognized.\n";
        }
        if (lateMine)
        {
            assert(leftGroups == 63 && rightGroups == 0 && descriptionGroups == 7 && unresolvedGroups == 0);
            assert(mineGroups == 7 && mineVertices == 504);
            std::cout << "Late-game mine detector: all 63 panels and seven 96-pixel LIFE descriptions recognized;"
                " 504 previously untagged mine-detector vertices matched.\n";
        }
        if (frozenRation)
        {
            assert(leftGroups == 63 && rightGroups == 0 && descriptionGroups == 7 && unresolvedGroups == 0);
            assert(mineGroups == 7 && mineVertices == 672);
            std::cout << "Frozen ration: all 63 panels and seven descriptions recognized;"
                " 672 previously untagged ration/banner vertices matched.\n";
        }
        if (leftGaps)
        {
            assert(leftGroups == 63 && rightGroups == 0 && descriptionGroups == 7 && unresolvedGroups == 0);
            assert(mineGroups == 7 && mineVertices == 504);
            std::cout << "Left menu gaps: all 63 cards recognized with the left anchor;"
                " seven mine-detector cards cover 504 previously untagged vertices.\n";
        }
        if (palKey)
        {
            assert(leftGroups == 63 && rightGroups == 0 && descriptionGroups == 7 && unresolvedGroups == 0);
            assert(mineGroups == 7 && mineVertices == 504);
            std::cout << "PAL key: all 63 cards complete with the left anchor;"
                " seven PAL key cards cover 504 previously untagged vertices.\n";
        }
        if (minePalettes)
        {
            assert(leftGroups == 63 && rightGroups == 0 && descriptionGroups == 7 && unresolvedGroups == 0);
            assert(mineGroups == 7 && mineVertices == 504);
            std::cout << "Mine-detector menu palettes: all 63 cards complete with the left anchor;"
                " seven mine-detector cards cover 504 previously untagged vertices.\n";
        }
        if (frozenEquipped)
        {
            assert(leftGroups == 7 && rightGroups == 0 && descriptionGroups == 0 && unresolvedGroups == 0);
            assert(mineGroups == 7 && mineVertices == 672);
            std::cout << "Equipped frozen ration: seven complete left panels cover 672 previously untagged vertices.\n";
        }
        if (psg1Menu)
        {
            assert(leftGroups == 0 && rightGroups == 63 && descriptionGroups == 7 && unresolvedGroups == 0);
            assert(mineGroups == 7 && mineVertices == 630 && menuLifePrimitives == 77);
            std::array<Vertex, 4> bounds {{
                { 251 * 16, 216 * 16, 1, 2, 3, 4, 5 }, { 256 * 16, 216 * 16, 1, 2, 3, 4, 5 },
                { 258 * 16, 218 * 16, 1, 2, 3, 4, 5 }, { 310 * 16, 231 * 16, 1, 2, 3, 4, 5 }
            }};
            const auto before = bounds;
            const std::array<MGS1HUDCommon::Range, 1> ranges {{ { 0, 4, 0 } }};
            assert(MGS1HUDBar::Tracker::TransformGroup(bounds.data(), 4, ranges, .75, 320));
            assert(bounds[1].X - bounds[0].X == 60 && bounds[3].X - bounds[2].X == 624);
            for (unsigned i = 0; i < bounds.size(); ++i)
                assert(bounds[i].Y == before[i].Y && bounds[i].Perspective == before[i].Perspective
                    && bounds[i].U == before[i].U && bounds[i].V == before[i].V
                    && bounds[i].Color == before[i].Color && bounds[i].Texture == before[i].Texture);
            std::cout << "PSG1 menu: all 63 cards and seven LIFE descriptions recognized;"
                " 630 previously untagged selected-card vertices matched.\n";
        }
        if (rightPalettes)
        {
            assert(leftGroups == 0 && rightGroups == 63 && descriptionGroups == 7 && unresolvedGroups == 0);
            assert(recoveredRightGroups == 7 && recoveredRightVertices == 3360);
            std::cout << "Right menu palettes: all 63 cards and seven descriptions recognized;"
                " 3360 previously untagged horizontal-card/Stinger vertices matched.\n";
        }
        if (stingerOpening)
        {
            assert(leftGroups == 0 && rightGroups == 18 && descriptionGroups == 0 && unresolvedGroups == 0);
            assert(unanchoredOpeningPanels == 2 && recoveredRightGroups == 1 && recoveredRightVertices == 108);
            std::cout << "Stinger opening: all 18 cards corrected after verified right-column anchoring;"
                " one crossing card covers 108 previously untagged vertices.\n";
        }
        if (stingerRaised)
        {
            assert(leftGroups == 0 && rightGroups == 62 && descriptionGroups == 6 && unresolvedGroups == 0);
            assert(recoveredRightGroups == 6 && recoveredRightVertices == 648);
            std::cout << "Raised Stinger: all 62 complete cards and six descriptions recognized;"
                " six uploaded raised-icon cards cover 648 previously untagged vertices; final selected card is truncated.\n";
        }
        if (socomAnimation)
        {
            assert(leftGroups == 0 && rightGroups == 63 && descriptionGroups == 0 && unresolvedGroups == 0);
            assert(recoveredRightGroups == 1 && recoveredRightVertices == 516);
            std::cout << "SOCOM animation: all 63 cards recognized; one iconless entering PSG1 card"
                " resolves four pending horizontal cards, recovering 516 previously untagged native vertices.\n";
        }
        if (psg1Variable)
        {
            std::cout << "Variable-ammo PSG1 replay: " << leftGroups << " left cards, " << rightGroups
                << " right cards, " << descriptionGroups << " descriptions, " << unresolvedGroups
                << " unresolved cards, " << recoveredRightVertices << " recovered vertices, "
                << menuLifePrimitives << " menu LIFE primitives.\n" << std::flush;
            assert(leftGroups == 0 && rightGroups == 1152 && descriptionGroups == 88 && unresolvedGroups == 0);
            assert(iconlessSocomCards == 2 && resolvedSocomCards == 2 && socomVertices == 204 && !pendingSocomCard);
            assert(recoveredRightGroups == 3 && recoveredRightVertices == 1548);
            assert(menuLifePrimitives == 88 * 11 && descriptionPrimitives == 88 * 22);
            assert(capture.at("words").size() == 1048576 && capture.at("dropped_draws") == 0
                && capture.at("dropped_groups") == 0 && capture.at("dropped_uploads") == 0
                && capture.at("dropped_mapping_events") == 0);
            std::cout << "Variable-ammo PSG1: all 1152 cards and 88 descriptions recognized;"
                " three iconless entries recover 1548 native vertices; two SOCOM closing cards recover"
                " another 204 vertices after column-proven ownership; all 88 80-pixel menu LIFE bars retained.\n";
        }
        if (menuLifeWidth)
        {
            assert(leftGroups == 0 && rightGroups == 1233 && descriptionGroups == 137 && unresolvedGroups == 0);
            assert(menuLifeWidths == 137 && menuLifePrimitives == 137 * 11 && descriptionPrimitives == 137 * 22);
            assert(capture.at("words").size() == 1048576 && capture.at("dropped_draws") == 0
                && capture.at("dropped_groups") == 0 && capture.at("dropped_uploads") == 0
                && capture.at("dropped_mapping_events") == 0);
            std::cout << "Menu LIFE width: all 1233 cards and 137 descriptions recognized;"
                " all 137 88-pixel LIFE bars retain their menu anchor/Y; 18084 untagged description vertices verified.\n";
        }
        if (palKeyLife)
        {
            assert(leftGroups == 1206 && rightGroups == 0 && descriptionGroups == 134 && unresolvedGroups == 0);
            assert(menuLifeWidths == 134 && menuLifePrimitives == 134 * 11
                && descriptionPrimitives == 134 * 22 && palIllustrations == 134);
            assert(capture.at("words").size() == 1048576 && capture.at("dropped_draws") == 0
                && capture.at("dropped_groups") == 0 && capture.at("dropped_uploads") == 0
                && capture.at("dropped_mapping_events") == 0);
            std::cout << "PAL key LIFE: all 1206 cards and 134 illustrated descriptions recognized;"
                " 17688 untagged description vertices verified, including 8844 LIFE vertices;"
                " LIFE retains its menu anchor/Y and the illustration remains unscaled.\n";
        }
        if (noItemCrossing)
        {
            assert(leftGroups == 0 && rightGroups == 63 && descriptionGroups == 1 && unresolvedGroups == 0);
            assert(emptyOpeningPanels == 5 && recoveredRightGroups == 1 && recoveredRightVertices == 66);
            std::cout << "NO ITEM crossing: all 63 cards recognized; five empty entries wait for the right column,"
                " including 66 previously untagged vertices at X=5.\n";
        }
        if (stingerNoUse)
        {
            assert(leftGroups == 0 && rightGroups == 63 && descriptionGroups == 7 && unresolvedGroups == 0);
            assert(recoveredRightGroups == 7 && recoveredRightVertices == 798);
            std::cout << "Crouched Stinger NO USE: all 63 cards and seven descriptions recognized;"
                " seven banner cards recover 798 previously untagged native vertices.\n";
        }
        if (nikitaOpening)
        {
            assert(leftGroups == 0 && rightGroups == 504 && descriptionGroups == 47 && unresolvedGroups == 0);
            assert(recoveredRightGroups == 1 && recoveredRightVertices == 492);
            assert(capture.at("words").size() == 262144 && capture.at("dropped_draws") == 0
                && capture.at("dropped_groups") == 0 && capture.at("dropped_uploads") == 0
                && capture.at("dropped_mapping_events") == 0);
            std::cout << "Nikita opening: all 504 cards and 47 descriptions recognized;"
                " iconless entering card resolves four pending cards, recovering 492 native vertices;"
                " extended capture reaches 262144 words with no dropped records.\n";
        }
        if (nikitaNoUse)
        {
            assert(leftGroups == 0 && rightGroups == 1449 && descriptionGroups == 152 && unresolvedGroups == 0);
            assert(recoveredRightGroups == 1 && recoveredRightVertices == 498);
            assert(capture.at("words").size() == 1048576 && capture.at("dropped_draws") == 0
                && capture.at("dropped_groups") == 0 && capture.at("dropped_uploads") == 0
                && capture.at("dropped_mapping_events") == 0);
            std::cout << "Nikita NO USE re-entry: all 1449 cards and 152 descriptions recognized;"
                " exact iconless label/ammo/banner sequence resolves four pending cards, recovering 498 native vertices.\n";
        }
        if (stunOpening)
        {
            assert(leftGroups == 0 && rightGroups == 486 && descriptionGroups == 45 && unresolvedGroups == 0);
            assert(recoveredRightGroups == 1 && recoveredRightVertices == 516);
            std::cout << "Stun grenade opening: all 486 cards and 45 descriptions recognized;"
                " iconless entering card resolves four pending cards, recovering 516 native vertices.\n";
        }
        if (psg1Equipped)
        {
            assert(leftGroups == 72 && rightGroups == 72 && descriptionGroups == 0 && unresolvedGroups == 0);
            assert(recoveredRightGroups == 72 && recoveredRightVertices == 6912);
            std::cout << "Equipped PSG1: all 72 right panels and 72 unchanged left panels recognized;"
                " 6912 previously untagged right-panel vertices verified.\n";
        }
        if (famasEquipped)
        {
            const unsigned frames = famasFiring ? 40 : famasVariable ? 63 : 64;
            assert(leftGroups == frames && rightGroups == frames && descriptionGroups == 0 && unresolvedGroups == 0);
            assert(recoveredRightGroups == frames && recoveredRightVertices == frames * (famasVariable ? 228 : 234));
            std::cout << "Equipped FAMAS: all " << frames << " right and left panels recognized; "
                << recoveredRightVertices << " native vertices recovered.\n";
        }
        if (stinger)
        {
            assert(stingerGroups == 6 && stingerVertices == 720 && leftGroups == 0
                && rightGroups == 12 && descriptionGroups == 6);
            std::cout << "Stinger capture: six selected panels, 720 previously untagged vertices and six descriptions recognized;"
                " panel width matches other entries while preserving the wide icon.\n";
        }
        if (equippedStinger)
        {
            assert(stingerGroups == 23 && stingerVertices == 2622 && leftGroups == 0
                && rightGroups == 23 && descriptionGroups == 0);
            std::cout << "Equipped Stinger: 23 complete panels and 2622 previously untagged vertices recognized;"
                " inventory and equipped icon variants retain identical corrected geometry.\n";
        }
        if (nikita && !equippedNikita)
        {
            assert(stingerGroups == 8 && stingerVertices == 912 && leftGroups == 0 && rightGroups == 16);
            std::cout << "Nikita capture: eight selected panels and 912 previously untagged vertices recognized;"
                " frame width matches other entries and native icon Y is preserved.\n";
        }
        if (equippedNikita)
        {
            assert(stingerGroups == 7 && stingerVertices == 798 && leftGroups == 0
                && rightGroups == 7 && descriptionGroups == 0);
            std::cout << "Equipped Nikita: seven complete panels and 798 previously untagged vertices recognized;"
                " collapsed and expanded variants use identical corrected icon geometry.\n";
        }
        if (ntscSD)
        {
            assert(leftGroups == 30 && rightGroups == 0 && descriptionGroups == 6);
            unsigned nativeDraws = 0, resolveDraws = 0;
            for (const auto &draw : capture.at("draws"))
            {
                if (draw.at("target_slot_0").is_null()) continue;
                const auto &target = draw.at("target_slot_0");
                if (target.at("format") == 28)
                {
                    assert(draw.at("viewports").at(0).at(2) == 320
                        && draw.at("viewports").at(0).at(3) == 240);
                    ++nativeDraws;
                }
                if (target.at("texture_size") == nlohmann::json::array({ 320, 240 })
                    && target.at("format") == 87) ++resolveDraws;
            }
            assert(nativeDraws == 258 && resolveDraws == 12);
            std::cout << "Integral SD capture: 30 panels and six descriptions recognized;"
                " 258 native 320x240 draws and 12 BGRA resolves use the supported NTSC surface size.\n";
        }
        if (fixture.Is("panels-card")) assert(leftGroups == 4 && rightGroups == 4 && panelPrimitives == 152);
        if (fixture.Is("item-menu")) assert(leftGroups == 30 && rightGroups == 0 && panelPrimitives == 370);
        if (fixture.Is("item-description")) assert(leftGroups == 24 && rightGroups == 0 && panelPrimitives == 296);
        if (fixture.Is("item-shuffle")) assert(leftGroups == 24 && rightGroups == 0 && panelPrimitives == 296);
        if (fixture.Is("weapon-menu")) assert(leftGroups == 0 && rightGroups == 12 && panelPrimitives == 172);
        if (fixture.Is("weapon-description"))
            assert(descriptionGroups == 5 && descriptionPrimitives == 110 && leftGroups == 0 && rightGroups == 15);
        if (fixture.Is("left-description"))
            assert(descriptionGroups == 4 && descriptionPrimitives == 84 && leftGroups == 24 && rightGroups == 0);
        if (panelSlide) assert(departingGroups == 3 && leftGroups == 18 && rightGroups == 3);
        if (rightOpening)
        {
            assert(openingGroups == 4 && leftGroups == 5 && rightGroups == 12 && unresolvedGroups == 0);
            std::cout << "Right menu opening: four incorrectly left-anchored captured panels now wait for the right anchor;"
                " all 264 sliding vertices and 17 complete panels accounted for.\n";
        }
        if (leftRotation)
        {
            assert(panelPrimitives == 296 && leftGroups == 24 && rightGroups == 0 && unresolvedGroups == 0);
            std::map<uint64_t, unsigned> coverage;
            unsigned originallyTagged = 0;
            for (const auto &draw : capture.at("draws"))
            {
                if (!draw.contains("native_spans") || draw.at("start_vertex").get<unsigned>() < 3840) continue;
                const auto generation = draw.at("mapping_generation").get<uint64_t>();
                const auto start = draw.at("start_vertex").get<unsigned>();
                const auto count = draw.at("vertex_count").get<unsigned>();
                assert(start == 3840 + coverage[generation]);
                coverage[generation] += count;
                for (const auto &span : draw.at("native_spans"))
                    if (!span.at("group").is_null()) originallyTagged += span.at("count").get<unsigned>();
#ifdef HUD_DRAW_TEST
                const std::array<MGS1HUDMapping::Span, 1> marked {{ { start, count, 1 } }};
                assert(MGS1HUDPSX::DrawPlan(marked).Type == MGS1HUDPSX::Kind::HUD);
#endif
            }
            assert(coverage.size() == 4 && originallyTagged == 504);
            for (const auto &[generation, count] : coverage) assert(count == 444);
            std::cout << "Left menu rotation: all 24 panels classified; 1,776 contiguous HUD vertices,"
                " including 1,272 previously untagged vertices; no unresolved trailing entries.\n";
        }
        if (leftOverlap)
        {
            assert(rationGroups == 7 && panelPrimitives == 602 && leftGroups == 49 && rightGroups == 0
                && unresolvedGroups == 0 && descriptionGroups == 7 && descriptionPrimitives == 147);
            std::map<uint64_t, unsigned> rationCoverage;
            for (const auto &draw : capture.at("draws"))
            {
                if (!draw.contains("native_spans")) continue;
                const auto start = draw.at("start_vertex").get<unsigned>();
                if (start < 2502 || start >= 2592) continue;
                const auto generation = draw.at("mapping_generation").get<uint64_t>();
                const auto count = draw.at("vertex_count").get<unsigned>();
                assert(start == 2502 + rationCoverage[generation] && count <= 2592 - start);
                for (const auto &span : draw.at("native_spans")) assert(span.at("group").is_null());
                rationCoverage[generation] += count;
#ifdef HUD_DRAW_TEST
                const std::array<MGS1HUDMapping::Span, 1> marked {{ { start, count, 1 } }};
                assert(MGS1HUDPSX::DrawPlan(marked).Type == MGS1HUDPSX::Kind::HUD);
#endif
            }
            assert(rationCoverage.size() == 7);
            for (const auto &[generation, count] : rationCoverage) assert(count == 90);
            std::array<Vertex, 4> neighbours {{
                { 68 * 16, 3456, 0, 1, 2, 3, 4 }, { 119 * 16, 3456, 0, 1, 2, 3, 4 },
                { 124 * 16, 3456, 0, 1, 2, 3, 4 }, { 175 * 16, 3456, 0, 1, 2, 3, 4 }
            }};
            const std::array<MGS1HUDCommon::Range, 1> neighbourRange {{ { 0, 4, 0 } }};
            assert(MGS1HUDBar::Tracker::TransformGroup(neighbours.data(), 4, neighbourRange, .75, 0));
            assert(neighbours[0].X == 51 * 16 && neighbours[1].X == 1428
                && neighbours[2].X == 93 * 16 && neighbours[3].X == 2100);
            assert(neighbours[1].X < neighbours[2].X);
            std::cout << "Left menu overlap: seven 0x787D ration panels recognized; all 630 missing vertices covered,"
                " 49 panels and seven descriptions complete; corrected adjacent panels do not overlap.\n";
        }
        if (menuLife)
        {
            assert(descriptionGroups == 6 && descriptionPrimitives == 126 && menuLifePrimitives == 66);
            unsigned descriptions = 0;
            for (const auto &group : capture.at("groups"))
            {
                if (group.at("kind") != "menu_description") continue;
                assert(group.at("ranges").front().at(0) == 3000);
                unsigned count = 0;
                for (const auto &range : group.at("ranges")) count += range.at(1).get<unsigned>();
                assert(count == 126);
                ++descriptions;
            }
            assert(descriptions == 6);
            std::cout << "Menu LIFE capture: six complete descriptions; exactly 396 LIFE vertices selected"
                " for width/lettering correction, leaving 360 background/title/description vertices unchanged.\n";
        }
        if (departingGroups) std::cout << "Departing equipped panels: " << departingGroups << " complete groups.\n";
        if (descriptionGroups)
            std::cout << "Menu description trace: " << descriptionPrimitives << " primitives, " << descriptionGroups
                << " complete quality-only groups; exact unclassified suffix coverage checked with description selectors.\n";
        std::cout << "Panel trace: " << panelPrimitives << " primitives, " << leftGroups << " left and " << rightGroups << " right groups.\n";
        if (protectedPAL) assert(groups == 257 && borders == 1028 && leftGroups == 257 && rightGroups == 257);
        if (gunnerDeath)
        {
            std::map<uint64_t, bool> begun;
            std::map<uint64_t, unsigned> lateWorld;
            unsigned mappedDraws = 0, worldRuns = 0, worldVertices = 0;
            for (const auto &draw : capture.at("draws"))
            {
                if (!draw.contains("native_spans")) continue;
                ++mappedDraws;
                std::vector<MGS1HUDMapping::Span> spans;
                unsigned count = 0;
                for (const auto &span : draw.at("native_spans"))
                {
                    const auto group = span.at("group").is_null() ? std::optional<unsigned> {}
                        : std::optional<unsigned> { span.at("group").get<unsigned>() };
                    spans.push_back({ span.at("start").get<unsigned>(), span.at("count").get<unsigned>(), group });
                    count += spans.back().Count;
                }
                assert(count == draw.at("vertex_count"));
                const auto plan = MGS1HUDPSX::DrawPlan(spans);
                assert(plan.Type != MGS1HUDPSX::Kind::Unsupported);
                const auto generation = draw.at("mapping_generation").get<uint64_t>();
                unsigned consumed = 0;
                for (const auto &run : plan.Runs)
                {
                    assert(run.Start == spans.front().Start + consumed && run.Count % 3 == 0);
                    if (run.Group) begun[generation] = true;
                    else if (begun[generation])
                    {
                        ++lateWorld[generation];
                        ++worldRuns;
                        worldVertices += run.Count;
                    }
                    consumed += run.Count;
                }
                assert(consumed == count);
            }
            assert(mappedDraws == 6170 && begun.size() == 177 && lateWorld.size() == 63
                && worldRuns == 662 && worldVertices == 40410);
            assert(gunnerGroups == 63 && lifeGroups == 126 && groups == 177 && leftGroups == 114 && rightGroups == 114);
            assert(capture.at("words").size() == 1048576 && capture.at("groups").size() == 531
                && capture.at("draws").size() == 15645 && capture.at("uploads").size() == 896);
            assert(capture.at("dropped_draws") == 0 && capture.at("dropped_groups") == 0
                && capture.at("dropped_uploads") == 0 && capture.at("dropped_mapping_events") == 0);
            std::cout << "Gunner SD death: all 6170 mapped draws partition into complete ordered triangles;"
                " 662 late-world runs (40410 vertices) no longer reject 63 health-bar frames;"
                " all 531 classified groups preserved. Live GPU compositing/performance remains to be checked.\n";
        }
        if (fixture.Is("ocelot-sd-subtitles"))
        {
            MGS1HUDSubtitle::Tracker subtitles;
            std::map<uint64_t, std::pair<unsigned, unsigned>> subtitleRanges;
            for (const auto &word : capture.at("words"))
            {
                const auto fifo = word.at("fifo_prefix").get<std::vector<uint32_t>>();
                if (subtitles.AcceptWord(word.at("word").get<uint32_t>(), word.at("fifo_position").get<unsigned>(),
                    fifo.data(), word.at("draw_top_left").get<uint32_t>(), word.at("draw_bottom_right").get<uint32_t>(),
                    word.at("draw_offset").get<uint32_t>(), word.at("render_origin").at(0).get<int>())
                    != MGS1HUDSubtitle::Part::Complete) continue;
                const nlohmann::json *life = nullptr;
                for (const auto &group : capture.at("groups"))
                    if (group.at("kind") == "life" && group.at("sequence") < word.at("sequence")) life = &group;
                assert(life);
                const auto &last = life->at("ranges").back();
                const unsigned start = last.at(0).get<unsigned>() + last.at(1).get<unsigned>();
                const nlohmann::json *copy = nullptr;
                for (const auto &upload : capture.at("uploads"))
                    if (upload.at("upload_kind") == "native_copy" && upload.at("sequence") > word.at("sequence"))
                    {
                        copy = &upload;
                        break;
                    }
                assert(copy && copy->at("native_source") == life->at("native_data"));
                assert((start + 30) * 20 <= copy->at("bytes").get<unsigned>());
                assert(subtitleRanges.emplace(copy->at("generation").get<uint64_t>(), std::pair { start, 30u }).second);
            }
            assert(subtitleRanges.size() == 49);
            std::map<uint64_t, unsigned> covered;
            std::map<uint64_t, bool> hudStarted;
            unsigned oldMixedRejections = 0;
            for (const auto &draw : capture.at("draws"))
            {
                if (!draw.contains("native_spans")) continue;
                const auto generation = draw.at("mapping_generation").get<uint64_t>();
                std::vector<MGS1HUDMapping::Span> original, tagged;
                for (const auto &span : draw.at("native_spans"))
                {
                    const unsigned begin = span.at("start").get<unsigned>();
                    const unsigned end = begin + span.at("count").get<unsigned>();
                    const auto group = span.at("group").is_null() ? std::optional<unsigned> {}
                        : std::optional<unsigned> { span.at("group").get<unsigned>() };
                    original.push_back({ begin, end - begin, group });
                    const auto found = subtitleRanges.find(generation);
                    if (!group && found != subtitleRanges.end())
                    {
                        const auto [first, count] = found->second;
                        const unsigned left = (std::max)(begin, first);
                        const unsigned right = (std::min)(end, first + count);
                        if (left < right)
                        {
                            if (begin < left) tagged.push_back({ begin, left - begin, {} });
                            tagged.push_back({ left, right - left, 0x80000000u });
                            if (right < end) tagged.push_back({ right, end - right, {} });
                            covered[generation] += right - left;
                            continue;
                        }
                    }
                    tagged.push_back(original.back());
                }
                bool legacyHUD = false;
                for (const auto &span : original)
                {
                    if (span.Group) legacyHUD = true;
                    else if (legacyHUD) { ++oldMixedRejections; break; }
                }
                const auto plan = MGS1HUDPSX::DrawPlan(tagged);
                assert(plan.Type != MGS1HUDPSX::Kind::Unsupported);
                assert(!hudStarted[generation] || (plan.HUD && plan.Runs.front().Group));
                hudStarted[generation] = plan.HUD != 0;
            }
            assert(oldMixedRejections == 49 && covered.size() == 49 && hudStarted.size() == 67);
            for (const auto &[generation, count] : covered) assert(count == 30);
            assert(lifeGroups == 268 && leftGroups == 10 && rightGroups == 10);
            assert(capture.at("dropped_draws") == 0 && capture.at("dropped_groups") == 0
                && capture.at("dropped_uploads") == 0 && capture.at("dropped_mapping_events") == 0);
            std::cout << "Ocelot SD subtitles: 49 complete five-sprite groups recover 1470 untagged vertices;"
                " all 67 submissions retain a classified HUD suffix and all 268 bars/ammo groups remain recognized.\n";
        }
        if (ntscUnclassified)
            assert(groups == 10 && borders == 40 && leftGroups == 10 && rightGroups == 0
                && panelPrimitives == 150 && descriptionGroups == 0);
    }
}

static void TestSignatures(std::string_view path)
{
    {
        std::ifstream input;
        input.exceptions(std::ios::failbit | std::ios::badbit);
        input.open(std::string(path), std::ios::binary);
        const std::vector<unsigned char> image(std::istreambuf_iterator<char>(input), {});
        constexpr std::array<unsigned char, 10> signature { 0x48, 0x8B, 0x4B, 0x18, 0x44, 0x8B, 0xC6, 0x48, 0x8B, 0xD5 };
        unsigned matches = 0;
        for (auto position = image.begin(); position != image.end();)
        {
            position = std::search(position, image.end(), signature.begin(), signature.end());
            if (position == image.end()) break;
            ++matches;
            ++position;
        }

        assert(matches == 1);
        std::cout << "Native tail signature: one match.\n";
        const std::vector<std::vector<int>> mappingSignatures {
            { 0x4C, 0x8B, 0xDC, 0x49, 0x89, 0x5B, -1, 0x55, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57, 0x49, 0x8D, 0xAB },
            { 0xE8, -1, -1, -1, -1, 0x49, 0x8B, 0x45, -1, 0x48, 0x8B, 0x08 },
            { 0x47, 0x8B, 0x44, 0xA5, 0x14, 0x43, 0x8B, 0x54, 0xA5, 0x08, 0x49, 0x03, 0x52, 0x30,
                0x43, 0x8B, 0x4C, 0xA5, 0x10, 0x49, 0x03, 0x49, 0x30, 0xE8, -1, -1, -1, -1, 0x83, 0xC6, 0x06 },
            { 0x48, 0x89, 0x5C, 0x24, -1, 0x55, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57,
                0x48, 0x8D, 0x6C, 0x24, -1, 0x48, 0x81, 0xEC, 0x60, 0x01, 0x00, 0x00, 0x0F, 0x29, 0xB4, 0x24,
                -1, -1, -1, -1, 0x48, 0x8B, 0x05, -1, -1, -1, -1, 0x48, 0x33, 0xC4, 0x48, 0x89, 0x45, -1, 0x8B, 0xF2 }
        };
        for (const auto &pattern : mappingSignatures)
        {
            unsigned patternMatches = 0;
            for (auto position = image.begin(); position != image.end();)
            {
                position = std::search(position, image.end(), pattern.begin(), pattern.end(),
                    [](unsigned char byte, int expected) { return expected < 0 || byte == expected; });
                if (position == image.end()) break;
                ++patternMatches;
                ++position;
            }
            assert(patternMatches == 1);
        }
        std::cout << "HAL submission, native upload, staging copy and renderer execution signatures: one match each.\n";
    }
}

int main(int argc, char **argv)
{
    std::vector<std::string_view> arguments(argv + 1, argv + argc);
    Options options;
    std::string error;
    if (!ParseOptions(arguments, options, error))
    {
        std::cerr << error << '\n';
        Usage(std::cerr);
        return 1;
    }
    if (options.Help)
    {
        Usage(std::cout);
        return 0;
    }
#ifndef HUD_DRAW_TEST
    if (options.Selected == Suite::GPU)
    {
        std::cerr << "GPU suite is not compiled in; rebuild with HUD_DRAW_TEST and D3D11/D3DCompiler libraries.\n";
        return 1;
    }
#endif
    try
    {
        const bool all = options.Selected == Suite::All;
        if (all || options.Selected == Suite::Classifiers)
        {
            TestOptions();
            TestMetadata();
            TestRegionalBounds();
            TestBars();
            TestStatusBarStructure();
            TestSlidingOcelot();
            TestDescriptions();
            TestPanels();
            TestTransforms();
            TestRadar();
            TestSubtitles();
            std::cout << "Classifier, metadata, transform and runner-option checks passed.\n";
        }
        if (all || options.Selected == Suite::Mapping) TestMapping();
#ifdef HUD_DRAW_TEST
        if (all || options.Selected == Suite::GPU) TestGPU();
#endif
        if (!options.CapturePath.empty()) TestCapture(options.CapturePath, *options.Fixture);
        if (!options.ImagePath.empty()) TestSignatures(options.ImagePath);
    }
    catch (const std::ios_base::failure &failure)
    {
        std::cerr << "HUD test input failure [" << options.CapturePath << "] [" << options.ImagePath
            << "]: " << failure.what() << '\n';
        return 1;
    }
    catch (const nlohmann::json::exception &failure)
    {
        std::cerr << "HUD capture JSON failure [" << options.CapturePath << "]: " << failure.what() << '\n';
        return 1;
    }
    return 0;
}