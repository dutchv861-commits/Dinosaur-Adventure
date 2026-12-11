#pragma once

#include "core/types.hpp"
#include "core/input.hpp"
#include "math/vec2.hpp"
#include "math/aabb.hpp"
#include "math/rng.hpp"
#include "ability/ability.hpp"
#include "world/tilemap.hpp"
#include "entity/entity_pool.hpp"
#include "physics/physics.hpp"
#include "boss/boss_net_weights.hpp"
#include <cstdint>

namespace dino {

// 8 discrete player actions for first-order Markov Chain
enum PlayerAction8 : uint8_t {
    PA_LEFT   = 0,
    PA_RIGHT  = 1,
    PA_JUMP   = 2,
    PA_SPRINT = 3,
    PA_STOP   = 4,
    PA_DIVE   = 5,
    PA_FLIP   = 6,
    PA_SHOOT  = 7,
    PA_COUNT  = 8
};

// 4-class linear intent classifier output
enum PlayerIntent : uint8_t {
    INTENT_APPROACH     = 0, // Closing distance to attack
    INTENT_RETREAT      = 1, // Backing away / kiting
    INTENT_PREPARE_JUMP = 2, // Rising / jumping / lining up stomp
    INTENT_FLANK        = 3  // Crossing behind / diving under / ceiling bypass
};

// 8 distinct Boss counter-moves covering land, water, ceiling, minions, and lane lockdown (Item 8)
enum BossMove : uint8_t {
    BM_SHOCKWAVE      = 0, // Ground shockwaves left & right
    BM_ANTI_AIR_ARC   = 1, // Aimed 3-role predicted orb (pierces into water as hydro-bolt if player is diving!)
    BM_DEPTH_CHARGE   = 2, // Underwater depth mines spawned directly inside water pool (counters Diver!)
    BM_CEILING_BEAM   = 3, // Sweeping ceiling shard drop (counters AntiGrav!)
    BM_DASH_CHARGE    = 4, // Horizontal lunge across arena
    BM_METEOR_LEAP    = 5, // High slam leap toward predicted intercept
    BM_SUMMON_MINIONS = 6, // Move 7: Summons arena beetles or underwater puffers (capped <= 3)
    BM_ARENA_LOCKDOWN = 7, // Move 8: Deploys glowing energy barrier pillars blocking air/water flank lanes
    BM_COUNT          = 8
};

enum BossPhase : uint8_t {
    BPHASE_IDLE      = 0,
    BPHASE_TELEGRAPH = 1,
    BPHASE_EXECUTE   = 2,
    BPHASE_RECOVER   = 3
};

enum BossAiMode : uint8_t {
    BOSS_AI_MARKOV    = 0, // Legacy: 8-action Markov + 4-class linear intent + heuristic scoring
    BOSS_AI_HYBRID_NN = 1  // New: 9x7 Conv + 16-dim GRU + Dual-Head MLP + Top-3 12-beat rollout
};

// Data-driven Boss AI weight profile calibrated via boss_sim 3-role win-rate & entropy optimization (Item 8)
struct BossAiWeights {
    float baseScore[BM_COUNT];
    float waterCounterBoost;   // Depth charge / swimmer summon / underwater hydro-bolt boost
    float ceilCounterBoost;    // Ceiling beam / lockdown boost vs AntiGrav
    float approachBoost;       // Shockwave / dash / lockdown boost vs Classic approach
    float retreatBoost;        // Anti-air / meteor / dash boost vs kiting
    float repeatPenalty;       // Anti-repetition penalty on lastMove
    float entropyReg;          // Shannon-entropy diversity regularizer
    float jitterAmp;           // Controlled seeded variety jitter
    float telegraphSec;        // Telegraph reaction window (s)
    float recoverBaseSec;      // Base recovery opening (s)
    float idleBaseSec;         // Base idle spacing (s)
};

extern const BossAiWeights kTunedBossWeights;
extern const BossAiWeights kLegacyBossWeights;

// Complete Boss State + Markov + Hybrid Conv-GRU-12-Beat AI + 3-Phase Arena Tracker (~540 B static, ZERO heap!)
struct BossState {
    bool       active        = false;
    bool       defeated      = false;
    BossAiMode aiMode        = BOSS_AI_HYBRID_NN;
    Vec2      pos           = {320.0f, 124.0f};
    Vec2      prevPos       = {320.0f, 124.0f};
    Vec2      vel           = {0.0f, 0.0f};
    float     w             = 34.0f;
    float     h             = 34.0f;
    int8_t    facing        = -1;
    int       hp            = 42;
    int       maxHp         = 42;
    uint8_t   arenaPhase    = 1; // 1 (100..67%), 2 (66..34% bridge split), 3 (<=33% enraged + spikes)
    float     hurtTimer     = 0.0f;
    float     invulnTimer   = 0.0f;

