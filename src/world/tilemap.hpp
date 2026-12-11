#pragma once

#include "core/types.hpp"
#include "ability/ability.hpp"
#include "world/tile.hpp"
#include <cstdint>
#include <cstring>

namespace dino {

// Puzzle mode per level (Item 7 & 11: Multi-step chains, Observation, Conservation, 3-SAT, Subset-Sum!)
enum PuzzleMode : uint8_t {
    PUZ_NONE       = 0,
    PUZ_SEQUENCE   = 1, // Observation sequence: hit rune switches in wall-shown order (e.g. 2 -> 3 -> 1)
    PUZ_3SAT       = 2, // NP-Complete #1 (Level 4): 3 Boolean levers (X1,X2,X3) satisfying 4 clauses!
    PUZ_SUBSET_SUM = 3  // NP-Complete #2 (Level 5): 5 weighted switches {2,4,5,7,9} summing to Target=13!
};

struct SignPost {
    int16_t tx      = 0;
    int16_t ty      = 0;
    uint8_t textIdx = 0; // Index 0..9 into bilingual tutorial signpost strings
};

// Read-only base tile layer + compact dynamic puzzle/water/gate state + collectible bitset.
// Total footprint: ~34 KB static! All collision & puzzle queries strictly O(1).
struct TileMap {
    int width  = 0;
    int height = 0;

    char name[48]     = {};
    char themeTag[32] = {};
    uint8_t themeId   = 0; // 0..4 visual themes (Level 6 Boss Arena uses theme 4)
    bool    isBossArena = false;

    // Spawn & pre-set initial state (Item 11: 预置状态 - enter level with pre-set gravity/flood!)
    int    spawnTileX    = 2;
    int    spawnTileY    = 10;
    int8_t initGravDir   = 1;
    bool   initFlooded   = false;

    // World puzzle dynamic flags (all O(1), < 64 bytes total!)
    bool    floodActive      = false; // Controlled by TILE_VALVE ('v') -> turns TILE_FLOOD_ZONE into water & lifts float rafts!
    bool    currentsReversed = false; // Controlled by TILE_SHOOT_TARGET ('Q') underwater!
    bool    toggleChannelB   = false; // Conservation toggle: false = Gate A closed / Gate B open; true = Gate A open / Gate B closed
    float   delayTimer       = 0.0f;  // Delayed mechanism countdown (Item 11: 3.0s -> opens TILE_GATE_PUZZLE!)
    bool    delayTriggered   = false;
    bool    delayCompleted   = false;

    // Observation Sequence / 3-SAT / Subset-Sum state
    PuzzleMode puzzleMode    = PUZ_NONE;
    uint8_t seqExpected[3]   = {1, 2, 0}; // Expected 0-based order (displayed as 2-3-1 on wall clue!)
    uint8_t seqProgress      = 0;
    uint8_t satMask          = 0; // Bits 0..2 = X1, X2, X3 (for 3-SAT) or bits 0..4 (for Subset-Sum)
    uint8_t subsetTarget     = 13;
    bool    puzzleSolved     = false;

    // 1. Read-only base tiles (1 B/tile)
    uint8_t baseTiles[MAX_MAP_TILES];

    // 2. Mutable dynamic state layer (1 B/tile)
    uint8_t dynState[MAX_MAP_TILES];

    // 3. Collectible gem presence bitset (W*H / 8 bytes = 1 KB, O(1))
    uint8_t gemPresentBits[COLLECT_BITSET_BYTES];
    uint8_t gemIndexMap[MAX_MAP_TILES];
    uint8_t gemKindMap[MAX_MAP_TILES];
    int     totalGems = 0;

    // Active bouncing bricks ring (max 16 simultaneous -> O(1) update!)
    uint16_t activeBounceTiles[16];
    uint8_t  activeBounceCount = 0;

    // In-world tutorial signposts (max 12 per level, zero heap!)
    SignPost signs[12];
    uint8_t  signCount = 0;

    uint32_t visualVersion = 1;

