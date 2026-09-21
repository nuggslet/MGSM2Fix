#pragma once

#include "ketchup_package.h"
#include "ketchup_cartridge_memory.h"

namespace Ketchup::CartridgeHost
{
#if defined(_MSC_VER) && defined(_M_IX86)
    // These private entries pass ECX/EDX registers but leave the third argument to the caller.
    inline int PeekCallerClean(
        uintptr_t entry, CartridgeMemory::Reader *reader, uint32_t byteCount, const unsigned char **output)
    {
        int result;
        __asm
        {
            mov ecx, reader
            mov edx, byteCount
            push output
            call entry
            add esp, 4
            mov result, eax
        }
        return result;
    }
#endif

    struct Prepared
    {
        std::vector<unsigned char> image;
        std::string report;
        size_t sourceSize;
    };

    template<class Prepare, class Reject>
    auto TryPrepare(Prepare prepare, Reject reject) -> decltype(prepare())
    {
        try {
            return prepare();
        }
        catch (const nlohmann::json::exception & error) {
            reject(error.what());
        }
        catch (const std::runtime_error & error) {
            reject(error.what());
        }
        catch (const std::logic_error & error) {
            reject(error.what());
        }
        catch (const std::bad_alloc & error) {
            reject(error.what());
        }
        return {};
    }

    template<class Prepare, class Create, class Reject, class Report>
    void *Construct(
        const unsigned char *source, uint32_t size, Prepare prepare, Create create, Reject reject, Report report)
    {
        auto prepared = TryPrepare(prepare, reject);
        // Only use at verified copy-owning constructors; never retry a failed native creation.
        auto *machine = prepared ? create(prepared->image.data(), static_cast<uint32_t>(prepared->image.size()))
                                 : create(source, size);
        if (prepared) {
            report(machine, *prepared);
        }
        return machine;
    }

    template<class Prepare, class Load, class Reject, class Report>
    auto LoadArchive(size_t originalSize, Prepare prepare, Load load, Reject reject, Report report)
    {
        std::optional<Prepared> prepared;
        std::optional<CartridgeMemory::Binding> binding;
        TryPrepare(
            [&] {
                prepare(prepared, binding);
                return true;
            },
            reject);
        const auto result = load(binding ? prepared->image.size() : originalSize);
        if (binding) {
            report(static_cast<bool>(result) && binding->Consumed(), *prepared);
        }
        return result;
    }
} // namespace Ketchup::CartridgeHost
