#pragma once

#include "ketchup_ds_bundle.h"
#include "ketchup_native_file.h"
#include <memory>

namespace Ketchup::DS
{
    struct Route
    {
        std::string_view dataRequest, indexRequest;
        const char *dataPath, *indexPath;
        const char *messagePath = nullptr;
    };

    inline std::optional<std::array<uintptr_t, 6>> Redirect(
        uint32_t operation, const uintptr_t *arguments, std::span<const Route> routes)
    {
        if (operation < 4 || operation > 7 || !arguments || !arguments[0]) {
            return {};
        }
        const std::string_view path(reinterpret_cast<const char *>(arguments[0]));
        const char *replacement = nullptr;
        for (const auto & route : routes) {
            if (path == route.dataRequest || path == route.indexRequest
                || (route.dataRequest == Titles[0].dataRequest && route.messagePath && path == MessageRequest)) {
                replacement = path == route.dataRequest ? route.dataPath
                    : path == route.indexRequest        ? route.indexPath
                                                        : route.messagePath;
                break;
            }
        }
        if (!replacement) {
            return {};
        }
        const size_t count = operation == 4 ? 5 : operation == 5 ? 4 : operation == 6 ? 3 : 6;
        std::array<uintptr_t, 6> redirected {};
        std::copy_n(arguments, count, redirected.begin());
        redirected[0] = reinterpret_cast<uintptr_t>(replacement);
        return redirected;
    }

    using NativeFile::NativePath;
    using NativeFile::ReadLock;
} // namespace Ketchup::DS
