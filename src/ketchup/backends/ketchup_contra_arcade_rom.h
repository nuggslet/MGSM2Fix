#pragma once

#include "ketchup_arcade_regions.h"
#include <cstring>

namespace Ketchup::ContraArcade
{
    struct Source
    {
        uintptr_t rva;
        size_t bytes;
        std::string_view sha256;
    };
    inline constexpr std::array Sources { Source { 0x2C00D0, 98304,
                                              "49c8c97167622ba2bf8db3dd7632f9e2a5ab293dc3a41d9eb040d756646ed9b4" },
        Source { 0x2E00D0, 32768, "b83647485a8cd2a6dfcb6cb8c51a05c1d722dc2cf081bd033bd1b73a6456fee2" },
        Source { 0x27FD60, 98304, "5a487c6d0b678faca8a0c43cf95283ce8a3d5744fc95445be170e80da4ee2b34" },
        Source { 0x2D80D0, 32768, "63c803d7f412690cb43348b7ebbf7272fa52a045e0cb69aae5907553068baac5" },
        Source { 0x29FED0, 98304, "a0ff29a0da49987e6f6f64920c0cd2e4a9745f64859f5ba05d14950f13aa718f" },
        Source { 0x2B7ED0, 32768, "6b035f1ddf98107933bd68588341be417005e7678b316e263fc4d641f38338b9" },
        Source { 0x297DD0, 32768, "15a7bfe616b5298e31e7e699bc1d0236cf4399c8615337b95145bc8875cbcbe9" },
        Source { 0x2E81D0, 524288, "7ec785a33cb9eda180a957bc6704362e22c2e2509bfcee24a76bccb9857030c1" },
        Source { 0x3E81D0, 524288, "084cfbd2f835efa2832c484c5fb65a06adf2666adb0b716ed21514aa84057fff" },
        Source { 0x3681D0, 524288, "c3cd967fec94e3f59e1ead911e0b1cbfaf136913369479f9948d2125d6ddfe05" },
        Source { 0x2BFFD0, 256, "bfe6211568d0517369d52593b74aafc27e35cb0597926b2f7ab1f2f8e7b8a673" },
        Source { 0x2E80D0, 256, "3734a04da6491b2c13ecbe353709c0efdad463a1a7d349e033aa5e6bb63d39b5" },
        Source { 0x29FDD0, 256, "1c233772e9e33dd16098f78333504939673369161d08d5aa073bd496d3a4624e" },
        Source { 0x2BFED0, 256, "3734a04da6491b2c13ecbe353709c0efdad463a1a7d349e033aa5e6bb63d39b5" },
        Source { 0x490360, 131072, "63589b6632ed01ce0213ff72ec9b9aa93279b56899a393272b7019360076a192" },
        Source { 0x468360, 131072, "a896ec42d54b51ceedd352bb9034312f557c2e2f9bfe8fb2e7fba284a6fe3aa1" },
        Source { 0x488360, 32768, "7191bd43cd143168f5b90125e38508c62272a1159b01c2103333a7de81b45457" },
        Source { 0x4B0360, 524288, "cf59709f3562197799e99f4fd6215a56c7965f8b218ebc00b603616753c3e434" },
        Source { 0x530360, 1048576, "d97053ba03c1e6cb9187dfb53aada866c7a3b80bac5b4cb7e9ff0105b2910bff" },
        Source { 0x630360, 1048576, "34e7187392a2baa41e0c783a47bb0beb460f61fc540227f3262a14e3f666d632" } };
    inline constexpr std::array NativeEntries {
        Source { 0xD26B0, 21, "1ad7adf4af7d252279337aaaf94ee7f7545d71bccf74fef20c2c128cc81f977b" },
        Source { 0xD4CD0, 21, "915ba5c5e30913dd9233b76d254d1f90d4b393c36111793a068baefb7ee1440c" },
        Source { 0xD1F10, 212, "e30bcaa095518ca5f13f2aa6bfe6c4a8c4d42e53668b4da604ea4bac1ee17437" },
        Source { 0xD4620, 205, "4bcf7c5360ab865e0cbf28b558e945724f17caacccc76454de6e65eabf716854" },
        Source { 0xD1FF0, 123, "0f640102b1c10d91fab0364344cbf88495667f11e9aec938114995d4b2cbecac" },
        Source { 0xD46F0, 123, "12cde78806a75e17039a450dfa548c2b8b50541dcf762fa35f908cf71bc7a0fe" },
        Source { 0xD2DD0, 1272, "e8311b7ca51572ba2675b8d16a17d28fba2a5a51e1965ed7e30ad97c4906fb13" },
        Source { 0xD54A0, 1154, "95cfa9e6017f460751f0c89bf67a058ef54bad6c429003542a4d477874c4d15d" },
        Source { 0xD32D0, 344, "980a3648675609e0b3bcea97330d5fa432fd64cc5589620d613189a51ed78c00" },
        Source { 0xD5930, 379, "571794fb6f9a705a544b24b1bac1878369613ca2602b56c58e77cc87c31f27ab" },
        Source { 0xEF3E0, 14007, "fa2d3ddda80c7db705c1bd57e0a204bd4345bd85688491309f3e1d129a96f93d" },
        Source { 0xFB9C0, 3110, "8509848d01c1b37d2107df3f9aa027f8666501e60d65937d939db3752500fb67" },
        Source { 0x107D00, 3604, "2b79754f310961e9b3c5b4a94d0c72ec4ae5d9c513d587ba2174e4db22d963ac" },
        Source { 0xDD300, 85, "738d7644be3415c44eaf92a085190caa1f74b88ef6dd7fb37ceab2c7dfab69ec" },
        Source { 0xD2D50, 55, "39ee8d6e73d2f3e1fae63dea1c8233440a95ee8284af5e5d8519791a45e26a39" },
        Source { 0xD5180, 87, "daa388b7de8c4a5ed257b3eddbeb0a32c7c7c9bfaf6a7ff87e6e58c519d60ce4" },
        Source { 0xD34B0, 90, "db633af40eefa777201e21bbed1d734dbeb4b132d6830534102f4aa29325271d" },
        Source { 0xD38B0, 348, "e95481651ee82e87551774f1290f22f43082a3c0a18b65120027305183647621" },
        Source { 0xD3A10, 334, "b8f38d06d82829f48d9573ff7cbb5775149cf6443e06c1ce06e88a0e29a1e513" },
        Source { 0xD3B60, 436, "55ce9fb90712e75761816689fd3de1a5adbade88a87ce22cf0286fedbbe7858e" },
        Source { 0xD3D20, 313, "5f0761b3ba3fcd2804e378aadc2fccba408fdc8fa2074e6cab39dc27445b7c2a" },
        Source { 0xD3E60, 416, "5a4f8a5e73231625fabd298ccd1ed69df1351a590bdddb67b0105f2720fdcdee" },
        Source { 0xD4000, 451, "ae1d3f061867b63279ee036663af9364acd13b2921e4aafc9438a60bb1735c3f" },
        Source { 0xD41D0, 478, "9f978177ad40f5f59861c0b4c525105ab4f16ede861e69d28a2da740d1f2e805" },
        Source { 0xDBB30, 135, "8ca5e2cf01ef87a216dfc8a6e97bccd43fe486809523769b41ee2a86a5ee469f" },
        Source { 0xDB8F0, 92, "191eaf19ae951b7fc0f6d35469c602f593ec96af4d67c7fc7ef3725ee5a03051" },
        Source { 0xD8920, 72, "3d8c528b54f9cd3d3740bd8e3e3bedd2a4bb85ab70fbef1ef8df678df97503b5" },
        Source { 0xD8BC0, 1655, "784d92368f86d0c2c5816c4a6938c7ecb3fbfd922cbed56f3047fc5495eaefd5" },
        Source { 0xD82C0, 1617, "64ed28854f95d903024471e24fbb97990ca6a865ef5d66dc2990ceb46f786b2b" },
        Source { 0xF4A00, 135, "6ee5afbbd5a9fa609a1fc8f5fce008b897fee114d3b9fd43c377df322ffa2a20" },
        Source { 0xF4830, 297, "c2985659747e779c6e45d085de4af49d148fe0b23b47a162d90f68e53dbf504c" },
        Source { 0x104D0, 345, "46d8ba8090ecc116dca62a40a66eed494bd4b6f052a2517ac767d298999d54ad" },
        Source { 0x1F950, 524, "0498656c0ebd4edef1fd9d702e1e7deb6ff96b8d0ed0ef1132a4ab14eb15dc50" },
        Source { 0x1FBE0, 789, "c47da0c1f4aeab0260ba5e9d524e1a6d5ce174037d37c7b1df2e2b7b27269a9d" },
        Source { 0x73740, 263, "188ddd0017dc4f826831dac3382bddc063926c3e62036a6af9fce6153027952c" },
        Source { 0x107B30, 458, "b2b19cdabc1836037866890ceee7dee4a62828c9b38fde76f4ff2b2b1527bc91" },
        Source { 0xEF2D0, 150, "04c79992385949cc376b48f22c7b8aa9a65cccdce95b777f952fcdd4c991ecf2" },
        Source { 0xFB8D0, 125, "4e5706c330ae3ace5e4b556dd83612020563f14b0569ea0f315ca4f4bf9a3855" }
    };
    // The loader may discard .reloc; pin the HIGHLOW sites inside the guarded functions.
    inline constexpr std::array<uint32_t, 194> NativeRelocations { 0x104D6, 0x104E5, 0x1F956, 0x1F964, 0x1F97E, 0x1FBF9,
        0x1FBFE, 0x1FC0C, 0x1FC1F, 0x1FC24, 0x1FC2F, 0x1FC4D, 0x1FC59, 0x1FC62, 0x1FC67, 0x1FC75, 0x1FC88, 0x1FC8D,
        0x1FC98, 0x1FCD5, 0x1FD5A, 0x1FECC, 0x7374D, 0x73754, 0x73759, 0x7376F, 0x7377E, 0x7378D, 0x7379C, 0x737AB,
        0x737BE, 0x737C3, 0x737EC, 0x73823, 0x7382A, 0x73831, 0x73836, 0xD1F43, 0xD1F59, 0xD1F75, 0xD1F7B, 0xD1F81,
        0xD1F8F, 0xD1FA8, 0xD1FBC, 0xD1FC7, 0xD1FCE, 0xD1FD3, 0xD1FF2, 0xD2026, 0xD2065, 0xD26B8, 0xD2E23, 0xD2EAC,
        0xD2F19, 0xD2F39, 0xD2F4B, 0xD2F65, 0xD2F8C, 0xD2F98, 0xD2FBB, 0xD2FC7, 0xD2FEA, 0xD30AF, 0xD30CF, 0xD3105,
        0xD314E, 0xD3192, 0xD3204, 0xD3233, 0xD3251, 0xD3266, 0xD328C, 0xD3386, 0xD338C, 0xD339D, 0xD34D8, 0xD3AD6,
        0xD3E15, 0xD4008, 0xD400F, 0xD41F1, 0xD41F6, 0xD4207, 0xD4270, 0xD4277, 0xD42AE, 0xD4333, 0xD4653, 0xD4662,
        0xD467E, 0xD4684, 0xD468A, 0xD4698, 0xD46B1, 0xD46C5, 0xD46D0, 0xD46D7, 0xD46DC, 0xD46F2, 0xD4726, 0xD4765,
        0xD4CD8, 0xD54F3, 0xD5609, 0xD5629, 0xD5649, 0xD5669, 0xD567B, 0xD568A, 0xD5696, 0xD5701, 0xD5747, 0xD5788,
        0xD57BC, 0xD57E5, 0xD57ED, 0xD580A, 0xD583C, 0xD587C, 0xD58BF, 0xD58E6, 0xD5A09, 0xD5A0F, 0xD5A20, 0xD82C7,
        0xD8383, 0xD838A, 0xD83F0, 0xD8464, 0xD8958, 0xDB93C, 0xEF30E, 0xEF335, 0xEF33C, 0xEF343, 0xEF34D, 0xEF4AD,
        0xEF4E8, 0xF0409, 0xF0FE6, 0xF1021, 0xF1F42, 0xF4A48, 0xF4A64, 0xFB909, 0xFB930, 0xFB937, 0xFB93E, 0xFBA3D,
        0xFBA69, 0x107B35, 0x107BB5, 0x107BBD, 0x107BE2, 0x107C00, 0x107C1B, 0x107C68, 0x107C8F, 0x107C96, 0x107C9D,
        0x107CA4, 0x107CAB, 0x107CB9, 0x107DB7, 0x107DCE, 0x107E06, 0x107E21, 0x107E9D, 0x107EB8, 0x107F35, 0x107F50,
        0x107FD0, 0x107FEB, 0x10805F, 0x10807A, 0x1080DD, 0x1080F8, 0x1081DA, 0x1081F5, 0x108640, 0x10867F, 0x108697,
        0x1086AF, 0x1086C7, 0x1086DF, 0x1086F7, 0x108710, 0x10872C, 0x108744, 0x10875C, 0x108774, 0x10878C, 0x1087A4 };
    struct Mapping
    {
        size_t source;
        std::string_view name;
    };
    template<size_t banks, size_t fixed, size_t graphics>
    constexpr auto Contra()
    {
        return std::array { Mapping { banks, "main-banks.bin" }, Mapping { fixed, "main-fixed.bin" },
            Mapping { 6, "sound.bin" }, Mapping { graphics, "gfx-a.bin" }, Mapping { 9, "gfx-b.bin" },
            Mapping { 10, "lookup-0.bin" }, Mapping { 11, "lookup-1.bin" }, Mapping { 12, "lookup-2.bin" },
            Mapping { 13, "lookup-3.bin" } };
    }
    template<size_t main>
    constexpr auto Super()
    {
        return std::array { Mapping { main, "main.bin" }, Mapping { 16, "sound.bin" }, Mapping { 17, "pcm.bin" },
            Mapping { 18, "tiles.bin" }, Mapping { 19, "sprites.bin" } };
    }
    template<size_t N>
    constexpr auto Regions(const std::array<Mapping, N> & mapping)
    {
        std::array<Arcade::Region, N> regions {};
        for (size_t i = 0; i < N; ++i) {
            const auto & source = Sources[mapping[i].source];
            regions[i] = { mapping[i].name, source.sha256, source.bytes };
        }
        return regions;
    }
    inline constexpr auto JP = Contra<0, 1, 7>(), US = Contra<2, 3, 7>(), EU = Contra<4, 5, 8>();
    inline constexpr auto SuperJP = Super<14>(), SuperUS = Super<15>();
    inline constexpr auto RJP = Regions(JP), RUS = Regions(US), REU = Regions(EU);
    inline constexpr auto RSuperJP = Regions(SuperJP), RSuperUS = Regions(SuperUS);
    struct Profile
    {
        Arcade::Title title;
        size_t family;
        int extraInfo;
        std::span<const Mapping> mapping;
    };
    inline constexpr std::array Profiles { Profile {
                                               { "ContraAc\\JAPAN", "contra-arcade-jp", "contra", RJP }, 0, 0, JP },
        Profile { { "ContraAc\\USA", "contra-arcade-us", "contra", RUS }, 0, 1, US },
        Profile { { "ContraAc\\EUROPE", "gryzor-arcade-eu", "contra", REU }, 0, 2, EU },
        Profile { { "SuperContraAc\\JAPAN", "super-contra-arcade-jp", "scontra", RSuperJP }, 1, 0, SuperJP },
        Profile { { "SuperContraAc\\USA", "super-contra-arcade-us", "scontra", RSuperUS }, 1, 1, SuperUS } };
    inline size_t Route(size_t family, int extraInfo)
    {
        for (size_t i = 0; i < Profiles.size(); ++i) {
            if (Profiles[i].family == family && Profiles[i].extraInfo == extraInfo) {
                return i;
            }
        }
        throw std::invalid_argument("Unsupported Contra arcade route");
    }
    struct Bindings
    {
        uintptr_t main, fixed, bank, sound;
        uintptr_t pcm = 0, tiles = 0, sprites = 0, soundCallback = 0;
        size_t pcmSize = 0, tilesSize = 0, spritesSize = 0;
    };
    inline void CheckBindings(const Profile & profile, std::span<const uintptr_t> sources, const Bindings & native)
    {
        if (sources.size() != Sources.size()) {
            throw std::invalid_argument("Incomplete Contra source bindings");
        }
        const auto address = [&](size_t i) {
            return sources[profile.mapping[i].source];
        };
        const auto size = Sources[profile.mapping[0].source].bytes;
        if (native.main != address(0) || native.fixed != (profile.family ? address(0) + 0x8000 : address(1))
            || native.bank < native.main || native.bank - native.main > size - 0x2000
            || (native.bank - native.main) % 0x2000 || native.sound != address(profile.family ? 1 : 2)) {
            throw std::invalid_argument("Contra arcade program bindings do not match the selected ROM view");
        }
        if (profile.family
            && (native.pcm != address(2) || native.tiles != address(3) || native.sprites != address(4)
                || native.pcmSize != 0x80000 || native.tilesSize != 0x100000 || native.spritesSize != 0x100000
                || native.soundCallback)) {
            throw std::invalid_argument("Super Contra graphics/audio bindings or Z80 execution layout changed");
        }
    }
    inline std::string NativeDigest(const Source & entry, std::span<const unsigned char> loaded,
        std::span<const uint32_t> relocations, uint32_t base)
    {
        if (loaded.size() != entry.bytes) {
            throw std::invalid_argument("Truncated Contra native guard");
        }
        Arcade::Bytes bytes(loaded.begin(), loaded.end());
        for (const auto rva : relocations) {
            if (uint64_t { rva } + 4 <= entry.rva || rva >= entry.rva + entry.bytes) {
                continue;
            }
            if (rva < entry.rva || entry.rva + entry.bytes - rva < 4) {
                throw std::invalid_argument("Contra native guard splits a host relocation");
            }
            uint32_t value;
            std::memcpy(&value, bytes.data() + rva - entry.rva, sizeof(value));
            value -= base - uint32_t { 0x400000 };
            std::memcpy(bytes.data() + rva - entry.rva, &value, sizeof(value));
        }
        return Sha256Of(bytes);
    }
} // namespace Ketchup::ContraArcade
