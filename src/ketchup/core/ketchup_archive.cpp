#include "ketchup_archive.h"
#include "ketchup_sha256.h"

#include <zlib.h>
#include <fstream>
#include <optional>

namespace Ketchup
{
    namespace
    {
        constexpr size_t IndexLimit = 32 * 1024 * 1024;

        std::string Lower(std::string value)
        {
            for (auto & c : value) {
                if (c >= 'A' && c <= 'Z') {
                    c += 'a' - 'A';
                }
            }
            return value;
        }

        uint64_t Read(std::span<const unsigned char> bytes, size_t at, size_t count)
        {
            if (count > 8 || at > bytes.size() || count > bytes.size() - at) {
                throw std::invalid_argument("Truncated collection archive index");
            }
            uint64_t value = 0;
            for (size_t i = 0; i < count; ++i) {
                value |= uint64_t { bytes[at + i] } << (8 * i);
            }
            return value;
        }

        class Index
        {
        public:
            explicit Index(std::span<const unsigned char> data) : bytes(data)
            {
                if (data.size() < 40 || data.size() > IndexLimit
                    || std::string(data.begin(), data.begin() + 4) != std::string("PSB\0", 4) || Read(data, 4, 2) != 3
                    || Read(data, 6, 2) != 0) {
                    throw std::invalid_argument("Unsupported collection archive PSB");
                }
                size_t names = Offset(12);
                nameOffsets = Array(names);
                nameTree = Array(names);
                nameStarts = Array(names);
                entries = Offset(36);
            }

            std::map<std::string, ArchiveExtent> Files() const
            {
                const auto root = Dictionary(entries);
                const auto found = root.find("file_info");
                if (found == root.end()) {
                    throw std::invalid_argument("Collection index has no file_info");
                }
                std::map<std::string, ArchiveExtent> result;
                for (const auto & [name, location] : Dictionary(found->second)) {
                    size_t at = location;
                    if (Read(bytes, at++, 1) != 32) {
                        throw std::invalid_argument("Collection file extent is not an array");
                    }
                    const auto offsets = Array(at);
                    if (offsets.size() != 2) {
                        throw std::invalid_argument("Collection file extent needs offset and size");
                    }
                    const ArchiveExtent extent { Integer(Add(at, offsets[0])), Integer(Add(at, offsets[1])) };
                    if (name.empty() || !result.emplace(Lower(name), extent).second) {
                        throw std::invalid_argument("Duplicate or empty collection archive member");
                    }
                }
                return result;
            }

        private:
            size_t Offset(size_t at) const { return Add(0, Read(bytes, at, 4)); }

            size_t Add(size_t base, uint64_t relative) const
            {
                if (base >= bytes.size() || relative >= bytes.size() - base) {
                    throw std::invalid_argument("Collection PSB offset exceeds its input");
                }
                return base + static_cast<size_t>(relative);
            }

            std::vector<uint64_t> Array(size_t & at) const
            {
                const auto countType = Read(bytes, at++, 1);
                if (countType < 13 || countType > 16) {
                    throw std::invalid_argument("Unsupported collection PSB array count");
                }
                const auto count = Read(bytes, at, static_cast<size_t>(countType - 12));
                at += static_cast<size_t>(countType - 12);
                const auto itemType = Read(bytes, at++, 1);
                if (itemType < 13 || itemType > 20 || count > 1000000) {
                    throw std::invalid_argument("Unsupported or excessive collection PSB array");
                }
                const auto width = static_cast<size_t>(itemType - 12);
                if (at > bytes.size() || count > (bytes.size() - at) / width) {
                    throw std::invalid_argument("Truncated collection PSB array");
                }
                std::vector<uint64_t> result;
                result.reserve(static_cast<size_t>(count));
                for (uint64_t i = 0; i < count; ++i, at += width) {
                    result.push_back(Read(bytes, at, width));
                }
                return result;
            }

            uint64_t Integer(size_t at) const
            {
                const auto type = Read(bytes, at++, 1);
                if (type < 4 || type > 12) {
                    throw std::invalid_argument("Collection file extent is not an integer");
                }
                return Read(bytes, at, static_cast<size_t>(type - 4));
            }

