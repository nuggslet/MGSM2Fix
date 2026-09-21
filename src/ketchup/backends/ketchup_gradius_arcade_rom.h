#pragma once

#include "ketchup_arcade_regions.h"

namespace Ketchup::GradiusArcade
{
    struct Source
    {
        uintptr_t rva;
        size_t bytes;
        std::string_view sha256;
    };
    inline constexpr std::array Sources { Source { 0x7B4ED0, 262144,
                                              "1ed8aa2e7d4fba25d52c2c1d7ae31b8160ca33a696e156d89bfbff5e5ee47373" },
        Source { 0x8750D0, 262144, "44362e8ceab154b2a971e8dd3c7d0dc20baa323b3ca837c733380e52498f403e" },
        Source { 0x7F4ED0, 262144, "5929fbfdaf55f7835aec5a1eabeeb3cb06e721126ee25435341c89e397505f78" },
        Source { 0x834ED0, 262144, "3f7ea0f33abe0e198499dab559f538261ccf802a1a5f270814a1ee5cfb3b1bc9" },
        Source { 0x8B50D0, 65536, "3d0fe62b1c3b0387fcd6ecc212e54f2b45194a2d75cc6a28add10266dcd43790" },
        Source { 0x766B70, 8192, "13332966d1abb2d14beacc22326b9ccb715f48e56820b49c32087e0c7c0cc2c9" },
        Source { 0xA87AB0, 8192, "a77271078463fbaf39615b24e217f1601ffce1fc6b32297c5625f4da7c07626d" },
        Source { 0x762B70, 16384, "f9304a894187ecab2e25f0989d4257cbbcc62b5b47d4e097db281a436314e72e" },
        Source { 0x7B0ED0, 16384, "c50d45d00a084c7a24dce90eb1f3dc155614183c3860532edea3c92587cde344" },
        Source { 0xD49DA0, 262144, "df83c448411e45df67f69975fb767d1d6035ae1ad014038aa7642e199b0db7ae" },
        Source { 0xDD1DA0, 262144, "37a08f4b374d80ed4bea81304d6d01ebe02096b814a91d9bb5cb5f3e50b0f0ab" },
        Source { 0xA89DA0, 262144, "ab8f431966c47f02bdbcf18d6ff1d8ae25514fb366bb5488019d8e022b726842" },
        Source { 0xD89DA0, 262144, "5499776292323830d0f516b49cb339fba29b98225c7a00057d006ebc2e7806fb" },
        Source { 0xAC9DA0, 262144, "a1ddda8ef8b08ec68fbd9bb652b953139b12d3da58826ba771982e43b3002b4b" },
        Source { 0xB29DA0, 2097152, "8ce0bf0831825255d76a4739fa48d822912c0f76b6815f1e30342aa2a15f6c90" },
        Source { 0xDC9DA0, 32768, "0a8b3c676d479a455e5ec0a342bc7efddedbde09b83a4733ecc707778021fe6f" },
        Source { 0xB09DA0, 131072, "00bd9b4362cfdf02a9c7ca7c1b76aa8a1e538ccb59f366354706c7b9357c47c7" },
        Source { 0xE1D730, 262144, "fdcb729954d08499b3cf6c962ef02705766127d534c91bca026b11341ee5000c" },
        Source { 0x152D730, 262144, "094f2e9ff209ad5a2e553de6185c06a827058f9a126bafee7196e9c253e58892" },
        Source { 0x12ED730, 262144, "35921156114b24c8a6b5ed36a913bd2364c2951484b34faead1ef8a8353b3769" },
        Source { 0x156D730, 262144, "ced56b30fe7633ade3804fc7a3e646a2efd867c3b10f43930adafef55c790371" },
        Source { 0x11ED730, 1048576, "d98221a15108c671cef2f58fec681533ed1a1bc39f4c812cca6db88e7b0d79d5" },
        Source { 0x10ED730, 1048576, "afbc5ccb746e58d7358012fa7d40351f57ca71a5f9d2d5ed90689f448de08657" },
        Source { 0xE5D730, 2097152, "c0cec49838b963f12c0f523f8423e62d5de9bde720d7fc716c6be031045d956c" },
        Source { 0x132D730, 2097152, "cb4392427ea50352b610e97b80942880720e50c08ee82e86a60da65a4e9b57e3" },
        Source { 0x15AD730, 65536, "cd4affd7447b631d22fada28a7a0fd8a235f322cfa3f2687db08d597398b9e28" },
        Source { 0x105D730, 65536, "e474db62ff7a4e326696a0c049cc59eac581d554f5dd2ac28f8ad8df48860cf6" },
        Source { 0x106D730, 524288, "b4342d7a944621fc46c6c83f4c67b2d59259fed0075eefd8b72d4b817dcb1dd8" },
        Source { 0x1EC8A60, 131072, "e37caf79130f38e7ee7b0a28b096b862b7a51cc0233e7d6cc219e6b95f169c2f" },
        Source { 0x1F10A60, 131072, "cf579e7bfd67eae663f1812bf5d7ac29e862e38fbaa5330a09299fcfdf3b6a4c" },
        Source { 0x1E68A60, 131072, "f1c08f065c59b59265cfa32bf89d65f7cae62aae8538bd51653ca450dabcf09e" },
        Source { 0x1FC0A60, 131072, "77c30f44b3de00dfffd464350318abe1a28499bb5ae559aad046df771d295b90" },
        Source { 0x1F80A60, 262144, "e3b4af7459c10585146063d0f6679f75140aa1a574b936e9ba8e4b08ae9f63bb" },
        Source { 0x1E88A60, 262144, "afb50f22eee5bb23414651285ecfdddf341cd24b7e727e6870466dbd4c3d34b7" },
        Source { 0x1F30A60, 262144, "b9f6f9fff05282e0f1ea936aa10a9cd873dfe112dc276e26867cf0b8a46c52d5" },
        Source { 0x1F70A60, 32768, "952457ff452a38d7a6367f0f1351ed45dd8c91722f418e723a46c505b073a134" },
        Source { 0x1F08A60, 32768, "8bc61a5227478cb18fc9c8378201ce6f51ef642024d1614b3d3a972c277606e3" },
        Source { 0x1E60A60, 32768, "abd4cb3b6928c5c5eb6c654ccf7407774ace81428b46f2df865d2c522a1430cb" },
        Source { 0x1F78A60, 32768, "8cf228173b6b35049150890bc1add3da6fb69a1cb1028cca5a6662a0e72a48aa" },
        Source { 0x1EE8A60, 131072, "1debe9fc6ca128ef2012bb6d3189d037ec68669422391232a6b8a9338796f829" },
        Source { 0x1FE0B10, 131072, "1e8f1fe77f21208cd363dec8b860192fa72e77899bd1ef63b55b1f8cab12ca8f" },
        Source { 0x2320B50, 1048576, "ad42a6ff70e1d351bebed9508c9c854b8030b946088ef8f414f71cd6bea47da4" },
        Source { 0x2000B50, 131072, "b6eda4941d43d6611a4d8220013fefec482c0df416435f5381397e2bc970fbb2" },
        Source { 0x2020B50, 3145728, "b8ae5fffa0cec31a550b8a7328be7f090c26a764d5c8f1dd540211719339a936" },
        Source { 0x2420B50, 8388608, "5858836087903ab61d38d932b9d392b0c39f1d1389635c83af234adad8351e65" },
        Source { 0x2C20B50, 6291456, "6c26b884e8b20172a0d42d36f613ec9a94f60452ce389ea416b489d62da1627b" },
        Source { 0x34D0160, 3145728, "b8ae5fffa0cec31a550b8a7328be7f090c26a764d5c8f1dd540211719339a936" },
        Source { 0x3DD0160, 8388608, "5858836087903ab61d38d932b9d392b0c39f1d1389635c83af234adad8351e65" },
        Source { 0x37D0160, 6291456, "6c26b884e8b20172a0d42d36f613ec9a94f60452ce389ea416b489d62da1627b" },
        Source { 0x768B70, 294912, "1de93f1e9f0122609d87b8a3d3563f4e29f0111ae503a8b0b35d685627ca8377" } };
    struct Mapping
    {
        size_t source;
        std::string_view name;
        Arcade::Cpu cpu = Arcade::Cpu::Count;
    };
    template<size_t N>
    constexpr auto Regions(const std::array<Mapping, N> & mapping)
    {
        std::array<Arcade::Region, N> regions {};
        for (size_t i = 0; i < N; ++i) {
            const auto & source = Sources[mapping[i].source];
            regions[i] = { mapping[i].name, source.sha256, source.bytes, mapping[i].cpu };
        }
        return regions;
    }
    inline constexpr auto M68k = Arcade::Cpu::M68k, M68020 = Arcade::Cpu::M68020;
    inline constexpr std::array G1JP { Mapping { 0, "main.bin", M68k }, Mapping { 4, "boot.bin", M68k },
        Mapping { 5, "sound.bin" } };
    inline constexpr std::array G1BB { Mapping { 49, "bubble.bin", M68k }, Mapping { 6, "sound.bin" } };
    inline constexpr std::array G1US { Mapping { 1, "main.bin", M68k }, Mapping { 7, "sound.bin" } };
    inline constexpr std::array G1US2 { Mapping { 2, "main.bin", M68k }, Mapping { 8, "sound.bin" } };
    inline constexpr std::array G1EU { Mapping { 3, "main.bin", M68k }, Mapping { 7, "sound.bin" } };
    template<size_t main>
    constexpr auto Gradius2()
    {
        return std::array { Mapping { main, "main.bin", M68k }, Mapping { 13, "sub.bin", M68k },
            Mapping { 14, "data.bin", M68k }, Mapping { 15, "sound.bin" }, Mapping { 16, "pcm.bin" } };
    }
    template<size_t main, bool ams = false>
    constexpr auto Gradius3()
    {
        return std::array { Mapping { main, "main.bin", M68k }, Mapping { ams ? 22u : 21u, "sub.bin", M68k },
            Mapping { ams ? 24u : 23u, "data.bin", M68k }, Mapping { ams ? 26u : 25u, "sound.bin" },
            Mapping { 27, "pcm.bin" } };
    }
    template<size_t main, size_t data, size_t sound>
    constexpr auto Salamander()
    {
        return std::array { Mapping { main, "main.bin", M68k }, Mapping { data, "data.bin", M68k },
            Mapping { sound, "sound.bin" }, Mapping { 39, "pcm.bin" } };
    }
    inline constexpr auto G2JP = Gradius2<9>(), G2Old = Gradius2<10>(), G2Older = Gradius2<11>(), G2VV = Gradius2<12>();
    inline constexpr auto G3Old = Gradius3<17>(), G3New = Gradius3<18>(), G3Asia = Gradius3<19>(),
                          G3AMS = Gradius3<20, true>();
    inline constexpr auto Sala = Salamander<28, 32, 35>(), LFJ = Salamander<29, 33, 36>(),
                          LFU = Salamander<30, 32, 37>(), SalaForce = Salamander<31, 34, 38>();
    inline constexpr std::array Sala2 { Mapping { 40, "main.bin", M68020 }, Mapping { 41, "data.bin", M68020 },
        Mapping { 42, "sound.bin", M68k }, Mapping { 43, "pcm.bin" }, Mapping { 44, "sprites.bin" },
        Mapping { 45, "tiles.bin" } };
    inline constexpr std::array Sala2Cnv { Mapping { 46, "pcm.bin" }, Mapping { 47, "sprites.bin" },
        Mapping { 48, "tiles.bin" } };
    inline constexpr auto R1JP = Regions(G1JP);
    inline constexpr auto R1BB = Regions(G1BB), R1US = Regions(G1US), R1US2 = Regions(G1US2), R1EU = Regions(G1EU);
    inline constexpr auto R2JP = Regions(G2JP), R2Old = Regions(G2Old), R2Older = Regions(G2Older),
                          R2VV = Regions(G2VV);
    inline constexpr auto R3Old = Regions(G3Old), R3New = Regions(G3New), R3Asia = Regions(G3Asia),
                          R3AMS = Regions(G3AMS);
    inline constexpr auto RSala = Regions(Sala), RLFJ = Regions(LFJ), RLFU = Regions(LFU),
                          RSalaForce = Regions(SalaForce);
    inline constexpr auto RSala2 = Regions(Sala2);
    inline constexpr auto RSala2Cnv = Regions(Sala2Cnv);
    struct Profile
    {
        Arcade::Title title;
        int extraInfo;
        size_t family;
        std::span<const Mapping> mapping;
    };
    inline constexpr std::array<std::string_view, 6> Arches { "gradius", "gradius2", "gradius3", "salamander",
        "salamander2", "salamander2cnv" };
    inline constexpr std::array Profiles { Profile {
                                               { "Gradius\\ARCADE", "gradius-arcade-jp", Arches[0], R1JP }, 0, 0, G1JP },
        Profile { { "Gradius\\ARCADEBB", "gradius-arcade-bubble", Arches[0], R1BB }, 1, 0, G1BB },
        Profile { { "Gradius\\ARCADEUS", "gradius-arcade-us", Arches[0], R1US }, 2, 0, G1US },
        Profile { { "Gradius\\ARCADEUS2", "gradius-arcade-us2", Arches[0], R1US2 }, 3, 0, G1US2 },
        Profile { { "Gradius\\ARCADEEU", "gradius-arcade-eu", Arches[0], R1EU }, 4, 0, G1EU },
        Profile { { "Gradius2\\ARCADE", "gradius-ii-arcade-jp", Arches[1], R2JP }, 0, 1, G2JP },
        Profile { { "Gradius2\\ARCADEOLD", "gradius-ii-arcade-old", Arches[1], R2Old }, 1, 1, G2Old },
        Profile { { "Gradius2\\ARCADEOLDER", "gradius-ii-arcade-older", Arches[1], R2Older }, 2, 1, G2Older },
        Profile { { "Gradius2\\ARCADEVV", "gradius-ii-arcade-vulcan", Arches[1], R2VV }, 3, 1, G2VV },
        Profile { { "Gradius3\\ARCADEOLD", "gradius-iii-arcade-old", Arches[2], R3Old }, 0, 2, G3Old },
        Profile { { "Gradius3\\ARCADENEW", "gradius-iii-arcade-new", Arches[2], R3New }, 1, 2, G3New },
        Profile { { "Gradius3\\ARCADEASIA", "gradius-iii-arcade-asia", Arches[2], R3Asia }, 2, 2, G3Asia },
        Profile { { "Gradius3\\ARCADEAMS", "gradius-iii-arcade-ams", Arches[2], R3AMS }, 3, 2, G3AMS },
        Profile { { "Salamander\\ARCADE", "salamander-arcade-jp", Arches[3], RSala }, 0, 3, Sala },
        Profile { { "LifeForce\\ARCADELFJ", "lifeforce-arcade-jp", Arches[3], RLFJ }, 1, 3, LFJ },
        Profile { { "Salamander\\ARCADELFU", "lifeforce-arcade-us", Arches[3], RLFU }, 2, 3, LFU },
        Profile { { "SalaForce\\SALAFORCE", "salaforce-arcade", Arches[3], RSalaForce }, 3, 3, SalaForce },
        Profile { { "Salamander2\\ARCADE", "salamander-ii-arcade", Arches[4], RSala2 }, 0, 4, Sala2 },
        Profile { { "Salamander2\\ARCADECNV", "salamander-ii-arcade-converted", Arches[5], RSala2Cnv }, 0, 5, Sala2Cnv } };
    inline size_t Route(size_t family, int extraInfo)
    {
        for (size_t i = 0; i < Profiles.size(); ++i) {
            if (Profiles[i].family == family && Profiles[i].extraInfo == extraInfo) {
                return i;
            }
        }
        throw std::invalid_argument("Unsupported Gradius arcade route");
    }
    inline bool SoundChanged(const Profile & profile, const Arcade::Regions & source, const Arcade::Regions & output)
    {
        return profile.family < 4 && source.at("sound.bin") != output.at("sound.bin");
    }
    inline bool ColdBoot(const Profile & profile, const Arcade::Prepared & prepared)
    {
        return profile.family < 2 && prepared.generic[static_cast<size_t>(M68k)];
    }
    inline void CheckOutput(const Profile & profile, const Arcade::Regions & source, const Arcade::Regions & output)
    {
        if (profile.family != 1 || profile.extraInfo == 3) {
            return;
        }
        const auto &original = source.at("main.bin"), &main = output.at("main.bin");
        const std::array<size_t, 4> offsets { 0x18F2, 0x193C, 0x1B80, profile.extraInfo ? 0xFC46u : 0xFC36u };
        for (const auto offset : offsets) {
            for (size_t byte = 0; byte < 2; ++byte) {
                if (original.at(offset + byte) != main.at(offset + byte)) {
                    throw std::invalid_argument("Gradius II patch conflicts with a required native startup fixup");
                }
            }
        }
    }
    struct Mirror
    {
        std::string_view name;
        uintptr_t rva;
        bool swapped = true;
    };
    inline constexpr std::array CopyG1 { Mirror { "main.bin", 0x5A40510 }, Mirror { "boot.bin", 0x5A80510 } };
    inline constexpr std::array CopyG2 { Mirror { "main.bin", 0x5A90530 }, Mirror { "sub.bin", 0x5AD0530 },
        Mirror { "data.bin", 0x6376220 } };
    inline constexpr std::array CopyG3 { Mirror { "main.bin", 0x5B20540 }, Mirror { "sub.bin", 0x5D60540 },
        Mirror { "data.bin", 0x5B60540 }, Mirror { "sound.bin", 0x5B10540, false } };
    inline constexpr std::array CopySala { Mirror { "main.bin", 0x63161A0 }, Mirror { "data.bin", 0x63361E0 } };
    inline constexpr std::array CopySala2 { Mirror { "main.bin", 0x6080570 }, Mirror { "data.bin", 0x60C0570 },
        Mirror { "sound.bin", 0x60A0570 } };
    inline constexpr std::array<std::span<const Mirror>, 5> Copies { CopyG1, CopyG2, CopyG3, CopySala, CopySala2 };
    template<class Read>
    void CheckCopies(const Profile & profile, const Arcade::Regions & regions, Read read)
    {
        if (profile.family == 0 && profile.extraInfo == 1) {
            return;
        }
        auto copies = Copies.at(profile.family);
        if (profile.family == 0 && profile.extraInfo >= 2) {
            copies = copies.first(1);
        }
        for (const auto & mirror : copies) {
            const auto & bytes = regions.at(std::string(mirror.name));
            const auto native = read(mirror.rva, bytes.size());
            if (native.size() != bytes.size() || (mirror.swapped && bytes.size() % 2)) {
                throw std::invalid_argument("Invalid Gradius arcade native copy extent");
            }
            for (size_t i = 0; i < bytes.size(); ++i) {
                if (native[i] != bytes[mirror.swapped ? i ^ 1 : i]) {
                    throw std::invalid_argument("Gradius arcade native copy does not match the selected ROM view");
                }
            }
        }
    }
} // namespace Ketchup::GradiusArcade
