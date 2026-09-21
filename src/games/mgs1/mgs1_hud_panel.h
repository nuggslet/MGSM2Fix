#pragma once

#include "mgs1_hud_common.h"
#include "mgs1_hud_bar.h"

namespace MGS1HUDPanel
{
    using Part = MGS1HUDCommon::Part;

    inline int DescriptionY(unsigned height)
    {
        return static_cast<int>(height) - 152;
    }

    struct Tracker
    {
        unsigned Stage = 0;
        unsigned Sprites = 0;
        unsigned MagazineMarkers = 0;
        unsigned MagazineSize = 0;
        int Left = 0;
        int Top = 216;
        int Anchor = -1;
        int MenuAnchor = -1;
        bool Failed = false;
        bool Icon = false;
        bool MenuIcon = false;
        bool SelectedEmpty = false;
        bool EmptyLabel = false;
        unsigned LabelGlyphs = 0;
        int LabelEdge = 0;
        bool Text = false;
        bool Details = false;
        unsigned StatusBanners = 0;
        int NumberStart = 0;
        int NumberNext = 0;
        int NumberY = -1;
        uint32_t NumberColor = 0;
        bool QuantitySlash = false;
        unsigned DetailGlyphs = 0;
        int DetailEdge = 0;
        bool Departing = false;
        unsigned Height = 256;

        bool CompleteText() const
        {
            return Text && LabelGlyphs && (NumberY != Top + 11 || (QuantitySlash && NumberNext == NumberStart - 6))
                && (NumberY != Top + 12 || (DetailGlyphs && DetailEdge == Left + 4));
        }

        void Reset()
        {
            *this = {};
            Failed = true;
        }

        Part AcceptWord(uint32_t word, unsigned position, const uint32_t *fifo, uint32_t top, uint32_t bottom,
            uint32_t offset, int origin)
        {
            Failed = false;
            const unsigned height = MGS1HUDCommon::FramebufferHeight(bottom, origin);
            if (position >= 16 || (top & 0xFFFFF) != static_cast<unsigned>(origin) || !height
                || (Stage && Height != height) || (offset & 0x3FFFFF) != static_cast<unsigned>(origin)) {
                Reset();
                return Part::None;
            }
            if (Height != height) {
                MenuAnchor = -1;
            }
            Height = height;
            const unsigned command = (position ? fifo[0] : word) >> 24;
            const unsigned length = command == 0x64 ? 4 : command == 0x60 || command == 0x62 ? 3 : 1;
            if (position + 1 != length) {
                return Part::None;
            }
            std::array<uint32_t, 4> packet {};
            std::copy_n(fifo, position, packet.begin());
            packet[position] = word;
            return Accept(packet, origin);
        }