            std::string Name(uint64_t index) const
            {
                if (index >= nameStarts.size()) {
                    throw std::invalid_argument("Collection PSB name index exceeds its trie");
                }
                uint64_t node = nameStarts[static_cast<size_t>(index)];
                if (node >= nameTree.size()) {
                    throw std::invalid_argument("Invalid collection PSB name leaf");
                }
                node = nameTree[static_cast<size_t>(node)];
                std::string result;
                while (node) {
                    if (node >= nameTree.size() || result.size() >= 4096) {
                        throw std::invalid_argument("Invalid or cyclic collection PSB name");
                    }
                    const auto parent = nameTree[static_cast<size_t>(node)];
                    if (parent >= nameOffsets.size() || nameOffsets[static_cast<size_t>(parent)] > node
                        || node - nameOffsets[static_cast<size_t>(parent)] > 255) {
                        throw std::invalid_argument("Invalid collection PSB trie edge");
                    }
                    result += static_cast<char>(node - nameOffsets[static_cast<size_t>(parent)]);
                    node = parent;
                }
                std::reverse(result.begin(), result.end());
                return result;
            }

            std::map<std::string, size_t> Dictionary(size_t at) const
            {
                if (Read(bytes, at++, 1) != 33) {
                    throw std::invalid_argument("Collection PSB value is not a dictionary");
                }
                const auto names = Array(at), offsets = Array(at);
                if (names.size() != offsets.size() || names.size() > 100000) {
                    throw std::invalid_argument("Invalid collection PSB dictionary size");
                }
                std::map<std::string, size_t> result;
                for (size_t i = 0; i < names.size(); ++i) {
                    if (!result.emplace(Name(names[i]), Add(at, offsets[i])).second) {
                        throw std::invalid_argument("Duplicate collection PSB dictionary key");
                    }
                }
                return result;
            }

            std::span<const unsigned char> bytes;
            std::vector<uint64_t> nameOffsets, nameTree, nameStarts;
            size_t entries = 0;
        };

        std::array<unsigned char, 16> NameDigest(const std::string & name)
        {
            struct Algorithm
            {
                BCRYPT_ALG_HANDLE value = nullptr;
                ~Algorithm()
                {
                    if (value) {
                        BCryptCloseAlgorithmProvider(value, 0);
                    }
                }
            } algorithm;
            const auto check = [](NTSTATUS status) {
                if (status < 0) {
                    throw std::runtime_error("Collection MDF MD5 provider failed: " + std::to_string(status));
                }
            };
            check(BCryptOpenAlgorithmProvider(&algorithm.value, BCRYPT_MD5_ALGORITHM, nullptr, 0));
            const auto key = std::string("25G/xpvTbsb+6") + Lower(name);
            std::array<unsigned char, 16> digest;
            check(BCryptHash(algorithm.value, nullptr, 0, reinterpret_cast<PUCHAR>(const_cast<char *>(key.data())),
                static_cast<ULONG>(key.size()), digest.data(), static_cast<ULONG>(digest.size())));
            return digest;
        }

        std::array<unsigned char, 64> Keystream(const std::string & name)
        {
            const auto digest = NameDigest(name);
            std::array<uint32_t, 624> state;
            state[0] = 19650218;
            for (size_t i = 1; i < state.size(); ++i) {
                state[i] = 1812433253u * (state[i - 1] ^ (state[i - 1] >> 30)) + static_cast<uint32_t>(i);
            }
            size_t i = 1, j = 0;
            for (size_t k = 0; k < state.size(); ++k) {
                state[i] = (state[i] ^ ((state[i - 1] ^ (state[i - 1] >> 30)) * 1664525u))
                    + static_cast<uint32_t>(Read(digest, j * 4, 4)) + static_cast<uint32_t>(j);
                if (++i == state.size()) {
                    state[0] = state.back();
                    i = 1;
                }
                j = (j + 1) % 4;
            }
            for (size_t k = 1; k < state.size(); ++k) {
                state[i] =
                    (state[i] ^ ((state[i - 1] ^ (state[i - 1] >> 30)) * 1566083941u)) - static_cast<uint32_t>(i);
                if (++i == state.size()) {
                    state[0] = state.back();
                    i = 1;
                }
            }
            state[0] = 0x80000000u;
            for (size_t k = 0; k < state.size(); ++k) {
                const auto value = (state[k] & 0x80000000u) | (state[(k + 1) % state.size()] & 0x7FFFFFFFu);
                state[k] = state[(k + 397) % state.size()] ^ (value >> 1) ^ ((value & 1) ? 0x9908B0DFu : 0);
            }
            std::array<unsigned char, 64> result;
            for (size_t k = 0; k < result.size() / 4; ++k) {
                auto value = state[k];
                value ^= value >> 11;
                value ^= (value << 7) & 0x9D2C5680u;
                value ^= (value << 15) & 0xEFC60000u;
                value ^= value >> 18;
                for (size_t byte = 0; byte < 4; ++byte) {
                    result[k * 4 + byte] = static_cast<unsigned char>(value >> (byte * 8));
                }
            }
            return result;
        }

