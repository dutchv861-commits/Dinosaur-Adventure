#include "core/types.hpp"
#include "core/clock.hpp"
#include "core/input.hpp"
#include "core/config.hpp"
#include "core/i18n.hpp"
#include "core/alloc_tracker.hpp"
#include "math/rng.hpp"
#include "ability/ability.hpp"
#include "world/tilemap.hpp"
#include "world/level_loader.hpp"
#include "entity/entity_pool.hpp"
#include "entity/spatial_grid.hpp"
#include "physics/physics.hpp"
#include "boss/boss_ai.hpp"
#include "boss/replay.hpp"
#include "render/renderer.hpp"
#include "render/ui_overlay.hpp"
#include "platform/win32_platform.hpp"
#include "game/camera.hpp"
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

void* operator new(std::size_t sz) {
    dino::AllocStats::OnAlloc(sz);
    void* p = std::malloc(sz ? sz : 1);
    if (!p) throw std::bad_alloc();
    return p;
}
void operator delete(void* p) noexcept { if (p) { dino::AllocStats::OnFree(); std::free(p); } }
void operator delete(void* p, std::size_t) noexcept { if (p) { dino::AllocStats::OnFree(); std::free(p); } }

using namespace dino;

static int g_passed = 0;
static int g_failed = 0;

#define CHECK(cond, msg) do { \
    if (cond) { ++g_passed; } \
    else { ++g_failed; std::printf("  [FAIL] %s (line %d)\n", msg, __LINE__); } \
} while (0)

static TileMap      g_map;
static EntityPool   g_pool;
static SpatialGrid  g_grid;
static ParticlePool g_parts;
static Renderer     g_renderer;
static UiOverlay    g_ui;

static void MakeTestArena(TileMap& m) {
    const char* txt =
        "NAME: TEST ARENA\n"
        "THEME: 0\n"
        "PUZZLE: 3SAT\n"
        "MAP_BEGIN\n"
        "########################################\n"
        "#......................................#\n"
        "#......................................#\n"
        "#.........U..............V.............#\n"
        "#......................................#\n"
        "#......................................#\n"
        "#......................................#\n"
        "#.................----.................#\n"
        "#......................................#\n"
        "#...........B?S..abc...................#\n"
        "#.......................AV.............#\n"
        "#..P......F..A..V@....v................#\n"
        "############~~~~O~~~~=~~~~::::##########\n"
        "############~~~~~~~~~~~~~~::R:##########\n"
        "########################################\n"
        "MAP_END\n";
    LoadLevelFromMemory(txt, m, g_pool, 1337u);
}

