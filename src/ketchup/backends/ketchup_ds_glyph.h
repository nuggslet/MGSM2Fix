#pragma once

#include "ketchup_ds_text.h"
#include "ketchup_native_bindings_dominus_glyph.h"
#include "safetyhook.hpp"

namespace Ketchup::DS
{
    struct DawnGlyph
    {
        using Draw = int16_t(__fastcall *)(uint16_t, int, int32_t *, int);
        unsigned char *image;
        const uint32_t *region;
        safetyhook::InlineHook reader;

        DawnGlyph(void *module, Draw callback) : image(static_cast<unsigned char *>(module))
        {
            const auto bindings = NativeBindings::Observe(
                reinterpret_cast<uintptr_t>(module), NativeBindings::Profiles::DominusGlyph::profile);
            const auto entry = bindings->Address(0x279F0);
            region = reinterpret_cast<const uint32_t *>(bindings->Address(0x96EC8C, sizeof(uint32_t)));
            auto hook = safetyhook::InlineHook::create(
                reinterpret_cast<void *>(entry), callback, safetyhook::InlineHook::StartDisabled);
            if (!hook) {
                throw std::runtime_error("Could not prepare Dawn literal glyph-reader hook");
            }
            reader = std::move(*hook);
        }

        int16_t DrawCharacter(uint16_t code, int style, int32_t *pixels, int forcedWidth)
        {
            return reader.fastcall<int16_t>(LiteralCharacter(code, *region), style, pixels, forcedWidth);
        }
    };
} // namespace Ketchup::DS
