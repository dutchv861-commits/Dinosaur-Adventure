#pragma once

#include "core/types.hpp"
#include "core/i18n.hpp"
#include "ability/ability.hpp"
#include "world/tilemap.hpp"
#include "entity/entity_pool.hpp"
#include "entity/spatial_grid.hpp"
#include "physics/physics.hpp"
#include "boss/boss_ai.hpp"
#include "render/sprites.hpp"
#include "render/ui_overlay.hpp"
#include <cstdint>

namespace dino {

struct RenderStats {
    float    fps            = 60.0f;
    float    updateUs       = 0.0f;
    float    renderUs       = 0.0f;
    uint64_t frameAllocs    = 0;
    uint64_t maxFrameAllocs = 0;
    int      visibleEnts    = 0;
    int      staticRebuilds = 0;
};

struct HudInfo {
    int      levelIdx          = 0;
    int      roleIdx           = 0;
    int      gemsCollected     = 0;
    int      gemsTotal         = 0;
    uint32_t runSeed           = 1337u;
    float    levelTimeSec      = 0.0f;
    float    swapCooldown      = 0.0f;
    float    showcaseBannerT   = 0.0f;
    float    checkpointBannerT = 0.0f;
    float    puzzleBannerT     = 0.0f;
    char     puzzleBannerText[160] = {};
    int      nearbySignIdx     = -1; // >= 0 when standing next to an in-world tutorial signpost!
    Language lang              = LANG_ZH;
    bool     debugOverlay      = false;
    bool     muted             = false;
    const char* presenterName  = "GDI-SW";
    float    camDeadX          = 0.0f;
    float    camDeadY          = 0.0f;
    float    camDeadW          = 0.0f;
    float    camDeadH          = 0.0f;
};

// Ultra-low-footprint 16:9 software pixel renderer (480x270 native -> exact 4x integer scale to 1920x1080!)
// Uses a compact 16-bit RGB565 static tile cache (~279 KB) so total Renderer static RAM is ~826 KB (< 1 MB total engine!)
// and pushes crisp bilingual UTF-8 UI & auto-fit panels into an optional UiOverlay (zero heap allocations per frame).
class Renderer {
public:
    void Init() noexcept;

    const uint32_t* Framebuffer() const noexcept { return fb_; }
    uint32_t*       FramebufferMut() noexcept    { return fb_; }

    void Clear(uint32_t color) noexcept;
    void DrawRect(int x, int y, int w, int h, uint32_t color) noexcept;
    void DrawRectOutline(int x, int y, int w, int h, uint32_t color) noexcept;
    void DrawText(int x, int y, const char* text, uint32_t color, int scale = 1, bool shadow = true) noexcept;

    void DrawWorld(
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
        UiOverlay* ui = nullptr
    ) noexcept;

    void InvalidateStaticCache() noexcept { cachedVersion_ = 0; }

private:
    static constexpr int CACHE_TILES_X = VIEW_TILES_X + 1; // 31 tiles = 496 px (>= 480 + 15)
    static constexpr int CACHE_TILES_Y = VIEW_TILES_Y + 1; // 18 tiles = 288 px (>= 270 + 15)
    static constexpr int CACHE_W       = CACHE_TILES_X * TILE_SIZE;
    static constexpr int CACHE_H       = CACHE_TILES_Y * TILE_SIZE;

    uint32_t  fb_[LOGIC_W * LOGIC_H];           // 506 KB (32-bit native 480x270 framebuffer)
    uint16_t  staticCache_[CACHE_W * CACHE_H];  // 279 KB (16-bit RGB565 static tile cache)
    uint16_t  skyLut565_[LOGIC_H];
    TileAtlas atlas_;                           // 38 KB (pre-baked 16x16 tiles)

    int       cachedTileX_   = -999;
    int       cachedTileY_   = -999;
    uint32_t  cachedVersion_ = 0;
    uint8_t   cachedTheme_   = 0xFF;

    void RebuildStaticCache(const TileMap& map, int camTileX, int camTileY) noexcept;
    void BlitTileOpaque565(int dx, int dy, TileId tid) noexcept;
    void BlitTileMasked565(int dx, int dy, TileId tid) noexcept;
    void DrawEntity(const EntityPool& pool, uint16_t id, int sx, int sy, uint32_t frameTick) noexcept;
    void DrawBoss(const BossState& boss, int camX, int camY, float alpha, uint32_t frameTick) noexcept;
    void DrawPuzzleBoard(const TileMap& map, int sx, int sy, Language lang, UiOverlay* ui) noexcept;
    void DrawGem(int sx, int sy, uint8_t kind, uint32_t frameTick) noexcept;
    void DrawHeartIcon(int x, int y, bool filled) noexcept;
    void DrawDebugOverlay(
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
    ) noexcept;
};

} // namespace dino