static void TestCorePhysicsAndWaterBreachSpikes() {
    std::printf("[Test] Core Physics + Bug #1 (Water-Breach Spike Lethality on A & V)...\n");
    MakeTestArena(g_map);

    auto simPeakAtHz = [&](double hz) -> float {
        FixedClock clk; clk.Reset(0.0);
        PlayerState p; p.ResetAt(48.0f, 11 * 16.0f + 2.0f, 1, kRoles[0]); p.onGround = true;
        float minY = p.pos.y; double t = 0.0; int tick = 0;
        for (int f = 0; f < static_cast<int>(hz); ++f) {
            t += 1.0 / hz;
            int steps = clk.Advance(t);
            for (int s = 0; s < steps; ++s) {
                InputState in;
                uint16_t held = (tick < 30) ? static_cast<uint16_t>(1u << ACT_JUMP) : 0u;
                in.prevHeld = (tick > 0 && tick <= 30) ? static_cast<uint16_t>(1u << ACT_JUMP) : 0u;
                in.UpdateFromHeld(held);
                p = StepPlayerPhysics(p, in, kRoles[0], g_map, FIXED_DT).state;
                if (p.pos.y < minY) minY = p.pos.y;
                ++tick;
            }
        }
        return (11 * 16.0f + 2.0f) - minY;
    };
    float p60 = simPeakAtHz(60.0), p144 = simPeakAtHz(144.0);
    CHECK(AbsF(p60 - p144) < 0.01f, "60Hz vs 144Hz identical jump apex");

    // Bug #1A & Floating-Spike Contact-Face Regression:
    // Floating UP-spike 'A' at (13, 11) has sharp tips on TOP and flat back on BOTTOM:
    //  - Jumping/breaching UP from below into its flat BACK face -> MUST BE SAFE (no death!)
    //  - Touching its LEFT/RIGHT SIDE face -> MUST BE SAFE (no death!)
    //  - Falling DOWN from above onto its sharp TOP tip face -> MUST BE LETHAL!
    {
        // 1) Breaching upward from water (13, 12) into flat BACK (bottom) of floating 'A' at (13, 11): SAFE!
        PlayerState p;
        p.ResetAt(13 * 16.0f + 2.0f, 12 * 16.0f + 1.0f, 1, kRoles[1]);
        p.inWater = true; p.wasInWater = true; p.vel.y = -240.0f;
        InputState up; up.UpdateFromHeld(1u << ACT_JUMP);
        bool hitSpike = false;
        for (int i = 0; i < 12; ++i) {
            auto r = StepPlayerPhysics(p, up, kRoles[1], g_map, FIXED_DT);
            p = r.state;
            if (r.events.hitLethalSpike) { hitSpike = true; break; }
        }
        CHECK(!hitSpike && p.pos.y >= 12 * 16.0f - 0.5f,
              "Floating 'A' spike: jumping/breaching into flat BACK (bottom) is safe solid bonk, not lethal");

        // 2) Moving horizontally into LEFT SIDE of floating 'A' at (13, 11): SAFE!
        PlayerState ps;
        ps.ResetAt(12 * 16.0f + 3.0f, 11 * 16.0f + 1.0f, 1, kRoles[0]);
        ps.vel.x = 160.0f; ps.vel.y = 0.0f;
        InputState right; right.UpdateFromHeld(1u << ACT_RIGHT);
        auto rs = StepPlayerPhysics(ps, right, kRoles[0], g_map, FIXED_DT);
        CHECK(!rs.events.hitLethalSpike && rs.state.pos.x + rs.state.w <= 13 * 16.0f + 0.01f,
              "Floating 'A' spike: contacting LEFT/RIGHT SIDE face is safe, not lethal");

        // 3) Falling downward from above onto TOP TIPS (danger face) of floating 'A' at (13, 11): LETHAL!
        PlayerState pt;
        pt.ResetAt(13 * 16.0f + 2.0f, 10 * 16.0f + 1.0f, 1, kRoles[0]);
        pt.vel.y = 140.0f;
        InputState idle; idle.UpdateFromHeld(0);
        bool hitTopTips = false;
        for (int i = 0; i < 6; ++i) {
            auto rt = StepPlayerPhysics(pt, idle, kRoles[0], g_map, FIXED_DT);
            pt = rt.state;
            if (rt.events.hitLethalSpike) { hitTopTips = true; break; }
        }
        CHECK(hitTopTips, "Floating 'A' spike: entering from TOP tip direction (danger face) is lethal");

        // 4) Floating DOWN-spike 'V' at (25, 3) under INVERTED gravity (gravDir = -1):
        //    - Jumping DOWN from above into its flat BACK (top) -> SAFE!
        //    - Touching its SIDE -> SAFE!
        //    - Rising/falling UP from below into its sharp BOTTOM tips -> LETHAL!
        PlayerState pvBack;
        pvBack.ResetAt(25 * 16.0f + 2.0f, 2 * 16.0f + 1.0f, -1, kRoles[2]);
        pvBack.vel.y = 180.0f; // Jumping downward (against -1 gravity) into V's flat TOP back!
        bool hitVBack = false;
        for (int i = 0; i < 6; ++i) {
            auto r = StepPlayerPhysics(pvBack, idle, kRoles[2], g_map, FIXED_DT);
            pvBack = r.state;
            if (r.events.hitLethalSpike) { hitVBack = true; break; }
        }
        CHECK(!hitVBack && pvBack.pos.y + pvBack.h <= 3 * 16.0f + 0.01f,
              "Floating 'V' spike (inverted gravDir=-1): hitting flat BACK (top) is safe, not lethal");

        PlayerState pvSide;
        pvSide.ResetAt(24 * 16.0f + 3.0f, 3 * 16.0f + 1.0f, -1, kRoles[2]);
        pvSide.vel.x = 160.0f; pvSide.vel.y = 0.0f;
        auto rvs = StepPlayerPhysics(pvSide, right, kRoles[2], g_map, FIXED_DT);
        CHECK(!rvs.events.hitLethalSpike && rvs.state.pos.x + rvs.state.w <= 25 * 16.0f + 0.01f,
              "Floating 'V' spike (inverted gravDir=-1): contacting SIDE face is safe, not lethal");

        PlayerState pvTip;
        pvTip.ResetAt(25 * 16.0f + 2.0f, 4 * 16.0f + 1.0f, -1, kRoles[2]);
        pvTip.vel.y = -140.0f; // Moving upward into V's sharp BOTTOM tips!
        bool hitVTip = false;
        for (int i = 0; i < 6; ++i) {
            auto r = StepPlayerPhysics(pvTip, idle, kRoles[2], g_map, FIXED_DT);
            pvTip = r.state;
            if (r.events.hitLethalSpike) { hitVTip = true; break; }
        }
        CHECK(hitVTip, "Floating 'V' spike (inverted gravDir=-1): entering from BOTTOM tip face is lethal");

        // 5) Floating DOWN-spike 'V' at (25, 3) under NORMAL gravity (gravDir = +1):
        //    - Falling onto flat TOP (back) -> SAFE walkable floor!
        //    - Contacting LEFT/RIGHT SIDE -> SAFE!
        //    - Jumping UP into sharp BOTTOM tips -> LETHAL!
        PlayerState pvNormBack;
        pvNormBack.ResetAt(25 * 16.0f + 2.0f, 2 * 16.0f + 1.0f, 1, kRoles[0]);
        pvNormBack.vel.y = 140.0f;
        bool hitVNormBack = false;
        for (int i = 0; i < 6; ++i) {
            auto r = StepPlayerPhysics(pvNormBack, idle, kRoles[0], g_map, FIXED_DT);
            pvNormBack = r.state;
            if (r.events.hitLethalSpike) { hitVNormBack = true; break; }
        }
        CHECK(!hitVNormBack && pvNormBack.onGround && pvNormBack.pos.y + pvNormBack.h <= 3 * 16.0f + 0.01f,
              "Floating 'V' spike (normal gravDir=+1): landing on flat BACK (top) is safe solid floor");

        PlayerState pvNormSide;
        pvNormSide.ResetAt(24 * 16.0f + 3.0f, 3 * 16.0f + 1.0f, 1, kRoles[0]);
        pvNormSide.vel.x = 160.0f; pvNormSide.vel.y = 0.0f;
        auto rvns = StepPlayerPhysics(pvNormSide, right, kRoles[0], g_map, FIXED_DT);
        CHECK(!rvns.events.hitLethalSpike && rvns.state.pos.x + rvns.state.w <= 25 * 16.0f + 0.01f,
              "Floating 'V' spike (normal gravDir=+1): contacting SIDE face is safe, not lethal");

        // 6) Floating UP-spike 'A' at (13, 11) under INVERTED gravity (gravDir = -1):
        //    - Rising onto flat BOTTOM (back) -> SAFE walkable ceiling!
        //    - Jumping DOWN into sharp TOP tips -> LETHAL!
        PlayerState paInvTip;
        paInvTip.ResetAt(13 * 16.0f + 2.0f, 10 * 16.0f + 1.0f, -1, kRoles[2]);
        paInvTip.vel.y = 180.0f; // Jumping downward against -1 gravity onto A's sharp TOP tips!
        bool hitAInvTip = false;
        for (int i = 0; i < 6; ++i) {
            auto r = StepPlayerPhysics(paInvTip, idle, kRoles[2], g_map, FIXED_DT);
            paInvTip = r.state;
            if (r.events.hitLethalSpike) { hitAInvTip = true; break; }
        }
        CHECK(hitAInvTip, "Floating 'A' spike (inverted gravDir=-1): entering TOP tip face is lethal");

        // 7) Direct TileMap::IsLethalSpike contact-face overload verification (back, side, corner-dodge, tip)
        CHECK(!g_map.IsLethalSpike(13, 11, 13 * 16.0f + 2.0f, 12 * 16.0f + 2.0f, 13 * 16.0f + 2.0f, 12 * 16.0f, 12.0f, 14.0f),
              "TileMap::IsLethalSpike contact overload: bottom (back) of 'A' is safe");
        CHECK(!g_map.IsLethalSpike(13, 11, 12 * 16.0f + 2.0f, 11 * 16.0f + 1.0f, 12 * 16.0f + 6.0f, 11 * 16.0f + 1.0f, 12.0f, 14.0f),
              "TileMap::IsLethalSpike contact overload: side of 'A' is safe");
        CHECK(!g_map.IsLethalSpike(13, 11, 12 * 16.0f + 5.5f, 10 * 16.0f + 1.0f, 12 * 16.0f + 3.0f, 10 * 16.0f + 5.0f, 12.0f, 14.0f),
              "TileMap::IsLethalSpike contact overload: dodging sideways past corner of 'A' is safe");
        CHECK(g_map.IsLethalSpike(13, 11, 13 * 16.0f + 2.0f, 10 * 16.0f, 13 * 16.0f + 2.0f, 10 * 16.0f + 3.0f, 12.0f, 14.0f),
              "TileMap::IsLethalSpike contact overload: top (tip) of 'A' is lethal");
        CHECK(!g_map.IsLethalSpike(25, 3, 25 * 16.0f + 2.0f, 2 * 16.0f, 25 * 16.0f + 2.0f, 2 * 16.0f + 2.0f, 12.0f, 14.0f),
              "TileMap::IsLethalSpike contact overload: top (back) of 'V' is safe");
        CHECK(!g_map.IsLethalSpike(25, 3, 24 * 16.0f + 2.0f, 3 * 16.0f + 1.0f, 24 * 16.0f + 6.0f, 3 * 16.0f + 1.0f, 12.0f, 14.0f),
              "TileMap::IsLethalSpike contact overload: side of 'V' is safe");
        CHECK(g_map.IsLethalSpike(25, 3, 25 * 16.0f + 2.0f, 4 * 16.0f + 2.0f, 25 * 16.0f + 2.0f, 4 * 16.0f - 1.0f, 12.0f, 14.0f),
              "TileMap::IsLethalSpike contact overload: bottom (tip) of 'V' is lethal");
    }

    // Bug #1B: Diver breaching upward out of water (col 16 row 12 '~') into DOWN-spike 'V' at col 16 row 11!
    {
        PlayerState p;
        p.ResetAt(16 * 16.0f + 2.0f, 12 * 16.0f + 1.0f, 1, kRoles[1]);
        p.inWater = true; p.wasInWater = true; p.vel.y = -240.0f;
        InputState up; up.UpdateFromHeld(1u << ACT_JUMP);
        bool hitSpike = false;
        for (int i = 0; i < 12; ++i) {
            auto r = StepPlayerPhysics(p, up, kRoles[1], g_map, FIXED_DT);
            p = r.state;
            if (r.events.hitLethalSpike) { hitSpike = true; break; }
        }
        CHECK(hitSpike, "Bug #1: Breaching upward from water into downward spike 'V' tips triggers lethal spike death");
    }

    // Stomp check
    AABB enemy = {100.0f, 100.0f, 14.0f, 14.0f};
    PlayerState p; p.ResetAt(100.0f, 87.0f, 1, kRoles[0]); p.prevPos = {100.0f, 84.0f}; p.vel.y = 160.0f;
    CHECK(IsStompContact(p, enemy, kRoles[0], g_map), "Descending top contact triggers stomp");
}

static bool LoadResolvedLevel(const char* relPath, TileMap& map, EntityPool& pool, uint32_t seed) noexcept {
    char resolved[320] = {};
    if (!PlatformFS::ResolveAssetPath(relPath, resolved, sizeof(resolved))) return false;
    return LoadLevelFromFile(resolved, map, pool, seed);
}

