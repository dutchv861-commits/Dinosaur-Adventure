#pragma once

#include <cstdint>

namespace dino {

// Native Win32 BI_RGB 32-bit pixel format: 0x00RRGGBB
constexpr inline uint32_t RGB32(uint8_t r, uint8_t g, uint8_t b) noexcept {
    return (static_cast<uint32_t>(r) << 16) | (static_cast<uint32_t>(g) << 8) | static_cast<uint32_t>(b);
}

constexpr inline uint32_t LerpColor(uint32_t c0, uint32_t c1, int t256) noexcept {
    int r0 = (c0 >> 16) & 0xFF, g0 = (c0 >> 8) & 0xFF, b0 = c0 & 0xFF;
    int r1 = (c1 >> 16) & 0xFF, g1 = (c1 >> 8) & 0xFF, b1 = c1 & 0xFF;
    int r = r0 + (((r1 - r0) * t256) >> 8);
    int g = g0 + (((g1 - g0) * t256) >> 8);
    int b = b0 + (((b1 - b0) * t256) >> 8);
    return RGB32(static_cast<uint8_t>(r), static_cast<uint8_t>(g), static_cast<uint8_t>(b));
}

// Fast 50/50 alpha blend (bit-shift only, zero multiply!)
constexpr inline uint32_t BlendHalf(uint32_t dst, uint32_t src) noexcept {
    return ((dst & 0x00FEFEFEu) >> 1) + ((src & 0x00FEFEFEu) >> 1);
}

// Fast 25% src over 75% dst tint (used for translucent water overlay)
constexpr inline uint32_t BlendWater(uint32_t dst, uint32_t src) noexcept {
    uint32_t half = BlendHalf(dst, src);
    return BlendHalf(dst, half);
}

struct ThemePalette {
    uint32_t skyTop;
    uint32_t skyBot;
    uint32_t hillFar;
    uint32_t solidMain;
    uint32_t solidLight;
    uint32_t solidDark;
    uint32_t grassTop;
    uint32_t grassEdge;
    uint32_t brickMain;
    uint32_t brickMortar;
    uint32_t waterSurface;
    uint32_t waterDeep;
    uint32_t woodMain;
    uint32_t woodDark;
};

// 5 distinct visual worlds matching Section 6.1
constexpr ThemePalette kThemes[5] = {
    // 0: Green Meadow
    {
        RGB32(82, 168, 245), RGB32(190, 232, 255), RGB32(118, 196, 164),
        RGB32(138, 92, 58),  RGB32(168, 118, 78),  RGB32(92, 58, 36),
        RGB32(74, 196, 78),  RGB32(42, 144, 52),
        RGB32(196, 94, 56),  RGB32(114, 48, 28),
        RGB32(64, 186, 245), RGB32(28, 116, 192),
        RGB32(196, 142, 74), RGB32(124, 82, 36)
    },
    // 1: Shallow Waterway
    {
        RGB32(52, 182, 224), RGB32(198, 246, 248), RGB32(84, 186, 198),
        RGB32(194, 154, 114),RGB32(224, 188, 146), RGB32(136, 98, 68),
        RGB32(84, 214, 162), RGB32(46, 158, 118),
        RGB32(216, 122, 92), RGB32(134, 68, 48),
        RGB32(48, 206, 248), RGB32(18, 108, 178),
        RGB32(178, 126, 72), RGB32(112, 74, 38)
    },
    // 2: Inverted Corridor
    {
        RGB32(36, 32, 76),   RGB32(82, 72, 138),   RGB32(58, 52, 104),
        RGB32(126, 124, 152),RGB32(164, 162, 192), RGB32(78, 76, 102),
        RGB32(136, 196, 232),RGB32(84, 136, 184),
        RGB32(144, 96, 168), RGB32(84, 52, 104),
        RGB32(74, 168, 224), RGB32(34, 88, 152),
        RGB32(162, 146, 186),RGB32(98, 86, 122)
    },
    // 3: Tidal Mine
    {
        RGB32(28, 38, 52),   RGB32(62, 82, 102),   RGB32(42, 58, 74),
        RGB32(102, 96, 92),  RGB32(138, 130, 122), RGB32(62, 58, 56),
        RGB32(116, 168, 148),RGB32(68, 118, 102),
        RGB32(174, 112, 68), RGB32(104, 62, 34),
        RGB32(46, 184, 196), RGB32(20, 96, 118),
        RGB32(176, 124, 64), RGB32(108, 70, 32)
    },
    // 4: Final Tower
    {
        RGB32(68, 24, 54),   RGB32(184, 82, 76),   RGB32(112, 44, 66),
        RGB32(84, 78, 96),   RGB32(132, 122, 146), RGB32(48, 42, 58),
        RGB32(236, 192, 78), RGB32(168, 122, 36),
        RGB32(198, 138, 62), RGB32(118, 72, 28),
        RGB32(68, 202, 248), RGB32(28, 104, 174),
        RGB32(214, 168, 84), RGB32(134, 94, 42)
    }
};

// Unified High-Contrast Hazard Palette (LR-15: instantly readable even in grayscale!)
namespace HazardCol {
    constexpr uint32_t OUTLINE = RGB32(16, 12, 18);   // Near-black silhouette
    constexpr uint32_t FILL    = RGB32(242, 52, 42);  // Vibrant warning crimson-red
    constexpr uint32_t GLINT   = RGB32(255, 250, 232);// Pure bright specular tip
    constexpr uint32_t STRIPE  = RGB32(255, 206, 42); // Caution amber
}

// Dinosaur role palettes (Classic Green, Diver Aqua, AntiGrav Amethyst)
struct DinoPalette {
    uint32_t outline;
    uint32_t body;
    uint32_t highlight;
    uint32_t belly;
    uint32_t spike;
    uint32_t accent; // Cap / Goggles / Crystal Crown
    uint32_t eyeW;
    uint32_t pupil;
};

constexpr DinoPalette kDinoPalettes[3] = {
    // 0: Classic Dino (Emerald Green + Orange Spikes + Red Cap)
    {
        RGB32(18, 36, 20),  RGB32(68, 198, 78),  RGB32(126, 236, 118),
        RGB32(246, 240, 196), RGB32(252, 148, 38), RGB32(234, 48, 48),
        RGB32(255, 255, 255), RGB32(20, 24, 34)
    },
    // 1: Diver Dino (Ocean Aqua + Bright Teal + Sunny Yellow Goggles/Snorkel)
    {
        RGB32(14, 32, 48),  RGB32(46, 176, 234), RGB32(118, 224, 255),
        RGB32(216, 248, 255), RGB32(255, 214, 52), RGB32(255, 226, 68),
        RGB32(255, 255, 255), RGB32(16, 26, 44)
    },
    // 2: AntiGrav Dino (Royal Amethyst + Lavender Belly + Glowing Cyan Spikes/Crown)
    {
        RGB32(26, 14, 44),  RGB32(154, 82, 234), RGB32(204, 148, 255),
        RGB32(242, 226, 255), RGB32(58, 244, 255), RGB32(82, 252, 255),
        RGB32(255, 255, 255), RGB32(26, 14, 48)
    }
};

} // namespace dino