        std::vector<unsigned char> ReadIndexFile(const std::filesystem::path & path)
        {
            std::ifstream file(path, std::ios::binary | std::ios::ate);
            if (!file) {
                throw std::runtime_error("Cannot open collection archive index: " + path.string());
            }
            const auto size = file.tellg();
            if (size <= 0 || size > static_cast<std::streamoff>(IndexLimit)) {
                throw std::invalid_argument("Collection archive index exceeds its size limit");
            }
            std::vector<unsigned char> bytes(static_cast<size_t>(size));
            file.seekg(0);
            if (!file.read(reinterpret_cast<char *>(bytes.data()), static_cast<std::streamsize>(bytes.size()))) {
                throw std::runtime_error("Cannot read complete collection archive index: " + path.string());
            }
            return bytes;
        }
    } // namespace

    std::vector<unsigned char> DecodeCollectionMdf(std::span<const unsigned char> bytes, std::string name)
    {
        if (bytes.size() < 8 || bytes.size() > IndexLimit
            || std::string(bytes.begin(), bytes.begin() + 4) != std::string("mdf\0", 4)) {
            throw std::invalid_argument("Invalid collection MDF header");
        }
        const auto size = Read(bytes, 4, 4);
        if (!size || size > IndexLimit) {
            throw std::invalid_argument("Collection MDF expansion exceeds its limit");
        }
        const auto key = Keystream(name);
        std::vector<unsigned char> compressed(bytes.begin() + 8, bytes.end());
        for (size_t i = 0; i < compressed.size(); ++i) {
            compressed[i] ^= key[i % key.size()];
        }
        std::vector<unsigned char> output(static_cast<size_t>(size));
        auto outputSize = static_cast<uLongf>(output.size()), inputSize = static_cast<uLong>(compressed.size());
        const auto status = uncompress2(output.data(), &outputSize, compressed.data(), &inputSize);
        if (status != Z_OK || outputSize != size || inputSize != compressed.size()) {
            throw std::invalid_argument("Collection MDF decompression/checksum failed");
        }
        return output;
    }

    std::map<std::string, ArchiveExtent> DecodeCollectionIndex(std::span<const unsigned char> bytes)
    {
        return Index(bytes).Files();
    }

    ArchiveMember FindCollectionMember(const std::filesystem::path & game, std::string name)
    {
        const auto root = game / L"windata";
        std::vector<std::filesystem::path> paths { root / L"alldata.bin" };
        const auto dlc = root / L"dlc";
        if (std::filesystem::exists(dlc)) {
            for (const auto & entry : std::filesystem::directory_iterator(dlc)) {
                if (entry.is_regular_file() && Lower(entry.path().extension().string()) == ".bin") {
                    paths.push_back(entry.path());
                }
            }
        }
        std::sort(paths.begin(), paths.end());
        const auto member = Lower(std::move(name));
        std::optional<ArchiveMember> result;
        for (const auto & path : paths) {
            if (!std::filesystem::exists(path)) {
                continue;
            }
            auto index = path;
            index.replace_extension(L".psb.m");
            const auto files =
                DecodeCollectionIndex(DecodeCollectionMdf(ReadIndexFile(index), index.filename().string()));
            const auto found = files.find(member);
            if (found == files.end()) {
                continue;
            }
            const auto size = std::filesystem::file_size(path);
            const auto extent = found->second;
            if (!extent.size || extent.offset >= size || extent.size > size - extent.offset) {
                throw std::invalid_argument("Collection member exceeds its archive: " + member);
            }
            if (result) {
                throw std::invalid_argument("Collection member is ambiguous across archives: " + member);
            }
            result = ArchiveMember { path, extent };
        }
        if (!result) {
            throw std::invalid_argument("Collection member not found; install its region DLC: " + member);
        }
        return *result;
    }

    std::vector<unsigned char> ReadCollectionMember(const std::filesystem::path & game, std::string name)
    {
        const auto member = FindCollectionMember(game, name);
        if (member.extent.size > IndexLimit) {
            throw std::invalid_argument("Collection metadata member exceeds its size limit");
        }
        std::ifstream file(member.container, std::ios::binary);
        if (!file) {
            throw std::runtime_error("Cannot open collection member archive");
        }
        file.seekg(static_cast<std::streamoff>(member.extent.offset));
        std::vector<unsigned char> bytes(static_cast<size_t>(member.extent.size));
        if (!file.read(reinterpret_cast<char *>(bytes.data()), static_cast<std::streamsize>(bytes.size()))) {
            throw std::runtime_error("Cannot read complete collection metadata member: " + name);
        }
        return DecodeCollectionMdf(bytes, std::filesystem::path(name).filename().string());
    }
} // namespace Ketchup
