#include "mgs1_primitive_precision.h"
#include <cassert>
#include <iostream>
#include <random>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#ifdef _WIN64
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

using namespace MGS1PrimitivePrecision;

template<class F> void Throws(F function)
{
    bool rejected = false;
    try { function(); } catch (const std::runtime_error &) { rejected = true; }
    assert(rejected);
}

uint32_t XY(int x, int y)
{
    return uint32_t(static_cast<uint16_t>(x)) | (uint32_t(static_cast<uint16_t>(y)) << 16);
}

bool Apply(const Sources &sources, const MGS1RenderCaptureSource::Match &source,
    std::span<M2_VertexGPU_MGS1> vertices, bool highp)
{
    return MGS1PrimitivePrecision::Apply(sources, source, std::span(source.words).first(9), vertices, highp);
}

M2_EmuCoprocGTE Camera()
{
    M2_EmuCoprocGTE gte {};
    gte.RegCtrl[0] = gte.RegCtrl[2] = gte.RegCtrl[4] = 4096;
    gte.RegCtrl[7] = 1001;
    gte.RegCtrl[26] = 320;
    gte.Instruction = 0x80000;
    return gte;
}

void Projection()
{
    auto gte = Camera();
    const auto point = Project(gte, {100, -200, 0}, {});
    assert((point == Point{511, -1023}));
    assert((Project(gte, {100, -200, 0}, {3, 4}) == Point{383, -1023}));
    gte.RegCtrl[24] = 10 << 16;
    assert(Project(gte, {100, 0, 0}, {3, 4}).x == 383 + 160);
    gte.RegCtrl[24] = 0;
    gte.RegCtrl[7] = 0;
    assert((Project(gte, {100, -200, 0}, {}) == Point{3200, -6400}));
    assert((Project(gte, {32767, -32768, 0}, {}) == Point{16383, -16384}));
    gte.RegCtrl[7] = 65536;
    assert(Project(gte, {1, 0, 0}, {}).x == 0);
    Throws([&] { Project(gte, {}, {0, 1}); });
    Throws([&] { Project(gte, {}, {1, 0}); });

    Witnesses witnesses;
    gte = Camera();
    gte.RegData[0] = XY(100, -200);
    gte.RegData[1] = 0;
    gte.RegData[14] = XY(31, -64);
    const auto original = gte;
    witnesses.Observe(gte, 1, {});
    assert(std::memcmp(&gte, &original, sizeof(gte)) == 0);
    const Key key {{100, -200, 0}, gte.RegData[14]};
    assert(witnesses.Find(key) == point);
    gte.RegCtrl[5] = 1;
    witnesses.Observe(gte, 1, {});
    assert(!witnesses.Find(key));
    gte.RegCtrl[5] = 0;
    witnesses.Observe(gte, 1, {});
    assert(!witnesses.Find(key)); // Ambiguity cannot be overwritten by a later witness.
    witnesses.Clear();
    gte.Instruction = 0;
    witnesses.Observe(gte, 1, {});
    assert(witnesses.Points().empty());
    gte.Instruction = 0x80000;
    Throws([&] { witnesses.Observe(gte, 2, {}); });

    gte.RegData[0] = XY(100, 0);
    gte.RegData[2] = XY(0, 100);
    gte.RegData[4] = XY(-100, 0);
    gte.RegData[12] = XY(31, 0);
    gte.RegData[13] = XY(0, 31);
    gte.RegData[14] = XY(-32, 0);
    witnesses.Observe(gte, 3, {});
    assert(witnesses.Points().size() == 3);
    assert((witnesses.Find({{100, 0, 0}, XY(31, 0)}) == Point{511, 0}));
    assert((witnesses.Find({{-100, 0, 0}, XY(-32, 0)}) == Point{-512, 0}));
    witnesses.Clear();
    gte.RegData[14] = 0;
    for (uint32_t i = 0; i < 65536; ++i) {
        gte.RegData[0] = i;
        witnesses.Observe(gte, 1, {});
    }
    assert(witnesses.Points().size() == 65536);
    gte.RegData[0] = 65536;
    Throws([&] { witnesses.Observe(gte, 1, {}); });
    witnesses.Clear();
    assert(witnesses.Points().empty());
    witnesses.Record(key, point);
    witnesses.Record(key, std::nullopt);
    witnesses.Record(key, point);
    assert(!witnesses.Find(key));
    Throws([&] { witnesses.Record(key, Point{0x4000, 0}); });
    Throws([&] { witnesses.Record(key, Point{0, -0x4001}); });
}