    void Clear() noexcept {
        width = 0; height = 0;
        name[0] = '\0'; themeTag[0] = '\0';
        themeId = 0; isBossArena = false;
        spawnTileX = 2; spawnTileY = 10;
        initGravDir = 1; initFlooded = false;
        floodActive = false; currentsReversed = false; toggleChannelB = false;
        delayTimer = 0.0f; delayTriggered = false; delayCompleted = false;
        puzzleMode = PUZ_NONE;
        seqExpected[0] = 1; seqExpected[1] = 2; seqExpected[2] = 0;
        seqProgress = 0; satMask = 0; subsetTarget = 13; puzzleSolved = false;
        std::memset(baseTiles, TILE_EMPTY, sizeof(baseTiles));
        std::memset(dynState, DYN_INTACT, sizeof(dynState));
        std::memset(gemPresentBits, 0, sizeof(gemPresentBits));
        std::memset(gemIndexMap, 0xFF, sizeof(gemIndexMap));
        std::memset(gemKindMap, 0, sizeof(gemKindMap));
        totalGems = 0;
        activeBounceCount = 0;
        signCount = 0;
        ++visualVersion;
    }

    inline void AddSign(int tx, int ty, uint8_t textIdx) noexcept {
        if (signCount < 12) {
            signs[signCount++] = {static_cast<int16_t>(tx), static_cast<int16_t>(ty), textIdx};
        }
    }

    inline int FindNearbySign(float px, float py) const noexcept {
        for (uint8_t i = 0; i < signCount; ++i) {
            float sx = static_cast<float>(signs[i].tx * TILE_SIZE + 8);
            float sy = static_cast<float>(signs[i].ty * TILE_SIZE + 8);
            float dx = px - sx; if (dx < 0.0f) dx = -dx;
            float dy = py - sy; if (dy < 0.0f) dy = -dy;
            if (dx <= 26.0f && dy <= 24.0f) return static_cast<int>(signs[i].textIdx);
        }
        return -1;
    }

    inline void SetBaseTile(int tx, int ty, TileId tid) noexcept {
        if (!InBounds(tx, ty)) return;
        baseTiles[ty * width + tx] = static_cast<uint8_t>(tid);
        ++visualVersion;
    }

    inline bool InBounds(int tx, int ty) const noexcept {
        return tx >= 0 && tx < width && ty >= 0 && ty < height;
    }

    inline int Index(int tx, int ty) const noexcept { return ty * width + tx; }

    inline uint8_t GetBase(int tx, int ty) const noexcept {
        if (tx < 0 || tx >= width) return TILE_BOUNDARY;
        if (ty < 0) return TILE_SOLID;
        if (ty >= height) return TILE_EMPTY;
        return baseTiles[ty * width + tx];
    }

    inline uint8_t GetDyn(int tx, int ty) const noexcept {
        if (!InBounds(tx, ty)) return DYN_INTACT;
        return dynState[ty * width + tx];
    }

    // O(1) NP-Complete evaluators!
    // Level 4: 3-SAT with 4 clauses on (X1, X2, X3):
    //   C0: (X1 | X2)    C1: (!X1 | X3)    C2: (!X2 | !X3)    C3: (X1 | !X2 | !X3) & (X3)
    // Unique exact satisfying solution: X1=1, X2=0, X3=1!
    inline bool Eval3SatClause(int c) const noexcept {
        bool x1 = (satMask & 1u) != 0;
        bool x2 = (satMask & 2u) != 0;
        bool x3 = (satMask & 4u) != 0;
        switch (c) {
            case 0: return x1 || x2;
            case 1: return (!x1) || x3;
            case 2: return (!x2) || (!x3);
            case 3: return x1 && (!x2 || x3) && x3; // Written cleanly on clue wall: (X1&X3)
            default: return true;
        }
    }

    inline bool Is3SatSatisfied() const noexcept {
        return Eval3SatClause(0) && Eval3SatClause(1) && Eval3SatClause(2) && Eval3SatClause(3);
    }

    // Level 5: Subset-Sum weights {2, 4, 5, 7, 9}, Target = 13.
    // Valid solutions: {4, 9} = 13 and {2, 4, 7} = 13 (multiple valid answers!).
    static constexpr uint8_t kSubsetWeights[5] = {2, 4, 5, 7, 9};

