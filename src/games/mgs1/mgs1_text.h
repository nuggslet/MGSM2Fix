#pragma once

#include <filesystem>
#include <optional>
#include <span>
#include <string>

struct M2_EmuR3000;

// Runs a package's "mgs1_text" section (see ketchup_mgs1_text.h) while an Integral or VR-DISK game runs.
namespace MGS1TextMods
{
    void BeginGame(std::span<const std::filesystem::path> folders, unsigned title, const std::string & version);
    void EndGame();
    // The text language the running mod selects (true for English), if it selects one.
    std::optional<bool> TextTrack();
    // Called as the game registers each HD font file; applies the resident glyph bank once both fit.
    void RegisterFont(unsigned type, size_t bytes);
    // At the guest's low-resolution glyph calls, points the rasterizer at a custom glyph.
    void PrepareGuestGlyph(M2_EmuR3000 *cpu, unsigned address);
    // Guest callback after the HD half-width draw and measure calls.
    int HDAdvance(M2_EmuR3000 *cpu, int cycle, unsigned int address);
} // namespace MGS1TextMods