struct Fixture
{
    static constexpr uint32_t channel = 0x100, owner = 0x400, local = 0x500, packets = 0x700;
    std::vector<unsigned char> ram = std::vector<unsigned char>(0x2000);
    Witnesses witnesses;
    std::array<std::array<int16_t, 4>, 4> positions {{{100, 100, 0, 0}, {-100, 100, 0, 0},
        {100, -100, 0, 0}, {-100, -100, 0, 0}}};
    std::array<uint32_t, 9> packet {0x2F808080};
    std::array<Point, 4> precise {};

    template<class T> void Write(uint32_t address, const T &value)
    {
        assert(address + sizeof(T) <= ram.size());
        std::memcpy(ram.data() + address, &value, sizeof(T));
    }
    Fixture()
    {
        Write(channel + 0x52, int16_t(1));
        Write(channel + 0x54, int16_t(0));
        Write(channel + 0x56, int16_t(0));
        Write(channel + 0x58, uint32_t(0x200));
        Write(0x200, owner);
        Write(owner + 0x24, uint32_t(0x1012));
        Write(owner + 0x28, uint16_t(1));
        Write(owner + 0x2A, int16_t(1));
        Write(owner + 0x30, std::array<int16_t, 4>{40, 4, 8, 8});
        Write(owner + 0x38, local);
        Write(owner + 0x40, packets);
        Write(owner + 0x44, packets + 40);
        Write(local, positions);
        for (unsigned i = 0; i < 4; ++i) {
            auto gte = Camera();
            gte.RegData[0] = XY(positions[i][0], positions[i][1]);
            gte.RegData[1] = static_cast<uint16_t>(positions[i][2]);
            gte.RegData[14] = XY(positions[i][0] > 0 ? 31 : -32, positions[i][1] > 0 ? 31 : -32);
            witnesses.Observe(gte, 1, {});
            packet[1 + 2 * i] = gte.RegData[14];
            packet[2 + 2 * i] = 0xA0000100 + i;
            precise[i] = Project(gte, {positions[i][0], positions[i][1], positions[i][2]}, {});
        }
        Write(packets + 4, packet);
        Write(packets + 44, packet);
    }
    Sources Read(unsigned bank = 0) { return MGS1PrimitivePrecision::Read(ram, channel, bank, 1, witnesses); }
};

