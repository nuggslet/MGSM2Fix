#pragma once

#include "ketchup_arcade_regions.h"

namespace Ketchup::DominusArcade
{
    struct Source
    {
        uintptr_t rva;
        size_t bytes;
        std::string_view sha256;
    };
    inline constexpr std::string_view HostHash = "e6fa885f560c8a47640ff8df4de3ce4a938c8053eb11a90a7b65f5ebf1ab6b64";
    inline constexpr std::string_view IntegrationHash =
        "9c9122b0ef26fc9cb0d53ddb859d340a5f42e50021d793169119fc99a073894f";
    inline constexpr std::string_view ModuleHash = "f85083ffd6c16ac9696842690505cdfce426df1322fcb517a1b54eb41b2ca89b";
    inline constexpr std::array Sources { Source { 0x1AC90, 131072,
                                              "0d4e8ab375fdaa234e60b379cd7a42c3fe93ecac176f8d6fffb30eacea8437af" },
        Source { 0x3AC90, 32768, "acea5bc959a57893b28d414781c0e6183e7daf075f381c3c89878ef3846c708e" },
        Source { 0x42C90, 32768, "82ac5db92f82cbfd43da58f73f37b44d4bda6fa8d645031dae02a59fb38a7232" },
        Source { 0x4AC90, 1048576, "1e76745ad403a41ae8bda0a5adda36dc123adece2ade967e3323816590bfaf0b" },
        Source { 0x14AC90, 1048576, "791ab7ec0af7e1e0fb1ab94102a886503504d619797abb89305ef45dcc689f84" },
        Source { 0x24AC90, 524288, "e44741ec05c2d4bb11bd6194505ded030b63985293d2b0205eac825c95274c33" },
        Source { 0x2CAC90, 1024, "e8a33e233eb80f5444700617ab48099af8a483cdd96d359eec6673b193cb9846" } };
    inline constexpr std::array Names { std::string_view { "main-banks.bin" }, std::string_view { "main-fixed.bin" },
        std::string_view { "sound.bin" }, std::string_view { "gfx-a.bin" }, std::string_view { "gfx-b.bin" },
        std::string_view { "pcm.bin" }, std::string_view { "lookup.bin" } };
    inline constexpr auto Regions = [] {
        std::array<Arcade::Region, Sources.size()> regions {};
        for (size_t i = 0; i < regions.size(); ++i) {
            regions[i] = { Names[i], Sources[i].sha256, Sources[i].bytes };
        }
        return regions;
    }();
    inline constexpr Arcade::Title Title { "DraculaAc", "haunted-castle-arcade", "ac_dracula", Regions };
    inline constexpr std::array HostEntries { Source { 0x2F0C0, 312,
                                                  "9d9b854e6cd2fc69bb11bce8d05d59707e75497a3217a2457b2662edddb683e7" },
        Source { 0x2F200, 864, "f9d874ead6704b16bf68ab6b3fe10aca4a2c8da767dd8cf047acc11f014c996b" },
        Source { 0x299D0, 532, "d58367f02b3278434666ce5ae4a7d71727fdb9eac51fd16fd1b2aabaf80a0a61" },
        Source { 0x27030, 3593, "25176e41ac5c8dc141f2a1be9b4e842d81b5bfb49f9b5ddeb3b4b58fe4a53f0f" } };
    inline constexpr std::array IntegrationEntries {
        Source { 0x1BF0, 377, "8f124ca782e001753ff342b51a7752e37c260b9e349f305def9e0ea7e9e11b2a" },
        Source { 0x4E70, 122, "660b491eb5b440cc309ccef0b6383e4f0b92e548ae50e3ba85b3fa303944f1c6" },
        Source { 0x4EF0, 30, "397d42e615991a9574a26d40645e3463f3dc58efb59181962a22589454544cc1" },
        Source { 0x20A40, 205, "408dfa247c6a6764fc47e1298db8e2521b0368e06d1a8362958c37b6effc7bfc" },
        Source { 0x20BF0, 16948, "20436a2a47913ef37d3de2398810afd460cdec6d9e245ab799e80959e2eb35ec" },
        Source { 0x20B20, 197, "8035ea85ed3247e5a613a2f78a4654f4dd829fdc35b1dc4d72dbca8e818aa2e8" },
        Source { 0x13F40, 528, "2fc4084f703ad1b24472e390c7e201562cbd4cab22daa0187bb4ff84e89e3a4a" },
        Source { 0x14280, 8008, "2a7877d56ce8548a918a32d016b022d6742f0b534fc82f86c2cbae5088309f0f" },
        Source { 0x14170, 270, "2cad9fdcee876bf9a04300d2582c8a1dda47c5a3a6ce61c55a42ad16dc3b3bef" },
        Source { 0x1D490, 228, "34d5a712a915e93e639db56114676db6e0521b24a99bd311d64e0dfec3dacb65" },
        Source { 0x1CFC0, 584, "a7b13f48581756966e3b91a23fbf053be8e25b678fd20d12a36ff1daadbe5c0c" },
        Source { 0x1D70, 336, "faf988ec80c46cc3d8f269d11066ae198fb355a2f8df06533729bd8c9824e549" }
    };
    inline constexpr std::array ModuleEntries {
        Source { 0x13C0, 212, "c42002759159fec952b9dc8eb4a314fc874f9174171d589ebb71405d746e0f4a" },
        Source { 0x14A0, 78, "9a3a3e06882da3d5afddcce7967b939ea4cc67f94f8366562a73dee8eb875fd6" },
        Source { 0x1920, 66, "9de9f64c4ee32e09b519d6824b23a0e559d5d6bb48cbd394ced888ec0e4bca7d" },
        Source { 0x2000, 1696, "9e9b7a9e14a3778d8ca0b0771e577febe8e7cdce4ad582582bd475b61b9277ef" },
        Source { 0x26A0, 292, "6bd02d474ee6ecfc805f093b5f518a150f2f99028f54517bab4325d4c3a23339" },
        Source { 0x28E0, 987, "e11d901c6abf420809eb746c485b9ff96ebeacd1aaeee611cae49a4b03208200" },
        Source { 0x2CC0, 949, "6c3f63ee8026469f5fed17c3774218882fe3d1ab7aa9f0d22a0a644d04952cd6" },
        Source { 0x1F10, 44, "f819bec087064afd0f2683b91a459c06cd8a254b7403bfd83bf0ee392ef94f48" },
        Source { 0x3080, 864, "85d950c14c2c3fb4f4c9ae14383f1056b90ed4d1d6c8825f144bb5cb1cf0533a" },
        Source { 0x33E0, 910, "6f947561b4131a26185067ea54608903e37762257e10afbf14af1cc6afcbc44a" },
        Source { 0x3770, 1105, "024aefca56586773434549b8fcce1bda0c740921ebbf8606821289a82f87cddb" },
        Source { 0x15E0, 270, "bc8e9c6af2a82ae321917bcb5cb30fa5d548b52d267dfe80bc32ed3c5432f7cf" },
        Source { 0x1970, 302, "976ab7dd92bb72ee07ecae608968686628f3bcf985bd4c15d919cdff2df422c6" },
        Source { 0x1520, 73, "9b4827062c2f9336ac2c09844b499c8e8dc504507ff6f01e35c780b5fe953bba" },
        Source { 0x1AB0, 136, "d4feecfac96e055b46228eb5006877c924463a565a6326a8cbe671441b1aaa27" },
        Source { 0x27D0, 265, "2b77a22904dddb621018b05636301bf56afa2d3f3e65308e1b684ee6cca45d23" }
    };
    inline constexpr std::array<uint64_t, 8> Callbacks { 0x13C0, 0x14A0, 0x1570, 0x1580, 0x14F0, 0x1520, 0x15E0,
        0x1870 };
    using Descriptor = std::array<uint64_t, 12>;
    inline Descriptor Redirect(
        std::span<const uint64_t> native, std::span<const uint64_t> callbacks, uint64_t create, uint64_t destroy)
    {
        constexpr std::array<uint64_t, 4> prefix { 6, 0, 0x200000000, 1 };
        if (native.size() != 12 || callbacks.size() != Callbacks.size() || !create || !destroy
            || !std::equal(prefix.begin(), prefix.end(), native.begin())) {
            throw std::invalid_argument("Unsupported Dominus arcade machine descriptor");
        }
        for (size_t i = 0; i < Callbacks.size(); ++i) {
            if (native[i + 4] != callbacks[i]) {
                throw std::invalid_argument("Unsupported Dominus arcade callback");
            }
        }
        Descriptor selected;
        std::copy(native.begin(), native.end(), selected.begin());
        selected[4] = create;
        selected[5] = destroy;
        return selected;
    }
    struct Bindings
    {
        uint64_t fixed, bank, sound, pcm, soundCallback;
        uint32_t bankIndex, pcmSize;
    };
    inline void CheckBindings(std::span<const uintptr_t> sources, const Bindings & native)
    {
        if (sources.size() != Sources.size()) {
            throw std::invalid_argument("Incomplete Haunted Castle source bindings");
        }
        if (native.fixed != sources[1] || native.sound != sources[2] || native.bankIndex >= Sources[0].bytes / 0x2000
            || native.bank != sources[0] + uint64_t { native.bankIndex } * 0x2000) {
            throw std::invalid_argument("Haunted Castle program bindings do not match the selected ROM view");
        }
        if (native.pcm != sources[5] || native.pcmSize != Sources[5].bytes || native.soundCallback) {
            throw std::invalid_argument("Haunted Castle audio bindings or Z80 execution layout changed");
        }
    }
} // namespace Ketchup::DominusArcade