static void TestSaveRoundtripAndI18nAndMechanisms() {
    std::printf("[Test] Bug #2 (Save v3 Roundtrip), Default Chinese i18n, Puzzles, Vehicles...\n");
    MakeTestArena(g_map);

    // Bug #2 & Default Chinese: WriteSaveData + LoadSaveData roundtrip MUST succeed and preserve version/lang/progress!
    {
        SaveData w; w.SetDefaults();
        CHECK(w.lang == LANG_ZH, "Default language is Simplified Chinese (LANG_ZH)");
        CHECK(w.version == SaveData::CURRENT_VERSION, "SaveData defaults to CURRENT_VERSION");
        w.cleared[0][1] = 1;
        w.secretCleared[0] = 1;
        w.bestTicks[0][1] = 1234u;
        w.lang = LANG_EN;
        CHECK(Win32Platform::WriteSaveData(w), "WriteSaveData writes v3 save file cleanly");
        SaveData r;
        CHECK(Win32Platform::LoadSaveData(r), "Bug #2: LoadSaveData accepts written save version without rejecting");
        CHECK(r.cleared[0][1] == 1 && r.secretCleared[0] == 1 && r.bestTicks[0][1] == 1234u && r.lang == LANG_EN,
              "SaveData roundtrip preserves progress, secret exit flag, best time, and language");
        // Restore default Chinese save cleanly for user launch!
        w.SetDefaults();
        Win32Platform::WriteSaveData(w);
    }

#ifdef _WIN32
    // P1: Legacy v1 -> v3 & v2 -> v3 lossless save migration + corrupt/future .bak preservation!
    {
        char tmpDir[MAX_PATH] = {};
        GetTempPathA(MAX_PATH, tmpDir);
        char baseDir[MAX_PATH] = {};
        std::snprintf(baseDir, sizeof(baseDir), "%sdino_p123_test", tmpDir);
        CreateDirectoryA(baseDir, nullptr);

        // P1a: Exact v1 binary save -> migrates cleanly to v3 preserving progress & keys!
        char v1Path[MAX_PATH] = {};
        std::snprintf(v1Path, sizeof(v1Path), "%s\\save_v1.dat", baseDir);
        SaveDataV1 oldV1 = {};
        oldV1.magic = SaveData::MAGIC;
        oldV1.version = 1u;
        oldV1.unlockedLevel = 4;
        oldV1.lastRole = 2;
        oldV1.lastLevel = 3;
        oldV1.muted = 1;
        oldV1.cleared[2][1] = 1;
        oldV1.bestTicks[2][1] = 987u;
        oldV1.collectedGems[2] = 0x15ull;
        oldV1.totalGemsKnown[2] = 11;
        oldV1.primaryKeys[ACT_LEFT] = 'J';
        oldV1.primaryKeys[ACT_RIGHT] = 'L';
        oldV1.primaryKeys[ACT_JUMP] = 'I';
        oldV1.primaryKeys[7] = 'B'; // v1 ACT_PAUSE slot
        FILE* f1 = std::fopen(v1Path, "wb");
        if (f1) { std::fwrite(&oldV1, 1, sizeof(oldV1), f1); std::fclose(f1); }

        SaveData mig1;
        SaveLoadStatus st1 = SAVE_LOAD_NOT_FOUND;
        uint32_t from1 = 0u;
        CHECK(Win32Platform::LoadSaveDataAt(v1Path, mig1, &st1, &from1), "P1: Legacy v1 save loads via automatic migration");
        CHECK(st1 == SAVE_LOAD_MIGRATED && from1 == 1u, "P1: Reports SAVE_LOAD_MIGRATED from v1");
        CHECK(mig1.version == SaveData::CURRENT_VERSION && mig1.lang == LANG_ZH &&
              mig1.cleared[2][1] == 1 && mig1.bestTicks[2][1] == 987u && mig1.collectedGems[2] == 0x15ull &&
              mig1.keys.primary[ACT_LEFT] == 'J' && mig1.keys.primary[ACT_PAUSE] == 'B' &&
              mig1.keys.primary[ACT_SHOOT] == 'F',
              "P1: v1 -> v3 migration preserves progress, gems, remapped keys, and default Chinese");

        // Verify on-disk v1 save was atomically upgraded to v3!
        SaveData re1;
        SaveLoadStatus st1Re = SAVE_LOAD_NOT_FOUND;
        CHECK(Win32Platform::LoadSaveDataAt(v1Path, re1, &st1Re, nullptr) && st1Re == SAVE_LOAD_OK,
              "P1: Migrated v1 save is atomically persisted as native v3 on disk");

        // P1b: Exact v2 binary save (6 stages + Boss + 10 bindings) -> migrates cleanly to v3!
        char v2Path[MAX_PATH] = {};
        std::snprintf(v2Path, sizeof(v2Path), "%s\\save_v2.dat", baseDir);
        SaveDataV2 oldV2 = {};
        oldV2.magic = SaveData::MAGIC;
        oldV2.version = 2u;
        oldV2.unlockedLevel = 5;
        oldV2.lastRole = 1;
        oldV2.lastLevel = 5;
        oldV2.cleared[5][2] = 1;
        oldV2.bestTicks[5][2] = 654u;
        oldV2.collectedGems[4] = 0x2Bull;
        oldV2.keys.SetDefaults();
        oldV2.keys.primary[ACT_SHOOT] = 'G';
        FILE* f2 = std::fopen(v2Path, "wb");
        if (f2) { std::fwrite(&oldV2, 1, sizeof(oldV2), f2); std::fclose(f2); }

        SaveData mig2;
        SaveLoadStatus st2 = SAVE_LOAD_NOT_FOUND;
        uint32_t from2 = 0u;
        CHECK(Win32Platform::LoadSaveDataAt(v2Path, mig2, &st2, &from2), "P1: Legacy v2 save loads via automatic migration");
        CHECK(st2 == SAVE_LOAD_MIGRATED && from2 == 2u, "P1: Reports SAVE_LOAD_MIGRATED from v2");
        CHECK(mig2.cleared[5][2] == 1 && mig2.bestTicks[5][2] == 654u && mig2.collectedGems[4] == 0x2Bull &&
              mig2.keys.primary[ACT_SHOOT] == 'G' && mig2.lang == LANG_ZH,
              "P1: v2 -> v3 migration preserves Boss progress, gems, keys, and sets default Chinese");

        // P1c: Unrecognized future v99 save -> backs up to .bak, resets to defaults, reports SAVE_LOAD_RESET_CORRUPT!
        char v99Path[MAX_PATH] = {}, v99Bak[MAX_PATH] = {};
        std::snprintf(v99Path, sizeof(v99Path), "%s\\save_v99.dat", baseDir);
        std::snprintf(v99Bak, sizeof(v99Bak), "%s.bak", v99Path);
        DeleteFileA(v99Bak);
        SaveData bad; bad.SetDefaults(); bad.version = 99u;
        FILE* f99 = std::fopen(v99Path, "wb");
        if (f99) { std::fwrite(&bad, 1, sizeof(bad), f99); std::fclose(f99); }

        SaveData r99;
        SaveLoadStatus st99 = SAVE_LOAD_OK;
        uint32_t from99 = 0u;
        CHECK(!Win32Platform::LoadSaveDataAt(v99Path, r99, &st99, &from99) && st99 == SAVE_LOAD_RESET_CORRUPT && from99 == 99u,
              "P1: Unsupported future save triggers SAVE_LOAD_RESET_CORRUPT notification");
        CHECK(GetFileAttributesA(v99Bak) != INVALID_FILE_ATTRIBUTES,
              "P1: Corrupt/future save is preserved as .bak instead of silently discarded");

        // P2: Resource resolution prioritizes EXE directory over CWD (stale CWD decoy NEVER shadows exe levels!)
        char origCwd[MAX_PATH] = {};
        GetCurrentDirectoryA(MAX_PATH, origCwd);
        char decoyLvDir[MAX_PATH] = {}, decoyFile[MAX_PATH] = {};
        std::snprintf(decoyLvDir, sizeof(decoyLvDir), "%s\\levels", baseDir);
        CreateDirectoryA(decoyLvDir, nullptr);
        std::snprintf(decoyFile, sizeof(decoyFile), "%s\\level1.txt", decoyLvDir);
        FILE* fd = std::fopen(decoyFile, "wb");
        if (fd) { std::fputs("DECOY_CWD_LEVEL\n", fd); std::fclose(fd); }

        SetCurrentDirectoryA(baseDir);
        char resolvedP2[MAX_PATH] = {};
        bool okP2 = Win32Platform::ResolveAssetPath("levels/level1.txt", resolvedP2, sizeof(resolvedP2));
        SetCurrentDirectoryA(origCwd);
        CHECK(okP2 && _stricmp(resolvedP2, decoyFile) != 0,
              "P2: ResolveAssetPath prioritizes exe-relative levels over stale CWD decoy");

        // P3: Atomic write leaves zero .tmp leftovers & never silently truncates a read-only/unwritable target!
        char atomicPath[MAX_PATH] = {}, atomicTmp[MAX_PATH] = {};
        std::snprintf(atomicPath, sizeof(atomicPath), "%s\\atomic_save.dat", baseDir);
        std::snprintf(atomicTmp, sizeof(atomicTmp), "%s.tmp", atomicPath);
        SetFileAttributesA(atomicPath, FILE_ATTRIBUTE_NORMAL);
        DeleteFileA(atomicPath);
        DeleteFileA(atomicTmp);

        SaveData a1; a1.SetDefaults(); a1.bestTicks[0][0] = 777u;
        CHECK(Win32Platform::WriteSaveDataAt(atomicPath, a1) &&
              GetFileAttributesA(atomicTmp) == INVALID_FILE_ATTRIBUTES,
              "P3: Atomic write commits cleanly with zero leftover .tmp file");

        // Make target read-only so replacement fails; verify WriteSaveDataAt returns false AND original data stays 100% intact!
        SetFileAttributesA(atomicPath, FILE_ATTRIBUTE_READONLY);
        SaveData a2; a2.SetDefaults(); a2.bestTicks[0][0] = 9999u;
        bool roWrite = Win32Platform::WriteSaveDataAt(atomicPath, a2);
        SaveData aCheck;
        bool roRead = Win32Platform::LoadSaveDataAt(atomicPath, aCheck, nullptr, nullptr);
        SetFileAttributesA(atomicPath, FILE_ATTRIBUTE_NORMAL);
        CHECK(!roWrite && roRead && aCheck.bestTicks[0][0] == 777u &&
              GetFileAttributesA(atomicTmp) == INVALID_FILE_ATTRIBUTES,
              "P3: Atomic write failure returns false (not silent) and preserves intact previous save");

        // Clean up temp test directory
        DeleteFileA(v1Path);
        DeleteFileA(v2Path);
        DeleteFileA(v99Path);
        DeleteFileA(v99Bak);
        DeleteFileA(decoyFile);
        DeleteFileA(atomicPath);
        DeleteFileA(atomicTmp);
        RemoveDirectoryA(decoyLvDir);
        RemoveDirectoryA(baseDir);
    }
#endif

    // Bilingual i18n completeness check: every TextId has non-empty Chinese and English strings
    {
        bool allValid = true;
        for (uint16_t id = 0; id < T_COUNT; ++id) {
            const char* zh = Tr(LANG_ZH, static_cast<TextId>(id));
            const char* en = Tr(LANG_EN, static_cast<TextId>(id));
            if (!zh || !zh[0] || !en || !en[0]) { allValid = false; break; }
        }
        CHECK(allValid, "Item 13: All bilingual ZH/EN i18n strings non-empty");
    }

    // Water-reset for non-divers
    {
        PlayerState p; p.ResetAt(14 * 16.0f, 13 * 16.0f, 1, kRoles[0]);
        InputState idle; idle.UpdateFromHeld(0);
        CHECK(StepPlayerPhysics(p, idle, kRoles[0], g_map, FIXED_DT).events.hitWaterReset,
              "Classic entering water triggers reset to checkpoint");
    }

    // Diver hydro-boost
    {
        auto measureSwimVx = [&](bool holdRun) -> float {
            PlayerState p; p.ResetAt(13 * 16.0f, 13 * 16.0f, 1, kRoles[1]);
            InputState in;
            for (int i = 0; i < 30; ++i) {
                uint16_t mask = (1u << ACT_RIGHT) | (holdRun ? (1u << ACT_RUN) : 0u);
                in.UpdateFromHeld(mask);
                p = StepPlayerPhysics(p, in, kRoles[1], g_map, FIXED_DT).state;
            }
            return p.vel.x;
        };
        float normalVx = measureSwimVx(false);
        float boostVx  = measureSwimVx(true);
        CHECK(boostVx > normalVx + 50.0f, "Diver hydro-boost significantly faster underwater");
    }

    // AntiGrav anytime flip
    {
        PlayerState p; p.ResetAt(6 * 16.0f, 6 * 16.0f, 1, kRoles[2]);
        p.onGround = false;
        InputState inFlip; inFlip.UpdateFromHeld(1u << ACT_FLIP);
        auto r = StepPlayerPhysics(p, inFlip, kRoles[2], g_map, FIXED_DT);
        CHECK(r.events.didFlip && r.state.gravDir == -1, "AntiGrav flips gravity mid-air anytime");
    }

    // Weapon 1.0s cooldown + warning
    {
        PlayerState p; p.ResetAt(48.0f, 11 * 16.0f + 2.0f, 1, kRoles[0]);
        p.hasWeapon = true;
        InputState fire; fire.UpdateFromHeld(1u << ACT_SHOOT);
        auto r1 = StepPlayerPhysics(p, fire, kRoles[0], g_map, FIXED_DT);
        CHECK(r1.events.didShoot && r1.state.weaponCooldown >= 0.98f, "Weapon fires with 1.0s cooldown");
        p = r1.state;
        InputState rel; rel.UpdateFromHeld(0);
        for (int i = 0; i < 6; ++i) p = StepPlayerPhysics(p, rel, kRoles[0], g_map, FIXED_DT).state;
        InputState fire2; fire2.prevHeld = 0; fire2.UpdateFromHeld(1u << ACT_SHOOT);
        auto r2 = StepPlayerPhysics(p, fire2, kRoles[0], g_map, FIXED_DT);
        CHECK(!r2.events.didShoot && r2.events.didShootCooldownWarn, "Spamming weapon triggers cooldown warning");
    }

    // Reversed spike floors (flat back still walkable!)
    CHECK(g_map.IsLethalSpike(24, 10, +1) && g_map.IsSolidFor(24, 10, kRoles[2].abil, +1), "Up-spike A has top hazard upright & solid back/sides");
    CHECK(!g_map.IsLethalSpike(24, 10, -1) && g_map.IsSolidFor(24, 10, kRoles[2].abil, -1), "Up-spike A safe floor inverted");
    CHECK(!g_map.IsLethalSpike(25, 10, +1) && g_map.IsSolidFor(25, 10, kRoles[0].abil, +1), "Down-spike V safe floor upright");
    CHECK(g_map.IsLethalSpike(25, 10, -1) && g_map.IsSolidFor(25, 10, kRoles[2].abil, -1), "Down-spike V has bottom hazard inverted & solid back/sides");

    // 3-SAT & Subset-Sum & Flood Raft & Delay Pad
    CHECK(!g_map.Is3SatSatisfied(), "3-SAT starts unsatisfied");
    g_map.TriggerTileAction(17, 9, kRoles[0].abil, 1, true);
    g_map.TriggerTileAction(19, 9, kRoles[0].abil, 1, true);
    CHECK(g_map.Is3SatSatisfied() && g_map.puzzleSolved, "3-SAT uniquely solved by X1=1,X2=0,X3=1");

    g_map.puzzleMode = PUZ_SUBSET_SUM;
    g_map.satMask = (1u << 1) | (1u << 4);
    CHECK(g_map.CurrentSubsetSum() == 13, "Subset-Sum {4,9} == 13");
    g_map.satMask = (1u << 0) | (1u << 1) | (1u << 3);
    CHECK(g_map.CurrentSubsetSum() == 13, "Subset-Sum {2,4,7} == 13");

    g_map.TriggerTileAction(22, 11, kRoles[0].abil, 1, true);
    CHECK(g_map.floodActive, "Valve floods chamber");

    // P1-4: Verify TILE_FLOOD_ZONE (':') water semantics match between engine & Level 4 INIT_FLOOD: 1!
    {
        CHECK(LoadResolvedLevel("levels/level4.txt", g_map, g_pool, 1337u), "P1-4: Loaded Level 4 (INIT_FLOOD: 1)");
        CHECK(g_map.initFlooded && g_map.floodActive, "P1-4: Level 4 starts with floodActive == true");
        // Col 18, Row 14 is ':' (TILE_FLOOD_ZONE) in level4.txt
        CHECK(g_map.GetBase(18, 14) == TILE_FLOOD_ZONE, "P1-4: Verified (18,14) is TILE_FLOOD_ZONE");
        CHECK(g_map.IsWater(18, 14, kRoles[0].abil), "P1-4: Flooded TILE_FLOOD_ZONE is water for Classic");
        PlayerState cl; cl.ResetAt(18 * 16.0f + 2.0f, 14 * 16.0f + 1.0f, 1, kRoles[0]);
        InputState idle; idle.UpdateFromHeld(0);
        CHECK(StepPlayerPhysics(cl, idle, kRoles[0], g_map, FIXED_DT).events.hitWaterReset,
              "P1-4: Classic entering flooded TILE_FLOOD_ZONE triggers hitWaterReset");
        PlayerState dv; dv.ResetAt(18 * 16.0f + 2.0f, 14 * 16.0f + 1.0f, 1, kRoles[1]);
        auto dvRes = StepPlayerPhysics(dv, idle, kRoles[1], g_map, FIXED_DT);
        CHECK(dvRes.state.inWater && !dvRes.events.hitWaterReset,
              "P1-4: Diver swims safely in flooded TILE_FLOOD_ZONE");
        // Drain via valve (12, 10) -> ENTIRE first pool (x=15..38, y=13..17) must have ZERO residual water!
        CHECK(g_map.GetBase(12, 10) == TILE_VALVE, "P1-4: Verified (12,10) is TILE_VALVE in Level 4");
        g_map.TriggerTileAction(12, 10, kRoles[0].abil, 1, false);
        CHECK(!g_map.floodActive && !g_map.IsWater(18, 14, kRoles[0].abil),
              "P1-4: Draining valve turns TILE_FLOOD_ZONE back into dry space");
        bool anyResidualWater = false;
        for (int ty = 13; ty <= 17; ++ty) {
            for (int tx = 15; tx <= 38; ++tx) {
                if (g_map.IsWater(tx, ty, kRoles[0].abil) || g_map.IsWater(tx, ty, kRoles[1].abil)) {
                    anyResidualWater = true;
                }
            }
        }
        CHECK(!anyResidualWater, "L4-Drain: First pool has ZERO residual water tiles after draining valve (no stray bubble)");
    }

    // L1/L2/L3 Level Bug Regressions (Crystal Q vs Gate D, L2 Submerged Plank Water, L3 Clean Goal Approach)
    {
        // 1) Level 1: Bonking or shooting Crystal Q (23, 13) reverses currents ONLY and NEVER opens Gate D (col 24)!
        CHECK(LoadResolvedLevel("levels/level1.txt", g_map, g_pool, 1337u), "L1-Crystal: Loaded Level 1");
        CHECK(g_map.GetBase(21, 13) == TILE_SWITCH_FLOOR && g_map.GetBase(23, 13) == TILE_SHOOT_TARGET &&
              g_map.GetBase(24, 13) == TILE_GATE && g_map.GetBase(24, 15) == TILE_GATE,
              "L1-Crystal: Verified S(21,13), Q(23,13), Gate D(24,13..15)");
        CHECK(!g_map.currentsReversed && g_map.IsSolidFor(24, 13, kRoles[0].abil, 1), "L1-Crystal: Gate D starts locked");
        int qRes = g_map.TriggerTileAction(23, 13, kRoles[0].abil, 1, false);
        CHECK(qRes == 8 && g_map.currentsReversed &&
              g_map.IsSolidFor(24, 13, kRoles[0].abil, 1) && g_map.IsSolidFor(24, 14, kRoles[0].abil, 1) &&
              g_map.IsSolidFor(24, 15, kRoles[0].abil, 1),
              "L1-Crystal: Bonking crystal Q reverses currents without accidentally opening Gate D");
        g_map.TriggerTileAction(23, 13, kRoles[0].abil, 1, true);
        CHECK(!g_map.currentsReversed && g_map.IsSolidFor(24, 15, kRoles[0].abil, 1),
              "L1-Crystal: Shooting crystal Q also never opens Gate D");
        int sRes = g_map.TriggerTileAction(21, 13, kRoles[0].abil, 1, false);
        CHECK(sRes == 3 && !g_map.IsSolidFor(24, 13, kRoles[0].abil, 1) && !g_map.IsSolidFor(24, 15, kRoles[0].abil, 1),
              "L1-Crystal: Only Gate Switch S opens Gate D");

        // 2) Level 2: When flood basin rises, ALL 6 tiles of wooden platform y=11 cols 106..111 have continuous water (physics + render)!
        CHECK(LoadResolvedLevel("levels/level2.txt", g_map, g_pool, 1337u), "L2-FloodPlank: Loaded Level 2");
        CHECK(g_map.GetBase(91, 8) == TILE_VALVE, "L2-FloodPlank: Verified flood valve at (91, 8)");
        g_map.TriggerTileAction(91, 8, kRoles[0].abil, 1, false);
        CHECK(g_map.floodActive, "L2-FloodPlank: Valve activates flood basin");
        bool all6Submerged = true;
        for (int tx = 106; tx <= 111; ++tx) {
            if (g_map.GetBase(tx, 11) != TILE_ONEWAY || !g_map.IsSubmergedOneway(tx, 11) ||
                !g_map.IsWater(tx, 11, kRoles[1].abil) || !g_map.IsWater(tx, 11, kRoles[0].abil)) {
                all6Submerged = false;
            }
        }
        CHECK(all6Submerged, "L2-FloodPlank: All 6 tiles (106..111, y=11) under wooden plank are continuously flooded");
        CHECK(!g_map.IsSubmergedOneway(18, 11) && !g_map.IsWater(18, 11, kRoles[0].abil),
              "L2-FloodPlank: Dry bridge above water (18, 11) stays dry");
        // Verify rendered water pixels underneath middle 4 plank tiles (107..110) match adjacent flooded water (105)
        g_renderer.Init(); g_ui.Clear(); g_grid.Init(); g_parts.Clear();
        g_grid.Rebuild(g_pool);
        PlayerState l2p; l2p.ResetAt(96 * 16.0f, 10 * 16.0f, 1, kRoles[0]);
        Camera l2cam; l2cam.SnapTo({108 * 16.0f, 11 * 16.0f}, g_map);
        HudInfo l2hud; l2hud.lang = LANG_ZH; RenderStats l2rs;
        g_renderer.DrawWorld(g_map, l2p, kRoles[0], g_pool, g_grid, g_parts, nullptr, l2cam.pos, 1.0f, 0, l2hud, l2rs, &g_ui);
        int camX = static_cast<int>(l2cam.pos.x);
        int camY = static_cast<int>(l2cam.pos.y);
        int sampleY = 11 * 16 + 10 - camY; // Below 4px plank inside row y=11
        int refX    = 105 * 16 + 8 - camX;
        uint32_t refWaterPx = g_renderer.Framebuffer()[sampleY * LOGIC_W + refX];
        bool renderWaterContinuous = true;
        for (int tx = 106; tx <= 111; ++tx) {
            int sx = tx * 16 + 8 - camX;
            if (g_renderer.Framebuffer()[sampleY * LOGIC_W + sx] != refWaterPx) {
                renderWaterContinuous = false;
            }
        }
        CHECK(renderWaterContinuous, "L2-FloodPlank: Rendered water below all 6 plank tiles (incl. middle 4) is unbroken");

        // 3) Level 3: Goal approach platform (cols 141..158, y=13..16) before exit X has ZERO spikes!
        CHECK(LoadResolvedLevel("levels/level3.txt", g_map, g_pool, 1337u), "L3-GoalSafe: Loaded Level 3");
        bool spikeBeforeGoal = false;
        for (int ty = 13; ty <= 16; ++ty) {
            for (int tx = 141; tx <= 158; ++tx) {
                uint8_t b = g_map.GetBase(tx, ty);
                if (b == TILE_SPIKE_UP || b == TILE_SPIKE_DOWN) spikeBeforeGoal = true;
            }
        }
        CHECK(!spikeBeforeGoal && g_map.GetBase(155, 15) == TILE_GOAL,
              "L3-GoalSafe: Final platform before exit door X has zero spikes");
    }

    // P2-1: Role-switch cooldown & scene/environment gating (NO mid-air cheese, NO water/grate clip, NO silent grav reset!)
    {
        MakeTestArena(g_map);
        g_map.SetBaseTile(10, 11, TILE_WATER_GRATE);
        PlayerState p;
        p.ResetAt(4 * 16.0f, 11 * 16.0f + 2.0f, 1, kRoles[0]);
        p.onGround = true; p.inWater = false; p.gravDir = 1;
        CHECK(EvaluateRoleSwap(p, g_map, 0, 1, 0.0f) == SWAP_OK,
              "P2-1: Grounded dry upright swap with 0 cooldown succeeds");
        CHECK(EvaluateRoleSwap(p, g_map, 0, 1, 0.8f) == SWAP_DENY_COOLDOWN,
              "P2-1: Swap rejected during 1.5s cooldown");
        p.onGround = false;
        CHECK(EvaluateRoleSwap(p, g_map, 0, 2, 0.0f) == SWAP_DENY_MIDAIR,
              "P2-1: Mid-air swap rejected to prevent jump-swap role-gate bypass");
        p.onGround = true; p.gravDir = -1;
        CHECK(EvaluateRoleSwap(p, g_map, 2, 0, 0.0f) == SWAP_DENY_INVERTED_GRAV &&
              EvaluateRoleSwap(p, g_map, 2, 1, 0.0f) == SWAP_DENY_INVERTED_GRAV,
              "P2-1: Inverted gravity refuses swap to non-AntiGrav (never silently resets gravDir!)");
        p.gravDir = 1; p.inWater = true;
        CHECK(EvaluateRoleSwap(p, g_map, 1, 0, 0.0f) == SWAP_DENY_IN_WATER,
              "P2-1: Underwater swap out of Diver rejected");
        p.inWater = false; p.pos = {10 * 16.0f + 1.0f, 11 * 16.0f + 1.0f};
        CHECK(EvaluateRoleSwap(p, g_map, 1, 0, 0.0f) == SWAP_DENY_IN_WATER,
              "P2-1: Swap out of Diver rejected inside TILE_WATER_GRATE");
    }

    // P3-6: Cross-platform IPlatform + PlatformFS abstraction & Exclusive Fullscreen preset
    {
        IPlatform& plat = GetDefaultPlatform();
        CHECK(plat.GetPresenterName() != nullptr && plat.GetPresenterName()[0] != '\0',
              "P3-6: Cross-platform IPlatform singleton exposes pluggable presenter metadata");
        SaveData exSave; exSave.SetDefaults();
        exSave.displayMode = DISP_1080P_EXCLUSIVE;
        exSave.Sanitize();
        CHECK(exSave.displayMode == DISP_1080P_EXCLUSIVE,
              "P3-6: DISP_1080P_EXCLUSIVE display mode preserved through SaveData::Sanitize");
        char resPath[260] = {};
        CHECK(PlatformFS::ResolveAssetPath("levels/level1.txt", resPath, sizeof(resPath)),
              "P3-6: PlatformFS::ResolveAssetPath resolves assets via portable facade");
    }
}

