#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <Windows.h>
#include <bcrypt.h>

#include <algorithm>
#include <array>
#include <limits>
#include <span>
#include <stdexcept>
#include <string>

#pragma comment(lib, "bcrypt.lib")

namespace Ketchup
{
    inline std::string NormalizeSha256(std::string value)
    {
        if (value.size() != 64) {
            throw std::invalid_argument("An explicit 64-digit SHA-256 is required");
        }
        for (auto & digit : value) {
            if (digit >= 'A' && digit <= 'F') {
                digit += 'a' - 'A';
            }
            if (!((digit >= '0' && digit <= '9') || (digit >= 'a' && digit <= 'f'))) {
                throw std::invalid_argument("Invalid SHA-256");
            }
        }
        return value;
    }

    class Sha256Hasher
    {
    public:
        Sha256Hasher()
        {
            Check(BCryptOpenAlgorithmProvider(&algorithm.value, BCRYPT_SHA256_ALGORITHM, nullptr, 0));
            Check(BCryptCreateHash(algorithm.value, &hash.value, nullptr, 0, nullptr, 0, 0));
        }
        Sha256Hasher(const Sha256Hasher &) = delete;
        Sha256Hasher & operator=(const Sha256Hasher &) = delete;

        void Update(std::span<const unsigned char> bytes)
        {
            while (!bytes.empty()) {
                const auto count =
                    static_cast<ULONG>((std::min)(bytes.size(), size_t { (std::numeric_limits<ULONG>::max)() }));
                // CNG's input parameter is mutable-qualified but is not modified.
                Check(BCryptHashData(hash.value, const_cast<unsigned char *>(bytes.data()), count, 0));
                bytes = bytes.subspan(count);
            }
        }

        std::string Finish()
        {
            std::array<unsigned char, 32> digest;
            Check(BCryptFinishHash(hash.value, digest.data(), static_cast<ULONG>(digest.size()), 0));
            constexpr char hex[] = "0123456789abcdef";
            std::string result;
            result.reserve(64);
            for (const auto byte : digest) {
                result += hex[byte >> 4];
                result += hex[byte & 15];
            }
            return result;
        }

    private:
        static void Check(NTSTATUS status)
        {
            if (status < 0) {
                throw std::runtime_error("SHA-256 provider failed: NTSTATUS " + std::to_string(status));
            }
        }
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
        struct Hash
        {
            BCRYPT_HASH_HANDLE value = nullptr;
            ~Hash()
            {
                if (value) {
                    BCryptDestroyHash(value);
                }
            }
        } hash;
    };

    inline std::string Sha256Of(std::span<const unsigned char> bytes)
    {
        Sha256Hasher hash;
        hash.Update(bytes);
        return hash.Finish();
    }
} // namespace Ketchup