    // Arena geometry bounds (auto-detected from TileMap on Reset)
    float     arenaLeftX    = 32.0f;
    float     arenaRightX   = 448.0f;
    float     floorY        = 176.0f;
    float     ceilingY      = 32.0f;
    float     waterLineY    = 192.0f;
    int       floorRow      = 11;
    int       waterRow      = 12;

    // State machine
    BossPhase phase         = BPHASE_IDLE;
    BossMove  currentMove   = BM_SHOCKWAVE;
    BossMove  lastMove      = BM_COUNT;
    BossMove  prevMove2     = BM_COUNT; // 2-move short-window anti-repeat memory
    uint8_t   comboStep     = 0;        // 0 = opener, 1 = chained combo follow-up
    BossMove  queuedComboMove = BM_COUNT;
    Vec2      queuedComboAim  = {120.0f, 160.0f};
    int8_t    activeLockdownGrav = 1;
    int8_t    queuedLockdownGrav = 1;
    bool      aimMirrorFlip      = false;
    float     phaseTimer    = 0.48f;
    bool      moveFired     = false;
    uint16_t  tailPhase     = 0;

    // 1. First-Order Markov Chain + 10-frame circular action buffer
    uint16_t  trans[PA_COUNT][PA_COUNT]; // 128 bytes
    uint8_t   recentActs[10];
    uint8_t   recentHead    = 0;
    uint8_t   sampleDiv     = 0;
    uint8_t   prevAct       = PA_STOP;
    uint8_t   predNextAct   = PA_STOP;
    float     predNextProb  = 0.125f;

    // 2. 4-Class Linear Intent Classifier state
    float        prevDistToPlayer = 140.0f;
    PlayerIntent intent           = INTENT_APPROACH;
    float        intentScores[4]  = {};
    Vec2         predictedTarget  = {120.0f, 160.0f};

    // 3. Telemetry for Shannon entropy & 1000-game bot benchmark
    uint32_t  moveUsage[BM_COUNT];
    uint32_t  totalMovesUsed = 0;

    // 4. Hybrid Conv + 16-dim Micro-GRU + Positioning/Aim + 12-Beat Rollout state (~188 B, ZERO heap!)
    uint8_t   nnTickDiv       = 0;     // 4-frame cadence divider (15 Hz conv/GRU/positioning)
    uint8_t   lastScoredMove  = BM_COUNT;
    uint32_t  convMapVer      = 0xFFFFFFFFu;
    float     dodgeCooldown   = 0.0f;  // Cooldown on defensive micro-hop dodge in IDLE
    float     moveEvalTimer   = 0.0f;  // Tracks post-fire window for online hit/pressure EMA
    float     navVelCmd       = 0.0f;  // Positioning head target horizontal velocity
    float     navDodgeCmd     = 0.0f;  // Positioning head dodge willingness
    float     aimLeadScale    = 1.0f;  // Aiming head lead-time multiplier [0.65..1.45]
    float     aimOffsetY      = 0.0f;  // Aiming head vertical offset [-20..+20]
    float     lastRolloutScore = 0.0f; // Best 12-beat rollout score from last decision
    float     gruH[BossNetQuantized::GRU_H];       // 64 B short-term memory state
    float     convFeat[BossNetQuantized::CONV_OUT_C]; // 32 B cached 9x7 local conv features
    float     moveHitEma[BM_COUNT];                // 32 B online per-move effectiveness EMA

    inline AABB Box() const noexcept { return {pos.x, pos.y, w, h}; }