static void TestBoss8MovesWaterHitsAndPhases() {
    std::printf("[Test] Bug #5 (Boss Attacks Underwater), Move 7/8, 3-Phase Terrain Shifts...\n");
    CHECK(LoadResolvedLevel("levels/level6_boss.txt", g_map, g_pool, 1337u), "Loaded 30x17 Boss arena");
    BossState boss;
    boss.Reset(20.0f * 16.0f, 8.0f * 16.0f, g_map);
    CHECK(boss.waterLineY > boss.floorY, "Bug #5: Boss detects BOTH floorY AND deeper waterLineY accurately");

    // Verify depth charge spawned by Boss actually reaches & travels inside water pool (y >= waterLineY)!
    PlayerState diver;
    diver.ResetAt(14.0f * 16.0f, 13.0f * 16.0f, 1, kRoles[1]);
    diver.inWater = true;
    boss.phase = BPHASE_EXECUTE;
    boss.currentMove = BM_DEPTH_CHARGE;
    boss.moveFired = false;
    boss.phaseTimer = 0.35f;
    boss.predictedTarget = {diver.pos.x + 6.0f, diver.pos.y + 7.0f};
    InputState idle; idle.UpdateFromHeld(0);
    SeededRng rng; rng.Seed(42u);
    StepBossAI(boss, diver, idle, kRoles[1], g_map, g_pool, rng, FIXED_DT);

    bool depthInWater = false;
    for (int f = 0; f < 30; ++f) {
        StepEntitiesPhysics(g_pool, g_map, FIXED_DT);
        for (uint16_t i = 0; i < g_pool.activeCount; ++i) {
            uint16_t id = g_pool.denseList[i];
            if (g_pool.kind[id] == ENT_BOSS_SHOT && (g_pool.flags[id] & EFLAG_BOSS_DEPTH) &&
                g_pool.posY[id] >= boss.waterLineY + 8.0f) {
                depthInWater = true;
            }
        }
    }
    CHECK(depthInWater, "Bug #5: Boss depth charges genuinely travel inside underwater pool without dying on bridge");

    // Verify Move 7 (Summon underwater puffer when player is diving) & Move 8 (Barrier lockdown)
    boss.phase = BPHASE_EXECUTE; boss.currentMove = BM_SUMMON_MINIONS; boss.moveFired = false;
    StepBossAI(boss, diver, idle, kRoles[1], g_map, g_pool, rng, FIXED_DT);
    bool hasSwimmer = false;
    for (uint16_t i = 0; i < g_pool.activeCount; ++i) {
        if (g_pool.kind[g_pool.denseList[i]] == ENT_SWIMMER) hasSwimmer = true;
    }
    CHECK(hasSwimmer, "Item 8: Boss Move 7 summons underwater swimmer when Diver is underwater");

    boss.phase = BPHASE_EXECUTE; boss.currentMove = BM_ARENA_LOCKDOWN; boss.moveFired = false;
    StepBossAI(boss, diver, idle, kRoles[1], g_map, g_pool, rng, FIXED_DT);
    bool hasBarrier = false;
    for (uint16_t i = 0; i < g_pool.activeCount; ++i) {
        uint16_t id = g_pool.denseList[i];
        if (g_pool.kind[id] == ENT_BOSS_SHOT && (g_pool.flags[id] & EFLAG_BOSS_BARRIER)) hasBarrier = true;
    }
    CHECK(hasBarrier, "Item 8: Boss Move 8 deploys lane-blocking energy barrier");

    // Verify Phase 2 & Phase 3 Terrain Shifts (Item 6!)
    uint32_t vBefore = g_map.visualVersion;
    boss.hp = (boss.maxHp * 2) / 3; // <= 66% -> Phase 2!
    BossEvents ev2 = StepBossAI(boss, diver, idle, kRoles[1], g_map, g_pool, rng, FIXED_DT);
    CHECK(ev2.didShiftPhase2 && boss.arenaPhase == 2 && g_map.visualVersion > vBefore,
          "Item 6: Boss arena shifts terrain cleanly at Phase 2 (<=66% HP)");

    uint32_t v2 = g_map.visualVersion;
    boss.hp = boss.maxHp / 3; // <= 33% -> Phase 3!
    BossEvents ev3 = StepBossAI(boss, diver, idle, kRoles[1], g_map, g_pool, rng, FIXED_DT);
    CHECK(ev3.didShiftPhase3 && boss.arenaPhase == 3 && g_map.visualVersion > v2,
          "Item 6: Boss arena shifts terrain cleanly at Phase 3 (<=33% HP)");

    // Markov learning check
    for (int i = 0; i < 12; ++i) { UpdateBossMarkov(boss, PA_RIGHT); UpdateBossMarkov(boss, PA_JUMP); }
    UpdateBossMarkov(boss, PA_RIGHT);
    CHECK(boss.predNextAct == PA_JUMP && boss.predNextProb > 0.35f, "Markov Chain learns RIGHT -> JUMP transition");

    // Hybrid Conv + 16-dim Micro-GRU + Positioning/Dodge + 12-Beat Rollout AI verification
    {
        CHECK(sizeof(BossNetQuantized) < 4096 && sizeof(BossState) < 640,
              "Hybrid BossNet (<4 KB .rodata) and BossState (<640 B) stay compact");
        LoadResolvedLevel("levels/level6_boss.txt", g_map, g_pool, 1337u);
        BossState hb;
        hb.Reset(19.0f * 16.0f, 8.0f * 16.0f, g_map, BOSS_AI_HYBRID_NN);
        hb.pos.y = hb.floorY - hb.h;
        PlayerState dryP;
        dryP.ResetAt(12.0f * 16.0f, hb.floorY - 14.0f, 1, kRoles[0]);
        dryP.onGround = true;
        // 1) Local 9x7x4 Depthwise-Separable Conv detects arena structure & incoming fireball threat
        g_pool.Clear();
        g_pool.Spawn(ENT_PLAYER_SHOT, hb.pos.x - 42.0f, hb.pos.y + 18.0f, 8.0f, 8.0f, +255.0f, 0.0f);
        float cFeat[8] = {}; Vec2 thDelta{}; bool thLow = false, hasTh = false;
        ComputeBossLocalConv(hb, dryP, g_map, g_pool, kDefaultBossNet, cFeat, thDelta, thLow, hasTh);
        bool convNonZero = false;
        for (int i = 0; i < 8; ++i) if (AbsF(cFeat[i]) > 1e-4f) convNonZero = true;
        CHECK(convNonZero && hasTh && thLow, "Hybrid 9x7 Conv extracts spatial features and detects incoming low fireball");

        // 2) 12-beat rollout penalizes empty-water depth mines against a dry bridge target vs shockwave/anti-air
        g_pool.Clear();
        float rDepthDry = EvaluateBossCandidateRollout12(hb, dryP, kRoles[0], g_map, g_pool, kDefaultBossNet,
                                                         BM_DEPTH_CHARGE, {dryP.pos.x + 6.0f, dryP.pos.y + 7.0f});
        float rArcDry   = EvaluateBossCandidateRollout12(hb, dryP, kRoles[0], g_map, g_pool, kDefaultBossNet,
                                                         BM_ANTI_AIR_ARC, {dryP.pos.x + 6.0f, dryP.pos.y + 7.0f});
        float rDepthWtr = EvaluateBossCandidateRollout12(hb, diver, kRoles[1], g_map, g_pool, kDefaultBossNet,
                                                         BM_DEPTH_CHARGE, {diver.pos.x + 6.0f, diver.pos.y + 7.0f});
        CHECK(rArcDry > rDepthDry && rDepthWtr > rDepthDry,
              "Hybrid 12-beat rollout favors aimed attacks on dry bridge and depth charges underwater");

        // 3) Step Hybrid Boss through full IDLE -> 12-beat decision -> TELEGRAPH with ZERO heap allocations
        AllocStats::ResetMax();
        AllocStats::BeginFrame();
        hb.phaseTimer = 0.05f;
        for (int f = 0; f < 16; ++f) {
            StepBossAI(hb, dryP, idle, kRoles[0], g_map, g_pool, rng, FIXED_DT);
        }
        uint64_t hybAllocs = AllocStats::EndFrame();
        bool gruActive = false;
        for (int i = 0; i < BossNetQuantized::GRU_H; ++i) if (AbsF(hb.gruH[i]) > 1e-4f) gruActive = true;
        CHECK(hybAllocs == 0 && gruActive && hb.totalMovesUsed >= 1,
              "Hybrid Conv+GRU+12-Beat Boss updates GRU memory & selects moves with 0 heap allocs");

        // 4) Online hit feedback updates moveHitEma
        float beforeEma = hb.moveHitEma[hb.lastScoredMove];
        NotifyBossMoveHit(hb, 1.0f);
        CHECK(hb.moveHitEma[hb.lastScoredMove] > beforeEma, "NotifyBossMoveHit boosts online moveHitEma feedback");

        // 5) Overlord upgrades: maxHp==42, Phase 2/3 3-bolt fan ANTI_AIR_ARC, Phase 3 guaranteed 2-move combo (0.22s telegraph)
        CHECK(hb.maxHp == 42, "Upgraded Boss starts with maxHp == 42");
        g_pool.Clear();
        hb.hp = 20; hb.arenaPhase = 2;
        hb.phase = BPHASE_EXECUTE; hb.currentMove = BM_ANTI_AIR_ARC; hb.moveFired = false; hb.phaseTimer = 0.30f;
        hb.predictedTarget = {dryP.pos.x + 6.0f, dryP.pos.y + 7.0f};
        StepBossAI(hb, dryP, idle, kRoles[0], g_map, g_pool, rng, FIXED_DT);
        int fanBolts = 0;
        for (uint16_t i = 0; i < g_pool.activeCount; ++i) {
            if (g_pool.kind[g_pool.denseList[i]] == ENT_BOSS_SHOT) ++fanBolts;
        }
        CHECK(fanBolts == 3, "Phase 2/3 BM_ANTI_AIR_ARC fires 3-bolt fan spread (main + +-16 deg)");

        hb.hp = 10; hb.arenaPhase = 3; hb.comboStep = 0;
        hb.queuedComboMove = BM_SHOCKWAVE;
        hb.phase = BPHASE_EXECUTE; hb.currentMove = BM_ARENA_LOCKDOWN; hb.moveFired = true; hb.phaseTimer = 0.005f;
        StepBossAI(hb, dryP, idle, kRoles[0], g_map, g_pool, rng, FIXED_DT);
        CHECK(hb.comboStep == 1 && hb.phase == BPHASE_TELEGRAPH && hb.phaseTimer <= 0.23f && hb.currentMove == BM_SHOCKWAVE,
              "Phase 3 chains guaranteed 2nd combo move via 0.22s short telegraph without Recover");

        Vec2 cAim2{}; int8_t cLG2 = 1;
        float comboVal = EvaluateBossComboRollout12(hb, dryP, kRoles[2], g_map, g_pool, kDefaultBossNet,
                                                    BM_ARENA_LOCKDOWN, {dryP.pos.x + 6.0f, hb.ceilingY + 14.0f}, -1,
                                                    BM_ANTI_AIR_ARC, cAim2, cLG2);
        CHECK(comboVal > -100.0f && cAim2.x > 0.0f, "Phase 3 joint 12-beat combo rollout evaluates Move1+Move2 pairs");
    }
}

