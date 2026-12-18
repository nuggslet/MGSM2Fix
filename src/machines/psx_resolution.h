#pragma once

#include <algorithm>
#include <cstdint>

// The size the PlayStation picture is drawn at. The emulator draws in PSX
// units normalised separately across and down, so the picture can be wider
// than the console's own shape.
namespace PSXResolution
{
    struct Size
    {
        int Width = 0;
        int Height = 0;
    };

    struct Ratio
    {
        int64_t Num = 1;
        int64_t Den = 1;
    };

    inline constexpr Size OriginalLimit { 3072, 2048 };
    inline constexpr int MaximumHeight = 8192;
    inline constexpr int MaximumWidth = 16384;

    // How much wider than 4:3 the widescreen picture is shown; the GTE hooks
    // squeeze the scene by the inverse so it fills the screen undistorted.
    inline Ratio Stretch(bool widescreen, unsigned mode, unsigned scaleX, unsigned scaleY)
    {
        if (!widescreen) return {};

        Ratio ratio {};
        switch (mode)
        {
            case 3:
                if (scaleX && scaleY) ratio = { scaleX, scaleY };
                break;
            case 7:
                ratio = { 4, 3 };
                break;
            default: break;
        }

        return ratio.Num > ratio.Den ? ratio : Ratio {};
    }

    // The largest picture to allocate for: never smaller than the game's own.
    inline Size Limit(int height, Ratio stretch)
    {
        const int64_t h = std::clamp<int64_t>(height, OriginalLimit.Height, MaximumHeight);
        const int64_t den = OriginalLimit.Height * stretch.Den;
        const int64_t w = (h * OriginalLimit.Width * stretch.Num + den - 1) / den;
        return { static_cast<int>(std::clamp<int64_t>(w, OriginalLimit.Width, MaximumWidth)), static_cast<int>(h) };
    }

    // The game's own sizing (keep the console's shape, shrink to fit the
    // limit), widened by the widescreen stretch.
    inline Size Fit(int psxWidth, int psxHeight, int height, Ratio stretch, Size limit)
    {
        if (psxWidth <= 0 || psxHeight <= 0 || height <= 0) return { psxWidth, psxHeight };

        int64_t h = std::min<int64_t>(height, limit.Height);
        int64_t w = h * psxWidth * stretch.Num / (psxHeight * stretch.Den);
        if (w > limit.Width) {
            w = limit.Width;
            h = w * psxHeight * stretch.Den / (psxWidth * stretch.Num);
        }

        return { static_cast<int>(w), static_cast<int>(h) };
    }
}