    void Reset(float spawnX, float spawnY, const TileMap& map, BossAiMode mode = BOSS_AI_HYBRID_NN) noexcept;
    void TakeDamage(int dmg) noexcept;
    float ComputeMoveEntropy() const noexcept;
};

struct BossEvents {
    bool didAttackTelegraph = false;
    bool didAttackFire      = false;
    bool didTakeDamage      = false;
    bool didDefeat          = false;
    bool didShiftPhase2     = false; // Item 6: Boss arena entered Phase 2 terrain shift
    bool didShiftPhase3     = false; // Item 6: Boss arena entered Phase 3 terrain shift
};

PlayerAction8 DiscretizePlayerAction(const PlayerState& player, const InputState& input) noexcept;

void UpdateBossMarkov(BossState& boss, PlayerAction8 act) noexcept;

PlayerIntent ClassifyPlayerIntent(
    BossState& boss,
    const PlayerState& player,
    const TileMap& map,
    float dt
) noexcept;

Vec2 PredictPlayerPosition3Role(
    const BossState& boss,
    const PlayerState& player,
    const RoleDef& role,
    float leadTimeSec
) noexcept;

// Mutates Level 6 arena tiles deterministically when Boss crosses 66% / 33% HP thresholds (Item 6).
void ApplyBossArenaPhase(BossState& boss, TileMap& map, BossEvents& ev) noexcept;

// Records online hit/pressure feedback for the Boss's recent move (feeds GRU & move scoring!)
void NotifyBossMoveHit(BossState& boss, float reward = 1.0f) noexcept;

// Populates domain-structured warm-start quantized weights (also serves as evolution seed).
void BuildWarmStartBossNet(BossNetQuantized& out) noexcept;

// Runs the local 9x7x4 depthwise-separable 2D convolution around the engagement midpoint.
void ComputeBossLocalConv(
    const BossState& boss,
    const PlayerState& target,
    const TileMap& map,
    const EntityPool& entities,
    const BossNetQuantized& net,
    float outFeat[BossNetQuantized::CONV_OUT_C],
    Vec2& outThreatDelta,
    bool& outThreatLow,
    bool& outHasThreat,
    const uint8_t* entityOwners = nullptr,
    uint8_t selfOwnerId = 0
) noexcept;

// Evaluates a candidate BossMove with a 12-macro-beat dual-response rollout against TileMap.
float EvaluateBossCandidateRollout12(
    const BossState& boss,
    const PlayerState& target,
    const RoleDef& role,
    const TileMap& map,
    const EntityPool& entities,
    const BossNetQuantized& net,
    BossMove candMove,
    Vec2 candAimTarget,
    const uint8_t* entityOwners = nullptr,
    uint8_t selfOwnerId = 0,
    int8_t lockdownGravOverride = 0
) noexcept;

// Phase 3 Joint 12-Beat Rollout: evaluates (Move 1 -> 0.22s short telegraph -> Move 2) combo trap!
float EvaluateBossComboRollout12(
    const BossState& boss,
    const PlayerState& target,
    const RoleDef& role,
    const TileMap& map,
    const EntityPool& entities,
    const BossNetQuantized& net,
    BossMove move1,
    Vec2 aim1,
    int8_t lockGrav1,
    BossMove move2,
    Vec2& outAim2,
    int8_t& outLockGrav2,
    const uint8_t* entityOwners = nullptr,
    uint8_t selfOwnerId = 0
) noexcept;

BossEvents StepBossAI(
    BossState& boss,
    const PlayerState& player,
    const InputState& playerInput,
    const RoleDef& role,
    TileMap& map,
    EntityPool& entities,
    SeededRng& rng,
    float dt,
    const BossAiWeights* customWeights = nullptr,
    const BossNetQuantized* customNet = nullptr,
    const uint8_t* entityOwners = nullptr,
    uint8_t selfOwnerId = 0
) noexcept;

const char* Action8Name(PlayerAction8 a) noexcept;
const char* IntentName(PlayerIntent i) noexcept;
const char* BossMoveName(BossMove m) noexcept;
const char* BossAiModeName(BossAiMode m) noexcept;

} // namespace dino