void Packets()
{
    Fixture f;
    auto sources = f.Read();
    assert(sources.size() == 1 && f.Read(1).contains(Fixture::packets + 44));
    const auto address = Fixture::packets + 4;
    auto match = MGS1RenderCaptureSource::Match {MGS1RenderCaptureSource::Status::Rewritten, address};
    std::copy(f.packet.begin(), f.packet.end(), match.words.begin());
    assert(!Apply(f.Read(1), match, {}, true));
    constexpr std::array<unsigned, 6> corners {0, 1, 2, 3, 2, 1};
    for (const unsigned count : {6u, 12u}) {
        std::vector<M2_VertexGPU_MGS1> vertices(count);
        for (unsigned i = 0; i < count; ++i) {
            auto &v = vertices[i];
            const auto xy = f.packet[1 + 2 * corners[i % 6]];
            v = {0xDEADBEEF, static_cast<int16_t>(static_cast<int16_t>(xy) * 16 + 16),
                static_cast<int16_t>(static_cast<int16_t>(xy >> 16) * 16 - 32),
                123, 456, -345, 987, 0xAABBCCDD};
        }
        const auto original = vertices;
        assert(!Apply(sources, match, vertices, false));
        assert(std::memcmp(vertices.data(), original.data(), vertices.size() * sizeof(vertices[0])) == 0);
        assert(Apply(sources, match, vertices, true));
        for (unsigned i = 0; i < count; ++i) {
            auto v = vertices[i];
            assert(v.X == f.precise[corners[i % 6]].x + 16 && v.Y == f.precise[corners[i % 6]].y - 32);
            v.X = original[i].X;
            v.Y = original[i].Y;
            assert(std::memcmp(&v, &original[i], sizeof(v)) == 0);
        }
        vertices = original;
        vertices.back().X = 32767;
        auto overflow = sources;
        overflow.at(address).precise[1].x += 32;
        const auto bounded = vertices;
        assert(!Apply(overflow, match, vertices, true));
        assert(std::memcmp(vertices.data(), bounded.data(), vertices.size() * sizeof(vertices[0])) == 0);
    }
    std::array<M2_VertexGPU_MGS1, 7> unsupported {};
    Throws([&] { Apply(sources, match, unsupported, true); });
    assert(!Apply({}, match, unsupported, true));
    assert(!Apply(sources, match, {}, true));
    ++match.words[2];
    assert(!Apply(sources, match, unsupported, true));
    --match.words[2];
    auto tagged = f.packet;
    tagged[1] ^= 0x80000000;
    assert(!MGS1PrimitivePrecision::Apply(sources, match, tagged, unsupported, true));
    tagged = f.packet;
    ++tagged[1];
    assert(!MGS1PrimitivePrecision::Apply(sources, match, tagged, unsupported, true));
    match.status = MGS1RenderCaptureSource::Status::NoHistory;
    assert(!Apply(sources, match, unsupported, true));

    for (const uint32_t type : {0x112u, 0x212u, 0x612u, 0x812u, 0x2012u, 0x1014u}) {
        f.Write(Fixture::owner + 0x24, type);
        assert(f.Read().empty());
    }
    f.Write(Fixture::owner + 0x24, uint32_t(0x12));
    assert(f.Read().size() == 1);
    f.Write(Fixture::owner + 0x50, uint32_t(0x1234));
    assert(f.Read().empty());
    f.Write(Fixture::owner + 0x50, uint32_t(0));
    f.Write(Fixture::owner + 0x28, uint16_t(2));
    assert(f.Read().empty());
    f.Write(Fixture::owner + 0x28, uint16_t(1));
    for (const int16_t batches : {int16_t(0), int16_t(-1), int16_t(32767)}) {
        f.Write(Fixture::owner + 0x48, batches);
        assert(f.Read().size() == 1); // This field belongs to FREEPACKS, not ordinary FT4 eligibility.
    }
    f.Write(Fixture::packets + 8, uint32_t(0)); // A stale or custom-rewritten XY has no producer.
    assert(f.Read().empty());
    f.Write(Fixture::packets + 4, f.packet);
    f.Write(Fixture::owner + 0x30, int16_t(52));
    Throws([&] { f.Read(); });
    f.Write(Fixture::owner + 0x30, int16_t(40));
    Throws([&] { f.Read(2); });
    f.Write(Fixture::channel + 0x56, int16_t(-1));
    Throws([&] { f.Read(); });
    f.Write(Fixture::channel + 0x56, int16_t(0));
    f.Write(Fixture::owner + 0x2A, int16_t(4097));
    Throws([&] { f.Read(); });
    f.Write(Fixture::owner + 0x2A, int16_t(1));
    f.witnesses.Clear();
    assert(f.Read().empty());
}