static void TestZeroAllocPerfAndStaticRam() {
    std::printf("[Test] FR-24 & Low-Spec Perf: 480x270 (1080p 4x), 0 Allocs/Frame, <1 MB Static RAM...\n");
    MakeTestArena(g_map);
    g_renderer.Init(); g_ui.Clear(); g_grid.Init(); g_parts.Clear(); g_pool.Clear();

    for (int i = 0; i < MAX_ENTITIES; ++i) {
        g_pool.Spawn((i & 1) ? ENT_FLYER : ENT_WALKER,
                     static_cast<float>((2 + (i % 34)) * 16),
                     static_cast<float>((2 + ((i / 34) % 7)) * 16), 14.0f, 12.0f, 40.0f);
    }

    PlayerState player; player.ResetAt(48.0f, 10 * 16.0f, 1, kRoles[0]);
    Camera cam; cam.SnapTo({player.pos.x, player.pos.y}, g_map);
    HudInfo hud; hud.lang = LANG_ZH; RenderStats rstats; InputState in;

    g_grid.Rebuild(g_pool);
    g_renderer.DrawWorld(g_map, player, kRoles[0], g_pool, g_grid, g_parts, nullptr, cam.pos, 0.5f, 0, hud, rstats, &g_ui);

    AllocStats::ResetMax();
    auto t0 = std::chrono::high_resolution_clock::now();
    for (int f = 0; f < 300; ++f) {
        AllocStats::BeginFrame();
        g_ui.Clear();
        in.UpdateFromHeld(0);
        player = StepPlayerPhysics(player, in, kRoles[0], g_map, FIXED_DT).state;
        StepEntitiesPhysics(g_pool, g_map, FIXED_DT);
        g_grid.Rebuild(g_pool);
        g_parts.Update(FIXED_DT);
        cam.Update({player.pos.x + 6, player.pos.y + 7}, player.facing, false, g_map, FIXED_DT);
        g_renderer.DrawWorld(g_map, player, kRoles[0], g_pool, g_grid, g_parts, nullptr, cam.pos, 0.5f, static_cast<uint32_t>(f + 1), hud, rstats, &g_ui);
        if (AllocStats::EndFrame() > 0) break;
    }
    auto t1 = std::chrono::high_resolution_clock::now();
    double avgMs = std::chrono::duration<double, std::milli>(t1 - t0).count() / 300.0;
    size_t staticBytes = sizeof(TileMap) + sizeof(EntityPool) + sizeof(SpatialGrid) +
                         sizeof(ParticlePool) + sizeof(Renderer) + sizeof(UiOverlay) +
                         sizeof(PlayerState) + sizeof(BossState) + sizeof(ReplayRecord);

    std::printf("  512-Entity + 480x270 (1080p 4x) Render avg frame: %.3f ms (%.0f FPS headroom)\n", avgMs, 1000.0 / MaxVal(0.001, avgMs));
    std::printf("  Total Static RAM (incl. RGB565 cache + UiOverlay + Boss AI + Replay): %.1f KB (< 1 MB!)\n", staticBytes / 1024.0);
    std::printf("  Max Heap Allocs Per Frame (FR-24): %llu\n", static_cast<unsigned long long>(AllocStats::maxFrameAllocs));

    CHECK(AllocStats::maxFrameAllocs == 0, "FR-24: Strictly ZERO heap allocs per frame");
    CHECK(avgMs < 8.0, "Low-spec frame time budget well under 16.67 ms");
    CHECK(staticBytes < 1024 * 1024, "Entire engine + 16:9 renderer + UiOverlay + Boss AI under 1 MB static RAM");
}

