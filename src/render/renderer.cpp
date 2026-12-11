#include "render/renderer.hpp"
#include "render/font5x7.hpp"
#include "math/math_util.hpp"
#include <cstdio>
#include <cstring>

namespace dino {

namespace {

inline uint16_t Pack565(uint32_t c) noexcept {
    return static_cast<uint16_t>(
        (((c >> 16) & 0xF8u) << 8) |
        (((c >> 8)  & 0xFCu) << 3) |
        ((c & 0xF8u) >> 3)
    );
}

inline uint32_t Unpack565(uint16_t p) noexcept {
    uint32_t r = ((p >> 11) & 0x1Fu);
    uint32_t g = ((p >> 5)  & 0x3Fu);
    uint32_t b = (p & 0x1Fu);
    r = (r << 3) | (r >> 2);
    g = (g << 2) | (g >> 4);
    b = (b << 3) | (b >> 2);
    return 0xFF000000u | (r << 16) | (g << 8) | b;
}

inline uint16_t BlendHalf565(uint16_t a, uint16_t b) noexcept {
    return static_cast<uint16_t>(((a & 0xF7DEu) >> 1) + ((b & 0xF7DEu) >> 1));
}

} // namespace

void Renderer::Init() noexcept {
    std::memset(fb_, 0, sizeof(fb_));
    std::memset(staticCache_, 0, sizeof(staticCache_));
    cachedTileX_   = -999;
    cachedTileY_   = -999;
    cachedVersion_ = 0;
    cachedTheme_   = 0xFF;
}

void Renderer::Clear(uint32_t color) noexcept {
    for (int i = 0; i < LOGIC_W * LOGIC_H; ++i) fb_[i] = color;
}

void Renderer::DrawRect(int x, int y, int w, int h, uint32_t color) noexcept {
    FillRectClip(fb_, x, y, w, h, color);
}

void Renderer::DrawRectOutline(int x, int y, int w, int h, uint32_t color) noexcept {
    if (w <= 0 || h <= 0) return;
    FillRectClip(fb_, x, y, w, 1, color);
    FillRectClip(fb_, x, y + h - 1, w, 1, color);
    FillRectClip(fb_, x, y, 1, h, color);
    FillRectClip(fb_, x + w - 1, y, 1, h, color);
}

void Renderer::DrawText(int x, int y, const char* text, uint32_t color, int scale, bool shadow) noexcept {
    if (!text) return;
    int cx = x;
    const int stepX = 6 * scale;
    while (*text) {
        char ch = *text++;
        if (ch == '\n') {
            cx = x;
            y += 8 * scale;
            continue;
        }
        const uint8_t* glyph = GetGlyph5x7(ch);
        for (int row = 0; row < 7; ++row) {
            uint8_t bits = glyph[row];
            for (int col = 0; col < 5; ++col) {
                if (bits & (1u << (4 - col))) {
                    int px = cx + col * scale;
                    int py = y + row * scale;
                    if (shadow) FillRectClip(fb_, px + 1, py + 1, scale, scale, RGB32(12, 14, 20));
                    FillRectClip(fb_, px, py, scale, scale, color);
                }
            }
        }
        cx += stepX;
    }
}

void Renderer::BlitTileOpaque565(int dx, int dy, TileId tid) noexcept {
    const uint32_t* src = atlas_.pixels[tid];
    for (int r = 0; r < TILE_SIZE; ++r) {
        uint16_t* drow = staticCache_ + (dy + r) * CACHE_W + dx;
        const uint32_t* srow = src + r * TILE_SIZE;
        for (int c = 0; c < TILE_SIZE; ++c) drow[c] = Pack565(srow[c]);
    }
}

void Renderer::BlitTileMasked565(int dx, int dy, TileId tid) noexcept {
    const uint32_t* src = atlas_.pixels[tid];
    for (int r = 0; r < TILE_SIZE; ++r) {
        uint16_t* drow = staticCache_ + (dy + r) * CACHE_W + dx;
        const uint32_t* srow = src + r * TILE_SIZE;
        for (int c = 0; c < TILE_SIZE; ++c) {
            if (srow[c] != 0u) drow[c] = Pack565(srow[c]);
        }
    }
}

void Renderer::RebuildStaticCache(const TileMap& map, int camTileX, int camTileY) noexcept {
    uint8_t theme = (map.themeId < 5) ? map.themeId : 0;
    if (cachedTheme_ != theme) {
        atlas_.Bake(theme);
        const ThemePalette& pal = kThemes[theme];
        for (int y = 0; y < LOGIC_H; ++y) {
            skyLut565_[y] = Pack565(LerpColor(pal.skyTop, pal.skyBot, (y * 256) / LOGIC_H));
        }
        cachedTheme_ = theme;
    }

    const ThemePalette& pal = kThemes[theme];
    const uint16_t wSurf565 = Pack565(pal.waterSurface);
    const uint16_t wDeep565 = Pack565(pal.waterDeep);

    for (int y = 0; y < CACHE_H; ++y) {
        uint16_t skyCol = skyLut565_[Clamp(y, 0, LOGIC_H - 1)];
        uint16_t* row = staticCache_ + y * CACHE_W;
        for (int x = 0; x < CACHE_W; ++x) row[x] = skyCol;
    }

    auto isTileFloodedWater = [&](int tx, int ty) -> bool {
        uint8_t b = map.GetBase(tx, ty);
        if (b == TILE_FLOOD_ZONE) return map.floodActive;
        return IsTileWaterBase(b);
    };

    for (int ly = 0; ly < CACHE_TILES_Y; ++ly) {
        int ty = camTileY + ly;
        int py = ly * TILE_SIZE;
        for (int lx = 0; lx < CACHE_TILES_X; ++lx) {
            int tx = camTileX + lx;
            int px = lx * TILE_SIZE;
            uint8_t t = map.GetBase(tx, ty);
            uint8_t d = map.GetDyn(tx, ty);

            if (t == TILE_EMPTY || t == TILE_CHECKPOINT || t == TILE_GOAL ||
                t == TILE_SECRET_GOAL || t == TILE_SHOWCASE || t == TILE_CLUE_WALL) {
                continue;
            }
            if (t == TILE_SIGN) {
                BlitTileMasked565(px, py, TILE_SIGN);
                continue;
            }
            if (t == TILE_FLOOD_ZONE && !map.floodActive) {
                uint16_t bgGrid = Pack565(RGB32(48, 56, 72));
                uint16_t bgFill = Pack565(RGB32(36, 44, 58));
                for (int r = 0; r < TILE_SIZE; ++r) {
                    uint16_t* drow = staticCache_ + (py + r) * CACHE_W + px;
                    for (int c = 0; c < TILE_SIZE; ++c) {
                        uint16_t bg = ((r & 7) == 0 || (c & 7) == 0) ? bgGrid : bgFill;
                        drow[c] = BlendHalf565(drow[c], bg);
                    }
                }
                continue;
            }
            if (isTileFloodedWater(tx, ty)) {
                bool aboveW = isTileFloodedWater(tx, ty - 1);
                bool aboveSubOneway = map.IsSubmergedOneway(tx, ty - 1);
                bool isTopWater = !aboveW && !aboveSubOneway;
                for (int r = 0; r < TILE_SIZE; ++r) {
                    uint16_t wcol = (isTopWater && r < 3) ? wSurf565 : wDeep565;
                    uint16_t* drow = staticCache_ + (py + r) * CACHE_W + px;
                    for (int c = 0; c < TILE_SIZE; ++c) {
                        drow[c] = (isTopWater && r < 2) ? wcol : BlendHalf565(drow[c], wcol);
                    }
                }
                if (t == TILE_WATER_GRATE) BlitTileMasked565(px, py, TILE_WATER_GRATE);
                continue;
            }
            if (t == TILE_BRICK) {
                if (d == DYN_BROKEN || (d > DYN_INTACT && d <= DYN_BOUNCE_MAX)) continue;
                BlitTileOpaque565(px, py, TILE_BRICK);
                continue;
            }
            if (t == TILE_QBLOCK) {
                if (d > DYN_INTACT && d <= DYN_BOUNCE_MAX) continue;
                if (d == DYN_SPENT) {
                    uint16_t bdr = Pack565(RGB32(58, 46, 38));
                    uint16_t mid = Pack565(RGB32(118, 98, 78));
                    for (int r = 0; r < TILE_SIZE; ++r) {
                        uint16_t* drow = staticCache_ + (py + r) * CACHE_W + px;
                        for (int c = 0; c < TILE_SIZE; ++c) {
                            drow[c] = (r == 0 || r == 15 || c == 0 || c == 15) ? bdr : mid;
                        }
                    }
                } else {
                    BlitTileOpaque565(px, py, TILE_QBLOCK);
                }
                continue;
            }
            if (t == TILE_GATE) {
                if (d == DYN_GATE_OPEN) {
                    uint16_t gCol = Pack565(RGB32(72, 224, 128));
                    for (int r = 0; r < TILE_SIZE; ++r) {
                        staticCache_[(py + r) * CACHE_W + px]      = gCol;
                        staticCache_[(py + r) * CACHE_W + px + 15] = gCol;
                    }
                } else {
                    BlitTileOpaque565(px, py, TILE_GATE);
                }
                continue;
            }
            if (t == TILE_GATE_B) {
                if (!map.toggleChannelB) {
                    uint16_t cCol = Pack565(RGB32(72, 238, 255));
                    for (int r = 0; r < TILE_SIZE; ++r) {
                        staticCache_[(py + r) * CACHE_W + px]      = cCol;
                        staticCache_[(py + r) * CACHE_W + px + 15] = cCol;
                    }
                } else {
                    BlitTileOpaque565(px, py, TILE_GATE_B);
                }
                continue;
            }
            if (t == TILE_GATE_PUZZLE) {
                if (map.puzzleSolved || map.delayCompleted || d == DYN_GATE_OPEN) {
                    uint16_t zCol = Pack565(RGB32(255, 220, 82));
                    for (int r = 0; r < TILE_SIZE; ++r) {
                        staticCache_[(py + r) * CACHE_W + px]      = zCol;
                        staticCache_[(py + r) * CACHE_W + px + 15] = zCol;
                    }
                } else {
                    BlitTileOpaque565(px, py, TILE_GATE_PUZZLE);
                }
                continue;
            }
            if (t == TILE_SWITCH_FLOOR || t == TILE_SWITCH_CEIL || t == TILE_SWITCH_TOGGLE ||
                t == TILE_VALVE || t == TILE_SHOOT_TARGET || IsTileRuneSwitch(t)) {
                BlitTileOpaque565(px, py, static_cast<TileId>(t));
                if (d == DYN_SPENT || d == DYN_SWITCH_ON) {
                    uint16_t onCol = Pack565(RGB32(78, 252, 134));
                    for (int r = 4; r < 12; ++r) {
                        for (int c = 4; c < 12; ++c) {
                            staticCache_[(py + r) * CACHE_W + px + c] = onCol;
                        }
                    }
                }
                continue;
            }
            if (t == TILE_ONEWAY) {
                bool submerged = map.IsSubmergedOneway(tx, ty);
                if (submerged) {
                    bool isTopW = !isTileFloodedWater(tx, ty - 1) && !map.IsSubmergedOneway(tx, ty - 1);
                    for (int r = 0; r < TILE_SIZE; ++r) {
                        uint16_t wcol = (isTopW && r < 3) ? wSurf565 : wDeep565;
                        uint16_t* drow = staticCache_ + (py + r) * CACHE_W + px;
                        for (int c = 0; c < TILE_SIZE; ++c) {
                            drow[c] = (isTopW && r < 2) ? wcol : BlendHalf565(drow[c], wcol);
                        }
                    }
                }
                BlitTileMasked565(px, py, TILE_ONEWAY);
                continue;
            }
            if (t == TILE_SPIKE_UP || t == TILE_SPIKE_DOWN) {
                BlitTileMasked565(px, py, static_cast<TileId>(t));
                continue;
            }
            BlitTileOpaque565(px, py, static_cast<TileId>(t));
        }
    }

    cachedTileX_   = camTileX;
    cachedTileY_   = camTileY;
    cachedVersion_ = map.visualVersion;
}

void Renderer::DrawPuzzleBoard(const TileMap& map, int sx, int sy, Language lang, UiOverlay* ui) noexcept {
    // Item 4 & 13 fix: When UI overlay is active, build an overflow-proof auto-fitted panel measured against
    // actual Chinese/English font metrics! Fallback to dynamic-width ASCII box when headless (ui == nullptr).
    int anchorX = sx + 52;
    int anchorY = sy - 10;

    if (ui) {
        if (map.puzzleMode == PUZ_SEQUENCE) {
            UiCmd* p = ui->BeginAutoPanel(anchorX, anchorY, 190, RGB32(20, 24, 40), RGB32(255, 214, 72), true, true);
            UiOverlay::AddPanelLine(p, Tr(lang, T_CLUE_SEQ_TITLE), RGB32(255, 226, 98), 0);
            char sbuf[96];
            std::snprintf(sbuf, sizeof(sbuf), Tr(lang, T_CLUE_SEQ_HINT),
                          map.seqExpected[0] + 1, map.seqExpected[1] + 1, map.seqExpected[2] + 1, map.seqProgress);
            UiOverlay::AddPanelLine(p, sbuf, map.puzzleSolved ? RGB32(96, 255, 148) : RGB32(148, 242, 255), 1);
        } else if (map.puzzleMode == PUZ_3SAT) {
            UiCmd* p = ui->BeginAutoPanel(anchorX + 16, anchorY, 210, RGB32(18, 22, 38),
                                          map.puzzleSolved ? RGB32(82, 255, 138) : RGB32(120, 224, 255), true, true);
            char hdr[128];
            std::snprintf(hdr, sizeof(hdr), "%s  X1=%d X2=%d X3=%d %s",
                          Tr(lang, T_CLUE_3SAT_TITLE),
                          (map.satMask & 1) ? 1 : 0, (map.satMask & 2) ? 1 : 0, (map.satMask & 4) ? 1 : 0,
                          map.puzzleSolved ? Tr(lang, T_CLUE_OPEN) : Tr(lang, T_CLUE_LOCK));
            UiOverlay::AddPanelLine(p, hdr, map.puzzleSolved ? RGB32(96, 255, 148) : RGB32(255, 224, 88), 0);
            const char* cl[4] = {"C1: X1 OR X2", "C2: !X1 OR X3", "C3: !X2 OR !X3", "C4: X1 AND X3"};
            for (int i = 0; i < 4; ++i) {
                bool ok = map.Eval3SatClause(i);
                char line[64];
                std::snprintf(line, sizeof(line), "%s   %s", ok ? "[OK]" : "[NO]", cl[i]);
                UiOverlay::AddPanelLine(p, line,
                                        ok ? RGB32(140, 255, 172) : RGB32(255, 194, 170), 0,
                                        ok ? RGB32(68, 252, 122) : RGB32(246, 64, 58));
            }
        } else if (map.puzzleMode == PUZ_SUBSET_SUM) {
            UiCmd* p = ui->BeginAutoPanel(anchorX + 12, anchorY, 210, RGB32(24, 18, 38),
                                          map.puzzleSolved ? RGB32(82, 255, 138) : RGB32(255, 198, 72), true, true);
            UiOverlay::AddPanelLine(p, Tr(lang, T_CLUE_SUBSET_TITLE), RGB32(255, 224, 88), 0);
            char sb[96];
            std::snprintf(sb, sizeof(sb), Tr(lang, T_CLUE_SUBSET_HINT),
                          map.CurrentSubsetSum(), map.subsetTarget,
                          map.puzzleSolved ? Tr(lang, T_CLUE_OPEN) : Tr(lang, T_CLUE_LOCK));
            UiOverlay::AddPanelLine(p, sb, map.puzzleSolved ? RGB32(92, 255, 142) : RGB32(154, 242, 255), 1);
        }
        return;
    }

    // Headless software fallback (ASCII only, dynamically sized to text length so it never overflows!)
    int bx = Clamp(sx - 8, 4, LOGIC_W - 180);
    int by = Clamp(sy - 54, 22, LOGIC_H - 58);
    if (map.puzzleMode == PUZ_SEQUENCE) {
        char sbuf[40];
        std::snprintf(sbuf, sizeof(sbuf), "%d -> %d -> %d (%d/3)",
                      map.seqExpected[0] + 1, map.seqExpected[1] + 1, map.seqExpected[2] + 1, map.seqProgress);
        int bw = MaxVal(128, static_cast<int>(std::strlen(sbuf)) * 6 + 14);
        DrawRect(bx, by, bw, 32, RGB32(22, 24, 38));
        DrawRectOutline(bx, by, bw, 32, RGB32(255, 214, 72));
        DrawText(bx + 5, by + 4, "WALL CLUE ORDER:", RGB32(255, 226, 98), 1, false);
        DrawText(bx + 5, by + 16, sbuf, map.puzzleSolved ? RGB32(96, 255, 148) : RGB32(148, 242, 255), 1, false);
    } else if (map.puzzleMode == PUZ_3SAT) {
        DrawRect(bx, by - 14, 172, 52, RGB32(18, 22, 36));
        DrawRectOutline(bx, by - 14, 172, 52, map.puzzleSolved ? RGB32(82, 255, 138) : RGB32(120, 224, 255));
        DrawText(bx + 5, by - 10, "3-SAT LOCK (ALL GREEN):", RGB32(255, 224, 88), 1, false);
        const char* cl[4] = {"C1:X1+X2", "C2:!X1+X3", "C3:!X2+!X3", "C4:X1&X3"};
        for (int i = 0; i < 4; ++i) {
            bool ok = map.Eval3SatClause(i);
            int cx = bx + 5 + (i & 1) * 82;
            int cy = by + 2 + (i >> 1) * 12;
            DrawRect(cx, cy + 1, 5, 5, ok ? RGB32(68, 252, 122) : RGB32(246, 64, 58));
            DrawText(cx + 8, cy, cl[i], ok ? RGB32(168, 255, 188) : RGB32(255, 180, 180), 1, false);
        }
        char st[40];
        std::snprintf(st, sizeof(st), "X1=%d X2=%d X3=%d",
                      (map.satMask & 1) ? 1 : 0, (map.satMask & 2) ? 1 : 0, (map.satMask & 4) ? 1 : 0);
        DrawText(bx + 5, by + 26, st, RGB32(214, 238, 255), 1, false);
    } else if (map.puzzleMode == PUZ_SUBSET_SUM) {
        char sb[40];
        std::snprintf(sb, sizeof(sb), "SUM: %02d / %02d %s", map.CurrentSubsetSum(), map.subsetTarget, map.puzzleSolved ? "[OPEN]" : "[LOCK]");
        int bw = MaxVal(174, static_cast<int>(std::strlen(sb)) * 6 + 14);
        DrawRect(bx, by - 6, bw, 36, RGB32(24, 18, 38));
        DrawRectOutline(bx, by - 6, bw, 36, map.puzzleSolved ? RGB32(82, 255, 138) : RGB32(255, 198, 72));
        DrawText(bx + 5, by - 2, "SUBSET-SUM {2,4,5,7,9}", RGB32(255, 224, 88), 1, false);
        DrawText(bx + 5, by + 12, sb, map.puzzleSolved ? RGB32(92, 255, 142) : RGB32(154, 242, 255), 1, false);
    }
}

void Renderer::DrawGem(int sx, int sy, uint8_t kind, uint32_t frameTick) noexcept {
    int bob = (FastSin64((frameTick >> 1) + static_cast<uint32_t>(sx)) * 2) >> 7;
    int cx = sx + 8;
    int cy = sy + 8 + bob;

    uint32_t mainC = RGB32(255, 214, 48);
    uint32_t hiC   = RGB32(255, 252, 200);
    if (kind == 1)      { mainC = RGB32(62, 234, 98);  hiC = RGB32(214, 255, 224); }
    else if (kind == 2) { mainC = RGB32(54, 218, 255); hiC = RGB32(220, 252, 255); }
    else if (kind == 3) { mainC = RGB32(198, 92, 255); hiC = RGB32(246, 214, 255); }

    for (int dy = -4; dy <= 4; ++dy) {
        int hw = 4 - ((dy < 0) ? -dy : dy);
        for (int dx = -hw; dx <= hw; ++dx) {
            bool edge = (dx == -hw || dx == hw);
            uint32_t c = edge ? RGB32(20, 18, 28) : ((dx < 0 && dy < 0) ? hiC : mainC);
            PutPxClip(fb_, cx + dx, cy + dy, c);
        }
    }
}

void Renderer::DrawEntity(const EntityPool& pool, uint16_t id, int sx, int sy, uint32_t frameTick) noexcept {
    uint8_t k = pool.kind[id];
    bool squashed = (pool.flags[id] & EFLAG_SQUASHED) != 0;
    bool faceL = (pool.flags[id] & EFLAG_FACING_L) != 0;

    if (k == ENT_WALKER) {
        if (squashed) {
            FillRectClip(fb_, sx, sy + 9, 14, 5, HazardCol::OUTLINE);
            FillRectClip(fb_, sx + 1, sy + 10, 12, 3, HazardCol::FILL);
            return;
        }
        FillRectClip(fb_, sx + 1, sy + 2, 12, 10, HazardCol::OUTLINE);
        FillRectClip(fb_, sx + 2, sy + 3, 10, 8, HazardCol::FILL);
        FillRectClip(fb_, sx + 3, sy + 3, 4, 2, HazardCol::GLINT);
        int ex = faceL ? (sx + 3) : (sx + 8);
        FillRectClip(fb_, ex, sy + 6, 3, 3, RGB32(255, 255, 255));
        PutPxClip(fb_, faceL ? ex : (ex + 2), sy + 7, RGB32(16, 12, 20));
        int step = ((frameTick >> 3) & 1) ? 1 : 0;
        FillRectClip(fb_, sx + 2 + step, sy + 12, 3, 2, HazardCol::OUTLINE);
        FillRectClip(fb_, sx + 9 - step, sy + 12, 3, 2, HazardCol::OUTLINE);
    } else if (k == ENT_FLYER) {
        if (squashed) { FillRectClip(fb_, sx + 1, sy + 6, 12, 4, HazardCol::FILL); return; }
        int wingY = ((frameTick >> 2) & 1) ? (sy - 2) : (sy + 2);
        FillRectClip(fb_, sx - 2, wingY, 5, 4, RGB32(248, 248, 255));
        FillRectClip(fb_, sx + 11, wingY, 5, 4, RGB32(248, 248, 255));
        FillRectClip(fb_, sx + 1, sy + 1, 12, 10, HazardCol::OUTLINE);
        FillRectClip(fb_, sx + 2, sy + 2, 10, 8, RGB32(255, 118, 38));
        FillRectClip(fb_, sx + 4, sy + 3, 6, 2, HazardCol::GLINT);
        FillRectClip(fb_, sx + 4, sy + 6, 2, 2, RGB32(255, 255, 255));
        FillRectClip(fb_, sx + 8, sy + 6, 2, 2, RGB32(255, 255, 255));
    } else if (k == ENT_SWIMMER) {
        if (squashed) { FillRectClip(fb_, sx + 1, sy + 6, 12, 4, HazardCol::FILL); return; }
        int wag = ((frameTick >> 3) & 1) ? 1 : -1;
        int finX = faceL ? (sx + 13) : (sx - 2);
        FillRectClip(fb_, finX, sy + 4 + wag, 3, 4, HazardCol::STRIPE);
        FillRectClip(fb_, sx + 1, sy + 1, 12, 10, HazardCol::OUTLINE);
        FillRectClip(fb_, sx + 2, sy + 2, 10, 8, HazardCol::FILL);
        FillRectClip(fb_, sx + 3, sy + 2, 5, 2, HazardCol::GLINT);
        PutPxClip(fb_, sx + 6, sy, HazardCol::GLINT);
        PutPxClip(fb_, sx + 6, sy + 11, HazardCol::GLINT);
        int ex = faceL ? (sx + 3) : (sx + 9);
        FillRectClip(fb_, ex, sy + 4, 2, 2, RGB32(255, 255, 255));
        PutPxClip(fb_, ex, sy + 5, RGB32(16, 12, 18));
    } else if (k == ENT_HEART_PICKUP) {
        int bob = (FastSin64(frameTick >> 1) * 2) >> 7;
        DrawHeartIcon(sx + 1, sy + 1 + bob, true);
    } else if (k == ENT_BERRY_PICKUP) {
        int bob = (FastSin64(frameTick >> 1) * 2) >> 7;
        FillRectClip(fb_, sx + 1, sy + 2 + bob, 8, 7, RGB32(24, 18, 32));
        FillRectClip(fb_, sx + 2, sy + 3 + bob, 6, 5, RGB32(255, 68, 178));
        FillRectClip(fb_, sx + 3, sy + 1 + bob, 4, 2, RGB32(72, 224, 96));
        PutPxClip(fb_, sx + 3, sy + 4 + bob, RGB32(255, 232, 248));
    } else if (k == ENT_PLAYER_SHOT) {
        int pulse = ((frameTick >> 1) & 1);
        FillRectClip(fb_, sx - 1, sy - 1, 10, 10, RGB32(220, 62, 24));
        FillRectClip(fb_, sx, sy, 8, 8, RGB32(255, 168, 36));
        FillRectClip(fb_, sx + 2, sy + 2 - pulse, 4, 4, RGB32(255, 252, 210));
    } else if (k == ENT_BOSS_SHOT) {
        int bw = static_cast<int>(pool.w[id]);
        int bh = static_cast<int>(pool.h[id]);
        if (pool.flags[id] & EFLAG_BOSS_BARRIER) {
            // Move 8: Energy barrier pillar (first 0.55s pulsing telegraph outline, then blazing magenta/orange beam!)
            bool telegraphing = (pool.timer[id] < 0.55f);
            if (telegraphing) {
                if ((frameTick >> 1) & 1) {
                    DrawRectOutline(sx, sy, bw, bh, RGB32(255, 236, 72));
                    FillRectClip(fb_, sx + bw / 2 - 1, sy, 2, bh, RGB32(255, 180, 56));
                }
            } else {
                FillRectClip(fb_, sx, sy, bw, bh, RGB32(82, 16, 48));
                FillRectClip(fb_, sx + 2, sy, bw - 4, bh, RGB32(255, 58, 148));
                int glow = ((frameTick >> 1) & 1) ? 4 : 3;
                FillRectClip(fb_, sx + glow, sy, MaxVal(2, bw - glow * 2), bh, RGB32(255, 240, 210));
            }
        } else {
            uint32_t core = HazardCol::FILL;
            if (pool.flags[id] & EFLAG_BOSS_DEPTH)     core = RGB32(62, 218, 255);
            else if (pool.flags[id] & EFLAG_BOSS_BEAM) core = RGB32(214, 72, 255);
            else if (pool.flags[id] & EFLAG_BOSS_WAVE) core = RGB32(255, 148, 38);
            FillRectClip(fb_, sx, sy, bw, bh, HazardCol::OUTLINE);
            FillRectClip(fb_, sx + 1, sy + 1, bw - 2, bh - 2, core);
            FillRectClip(fb_, sx + 3, sy + 2, MaxVal(2, bw - 6), MaxVal(2, bh - 6), HazardCol::GLINT);
        }
    } else if (k == ENT_FLOAT_RAFT) {
        int rw = static_cast<int>(pool.w[id]);
        int rh = static_cast<int>(pool.h[id]);
        FillRectClip(fb_, sx, sy, rw, rh, RGB32(52, 34, 18));
        FillRectClip(fb_, sx + 1, sy + 1, rw - 2, 4, RGB32(224, 168, 82));
        FillRectClip(fb_, sx + 2, sy + 5, rw - 4, rh - 6, RGB32(98, 224, 242));
        for (int px = sx + 6; px < sx + rw - 4; px += 8) {
            FillRectClip(fb_, px, sy + 1, 2, 4, RGB32(118, 74, 34));
        }
    } else if (k == ENT_VEHICLE) {
        // Item 6: Rideable Hover-Skiff / Ore Minecart with glowing thrusters!
        int vw = static_cast<int>(pool.w[id]);
        int vh = static_cast<int>(pool.h[id]);
        bool active = (pool.flags[id] & EFLAG_ACTIVE_MECH) != 0;
        FillRectClip(fb_, sx, sy, vw, vh, RGB32(28, 32, 44));
        FillRectClip(fb_, sx + 1, sy + 1, vw - 2, 4, RGB32(255, 196, 52)); // Deck highlight
        FillRectClip(fb_, sx + 2, sy + 5, vw - 4, vh - 6, RGB32(84, 134, 198));
        // Wheels / hover nozzles
        uint32_t jetCol = active ? (((frameTick >> 1) & 1) ? RGB32(92, 255, 255) : RGB32(255, 220, 72)) : RGB32(128, 138, 158);
        FillRectClip(fb_, sx + 3, sy + vh - 2, 6, 3, jetCol);
        FillRectClip(fb_, sx + vw - 9, sy + vh - 2, 6, 3, jetCol);
        if (active) FillRectClip(fb_, sx - 4, sy + 4, 4, 3, RGB32(255, 180, 48));
    } else if (k == ENT_CHASER) {
        // Item 6: Menacing spinning spiked Mecha-Pursuer boulder!
        int cw = static_cast<int>(pool.w[id]);
        int ch = static_cast<int>(pool.h[id]);
        bool active = (pool.flags[id] & EFLAG_ACTIVE_MECH) != 0;
        int spin = static_cast<int>((frameTick >> 1) & 3u);
        FillRectClip(fb_, sx, sy, cw, ch, HazardCol::OUTLINE);
        FillRectClip(fb_, sx + 2, sy + 2, cw - 4, ch - 4, active ? RGB32(236, 48, 42) : RGB32(126, 62, 68));
        FillRectClip(fb_, sx + 5, sy + 5, cw - 10, ch - 10, RGB32(42, 22, 34));
        FillRectClip(fb_, sx + 7 + (spin & 1), sy + 7, 6, 5, active ? RGB32(255, 236, 62) : RGB32(180, 140, 92));
        // Outer saw teeth
        FillRectClip(fb_, sx - 2, sy + 4 + spin * 2, 3, 3, HazardCol::GLINT);
        FillRectClip(fb_, sx + cw - 1, sy + 4 + ((3 - spin) * 2), 3, 3, HazardCol::GLINT);
        FillRectClip(fb_, sx + 4 + spin * 2, sy - 2, 3, 3, HazardCol::GLINT);
    }
}

void Renderer::DrawBoss(const BossState& boss, int camX, int camY, float alpha, uint32_t frameTick) noexcept {
    if (!boss.active || boss.defeated) return;
    Vec2 ip = LerpVec2(boss.prevPos, boss.pos, alpha);
    int sx = FastFloor(ip.x) - camX;
    int sy = FastFloor(ip.y) - camY;
    int dirBack = (boss.facing < 0) ? 1 : -1;

    int w0 = (FastSin64(boss.tailPhase) * 2) >> 7;
    int w1 = Clamp((FastSin64(boss.tailPhase - 14u) * 4) >> 7, w0 - 2, w0 + 2);
    int tx0 = sx + ((boss.facing < 0) ? 31 : -5);
    int ty0 = sy + 20 + w0;
    int tx1 = tx0 + dirBack * 6;
    int ty1 = sy + 20 + w1;
    FillRectClip(fb_, tx0, ty0, 9, 8, RGB32(26, 16, 34));
    FillRectClip(fb_, tx0 + 1, ty0 + 1, 7, 6, (boss.arenaPhase >= 3) ? RGB32(218, 42, 62) : RGB32(168, 38, 56));
    FillRectClip(fb_, tx1, ty1, 8, 6, RGB32(26, 16, 34));
    FillRectClip(fb_, tx1 + 1, ty1 + 1, 6, 4, RGB32(246, 188, 52));

    bool hurtFlash = (boss.hurtTimer > 0.0f) && (((frameTick >> 1) & 1u) != 0u);
    uint32_t baseArmor = (boss.arenaPhase >= 3) ? RGB32(210, 32, 48) : ((boss.arenaPhase == 2) ? RGB32(178, 42, 78) : RGB32(164, 36, 54));
    uint32_t armor  = hurtFlash ? RGB32(255, 255, 255) : baseArmor;
    uint32_t trim   = hurtFlash ? RGB32(255, 232, 160) : RGB32(246, 182, 48);
    uint32_t dark   = RGB32(24, 16, 30);

    uint32_t crownCol = (boss.phase == BPHASE_RECOVER) ? RGB32(96, 255, 168) :
                        ((boss.phase == BPHASE_TELEGRAPH) ? RGB32(255, 250, 120) : trim);
    FillRectClip(fb_, sx + 7, sy - 3, 20, 5, dark);
    FillRectClip(fb_, sx + 8, sy - 2, 18, 3, crownCol);

    FillRectClip(fb_, sx, sy, 34, 30, dark);
    FillRectClip(fb_, sx + 2, sy + 2, 30, 26, armor);
    FillRectClip(fb_, sx + 6, sy + 14, 22, 12, RGB32(62, 52, 74));

    uint32_t visorCol = RGB32(255, 58, 58);
    if (boss.intent == INTENT_RETREAT)           visorCol = RGB32(68, 178, 255);
    else if (boss.intent == INTENT_PREPARE_JUMP) visorCol = RGB32(255, 236, 62);
    else if (boss.intent == INTENT_FLANK)        visorCol = RGB32(62, 252, 236);
    int vx = (boss.facing < 0) ? (sx + 4) : (sx + 18);
    FillRectClip(fb_, vx, sy + 6, 12, 5, dark);
    FillRectClip(fb_, vx + 1, sy + 7, 10, 3, visorCol);

    int stompOff = ((frameTick >> 3) & 1);
    FillRectClip(fb_, sx + 4, sy + 29 + stompOff, 9, 5, dark);
    FillRectClip(fb_, sx + 21, sy + 29 + (1 - stompOff), 9, 5, dark);
}

void Renderer::DrawHeartIcon(int x, int y, bool filled) noexcept {
    static const char* hSpr[7] = {
        ".##.##.", "#######", "#######", "#######", ".#####.", "..###..", "...#..."
    };
    uint32_t col = filled ? RGB32(246, 54, 72) : RGB32(74, 62, 76);
    for (int ry = 0; ry < 7; ++ry) {
        for (int rx = 0; rx < 7; ++rx) {
            if (hSpr[ry][rx] == '#') {
                PutPxClip(fb_, x + rx + 1, y + ry + 1, RGB32(18, 12, 22));
                PutPxClip(fb_, x + rx, y + ry, (filled && ry == 1 && rx == 1) ? RGB32(255, 200, 210) : col);
            }
        }
    }
}

void Renderer::DrawWorld(
    const TileMap& map,
    const PlayerState& player,
    const RoleDef& role,
    const EntityPool& pool,
    const SpatialGrid& grid,
    const ParticlePool& particles,
    const BossState* boss,
    Vec2 camPos,
    float alpha,
    uint32_t frameTick,
    const HudInfo& hud,
    RenderStats& stats,
    UiOverlay* ui
) noexcept {
    const int camX = FastFloor(camPos.x);
    const int camY = FastFloor(camPos.y);
    const int camTileX = camX >> 4;
    const int camTileY = camY >> 4;
    const int offX = camX - (camTileX << 4);
    const int offY = camY - (camTileY << 4);

    if (camTileX != cachedTileX_ || camTileY != cachedTileY_ ||
        map.visualVersion != cachedVersion_ || map.themeId != cachedTheme_) {
        RebuildStaticCache(map, camTileX, camTileY);
        ++stats.staticRebuilds;
    }

    // Fast 16-bit RGB565 -> 32-bit RGB888 scanline unpack into native 480x270 framebuffer
    for (int y = 0; y < LOGIC_H; ++y) {
        uint32_t* dst = fb_ + y * LOGIC_W;
        const uint16_t* src = staticCache_ + (y + offY) * CACHE_W + offX;
        for (int x = 0; x < LOGIC_W; ++x) dst[x] = Unpack565(src[x]);
    }

    // Dynamic visible tiles (currents, bubbles, rune labels, clue boards, delay countdown, portals!)
    const int txEnd = camTileX + VIEW_TILES_X;
    const int tyEnd = camTileY + VIEW_TILES_Y;

    for (int ty = camTileY; ty <= tyEnd; ++ty) {
        for (int tx = camTileX; tx <= txEnd; ++tx) {
            if (!map.InBounds(tx, ty)) continue;
            int sx = tx * TILE_SIZE - camX;
            int sy = ty * TILE_SIZE - camY;
            uint8_t t = map.GetBase(tx, ty);
            uint8_t d = map.GetDyn(tx, ty);

            if (map.HasGem(tx, ty)) {
                DrawGem(sx, sy, map.gemKindMap[map.Index(tx, ty)], frameTick);
            }

            if ((t == TILE_BRICK || t == TILE_QBLOCK) && d > DYN_INTACT && d <= DYN_BOUNCE_MAX) {
                int lift = (d > 5) ? (DYN_BOUNCE_MAX - d) : d;
                int by = sy - lift;
                const uint32_t* src = atlas_.pixels[t];
                for (int r = 0; r < TILE_SIZE; ++r) {
                    int py = by + r;
                    if (static_cast<unsigned>(py) >= static_cast<unsigned>(LOGIC_H)) continue;
                    for (int c = 0; c < TILE_SIZE; ++c) {
                        int px = sx + c;
                        if (static_cast<unsigned>(px) < static_cast<unsigned>(LOGIC_W)) {
                            fb_[py * LOGIC_W + px] = src[r * TILE_SIZE + c];
                        }
                    }
                }
            } else if (t == TILE_CURRENT_R || t == TILE_CURRENT_L) {
                int dir = ((t == TILE_CURRENT_R) ^ map.currentsReversed) ? 1 : -1;
                int shift = static_cast<int>((frameTick >> 1) & 15u);
                int cx = sx + ((dir > 0) ? shift : (15 - shift));
                FillRectClip(fb_, cx, sy + 5, 3, 2, RGB32(180, 246, 255));
                FillRectClip(fb_, sx + ((cx - sx + 8) & 15), sy + 11, 3, 2, RGB32(180, 246, 255));
            } else if (t == TILE_CURRENT_U) {
                int shift = static_cast<int>((frameTick >> 1) & 15u);
                FillRectClip(fb_, sx + 4, sy + (15 - shift), 2, 4, RGB32(198, 252, 255));
                FillRectClip(fb_, sx + 10, sy + ((15 - shift + 8) & 15), 2, 4, RGB32(198, 252, 255));
            } else if (t == TILE_BUBBLE) {
                int b1y = sy + 14 - static_cast<int>((frameTick >> 1) % 14u);
                int b2y = sy + 14 - static_cast<int>(((frameTick >> 1) + 7u) % 14u);
                FillRectClip(fb_, sx + 4, b1y, 4, 4, RGB32(168, 248, 255));
                PutPxClip(fb_, sx + 5, b1y + 1, RGB32(255, 255, 255));
                FillRectClip(fb_, sx + 10, b2y, 3, 3, RGB32(168, 248, 255));
            } else if (t == TILE_CLUE_WALL) {
                DrawPuzzleBoard(map, sx, sy, hud.lang, ui);
            } else if (IsTileRuneSwitch(t)) {
                int idx = static_cast<int>(t - TILE_RUNE_SW_1);
                char lbl[8] = {};
                if (map.puzzleMode == PUZ_SEQUENCE)        std::snprintf(lbl, sizeof(lbl), "%d", idx + 1);
                else if (map.puzzleMode == PUZ_3SAT)       std::snprintf(lbl, sizeof(lbl), "X%d", idx + 1);
                else if (map.puzzleMode == PUZ_SUBSET_SUM) std::snprintf(lbl, sizeof(lbl), "+%d", TileMap::kSubsetWeights[idx]);
                uint32_t col = (d == DYN_SWITCH_ON) ? RGB32(96, 255, 148) : RGB32(255, 242, 160);
                if (ui) ui->PushText(sx + 8, sy - 9, lbl, col, 0, true, UI_ALIGN_CENTER);
                else    DrawText(sx + 2, sy - 9, lbl, col, 1, true);
            } else if (t == TILE_DELAY_PAD && map.delayTriggered && !map.delayCompleted) {
                char cd[16];
                std::snprintf(cd, sizeof(cd), "%.1fS", map.delayTimer);
                if (ui) ui->PushText(sx + 8, sy - 10, cd, RGB32(255, 226, 72), 0, true, UI_ALIGN_CENTER);
                else    DrawText(sx - 2, sy - 10, cd, RGB32(255, 226, 72), 1, true);
            } else if (t == TILE_CHECKPOINT) {
                bool active = (d == DYN_SPENT);
                FillRectClip(fb_, sx + 7, sy + 1, 2, 15, RGB32(226, 226, 236));
                int wave = ((frameTick >> 3) & 1);
                FillRectClip(fb_, sx + 9, sy + 2 + wave, 6, 5, active ? RGB32(62, 244, 118) : RGB32(246, 178, 52));
                PutPxClip(fb_, sx + 7, sy, RGB32(255, 240, 120));
            } else if (t == TILE_GOAL) {
                int pulse = (FastSin64(frameTick >> 1) * 2) >> 7;
                FillRectClip(fb_, sx + 1, sy - 14, 14, 30, RGB32(42, 28, 68));
                FillRectClip(fb_, sx + 3, sy - 12, 10, 26, RGB32(255, 206, 56));
                FillRectClip(fb_, sx + 5, sy - 10 + (pulse >> 1), 6, 22, RGB32(118, 248, 255));
                FillRectClip(fb_, sx + 7, sy - 6, 2, 14, RGB32(255, 255, 255));
            } else if (t == TILE_SECRET_GOAL) {
                // Purple Starlight Secret Exit Portal (Item 6!)
                int pulse = (FastSin64(frameTick >> 1) * 2) >> 7;
                FillRectClip(fb_, sx + 1, sy - 14, 14, 30, RGB32(48, 16, 72));
                FillRectClip(fb_, sx + 3, sy - 12, 10, 26, RGB32(214, 88, 255));
                FillRectClip(fb_, sx + 5, sy - 10 + (pulse >> 1), 6, 22, RGB32(255, 224, 96));
                FillRectClip(fb_, sx + 7, sy - 6, 2, 14, RGB32(255, 255, 255));
            } else if (t == TILE_SIGN) {
                // Subtle golden bobbing '?' beacon above signpost so players spot tutorials immediately!
                int bob = ((frameTick >> 4) & 1);
                FillRectClip(fb_, sx + 6, sy - 4 - bob, 4, 3, RGB32(255, 232, 92));
            }
        }
    }

    // Visible entities via SpatialGrid O(visible)
    AABB camBox = {camPos.x - 32.0f, camPos.y - 32.0f, static_cast<float>(LOGIC_W + 64), static_cast<float>(LOGIC_H + 64)};
    int visEnts = 0;
    grid.QueryAABB(camBox, [&](uint16_t id) -> bool {
        if (!pool.active[id]) return true;
        int sx = FastFloor(Lerp(pool.prevX[id], pool.posX[id], alpha)) - camX;
        int sy = FastFloor(Lerp(pool.prevY[id], pool.posY[id], alpha)) - camY;
        DrawEntity(pool, id, sx, sy, frameTick);
        ++visEnts;
        return true;
    });
    stats.visibleEnts = visEnts;

    if (boss && boss->active) {
        DrawBoss(*boss, camX, camY, alpha, frameTick);
    }

    for (int i = 0; i < particles.count; ++i) {
        FillRectClip(fb_, FastFloor(particles.x[i]) - camX, FastFloor(particles.y[i]) - camY,
                     particles.size[i], particles.size[i], particles.color[i]);
    }

    // Little Dinosaur Protagonist + Seamless 4-Segment Wagging Tail
    if (player.alive) {
        bool flashHide = (player.invulnTimer > 0.0f) && (((frameTick >> 2) & 1u) != 0u);
        if (!flashHide) {
            Vec2 interp = LerpVec2(player.prevPos, player.pos, alpha);
            int px = FastFloor(interp.x) - camX;
            int py = FastFloor(interp.y) - camY;
            DrawLittleDinosaur(
                fb_, px, py,
                player.facing, player.gravDir, role.styleId,
                player.walkPhase, player.tailPhase,
                player.vel.x, player.vel.y,
                player.onGround, player.inWater,
                player.tailExcite, frameTick,
                (role.abil & kFlipGrav) != 0,
                player.onFlipPad
            );
            if (player.hasWeapon && player.weaponCooldown <= 0.0f) {
                int fx = px + ((player.facing > 0) ? 13 : -2);
                int fy = py + ((player.gravDir > 0) ? 5 : 8);
                FillRectClip(fb_, fx, fy, 3, 3, RGB32(255, 198, 48));
                PutPxClip(fb_, fx + 1, fy + 1, RGB32(255, 255, 230));
            }
        }
    }

    // ---- Top HUD Bar (480px wide, crisp native 1080p bilingual text via UiOverlay!) ----
    for (int y = 0; y < 18; ++y) {
        uint32_t* row = fb_ + y * LOGIC_W;
        for (int x = 0; x < LOGIC_W; ++x) row[x] = BlendHalf(row[x], RGB32(12, 16, 28));
    }
    for (int h = 0; h < player.maxHp; ++h) DrawHeartIcon(4 + h * 9, 5, h < player.hp);

    char buf[96];
    const TextId roleNameIds[3] = {T_ROLE_NAME_0, T_ROLE_NAME_1, T_ROLE_NAME_2};
    const TextId lvlNameIds[MAX_LEVELS] = {T_LVL_NAME_0, T_LVL_NAME_1, T_LVL_NAME_2, T_LVL_NAME_3, T_LVL_NAME_4, T_LVL_NAME_5};

    if (hud.swapCooldown > 0.0f) {
        std::snprintf(buf, sizeof(buf), "[%d]%s(%.1fs)", hud.roleIdx + 1,
                      Tr(hud.lang, roleNameIds[Clamp(hud.roleIdx, 0, 2)]), hud.swapCooldown);
    } else {
        std::snprintf(buf, sizeof(buf), "[%d]%s", hud.roleIdx + 1,
                      Tr(hud.lang, roleNameIds[Clamp(hud.roleIdx, 0, 2)]));
    }
    if (ui) ui->PushText(36, 4, buf, kDinoPalettes[role.styleId].highlight, 1, true);
    else    DrawText(36, 5, role.displayName, kDinoPalettes[role.styleId].highlight, 1, true);

    if (player.hasWeapon) {
        if (player.weaponCooldown <= 0.0f) {
            if (ui) ui->PushText(124, 4, Tr(hud.lang, T_HUD_FIRE_OK), RGB32(255, 196, 56), 1, true);
            else    DrawText(124, 5, "[F]FIRE:OK", RGB32(255, 196, 56), 1, true);
        } else {
            std::snprintf(buf, sizeof(buf), Tr(hud.lang, T_HUD_CD_FMT), player.weaponCooldown);
            if (ui) ui->PushText(124, 4, buf, RGB32(255, 108, 78), 1, true);
            else    DrawText(124, 5, buf, RGB32(255, 108, 78), 1, true);
        }
    } else {
        std::snprintf(buf, sizeof(buf), Tr(hud.lang, T_HUD_GEM_FMT), hud.gemsCollected, hud.gemsTotal);
        if (ui) ui->PushText(124, 4, buf, RGB32(255, 224, 82), 1, true);
        else    DrawText(124, 5, buf, RGB32(255, 224, 82), 1, true);
    }

    int mins = static_cast<int>(hud.levelTimeSec) / 60;
    int secs = static_cast<int>(hud.levelTimeSec) % 60;
    int tenths = static_cast<int>(hud.levelTimeSec * 10.0f) % 10;
    std::snprintf(buf, sizeof(buf), "%02d:%02d.%d", mins, secs, tenths);
    if (ui) ui->PushText(206, 4, buf, RGB32(236, 244, 255), 1, true);
    else    DrawText(206, 5, buf, RGB32(236, 244, 255), 1, true);

    if (boss && boss->active) {
        char bossLbl[32];
        std::snprintf(bossLbl, sizeof(bossLbl), "%s P%u", Tr(hud.lang, T_HUD_BOSS), boss->arenaPhase);
        if (ui) ui->PushText(268, 4, bossLbl, RGB32(255, 118, 92), 1, true);
        else    DrawText(268, 5, "BOSS", RGB32(255, 118, 92), 1, true);
        int bx = 314, by = 5, bw = 156, bh = 8;
        DrawRectOutline(bx, by, bw, bh, RGB32(255, 214, 128));
        int fw = (boss->hp * (bw - 2)) / MaxVal(1, boss->maxHp);
        uint32_t barCol = (boss->arenaPhase >= 3) ? RGB32(255, 72, 168) : RGB32(246, 56, 52);
        DrawRect(bx + 1, by + 1, fw, bh - 2, barCol);
    } else if ((role.abil & kSwim) && (player.inWater || player.breath < role.breathMax - 0.5f)) {
        const char* o2Txt = player.waterBoosting ? Tr(hud.lang, T_HUD_BOOST) : Tr(hud.lang, T_HUD_O2);
        uint32_t o2Col = player.waterBoosting ? RGB32(255, 236, 82) : RGB32(118, 242, 255);
        if (ui) ui->PushText(286, 4, o2Txt, o2Col, 1, true);
        else    DrawText(286, 5, player.waterBoosting ? "BOOST!" : "O2", o2Col, 1, true);
        int barX = 336, barY = 5, barW = 132, barH = 7;
        DrawRectOutline(barX, barY, barW, barH, RGB32(200, 240, 255));
        float ratio = Clamp(player.breath / MaxVal(1.0f, role.breathMax), 0.0f, 1.0f);
        DrawRect(barX + 1, barY + 1, static_cast<int>(ratio * (barW - 2)), barH - 2,
                 (player.breath < 12.0f) ? HazardCol::FILL : RGB32(62, 224, 255));
    } else {
        const char* lvTitle = Tr(hud.lang, lvlNameIds[Clamp(hud.levelIdx, 0, MAX_LEVELS - 1)]);
        if (ui) ui->PushText(474, 4, lvTitle, RGB32(204, 218, 238), 0, true, UI_ALIGN_RIGHT);
        else    DrawText(280, 5, map.name, RGB32(204, 218, 238), 1, true);
    }

    // ---- Auto-Fitted Upper-Center Banners (Item 4 & 13: NEVER overflow their box!) ----
    auto emitBanner = [&](const char* txt, uint32_t fill, uint32_t border, uint32_t tcol) {
        if (ui) {
            ui->PushBanner(LOGIC_W / 2, 22, LOGIC_W - 28, txt, fill, border, tcol, 1);
        } else {
            int bw = Clamp(static_cast<int>(std::strlen(txt)) * 6 + 16, 120, LOGIC_W - 12);
            int bx = (LOGIC_W - bw) / 2;
            DrawRect(bx, 21, bw, 15, fill);
            DrawRectOutline(bx, 21, bw, 15, border);
            DrawText(bx + 8, 25, txt, tcol, 1, true);
        }
    };

    if (player.cooldownWarnTimer > 0.0f) {
        std::snprintf(buf, sizeof(buf), Tr(hud.lang, T_BANNER_COOLDOWN_FMT), player.weaponCooldown);
        emitBanner(buf, RGB32(72, 16, 16), RGB32(255, 118, 62), RGB32(255, 224, 138));
    } else if (map.delayTriggered && !map.delayCompleted) {
        std::snprintf(buf, sizeof(buf), Tr(hud.lang, T_BANNER_DELAY_FMT), map.delayTimer);
        emitBanner(buf, RGB32(58, 38, 12), RGB32(255, 206, 62), RGB32(255, 238, 128));
    } else if (hud.puzzleBannerT > 0.0f && hud.puzzleBannerText[0]) {
        emitBanner(hud.puzzleBannerText, RGB32(20, 44, 58), RGB32(96, 248, 255), RGB32(198, 255, 220));
    } else if (hud.checkpointBannerT > 0.0f) {
        emitBanner(Tr(hud.lang, T_BANNER_CHECKPOINT), RGB32(20, 48, 34), RGB32(82, 248, 134), RGB32(138, 255, 168));
    } else if (hud.showcaseBannerT > 0.0f) {
        emitBanner(Tr(hud.lang, T_BANNER_SHOWCASE), RGB32(34, 24, 58), RGB32(142, 242, 255), RGB32(198, 252, 255));
    }

    // ---- In-World Tutorial Signpost Auto-Fit Popup at Bottom-Center (Item 7 & Item 4!) ----
    if (hud.nearbySignIdx >= 0 && hud.nearbySignIdx < 10 && ui) {
        UiCmd* sp = ui->BeginAutoPanel(LOGIC_W / 2, LOGIC_H - 6, LOGIC_W - 24,
                                       RGB32(20, 26, 42), RGB32(255, 214, 78), true, true);
        UiOverlay::AddPanelLine(sp, Tr(hud.lang, T_SIGN_TITLE), RGB32(255, 230, 88), 0);
        UiOverlay::AddPanelLine(sp, Tr(hud.lang, static_cast<TextId>(T_SIGN_0 + hud.nearbySignIdx)),
                                RGB32(236, 246, 255), 0);
    }

    if (hud.debugOverlay) {
        DrawDebugOverlay(map, player, role, pool, grid, boss, camPos, hud, stats, ui);
    }
}

void Renderer::DrawDebugOverlay(
    const TileMap& map,
    const PlayerState& player,
    const RoleDef& role,
    const EntityPool& pool,
    const SpatialGrid& grid,
    const BossState* boss,
    Vec2 camPos,
    const HudInfo& hud,
    const RenderStats& stats,
    UiOverlay* ui
) noexcept {
    int camX = FastFloor(camPos.x);
    int camY = FastFloor(camPos.y);

    DrawRectOutline(FastFloor(hud.camDeadX), FastFloor(hud.camDeadY),
                    FastFloor(hud.camDeadW), FastFloor(hud.camDeadH), RGB32(220, 220, 220));

    int px = FastFloor(player.pos.x) - camX;
    int py = FastFloor(player.pos.y) - camY;
    DrawRectOutline(px, py, static_cast<int>(player.w), static_cast<int>(player.h), RGB32(64, 255, 96));

    AABB camBox = {camPos.x, camPos.y, static_cast<float>(LOGIC_W), static_cast<float>(LOGIC_H)};
    grid.QueryAABB(camBox, [&](uint16_t id) -> bool {
        if (!pool.active[id]) return true;
        DrawRectOutline(FastFloor(pool.posX[id]) - camX, FastFloor(pool.posY[id]) - camY,
                        static_cast<int>(pool.w[id]), static_cast<int>(pool.h[id]), RGB32(255, 64, 64));
        return true;
    });

    if (boss && boss->active) {
        int tx = FastFloor(boss->predictedTarget.x) - camX;
        int ty = FastFloor(boss->predictedTarget.y) - camY;
        DrawRectOutline(tx - 5, ty - 5, 11, 11, RGB32(72, 252, 255));
        DrawRect(tx - 7, ty, 15, 1, RGB32(72, 252, 255));
        DrawRect(tx, ty - 7, 1, 15, RGB32(72, 252, 255));
    }

    char l0[96], l1[96], l2[96], l3[96], l4[96];
    std::snprintf(l0, sizeof(l0), "FPS:%4.1f UPD:%4.0fus RND:%4.0fus [%s]",
                  stats.fps, stats.updateUs, stats.renderUs,
                  hud.presenterName ? hud.presenterName : "SW");
    std::snprintf(l1, sizeof(l1), "ALLOC/FRM:%llu MAX:%llu SEED:%u",
                  static_cast<unsigned long long>(stats.frameAllocs),
                  static_cast<unsigned long long>(stats.maxFrameAllocs), hud.runSeed);
    std::snprintf(l2, sizeof(l2), "POS:%d,%d VEL:%d,%d G:%+d GND:%d WTR:%d",
                  static_cast<int>(player.pos.x), static_cast<int>(player.pos.y),
                  static_cast<int>(player.vel.x), static_cast<int>(player.vel.y),
                  static_cast<int>(player.gravDir), player.onGround ? 1 : 0, player.inWater ? 1 : 0);
    if (boss && boss->active) {
        if (boss->aiMode == BOSS_AI_HYBRID_NN) {
            std::snprintf(l3, sizeof(l3), "BOSS P%u [HYB12] ROLL:%+.2f INT:%s",
                          boss->arenaPhase, boss->lastRolloutScore, IntentName(boss->intent));
        } else {
            std::snprintf(l3, sizeof(l3), "BOSS P%u MKV:%s(%.0f%%) INT:%s",
                          boss->arenaPhase, Action8Name(static_cast<PlayerAction8>(boss->predNextAct)),
                          boss->predNextProb * 100.0f, IntentName(boss->intent));
        }
        std::snprintf(l4, sizeof(l4), "MOVE:%s ENTROPY:%.2f BITS",
                      BossMoveName(boss->currentMove), boss->ComputeMoveEntropy());
    } else {
        std::snprintf(l3, sizeof(l3), "BST:%d WPN:%d ABIL:0x%02X",
                      player.waterBoosting ? 1 : 0, player.hasWeapon ? 1 : 0, role.abil);
        std::snprintf(l4, sizeof(l4), "FLOOD:%d REV:%d PUZ:%d (F1:OFF)",
                      map.floodActive ? 1 : 0, map.currentsReversed ? 1 : 0, map.puzzleSolved ? 1 : 0);
    }

    if (ui) {
        UiCmd* p = ui->BeginAutoPanel(6, 22, 260, RGB32(10, 12, 22), RGB32(72, 232, 142), false, false);
        UiOverlay::AddPanelLine(p, l0, RGB32(130, 255, 160), 0);
        UiOverlay::AddPanelLine(p, l1, (stats.frameAllocs == 0) ? RGB32(130, 255, 240) : RGB32(255, 90, 90), 0);
        UiOverlay::AddPanelLine(p, l2, RGB32(255, 242, 160), 0);
        UiOverlay::AddPanelLine(p, l3, RGB32(118, 248, 255), 0);
        UiOverlay::AddPanelLine(p, l4, RGB32(255, 196, 128), 0);
    } else {
        DrawRect(4, 20, 236, 62, RGB32(10, 12, 22));
        DrawRectOutline(4, 20, 236, 62, RGB32(72, 232, 142));
        DrawText(8, 24, l0, RGB32(130, 255, 160), 1, false);
        DrawText(8, 34, l1, (stats.frameAllocs == 0) ? RGB32(130, 255, 240) : RGB32(255, 90, 90), 1, false);
        DrawText(8, 44, l2, RGB32(255, 242, 160), 1, false);
        DrawText(8, 54, l3, RGB32(118, 248, 255), 1, false);
        DrawText(8, 64, l4, RGB32(255, 196, 128), 1, false);
    }
}

} // namespace dino