    inline int CurrentSubsetSum() const noexcept {
        int s = 0;
        for (int i = 0; i < 5; ++i) {
            if (satMask & (1u << i)) s += kSubsetWeights[i];
        }
        return s;
    }

    // O(1) solidity query parameterized by actor ability AND gravity direction!
    // Item 11 (反向利用): Spikes become SAFE SOLID WALKABLE FLOORS when inverted relative to their tips!
    inline bool IsSolidFor(int tx, int ty, uint32_t actorAbil, int8_t gravDir) const noexcept {
        (void)gravDir;
        uint8_t t = GetBase(tx, ty);
        if (t == TILE_WATER_GRATE) return (actorAbil & kSwim) == 0;

        // Reversed & Floating Spike Solid Body (back & side faces are safe solid; ONLY pointed tips are lethal!):
        // - TILE_SPIKE_UP ('A', tips UP): lethal ONLY from top tip face; flat bottom & sides are safe solid.
        // - TILE_SPIKE_DOWN ('V', tips DOWN): lethal ONLY from bottom tip face; flat top & sides are safe solid.
        if (t == TILE_SPIKE_UP || t == TILE_SPIKE_DOWN) return true;

        if ((kTileProps[t] & TPROP_SOLID) == 0) return false;
        if (!InBounds(tx, ty)) return true;

        uint8_t d = dynState[ty * width + tx];
        if (t == TILE_BRICK && d == DYN_BROKEN) return false;
        if (t == TILE_GATE) {
            // Gate A opens when dynState == DYN_GATE_OPEN (via floor/ceiling switch, target, or conservation toggle).
            return d != DYN_GATE_OPEN;
        }
        if (t == TILE_GATE_B) {
            // Conservation Gate B: starts OPEN when toggleChannelB==false, CLOSES when toggleChannelB==true!
            return toggleChannelB;
        }
        if (t == TILE_GATE_PUZZLE) {
            return !(puzzleSolved || delayCompleted || d == DYN_GATE_OPEN);
        }
        return true;
    }

    // Backwards-compatible overload defaulting gravDir = +1
    inline bool IsSolid(int tx, int ty, uint32_t actorAbil) const noexcept {
        return IsSolidFor(tx, ty, actorAbil, 1);
    }

    inline bool IsOneWay(int tx, int ty) const noexcept {
        return GetBase(tx, ty) == TILE_ONEWAY;
    }

    inline bool IsDirectWater(int tx, int ty) const noexcept {
        uint8_t t = GetBase(tx, ty);
        if (t == TILE_FLOOD_ZONE) return floodActive;
        return IsTileWaterBase(t);
    }

    // Returns true if a TILE_ONEWAY wooden platform sits inside water / an active flood zone:
    // either directly below flooded water, or part of a contiguous '-' span flanked by flooded water.
    inline bool IsSubmergedOneway(int tx, int ty) const noexcept {
        if (GetBase(tx, ty) != TILE_ONEWAY) return false;
        if (IsDirectWater(tx, ty - 1)) return true;
        int lx = tx - 1;
        while (lx >= 0 && GetBase(lx, ty) == TILE_ONEWAY) --lx;
        int rx = tx + 1;
        while (rx < width && GetBase(rx, ty) == TILE_ONEWAY) ++rx;
        return IsDirectWater(lx, ty) || IsDirectWater(rx, ty);
    }

    inline bool IsWater(int tx, int ty, uint32_t actorAbil) const noexcept {
        uint8_t t = GetBase(tx, ty);
        if (t == TILE_WATER_GRATE) return (actorAbil & kSwim) != 0;
        if (t == TILE_FLOOD_ZONE)  return floodActive;
        if (t == TILE_ONEWAY)      return IsSubmergedOneway(tx, ty);
        return IsTileWaterBase(t);
    }

    inline bool IsFlipPad(int tx, int ty) const noexcept {
        return IsTileFlipPad(GetBase(tx, ty));
    }

