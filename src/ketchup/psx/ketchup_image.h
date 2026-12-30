#pragma once

#include "ketchup_source.h"
#include "ketchup_sha256.h"
#include <filesystem>
#include <fstream>
#include <optional>
#include <system_error>

namespace Ketchup
{
    struct MGS1DiscProfile
    {
        const wchar_t *filename;
        const char *boot, *hash, *game;
        uint32_t sectors;
    };

    inline constexpr std::array MGS1Discs { MGS1DiscProfile { L"INTEGRAL_DISC1-washed.bin", "/MGS/SLPM_862.47;1",
                                                "df9a0a66d54dd52434e4880a7ea376642f2ec43afd7049ba100514fb9dc94bea",
                                                "mgs1-psx-integral-disc1", 305981 },
        MGS1DiscProfile { L"INTEGRAL_DISC2-washed.bin", "/MGS/SLPM_862.48;1",
            "81165d05a12222908d22db47d084a3244ecff5578f2e5884ff26340d5ac23a63", "mgs1-psx-integral-disc2", 317087 },
        MGS1DiscProfile { L"INTEGRAL_DISC3-washed.bin", "/MGS/SLPM_862.49;1",
            "fb4a7eb24f5f00fc929ae6a5d6787bf69e4f339240ddfbd89265f5982198c2e9", "mgs1-psx-integral-vr", 204919 },
        MGS1DiscProfile { L"mgs-disc1-ripped-washed.bin", "/MGS/SLPM_861.11;1",
            "ed55f9068643962c2b7f57fe66c49853c876ebf7df9383fb9ed1681c89059111", "mgs1-psx-jp-disc1", 301873 },
        MGS1DiscProfile { L"mgs-disc2-ripped-washed.bin", "/MGS/SLPM_861.12;1",
            "e554e5c8b50746f1278854d1f10ca9498594d16e44a54ae8221bd1386b402f8c", "mgs1-psx-jp-disc2", 312724 },
        MGS1DiscProfile { L"MGS_US_DISC1-washed.BIN", "/SLUS_005.94;1",
            "c2d2a47eb00a3650d2133d6956e2e47c6a64a03bb9c2f0f25432f6bcdd60987f", "mgs1-psx-us-disc1", 300006 },
        MGS1DiscProfile { L"MGS_US_DISC2-washed.BIN", "/SLUS_007.76;1",
            "4864b1d66c9c02c68031d71227fa475394ac33a4ccb8e9837a6fccfa915970eb", "mgs1-psx-us-disc2", 311187 },
        MGS1DiscProfile { L"MGS_EN_DISC1-washed.BIN", "/SLES_013.70;1",
            "de2733fa0867d2a3c51745cbe4b94ba4409f947b2d427fa0b4fa05331f593d09", "mgs1-psx-uk-disc1", 293613 },
        MGS1DiscProfile { L"MGS_EN_DISC2-washed.BIN", "/SLES_113.70;1",
            "322ec99d0823bbcd1e7e93660d78e10400605f32794f950ef173564863dfb9d2", "mgs1-psx-uk-disc2", 305410 },
        MGS1DiscProfile { L"MGS_DE_DISC1-washed.BIN", "/SLES_015.07;1",
            "84811cb15a00b1ab323e2eddbb73d95d37976493beaebfc762733a9f330f5652", "mgs1-psx-de-disc1", 288054 },
        MGS1DiscProfile { L"MGS_DE_DISC2-washed.BIN", "/SLES_115.07;1",
            "892c328f7b1ccba6730a4a384e0d96cbb517f3e0ee399787b173b1fd642aee73", "mgs1-psx-de-disc2", 299642 },
        MGS1DiscProfile { L"MGS_FR_DISK1-washed.BIN", "/SLES_015.06;1",
            "55b61bc804237a7f52752f3ce4ab929c9e34fb976734e61bdaea1a7b1f030f2d", "mgs1-psx-fr-disc1", 286709 },
        MGS1DiscProfile { L"MGS_FR_DISK2-washed.BIN", "/SLES_115.06;1",
            "ada0eda029fa48ed1ae5860e1e9012577173e8d88eb2e85c13dfb19ff12c7fe0", "mgs1-psx-fr-disc2", 298135 },
        MGS1DiscProfile { L"MGS_IT_DISC1-washed.BIN", "/SLES_015.08;1",
            "14adc952b3e3022cc082623a34ad2d1bd486906744cf54d877f300e6b174ca63", "mgs1-psx-it-disc1", 294054 },
        MGS1DiscProfile { L"MGS_IT_DISC2-washed.BIN", "/SLES_115.08;1",
            "5455f2c5fb9200e83673802ef2b8a5749353687e457efccd93e6a46595f090e5", "mgs1-psx-it-disc2", 303012 },
        MGS1DiscProfile { L"MGS_ES_DISC1-washed.BIN", "/SLES_017.34;1",
            "a6ae3a0f19a92ece36fd5bfba78a3dde9b64c1ff3fa8dc6a980dd1c46f39802f", "mgs1-psx-es-disc1", 292615 },
        MGS1DiscProfile { L"MGS_ES_DISC2-washed.BIN", "/SLES_117.34;1",
            "b7436d1c668c327faea6d5cc69524026826d60b7196e47a287bb9d1f232123a0", "mgs1-psx-es-disc2", 301439 },
        MGS1DiscProfile { L"mgs-vr-missions-ripped-washed.bin", "/SLUS_009.57;1",
            "228ba119996d06abd442387e187598956709e61c5e898e8474c27381b7d79074", "mgs1-psx-us-vr", 209391 },
        MGS1DiscProfile { L"MGS_SPECIAL_MISSIONS-washed.BIN", "/SLES_021.36;1",
            "d1180bfa5b80ef888a4e722af3b2560896e5cd7df81b6a6dfae272032d2014c0", "mgs1-psx-eu-vr", 209681 } };

