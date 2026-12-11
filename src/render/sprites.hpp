#pragma once

#include "core/types.hpp"
#include "math/math_util.hpp"
#include "render/palette.hpp"
#include "world/tile.hpp"
#include <cstdint>

namespace dino {

// Pre-baked 16x16 static tile atlas (~38 KB static, 38 tiles).
// Re-baked only when level theme changes (< 0.1 ms, zero heap allocation).
struct TileAtlas {
    uint32_t pixels[TILE_COUNT][TILE_SIZE * TILE_SIZE];
    uint8_t  bakedTheme = 0xFF;

    void Bake(uint8_t themeId) noexcept {
        if (themeId >= 5) themeId = 0;
        if (bakedTheme == themeId) return;
        bakedTheme = themeId;

        const ThemePalette& pal = kThemes[themeId];

        // Zero-fill all tiles (0x00000000 = transparent sentinel for overlay tiles; opaque tiles set alpha 0xFF)
        for (int t = 0; t < TILE_COUNT; ++t) {
            for (int i = 0; i < 256; ++i) pixels[t][i] = 0u;
        }

        auto put = [&](TileId t, int x, int y, uint32_t col) {
            pixels[t][y * 16 + x] = col | 0xFF000000u;
        };

        // 1. TILE_SOLID: Chiseled stone/earth block
        for (int y = 0; y < 16; ++y) {
            for (int x = 0; x < 16; ++x) {
                uint32_t c = pal.solidMain;
                if (x == 0 || y == 0) c = pal.solidLight;
                else if (x == 15 || y == 15) c = pal.solidDark;
                else if (((x + y * 3) & 7) == 0) c = pal.solidDark;
                else if (((x * 5 + y) & 11) == 0) c = pal.solidLight;
                put(TILE_SOLID, x, y, c);
            }
        }

        // 2. TILE_GRASS: Earth with lush tufted top overhang
        for (int y = 0; y < 16; ++y) {
            for (int x = 0; x < 16; ++x) {
                uint32_t c = pal.solidMain;
                if (y < 4 || (y == 4 && ((x & 3) != 2))) {
                    c = (y < 2) ? pal.grassTop : pal.grassEdge;
                } else {
                    if (x == 0) c = pal.solidLight;
                    else if (x == 15 || y == 15) c = pal.solidDark;
                    else if (((x * 3 + y * 7) & 15) == 0) c = pal.solidDark;
                }
                put(TILE_GRASS, x, y, c);
            }
        }

        // 3. TILE_ONEWAY: Crisp wooden plank bridge (top 5 pixels solid visual)
        for (int y = 0; y < 6; ++y) {
            for (int x = 0; x < 16; ++x) {
                uint32_t c = (y == 0) ? pal.solidLight : ((y == 4 || y == 5) ? pal.woodDark : pal.woodMain);
                if (y == 5 && (x == 2 || x == 13)) c = pal.woodDark;
                else if (y == 5) continue; // Little decorative under-pegs
                if (x == 0 || x == 7 || x == 8 || x == 15) c = pal.woodDark;
                put(TILE_ONEWAY, x, y, c);
            }
        }

        // 4. TILE_BRICK: Classic Mario-style masonry brick
        for (int y = 0; y < 16; ++y) {
            for (int x = 0; x < 16; ++x) {
                bool mortar = (y == 0 || y == 7 || y == 8 || y == 15);
                if (y < 8 && (x == 0 || x == 8)) mortar = true;
                if (y >= 8 && (x == 4 || x == 12)) mortar = true;
                uint32_t c = mortar ? pal.brickMortar : pal.brickMain;
                if (!mortar && (y == 1 || y == 9)) c = LerpColor(pal.brickMain, RGB32(255, 235, 200), 75);
                put(TILE_BRICK, x, y, c);
            }
        }

        // 5. TILE_QBLOCK: Golden Question Block '?'
        for (int y = 0; y < 16; ++y) {
            for (int x = 0; x < 16; ++x) {
                uint32_t c = RGB32(246, 188, 42);
                if (x == 0 || y == 0 || x == 15 || y == 15) c = RGB32(118, 68, 18);
                else if (x == 1 || y == 1) c = RGB32(255, 236, 134);
                else if (x == 14 || y == 14) c = RGB32(188, 122, 24);
                // Bolts in corners
                if ((x == 2 || x == 13) && (y == 2 || y == 13)) c = RGB32(118, 68, 18);
                put(TILE_QBLOCK, x, y, c);
            }
        }
        // Draw crisp '?' glyph centered inside QBlock
        static const char* qGlyph[8] = {
            ".####.",
            "##..##",
            "....##",
            "..###.",
            "..##..",
            "......",
            "..##..",
            "..##.."
        };
        for (int gy = 0; gy < 8; ++gy) {
            for (int gx = 0; gx < 6; ++gx) {
                if (qGlyph[gy][gx] == '#') {
                    put(TILE_QBLOCK, gx + 6, gy + 5, RGB32(118, 68, 18)); // Shadow
                    put(TILE_QBLOCK, gx + 5, gy + 4, RGB32(255, 252, 236)); // Bright white '?'
                }
            }
        }

        // 6. TILE_WATER_GRATE: Steel diver bars (transparent water gaps between bars!)
        for (int y = 0; y < 16; ++y) {
            for (int x = 0; x < 16; ++x) {
                bool bar = (x == 0 || x == 1 || x == 7 || x == 8 || x == 14 || x == 15 || y == 0 || y == 15);
                if (bar) {
                    uint32_t c = ((x == 1 || x == 8 || x == 15) ? RGB32(158, 224, 242) : RGB32(52, 92, 118));
                    put(TILE_WATER_GRATE, x, y, c);
                }
            }
        }

        // 7. TILE_FLIP_FLOOR & TILE_FLIP_CEIL: Solid base with luminous cyan/violet gravity chevron pad!
        for (int y = 0; y < 16; ++y) {
            for (int x = 0; x < 16; ++x) {
                uint32_t base = (x == 0 || x == 15) ? RGB32(56, 36, 98) : RGB32(94, 58, 158);
                // Top glowing pad strip for FLIP_FLOOR
                uint32_t cf = base;
                if (y <= 3) cf = (y == 0) ? RGB32(214, 255, 255) : RGB32(54, 232, 255);
                else if (y == 15) cf = RGB32(54, 232, 255); // Subtle underside indicator too
                // Up chevron in center
                int dx = (x < 8) ? (7 - x) : (x - 8);
                if (y >= 6 && y <= 11 && (y - 6 == dx || y - 7 == dx)) cf = RGB32(154, 248, 255);
                put(TILE_FLIP_FLOOR, x, y, cf);

                // Bottom glowing pad strip for FLIP_CEIL
                uint32_t cc = base;
                if (y >= 12) cc = (y == 15) ? RGB32(214, 255, 255) : RGB32(54, 232, 255);
                else if (y == 0) cc = RGB32(54, 232, 255);
                if (y >= 4 && y <= 9 && (9 - y == dx || 8 - y == dx)) cc = RGB32(154, 248, 255);
                put(TILE_FLIP_CEIL, x, y, cc);
            }
        }

        // 8. TILE_SPIKE_UP & TILE_SPIKE_DOWN (LR-15 Unified High-Contrast Hazard Palette!)
        for (int spike = 0; spike < 2; ++spike) {
            int ox = spike * 8;
            for (int y = 0; y < 16; ++y) {
                for (int x = 0; x < 8; ++x) {
                    // Triangle pointing UP (tip at y=2, base at y=15)
                    int distFromCenter = (x < 4) ? (3 - x) : (x - 4);
                    int halfW = (y - 2) / 3;
                    if (y >= 2 && distFromCenter <= halfW) {
                        uint32_t c = HazardCol::FILL;
                        if (distFromCenter == halfW || y == 15) c = HazardCol::OUTLINE;
                        else if (x == 3 && y < 12) c = HazardCol::GLINT;
                        put(TILE_SPIKE_UP, ox + x, y, c);
                        put(TILE_SPIKE_DOWN, ox + x, 15 - y, c);
                    }
                }
            }
        }

        // 9. TILE_GATE: Heavy locked iron sluice gate
        for (int y = 0; y < 16; ++y) {
            for (int x = 0; x < 16; ++x) {
                uint32_t c = RGB32(78, 84, 98);
                if (x == 0 || x == 15 || y == 0 || y == 15) c = RGB32(34, 38, 46);
                else if (((x + y) & 7) < 2) c = HazardCol::STRIPE; // Clear locked hazard stripes
                else if (x == 4 || x == 11) c = RGB32(138, 146, 166);
                put(TILE_GATE, x, y, c);
            }
        }

        // 10. TILE_SWITCH_FLOOR & TILE_SWITCH_CEIL: Bold interactive switch blocks
        for (int y = 0; y < 16; ++y) {
            for (int x = 0; x < 16; ++x) {
                bool border = (x == 0 || x == 15 || y == 0 || y == 15);
                uint32_t sf = border ? RGB32(42, 48, 56) : RGB32(236, 178, 42);
                if (y >= 11 && x >= 3 && x <= 12) sf = RGB32(246, 72, 58); // Red button underneath!
                if (y == 6 && x >= 5 && x <= 10)  sf = RGB32(255, 255, 255);
                put(TILE_SWITCH_FLOOR, x, y, sf);

                uint32_t sc = border ? RGB32(34, 24, 58) : RGB32(118, 68, 198);
                if (y >= 11 && x >= 3 && x <= 12) sc = RGB32(58, 248, 255); // Cyan ceiling button!
                if (y == 5 && x >= 5 && x <= 10)  sc = RGB32(255, 255, 255);
                put(TILE_SWITCH_CEIL, x, y, sc);
            }
        }

        // 11. TILE_BOUNDARY (LR-16: Unmistakable hazard-striped world border)
        for (int y = 0; y < 16; ++y) {
            for (int x = 0; x < 16; ++x) {
                bool stripe = (((x + y) >> 2) & 1) == 0;
                uint32_t c = stripe ? RGB32(44, 46, 54) : RGB32(94, 84, 52);
                if (x == 0 || x == 15) c = RGB32(24, 24, 30);
                put(TILE_BOUNDARY, x, y, c);
            }
        }

        // 12. TILE_GATE_B: Cyan Conservation Paired Gate (Item 11)
        for (int y = 0; y < 16; ++y) {
            for (int x = 0; x < 16; ++x) {
                uint32_t c = RGB32(46, 86, 112);
                if (x == 0 || x == 15 || y == 0 || y == 15) c = RGB32(22, 42, 58);
                else if (((x - y + 16) & 7) < 2) c = RGB32(72, 238, 255);
                put(TILE_GATE_B, x, y, c);
            }
        }

        // 13. TILE_SWITCH_TOGGLE: Conservation A/B dual-color switch
        for (int y = 0; y < 16; ++y) {
            for (int x = 0; x < 16; ++x) {
                bool b = (x == 0 || x == 15 || y == 0 || y == 15);
                uint32_t c = b ? RGB32(30, 32, 42) : ((x < 8) ? RGB32(246, 188, 42) : RGB32(58, 224, 252));
                if (y >= 6 && y <= 9 && x >= 6 && x <= 9) c = RGB32(255, 255, 255);
                put(TILE_SWITCH_TOGGLE, x, y, c);
            }
        }

        // 14. TILE_VALVE: Aqua Flood/Drain Valve Wheel (Item 4 & 11)
        for (int y = 0; y < 16; ++y) {
            for (int x = 0; x < 16; ++x) {
                bool b = (x == 0 || x == 15 || y == 0 || y == 15);
                uint32_t c = b ? RGB32(20, 44, 62) : RGB32(44, 96, 134);
                int dx = x - 8, dy = y - 8;
                int r2 = dx * dx + dy * dy;
                if ((r2 >= 18 && r2 <= 36) || (dx == 0 && r2 <= 36) || (dy == 0 && r2 <= 36)) {
                    c = RGB32(102, 244, 255);
                }
                put(TILE_VALVE, x, y, c);
            }
        }

        // 15. TILE_DELAY_PAD: 3.0s Delayed Pressure Pad
        for (int y = 0; y < 16; ++y) {
            for (int x = 0; x < 16; ++x) {
                uint32_t c = (y < 4) ? RGB32(255, 168, 42) : pal.solidMain;
                if (y == 0) c = RGB32(255, 242, 168);
                if (x == 0 || x == 15 || y == 15) c = pal.solidDark;
                put(TILE_DELAY_PAD, x, y, c);
            }
        }

        // 16. TILE_RUNE_SW_1..5: Observation / 3-SAT / Subset-Sum Rune Switches
        const uint32_t swCols[5] = {
            RGB32(84, 214, 118), RGB32(72, 198, 255), RGB32(214, 112, 255),
            RGB32(255, 178, 62), RGB32(255, 108, 148)
        };
        for (int s = 0; s < 5; ++s) {
            TileId tid = static_cast<TileId>(TILE_RUNE_SW_1 + s);
            for (int y = 0; y < 16; ++y) {
                for (int x = 0; x < 16; ++x) {
                    bool b = (x == 0 || x == 15 || y == 0 || y == 15);
                    bool inR = (x >= 3 && x <= 12 && y >= 3 && y <= 12);
                    uint32_t c = b ? RGB32(24, 22, 34) : (inR ? swCols[s] : RGB32(62, 66, 86));
                    put(tid, x, y, c);
                }
            }
        }

        // 17. TILE_GATE_PUZZLE: Ornate Amethyst-Gold Vault Gate
        for (int y = 0; y < 16; ++y) {
            for (int x = 0; x < 16; ++x) {
                bool b = (x == 0 || x == 15 || y == 0 || y == 15);
                uint32_t c = b ? RGB32(42, 22, 58) : RGB32(118, 56, 162);
                if ((x == 7 || x == 8) || (y == 7 || y == 8)) c = RGB32(255, 206, 68);
                put(TILE_GATE_PUZZLE, x, y, c);
            }
        }

        // 18. TILE_SHOOT_TARGET: Ruby/Amber Target Crystal Bullseye
        for (int y = 0; y < 16; ++y) {
            for (int x = 0; x < 16; ++x) {
                int dx = x - 8, dy = y - 8;
                int r2 = dx * dx + dy * dy;
                uint32_t c = RGB32(52, 42, 68);
                if (x == 0 || x == 15 || y == 0 || y == 15) c = RGB32(24, 18, 34);
                else if (r2 <= 8)  c = RGB32(255, 250, 220);
                else if (r2 <= 24) c = RGB32(255, 72, 58);
                else if (r2 <= 44) c = RGB32(255, 208, 62);
                put(TILE_SHOOT_TARGET, x, y, c);
            }
        }

        // 19. TILE_SIGN: Crisp wooden tutorial signpost with warm readable board
        for (int y = 10; y < 16; ++y) {
            put(TILE_SIGN, 7, y, RGB32(82, 52, 26));
            put(TILE_SIGN, 8, y, RGB32(118, 76, 38));
        }
        for (int y = 2; y < 11; ++y) {
            for (int x = 1; x < 15; ++x) {
                bool edge = (x == 1 || x == 14 || y == 2 || y == 10);
                uint32_t c = edge ? RGB32(68, 42, 20) : RGB32(198, 148, 82);
                if (!edge && (y == 4 || y == 6 || y == 8) && x >= 3 && x <= 12) c = RGB32(255, 244, 198);
                put(TILE_SIGN, x, y, c);
            }
        }
    }
};

// ============================================================================
// LITTLE DINOSAUR SPRITE + O(1) ARTICULATED WAGGING TAIL
// ============================================================================
// Compact 14x15 pixel template (facing RIGHT).
// Legend:
//  '.' transparent   'O' outline    'B' body green/aqua/violet
//  'H' highlight     'C' belly      'S' dorsal spikes
//  'A' role accent (red cap / yellow goggles / cyan crystal crown)
//  'W' eye white     'E' eye pupil
constexpr const char* kDinoBodyRows[15] = {
    "....OOOOOO....", // 0  Top of head / accessory
    "...OAAAAAAO...", // 1  Cap / Goggles strap / Crystal crown
    "..OSOHHHHAAO..", // 2  Top snout + crest
    "..OOBBBWWBBO..", // 3  Eye white + snout
    ".OSOBBBWEBBO..", // 4  Eye pupil + snout
    "..OOBBBBBBBBO.", // 5  Cute dino snout tip!
    ".OSOBBBBBBO...", // 6  Neck & smile indent
    "..OOBBBBCCBO..", // 7  Upper torso + cream belly
    ".OSOBBBCCCBO..", // 8  Mid torso + tiny dino arm!
    "..OOBBBCCCBO..", // 9  Lower torso (tail attaches at left hip col 1-2, row 9-11!)
    "..OOBBBCCBO...", // 10 Hip
    "...OOBBBBO....", // 11 Pelvis
    "...OOB.OBO....", // 12 Legs (overridden cleanly by 3-frame stride!)
    "...OO...OO....", // 13 Feet
    ".............."  // 14 Foot pad
};

inline void PutPxClip(uint32_t* fb, int x, int y, uint32_t col) noexcept {
    if (static_cast<unsigned>(x) < static_cast<unsigned>(LOGIC_W) &&
        static_cast<unsigned>(y) < static_cast<unsigned>(LOGIC_H)) {
        fb[y * LOGIC_W + x] = col;
    }
}

inline void FillRectClip(uint32_t* fb, int x, int y, int w, int h, uint32_t col) noexcept {
    int x0 = MaxVal(0, x);
    int y0 = MaxVal(0, y);
    int x1 = MinVal(LOGIC_W, x + w);
    int y1 = MinVal(LOGIC_H, y + h);
    for (int py = y0; py < y1; ++py) {
        uint32_t* row = fb + py * LOGIC_W;
        for (int px = x0; px < x1; ++px) {
            row[px] = col;
        }
    }
}

// Draws our Little Dinosaur protagonist with a lively O(1) 4-segment articulated wagging tail!
// Supports:
//  - Facing left/right
//  - Inverted gravity upside-down ceiling walking (gravDir == -1)
//  - 3 role visual styles (Classic red cap, Diver yellow goggles+snorkel, AntiGrav cyan crown)
//  - Walk/run/jump/swim leg poses + eye blink
//  - Traveling-wave 4-segment wagging tail using kSin64 LUT (ZERO trig, ZERO heap!)
inline void DrawLittleDinosaur(
    uint32_t* fb,
    int screenX,
    int screenY,
    int8_t facing,
    int8_t gravDir,
    uint8_t styleId,
    uint16_t walkPhase,
    uint16_t tailPhase,
    float velX,
    float velY,
    bool onGround,
    bool inWater,
    uint8_t tailExcite,
    uint32_t frameTick,
    bool showGravArrow,
    bool onFlipPad
) noexcept {
    if (styleId >= 3) styleId = 0;
    const DinoPalette& p = kDinoPalettes[styleId];
    const bool flipX = (facing < 0);
    const bool flipY = (gravDir < 0);

    // Visual offset so 14x15 sprite aligns cleanly onto 12x14 collision box
    const int baseX = screenX - 1;
    const int baseY = flipY ? screenY : (screenY - 1);

    // ---- 1. Draw O(1) Articulated Seamless 4-Segment Wagging Tail BEHIND the hip ----
    // Hip anchor in local sprite space: x=3 (back hip), y=10
    const int hipLocalX = flipX ? 10 : 3;
    const int hipLocalY = flipY ? 4 : 10;
    const int dirBack   = flipX ? 1 : -1;
    const int dirUp     = flipY ? 1 : -1;

    // Traveling sine wave along 4 tightly connected segments using 64-entry LUT (zero sinf calls!)
    int absVx = static_cast<int>(AbsF(velX));
    int amp = inWater ? 3 : ((absVx > 45) ? 3 : 2);
    if (tailExcite > 0) amp += 1;
    // Slight velocity lag when jumping/falling
    int velLag = Clamp(static_cast<int>((velY * static_cast<float>(gravDir)) / 140.0f), -2, 2);

    int w0 = ((FastSin64(tailPhase) * amp) >> 8);                                // [-1..+1]
    int w1 = ((FastSin64(tailPhase - 8u)  * amp) >> 7);                          // [-2..+2]
    int w2 = ((FastSin64(tailPhase - 16u) * (amp + 1)) >> 7) + (velLag >> 1);    // [-3..+3]
    int w3 = ((FastSin64(tailPhase - 24u) * (amp + 2)) >> 7) + velLag;           // [-4..+4]
    // Clamp adjacent vertical delta to <= 1 px so tail NEVER detaches at any wag angle!
    w1 = Clamp(w1, w0 - 1, w0 + 1);
    w2 = Clamp(w2, w1 - 1, w1 + 1);
    w3 = Clamp(w3, w2 - 1, w2 + 1);

    int t0x = baseX + hipLocalX + dirBack * 1;
    int t0y = baseY + hipLocalY + dirUp * w0;
    int t1x = baseX + hipLocalX + dirBack * 3;
    int t1y = baseY + hipLocalY + dirUp * w1;
    int t2x = baseX + hipLocalX + dirBack * 5;
    int t2y = baseY + hipLocalY + dirUp * w2;
    int t3x = baseX + hipLocalX + dirBack * 7;
    int t3y = baseY + hipLocalY + dirUp * w3;

    // Outline pass first so all 4 segments fuse into one clean pixel-art dinosaur tail!
    FillRectClip(fb, t0x - 1, t0y - 2, 4, 5, p.outline);
    FillRectClip(fb, t1x - 1, t1y - 2, 4, 5, p.outline);
    FillRectClip(fb, t2x - 1, t2y - 1, 4, 4, p.outline);
    FillRectClip(fb, t3x - 1, t3y - 1, 3, 3, p.outline);

    // Interior fill + highlights + dorsal ridge spike!
    FillRectClip(fb, t0x, t0y - 1, 2, 3, p.body);
    FillRectClip(fb, t1x, t1y - 1, 2, 3, p.body);
    PutPxClip(fb, t1x, t1y - dirUp * 2, p.spike); // Cute tail spine spike!
    FillRectClip(fb, t2x, t2y,     2, 2, p.body);
    PutPxClip(fb, t2x, t2y - dirUp, p.highlight);
    PutPxClip(fb, t3x, t3y, p.highlight);
    PutPxClip(fb, t3x + dirBack, t3y, p.body);

    // Diver snorkel tube behind back (styleId == 1)
    if (styleId == 1) {
        int snX = baseX + (flipX ? 11 : 2);
        int snY = baseY + (flipY ? 9 : 2);
        FillRectClip(fb, snX, snY, 2, 4, p.accent);
        PutPxClip(fb, snX, flipY ? (snY + 4) : (snY - 1), RGB32(255, 255, 255));
    }

    // ---- 2. Draw 14x15 Little Dinosaur Body ----
    const bool blink = ((frameTick & 127u) >= 122u);
    const int legFrame = (!onGround) ? 3 : ((absVx > 8) ? static_cast<int>((walkPhase >> 3) & 3u) : 0);

    for (int sy = 0; sy < 12; ++sy) {
        const char* row = kDinoBodyRows[sy];
        for (int sx = 0; sx < 14; ++sx) {
            char ch = row[sx];
            if (ch == '.') continue;

            uint32_t col = p.body;
            switch (ch) {
                case 'O': col = p.outline; break;
                case 'B': col = p.body; break;
                case 'H': col = p.highlight; break;
                case 'C': col = p.belly; break;
                case 'S': col = p.spike; break;
                case 'A':
                    // Role-specific headgear tweak
                    if (styleId == 1 && sy == 1 && (sx < 5 || sx > 9)) col = p.body;
                    else col = p.accent;
                    break;
                case 'W': col = blink ? p.body : ((styleId == 1) ? RGB32(196, 250, 255) : p.eyeW); break;
                case 'E': col = blink ? p.outline : p.pupil; break;
            }
            // Diver goggles rim around eye!
            if (styleId == 1 && sy == 3 && (sx == 6 || sx == 9)) col = p.accent;
            if (styleId == 1 && sy == 2 && (sx == 7 || sx == 8)) col = p.accent;
            // Classic red cap brim sticking forward!
            if (styleId == 0 && sy == 2 && sx >= 9 && sx <= 11) col = p.accent;

            int dx = flipX ? (13 - sx) : sx;
            int dy = flipY ? (14 - sy) : sy;
            PutPxClip(fb, baseX + dx, baseY + dy, col);
        }
    }

    // ---- 3. Animated Legs (4 poses: idle, stride A, pass, stride B, jump/swim tuck) ----
    int l1x = 4, l1y = 12, l2x = 8, l2y = 12;
    if (inWater) {
        int kick = ((walkPhase >> 3) & 1) ? 1 : -1;
        l1x = 3; l1y = 12 + (kick > 0 ? 1 : 0);
        l2x = 7; l2y = 12 + (kick < 0 ? 1 : 0);
    } else if (legFrame == 3) {
        // Jump tuck
        l1x = 3; l1y = 11;
        l2x = 8; l2y = 12;
    } else if (legFrame == 1) {
        l1x = 2; l1y = 12;
        l2x = 9; l2y = 12;
    } else if (legFrame == 2) {
        l1x = 5; l1y = 12;
        l2x = 7; l2y = 12;
    }

    auto drawFoot = [&](int fx, int fy) {
        for (int dy = 0; dy < 3; ++dy) {
            for (int dx = 0; dx < 3; ++dx) {
                uint32_t c = (dy == 2 || dx == 0) ? p.outline : p.body;
                if (dy == 2 && dx == 2) c = p.belly; // Cute dino toe claw!
                int rx = flipX ? (13 - (fx + dx)) : (fx + dx);
                int ry = flipY ? (14 - (fy + dy)) : (fy + dy);
                PutPxClip(fb, baseX + rx, baseY + ry, c);
            }
        }
    };
    drawFoot(l1x, l1y);
    drawFoot(l2x, l2y);

    // ---- 4. AntiGrav Gravity Direction Arrow under feet (Page 3 requirement!) ----
    if (showGravArrow) {
        int ax = screenX + 6;
        int pulse = ((frameTick >> 3) & 1) ? 1 : 0;
        int ay = (gravDir > 0) ? (screenY + 16 + pulse) : (screenY - 5 - pulse);
        uint32_t arrowCol = onFlipPad ? RGB32(255, 255, 130) : RGB32(72, 248, 255);
        // 5x3 crisp chevron pointing along current gravDir
        if (gravDir > 0) {
            for (int dx = -2; dx <= 2; ++dx) PutPxClip(fb, ax + dx, ay,     arrowCol);
            for (int dx = -1; dx <= 1; ++dx) PutPxClip(fb, ax + dx, ay + 1, arrowCol);
            PutPxClip(fb, ax, ay + 2, RGB32(255, 255, 255));
        } else {
            PutPxClip(fb, ax, ay, RGB32(255, 255, 255));
            for (int dx = -1; dx <= 1; ++dx) PutPxClip(fb, ax + dx, ay + 1, arrowCol);
            for (int dx = -2; dx <= 2; ++dx) PutPxClip(fb, ax + dx, ay + 2, arrowCol);
        }
    }
}

} // namespace dino