void Recorded(const std::filesystem::path &directory)
{
    std::ifstream captureFile(directory / "capture.json");
    if (!captureFile) throw std::runtime_error("cannot open the recorded precision capture");
    nlohmann::json capture;
    captureFile >> capture;
    assert(capture.at("kind") == "render-ownership-capture" && !capture.at("partial").get<bool>());
    assert(capture.at("capture_error") == "" && capture.at("interpolation_error") == "");
    std::map<unsigned, Sources> frames;
    std::map<unsigned, bool> corrected;
    unsigned banks = 0, unusedBatchOwners = 0, sourcesRead = 0;
    for (const auto &event : capture.at("events")) {
        if (event.at("kind") != "pose") continue;
        std::ifstream ramFile(directory / event.at("file").get<std::string>(), std::ios::binary);
        if (!ramFile) throw std::runtime_error("cannot open recorded precision guest RAM");
        const std::vector<unsigned char> bytes((std::istreambuf_iterator<char>(ramFile)), {});
        if (ramFile.bad()) throw std::runtime_error("cannot read recorded precision guest RAM");
        const MGS1FramePose::Memory ram(bytes);
        const auto pipeline = MGS1FreecamCamera::FindPipeline(bytes);
        const auto group = MGS1FramePose::FindGroupMask(bytes);
        assert(pipeline && group);
        const auto bank = event.at("registers").at(pipeline->counter == 16 ? 20 : 19).get<unsigned>();
        assert(bank < 2);
        banks |= 1u << bank;
        Witnesses witnesses;
        for (const auto &row : event.at("precision_witnesses")) {
            const Key key {row.at("local").get<std::array<int16_t, 3>>(), row.at("xy").get<uint32_t>()};
            std::optional<Point> point;
            if (!row.at("precise").is_null()) {
                const auto xy = row.at("precise").get<std::array<int, 2>>();
                point = Point{xy[0], xy[1]};
            }
            witnesses.Record(key, point);
        }
        const auto channel = capture.at("channel").get<uint32_t>();
        for (const auto owner : MGS1FramePose::PrimitiveOwners(ram, channel)) {
            const auto type = ram.Read<uint32_t>(owner + 0x24);
            if ((type == 0x12 || type == 0x1012) && !ram.Read<int16_t>(owner + 0x48)) ++unusedBatchOwners;
        }
        auto sources = MGS1PrimitivePrecision::Read(bytes, channel, bank, ram.Read<uint32_t>(*group), witnesses);
        assert(!sources.empty());
        sourcesRead += static_cast<unsigned>(sources.size());
        const auto pose = event.at("pose").get<unsigned>() + 1;
        assert(frames.emplace(pose, std::move(sources)).second);
        corrected.emplace(pose, event.at("precise_ft4").get<unsigned>() != 0);
    }
    assert(frames.size() == capture.at("poses").get<unsigned>() && !frames.empty());
    assert(banks == 3 && unusedBatchOwners != 0);
    constexpr std::array<unsigned, 6> corners {0, 1, 2, 3, 2, 1};
    std::set<unsigned> emittedPoses;
    unsigned quads = 0, fractionalVertices = 0;
    int maximumDelta = 0;
    for (const auto &event : capture.at("events")) {
        if (event.at("kind") != "polygon") continue;
        const auto pose = event.at("pose").get<unsigned>();
        const auto frame = frames.find(pose);
        if (frame == frames.end()) continue;
        const auto address = event.at("source_address").get<uint32_t>();
        const auto source = frame->second.find(address);
        if (source == frame->second.end()) continue;
        const auto status = event.at("source_status").get<unsigned>();
        assert(status <= static_cast<unsigned>(MGS1RenderCaptureSource::Status::Rewritten));
        MGS1RenderCaptureSource::Match match {static_cast<MGS1RenderCaptureSource::Status>(status), address};
        const auto words = event.at("source_fifo").get<std::array<uint32_t, 9>>();
        std::copy(words.begin(), words.end(), match.words.begin());
        const auto packet = event.at("fifo").get<std::array<uint32_t, 9>>();
        std::vector<M2_VertexGPU_MGS1> vertices;
        for (const auto &position : event.at("positions")) {
            M2_VertexGPU_MGS1 vertex {};
            vertex.X = position.at(0).get<int16_t>();
            vertex.Y = position.at(1).get<int16_t>();
            vertex.Perspective = position.at(2).get<int16_t>();
            vertices.push_back(vertex);
        }
        const auto original = vertices;
        if (!corrected.at(pose)) {
            if (!MGS1PrimitivePrecision::Apply(frame->second, match, packet, vertices, true)) {
                assert(std::memcmp(vertices.data(), original.data(), vertices.size() * sizeof(vertices[0])) == 0);
                continue;
            }
        }
        assert(vertices.size() == 6 || vertices.size() == 12);
        for (size_t i = 0; i < vertices.size(); ++i) {
            const auto corner = corners[i % 6];
            const auto precise = source->second.precise[corner];
            assert((vertices[i].X - precise.x) % 16 == 0 && (vertices[i].Y - precise.y) % 16 == 0);
            auto vertex = vertices[i];
            if (!corrected.at(pose)) {
                const auto xy = source->second.packet[1 + corner * 2];
                assert(vertex.X - precise.x == original[i].X - static_cast<int16_t>(xy) * 16);
                assert(vertex.Y - precise.y == original[i].Y - static_cast<int16_t>(xy >> 16) * 16);
                maximumDelta = std::max({maximumDelta, std::abs(vertex.X - original[i].X), std::abs(vertex.Y - original[i].Y)});
            }
            if (vertex.X % 16 || vertex.Y % 16) ++fractionalVertices;
            vertex.X = original[i].X;
            vertex.Y = original[i].Y;
            assert(std::memcmp(&vertex, &original[i], sizeof(vertex)) == 0);
        }
        emittedPoses.insert(pose);
        ++quads;
    }
    assert(emittedPoses.size() + 1 >= frames.size() && quads != 0 && fractionalVertices != 0);
    std::cout << "Recorded FT4 precision: " << frames.size() << " poses, both banks, " << sourcesRead
        << " admitted sources, " << quads << " emitted quads, " << fractionalVertices
        << " fractional vertices, maximum correction " << maximumDelta << "/16 pixels\n";
}