    inline const MGS1DiscProfile *FindMGS1Disc(const std::filesystem::path & path)
    {
        const auto name = path.filename().wstring();
        const auto lower = [](wchar_t c) {
            return c >= L'A' && c <= L'Z' ? c + (L'a' - L'A') : c;
        };
        for (const auto & profile : MGS1Discs) {
            const std::wstring_view candidate(profile.filename);
            if (name.size() == candidate.size()
                && std::equal(name.begin(), name.end(), candidate.begin(),
                    [&](wchar_t a, wchar_t b) { return lower(a) == lower(b); })) {
                return &profile;
            }
        }
        return nullptr;
    }

    class VerifiedRawImage
    {
    public:
        // A stamp file remembers a successful check, keyed by the file's identity, size and write time,
        // so an unchanged image is not hashed again.
        VerifiedRawImage(const std::filesystem::path & path, std::string expectedSha256, uint64_t offset = 0,
            std::optional<uint32_t> sectors = {}, const std::filesystem::path & stamp = {})
        {
            expectedSha256 = NormalizeSha256(std::move(expectedSha256));
            file.value = CreateFileW(
                path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (file.value == INVALID_HANDLE_VALUE) {
                WindowsError("Open source image");
            }
            LARGE_INTEGER size;
            if (!GetFileSizeEx(file.value, &size)) {
                WindowsError("Size source image");
            }
            if (size.QuadPart <= 0 || offset >= static_cast<uint64_t>(size.QuadPart)) {
                throw std::out_of_range("Source-image offset exceeds file");
            }
            const auto available = static_cast<uint64_t>(size.QuadPart) - offset;
            const uint64_t length = sectors ? uint64_t { *sectors } * RawSectorSize : available;
            if (!length || length > available || length % RawSectorSize || length > (uint64_t { 1 } << 32)) {
                throw std::invalid_argument("Source must contain complete native-addressable raw sectors");
            }
            geometry = static_cast<uint32_t>(length / RawSectorSize);
            base = offset;
            LARGE_INTEGER start;
            start.QuadPart = static_cast<LONGLONG>(base);
            if (!SetFilePointerEx(file.value, start, nullptr, FILE_BEGIN)) {
                WindowsError("Seek source image");
            }
            const auto record = stamp.empty() ? std::string {} : StampRecord(expectedSha256, offset, length);
            if (!record.empty() && ReadStamp(stamp) == record) {
                sha256 = expectedSha256;
                return;
            }

            Sha256Hasher hash;
            std::array<unsigned char, 65536> buffer;
            uint64_t remaining = length;
            while (remaining) {
                const auto count = static_cast<DWORD>((std::min)(remaining, uint64_t { buffer.size() }));
                ReadExact(buffer.data(), count);
                hash.Update(std::span(buffer).first(count));
                remaining -= count;
            }
            sha256 = hash.Finish();
            if (sha256 != expectedSha256) {
                throw std::invalid_argument("Source SHA-256 mismatch: actual " + sha256);
            }
            if (!record.empty()) {
                WriteStamp(stamp, record);
            }
        }

        VerifiedRawImage(const VerifiedRawImage &) = delete;
        VerifiedRawImage & operator=(const VerifiedRawImage &) = delete;
        uint32_t SectorCount() const { return geometry; }
        const std::string & Sha256() const { return sha256; }

        // Preparation makes millions of small, mostly ascending reads, often of the same sector; serve them from a
        // window of nearby sectors instead of one file read each.
        RawSector Read(uint32_t sector)
        {
            if (sector >= geometry) {
                throw std::out_of_range("Raw file read exceeds geometry");
            }
            if (sector < windowFirst || sector - windowFirst >= windowCount) {
                const auto count = (std::min)(WindowSectors, geometry - sector);
                window.resize(size_t { WindowSectors } * RawSectorSize);
                windowCount = 0;
                ReadBytes(uint64_t { sector } * RawSectorSize, std::span(window).first(size_t { count } * RawSectorSize));
                windowFirst = sector;
                windowCount = count;
            }
            RawSector bytes;
            std::memcpy(bytes.data(), window.data() + size_t { sector - windowFirst } * RawSectorSize, RawSectorSize);
            return bytes;
        }

        void ReadBytes(uint64_t offset, std::span<unsigned char> bytes)
        {
            const auto length = uint64_t { geometry } * RawSectorSize;
            if (offset > length || bytes.size() > length - offset || bytes.size() > MAXDWORD) {
                throw std::out_of_range("Raw file read exceeds geometry");
            }
            if (bytes.empty()) {
                return;
            }
            LARGE_INTEGER position;
            position.QuadPart = static_cast<LONGLONG>(base + offset);
            if (!SetFilePointerEx(file.value, position, nullptr, FILE_BEGIN)) {
                WindowsError("Seek source image");
            }
            ReadExact(bytes.data(), static_cast<DWORD>(bytes.size()));
        }

    private:
        struct File
        {
            HANDLE value = INVALID_HANDLE_VALUE;
            ~File()
            {
                if (value != INVALID_HANDLE_VALUE) {
                    CloseHandle(value);
                }
            }
        } file;

        static void WindowsError(const char *operation)
        {
            throw std::system_error(static_cast<int>(GetLastError()), std::system_category(), operation);
        }

        std::string StampRecord(const std::string & expected, uint64_t offset, uint64_t length) const
        {
            BY_HANDLE_FILE_INFORMATION info;
            if (!GetFileInformationByHandle(file.value, &info)) {
                return {};
            }
            const auto join = [](DWORD high, DWORD low) {
                return std::to_string((uint64_t { high } << 32) | low);
            };
            return "KTIMAGE01 " + expected + " " + std::to_string(offset) + " " + std::to_string(length) + " "
                + join(info.nFileSizeHigh, info.nFileSizeLow) + " "
                + join(info.ftLastWriteTime.dwHighDateTime, info.ftLastWriteTime.dwLowDateTime) + " "
                + std::to_string(info.dwVolumeSerialNumber) + " " + join(info.nFileIndexHigh, info.nFileIndexLow)
                + "\n";
        }

        static std::string ReadStamp(const std::filesystem::path & stamp)
        {
            std::ifstream input(stamp, std::ios::binary);
            std::string text(256, '\0');
            input.read(text.data(), static_cast<std::streamsize>(text.size()));
            text.resize(static_cast<size_t>(input.gcount()));
            return text;
        }

        static void WriteStamp(const std::filesystem::path & stamp, const std::string & record)
        {
            std::error_code error;
            std::filesystem::create_directories(stamp.parent_path(), error);
            const std::filesystem::path pending(stamp.wstring() + L".pending");
            {
                std::ofstream output(pending, std::ios::binary | std::ios::trunc);
                output.write(record.data(), static_cast<std::streamsize>(record.size()));
                if (!output) {
                    output.close();
                    std::filesystem::remove(pending, error);
                    return;
                }
            }
            std::filesystem::rename(pending, stamp, error);
            if (error) {
                std::filesystem::remove(pending, error);
            }
        }

        void ReadExact(void *bytes, DWORD size)
        {
            DWORD received = 0;
            if (!ReadFile(file.value, bytes, size, &received, nullptr)) {
                WindowsError("Read source image");
            }
            if (received != size) {
                throw std::runtime_error("Short source-image read");
            }
        }

        static constexpr uint32_t WindowSectors = 32;
        uint32_t geometry = 0;
        uint64_t base = 0;
        std::string sha256;
        std::vector<unsigned char> window;
        uint32_t windowFirst = 0, windowCount = 0;
    };
} // namespace Ketchup
