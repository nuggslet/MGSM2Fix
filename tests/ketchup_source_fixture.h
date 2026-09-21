#pragma once

#include "ketchup_source.h"
#include <memory>

namespace KetchupSourceTests
{
    using namespace Ketchup;

    inline void Put(std::span<unsigned char> bytes, size_t offset, uint32_t value, size_t count = 4)
    {
        for (size_t i = 0; i < count; ++i) bytes[offset + i] = static_cast<unsigned char>(value >> (8 * i));
    }

    inline void Both(std::span<unsigned char> bytes, size_t offset, uint32_t value, size_t count = 4)
    {
        Put(bytes, offset, value, count);
        for (size_t i = 0; i < count; ++i)
            bytes[offset + count + i] = static_cast<unsigned char>(value >> (8 * (count - i - 1)));
    }

    inline std::vector<unsigned char> Record(uint32_t lba, uint32_t size, std::string name, bool directory)
    {
        std::vector<unsigned char> bytes(33 + name.size() + (name.size() % 2 == 0));
        bytes[0] = static_cast<unsigned char>(bytes.size());
        Both(bytes, 2, lba);
        Both(bytes, 10, size);
        bytes[25] = directory ? 2 : 0;
        Both(bytes, 28, 1, 2);
        bytes[32] = static_cast<unsigned char>(name.size());
        std::copy(name.begin(), name.end(), bytes.begin() + 33);
        return bytes;
    }

    struct Image
    {
        std::shared_ptr<std::vector<RawSector>> sectors = std::make_shared<std::vector<RawSector>>(128);

        std::span<unsigned char, PayloadSize> Data(uint32_t lba)
        {
            return std::span<unsigned char, PayloadSize>(sectors->at(lba).data() + PayloadOffset, PayloadSize);
        }

        void Directory(uint32_t lba, std::initializer_list<std::vector<unsigned char>> records)
        {
            size_t at = 0;
            for (const auto &record : records)
            {
                std::copy(record.begin(), record.end(), Data(lba).begin() + at);
                at += record.size();
            }
        }

        Image(uint32_t otherSize = PayloadSize)
        {
            for (auto &raw : *sectors) raw[15] = 2;
            for (uint32_t lba : {16u, 17u})
            {
                auto pvd = Data(lba);
                constexpr std::string_view signature = "CD001";
                std::copy(signature.begin(), signature.end(), pvd.begin() + 1);
                pvd[6] = 1;
            }
            Data(16)[0] = 1;
            Data(17)[0] = 255;
            Both(Data(16), 80, 128);
            Both(Data(16), 128, 2048, 2);
            const auto root = Record(20, 2048, std::string(1, '\0'), true);
            std::copy(root.begin(), root.end(), Data(16).begin() + 156);
            Directory(20, {root, Record(20, 2048, std::string(1, '\1'), true),
                Record(21, 2048, "MGS", true), Record(60, 40 * 2048, "DUMMY3M.DAT;1", false),
                Record(110, otherSize, "OTHER.BIN;1", false)});
            Directory(21, {Record(21, 2048, std::string(1, '\0'), true),
                Record(20, 2048, std::string(1, '\1'), true), Record(30, 20 * 2048, "STAGE.DIR;1", false)});
            Put(Data(30), 0, 12);
            Data(30)[4] = 'a';
            Data(30)[16] = 'b';
            Put(Data(30), 12, 1);
            Put(Data(30), 24, 4);
            for (uint32_t lba : {31u, 32u, 34u, 35u, 36u})
                std::fill(Data(lba).begin(), Data(lba).end(), static_cast<unsigned char>(lba));
            Data(31)[0] = Data(34)[0] = 1;
            Data(31)[1] = Data(34)[1] = 0;
            Put(Data(31), 2, 2, 2);
            Put(Data(34), 2, 3, 2);
        }

        RawSectorReader Reader() const
        {
            return [storage = sectors](uint32_t lba) { return storage->at(lba); };
        }

        StageSource Source(std::span<Ppf3> patches = {}) const { return StageSource(128, Reader(), patches); }

        std::vector<unsigned char> Block() const
        {
            const auto *first = reinterpret_cast<const unsigned char *>(sectors->data());
            return {first + 0x9320, first + 0x9320 + 1024};
        }
    };
}
