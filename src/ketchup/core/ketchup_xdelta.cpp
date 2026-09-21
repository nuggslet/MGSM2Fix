#include "ketchup_delta.h"
#include "ketchup_copy_image.h"
#include <xdelta3.h>
#include <cerrno>
#include <cstddef>
#include <cstdlib>
#include <string>

namespace Ketchup
{
    namespace
    {
        struct AllocationBudget
        {
            union Header
            {
                std::max_align_t alignment;
                size_t size;
            };
            size_t used = 0;

            static void *Allocate(void *opaque, size_t items, usize_t size)
            {
                auto & budget = *static_cast<AllocationBudget *>(opaque);
                if (size > PatchByteLimit || (size && items > (PatchByteLimit - budget.used) / size)) {
                    return nullptr;
                }
                const auto count = items * static_cast<size_t>(size);
                auto *allocation = static_cast<Header *>(std::malloc(sizeof(Header) + count));
                if (!allocation) {
                    return nullptr;
                }
                allocation->size = count;
                budget.used += count;
                return allocation + 1;
            }

            static void Free(void *opaque, void *address)
            {
                if (!address) {
                    return;
                }
                auto & budget = *static_cast<AllocationBudget *>(opaque);
                auto *allocation = static_cast<Header *>(address) - 1;
                budget.used -= allocation->size;
                std::free(allocation);
            }
        };

        struct Decoder
        {
            AllocationBudget budget;
            xd3_stream stream {};
            ~Decoder()
            {
                xd3_abort_stream(&stream);
                xd3_free_stream(&stream);
            }
        };
        struct SourceCopies
        {
            struct Copy
            {
                uint64_t target, source, size;
                bool targetCopy;
            };
            std::vector<Copy> window;
            size_t count = 0;

            static int Observe(void *opaque, xoff_t target, xoff_t source, usize_t size, int targetCopy) noexcept
            {
                auto & copies = *static_cast<SourceCopies *>(opaque);
                if (++copies.count > PatchWriteLimit) {
                    return ENOMEM;
                }
                try {
                    copies.window.push_back({ target, source, size, targetCopy != 0 });
                }
                catch (const std::bad_alloc &) {
                    return ENOMEM;
                }
                return 0;
            }
        };

    } // namespace

