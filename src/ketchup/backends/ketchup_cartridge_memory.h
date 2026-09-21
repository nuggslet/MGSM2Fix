#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <stdexcept>

namespace Ketchup::CartridgeMemory
{
    struct Reader
    {
        int (*pull)(void *, const unsigned char **);
        uintptr_t close, reset;
        void *state;
        const unsigned char *buffer;
        size_t capacity, available;
        uint32_t offset;
#ifdef _WIN64
        uint32_t reserved;
#endif
        const unsigned char *block;
        size_t remaining;
        uint32_t blockOffset, position;
    };

#ifdef _WIN64
    static_assert(sizeof(Reader) == 88 && offsetof(Reader, buffer) == 32 && offsetof(Reader, available) == 48
        && offsetof(Reader, block) == 64 && offsetof(Reader, position) == 84);
#else
    static_assert(sizeof(Reader) == 48 && offsetof(Reader, buffer) == 16 && offsetof(Reader, available) == 24
        && offsetof(Reader, block) == 32 && offsetof(Reader, position) == 44);
#endif

    // The native archive keeps its reader in its eighth pointer-sized slot.
    inline Reader *& ArchiveReader(void *archive)
    {
        return static_cast<Reader **>(archive)[7];
    }

    inline constexpr size_t INesHeaderSize = 16;

    // Header bytes 4 and 5 count 16 KiB PRG and 8 KiB CHR banks.
    inline size_t INesSize(const unsigned char *header)
    {
        return INesHeaderSize + size_t { header[4] } * 0x4000 + size_t { header[5] } * 0x2000;
    }

    class Binding
    {
    public:
        Binding(Reader *& slot, std::span<const unsigned char> image, size_t sourceSize)
            : slot(slot), original(slot), replacement {}
        {
            if (!original || original->position || !sourceSize || image.size() < sourceSize
                || image.size() > std::numeric_limits<uint32_t>::max()
                || sourceSize > std::numeric_limits<uint32_t>::max() || original->available > sourceSize
                || original->remaining < sourceSize - original->available
                || (original->available
                    && (!original->buffer || original->offset > original->capacity
                        || original->available > original->capacity - original->offset))
                || (original->remaining
                    && (!original->block
                        || original->remaining > std::numeric_limits<uint32_t>::max() - original->blockOffset))) {
                throw std::invalid_argument("Cartridge archive reader does not match a complete unconsumed source");
            }
            replacement.pull = End;
            replacement.buffer = image.data();
            replacement.capacity = replacement.available = image.size();
            const auto buffered = (std::min)(sourceSize, original->available);
            const auto blocked = sourceSize - buffered;
            original->available -= buffered;
            original->offset += static_cast<uint32_t>(buffered);
            original->remaining -= blocked;
            original->blockOffset += static_cast<uint32_t>(blocked);
            original->position = static_cast<uint32_t>(sourceSize);
            slot = &replacement;
        }

        ~Binding() { slot = original; }
        Binding(const Binding &) = delete;
        Binding & operator=(const Binding &) = delete;
        bool Consumed() const { return replacement.available == 0 && replacement.remaining == 0; }

    private:
        static int End(void *, const unsigned char **) { return 0; }
        Reader *& slot;
        Reader *original;
        Reader replacement;
    };
} // namespace Ketchup::CartridgeMemory
