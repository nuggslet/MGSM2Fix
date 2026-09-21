#pragma once

#include "ketchup_arcade_regions.h"

namespace Ketchup::NightArcade
{
    struct Source
    {
        Arcade::Region region;
        uintptr_t rva;
    };
    inline constexpr std::array Sources {
        Source { { "main.bin", "0d17ae337f1a429996b790b008edcfa5f22fd9bf26e8d6eac77d7d6734c9bc0b", 524288,
                     Arcade::Cpu::M68k },
            0x2EB130 },
        Source { { "sub.bin", "8747603ebdd64f7dc9cedb4e4907a5ce6f373be31c3eecfa8656167014f7f4d8", 262144,
                     Arcade::Cpu::M68k },
            0x36B130 },
        Source {
            { "sound.bin", "58a0b77be5e206f1dc920d5edf4d9242b19efa696f3b122c7cf35832f750ea56", 131072 }, 0x3AB130 },
        Source {
            { "sound.bin", "3b11113cd3f1870cdf6e00f7d0b8d1189673d03158c6dfcee4e91c4457ddabbd", 131072 }, 0x2CB130 },
        Source {
            { "pcm-a.bin", "15695af4a5251f821f9d2a5b1d1fd6f06cdad92c70d8282d638ab1171cd06be6", 1048576 }, 0x44B130 },
        Source {
            { "pcm-b.bin", "31b2c4646f7776e89e78a603bf59bb0673b9c70e3db13b3908360069e38bfe45", 524288 }, 0x3CB130 },
        Source { { "sprites-a.bin", "4d930b8c0733c8f38e63cb12df5591d9635c2958ebe71b12bcae8b0659421bed", 2097152 },
            0x7CB130 },
        Source { { "sprites-b.bin", "cf3f8d1c823ca5edaa7475c00d9f2e892bc9702fc5cdadb739f240373f0333ca", 2097152 },
            0x54B130 },
        Source { { "sprite-map.bin", "6ba815f0071c7a049eb044086e14507dbfd2447241ec9c3a24475a30e0fd66db", 524288 },
            0x74B130 },
        Source {
            { "tiles.bin", "898b246c15340b5a1454ac6c3b3ba82d7b153c918318dae57ca977398ae028be", 524288 }, 0x9CB130 },
        Source { { "road.bin", "80718a7a8a6eaf302903882f09788f81c5a41f2e614bae778c8283b6d7e5341e", 524288 }, 0xA4B130 },
        Source { { "main.bin", "f5523721864a5f4ed0011a0c3aa79010b552b931e9a81e718dea381624ff5b0b", 524288,
                     Arcade::Cpu::M68k },
            0xBCB2D0 },
        Source { { "main.bin", "553326f55acfb704b0e95d3b51c97db0bbefd2e98dac0c35983a10f423c74aec", 524288,
                     Arcade::Cpu::M68k },
            0xACB2D0 },
        Source { { "main.bin", "03c498d65ab8ad22bdc3c7a3257f24726f97fb5e917e7a575ec032fa5c352d1b", 524288,
                     Arcade::Cpu::M68k },
            0xD0B2D0 },
        Source { { "main.bin", "77b1dea1cbb294c9cafe171af596f70bb685b19b6b75b1d94ce5b257d7086b4e", 524288,
                     Arcade::Cpu::M68k },
            0xD8B2D0 },
        Source { { "sub.bin", "3dcb1b7cae2a680d6e00cdade9a74cfbec53b0547ff3e430c72083bb8cc93381", 262144,
                     Arcade::Cpu::M68k },
            0xC4B2D0 },
        Source {
            { "pcm-a.bin", "d6b2684d5ce238e1c69bb6ec38c3a39e8876727a0f8d0e20c70708606f0f6bd5", 524288 }, 0xC8B2D0 },
        Source {
            { "pcm-b.bin", "1188ae803cb3795ad6a781d09f2ed6ed56fdfe16eed2a90dc4bc0a3f8da3be5b", 524288 }, 0xB4B2D0 },
        Source { { "sprite-map.bin", "eafbf601c087141517e9c9e507594e56fb4f90d60137c1eec84dafd9eb6f7029", 524288 },
            0xE0B2D0 },
        Source {
            { "sprites.bin", "edd177dbda46ad7878008f2f13fa6e361ccfe713156edfa6d20bfe1f4bacba2b", 4194304 }, 0xE8B2D0 },
        Source {
            { "tiles.bin", "5f323718bb25c7bbbaacf078811ff6f5252a52c5eeb8b4f58a7b8e36a715acde", 524288 }, 0x128B2D0 },
        Source { { "main.bin", "21c38f834de35f0a6ae37d4bd4d6eafda853fea07750ca8bd3d6ef25ed6fac56", 262144,
                     Arcade::Cpu::M68k },
            0x138B840 },
        Source { { "main.bin", "d93a1878b3f0ca0b885254c437623eb34f6f272482ad6da48ddc004b3189a8ee", 262144,
                     Arcade::Cpu::M68k },
            0x13CB840 },
        Source {
            { "sound.bin", "7ca70fdb88a8a0a913ff4fb3cb6121058ca78fa1a6951172533dbe8f926ec090", 65536 }, 0x140D840 },
        Source { { "pcm.bin", "e8e9a88661def9fa62c481b0a5b01c6eb1afcd353218c66645bbf890c240a517", 524288 }, 0x130B7A8 },
        Source {
            { "gfx-a.bin", "44b5d65dd99ea9a7e33a1917c984de162d8f08ac5aba84bf2b2e67ac9c832777", 524288 }, 0x14DD840 },
        Source {
            { "gfx-b.bin", "6f0a5c77eafebae0b35cb8b73e521284353ed143062262dc9645447bd0be939a", 524288 }, 0x145D840 },
        Source { { "main.bin", "fe6f509372b8dd7115daf183ef47d2b8051b948c0fc2cbdd9942de28ad375b7e", 524288,
                     Arcade::Cpu::M68k },
            0x155DA60 },
        Source { { "main.bin", "3766cdbed9a707470398cf1ffd65555ae0afee21589318ecfd0b76db9fb548bc", 524288,
                     Arcade::Cpu::M68k },
            0x185DA60 },
        Source { { "main.bin", "a0a9c87a1775c7e446ef93560fdbd8f2934555a3a4ccd507d327faae9985dbc4", 524288,
                     Arcade::Cpu::M68k },
            0x16DDA60 },
        Source {
            { "sound.bin", "11f133ce897a5b8b02cb195fd18a40c6bbea6608f64707eb43a4e49a68b0b007", 65536 }, 0x18DDA60 },
        Source {
            { "pcm-a.bin", "7e1aa268d28d692e480f90d707aefb3b397a6dc3a1f442b8872ec2182f5322d1", 524288 }, 0x17DDA60 },
        Source {
            { "pcm-b.bin", "2e785b1d1ad8f9c713b86a49420147713f559b6c262362d74dc94f6e74a8e498", 524288 }, 0x15DDA60 },
        Source { { "sprite-map.bin", "6d45ac2200e98e1df1d854869d897305fab6b8ea1ae1b740b5a1baa8569b1cb4", 524288 },
            0x196DA60 },
        Source {
            { "sprites.bin", "d30edd913b0ecd58e9eb5aebd821baeb671eec31bcef05ab2c63344e63367591", 2097152 }, 0x19EDA60 },
        Source {
            { "tiles.bin", "8d1ea62b43689510ad0548497e79ccf6e1ece7c3b8f18a591f31f4471f66e15e", 524288 }, 0x1BEDA60 }
    };
    template<size_t... indices>
    constexpr auto Regions()
    {
        return std::array { Sources[indices].region... };
    }
    inline constexpr auto Night = Regions<0, 1, 2, 4, 5, 6, 7, 8, 9, 10>();
    inline constexpr auto NightEU = Regions<0, 1, 3, 4, 5, 6, 7, 8, 9, 10>();
    inline constexpr auto SpaceJP = Regions<11, 15, 16, 17, 18, 19, 20>();
    inline constexpr auto SpaceUS = Regions<12, 15, 16, 17, 18, 19, 20>();
    inline constexpr auto SpaceEasyJP = Regions<13, 15, 16, 17, 18, 19, 20>();
    inline constexpr auto SpaceEasyUS = Regions<14, 15, 16, 17, 18, 19, 20>();
    inline constexpr auto Wolf = Regions<21, 23, 24, 25, 26>();
    inline constexpr auto WolfEasy = Regions<22, 23, 24, 25, 26>();
    inline constexpr auto Thunder = Regions<27, 30, 31, 32, 33, 34, 35>();
    inline constexpr auto ThunderCustom = Regions<28, 30, 31, 32, 33, 34, 35>();
    inline constexpr auto ThunderEasy = Regions<29, 30, 31, 32, 33, 34, 35>();