    // Directional spike floor/ceiling hazard query (used by enemy edge avoidance & BFS support checks).
    // Returns true if standing on the tile's gravity-aligned surface would hit its pointed tips.
    inline bool IsLethalSpike(int tx, int ty, int8_t gravDir) const noexcept {
        uint8_t t = GetBase(tx, ty);
        if (t == TILE_SPIKE_UP)   return gravDir > 0;
        if (t == TILE_SPIKE_DOWN) return gravDir < 0;
        return false;
    }

    // Contact-face-aware spike lethality query (handles floating & reversed spikes accurately under any gravDir!):
    // ONLY entering/contacting from the pointed tip face (TOP for 'A', BOTTOM for 'V') is lethal;
    // contacting the flat back face or left/right side faces is ALWAYS safe.
    inline bool IsLethalSpike(
        int tx, int ty,
        float prevX, float prevY,
        float curX,  float curY,
        float w,     float h
    ) const noexcept {
        uint8_t t = GetBase(tx, ty);
        if (t != TILE_SPIKE_UP && t != TILE_SPIKE_DOWN) return false;

        const float tileL = static_cast<float>(tx * TILE_SIZE);
        const float tileR = tileL + static_cast<float>(TILE_SIZE);
        const float tileT = static_cast<float>(ty * TILE_SIZE);
        const float tileB = tileT + static_cast<float>(TILE_SIZE);

        // Require genuine horizontal overlap at end position (1 px corner forgiveness)
        if (curX + w - 1.0f <= tileL || curX + 1.0f >= tileR) return false;

        // Pure left/right side contact is NEVER lethal
        const bool prevWasBeside = ((prevX + w <= tileL + 1.0f) || (prevX >= tileR - 1.0f)) &&
                                   (prevY + h > tileT + 1.0f) && (prevY < tileB - 1.0f);
        if (prevWasBeside) return false;

        if (t == TILE_SPIKE_UP) {
            // Danger face = TOP (tileT): lethal ONLY when approaching/entering from above into the upward tips!
            const float prevBottom = prevY + h;
            const float curBottom  = curY + h;
            if (!(prevBottom <= tileT + 2.0f && curBottom >= tileT - 0.5f && curY >= prevY)) return false;
            float tHit = 1.0f;
            if (curBottom > prevBottom && prevBottom < tileT) {
                tHit = (tileT - prevBottom) / (curBottom - prevBottom);
                if (tHit < 0.0f) tHit = 0.0f;
                else if (tHit > 1.0f) tHit = 1.0f;
            }
            const float hitX = prevX + (curX - prevX) * tHit;
            return (hitX + w - 1.0f > tileL) && (hitX + 1.0f < tileR);
        }
        // TILE_SPIKE_DOWN: Danger face = BOTTOM (tileB): lethal ONLY when approaching/entering from below into downward tips!
        const float prevTop = prevY;
        const float curTop  = curY;
        if (!(prevTop >= tileB - 2.0f && curTop <= tileB + 0.5f && curY <= prevY)) return false;
        float tHit = 1.0f;
        if (curTop < prevTop && prevTop > tileB) {
            tHit = (prevTop - tileB) / (prevTop - curTop);
            if (tHit < 0.0f) tHit = 0.0f;
            else if (tHit > 1.0f) tHit = 1.0f;
        }
        const float hitX = prevX + (curX - prevX) * tHit;
        return (hitX + w - 1.0f > tileL) && (hitX + 1.0f < tileR);
    }

    // O(1) Bitset collectible queries
    inline bool HasGem(int tx, int ty) const noexcept {
        if (!InBounds(tx, ty)) return false;
        int idx = ty * width + tx;
        return (gemPresentBits[idx >> 3] & (1u << (idx & 7))) != 0;
    }

    inline void SetGem(int tx, int ty, uint8_t gemIdx, uint8_t kind) noexcept {
        if (!InBounds(tx, ty)) return;
        int idx = ty * width + tx;
        gemPresentBits[idx >> 3] |= static_cast<uint8_t>(1u << (idx & 7));
        gemIndexMap[idx] = gemIdx;
        gemKindMap[idx] = kind;
    }