#ifdef _WIN64
void Native(const char *path)
{
    const auto resource = LoadLibraryExA(path, nullptr, LOAD_LIBRARY_AS_IMAGE_RESOURCE);
    if (!resource) throw std::runtime_error("cannot map the native projection test image");
    const auto *image = reinterpret_cast<const unsigned char *>(reinterpret_cast<uintptr_t>(resource) & ~uintptr_t(3));
    const auto *dos = reinterpret_cast<const IMAGE_DOS_HEADER *>(image);
    const auto *nt = reinterpret_cast<const IMAGE_NT_HEADERS64 *>(image + dos->e_lfanew);
    const auto size = nt->OptionalHeader.SizeOfImage;
    auto *copy = static_cast<unsigned char *>(VirtualAlloc(nullptr, size, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    if (!copy) { FreeLibrary(resource); throw std::runtime_error("cannot allocate the private native projection test image"); }
    struct Release
    {
        HMODULE resource;
        void *copy;
        ~Release() { VirtualFree(copy, 0, MEM_RELEASE); FreeLibrary(resource); }
    } release {resource, copy};
    std::memcpy(copy, image, size);
    constexpr std::array<unsigned char, 16> signature {0x48, 0x83, 0xEC, 0x48, 0xF7, 0x81,
        0, 1, 0, 0, 0, 0, 8, 0, 0x75, 0x24};
    constexpr std::array<unsigned char, 24> preciseSignature {0x48, 0x89, 0x5C, 0x24, 0x08,
        0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x4C, 0x89, 0x74, 0x24, 0x20,
        0x48, 0x8B, 0x69, 0x20};
    const auto find = [&](const auto &pattern) {
        auto *at = std::search(copy, copy + size, pattern.begin(), pattern.end());
        if (at == copy + size || std::search(at + 1, copy + size, pattern.begin(), pattern.end()) != copy + size)
            throw std::runtime_error("native projection test function is missing or ambiguous");
        return at;
    };
    const auto native = reinterpret_cast<void (*)(M2_EmuCoprocGTE *, int)>(find(signature));
    const auto precise = reinterpret_cast<int64_t (*)(M2_EmuR3000 *, int *, uint32_t *, int *)>(find(preciseSignature));
    std::mt19937 random(1729);
    unsigned comparisons = 0;
    for (unsigned sample = 0; sample < 10000; ++sample) {
        auto gte = Camera();
        for (unsigned i = 0; i < 9; ++i) {
            const auto rotation = static_cast<uint16_t>(random());
            const auto shift = (i % 2) * 16;
            gte.RegCtrl[i / 2] = (gte.RegCtrl[i / 2] & ~(0xFFFFu << shift)) | (uint32_t(rotation) << shift);
        }
        for (unsigned i = 0; i < 3; ++i) gte.RegCtrl[5 + i] = random();
        gte.RegCtrl[26] = static_cast<uint16_t>(random());
        gte.RegCtrl[24] = random();
        gte.RegCtrl[25] = random();
        for (unsigned i = 0; i < 6; ++i) gte.RegData[i] = random();
        const auto input = gte;
        native(&gte, 3);
        assert(std::memcmp(input.RegData, gte.RegData, 6 * sizeof(uint32_t)) == 0);
        Witnesses witnesses;
        const auto original = gte;
        witnesses.Observe(gte, 3, {});
        assert(std::memcmp(&gte, &original, sizeof(gte)) == 0);
        M2_EmuR3000 cpu {};
        cpu.CoprocGTE = &gte;
        for (unsigned i = 0; i < 3; ++i) {
            const std::array<int16_t, 3> local {static_cast<int16_t>(input.RegData[2 * i]),
                static_cast<int16_t>(input.RegData[2 * i] >> 16), static_cast<int16_t>(input.RegData[2 * i + 1])};
            std::array<int, 3> local16 {int(local[0]) * 16, int(local[1]) * 16, int(local[2]) * 16};
            uint32_t xy = 0;
            int depth = 0;
            precise(&cpu, local16.data(), &xy, &depth);
            const Point expected {static_cast<int16_t>(xy), static_cast<int16_t>((xy ^ 0x80000000) >> 16)};
            const auto actual = Project(gte, local, {});
            if (actual != expected) throw std::runtime_error("precision does not exactly reproduce native PGXP projection");
            assert(witnesses.Find({local, gte.RegData[12 + i]}) == actual);
            ++comparisons;
        }
    }
    for (int x = -2000; x <= 2000; x += 13) {
        auto gte = Camera();
        gte.RegCtrl[0] = 3072;
        M2_EmuR3000 cpu {};
        cpu.CoprocGTE = &gte;
        std::array<int, 3> local16 {x * 16, 100 * 16, 0};
        uint32_t xy = 0;
        precise(&cpu, local16.data(), &xy, nullptr);
        gte.RegCtrl[0] = 4096;
        assert((Project(gte, {static_cast<int16_t>(x), 100, 0}, {3, 4})
            == Point{static_cast<int16_t>(xy), static_cast<int16_t>((xy ^ 0x80000000) >> 16)}));
        ++comparisons;
    }
    std::cout << comparisons << " exact native PGXP projection comparisons passed\n";
}
#endif

int main(int argc, char **argv)
{
    try {
        Projection();
        Packets();
        for (int i = 1; i < argc; ++i) {
            if (std::string_view(argv[i]) == "--capture") {
                if (++i == argc) throw std::runtime_error("--capture requires a capture directory");
                Recorded(argv[i]);
                continue;
            }
#ifdef _WIN64
            Native(argv[i]);
#endif
        }
        std::cout << "World FT4 precision tests passed\n";
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