    template<class Output>
    static void Decode(std::span<const unsigned char> bytes, const PatchSource & source,
        std::optional<uint64_t> expectedSize, uint64_t targetLimit, Output output, SourceCopies *copies = nullptr,
        DiscXdeltaChecksum checksum = DiscXdeltaChecksum::Strict)
    {
        constexpr std::array<unsigned char, 4> magic { 0xD6, 0xC3, 0xC4, 0 };
        if (bytes.size() < 5 || bytes.size() > PatchByteLimit
            || !std::equal(magic.begin(), magic.end(), bytes.begin())) {
            throw std::invalid_argument("Invalid xdelta3/VCDIFF header or patch size");
        }
        Decoder decoder;
        auto & stream = decoder.stream;
        const auto check = [&](int status) {
            if (!status) {
                return;
            }
            const auto message = stream.msg ? stream.msg : "unspecified decoder error";
            if (status == ENOMEM) {
                throw std::out_of_range("xdelta allocation budget exceeded: " + std::string(message));
            }
            throw std::invalid_argument("xdelta decode failed: " + std::string(message));
        };
        xd3_config config {};
        xd3_init_config(&config, XD3_FLUSH | (checksum == DiscXdeltaChecksum::WashedPsx ? XD3_ADLER32_NOVER : 0));
        config.alloc = AllocationBudget::Allocate;
        config.freef = AllocationBudget::Free;
        config.opaque = &decoder.budget;
        check(xd3_config_stream(&stream, &config));
        if (copies) {
            stream.source_copy = SourceCopies::Observe;
            stream.source_copy_opaque = copies;
        }
        std::array<unsigned char, DeltaBufferSize> sourceBlock {};
        xd3_source nativeSource {};
        nativeSource.blksize = sourceBlock.size();
        nativeSource.max_winsize = source.size;
        nativeSource.curblk = sourceBlock.data();
        nativeSource.onblk = static_cast<usize_t>((std::min)(uint64_t { sourceBlock.size() }, source.size));
        source.Read(0, std::span(sourceBlock).first(static_cast<size_t>(nativeSource.onblk)));
        check(xd3_set_source_and_size(&stream, &nativeSource, source.size));
        xd3_avail_input(&stream, bytes.data(), bytes.size());
        size_t windows = 0;
        uint64_t position = 0;
        for (;;) {
            const auto status = xd3_decode_input(&stream);
            switch (status) {
                case XD3_INPUT:
                    check(xd3_close_stream(&stream));
                    if (expectedSize && position != *expectedSize) {
                        throw std::invalid_argument("xdelta target size is unsupported by this backend");
                    }
                    return;
                case XD3_OUTPUT:
                    if (stream.avail_out > targetLimit - position) {
                        throw std::out_of_range("xdelta target exceeds the backend image limit");
                    }
                    if (expectedSize && (position > *expectedSize || stream.avail_out > *expectedSize - position)) {
                        throw std::invalid_argument("xdelta target size is unsupported by this backend");
                    }
                    output(position,
                        std::span<const unsigned char>(stream.next_out, static_cast<size_t>(stream.avail_out)));
                    position += stream.avail_out;
                    if (copies) {
                        copies->window.clear();
                    }
                    xd3_consume_output(&stream);
                    break;
                case XD3_GETSRCBLK:
                {
                    if (nativeSource.getblkno > source.size / sourceBlock.size()) {
                        throw std::out_of_range("xdelta source block exceeds its image");
                    }
                    const auto offset = nativeSource.getblkno * sourceBlock.size();
                    const auto count =
                        static_cast<size_t>((std::min)(uint64_t { sourceBlock.size() }, source.size - offset));
                    source.Read(offset, std::span(sourceBlock).first(count));
                    nativeSource.curblkno = nativeSource.getblkno;
                    nativeSource.onblk = count;
                    break;
                }
                case XD3_GOTHEADER:
                case XD3_WINSTART:
                    if (++windows > PatchWriteLimit) {
                        throw std::out_of_range("xdelta window-count budget exceeded");
                    }
                    break;
                case XD3_WINFINISH: break;
                default: check(status); throw std::logic_error("xdelta decoder returned an unexpected success state");
            }
        }
    }

    DecodedPatch DecodeXdelta(std::span<const unsigned char> bytes, const PatchSource & source,
        std::optional<uint64_t> expectedSize, uint64_t targetLimit)
    {
        DeltaTarget target(source, targetLimit);
        Decode(bytes, source, expectedSize, targetLimit,
            [&](uint64_t, std::span<const unsigned char> output) { target.Append(output); });
        return target.Finish();
    }

    CopyImage DecodeDiscXdelta(
        std::span<const unsigned char> bytes, const PatchSource & source, DiscXdeltaChecksum checksum)
    {
        CopyImage target(source.size);
        SourceCopies copies;
        Decode(
            bytes, source, {}, DeltaImageLimit,
            [&](uint64_t position, std::span<const unsigned char> output) {
                size_t at = 0;
                for (const auto & copy : copies.window) {
                    if (copy.target < position + at || copy.target > position + output.size()
                        || copy.size > position + output.size() - copy.target) {
                        throw std::logic_error("Invalid xdelta source-copy observation");
                    }
                    const auto begin = static_cast<size_t>(copy.target - position);
                    target.AppendLiteral(output.subspan(at, begin - at));
                    if (copy.size < 32 || (copy.targetCopy && !target.TryAppendTarget(copy.source, copy.size))) {
                        target.AppendLiteral(output.subspan(begin, static_cast<size_t>(copy.size)));
                    } else if (!copy.targetCopy) {
                        target.AppendSource(copy.source, copy.size);
                    }
                    at = begin + static_cast<size_t>(copy.size);
                }
                target.AppendLiteral(output.subspan(at));
            },
            &copies, checksum);
        return target;
    }
} // namespace Ketchup