    inline uint8_t CollectGem(int tx, int ty) noexcept {
        if (!InBounds(tx, ty)) return 0xFF;
        int idx = ty * width + tx;
        uint8_t mask = static_cast<uint8_t>(1u << (idx & 7));
        if ((gemPresentBits[idx >> 3] & mask) == 0) return 0xFF;
        gemPresentBits[idx >> 3] &= static_cast<uint8_t>(~mask);
        return gemIndexMap[idx];
    }

    // Opens all TILE_GATE within +-radiusX columns (runs only once when switch activated)
    inline void SetNearbyGates(int sx, int radiusX, bool open) noexcept {
        int x0 = (sx - radiusX < 0) ? 0 : (sx - radiusX);
        int x1 = (sx + radiusX >= width) ? (width - 1) : (sx + radiusX);
        uint8_t st = open ? DYN_GATE_OPEN : DYN_INTACT;
        for (int y = 0; y < height; ++y) {
            int row = y * width;
            for (int x = x0; x <= x1; ++x) {
                if (baseTiles[row + x] == TILE_GATE) {
                    dynState[row + x] = st;
                }
            }
        }
    }

    // Trigger brick/switch/valve/puzzle tile via head-bonk OR fireball projectile!
    // Returns:
    //   0=none, 1=brick broke, 2=qblock weapon+gem, 3=gate/switch opened,
    //   4=brick bump, 5=valve flood toggled, 6=puzzle solved!, 7=puzzle reset/wrong,
    //   8=current reversed / shoot target hit, 9=conservation toggle flipped
    inline int TriggerTileAction(int tx, int ty, uint32_t actorAbil, int8_t gravDir, bool fromProjectile = false) noexcept {
        if (!InBounds(tx, ty)) return 0;
        int idx = ty * width + tx;
        uint8_t t = baseTiles[idx];
        uint8_t& d = dynState[idx];

        if (t == TILE_BRICK && !fromProjectile) {
            if (d == DYN_BROKEN) return 0;
            if (actorAbil & kCarry) {
                if (d == DYN_INTACT) {
                    d = DYN_BOUNCE_MAX;
                    AddActiveBounce(static_cast<uint16_t>(idx));
                    ++visualVersion;
                    return 1;
                }
            } else if (d == DYN_INTACT) {
                return 4;
            }
            return 0;
        }
        if (t == TILE_QBLOCK && !fromProjectile) {
            if (d == DYN_INTACT) {
                d = DYN_BOUNCE_MAX;
                AddActiveBounce(static_cast<uint16_t>(idx));
                ++visualVersion;
                return 2; // Grants Weapon (Item 9) + bonus gem!
            }
            return 0;
        }
        if (t == TILE_SWITCH_FLOOR && (gravDir > 0 || fromProjectile)) {
            if (d == DYN_INTACT) {
                d = DYN_SPENT;
                SetNearbyGates(tx, 26, true);
                ++visualVersion;
                return 3;
            }
            return 0;
        }
        if (t == TILE_SWITCH_CEIL && ((gravDir < 0 && (actorAbil & kFlipGrav)) || fromProjectile)) {
            if (d == DYN_INTACT) {
                d = DYN_SPENT;
                SetNearbyGates(tx, 26, true);
                ++visualVersion;
                return 3;
            }
            return 0;
        }
        if (t == TILE_SWITCH_TOGGLE) {
            // Conservation toggle (Item 11: opening A closes B and vice versa!)
            toggleChannelB = !toggleChannelB;
            d = toggleChannelB ? DYN_SWITCH_ON : DYN_INTACT;
            SetNearbyGates(tx, 32, toggleChannelB);
            ++visualVersion;
            return 9;
        }
        if (t == TILE_VALVE) {
            // Flood/Drain Valve (Item 4 & 11 multi-step chain: floods basin -> lifts buoyant platforms!)
            floodActive = !floodActive;
            d = floodActive ? DYN_SWITCH_ON : DYN_INTACT;
            ++visualVersion;
            return 5;
        }
        if (t == TILE_SHOOT_TARGET) {
            // Crystal target ('Q'): ONLY reverses water currents; NEVER opens TILE_GATE ('D')!
            (void)fromProjectile;
            currentsReversed = !currentsReversed;
            d = currentsReversed ? DYN_SWITCH_ON : DYN_INTACT;
            ++visualVersion;
            return 8;
        }
        if (IsTileRuneSwitch(t)) {
            int swId = static_cast<int>(t - TILE_RUNE_SW_1); // 0..4
            if (puzzleMode == PUZ_SEQUENCE) {
                if (puzzleSolved) return 0;
                if (swId == seqExpected[seqProgress]) {
                    d = DYN_SWITCH_ON;
                    ++seqProgress;
                    ++visualVersion;
                    if (seqProgress >= 3) {
                        puzzleSolved = true;
                        return 6; // Solved! Opens TILE_GATE_PUZZLE!
                    }
                    return 3;
                } else {
                    // Wrong order -> reset all sequence switches cleanly!
                    seqProgress = 0;
                    for (int k = 0; k < width * height; ++k) {
                        if (IsTileRuneSwitch(baseTiles[k])) dynState[k] = DYN_INTACT;
                    }
                    ++visualVersion;
                    return 7;
                }
            } else if (puzzleMode == PUZ_3SAT && swId < 3) {
                satMask ^= static_cast<uint8_t>(1u << swId);
                d = (satMask & (1u << swId)) ? DYN_SWITCH_ON : DYN_INTACT;
                bool solvedNow = Is3SatSatisfied();
                bool firstSolve = (!puzzleSolved && solvedNow);
                puzzleSolved = solvedNow;
                ++visualVersion;
                return firstSolve ? 6 : 3;
            } else if (puzzleMode == PUZ_SUBSET_SUM && swId < 5) {
                satMask ^= static_cast<uint8_t>(1u << swId);
                d = (satMask & (1u << swId)) ? DYN_SWITCH_ON : DYN_INTACT;
                bool solvedNow = (CurrentSubsetSum() == subsetTarget);
                bool firstSolve = (!puzzleSolved && solvedNow);
                puzzleSolved = solvedNow;
                ++visualVersion;
                return firstSolve ? 6 : 3;
            }
        }
        return 0;
    }

