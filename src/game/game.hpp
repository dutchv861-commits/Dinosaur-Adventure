#pragma once

#include "core/types.hpp"
#include "core/clock.hpp"
#include "core/input.hpp"
#include "core/config.hpp"
#include "core/i18n.hpp"
#include "math/rng.hpp"
#include "ability/ability.hpp"
#include "world/tilemap.hpp"
#include "entity/entity_pool.hpp"
#include "entity/spatial_grid.hpp"
#include "physics/physics.hpp"
#include "boss/boss_ai.hpp"
#include "boss/replay.hpp"
#include "render/renderer.hpp"
#include "render/ui_overlay.hpp"
#include "audio/audio.hpp"
#include "platform/platform.hpp"
#include "game/camera.hpp"

namespace dino {

enum GameScreen : uint8_t {
    SCR_TITLE = 0,
    SCR_ROLE_SELECT,
    SCR_ROLE_GUIDE, // Items 7 & 12: 3-Role Ability Guide + Mechanics/Puzzle Manual
    SCR_PLAYING,
    SCR_PAUSED,
    SCR_KEY_REMAP,
    SCR_LEVEL_CLEAR
};

class Game {
public:
    bool Init(IPlatform* customPlatform = nullptr) noexcept;
    void Run() noexcept;
    void Shutdown() noexcept;

    bool LoadLevel(int levelIdx, int roleIdx, uint32_t seed = 1337u, bool interactiveDialogOnFail = true) noexcept;
    void StepGameplayTick(const InputState& in) noexcept;

    const PlayerState& GetPlayer() const noexcept { return player_; }
    const TileMap&     GetMap() const noexcept    { return map_; }
    const BossState&   GetBoss() const noexcept   { return boss_; }
    const Renderer&    GetRenderer() const noexcept { return renderer_; }
    const UiOverlay&   GetUiOverlay() const noexcept { return ui_; }

    // Diagnostic/test helper to render any screen directly (used for 1080p bilingual screenshot verification)
    void RenderScreenForSnapshot(GameScreen scr, Language lang, int guidePage = 0) noexcept;

private:
    IPlatform*    platform_ = &GetDefaultPlatform();
    Renderer      renderer_;
    UiOverlay     ui_;
    AudioSystem   audio_;
    FixedClock    clock_;
    SaveData      save_;

    TileMap       map_;
    EntityPool    entities_;
    SpatialGrid   grid_;
    ParticlePool  particles_;
    PlayerState   player_;
    BossState     boss_;
    SeededRng     rng_;
    ReplayRecord  replay_;
    Camera        camera_;
    InputState    input_;
    RenderStats   stats_;

    GameScreen    screen_            = SCR_TITLE;
    GameScreen    remapReturnScreen_ = SCR_TITLE;
    GameScreen    guideReturnScreen_ = SCR_TITLE;
    int           guidePage_         = 0;
    int           selectedRole_      = 0;
    int           selectedLevel_     = 0;
    int           menuCursor_        = 0;
    bool          waitingForKey_     = false;
    bool          debugOverlay_      = false;
    bool          wantQuit_          = false;
    bool          clearedViaSecret_  = false;
    bool          chaseAnnounced_    = false;
    bool          vehicleAnnounced_  = false;

    uint32_t      runSeed_           = 1337u;
    float         cpX_               = 32.0f;
    float         cpY_               = 160.0f;
    int8_t        cpGravDir_         = 1;
    float         respawnTimer_      = 0.0f;
    float         roleSwapCooldown_  = 0.0f;
    float         levelTimeSec_      = 0.0f;
    uint32_t      levelTicks_        = 0;
    uint32_t      frameTick_         = 0;
    float         showcaseBannerT_   = 0.0f;
    float         checkpointBannerT_ = 0.0f;
    float         puzzleBannerT_     = 0.0f;
    char          puzzleBannerText_[160] = {};
    float         sysNoticeTimer_    = 0.0f;
    TextId        sysNoticeId_       = T_COUNT;
    uint32_t      sysNoticeParam_    = 0u;
    bool          sysNoticeIsWarn_   = false;
    bool          showcaseTriggered_ = false;
    int           gemsInRun_         = 0;

    struct InitialEnemy {
        EntityKind kind;
        float x, y, w, h, vx;
    };
    InitialEnemy  initEnemies_[128];
    int           initEnemyCount_ = 0;

    Language CurrentLang() const noexcept { return (save_.lang == LANG_EN) ? LANG_EN : LANG_ZH; }
    void ToggleLanguage() noexcept;
    void CycleDisplayMode() noexcept;
    void ToggleFullscreen() noexcept;
    void PersistSaveSafe() noexcept;

    void SnapshotInitialEnemies() noexcept;
    void RestoreInitialEnemies() noexcept;
    void SwitchRoleAnytime(int newRoleIdx) noexcept;
    float GetRoleSwapCooldown() const noexcept { return roleSwapCooldown_; }
    void ShowPuzzleBanner(const char* text, float dur = 2.4f) noexcept;
    void ShowSystemNotice(TextId id, float durSec = 8.0f, bool isWarn = false, uint32_t param = 0u) noexcept;
    void DrawSystemNoticeOverlay() noexcept;
    void HandleTileActionResult(int res, float fx, float fy) noexcept;
    void DamagePlayer(int amount, float knockDirX) noexcept;
    void KillPlayer() noexcept;
    void RespawnAtCheckpoint(bool keepWeapon = true) noexcept;
    void EmitBurst(float x, float y, uint32_t col, int count, uint8_t useGrav = 1) noexcept;

    void UpdateFixedTick() noexcept;
    void UpdateTitleMenu() noexcept;
    void UpdateRoleSelect() noexcept;
    void UpdateRoleGuide() noexcept;
    void UpdatePauseMenu() noexcept;
    void UpdateKeyRemap() noexcept;
    void UpdateLevelClear() noexcept;

    void RenderFrame(float alpha) noexcept;
    void DrawTitleScreen() noexcept;
    void DrawRoleSelectScreen() noexcept;
    void DrawRoleGuideScreen() noexcept;
    void DrawPauseOverlay() noexcept;
    void DrawKeyRemapScreen() noexcept;
    void DrawLevelClearScreen() noexcept;
};

// Static BSS Game storage lives in game.cpp (same TU as all Game methods) to guarantee
// sizeof(storage) == sizeof(Game) even under broken incremental header tracking.
Game* CreateStaticGameInstance() noexcept;
void  DestroyStaticGameInstance(Game* g) noexcept;

} // namespace dino