static void Dump1080pVisualSnapshots(const char* dir) {
    char p[300];
    g_renderer.Init(); g_ui.Clear(); g_grid.Init(); g_parts.Clear();
    HudInfo hud; hud.lang = LANG_ZH; RenderStats rs; rs.fps = 60.0f;

    // 1. Level 1 Chinese Tutorial Signpost + Auto-Fit Banner at true 1920x1080!
    if (LoadResolvedLevel("levels/level1.txt", g_map, g_pool, 1337u)) {
        g_grid.Rebuild(g_pool);
        PlayerState pl; pl.ResetAt(5 * 16.0f + 2.0f, 15 * 16.0f + 2.0f, 1, kRoles[0]);
        pl.tailPhase = 12;
        Camera cam; cam.SnapTo({pl.pos.x + 80.0f, pl.pos.y - 30.0f}, g_map);
        hud.levelIdx = 0; hud.roleIdx = 0; hud.gemsTotal = g_map.totalGems; hud.levelTimeSec = 4.2f;
        hud.nearbySignIdx = g_map.FindNearbySign(pl.pos.x + 6, pl.pos.y + 7);
        hud.puzzleBannerT = 2.0f;
        std::snprintf(hud.puzzleBannerText, sizeof(hud.puzzleBannerText), "%s", Tr(LANG_ZH, T_BANNER_AUTO_ANTIGRAV));
        g_ui.Clear();
        g_renderer.DrawWorld(g_map, pl, kRoles[0], g_pool, g_grid, g_parts, nullptr, cam.pos, 1.0f, 24, hud, rs, &g_ui);
        std::snprintf(p, sizeof(p), "%s/snap1080_zh_signpost.bmp", dir);
        Win32Platform::RenderSnapshot1080pBmp(p, g_renderer.Framebuffer(), &g_ui);
    }

    // 2. Level 4 Chinese 3-SAT Auto-Fit Clue Board + Weapon Cooldown Banner at 1920x1080!
    if (LoadResolvedLevel("levels/level4.txt", g_map, g_pool, 1337u)) {
        g_map.TriggerTileAction(84, 13, kRoles[0].abil, 1, true);
        g_grid.Rebuild(g_pool);
        PlayerState pl; pl.ResetAt(84 * 16.0f, 15 * 16.0f + 2.0f, 1, kRoles[0]);
        pl.hasWeapon = true; pl.weaponCooldown = 0.6f; pl.cooldownWarnTimer = 0.8f; pl.tailPhase = 18;
        Camera cam; cam.SnapTo({88 * 16.0f, 12 * 16.0f}, g_map);
        hud.levelIdx = 3; hud.roleIdx = 0; hud.gemsTotal = g_map.totalGems; hud.levelTimeSec = 31.2f;
        hud.nearbySignIdx = -1; hud.puzzleBannerT = 0.0f;
        g_ui.Clear();
        g_renderer.DrawWorld(g_map, pl, kRoles[0], g_pool, g_grid, g_parts, nullptr, cam.pos, 1.0f, 36, hud, rs, &g_ui);
        std::snprintf(p, sizeof(p), "%s/snap1080_zh_3sat.bmp", dir);
        Win32Platform::RenderSnapshot1080pBmp(p, g_renderer.Framebuffer(), &g_ui);
    }

    // 3. Level 6 3-Phase Shifting Boss Arena (Phase 2 terrain + underwater depth mines + barrier!) at 1920x1080!
    if (LoadResolvedLevel("levels/level6_boss.txt", g_map, g_pool, 1337u)) {
        BossState boss; boss.Reset(20.0f * 16.0f, 8.0f * 16.0f, g_map);
        boss.hp = (boss.maxHp * 2) / 3;
        BossEvents bev; ApplyBossArenaPhase(boss, g_map, bev);
        boss.intent = INTENT_FLANK; boss.predNextAct = PA_DIVE; boss.predNextProb = 0.68f;
        boss.currentMove = BM_DEPTH_CHARGE; boss.predictedTarget = {148.0f, 212.0f};
        PlayerState pl; pl.ResetAt(8.5f * 16.0f, 13.0f * 16.0f, 1, kRoles[1]);
        pl.inWater = true; pl.hasWeapon = true; pl.waterBoosting = true; pl.tailPhase = 20;
        g_pool.Spawn(ENT_BOSS_SHOT, 140.0f, 204.0f, 11.0f, 11.0f, -15.0f, 30.0f, EFLAG_BOSS_DEPTH);
        g_pool.Spawn(ENT_BOSS_SHOT, 212.0f, 112.0f, 14.0f, 64.0f, 0.0f, 0.0f, EFLAG_BOSS_BARRIER);
        g_pool.timer[g_pool.denseList[g_pool.activeCount - 1]] = 1.0f;
        g_grid.Rebuild(g_pool);
        Camera cam; cam.SnapTo({240.0f, 135.0f}, g_map);
        hud.levelIdx = 5; hud.roleIdx = 1; hud.levelTimeSec = 18.4f; hud.debugOverlay = true;
        hud.nearbySignIdx = -1; hud.puzzleBannerT = 2.5f;
        std::snprintf(hud.puzzleBannerText, sizeof(hud.puzzleBannerText), "%s", Tr(LANG_ZH, T_BANNER_BOSS_PHASE2));
        g_ui.Clear();
        g_renderer.DrawWorld(g_map, pl, kRoles[1], g_pool, g_grid, g_parts, &boss, cam.pos, 1.0f, 45, hud, rs, &g_ui);
        std::snprintf(p, sizeof(p), "%s/snap1080_zh_boss_p2.bmp", dir);
        Win32Platform::RenderSnapshot1080pBmp(p, g_renderer.Framebuffer(), &g_ui);
    }

    // 4. Level 4 Beat 1 & Beat 2 Water Pool Alignment Verification at 1920x1080!
    if (LoadResolvedLevel("levels/level4.txt", g_map, g_pool, 1337u)) {
        g_grid.Rebuild(g_pool);
        PlayerState pl; pl.ResetAt(12 * 16.0f, 12 * 16.0f + 2.0f, 1, kRoles[0]);
        Camera cam; cam.SnapTo({25 * 16.0f, 12 * 16.0f}, g_map);
        hud.levelIdx = 3; hud.roleIdx = 0; hud.gemsTotal = g_map.totalGems; hud.levelTimeSec = 5.0f;
        hud.debugOverlay = false; hud.nearbySignIdx = -1; hud.puzzleBannerT = 0.0f;
        g_ui.Clear();
        g_renderer.DrawWorld(g_map, pl, kRoles[0], g_pool, g_grid, g_parts, nullptr, cam.pos, 1.0f, 24, hud, rs, &g_ui);
        std::snprintf(p, sizeof(p), "%s/snap1080_l4_pool.bmp", dir);
        Win32Platform::RenderSnapshot1080pBmp(p, g_renderer.Framebuffer(), &g_ui);
    }

    // 5. Level 5 Beat 1 & Beat 2 Water Pool Alignment Verification at 1920x1080!
    if (LoadResolvedLevel("levels/level5.txt", g_map, g_pool, 1337u)) {
        g_grid.Rebuild(g_pool);
        PlayerState pl; pl.ResetAt(12 * 16.0f, 12 * 16.0f + 2.0f, 1, kRoles[0]);
        Camera cam; cam.SnapTo({26 * 16.0f, 12 * 16.0f}, g_map);
        hud.levelIdx = 4; hud.roleIdx = 0; hud.gemsTotal = g_map.totalGems; hud.levelTimeSec = 5.0f;
        hud.debugOverlay = false; hud.nearbySignIdx = -1; hud.puzzleBannerT = 0.0f;
        g_ui.Clear();
        g_renderer.DrawWorld(g_map, pl, kRoles[0], g_pool, g_grid, g_parts, nullptr, cam.pos, 1.0f, 24, hud, rs, &g_ui);
        std::snprintf(p, sizeof(p), "%s/snap1080_l5_pool.bmp", dir);
        Win32Platform::RenderSnapshot1080pBmp(p, g_renderer.Framebuffer(), &g_ui);
    }

    // 6. Level 2 Flooded Basin Wooden Platform (continuous water under all 6 tiles!)
    if (LoadResolvedLevel("levels/level2.txt", g_map, g_pool, 1337u)) {
        g_map.TriggerTileAction(91, 8, kRoles[0].abil, 1, false); // Flood basin
        for (int f = 0; f < 180; ++f) StepEntitiesPhysics(g_pool, g_map, FIXED_DT); // Let rafts rise
        g_grid.Rebuild(g_pool);
        PlayerState pl; pl.ResetAt(108 * 16.0f, 10 * 16.0f + 2.0f, 1, kRoles[0]);
        Camera cam; cam.SnapTo({105 * 16.0f, 12 * 16.0f}, g_map);
        hud.levelIdx = 1; hud.roleIdx = 0; hud.gemsTotal = g_map.totalGems; hud.levelTimeSec = 14.0f;
        hud.debugOverlay = false; hud.nearbySignIdx = -1; hud.puzzleBannerT = 0.0f;
        g_ui.Clear();
        g_renderer.DrawWorld(g_map, pl, kRoles[0], g_pool, g_grid, g_parts, nullptr, cam.pos, 1.0f, 24, hud, rs, &g_ui);
        std::snprintf(p, sizeof(p), "%s/snap1080_l2_flood_plank.bmp", dir);
        Win32Platform::RenderSnapshot1080pBmp(p, g_renderer.Framebuffer(), &g_ui);
    }

    // 7. Level 3 Clean Goal Approach (zero spikes before exit X!)
    if (LoadResolvedLevel("levels/level3.txt", g_map, g_pool, 1337u)) {
        g_grid.Rebuild(g_pool);
        PlayerState pl; pl.ResetAt(146 * 16.0f, 15 * 16.0f + 2.0f, 1, kRoles[2]);
        Camera cam; cam.SnapTo({146 * 16.0f, 12 * 16.0f}, g_map);
        hud.levelIdx = 2; hud.roleIdx = 2; hud.gemsTotal = g_map.totalGems; hud.levelTimeSec = 20.0f;
        hud.debugOverlay = false; hud.nearbySignIdx = -1; hud.puzzleBannerT = 0.0f;
        g_ui.Clear();
        g_renderer.DrawWorld(g_map, pl, kRoles[2], g_pool, g_grid, g_parts, nullptr, cam.pos, 1.0f, 24, hud, rs, &g_ui);
        std::snprintf(p, sizeof(p), "%s/snap1080_l3_goal.bmp", dir);
        Win32Platform::RenderSnapshot1080pBmp(p, g_renderer.Framebuffer(), &g_ui);
    }

    // 8. Level 4 First Pool Drained (ZERO residual water tiles!)
    if (LoadResolvedLevel("levels/level4.txt", g_map, g_pool, 1337u)) {
        g_map.TriggerTileAction(12, 10, kRoles[0].abil, 1, false); // Drain first pool
        g_grid.Rebuild(g_pool);
        PlayerState pl; pl.ResetAt(12 * 16.0f, 12 * 16.0f + 2.0f, 1, kRoles[0]);
        Camera cam; cam.SnapTo({25 * 16.0f, 12 * 16.0f}, g_map);
        hud.levelIdx = 3; hud.roleIdx = 0; hud.gemsTotal = g_map.totalGems; hud.levelTimeSec = 6.0f;
        hud.debugOverlay = false; hud.nearbySignIdx = -1; hud.puzzleBannerT = 0.0f;
        g_ui.Clear();
        g_renderer.DrawWorld(g_map, pl, kRoles[0], g_pool, g_grid, g_parts, nullptr, cam.pos, 1.0f, 24, hud, rs, &g_ui);
        std::snprintf(p, sizeof(p), "%s/snap1080_l4_drained.bmp", dir);
        Win32Platform::RenderSnapshot1080pBmp(p, g_renderer.Framebuffer(), &g_ui);
    }
}

int main(int argc, char** argv) {
    std::printf("========================================================================\n");
    std::printf("  DINO ADVENTURE - FULL VERIFICATION SUITE (1080p + ZH/EN + All Fixes)\n");
    std::printf("========================================================================\n");

    TestCorePhysicsAndWaterBreachSpikes();
    TestSaveRoundtripAndI18nAndMechanisms();
    TestBoss8MovesWaterHitsAndPhases();
    TestZeroAllocPerfAndStaticRam();

    if (argc >= 3 && std::strcmp(argv[1], "--dump") == 0) {
        Dump1080pVisualSnapshots(argv[2]);
        std::printf("  Dumped true 1920x1080 Chinese visual snapshots to %s\n", argv[2]);
    }

    std::printf("========================================================================\n");
    std::printf("  RESULT: %d passed, %d failed\n", g_passed, g_failed);
    std::printf("========================================================================\n");
    return (g_failed == 0) ? 0 : 1;
}
