#include "game/game.hpp"
#include "core/alloc_tracker.hpp"
#include "core/log.hpp"
#include "world/level_loader.hpp"
#include "math/math_util.hpp"
#include <cstdio>
#include <cstring>
#include <new>

namespace dino {

namespace {

// Zero-initialized static BSS storage co-located in the SAME translation unit as all Game methods:
//  1) Zero heap allocations (~987 KB static RAM, 0 bytes of bloated .data on disk)
//  2) Avoids MSVC 19.52's static-init .data truncation bug on large composite objects
//  3) Eliminates any possibility of cross-TU sizeof(Game) mismatch vs main.cpp!
alignas(Game) unsigned char g_gameStorage[sizeof(Game)];
static_assert(sizeof(g_gameStorage) == sizeof(Game), "g_gameStorage must match sizeof(Game) exactly");

constexpr const char* kLevelFiles[MAX_LEVELS] = {
    "levels/level1.txt",
    "levels/level2.txt",
    "levels/level3.txt",
    "levels/level4.txt",
    "levels/level5.txt",
    "levels/level6_boss.txt"
};

constexpr TextId kLevelNameIds[MAX_LEVELS] = {
    T_LVL_NAME_0, T_LVL_NAME_1, T_LVL_NAME_2, T_LVL_NAME_3, T_LVL_NAME_4, T_LVL_NAME_5
};

constexpr TextId kRoleNameIds[NUM_ROLES] = {
    T_ROLE_NAME_0, T_ROLE_NAME_1, T_ROLE_NAME_2
};

constexpr TextId kRoleTagIds[NUM_ROLES] = {
    T_ROLE_TAG_0, T_ROLE_TAG_1, T_ROLE_TAG_2
};

constexpr TextId kActionNameIds[ACT_COUNT] = {
    T_ACT_0, T_ACT_1, T_ACT_2, T_ACT_3, T_ACT_4,
    T_ACT_5, T_ACT_6, T_ACT_7, T_ACT_8, T_ACT_9
};

constexpr TextId kDisplayModeIds[DISP_MODE_COUNT] = {
    T_DISP_1080_WIN, T_DISP_1080_FULL, T_DISP_1080_EXCL, T_DISP_720_WIN
};

} // namespace

void Game::ShowSystemNotice(TextId id, float durSec, bool isWarn, uint32_t param) noexcept {
    sysNoticeId_     = id;
    sysNoticeTimer_  = durSec;
    sysNoticeIsWarn_ = isWarn;
    sysNoticeParam_  = param;
}

void Game::DrawSystemNoticeOverlay() noexcept {
    if (sysNoticeTimer_ <= 0.0f || sysNoticeId_ >= T_COUNT) return;
    const Language lang = CurrentLang();
    char msg[200] = {};
    if (sysNoticeId_ == T_BANNER_SAVE_MIGRATED) {
        std::snprintf(msg, sizeof(msg), Tr(lang, sysNoticeId_), sysNoticeParam_);
    } else {
        std::snprintf(msg, sizeof(msg), "%s", Tr(lang, sysNoticeId_));
    }

    int anchorY = (screen_ == SCR_TITLE) ? 202 : 24;
    uint32_t fillCol   = sysNoticeIsWarn_ ? RGB32(72, 22, 16)  : RGB32(14, 46, 36);
    uint32_t borderCol = sysNoticeIsWarn_ ? RGB32(255, 118, 62): RGB32(92, 246, 178);
    uint32_t textCol   = sysNoticeIsWarn_ ? RGB32(255, 232, 192): RGB32(216, 255, 234);

    UiCmd* p = ui_.BeginAutoPanel(LOGIC_W / 2, anchorY, 444, fillCol, borderCol, true, false);
    UiOverlay::AddPanelLine(p, msg, textCol, 0);
}

void Game::PersistSaveSafe() noexcept {
    if (!PlatformFS::WriteSaveData(save_)) {
        ShowPuzzleBanner(Tr(CurrentLang(), T_BANNER_SAVE_ERR), 4.0f);
        ShowSystemNotice(T_BANNER_SAVE_ERR, 6.0f, true);
    }
}

void Game::ToggleLanguage() noexcept {
    save_.lang = (save_.lang == LANG_ZH) ? LANG_EN : LANG_ZH;
    platform_->SetWindowTitleUtf8(Tr(CurrentLang(), T_WINDOW_TITLE));
    PersistSaveSafe();
    audio_.PlaySfx(SFX_SELECT);
}

void Game::CycleDisplayMode() noexcept {
    DisplayMode next = static_cast<DisplayMode>((save_.displayMode + 1) % DISP_MODE_COUNT);
    save_.displayMode = static_cast<uint8_t>(next);
    platform_->ApplyDisplayMode(next);
    PersistSaveSafe();
    audio_.PlaySfx(SFX_SELECT);
}

void Game::ToggleFullscreen() noexcept {
    DisplayMode cur = platform_->GetDisplayMode();
    DisplayMode next = (cur == DISP_1080P_FULLSCREEN || cur == DISP_1080P_EXCLUSIVE)
        ? DISP_1080P_WINDOW
        : DISP_1080P_FULLSCREEN;
    save_.displayMode = static_cast<uint8_t>(next);
    platform_->ApplyDisplayMode(next);
    PersistSaveSafe();
    audio_.PlaySfx(SFX_SELECT);
}

bool Game::Init(IPlatform* customPlatform) noexcept {
    platform_ = customPlatform ? customPlatform : &GetDefaultPlatform();
    PlatformFS::InitSessionLogger();
    SaveLoadStatus saveStatus = SAVE_LOAD_NOT_FOUND;
    uint32_t saveFromVer = 0u;
    PlatformFS::LoadSaveData(save_, &saveStatus, &saveFromVer);
    if (saveStatus == SAVE_LOAD_MIGRATED) {
        ShowSystemNotice(T_BANNER_SAVE_MIGRATED, 9.0f, false, saveFromVer);
    } else if (saveStatus == SAVE_LOAD_RESET_CORRUPT) {
        ShowSystemNotice(T_BANNER_SAVE_CORRUPT, 10.0f, true, saveFromVer);
    }

    selectedRole_  = Clamp(static_cast<int>(save_.lastRole), 0, NUM_ROLES - 1);
    selectedLevel_ = Clamp(static_cast<int>(save_.lastLevel), 0, MAX_LEVELS - 1);

    DisplayMode initDisp = static_cast<DisplayMode>(Clamp(static_cast<int>(save_.displayMode), 0, DISP_MODE_COUNT - 1));
    if (!platform_->Init(Tr(CurrentLang(), T_WINDOW_TITLE), initDisp)) {
        LogErr("Game::Init aborted because IPlatform::Init failed");
        PlatformFS::ShowErrorBox(Tr(CurrentLang(), T_ERR_INIT_TITLE), Tr(CurrentLang(), T_ERR_INIT_MSG));
        return false;
    }

    renderer_.Init();
    ui_.Clear();
    grid_.Init();
    particles_.Clear();

    if (!audio_.Init()) {
        LogWarn("AudioSystem::Init unavailable; running cleanly in silent mode");
    }
    audio_.SetMuted(save_.muted != 0);
    audio_.SetTrack(5);

    clock_.Reset(platform_->NowSeconds());
    screen_ = SCR_TITLE;
    menuCursor_ = 0;
    return true;
}

void Game::Shutdown() noexcept {
    save_.lastRole  = static_cast<uint8_t>(selectedRole_);
    save_.lastLevel = static_cast<uint8_t>(selectedLevel_);
    save_.muted     = audio_.IsMuted() ? 1 : 0;
    if (!PlatformFS::WriteSaveData(save_)) {
        LogErr("Game::Shutdown failed to write save data atomically (both exe dir and LocalAppData failed)");
        PlatformFS::ShowErrorBox(Tr(CurrentLang(), T_ERR_SAVE_TITLE), Tr(CurrentLang(), T_ERR_SAVE_MSG));
    }
    audio_.Shutdown();
    platform_->Shutdown();
    LogInfo("Game shut down cleanly.");
}

void Game::SnapshotInitialEnemies() noexcept {
    initEnemyCount_ = 0;
    for (uint16_t i = 0; i < entities_.activeCount && initEnemyCount_ < 128; ++i) {
        uint16_t id = entities_.denseList[i];
        initEnemies_[initEnemyCount_++] = {
            static_cast<EntityKind>(entities_.kind[id]),
            entities_.homeX[id], entities_.homeY[id],
            entities_.w[id], entities_.h[id],
            entities_.velX[id]
        };
    }
}

void Game::RestoreInitialEnemies() noexcept {
    entities_.Clear();
    for (int i = 0; i < initEnemyCount_; ++i) {
        const auto& e = initEnemies_[i];
        entities_.Spawn(e.kind, e.x, e.y, e.w, e.h, e.vx, 0.0f);
    }
    grid_.Rebuild(entities_);
    chaseAnnounced_   = false;
    vehicleAnnounced_ = false;
}

void Game::ShowPuzzleBanner(const char* text, float dur) noexcept {
    std::snprintf(puzzleBannerText_, sizeof(puzzleBannerText_), "%s", text ? text : "");
    puzzleBannerT_ = dur;
}

bool Game::LoadLevel(int levelIdx, int roleIdx, uint32_t seed, bool interactiveDialogOnFail) noexcept {
    levelIdx = Clamp(levelIdx, 0, MAX_LEVELS - 1);
    roleIdx  = Clamp(roleIdx, 0, NUM_ROLES - 1);
    const Language lang = CurrentLang();

    char resolved[260] = {};
    if (!PlatformFS::ResolveAssetPath(kLevelFiles[levelIdx], resolved, sizeof(resolved))) {
        LogErr("LoadLevel: cannot find level file '%s'", kLevelFiles[levelIdx]);
        ShowPuzzleBanner(Tr(lang, T_BANNER_LEVEL_ERR), 3.5f);
        if (interactiveDialogOnFail) {
            PlatformFS::ShowErrorBox(Tr(lang, T_ERR_LEVEL_TITLE), Tr(lang, T_ERR_LEVEL_MSG));
        }
        return false;
    }
    runSeed_ = (seed != 0u) ? seed : 1337u;
    rng_.Seed(runSeed_);
    if (!LoadLevelFromFile(resolved, map_, entities_, runSeed_)) {
        LogErr("LoadLevel: failed to parse '%s'", resolved);
        ShowPuzzleBanner(Tr(lang, T_BANNER_LEVEL_ERR), 3.5f);
        if (interactiveDialogOnFail) {
            PlatformFS::ShowErrorBox(Tr(lang, T_ERR_LEVEL_TITLE), Tr(lang, T_ERR_LEVEL_MSG));
        }
        return false;
    }

    selectedLevel_ = levelIdx;
    selectedRole_  = roleIdx;
    save_.totalGemsKnown[levelIdx] = static_cast<uint8_t>(map_.totalGems);

    // Item 3 fix: Pre-set inverted gravity level clearly notifies the user when auto-switching to AntiGrav!
    int8_t startG = 1;
    bool autoSwitchedToAntiGrav = false;
    if (map_.initGravDir < 0) {
        if ((kRoles[selectedRole_].abil & kFlipGrav) != 0) {
            startG = -1;
        } else {
            selectedRole_ = 2;
            startG = -1;
            autoSwitchedToAntiGrav = true;
        }
    }

    SnapshotInitialEnemies();
    grid_.Init();
    grid_.Rebuild(entities_);
    particles_.Clear();

    cpX_ = static_cast<float>(map_.spawnTileX * TILE_SIZE + 2);
    cpY_ = static_cast<float>(map_.spawnTileY * TILE_SIZE + 2);
    cpGravDir_ = startG;

    player_.ResetAt(cpX_, cpY_, cpGravDir_, kRoles[selectedRole_], false);
    puzzleBannerT_ = 0.0f;

    if (map_.isBossArena) {
        boss_.Reset(20.0f * TILE_SIZE, 8.0f * TILE_SIZE, map_);
        ShowPuzzleBanner(Tr(lang, T_BANNER_BOSS_INTRO), 3.2f);
    } else {
        boss_.active = false;
        boss_.defeated = false;
        if (autoSwitchedToAntiGrav) {
            audio_.PlaySfx(SFX_FLIP);
            EmitBurst(cpX_ + 6, cpY_ + 7, kDinoPalettes[2].highlight, 14, 0);
            ShowPuzzleBanner(Tr(lang, T_BANNER_AUTO_ANTIGRAV), 3.8f);
        }
    }

    replay_.Reset(runSeed_, static_cast<uint8_t>(selectedRole_), static_cast<uint8_t>(selectedLevel_));
    camera_.SnapTo({player_.pos.x + player_.w * 0.5f, player_.pos.y + player_.h * 0.5f}, map_);
    renderer_.InvalidateStaticCache();

    respawnTimer_      = 0.0f;
    roleSwapCooldown_  = 0.0f;
    levelTimeSec_      = 0.0f;
    levelTicks_        = 0;
    showcaseBannerT_   = 0.0f;
    checkpointBannerT_ = 0.0f;
    showcaseTriggered_ = false;
    clearedViaSecret_  = false;
    chaseAnnounced_    = false;
    vehicleAnnounced_  = false;
    gemsInRun_         = 0;

    audio_.SetTrack(map_.themeId);
    LogInfo("Loaded level %d ('%s') as role %d (seed=%u, autoAntiGrav=%d)",
            levelIdx + 1, map_.name, selectedRole_, runSeed_, autoSwitchedToAntiGrav ? 1 : 0);
    return true;
}

void Game::SwitchRoleAnytime(int newRoleIdx) noexcept {
    newRoleIdx = Clamp(newRoleIdx, 0, NUM_ROLES - 1);
    const RoleSwapDenyReason deny = EvaluateRoleSwap(player_, map_, selectedRole_, newRoleIdx, roleSwapCooldown_);
    if (deny != SWAP_OK) {
        if (deny != SWAP_DENY_SAME_ROLE) {
            const Language lang = CurrentLang();
            audio_.PlaySfx(SFX_SELECT);
            if (deny == SWAP_DENY_COOLDOWN) {
                char msg[96];
                std::snprintf(msg, sizeof(msg), Tr(lang, T_BANNER_SWAP_COOLDOWN), roleSwapCooldown_);
                ShowPuzzleBanner(msg, 1.4f);
            } else if (deny == SWAP_DENY_MIDAIR) {
                ShowPuzzleBanner(Tr(lang, T_BANNER_SWAP_MIDAIR), 1.8f);
            } else if (deny == SWAP_DENY_IN_WATER) {
                ShowPuzzleBanner(Tr(lang, T_BANNER_SWAP_WATER), 2.0f);
            } else if (deny == SWAP_DENY_INVERTED_GRAV) {
                ShowPuzzleBanner(Tr(lang, T_BANNER_SWAP_INVERTED), 2.4f);
            }
        }
        return;
    }

    selectedRole_     = newRoleIdx;
    roleSwapCooldown_ = PhysConst::ROLE_SWAP_COOLDOWN;
    const RoleDef& r  = kRoles[selectedRole_];

    if (r.breathMax > 0.0f && player_.breath > r.breathMax) {
        player_.breath = r.breathMax;
    }
    player_.tailExcite = 18;
    audio_.PlaySfx(SFX_FLIP);
    EmitBurst(player_.pos.x + 6, player_.pos.y + 7, kDinoPalettes[r.styleId].highlight, 10, 0);
}

void Game::EmitBurst(float x, float y, uint32_t col, int count, uint8_t useGrav) noexcept {
    for (int i = 0; i < count; ++i) {
        uint32_t ph = static_cast<uint32_t>((i * 64) / MaxVal(1, count) + (frameTick_ & 15u));
        float vx = static_cast<float>(FastCos64(ph)) * (95.0f / 127.0f);
        float vy = static_cast<float>(FastSin64(ph)) * (95.0f / 127.0f) - (useGrav ? 45.0f : 25.0f);
        particles_.Emit(x, y, vx, vy, 0.32f + 0.03f * static_cast<float>(i & 3), col, (i & 1) ? 3 : 2, useGrav);
    }
}

void Game::HandleTileActionResult(int res, float fx, float fy) noexcept {
    const Language lang = CurrentLang();
    if (res == 1) {
        audio_.PlaySfx(SFX_BRICK_BREAK);
        EmitBurst(fx, fy, kThemes[map_.themeId].brickMain, 10, 1);
    } else if (res == 2) {
        player_.hasWeapon = true;
        player_.weaponCooldown = 0.0f;
        ++gemsInRun_;
        audio_.PlaySfx(SFX_CHECKPOINT);
        EmitBurst(fx, fy - 10, RGB32(255, 198, 48), 12, 1);
        ShowPuzzleBanner(Tr(lang, T_BANNER_GOT_WEAPON), 2.6f);
    } else if (res == 3) {
        audio_.PlaySfx(SFX_SWITCH);
        EmitBurst(fx, fy, RGB32(72, 248, 128), 12, 0);
    } else if (res == 4) {
        audio_.PlaySfx(SFX_SELECT);
    } else if (res == 5) {
        audio_.PlaySfx(SFX_SPLASH);
        EmitBurst(fx, fy, RGB32(72, 232, 255), 14, 0);
        ShowPuzzleBanner(Tr(lang, map_.floodActive ? T_BANNER_VALVE_OPEN : T_BANNER_VALVE_CLOSE), 2.4f);
    } else if (res == 6) {
        audio_.PlaySfx(SFX_WIN);
        EmitBurst(fx, fy, RGB32(255, 232, 78), 18, 0);
        ShowPuzzleBanner(Tr(lang, T_BANNER_PUZZLE_SOLVED), 2.8f);
    } else if (res == 7) {
        audio_.PlaySfx(SFX_HURT);
        EmitBurst(fx, fy, HazardCol::FILL, 10, 0);
        ShowPuzzleBanner(Tr(lang, T_BANNER_SEQ_WRONG), 2.2f);
    } else if (res == 8) {
        audio_.PlaySfx(SFX_SWITCH);
        EmitBurst(fx, fy, RGB32(255, 148, 62), 14, 0);
        ShowPuzzleBanner(Tr(lang, T_BANNER_CRYSTAL_HIT), 2.4f);
    } else if (res == 9) {
        audio_.PlaySfx(SFX_SWITCH);
        EmitBurst(fx, fy, RGB32(72, 238, 255), 12, 0);
        ShowPuzzleBanner(Tr(lang, map_.toggleChannelB ? T_BANNER_TOGGLE_A : T_BANNER_TOGGLE_B), 2.2f);
    }
}

void Game::DamagePlayer(int amount, float knockDirX) noexcept {
    if (!player_.alive || player_.invulnTimer > 0.0f) return;
    player_.hp -= amount;
    audio_.PlaySfx(SFX_HURT);
    EmitBurst(player_.pos.x + 6, player_.pos.y + 7, HazardCol::FILL, 10, 1);

    if (player_.hp <= 0) {
        KillPlayer();
    } else {
        player_.invulnTimer = PhysConst::INVULN_TIME;
        player_.vel.x = knockDirX * 140.0f;
        player_.vel.y = -static_cast<float>(player_.gravDir) * 210.0f;
        player_.onGround = false;
    }
}

void Game::KillPlayer() noexcept {
    if (!player_.alive) return;
    player_.alive = false;
    player_.hp = 0;
    respawnTimer_ = 0.55f;
    audio_.PlaySfx(SFX_HURT);
    EmitBurst(player_.pos.x + 6, player_.pos.y + 7, kDinoPalettes[kRoles[selectedRole_].styleId].body, 16, 1);
}

void Game::RespawnAtCheckpoint(bool keepWeapon) noexcept {
    bool prevWpn = keepWeapon && player_.hasWeapon;
    int8_t g = cpGravDir_;
    if (g < 0 && !(kRoles[selectedRole_].abil & kFlipGrav)) g = 1;
    player_.ResetAt(cpX_, cpY_, g, kRoles[selectedRole_], prevWpn);
    player_.invulnTimer = 1.0f;
    roleSwapCooldown_   = 0.0f;
    RestoreInitialEnemies();
    if (map_.isBossArena) {
        // Reload fresh Level 6 base tiles when respawning after Boss death so Phase 1 starts cleanly!
        char resolved[260] = {};
        if (PlatformFS::ResolveAssetPath(kLevelFiles[selectedLevel_], resolved, sizeof(resolved))) {
            LoadLevelFromFile(resolved, map_, entities_, runSeed_);
            SnapshotInitialEnemies();
            grid_.Rebuild(entities_);
            renderer_.InvalidateStaticCache();
        }
        boss_.Reset(20.0f * TILE_SIZE, 8.0f * TILE_SIZE, map_);
    }
    camera_.SnapTo({player_.pos.x + player_.w * 0.5f, player_.pos.y + player_.h * 0.5f}, map_);
    EmitBurst(cpX_ + 6, cpY_ + 7, RGB32(120, 255, 180), 10, 0);
}

void Game::StepGameplayTick(const InputState& in) noexcept {
    ++frameTick_;
    replay_.RecordTick(in.held, in.directRolePick);

    const Language lang = CurrentLang();
    if (showcaseBannerT_ > 0.0f)   showcaseBannerT_   = MaxVal(0.0f, showcaseBannerT_ - FIXED_DT);
    if (checkpointBannerT_ > 0.0f) checkpointBannerT_ = MaxVal(0.0f, checkpointBannerT_ - FIXED_DT);
    if (puzzleBannerT_ > 0.0f)     puzzleBannerT_     = MaxVal(0.0f, puzzleBannerT_ - FIXED_DT);
    if (roleSwapCooldown_ > 0.0f)  roleSwapCooldown_  = MaxVal(0.0f, roleSwapCooldown_ - FIXED_DT);

    if (!player_.alive) {
        particles_.Update(FIXED_DT);
        respawnTimer_ -= FIXED_DT;
        if (respawnTimer_ <= 0.0f) RespawnAtCheckpoint(true);
        return;
    }

    if (in.directRolePick >= 0 && in.directRolePick < NUM_ROLES) {
        SwitchRoleAnytime(in.directRolePick);
    } else if (in.IsPressed(ACT_SWITCH_ROLE)) {
        SwitchRoleAnytime((selectedRole_ + 1) % NUM_ROLES);
    }

    levelTimeSec_ += FIXED_DT;
    ++levelTicks_;

    const RoleDef& role = kRoles[selectedRole_];

    // 1. Dynamic bricks + 3-second delayed mechanism countdown
    if (map_.UpdateDynamicTiles(FIXED_DT)) {
        audio_.PlaySfx(SFX_WIN);
        ShowPuzzleBanner(Tr(lang, T_BANNER_DELAY_OPENED), 2.2f);
    }

    // 2. Pure player physics step
    PlayerStepResult pr = StepPlayerPhysics(player_, in, role, map_, FIXED_DT);
    player_ = pr.state;
    const StepEvents& ev = pr.events;

    if (ev.hitWaterReset) {
        audio_.PlaySfx(SFX_SPLASH);
        EmitBurst(player_.pos.x + 6, player_.pos.y + 7, RGB32(110, 232, 255), 14, 1);
        RespawnAtCheckpoint(true);
        ShowPuzzleBanner(Tr(lang, T_BANNER_WATER_RESET), 2.4f);
        return;
    }

    if (player_.waterBoosting && ((frameTick_ & 3u) == 0u)) {
        particles_.Emit(player_.pos.x + ((player_.facing > 0) ? 0.0f : 12.0f),
                        player_.pos.y + 8.0f,
                        -static_cast<float>(player_.facing) * 28.0f, -24.0f,
                        0.30f, RGB32(198, 252, 255), 2, 0);
    }

    if (ev.didJump) audio_.PlaySfx(SFX_JUMP);
    if (ev.didFlip) {
        audio_.PlaySfx(SFX_FLIP);
        EmitBurst(player_.pos.x + 6, player_.pos.y + 7, RGB32(72, 248, 255), 10, 0);
    }
    if (ev.didEnterWater || ev.didExitWater) {
        audio_.PlaySfx(SFX_SPLASH);
        EmitBurst(player_.pos.x + 6, player_.pos.y + 7, RGB32(140, 240, 255), 8, 1);
    }
    if (ev.didRefillBubble) {
        audio_.PlaySfx(SFX_BUBBLE);
        EmitBurst(player_.pos.x + 6, player_.pos.y + 4, RGB32(200, 252, 255), 6, 0);
    }
    if (ev.didShoot) {
        float sx = player_.pos.x + ((player_.facing > 0) ? (player_.w + 1.0f) : -9.0f);
        float sy = player_.pos.y + 3.0f;
        entities_.Spawn(ENT_PLAYER_SHOT, sx, sy, 8.0f, 8.0f, static_cast<float>(player_.facing) * 255.0f, 0.0f);
        audio_.PlaySfx(SFX_JUMP);
        EmitBurst(sx + 4, sy + 4, RGB32(255, 192, 52), 5, 0);
    }
    if (ev.didShootCooldownWarn) {
        audio_.PlaySfx(SFX_SELECT);
    }
    if (ev.didStepDelayPad) {
        map_.TriggerDelayPad(ev.delayPadX, ev.delayPadY);
        audio_.PlaySfx(SFX_SWITCH);
        ShowPuzzleBanner(Tr(lang, T_BANNER_DELAY_STARTED), 2.0f);
    }
    if (ev.didSuffocateDmg) DamagePlayer(1, 0.0f);
    // Item 1 fix: Any lethal spike contact (including water-breach spike hits) immediately kills & respawns!
    if (ev.hitLethalSpike)  { KillPlayer(); return; }
    if (ev.fellOutOfWorld)  { KillPlayer(); return; }

    if (ev.didBonkTile) {
        int res = map_.TriggerTileAction(ev.bonkTileX, ev.bonkTileY, role.abil, player_.gravDir, false);
        HandleTileActionResult(res, static_cast<float>(ev.bonkTileX * TILE_SIZE + 8), static_cast<float>(ev.bonkTileY * TILE_SIZE + 8));
    }
    if (ev.didTouchCeilSw) {
        int res = map_.TriggerTileAction(ev.ceilSwX, ev.ceilSwY, role.abil, player_.gravDir, false);
        HandleTileActionResult(res, static_cast<float>(ev.ceilSwX * TILE_SIZE + 8), static_cast<float>(ev.ceilSwY * TILE_SIZE + 12));
    }

    // 3. O(1) Tile triggers (Gems, Checkpoint, Showcase, Goal, Secret Goal!)
    {
        int x0 = FastFloor(player_.pos.x / static_cast<float>(TILE_SIZE));
        int x1 = FastFloor((player_.pos.x + player_.w) / static_cast<float>(TILE_SIZE));
        int y0 = FastFloor(player_.pos.y / static_cast<float>(TILE_SIZE));
        int y1 = FastFloor((player_.pos.y + player_.h) / static_cast<float>(TILE_SIZE));
        for (int ty = y0; ty <= y1; ++ty) {
            for (int tx = x0; tx <= x1; ++tx) {
                if (!map_.InBounds(tx, ty)) continue;
                uint8_t gemIdx = map_.CollectGem(tx, ty);
                if (gemIdx != 0xFF) {
                    ++gemsInRun_;
                    if (gemIdx < 64) save_.collectedGems[selectedLevel_] |= (1ULL << gemIdx);
                    player_.tailExcite = 16;
                    audio_.PlaySfx(SFX_GEM);
                    EmitBurst(static_cast<float>(tx * TILE_SIZE + 8), static_cast<float>(ty * TILE_SIZE + 8), RGB32(255, 232, 82), 7, 0);
                }

                uint8_t t = map_.GetBase(tx, ty);
                if (t == TILE_CHECKPOINT) {
                    int idx = map_.Index(tx, ty);
                    if (map_.dynState[idx] != DYN_SPENT) {
                        map_.dynState[idx] = DYN_SPENT;
                        cpX_ = static_cast<float>(tx * TILE_SIZE + 2);
                        cpY_ = static_cast<float>(ty * TILE_SIZE + 2);
                        cpGravDir_ = 1;
                        checkpointBannerT_ = 2.2f;
                        player_.hp = player_.maxHp;
                        player_.tailExcite = 24;
                        audio_.PlaySfx(SFX_CHECKPOINT);
                        EmitBurst(cpX_ + 6, cpY_ + 6, RGB32(72, 248, 128), 12, 0);
                    }
                } else if (t == TILE_SHOWCASE && !showcaseTriggered_) {
                    showcaseTriggered_ = true;
                    showcaseBannerT_ = 2.6f;
                } else if (t == TILE_GOAL || t == TILE_SECRET_GOAL) {
                    clearedViaSecret_ = (t == TILE_SECRET_GOAL);
                    save_.cleared[selectedLevel_][selectedRole_] = 1;
                    if (clearedViaSecret_) save_.secretCleared[selectedLevel_] = 1;
                    uint32_t prevBest = save_.bestTicks[selectedLevel_][selectedRole_];
                    if (prevBest == 0 || levelTicks_ < prevBest) save_.bestTicks[selectedLevel_][selectedRole_] = levelTicks_;
                    PersistSaveSafe();
                    audio_.PlaySfx(SFX_WIN);
                    screen_ = SCR_LEVEL_CLEAR;
                    menuCursor_ = 0;
                    return;
                }
            }
        }
    }

    // 4. Activate pursuit chasers when player enters their corridor (Item 6)
    for (uint16_t idx = 0; idx < entities_.activeCount; ++idx) {
        uint16_t id = entities_.denseList[idx];
        if (entities_.kind[id] == ENT_CHASER && !(entities_.flags[id] & EFLAG_ACTIVE_MECH)) {
            if (player_.pos.x > entities_.homeX[id] + 56.0f &&
                player_.pos.x < entities_.homeX[id] + 30.0f * static_cast<float>(TILE_SIZE) &&
                entities_.posX[id] <= entities_.homeX[id] + 4.0f) {
                entities_.flags[id] |= EFLAG_ACTIVE_MECH;
                if (!chaseAnnounced_) {
                    chaseAnnounced_ = true;
                    audio_.PlaySfx(SFX_BRICK_BREAK);
                    ShowPuzzleBanner(Tr(lang, T_BANNER_CHASE_START), 2.8f);
                }
            }
        }
    }

    // 5. Update all entities (enemies, projectiles, boss shots/barriers, float rafts, vehicles, chasers!)
    ProjectileHit pHits[8];
    int nHits = StepEntitiesPhysics(entities_, map_, FIXED_DT, pHits, 8);
    for (int h = 0; h < nHits; ++h) {
        int res = map_.TriggerTileAction(pHits[h].tx, pHits[h].ty, role.abil, player_.gravDir, true);
        HandleTileActionResult(res, static_cast<float>(pHits[h].tx * TILE_SIZE + 8), static_cast<float>(pHits[h].ty * TILE_SIZE + 8));
    }

    // 6. Update Boss AI + 3-Phase Arena Terrain Shifts (Level 6!)
    if (boss_.active) {
        BossEvents bev = StepBossAI(boss_, player_, in, role, map_, entities_, rng_, FIXED_DT);
        if (bev.didAttackFire) audio_.PlaySfx(SFX_BRICK_BREAK);
        if (bev.didShiftPhase2) {
            audio_.PlaySfx(SFX_SPLASH);
            EmitBurst(boss_.pos.x + 17, boss_.pos.y + 17, RGB32(72, 238, 255), 22, 1);
            ShowPuzzleBanner(Tr(lang, T_BANNER_BOSS_PHASE2), 3.2f);
        }
        if (bev.didShiftPhase3) {
            audio_.PlaySfx(SFX_FLIP);
            EmitBurst(boss_.pos.x + 17, boss_.pos.y + 17, RGB32(255, 82, 168), 26, 1);
            ShowPuzzleBanner(Tr(lang, T_BANNER_BOSS_PHASE3), 3.4f);
        }
    }

    grid_.Rebuild(entities_);

    // 7. Player vs Entities via SpatialGrid O(1) (Rafts, Vehicles, Chasers, Pickups, Enemies, Boss Shots/Barriers)
    AABB pBox = player_.Box();
    grid_.QueryAABB(pBox, [&](uint16_t id) -> bool {
        if (!entities_.active[id] || !player_.alive) return false;
        if (entities_.flags[id] & EFLAG_SQUASHED) return true;
        AABB eBox = entities_.GetBox(id);
        uint8_t k = entities_.kind[id];

        if (k == ENT_FLOAT_RAFT || k == ENT_VEHICLE) {
            if (player_.gravDir > 0 && player_.vel.y >= -10.0f &&
                pBox.Right() > eBox.Left() + 2.0f && pBox.Left() < eBox.Right() - 2.0f &&
                player_.prevPos.y + player_.h <= eBox.Top() + 6.0f &&
                pBox.Bottom() >= eBox.Top() - 2.0f) {
                player_.pos.y = eBox.Top() - player_.h;
                player_.vel.y = 0.0f;
                player_.onGround = true;
                if (k == ENT_VEHICLE) {
                    if (!(entities_.flags[id] & EFLAG_ACTIVE_MECH)) {
                        entities_.flags[id] |= EFLAG_ACTIVE_MECH;
                        if (!vehicleAnnounced_) {
                            vehicleAnnounced_ = true;
                            audio_.PlaySfx(SFX_SWITCH);
                            ShowPuzzleBanner(Tr(lang, T_BANNER_VEHICLE_RIDE), 2.6f);
                        }
                    }
                    // Carry rider smoothly along with vehicle velocity!
                    player_.pos.x += entities_.velX[id] * FIXED_DT;
                }
                pBox = player_.Box();
            }
            return true;
        }

        if (!pBox.Overlaps(eBox)) return true;

        if (k == ENT_CHASER) {
            if (entities_.flags[id] & EFLAG_ACTIVE_MECH) {
                KillPlayer();
                return false;
            }
            return true;
        }
        if (k == ENT_HEART_PICKUP) {
            if (player_.hp < player_.maxHp) ++player_.hp;
            audio_.PlaySfx(SFX_CHECKPOINT);
            EmitBurst(eBox.CenterX(), eBox.CenterY(), RGB32(255, 92, 118), 8, 0);
            entities_.Despawn(id);
            return true;
        }
        if (k == ENT_BERRY_PICKUP) {
            player_.speedBoostTimer = 6.0f;
            player_.tailExcite = 24;
            audio_.PlaySfx(SFX_GEM);
            EmitBurst(eBox.CenterX(), eBox.CenterY(), RGB32(255, 92, 204), 10, 0);
            entities_.Despawn(id);
            return true;
        }
        if (k == ENT_BOSS_SHOT) {
            // Move 8 barriers telegraph safely for 0.55s before becoming active hazards, and persist as lane blockers!
            if (entities_.flags[id] & EFLAG_BOSS_BARRIER) {
                if (entities_.timer[id] >= 0.55f) {
                    float knockX = (pBox.CenterX() < eBox.CenterX()) ? -1.0f : 1.0f;
                    if (player_.invulnTimer <= 0.0f) NotifyBossMoveHit(boss_, 1.0f);
                    DamagePlayer(1, knockX);
                }
                return true;
            }
            float knockX = (pBox.CenterX() < eBox.CenterX()) ? -1.0f : 1.0f;
            if (player_.invulnTimer <= 0.0f) NotifyBossMoveHit(boss_, 1.0f);
            DamagePlayer(1, knockX);
            entities_.Despawn(id);
            return true;
        }
        if (entities_.IsEnemy(id)) {
            if (IsStompContact(player_, eBox, role, map_)) {
                float bounce = (player_.stompCombo == 0) ? PhysConst::STOMP_BOUNCE_1 : PhysConst::STOMP_BOUNCE_2;
                player_.vel.y = -static_cast<float>(player_.gravDir) * bounce;
                player_.jumpCutApplied = false;
                player_.tailExcite = 20;
                audio_.PlaySfx((player_.stompCombo == 0) ? SFX_STOMP : SFX_STOMP_COMBO);
                ++player_.stompCombo;
                entities_.flags[id] |= EFLAG_SQUASHED;
                entities_.timer[id] = 0.0f;
                entities_.velX[id] = 0.0f;
                EmitBurst(eBox.CenterX(), eBox.CenterY(), HazardCol::STRIPE, 8, 1);
            } else {
                float knockX = (pBox.CenterX() < eBox.CenterX()) ? -1.0f : 1.0f;
                DamagePlayer(1, knockX);
            }
        }
        return true;
    });

    // 8. Player Fireball Projectiles vs Enemies & Boss
    for (uint16_t idx = 0; idx < entities_.activeCount; ) {
        uint16_t sid = entities_.denseList[idx];
        if (entities_.kind[sid] != ENT_PLAYER_SHOT) { ++idx; continue; }
        AABB sBox = entities_.GetBox(sid);
        bool consumed = false;

        if (boss_.active && sBox.Overlaps(boss_.Box())) {
            boss_.TakeDamage(2);
            audio_.PlaySfx(SFX_STOMP_COMBO);
            EmitBurst(sBox.CenterX(), sBox.CenterY(), RGB32(255, 224, 68), 12, 1);
            entities_.Despawn(sid);
            consumed = true;
        }
        if (!consumed) {
            grid_.QueryAABB(sBox, [&](uint16_t eid) -> bool {
                if (eid == sid || !entities_.active[eid] || !entities_.IsEnemy(eid)) return true;
                if (entities_.flags[eid] & EFLAG_SQUASHED) return true;
                if (sBox.Overlaps(entities_.GetBox(eid))) {
                    entities_.flags[eid] |= EFLAG_SQUASHED;
                    entities_.timer[eid] = 0.0f;
                    entities_.velX[eid] = 0.0f;
                    audio_.PlaySfx(SFX_STOMP);
                    EmitBurst(sBox.CenterX(), sBox.CenterY(), RGB32(255, 168, 48), 10, 1);
                    entities_.Despawn(sid);
                    consumed = true;
                    return false;
                }
                return true;
            });
        }
        if (!consumed) ++idx;
    }

    // 9. Player vs Boss Direct Stomp / Body Contact
    if (boss_.active && player_.alive) {
        AABB bBox = boss_.Box();
        if (player_.Box().Overlaps(bBox)) {
            if (IsStompContact(player_, bBox, role, map_)) {
                boss_.TakeDamage(2);
                player_.vel.y = -static_cast<float>(player_.gravDir) * 320.0f;
                player_.vel.x = (player_.pos.x < boss_.pos.x) ? -120.0f : 120.0f;
                player_.tailExcite = 22;
                audio_.PlaySfx(SFX_STOMP_COMBO);
                EmitBurst(bBox.CenterX(), bBox.Top(), RGB32(96, 255, 168), 14, 1);
            } else {
                float knockX = (player_.pos.x < boss_.pos.x) ? -1.0f : 1.0f;
                if (player_.invulnTimer <= 0.0f) NotifyBossMoveHit(boss_, 1.0f);
                DamagePlayer(1, knockX);
            }
        }
    }

    // Check Boss Defeat Victory!
    if (map_.isBossArena && boss_.defeated) {
        clearedViaSecret_ = false;
        save_.cleared[selectedLevel_][selectedRole_] = 1;
        uint32_t prevBest = save_.bestTicks[selectedLevel_][selectedRole_];
        if (prevBest == 0 || levelTicks_ < prevBest) save_.bestTicks[selectedLevel_][selectedRole_] = levelTicks_;
        PersistSaveSafe();
        audio_.PlaySfx(SFX_WIN);
        screen_ = SCR_LEVEL_CLEAR;
        menuCursor_ = 0;
        return;
    }

    particles_.Update(FIXED_DT);
    camera_.Update({player_.pos.x + player_.w * 0.5f, player_.pos.y + player_.h * 0.5f},
                   player_.facing, showcaseBannerT_ > 0.0f, map_, FIXED_DT);
}

void Game::UpdateTitleMenu() noexcept {
    ++frameTick_;
    constexpr int ITEMS = 6;
    if (input_.IsPressed(ACT_UP))   { menuCursor_ = (menuCursor_ + ITEMS - 1) % ITEMS; audio_.PlaySfx(SFX_SELECT); }
    if (input_.IsPressed(ACT_DOWN)) { menuCursor_ = (menuCursor_ + 1) % ITEMS; audio_.PlaySfx(SFX_SELECT); }
    if (input_.confirmPressed) {
        audio_.PlaySfx(SFX_SELECT);
        switch (menuCursor_) {
            case 0: screen_ = SCR_ROLE_SELECT; menuCursor_ = 0; break;
            case 1: guideReturnScreen_ = SCR_TITLE; guidePage_ = 0; screen_ = SCR_ROLE_GUIDE; break;
            case 2: remapReturnScreen_ = SCR_TITLE; screen_ = SCR_KEY_REMAP; menuCursor_ = 0; waitingForKey_ = false; break;
            case 3: ToggleLanguage(); break;
            case 4: CycleDisplayMode(); break;
            case 5: wantQuit_ = true; break;
        }
    }
}

void Game::UpdateRoleSelect() noexcept {
    ++frameTick_;
    if (input_.IsPressed(ACT_LEFT))  { selectedRole_  = (selectedRole_ + NUM_ROLES - 1) % NUM_ROLES; audio_.PlaySfx(SFX_SELECT); }
    if (input_.IsPressed(ACT_RIGHT)) { selectedRole_  = (selectedRole_ + 1) % NUM_ROLES; audio_.PlaySfx(SFX_SELECT); }
    if (input_.IsPressed(ACT_UP))    { selectedLevel_ = (selectedLevel_ + MAX_LEVELS - 1) % MAX_LEVELS; audio_.PlaySfx(SFX_SELECT); }
    if (input_.IsPressed(ACT_DOWN))  { selectedLevel_ = (selectedLevel_ + 1) % MAX_LEVELS; audio_.PlaySfx(SFX_SELECT); }

    if (platform_->ConsumeGuideShortcut()) {
        audio_.PlaySfx(SFX_SELECT);
        guideReturnScreen_ = SCR_ROLE_SELECT;
        guidePage_ = 0;
        screen_ = SCR_ROLE_GUIDE;
        return;
    }
    if (input_.cancelPressed) {
        audio_.PlaySfx(SFX_SELECT);
        screen_ = SCR_TITLE;
        menuCursor_ = 0;
    } else if (input_.confirmPressed) {
        audio_.PlaySfx(SFX_CHECKPOINT);
        uint32_t seed = 1337u + static_cast<uint32_t>(selectedLevel_ * 97 + selectedRole_ * 31);
        if (LoadLevel(selectedLevel_, selectedRole_, seed, true)) {
            screen_ = SCR_PLAYING;
        }
    }
}

void Game::UpdateRoleGuide() noexcept {
    ++frameTick_;
    if (input_.IsPressed(ACT_LEFT) || input_.IsPressed(ACT_RIGHT) || input_.IsPressed(ACT_SWITCH_ROLE)) {
        guidePage_ = (guidePage_ + 1) & 1;
        audio_.PlaySfx(SFX_SELECT);
    }
    if (input_.cancelPressed || input_.confirmPressed) {
        audio_.PlaySfx(SFX_SELECT);
        screen_ = guideReturnScreen_;
    }
}

void Game::UpdatePauseMenu() noexcept {
    ++frameTick_;
    constexpr int ITEMS = 8;
    if (input_.IsPressed(ACT_PAUSE)) { audio_.PlaySfx(SFX_SELECT); screen_ = SCR_PLAYING; return; }
    if (input_.IsPressed(ACT_UP))    { menuCursor_ = (menuCursor_ + ITEMS - 1) % ITEMS; audio_.PlaySfx(SFX_SELECT); }
    if (input_.IsPressed(ACT_DOWN))  { menuCursor_ = (menuCursor_ + 1) % ITEMS; audio_.PlaySfx(SFX_SELECT); }
    if (input_.confirmPressed) {
        audio_.PlaySfx(SFX_SELECT);
        switch (menuCursor_) {
            case 0: screen_ = SCR_PLAYING; break;
            case 1: if (LoadLevel(selectedLevel_, selectedRole_, runSeed_, true)) screen_ = SCR_PLAYING; break;
            case 2: guideReturnScreen_ = SCR_PAUSED; guidePage_ = 0; screen_ = SCR_ROLE_GUIDE; break;
            case 3: remapReturnScreen_ = SCR_PAUSED; screen_ = SCR_KEY_REMAP; menuCursor_ = 0; waitingForKey_ = false; break;
            case 4: ToggleLanguage(); break;
            case 5: CycleDisplayMode(); break;
            case 6: audio_.SetTrack(5); screen_ = SCR_ROLE_SELECT; break;
            case 7: audio_.SetTrack(5); screen_ = SCR_TITLE; menuCursor_ = 0; break;
        }
    }
}

void Game::UpdateKeyRemap() noexcept {
    ++frameTick_;
    constexpr int ITEMS = ACT_COUNT + 2;
    if (waitingForKey_) {
        if (input_.lastKeyDown > 0 && input_.lastKeyDown != 0x1B) {
            save_.keys.primary[menuCursor_] = static_cast<uint16_t>(input_.lastKeyDown);
            PersistSaveSafe();
            waitingForKey_ = false;
            audio_.PlaySfx(SFX_CHECKPOINT);
        } else if (input_.lastKeyDown == 0x1B) {
            waitingForKey_ = false;
            audio_.PlaySfx(SFX_SELECT);
        }
        return;
    }
    if (input_.IsPressed(ACT_UP))   { menuCursor_ = (menuCursor_ + ITEMS - 1) % ITEMS; audio_.PlaySfx(SFX_SELECT); }
    if (input_.IsPressed(ACT_DOWN)) { menuCursor_ = (menuCursor_ + 1) % ITEMS; audio_.PlaySfx(SFX_SELECT); }
    if (input_.cancelPressed) { audio_.PlaySfx(SFX_SELECT); screen_ = remapReturnScreen_; menuCursor_ = 0; return; }
    if (input_.confirmPressed) {
        if (menuCursor_ < ACT_COUNT) { waitingForKey_ = true; audio_.PlaySfx(SFX_SELECT); }
        else if (menuCursor_ == ACT_COUNT) { save_.keys.SetDefaults(); PersistSaveSafe(); audio_.PlaySfx(SFX_CHECKPOINT); }
        else { audio_.PlaySfx(SFX_SELECT); screen_ = remapReturnScreen_; menuCursor_ = 0; }
    }
}

void Game::UpdateLevelClear() noexcept {
    ++frameTick_;
    if (input_.IsPressed(ACT_UP))   { menuCursor_ = (menuCursor_ + 2) % 3; audio_.PlaySfx(SFX_SELECT); }
    if (input_.IsPressed(ACT_DOWN)) { menuCursor_ = (menuCursor_ + 1) % 3; audio_.PlaySfx(SFX_SELECT); }
    if (input_.confirmPressed) {
        audio_.PlaySfx(SFX_SELECT);
        if (menuCursor_ == 0) {
            int nextLv = (selectedLevel_ + 1) % MAX_LEVELS;
            if (LoadLevel(nextLv, selectedRole_, runSeed_ + 17u, true)) screen_ = SCR_PLAYING;
        } else if (menuCursor_ == 1) {
            if (LoadLevel(selectedLevel_, selectedRole_, runSeed_, true)) screen_ = SCR_PLAYING;
        } else {
            audio_.SetTrack(5);
            screen_ = SCR_ROLE_SELECT;
        }
    }
}

void Game::UpdateFixedTick() noexcept {
    uint16_t held = platform_->SampleActionHeld(save_.keys);
    input_.UpdateFromHeld(held);
    input_.directRolePick     = platform_->ConsumeDirectRolePick();
    input_.debugTogglePressed = platform_->ConsumeDebugToggle();
    input_.muteTogglePressed  = platform_->ConsumeMuteToggle();
    input_.confirmPressed     = platform_->ConsumeConfirm();
    input_.cancelPressed      = platform_->ConsumeCancel();
    input_.lastKeyDown        = platform_->ConsumeLastKeyDown();

    if (input_.debugTogglePressed)            debugOverlay_ = !debugOverlay_;
    if (input_.muteTogglePressed)             audio_.SetMuted(!audio_.IsMuted());
    if (platform_->ConsumeLangToggle())       ToggleLanguage();
    if (platform_->ConsumeFullscreenToggle()) ToggleFullscreen();

    if (sysNoticeTimer_ > 0.0f) sysNoticeTimer_ = MaxVal(0.0f, sysNoticeTimer_ - FIXED_DT);

    if (screen_ != SCR_ROLE_SELECT) (void)platform_->ConsumeGuideShortcut();

    switch (screen_) {
        case SCR_TITLE:       UpdateTitleMenu(); break;
        case SCR_ROLE_SELECT: UpdateRoleSelect(); break;
        case SCR_ROLE_GUIDE:  UpdateRoleGuide(); break;
        case SCR_PLAYING:
            if (input_.IsPressed(ACT_PAUSE)) { audio_.PlaySfx(SFX_SELECT); screen_ = SCR_PAUSED; menuCursor_ = 0; }
            else StepGameplayTick(input_);
            break;
        case SCR_PAUSED:      UpdatePauseMenu(); break;
        case SCR_KEY_REMAP:   UpdateKeyRemap(); break;
        case SCR_LEVEL_CLEAR: UpdateLevelClear(); break;
    }
}

void Game::DrawTitleScreen() noexcept {
    const Language lang = CurrentLang();
    uint32_t* fb = renderer_.FramebufferMut();
    for (int y = 0; y < LOGIC_H; ++y) {
        uint32_t col = LerpColor(RGB32(30, 78, 170), RGB32(138, 212, 255), (y * 256) / LOGIC_H);
        uint32_t* row = fb + y * LOGIC_W;
        for (int x = 0; x < LOGIC_W; ++x) row[x] = col;
    }
    renderer_.DrawRect(0, 224, LOGIC_W, 9, RGB32(68, 196, 78));
    renderer_.DrawRect(0, 233, LOGIC_W, 37, RGB32(128, 86, 52));

    // Three animated little dinosaurs running across the meadow with wagging tails!
    int runX = static_cast<int>((frameTick_ * 2u) % 520u) - 30;
    for (int r = 0; r < 3; ++r) {
        int dx = (runX - r * 38 + 520) % 520 - 20;
        DrawLittleDinosaur(fb, dx, 210, 1, 1, static_cast<uint8_t>(r),
                           static_cast<uint16_t>(frameTick_ * 6u),
                           static_cast<uint16_t>(frameTick_ * 4u + r * 14u),
                           120.0f, 0.0f, true, false, 6, frameTick_, r == 2, false);
    }

    ui_.PushText(LOGIC_W / 2, 16, Tr(lang, T_GAME_TITLE), RGB32(255, 228, 72), 3, true, UI_ALIGN_CENTER);
    ui_.PushText(LOGIC_W / 2, 46, Tr(lang, T_GAME_SUBTITLE), RGB32(226, 248, 255), 1, true, UI_ALIGN_CENTER);

    ui_.PushBox(108, 66, 264, 132, RGB32(18, 26, 44), RGB32(120, 232, 255), false);

    char dispItem[96];
    std::snprintf(dispItem, sizeof(dispItem), "%s: %s", Tr(lang, T_MENU_DISPLAY),
                  Tr(lang, kDisplayModeIds[Clamp(static_cast<int>(save_.displayMode), 0, DISP_MODE_COUNT - 1)]));

    const char* items[6] = {
        Tr(lang, T_MENU_PLAY),
        Tr(lang, T_MENU_GUIDE),
        Tr(lang, T_MENU_KEYS),
        Tr(lang, T_MENU_LANG),
        dispItem,
        Tr(lang, T_MENU_EXIT)
    };
    for (int i = 0; i < 6; ++i) {
        bool sel = (i == menuCursor_);
        int y = 74 + i * 20;
        if (sel) ui_.PushBox(114, y - 2, 252, 17, RGB32(38, 60, 102), RGB32(255, 226, 82), false);
        uint32_t col = sel ? RGB32(255, 236, 72) : RGB32(214, 228, 244);
        if (sel) ui_.PushText(120, y, ">", col, 1, true);
        ui_.PushText(132, y, items[i], col, 1, true, UI_ALIGN_LEFT, 230);
    }

    ui_.PushText(LOGIC_W / 2, 241, Tr(lang, T_TITLE_HINT_1), RGB32(246, 236, 198), 0, true, UI_ALIGN_CENTER);
    ui_.PushText(LOGIC_W / 2, 254, Tr(lang, T_TITLE_HINT_2), RGB32(198, 232, 248), 0, true, UI_ALIGN_CENTER);
}

void Game::DrawRoleSelectScreen() noexcept {
    const Language lang = CurrentLang();
    renderer_.Clear(RGB32(20, 24, 44));
    ui_.PushText(LOGIC_W / 2, 6, Tr(lang, T_ROLE_SELECT_HEADER), RGB32(255, 230, 88), 1, true, UI_ALIGN_CENTER);

    uint32_t* fb = renderer_.FramebufferMut();
    for (int r = 0; r < NUM_ROLES; ++r) {
        const RoleDef& rd = kRoles[r];
        int cx = 14 + r * 154;
        int cy = 22;
        bool sel = (r == selectedRole_);
        renderer_.DrawRect(cx, cy, 146, 78, sel ? RGB32(36, 52, 86) : RGB32(24, 30, 52));
        renderer_.DrawRectOutline(cx, cy, 146, 78, sel ? RGB32(255, 236, 82) : RGB32(76, 92, 128));

        int8_t previewGrav = (r == 2 && ((frameTick_ / 90u) & 1u)) ? -1 : 1;
        DrawLittleDinosaur(fb, cx + 66, cy + 12, 1, previewGrav, rd.styleId,
                           static_cast<uint16_t>(sel ? frameTick_ * 6u : frameTick_ * 2u),
                           static_cast<uint16_t>(frameTick_ * (sel ? 5u : 2u) + r * 16u),
                           sel ? 140.0f : 0.0f, 0.0f, true, r == 1, sel ? 8 : 0, frameTick_, r == 2, sel);

        ui_.PushText(cx + 73, cy + 36, Tr(lang, kRoleNameIds[r]), kDinoPalettes[rd.styleId].highlight, 1, true, UI_ALIGN_CENTER);
        ui_.PushText(cx + 73, cy + 50, Tr(lang, kRoleTagIds[r]), RGB32(176, 236, 214), 0, false, UI_ALIGN_CENTER);
        if (sel) ui_.PushText(cx + 73, cy + 63, Tr(lang, T_ROLE_START_TAG), RGB32(255, 236, 82), 0, true, UI_ALIGN_CENTER);
    }

    // 6 Level List (5 Puzzle Stages + 3-Phase Boss Arena)
    ui_.PushBox(14, 108, 452, 138, RGB32(16, 20, 36), RGB32(96, 142, 198), false);
    for (int lv = 0; lv < MAX_LEVELS; ++lv) {
        int ly = 115 + lv * 21;
        bool sel = (lv == selectedLevel_);
        if (sel) ui_.PushBox(18, ly - 2, 444, 18, RGB32(42, 64, 104), RGB32(255, 224, 82), false);
        uint32_t col = sel ? RGB32(255, 236, 82) : ((lv == 5) ? RGB32(255, 136, 118) : RGB32(210, 224, 242));
        ui_.PushText(22, ly, sel ? ">" : " ", col, 1, false);
        ui_.PushText(32, ly, Tr(lang, kLevelNameIds[lv]), col, 1, false, UI_ALIGN_LEFT, 270);

        const char roleChars[3] = {'1', '2', '3'};
        for (int r = 0; r < 3; ++r) {
            char mark[6];
            std::snprintf(mark, sizeof(mark), "[%c]", save_.cleared[lv][r] ? roleChars[r] : '-');
            uint32_t mc = save_.cleared[lv][r] ? kDinoPalettes[r].highlight : RGB32(92, 102, 128);
            ui_.PushText(312 + r * 24, ly, mark, mc, 0, false);
        }
        if (save_.secretCleared[lv]) {
            ui_.PushText(388, ly, "[*]", RGB32(226, 118, 255), 0, true);
        }
        char info[32];
        uint32_t bt = save_.bestTicks[lv][selectedRole_];
        if (bt > 0) std::snprintf(info, sizeof(info), "%5.1fs", static_cast<float>(bt) / 60.0f);
        else        std::snprintf(info, sizeof(info), " --.-s");
        ui_.PushText(458, ly, info, RGB32(255, 214, 96), 0, false, UI_ALIGN_RIGHT);
    }

    ui_.PushText(LOGIC_W / 2, 253, Tr(lang, T_ROLE_SELECT_HINT), RGB32(188, 224, 246), 0, true, UI_ALIGN_CENTER);
}

void Game::DrawRoleGuideScreen() noexcept {
    // Items 7 & 12: Dedicated 2-Page Hero Ability & Mechanics/Puzzle Guide Screen!
    const Language lang = CurrentLang();
    renderer_.Clear(RGB32(18, 22, 40));

    if (guidePage_ == 0) {
        ui_.PushText(LOGIC_W / 2, 8, Tr(lang, T_GUIDE_HEADER_P1), RGB32(255, 230, 88), 1, true, UI_ALIGN_CENTER);

        const TextId d1[3] = {T_GUIDE_R0_DESC1, T_GUIDE_R1_DESC1, T_GUIDE_R2_DESC1};
        const TextId d2[3] = {T_GUIDE_R0_DESC2, T_GUIDE_R1_DESC2, T_GUIDE_R2_DESC2};
        const TextId d3[3] = {T_GUIDE_R0_DESC3, T_GUIDE_R1_DESC3, T_GUIDE_R2_DESC3};
        const TextId st[3] = {T_GUIDE_R0_STATS, T_GUIDE_R1_STATS, T_GUIDE_R2_STATS};
        uint32_t* fb = renderer_.FramebufferMut();

        for (int r = 0; r < 3; ++r) {
            int cx = 14 + r * 154;
            int cy = 28;
            renderer_.DrawRect(cx, cy, 146, 214, RGB32(26, 34, 58));
            renderer_.DrawRectOutline(cx, cy, 146, 214, kDinoPalettes[r].highlight);

            // Animated dinosaur preview at top of card
            int8_t gDir = (r == 2 && ((frameTick_ / 80u) & 1u)) ? -1 : 1;
            DrawLittleDinosaur(fb, cx + 66, cy + 16, 1, gDir, static_cast<uint8_t>(r),
                               static_cast<uint16_t>(frameTick_ * 5u),
                               static_cast<uint16_t>(frameTick_ * 5u + r * 14u),
                               130.0f, 0.0f, true, r == 1, 8, frameTick_, r == 2, true);

            char title[48];
            std::snprintf(title, sizeof(title), "[%d] %s", r + 1, Tr(lang, kRoleNameIds[r]));
            ui_.PushText(cx + 73, cy + 42, title, kDinoPalettes[r].highlight, 1, true, UI_ALIGN_CENTER);
            ui_.PushText(cx + 73, cy + 58, Tr(lang, kRoleTagIds[r]), RGB32(255, 230, 102), 0, true, UI_ALIGN_CENTER);

            // Wrapped descriptions strictly inside [cx + 8 .. cx + 138] (130 logical px wide) -> zero overflow!
            ui_.PushText(cx + 8, cy + 78,  Tr(lang, d1[r]), RGB32(226, 240, 255), 0, false, UI_ALIGN_LEFT, 130);
            ui_.PushText(cx + 8, cy + 112, Tr(lang, d2[r]), RGB32(168, 248, 210), 0, false, UI_ALIGN_LEFT, 130);
            ui_.PushText(cx + 8, cy + 148, Tr(lang, d3[r]), RGB32(255, 200, 148), 0, false, UI_ALIGN_LEFT, 130);

            ui_.PushBox(cx + 6, cy + 184, 134, 22, RGB32(16, 22, 38), RGB32(84, 118, 168), false);
            ui_.PushText(cx + 73, cy + 190, Tr(lang, st[r]), RGB32(148, 236, 255), 0, false, UI_ALIGN_CENTER);
        }
    } else {
        ui_.PushText(LOGIC_W / 2, 8, Tr(lang, T_GUIDE_HEADER_P2), RGB32(255, 230, 88), 1, true, UI_ALIGN_CENTER);

        const TextId titles[4] = {T_GUIDE_MECH_TITLE1, T_GUIDE_MECH_TITLE2, T_GUIDE_MECH_TITLE3, T_GUIDE_MECH_TITLE4};
        const TextId bodies[4] = {T_GUIDE_MECH_BODY1,  T_GUIDE_MECH_BODY2,  T_GUIDE_MECH_BODY3,  T_GUIDE_MECH_BODY4};
        const uint32_t borders[4] = {
            RGB32(118, 236, 148), RGB32(118, 224, 255), RGB32(255, 206, 84), RGB32(255, 112, 138)
        };
        for (int i = 0; i < 4; ++i) {
            int y = 28 + i * 54;
            ui_.PushBox(16, y, 448, 48, RGB32(24, 30, 52), borders[i], false);
            ui_.PushText(24, y + 5,  Tr(lang, titles[i]), borders[i], 1, true, UI_ALIGN_LEFT, 432);
            ui_.PushText(24, y + 20, Tr(lang, bodies[i]), RGB32(232, 242, 255), 0, false, UI_ALIGN_LEFT, 432);
        }
    }

    ui_.PushText(LOGIC_W / 2, 252, Tr(lang, T_GUIDE_FOOTER), RGB32(204, 234, 255), 0, true, UI_ALIGN_CENTER);
}

void Game::DrawPauseOverlay() noexcept {
    const Language lang = CurrentLang();
    uint32_t* fb = renderer_.FramebufferMut();
    for (int i = 0; i < LOGIC_W * LOGIC_H; ++i) fb[i] = BlendHalf(fb[i], RGB32(10, 12, 22));

    ui_.PushBox(124, 28, 232, 214, RGB32(20, 26, 46), RGB32(130, 236, 255), false);
    ui_.PushText(LOGIC_W / 2, 36, Tr(lang, T_PAUSE_TITLE), RGB32(255, 236, 82), 2, true, UI_ALIGN_CENTER);

    const TextId items[8] = {
        T_PAUSE_RESUME, T_PAUSE_RESTART, T_PAUSE_GUIDE, T_PAUSE_KEYS,
        T_PAUSE_LANG, T_PAUSE_DISPLAY, T_PAUSE_LEVEL_SEL, T_PAUSE_TITLE_SCR
    };
    for (int i = 0; i < 8; ++i) {
        bool sel = (i == menuCursor_);
        int y = 66 + i * 21;
        if (sel) ui_.PushBox(132, y - 2, 216, 17, RGB32(42, 66, 108), RGB32(255, 226, 82), false);
        uint32_t col = sel ? RGB32(255, 236, 82) : RGB32(216, 228, 244);
        if (sel) ui_.PushText(138, y, ">", col, 1, true);
        ui_.PushText(152, y, Tr(lang, items[i]), col, 1, true, UI_ALIGN_LEFT, 192);
    }
}

void Game::DrawKeyRemapScreen() noexcept {
    const Language lang = CurrentLang();
    renderer_.Clear(RGB32(18, 22, 38));
    ui_.PushText(LOGIC_W / 2, 8, Tr(lang, T_REMAP_TITLE), RGB32(255, 230, 88), 1, true, UI_ALIGN_CENTER);

    for (int i = 0; i < ACT_COUNT; ++i) {
        int y = 28 + i * 19;
        bool sel = (i == menuCursor_);
        if (sel) ui_.PushBox(40, y - 2, 400, 16, RGB32(38, 56, 92), RGB32(255, 226, 82), false);
        uint32_t col = sel ? RGB32(255, 236, 82) : RGB32(214, 226, 242);
        ui_.PushText(50, y, Tr(lang, kActionNameIds[i]), col, 1, false, UI_ALIGN_LEFT, 200);
        if (sel && waitingForKey_) {
            ui_.PushText(268, y, Tr(lang, T_REMAP_PRESS_KEY), RGB32(96, 255, 168), 1, false);
        } else {
            char kb[48];
            std::snprintf(kb, sizeof(kb), "%-6s / %-6s",
                          PlatformFS::VkToShortName(save_.keys.primary[i]),
                          PlatformFS::VkToShortName(save_.keys.secondary[i]));
            ui_.PushText(278, y, kb, RGB32(138, 242, 255), 1, false);
        }
    }
    int yReset = 224;
    bool selR = (menuCursor_ == ACT_COUNT);
    bool selB = (menuCursor_ == ACT_COUNT + 1);
    if (selR) ui_.PushBox(120, yReset - 2, 240, 16, RGB32(38, 56, 92), RGB32(255, 226, 82), false);
    if (selB) ui_.PushBox(120, yReset + 18, 240, 16, RGB32(38, 56, 92), RGB32(255, 226, 82), false);
    ui_.PushText(LOGIC_W / 2, yReset,      Tr(lang, T_REMAP_RESET), selR ? RGB32(255, 236, 82) : RGB32(210, 220, 236), 1, false, UI_ALIGN_CENTER);
    ui_.PushText(LOGIC_W / 2, yReset + 20, Tr(lang, T_REMAP_BACK),  selB ? RGB32(255, 236, 82) : RGB32(210, 220, 236), 1, false, UI_ALIGN_CENTER);
}

void Game::DrawLevelClearScreen() noexcept {
    const Language lang = CurrentLang();
    renderer_.Clear(RGB32(20, 32, 54));

    TextId hdrId = map_.isBossArena ? T_CLEAR_BOSS_TITLE : (clearedViaSecret_ ? T_CLEAR_SECRET_TITLE : T_CLEAR_TITLE);
    ui_.PushText(LOGIC_W / 2, 16, Tr(lang, hdrId), clearedViaSecret_ ? RGB32(236, 138, 255) : RGB32(255, 232, 72), 3, true, UI_ALIGN_CENTER);

    DrawLittleDinosaur(renderer_.FramebufferMut(), LOGIC_W / 2 - 6, 56, 1, 1, kRoles[selectedRole_].styleId,
                       static_cast<uint16_t>(frameTick_ * 8u), static_cast<uint16_t>(frameTick_ * 9u),
                       150.0f, 0.0f, true, false, 16, frameTick_, selectedRole_ == 2, false);

    char buf[128];
    std::snprintf(buf, sizeof(buf), "%s  -  %s",
                  Tr(lang, kLevelNameIds[Clamp(selectedLevel_, 0, MAX_LEVELS - 1)]),
                  Tr(lang, kRoleNameIds[Clamp(selectedRole_, 0, 2)]));
    ui_.PushText(LOGIC_W / 2, 82, buf, kDinoPalettes[kRoles[selectedRole_].styleId].highlight, 1, true, UI_ALIGN_CENTER);

    if (map_.isBossArena) {
        if (lang == LANG_ZH) {
            std::snprintf(buf, sizeof(buf), "通关用时：%.2f 秒   AI招式熵：%.2f bits   种子：%u",
                          levelTimeSec_, boss_.ComputeMoveEntropy(), runSeed_);
        } else {
            std::snprintf(buf, sizeof(buf), "TIME: %.2fS   BOSS AI ENTROPY: %.2f BITS   SEED: %u",
                          levelTimeSec_, boss_.ComputeMoveEntropy(), runSeed_);
        }
    } else {
        if (lang == LANG_ZH) {
            std::snprintf(buf, sizeof(buf), "通关用时：%.2f 秒   收集宝石：%d / %d   种子：%u",
                          levelTimeSec_, gemsInRun_, map_.totalGems, runSeed_);
        } else {
            std::snprintf(buf, sizeof(buf), "CLEAR TIME: %.2fS   GEMS: %d / %d   SEED: %u",
                          levelTimeSec_, gemsInRun_, map_.totalGems, runSeed_);
        }
    }
    ui_.PushText(LOGIC_W / 2, 100, buf, RGB32(236, 248, 255), 1, true, UI_ALIGN_CENTER);

    ui_.PushBox(80, 120, 320, 62, RGB32(14, 20, 36), RGB32(102, 198, 244), false);
    for (int r = 0; r < 3; ++r) {
        uint32_t bt = save_.bestTicks[selectedLevel_][r];
        if (lang == LANG_ZH) {
            if (bt > 0) std::snprintf(buf, sizeof(buf), "%s   最佳用时：%6.2f 秒", Tr(lang, kRoleNameIds[r]), static_cast<float>(bt) / 60.0f);
            else        std::snprintf(buf, sizeof(buf), "%s   最佳用时：  --.-- 秒", Tr(lang, kRoleNameIds[r]));
        } else {
            if (bt > 0) std::snprintf(buf, sizeof(buf), "%-12s   BEST: %6.2f S", Tr(lang, kRoleNameIds[r]), static_cast<float>(bt) / 60.0f);
            else        std::snprintf(buf, sizeof(buf), "%-12s   BEST:   --.-- S", Tr(lang, kRoleNameIds[r]));
        }
        ui_.PushText(LOGIC_W / 2, 128 + r * 17, buf, kDinoPalettes[r].highlight, 1, false, UI_ALIGN_CENTER);
    }

    const TextId opts[3] = {T_CLEAR_NEXT, T_CLEAR_REPLAY, T_CLEAR_SELECT};
    for (int i = 0; i < 3; ++i) {
        bool sel = (i == menuCursor_);
        int y = 194 + i * 21;
        if (sel) ui_.PushBox(156, y - 2, 168, 17, RGB32(42, 64, 104), RGB32(255, 226, 82), false);
        uint32_t col = sel ? RGB32(255, 236, 82) : RGB32(214, 226, 244);
        ui_.PushText(LOGIC_W / 2, y, Tr(lang, opts[i]), col, 1, true, UI_ALIGN_CENTER);
    }
}

void Game::RenderFrame(float alpha) noexcept {
    ui_.Clear();
    if (screen_ == SCR_TITLE)             DrawTitleScreen();
    else if (screen_ == SCR_ROLE_SELECT)  DrawRoleSelectScreen();
    else if (screen_ == SCR_ROLE_GUIDE)   DrawRoleGuideScreen();
    else if (screen_ == SCR_KEY_REMAP)    DrawKeyRemapScreen();
    else if (screen_ == SCR_LEVEL_CLEAR)  DrawLevelClearScreen();
    else {
        HudInfo hud;
        hud.levelIdx          = selectedLevel_;
        hud.roleIdx           = selectedRole_;
        hud.gemsCollected     = gemsInRun_;
        hud.gemsTotal         = map_.totalGems;
        hud.runSeed           = runSeed_;
        hud.levelTimeSec      = levelTimeSec_;
        hud.swapCooldown      = roleSwapCooldown_;
        hud.showcaseBannerT   = showcaseBannerT_;
        hud.checkpointBannerT = checkpointBannerT_;
        hud.puzzleBannerT     = puzzleBannerT_;
        std::memcpy(hud.puzzleBannerText, puzzleBannerText_, sizeof(puzzleBannerText_));
        hud.nearbySignIdx     = map_.FindNearbySign(player_.pos.x + player_.w * 0.5f, player_.pos.y + player_.h * 0.5f);
        hud.lang              = CurrentLang();
        hud.debugOverlay      = debugOverlay_;
        hud.muted             = audio_.IsMuted();
        hud.presenterName     = platform_ ? platform_->GetPresenterName() : "SW";
        hud.camDeadX          = camera_.deadX;
        hud.camDeadY          = camera_.deadY;
        hud.camDeadW          = camera_.deadW;
        hud.camDeadH          = camera_.deadH;

        renderer_.DrawWorld(map_, player_, kRoles[selectedRole_], entities_, grid_, particles_,
                            map_.isBossArena ? &boss_ : nullptr,
                            camera_.Interpolated(alpha), alpha, frameTick_, hud, stats_, &ui_);
        if (screen_ == SCR_PAUSED) DrawPauseOverlay();
    }
    DrawSystemNoticeOverlay();
}

void Game::RenderScreenForSnapshot(GameScreen scr, Language lang, int guidePage) noexcept {
    renderer_.Init();
    save_.SetDefaults();
    save_.lang = static_cast<uint8_t>(lang);
    screen_ = scr;
    guidePage_ = guidePage;
    frameTick_ = 42;
    RenderFrame(1.0f);
}

void Game::Run() noexcept {
    while (!wantQuit_ && platform_->PollEvents()) {
        double frameStart = platform_->NowSeconds();
        int steps = clock_.Advance(frameStart);
        stats_.fps = clock_.smoothedFps;

        bool trackZeroAlloc = (screen_ == SCR_PLAYING);
        if (trackZeroAlloc) AllocStats::BeginFrame();

        double tUpd0 = platform_->NowSeconds();
        for (int s = 0; s < steps; ++s) {
            UpdateFixedTick();
            if (wantQuit_) break;
        }
        double tUpd1 = platform_->NowSeconds();
        if (steps > 0) stats_.updateUs = static_cast<float>((tUpd1 - tUpd0) * 1e6);

        double tRnd0 = platform_->NowSeconds();
        RenderFrame(clock_.Alpha());
        double tRnd1 = platform_->NowSeconds();
        stats_.renderUs = static_cast<float>((tRnd1 - tRnd0) * 1e6);

        if (trackZeroAlloc) {
            stats_.frameAllocs    = AllocStats::EndFrame();
            stats_.maxFrameAllocs = AllocStats::maxFrameAllocs;
        }

        platform_->Present(renderer_.Framebuffer(), &ui_);
        audio_.Pump();
        // Precision 60Hz frame pacing (Item 10: locked 60.0 FPS @ 1080p!)
        platform_->PaceFrame60Hz(frameStart);
    }
}

Game* CreateStaticGameInstance() noexcept {
    std::memset(g_gameStorage, 0, sizeof(g_gameStorage));
    return new (g_gameStorage) Game();
}

void DestroyStaticGameInstance(Game* g) noexcept {
    if (g) g->~Game();
}

} // namespace dino