        Part Accept(const std::array<uint32_t, 4> & packet, int origin = 0)
        {
            Failed = false;
            const auto xy = MGS1HUDCommon::XY;
            if (!Stage) {
                const int left = static_cast<int16_t>(packet[1]) - 14;
                const int top = static_cast<int16_t>(packet[1] >> 16) - 1;
                const int bottomY = static_cast<int>(Height) - 40;
                const bool bottom = top == bottomY && left >= -51 && left <= 320;
                const bool column = (left == 12 || left == 256) && top >= std::max(0, bottomY - 220) && top <= bottomY;
                const bool selectedEmpty = packet[0] == 0x62800000u && (left == 12 || left == 256) && top == bottomY;
                if ((!bottom && !column) || packet[2] != 0x00130023u || (packet[0] != 0x62000000u && !selectedEmpty)) {
                    if (packet[0] != 0xE100041Fu && packet[0] != 0xE100061Fu) {
                        Reset();
                    }
                    return Part::None;
                }
                Anchor = left == 256 ? 320 : left == 12 ? 0 : MenuAnchor;
                Departing = left < 12 || left > 256;
                if (Departing) {
                    Anchor = left > 256 ? 320 : 0;
                }
                Left = left;
                Top = top;
                Sprites = 0;
                MagazineMarkers = 0;
                MagazineSize = 0;
                Icon = false;
                MenuIcon = false;
                SelectedEmpty = selectedEmpty;
                EmptyLabel = true;
                LabelGlyphs = 0;
                LabelEdge = left + 50;
                Text = true;
                Details = false;
                StatusBanners = 0;
                NumberStart = NumberNext = 0;
                NumberY = -1;
                NumberColor = 0;
                QuantitySlash = false;
                DetailGlyphs = 0;
                DetailEdge = 0;
                Stage = 1;
                return Part::Primitive;
            }
            bool valid = false;
            switch (Stage) {
                case 1:
                    valid = packet[0] == 0x60000000u && packet[1] == xy(Left, Top + 20) && packet[2] == 0x00090033u;
                    break;
                case 2:
                    valid = packet[0] == 0x60000000u && packet[1] == xy(Left + 49, Top + 1) && packet[2] == 0x00130002u;
                    break;
                case 3:
                    valid = packet[0] == 0x60000000u && packet[1] == xy(Left, Top) && packet[2] == 0x0014000Eu;
                    break;
                case 4:
                    valid = packet[0] == 0x60000000u && packet[1] == xy(Left + 4, Top) && packet[2] == 0x0001002Fu;
                    break;
                default:
                {
                    const bool description = Top == static_cast<int>(Height) - 40 && SelectedEmpty && Anchor >= 0
                        && packet[0] == 0x62000000u && packet[1] == xy(Anchor == 320 ? 34 : 76, DescriptionY(Height))
                        && packet[2] == 0x005000D2u;
                    if (packet[0] == 0xE100041Fu || packet[0] == 0xE100061Fu || packet[0] == 0xE3000000u + origin
                        || description) {
                        const bool textCard = CompleteText();
                        if (Departing && MenuAnchor != Anchor
                            && ((EmptyLabel && Sprites == 6) || (!Icon && textCard && MenuAnchor >= 0))) {
                            Anchor = MenuAnchor;
                            Departing = false;
                        }
                        if ((!MagazineMarkers || MagazineMarkers == MagazineSize) && Sprites
                            && (Icon || (!Departing && textCard))) {
                            MenuAnchor = !Departing
                                    && (MenuIcon || EmptyLabel
                                        || (!Icon && textCard
                                            && (Top < static_cast<int>(Height) - 40 || SelectedEmpty
                                                || MenuAnchor == Anchor)))
                                ? Anchor
                                : -1;
                            Stage = 0;
                            return Part::Complete;
                        }
                        Reset();
                        return Part::None;
                    }
                    const int x = static_cast<int16_t>(packet[1]);
                    const int y = static_cast<int16_t>(packet[1] >> 16);
                    const unsigned width = packet[3] & 0xFFFF;
                    const unsigned height = packet[3] >> 16;
                    const unsigned clut = packet[2] >> 16;
                    const bool menuIcon = clut == 0x783Du || clut == 0x787Du || clut == 0x78BDu || clut == 0x78FDu
                        || clut == 0x79FCu || clut == 0x79BCu || clut == 0x797Cu || clut == 0x793Cu || clut == 0x793Du;
                    const bool icon = clut == 0x783Cu || clut == 0x787Cu || menuIcon;
                    const bool crossingMenu = Departing && menuIcon && MenuAnchor != Anchor;
                    const bool weaponTexture = menuIcon || (Anchor == 320 && packet[2] == 0x787C9800u);
                    const int magazineDistance = Left + 46 - x;
                    const unsigned magazineSize = MagazineSize ? MagazineSize
                        : magazineDistance >= 0 && magazineDistance <= 75 && magazineDistance % 3 == 0
                        ? static_cast<unsigned>(magazineDistance / 3 + 1)
                        : 0;
                    const bool magazineMarker = Anchor == 320 && !SelectedEmpty && !Icon && magazineSize
                        && (MagazineSize || x < Left) && Sprites == MagazineMarkers && MagazineMarkers < magazineSize
                        && (packet[0] == 0x64808080u || packet[0] == 0x64202080u)
                        && packet[1]
                            == xy(Left + 46 - 3 * static_cast<int>(magazineSize - 1 - MagazineMarkers), Top + 20)
                        && (packet[2] == 0x7FFCE8D8u || packet[2] == 0x7FFCE8DCu) && packet[3] == 0x00090004u;
                    const bool stinger = weaponTexture && packet[3] == 0x000F0034u && packet[1] == xy(Left + 9, Top);
                    const bool raisedStinger =
                        menuIcon && packet[3] == 0x000F0034u && packet[1] == xy(Left + 9, Top - 1);
                    const bool nikita =
                        weaponTexture && packet[3] == 0x00130028u && packet[1] == xy(Left + 14, Top - 1);
                    const bool mineDetector = (menuIcon || (Anchor == 0 && packet[2] == 0x783C8000u))
                        && packet[3] == 0x000D0028u && packet[1] == xy(Left + 13, Top + 4);
                    const bool psg1 = weaponTexture && packet[3] == 0x000D0034u && packet[1] == xy(Left + 2, Top + 2);
                    const bool textCard = !Icon && CompleteText();
                    const bool crossingText = Departing && textCard && MenuAnchor >= 0 && MenuAnchor != Anchor;
                    const int textAnchor = crossingText ? MenuAnchor : Anchor;
                    const unsigned banner = packet[2] == 0x78FCC800u ? 1u : packet[2] == 0x78BCB000u ? 2u : 0u;
                    const bool statusBanner = (!Departing || crossingText) && (Icon || textCard)
                        && !(StatusBanners & banner) && packet[0] == 0x64808080u && packet[3] == 0x000B0038u
                        && packet[1] == xy(Left, Top + 4)
                        && ((banner == 1 && (MenuIcon || textAnchor == 0 || (textCard && textAnchor < 0)))
                            || (banner == 2 && (MenuIcon || Anchor == 320 || textCard)));
                    const int right = Left
                        + (clut == 0x7FFCu && y == Top + 22 && packet[3] == 0x00050006u ? 53
                                : stinger || raisedStinger                              ? 61
                                : nikita || psg1                                        ? 54
                                : mineDetector                                          ? 53
                                : statusBanner                                          ? 56
                                                                                        : 51);
                    valid = packet[0] >> 24 == 0x64 && Sprites < 64 && width && height
                        && x >= Left - (magazineMarker ? 29 : 0) && x + static_cast<int>(width) <= right
                        && y >= Top - (nikita || raisedStinger ? 1 : 0) && y + static_cast<int>(height) <= Top + 29
                        && (clut == 0x7FFCu || icon || statusBanner);
                    valid &= !Departing || crossingMenu || (crossingText && statusBanner) || clut == 0x7FFCu
                        || clut == (Anchor == 320 ? 0x787Cu : 0x783Cu);
                    if (MagazineMarkers && !Icon) {
                        valid &= MagazineMarkers < MagazineSize ? magazineMarker : packet[2] == 0x787C9800u;
                    }
                    // The nine-slot icon cache may be full. Recognize the card's font layout independently.
                    const unsigned uv = packet[2] & 0xFFFF;
                    const auto glyph = MGS1HUDCommon::MenuGlyph(packet[2]);
                    const bool smallFont = glyph.Character && packet[0] == 0x64808080u && packet[3] == 0x00050006u;
                    const int advance = glyph.Advance;
                    const int space = LabelEdge - x - advance;
                    const bool label = smallFont && y == Top + 22 && !Details && (LabelGlyphs || space == 0)
                        && MGS1HUDCommon::FontSpace(space);
                    bool number = clut == 0x7FFC && packet[3] == 0x00070006u
                        && (packet[0] == 0x64808080u || packet[0] == 0x64575757u || packet[0] == 0x64002080u)
                        && ((uv >= 0xE89C && uv <= 0xE8D2 && (uv - 0xE89C) % 6 == 0) || uv == 0xE8E0)
                        && (y == Top + 10 || y == Top + 11 || y == Top + 12);
                    if (number) {
                        if (NumberY < 0) {
                            NumberStart = NumberNext = x;
                            NumberY = y;
                            NumberColor = packet[0];
                            number = uv != 0xE8E0
                                && (y == Top + 11       ? x >= Left + 16 && (x - Left - 16) % 6 == 0
                                        : y == Top + 10 ? x == Left + 14
                                                        : x > Left + 4);
                        }
                        number &= NumberY == y && NumberColor == packet[0];
                        if (uv == 0xE8E0) {
                            number &= y == Top + 11 && !QuantitySlash && x == NumberStart - 6;
                            QuantitySlash = true;
                            NumberNext = Left + 4;
                        } else {
                            number &= x == NumberNext;
                            NumberNext = x + 6;
                        }
                    }
                    const int detailSpace = DetailEdge - x - advance;
                    const bool detail = smallFont && y == Top + 14 && NumberY == Top + 12
                        && (!DetailGlyphs ? x + advance == NumberStart : MGS1HUDCommon::FontSpace(detailSpace));
                    Text &= label || (LabelGlyphs && !StatusBanners && (number || detail)) || statusBanner;
                    if (detail) {
                        ++DetailGlyphs;
                        DetailEdge = x - glyph.Padding;
                    }
                    if (label) {
                        ++LabelGlyphs;
                        LabelEdge = x - glyph.Padding;
                    } else {
                        Details = true;
                    }
                    if (statusBanner) {
                        StatusBanners |= banner;
                    }
                    {
                        constexpr std::array<int, 6> positions { 44, 38, 32, 29, 18, 12 };
                        constexpr std::array<uint32_t, 6> textures { 0x7FFCED48u, 0x7FFCED18u, 0x7FFCED72u, 0x7FFCED30u,
                            0x7FFCED54u, 0x7FFCED4Eu };
                        EmptyLabel &= Sprites < positions.size() && packet[0] == 0x64808080u
                            && packet[1] == xy(Left + positions[Sprites], Top + 22) && packet[2] == textures[Sprites]
                            && packet[3] == 0x00050006u;
                    }
                    if (valid) {
                        if (crossingMenu || (crossingText && statusBanner)) {
                            Anchor = MenuAnchor;
                            Departing = false;
                        }
                        ++Sprites;
                        MagazineMarkers += magazineMarker;
                        if (magazineMarker) {
                            MagazineSize = magazineSize;
                        }
                        Icon |= icon;
                        MenuIcon |= menuIcon;
                        return Part::Primitive;
                    }
                    break;
                }
            }
            if (!valid) {
                Reset();
                return Part::None;
            }
            ++Stage;
            return Part::Primitive;
        }
    };