    struct Profile
    {
        Arcade::Title title;
        int extraInfo;
    };
    inline constexpr std::array Profiles { Profile { { "NightStriker\\NIGHTSTRJ", "night-striker-arcade-jp", "nightstr", Night }, 0 },
        Profile { { "NightStriker\\NIGHTSTRU", "night-striker-arcade-us", "nightstr", Night }, 1 },
        Profile { { "NightStriker\\NIGHTSTRW", "night-striker-arcade-world", "nightstr", Night }, 2 },
        Profile { { "NightStriker\\NIGHTSTRE", "night-striker-arcade-eu", "nightstr", NightEU }, 3 },
        Profile { { "SpaceGun\\ARCADE", "space-gun-arcade-jp", "spacegun", SpaceJP }, 0 },
        Profile { { "SpaceGun\\ARCADEUS", "space-gun-arcade-us", "spacegun", SpaceUS }, 1 },
        Profile { { "SpaceGun\\ARCADEEASY", "space-gun-arcade-easy-jp", "spacegun", SpaceEasyJP }, 4 },
        Profile { { "SpaceGun\\ARCADEUSEASY", "space-gun-arcade-easy-us", "spacegun", SpaceEasyUS }, 5 },
        Profile { { "OpWolf\\ARCADEJ", "operation-wolf-arcade-jp", "opwolf", Wolf }, 0 },
        Profile { { "OpWolf\\ARCADEU", "operation-wolf-arcade-us", "opwolf", Wolf }, 1 },
        Profile { { "OpWolf\\ARCADEEASY", "operation-wolf-arcade-easy-jp", "opwolf", WolfEasy }, 5 },
        Profile { { "OpWolf\\ARCADEEASYU", "operation-wolf-arcade-easy-us", "opwolf", WolfEasy }, 6 },
        Profile { { "OpThunder\\ARCADE", "operation-thunderbolt-arcade-jp", "opthunder", Thunder }, 3 },
        Profile { { "OpThunder\\ARCADEU", "operation-thunderbolt-arcade-us", "opthunder", Thunder }, 4 },
        Profile { { "OpThunder\\ARCADEC", "operation-thunderbolt-arcade-custom-jp", "opthunder", ThunderCustom }, 7 },
        Profile { { "OpThunder\\ARCADECU", "operation-thunderbolt-arcade-custom-us", "opthunder", ThunderCustom }, 10 },
        Profile { { "OpThunder\\ARCADEEASY", "operation-thunderbolt-arcade-easy-jp", "opthunder", ThunderEasy }, 8 },
        Profile { { "OpThunder\\ARCADEEASYU", "operation-thunderbolt-arcade-easy-us", "opthunder", ThunderEasy }, 11 } };
    inline size_t SourceIndex(const Arcade::Region & region)
    {
        for (size_t i = 0; i < Sources.size(); ++i) {
            if (Sources[i].region.name == region.name && Sources[i].region.sha256 == region.sha256) {
                return i;
            }
        }
        throw std::invalid_argument("Unknown Night Strikers embedded region");
    }
    inline size_t Route(std::string_view arch, int extraInfo)
    {
        for (size_t i = 0; i < Profiles.size(); ++i) {
            if (Profiles[i].title.arch == arch && Profiles[i].extraInfo == extraInfo) {
                return i;
            }
        }
        throw std::invalid_argument("Unsupported Night Strikers arcade route");
    }
    inline void CheckOutput(const Arcade::Title & title, const Arcade::Regions & source, const Arcade::Regions & output)
    {
        Arcade::CheckSources(title, source);
        Arcade::CheckLengths(title, output);
        const auto &original = source.at("main.bin"), &main = output.at("main.bin");
        const auto protect = [&](size_t offset, size_t length) {
            if (offset > original.size() || length > original.size() - offset
                || !std::equal(original.begin() + offset, original.begin() + offset + length, main.begin() + offset)) {
                throw std::invalid_argument("Night Strikers patch conflicts with a required native program fixup");
            }
        };
        if (title.arch == "nightstr" || title.arch == "spacegun") {
            protect(0x7FFFE, 2);
        } else if (title.arch == "opthunder") {
            protect(0x3FFFE, 2);
        } else if (title.arch == "opwolf") {
            protect(0x1134, 4);
            protect(0xBB66, 6);
            for (const size_t offset : { 0x3FFAF, 0x3FFB1, 0x3FFB5, 0x3FFFF }) {
                protect(offset, 1);
            }
        } else {
            throw std::invalid_argument("Unsupported Night Strikers program fixup policy");
        }
        if (title.arch == "opthunder") {
            const auto & map = output.at("sprite-map.bin");
            const auto tiles = output.at("sprites.bin").size() / 64;
            for (size_t i = 0; i < map.size(); i += 2) {
                const auto tile = size_t { map[i] } | (size_t { map[i + 1] } << 8);
                if (tile != 0xFFFF && tile >= tiles) {
                    throw std::invalid_argument("Thunderbolt sprite map exceeds the native decoded tile allocation");
                }
            }
        }
    }
} // namespace Ketchup::NightArcade
