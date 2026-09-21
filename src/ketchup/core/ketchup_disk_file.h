#pragma once

#include <algorithm>
#include <cstdint>
#include <cstddef>
#include <stdexcept>
#include <string>
#include <string_view>

namespace Ketchup::DiskFile
{
    template<class Word>
    struct BasicString
    {
        union
        {
            char inlineBytes[16];
            const char *large;
        } storage;
        Word size, capacity;

        std::string_view View() const
        {
            if (size > 32768 || size > capacity || (capacity >= 16 && !storage.large)) {
                throw std::invalid_argument("Invalid native disk filename");
            }
            return { capacity >= 16 ? storage.large : storage.inlineBytes, size };
        }
    };
    using String = BasicString<uint32_t>;
    using NativeString = BasicString<size_t>;
    static_assert(sizeof(String) == 24 && offsetof(String, size) == 16 && offsetof(String, capacity) == 20);
    static_assert(sizeof(NativeString) == 16 + 2 * sizeof(size_t));

#ifndef _WIN64
    struct Request
    {
        uint32_t owner;
        String filename;
        unsigned char fields[88];
    };
    static_assert(sizeof(Request) == 116 && offsetof(Request, filename) == 4);
#endif

    class Redirect
    {
    public:
        Redirect(String & slot, const std::string & path) : slot(slot), original(slot)
        {
            if (path.empty() || path.size() > 32768) {
                throw std::invalid_argument("Invalid prepared disk filename");
            }
            slot = {};
            slot.storage.large = path.c_str();
            slot.size = static_cast<uint32_t>(path.size());
            slot.capacity = (std::max)(uint32_t { 16 }, slot.size);
        }
        ~Redirect() { slot = original; }
        Redirect(const Redirect &) = delete;
        Redirect & operator=(const Redirect &) = delete;

    private:
        String & slot;
        String original;
    };
} // namespace Ketchup::DiskFile