    // Backwards-compatible wrapper
    inline int TriggerBonk(int tx, int ty, uint32_t actorAbil, int8_t gravDir) noexcept {
        return TriggerTileAction(tx, ty, actorAbil, gravDir, false);
    }

    inline void TriggerDelayPad(int tx, int ty) noexcept {
        if (!InBounds(tx, ty)) return;
        if (!delayTriggered && !delayCompleted) {
            delayTriggered = true;
            delayTimer = 3.0f; // Item 11: 3-second delayed mechanism!
            dynState[Index(tx, ty)] = DYN_SWITCH_ON;
            ++visualVersion;
        }
    }

    inline void AddActiveBounce(uint16_t idx) noexcept {
        if (activeBounceCount < 16) activeBounceTiles[activeBounceCount++] = idx;
    }

    // Updates active bouncing bricks + 3s delayed mechanism countdown (O(1)!)
    // Returns true on exact tick that delayed mechanism activates!
    inline bool UpdateDynamicTiles(float dt = FIXED_DT) noexcept {
        int i = 0;
        while (i < activeBounceCount) {
            uint16_t idx = activeBounceTiles[i];
            uint8_t& d = dynState[idx];
            if (d > 1 && d <= DYN_BOUNCE_MAX) {
                --d;
                ++i;
            } else {
                d = (baseTiles[idx] == TILE_BRICK) ? DYN_BROKEN : DYN_SPENT;
                ++visualVersion;
                activeBounceTiles[i] = activeBounceTiles[--activeBounceCount];
            }
        }

        if (delayTriggered && !delayCompleted) {
            delayTimer -= dt;
            if (delayTimer <= 0.0f) {
                delayTimer = 0.0f;
                delayCompleted = true;
                ++visualVersion;
                return true;
            }
        }
        return false;
    }
};

} // namespace dino