    struct DescriptionTracker
    {
        unsigned Stage = 0, Glyph = 0;
        int Anchor = -1;
        unsigned Height = 256;
        bool Failed = false;
        MGS1HUDBar::Tracker Life;
        bool PALIllustrationSeen = false;

        void Reset()
        {
            *this = {};
            Failed = true;
        }

        static bool Boundary(int anchor, uint32_t word, unsigned position, const uint32_t *fifo, unsigned height = 256)
        {
            return (anchor == 0 || anchor == 320) && position == 2 && fifo && word == 0x005000D2u
                && fifo[0] == 0x62000000u
                && fifo[1] == MGS1HUDCommon::XY(anchor == 320 ? 34 : 76, DescriptionY(height));
        }

        void Arm(int anchor)
        {
            *this = {};
            if (anchor != 0 && anchor != 320) {
                Reset();
                return;
            }
            Anchor = anchor;
            Stage = 1;
        }

        Part AcceptWord(uint32_t word, unsigned position, const uint32_t *fifo, uint32_t top, uint32_t bottom,
            uint32_t offset, int origin)
        {
            Failed = false;
            if (!Stage) {
                return Part::None;
            }
            const unsigned height = MGS1HUDCommon::FramebufferHeight(bottom, origin);
            if (position >= 16 || (top & 0xFFFFF) != static_cast<unsigned>(origin) || !height
                || (Stage > 1 && Height != height) || (offset & 0x3FFFFF) != static_cast<unsigned>(origin)) {
                Reset();
                return Part::None;
            }
            Height = height;
            const unsigned command = (position ? fifo[0] : word) >> 24;
            const unsigned length = command == 0x38  ? 8
                : command == 0x2A                    ? 5
                : command == 0x64                    ? 4
                : command == 0x60 || command == 0x62 ? 3
                                                     : 1;
            if (position + 1 != length) {
                return Part::None;
            }
            std::array<uint32_t, 8> packet {};
            std::copy_n(fifo, position, packet.begin());
            packet[position] = word;
            return Accept(packet, origin);
        }

        Part Accept(const std::array<uint32_t, 8> & packet, int origin = 0)
        {
            Failed = false;
            if (!Stage) {
                return Part::None;
            }
            const auto xy = MGS1HUDCommon::XY;
            const int left = Anchor == 320 ? 34 : 76;
            const int tabWidth = Anchor == 320 ? 40 : 32;
            const int descriptionY = DescriptionY(Height);
            bool valid = false;
            switch (Stage) {
                case 1:
                case 3:
                    valid = packet[0] == 0x62000000u && packet[1] == xy(left, descriptionY) && packet[2] == 0x005000D2u;
                    break;
                case 2:
                case 4:
                    valid = packet[0] == 0x2A000000u && packet[1] == xy(left, descriptionY - 9)
                        && packet[2] == xy(left + tabWidth, descriptionY - 9) && packet[3] == xy(left, descriptionY)
                        && packet[4] == xy(left + tabWidth + 10, descriptionY);
                    break;
                case 5: valid = packet[0] == 0xE100061Fu; break;
                case 6:
                {
                    if ((!Life.Stage && (packet[2] != 0x00070001u || static_cast<int16_t>(packet[1]) > left + 128))
                        || (Life.Stage == 5 && packet[0] != 0x387F8F10u)) {
                        Reset();
                        return Part::None;
                    }
                    const auto part = Life.Accept(packet, left, 24);
                    if (part == Part::None || (part == Part::Complete && Life.Identity != MGS1HUDBar::Kind::Life)) {
                        Reset();
                        return Part::None;
                    }
                    if (part == Part::Complete) {
                        ++Stage;
                    }
                    return Part::Primitive;
                }
                case 7:
                {
                    constexpr std::array<uint32_t, 6> weaponTextures { 0x7FFCED4Eu, 0x7FFCED54u, 0x7FFCED5Au,
                        0x7FFCED00u, 0x7FFCED18u, 0x7FFCED84u };
                    constexpr std::array<int, 6> weaponX { 32, 26, 20, 14, 8, 2 };
                    constexpr std::array<uint32_t, 5> itemTextures { 0x7FFCED5Au, 0x7FFCED30u, 0x7FFCED78u, 0x7FFCED60u,
                        0x7FFCED18u };
                    constexpr std::array<int, 5> itemX { 24, 21, 14, 8, 2 };
                    const std::span<const uint32_t> textures = Anchor == 320 ? std::span<const uint32_t>(weaponTextures)
                                                                             : std::span<const uint32_t>(itemTextures);
                    const std::span<const int> positions =
                        Anchor == 320 ? std::span<const int>(weaponX) : std::span<const int>(itemX);
                    valid = Glyph < textures.size() && packet[0] == 0x64808080u
                        && packet[1] == xy(left + positions[Glyph], descriptionY - 7) && packet[2] == textures[Glyph]
                        && packet[3] == 0x00050006u;
                    if (valid && ++Glyph < textures.size()) {
                        return Part::Primitive;
                    }
                    break;
                }
                case 8:
                    valid = packet[0] == 0x64808080u && packet[1] == xy(left + 10, descriptionY)
                        && packet[2] == 0x7FBC0000u && packet[3] == 0x005000C8u;
                    break;
                case 9:
                    if (Anchor == 0 && !PALIllustrationSeen && packet[0] == 0x64808080u
                        && packet[1] == xy(230, descriptionY + 12) && packet[2] == 0x543C5100u
                        && packet[3] == 0x001E0030u) {
                        PALIllustrationSeen = true;
                        return Part::Primitive;
                    }
                    valid = packet[0] == 0xE3000000u + origin;
                    break;
                case 10: valid = packet[0] == 0xE4000000u + MGS1HUDCommon::FramebufferBottom(Height, origin); break;
                case 11: valid = packet[0] == 0xE5000000u + origin; break;
            }
            if (!valid) {
                Reset();
                return Part::None;
            }
            const bool primitive = Stage <= 4 || Stage == 7 || Stage == 8;
            if (++Stage == 12) {
                *this = {};
                return Part::Complete;
            }
            return primitive ? Part::Primitive : Part::None;
        }
    };
} // namespace MGS1HUDPanel
